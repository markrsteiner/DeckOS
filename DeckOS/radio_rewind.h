// =====================================================================
//  Radio rewind : the last 60 s of the station that's
//  playing, kept on the SD card, so
//    - R records from 60 s ago through to now (and on, until stopped or the station changes),
//    - B jumps back 10 s at a time, L goes back to live.
//  One ring file per station in /deckos/radio/rewind. Changing station keeps the old file for 15 s: coming back within
//  that time carries on with it, the time away filled with silent MP3 frames (a "silent gap"). After 15 s it's deleted,
//  and 15 s after the radio stops playing every rewind file is deleted. Leftovers (a crash) are deleted at boot.
//
//  Everything that touches these files runs in the engine's source task (core 0): the decode task never waits on the
//  card. The screen asks for things through atomics (rewindRequestBack / Live / StartRecording / StopRecording).
// =====================================================================
#pragma once
#include "core.h"
#include "byte_ring.h"
#include "mp3_file_info.h"
#include <atomic>

static const uint32_t REWIND_SECONDS = 60;
static const uint32_t REWIND_KEEP_MS = 15000;           // an old station's file, and all files once the radio stops
static const size_t REWIND_STAGE_BYTES = 2048;           // stream bytes gathered in RAM, then written to the card at once
static const uint32_t REWIND_FLUSH_MS = 300;             // ...or at least this often
static const char* const REWIND_FOLDER = "/deckos/radio/rewind";

struct RewindTrack {
  char stationKey[48] = "";
  char path[64] = "";
  bool exists = false;              // the file is on the card
  uint32_t capacityBytes = 0;       // REWIND_SECONDS at the station's bitrate; 0 until the first frame header is seen
  uint32_t bytesPerSecond = 0;
  uint8_t frameHeader[4] = {};      // for silent gap frames
  uint32_t silentFrameBytes = 0;
  uint64_t totalWritten = 0;        // bytes ever written (the file offset is totalWritten % capacityBytes)
  uint32_t lastWriteMs = 0;
  uint64_t oldest() const { return capacityBytes && totalWritten > capacityBytes ? totalWritten - capacityBytes : 0; }
};

struct RadioRewind {
  RewindTrack tracks[2];
  int current = -1;                 // the track being written, -1 = none
  bool active = false;              // a radio stream is open and feeding the current track (source task)
  File file;                        // the current track's file, open while active
  uint8_t* stage = nullptr;
  size_t staged = 0;
  uint32_t lastFlushMs = 0;
  // timeshift: playing from the file, readTotal bytes into the stream (source task)
  bool shifted = false;
  uint64_t readTotal = 0;
  // recording: copy the file from copyTotal on, into recordFile (source task)
  File recordFile;
  bool recording = false;
  uint64_t copyTotal = 0;
  uint64_t stopAtTotal = 0;          // stop asked: copy up to here (what had arrived when R was pressed), then close
  // requests from the screen
  std::atomic<int> requestBackSeconds{0};
  std::atomic<bool> requestLive{false}, requestRecordStart{false}, requestRecordStop{false};
  char recordPath[96] = "";
  // status for the screen
  std::atomic<uint32_t> behindSeconds{0}, bufferedSeconds{0}, recordedBytes{0}, recordBytesPerSecond{0};
  std::atomic<bool> recordingNow{false}, ready{false};
};
RadioRewind radioRewind;
char pendingRewindStationKey[48] = "";   // set by the radio right before it asks for a stream (like pendingIntroMuteMs)

// ---------------------------------------------------------------- files
uint32_t rewindHashOf(const char* text) { uint32_t hash = 2166136261u; while (*text) { hash ^= (uint8_t)*text++; hash *= 16777619u; } return hash; }

void rewindDeleteTrack(RewindTrack& track) {
  if (track.exists && track.path[0]) {
    SD.remove(track.path);
    logf(LEVEL_DEBUG, "REWIND", "deleted %s (%s)", track.path, track.stationKey);
  }
  track = RewindTrack();
}

// At boot: nothing in the folder belongs to a running radio.
void rewindDeleteLeftovers() {
  if (!sdCardMounted) return;
  File folder = SD.open(REWIND_FOLDER);
  if (!folder || !folder.isDirectory()) return;
  int removed = 0;
  for (File item = folder.openNextFile(); item; item = folder.openNextFile()) {
    String path = String(REWIND_FOLDER) + "/" + item.name();
    item.close();
    if (SD.remove(path)) removed++;
  }
  folder.close();
  if (removed) logf(LEVEL_INFO, "REWIND", "deleted %d leftover rewind files", removed);
}

// ---------------------------------------------------------------- writing (source task)
// Writes len bytes at the ring position of track.totalWritten (wrapping), and advances it.
bool rewindWriteAtRing(RewindTrack& track, const uint8_t* bytes, size_t len) {
  while (len) {
    uint32_t offset = (uint32_t)(track.totalWritten % track.capacityBytes);
    size_t piece = min(len, (size_t)(track.capacityBytes - offset));
    if (!radioRewind.file.seek(offset) || radioRewind.file.write(bytes, piece) != piece) return false;
    track.totalWritten += piece; bytes += piece; len -= piece;
  }
  return true;
}

// The first frame header in the staged bytes gives the bitrate, so the ring's size.
bool rewindLearnFormat(RewindTrack& track, const uint8_t* bytes, size_t len) {
  Mp3FileInfo info;
  if (!parseMp3FileInfo(bytes, len, 0, (uint32_t)len, info) || !info.bitrateKbps) return false;
  size_t position = info.dataStart;
  memcpy(track.frameHeader, bytes + position, 4);
  track.frameHeader[1] |= 0x01;                       // no CRC
  track.frameHeader[2] &= ~0x02;                      // no padding
  uint32_t rate, spf, kbps, frameBytes; bool isMpeg1, isMono;
  if (!parseMp3FrameHeader(track.frameHeader, rate, spf, kbps, frameBytes, isMpeg1, isMono)) return false;
  track.silentFrameBytes = frameBytes;
  track.bytesPerSecond = info.bitrateKbps * 125;
  track.capacityBytes = (REWIND_SECONDS * track.bytesPerSecond) & ~511u;
  logf(LEVEL_INFO, "REWIND", "%s: %lu kbps, %lu KB for %lu s", track.stationKey, (unsigned long)info.bitrateKbps,
       (unsigned long)(track.capacityBytes / 1024), (unsigned long)REWIND_SECONDS);
  return true;
}

void rewindFlush() {
  RadioRewind& rewind = radioRewind;
  rewind.lastFlushMs = millis();
  if (!rewind.active || !rewind.staged || rewind.current < 0) return;
  RewindTrack& track = rewind.tracks[rewind.current];
  if (!track.capacityBytes && !rewindLearnFormat(track, rewind.stage, rewind.staged)) {
    if (rewind.staged >= REWIND_STAGE_BYTES) rewind.staged = 0;   // no MP3 frame in a whole stage: drop it, keep looking
    return;
  }
  if (!rewindWriteAtRing(track, rewind.stage, rewind.staged)) logf(LEVEL_WARN, "REWIND", "SD write failed");
  rewind.staged = 0;
  track.lastWriteMs = millis();
  rewind.ready = true;
}

// Called by the network source with every block of the stream's MP3 bytes.
void rewindAppend(const uint8_t* bytes, size_t len) {
  RadioRewind& rewind = radioRewind;
  if (!rewind.active || !rewind.stage) return;
  while (len) {
    size_t piece = min(len, REWIND_STAGE_BYTES - rewind.staged);
    memcpy(rewind.stage + rewind.staged, bytes, piece);
    rewind.staged += piece; bytes += piece; len -= piece;
    if (rewind.staged >= REWIND_STAGE_BYTES) rewindFlush();
  }
}

// The time away from a station, as silent MP3 frames (capped at the ring), so the timeline stays true.
void rewindFillGap(RewindTrack& track, uint32_t gapMs) {
  if (!track.capacityBytes || !track.silentFrameBytes || !radioRewind.stage) return;
  uint64_t bytes = (uint64_t)gapMs * track.bytesPerSecond / 1000;
  if (bytes > track.capacityBytes) bytes = track.capacityBytes;
  uint32_t frames = (uint32_t)(bytes / track.silentFrameBytes);
  if (!frames || track.silentFrameBytes > REWIND_STAGE_BYTES) return;
  memset(radioRewind.stage, 0, track.silentFrameBytes);
  memcpy(radioRewind.stage, track.frameHeader, 4);
  for (uint32_t frame = 0; frame < frames; ++frame)
    if (!rewindWriteAtRing(track, radioRewind.stage, track.silentFrameBytes)) break;
  logf(LEVEL_INFO, "REWIND", "%s: %lu ms gap filled (%lu silent frames)", track.stationKey, (unsigned long)gapMs, (unsigned long)frames);
}

// ---------------------------------------------------------------- stations (source task)
void rewindStopRecording() {
  RadioRewind& rewind = radioRewind;
  if (!rewind.recording) return;
  rewind.recordFile.close();
  rewind.recording = false;
  rewind.stopAtTotal = 0;
  rewind.recordingNow = false;
  logf(LEVEL_INFO, "REWIND", "recording %s: %lu bytes", rewind.recordPath, (unsigned long)rewind.recordedBytes.load());
}

// The stream stopped (another station, another app, the engine stopping): flush and close, keep the track for 15 s.
void rewindSuspend() {
  RadioRewind& rewind = radioRewind;
  if (!rewind.active) return;
  rewindFlush();
  rewindStopRecording();
  rewind.file.close();
  rewind.active = false;
  rewind.shifted = false;
  rewind.behindSeconds = 0;
  rewind.ready = false;
  free(rewind.stage); rewind.stage = nullptr; rewind.staged = 0;
  if (rewind.current >= 0) rewind.tracks[rewind.current].lastWriteMs = millis();
}

void rewindHousekeeping();
// A radio stream for stationKey just opened. Empty key (a podcast): no rewind.
void rewindBeginStation(const char* stationKey) {
  RadioRewind& rewind = radioRewind;
  rewindSuspend();
  // requests from before this station never carry over to it
  rewind.requestBackSeconds = 0; rewind.requestLive = false; rewind.requestRecordStart = false; rewind.requestRecordStop = false;
  if (!stationKey || !stationKey[0] || !sdCardMounted) return;
  // First delete what's too old. When connecting took longer than that, this station's own old file is among it, and deleting
  // it later would take the new file with it (they have the same name).
  rewindHousekeeping();
  uint32_t now = millis();
  int slot = -1;
  for (int index = 0; index < 2; ++index)
    if (rewind.tracks[index].exists && !strcmp(rewind.tracks[index].stationKey, stationKey)) slot = index;
  bool resumed = slot >= 0;
  if (!resumed) {
    // a new station: the other slot (not the one just playing) gets it; whatever was there goes
    slot = rewind.current < 0 ? 0 : 1 - rewind.current;
    rewindDeleteTrack(rewind.tracks[slot]);
    RewindTrack& track = rewind.tracks[slot];
    snprintf(track.stationKey, sizeof(track.stationKey), "%s", stationKey);
    snprintf(track.path, sizeof(track.path), "%s/%08lx.mp3", REWIND_FOLDER, (unsigned long)rewindHashOf(stationKey));
    SD.mkdir("/deckos/radio");
    SD.mkdir(REWIND_FOLDER);
    SD.remove(track.path);
  }
  RewindTrack& track = rewind.tracks[slot];
  rewind.file = SD.open(track.path, resumed ? "r+" : "w+");
  rewind.stage = (uint8_t*)malloc(REWIND_STAGE_BYTES);
  if (!rewind.file || !rewind.stage) {
    logf(LEVEL_WARN, "REWIND", "can't keep a rewind for %s (%s)", stationKey, rewind.file ? "no memory" : "can't open the file");
    if (rewind.file) rewind.file.close();
    free(rewind.stage); rewind.stage = nullptr;
    return;
  }
  track.exists = true;
  rewind.current = slot;
  rewind.active = true;
  rewind.staged = 0;
  rewind.lastFlushMs = now;
  if (resumed) rewindFillGap(track, now - track.lastWriteMs);
  track.lastWriteMs = now;
  rewind.ready = track.capacityBytes != 0;
  logf(LEVEL_INFO, "REWIND", "%s %s", resumed ? "back to" : "new rewind for", stationKey);
}

// ---------------------------------------------------------------- reading (source task)
// Timeshift: fills the decode ring from the file at readTotal. Returns bytes added.
size_t rewindFeedRing(ByteRing& ring) {
  RadioRewind& rewind = radioRewind;
  if (!rewind.active || !rewind.shifted || rewind.current < 0) return 0;
  RewindTrack& track = rewind.tracks[rewind.current];
  if (rewind.readTotal < track.oldest()) rewind.readTotal = track.oldest();   // overwritten meanwhile
  if (rewind.readTotal >= track.totalWritten) {
    if (rewind.staged) rewindFlush();
    if (rewind.readTotal >= track.totalWritten) return 0;
  }
  uint8_t buffer[512];
  size_t want = min((size_t)(track.totalWritten - rewind.readTotal), min(sizeof(buffer), ring.freeSpace()));
  uint32_t offset = (uint32_t)(rewind.readTotal % track.capacityBytes);
  want = min(want, (size_t)(track.capacityBytes - offset));
  if (!want || !rewind.file.seek(offset)) return 0;
  int got = rewind.file.read(buffer, want);
  if (got <= 0) return 0;
  ring.write(buffer, got);
  rewind.readTotal += got;
  return got;
}

// Recording: copy from the file into the recording, a few KB per call (history first, then whatever's new).
void rewindCopyToRecording() {
  RadioRewind& rewind = radioRewind;
  if (!rewind.recording || rewind.current < 0) return;
  RewindTrack& track = rewind.tracks[rewind.current];
  if (rewind.copyTotal < track.oldest()) rewind.copyTotal = track.oldest();
  uint8_t buffer[512];
  uint64_t copyUntil = rewind.stopAtTotal ? rewind.stopAtTotal : track.totalWritten;
  for (int pass = 0; pass < 16 && rewind.copyTotal < copyUntil; ++pass) {
    uint32_t offset = (uint32_t)(rewind.copyTotal % track.capacityBytes);
    size_t want = min((size_t)(copyUntil - rewind.copyTotal), min(sizeof(buffer), (size_t)(track.capacityBytes - offset)));
    if (!rewind.file.seek(offset)) break;
    int got = rewind.file.read(buffer, want);
    if (got <= 0) break;
    if (rewind.recordFile.write(buffer, got) != (size_t)got) { logf(LEVEL_ERROR, "REWIND", "recording write failed"); rewindStopRecording(); return; }
    rewind.copyTotal += got;
    rewind.recordedBytes += got;
  }
}

// ---------------------------------------------------------------- the source task's turn
// Handles the screen's requests; parkAndClear() drops what the decoder has buffered (a jump in time).
template <typename ParkAndClear, typename Resume>
void rewindService(ParkAndClear parkAndClear, Resume resume) {
  RadioRewind& rewind = radioRewind;
  if (!rewind.active || rewind.current < 0) { rewind.requestBackSeconds = 0; rewind.requestLive = false; return; }
  RewindTrack& track = rewind.tracks[rewind.current];
  if (rewind.staged && millis() - rewind.lastFlushMs >= REWIND_FLUSH_MS) rewindFlush();
  int backSeconds = rewind.requestBackSeconds.exchange(0);
  if (backSeconds && track.capacityBytes) {
    rewindFlush();
    uint64_t from = rewind.shifted ? rewind.readTotal : track.totalWritten;
    uint64_t back = (uint64_t)backSeconds * track.bytesPerSecond;
    uint64_t target = from > back ? from - back : 0;
    uint64_t oldest = track.oldest() + track.bytesPerSecond;      // a second of margin: that part is about to be overwritten
    if (target < oldest) target = min(oldest, track.totalWritten);
    if (parkAndClear()) {
      rewind.readTotal = target;
      rewind.shifted = true;
      resume();
    }
  }
  if (rewind.requestLive.exchange(false) && rewind.shifted) {
    // "live" = 2 s behind the newest byte, still from the file: switching back to the network left the decoder with
    // nothing buffered (measured: ~90 underruns), because the stream had been read ahead while rewound
    rewindFlush();
    uint64_t cushion = 2ull * track.bytesPerSecond;
    if (parkAndClear()) {
      rewind.readTotal = track.totalWritten > cushion ? track.totalWritten - cushion : 0;
      resume();
    }
  }
  if (rewind.requestRecordStart.exchange(false) && track.capacityBytes) {
    rewindFlush();
    rewindStopRecording();
    rewind.recordFile = SD.open(rewind.recordPath, FILE_WRITE);
    if (rewind.recordFile) {
      rewind.recording = true;
      rewind.copyTotal = track.oldest() + track.bytesPerSecond;   // from (almost) 60 s ago
      if (rewind.copyTotal > track.totalWritten) rewind.copyTotal = 0;
      rewind.recordedBytes = 0;
      rewind.recordBytesPerSecond = track.bytesPerSecond;
      rewind.recordingNow = true;
      logf(LEVEL_INFO, "REWIND", "recording %s from %lu s back", rewind.recordPath,
           (unsigned long)((track.totalWritten - rewind.copyTotal) / max<uint32_t>(1u, track.bytesPerSecond)));
    } else logf(LEVEL_ERROR, "REWIND", "can't create %s", rewind.recordPath);
  }
  // stop: the copy was still catching up with 60 s of history (a recording came out 11 s short), so finish copying
  // everything that had arrived when R was pressed, then close (the screen waits for recordingNow to drop)
  if (rewind.requestRecordStop.exchange(false) && rewind.recording) { rewindFlush(); rewind.stopAtTotal = track.totalWritten; }
  rewindCopyToRecording();
  if (rewind.recording && rewind.stopAtTotal && rewind.copyTotal >= rewind.stopAtTotal) rewindStopRecording();
  // status
  uint64_t live = track.totalWritten + rewind.staged;
  rewind.behindSeconds = rewind.shifted && track.bytesPerSecond ? (uint32_t)((live - rewind.readTotal) / track.bytesPerSecond) : 0;
  rewind.bufferedSeconds = track.bytesPerSecond ? (uint32_t)((track.totalWritten - track.oldest()) / track.bytesPerSecond) : 0;
}

// Deletes the tracks nobody needs any more. Source task while the engine runs, the screen when it doesn't.
void rewindHousekeeping() {
  RadioRewind& rewind = radioRewind;
  uint32_t now = millis();
  for (int index = 0; index < 2; ++index) {
    RewindTrack& track = rewind.tracks[index];
    bool inUse = rewind.active && index == rewind.current;
    if (track.exists && !inUse && now - track.lastWriteMs >= REWIND_KEEP_MS) {
      rewindDeleteTrack(track);
      if (index == rewind.current) rewind.current = -1;
    }
  }
}

// ---------------------------------------------------------------- the screen's side
bool rewindIsReady() { return radioRewind.active && radioRewind.ready.load(); }
void rewindRequestBack(int seconds) { radioRewind.requestBackSeconds += seconds; }
void rewindRequestLive() { radioRewind.requestLive = true; }
bool rewindStartRecording(const String& path) {
  if (!rewindIsReady()) return false;
  snprintf(radioRewind.recordPath, sizeof(radioRewind.recordPath), "%s", path.c_str());
  radioRewind.requestRecordStart = true;
  return true;
}
void rewindStopRecordingRequest() { radioRewind.requestRecordStop = true; }
