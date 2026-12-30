// =====================================================================
//  DeckOS's own audio engine. It takes up to about 64 KB while it runs (measured):
//
//    source task (core 0, next to Wi-Fi)  --bytes-->  ByteRing  --bytes-->  decode task (core 0, away from the UI)
//      handles requestAudio(), opens the        one writer,        minimp3 (Mp3StreamDecoder) -> speaker
//      built-in tone / an SD file / a stream,   one reader         (engine_speaker_output.h); the I2S write
//      and keeps the ring topped up                                 blocks, which paces it in forward playback.
//    A restart: the source task parks the decoder (decoderMayRun / decoderParked), resets everything, opens the new
//    source, then lets the decoder run again. (Two tasks on purpose: with one, every SD read
//    and reconnect would hold up the decoding.)
//
//  The apps use the API in audio_output.h (requestAudio, audioIsPlaying, audioCurrentSeconds, audioFinished, ...);
//  it sends the calls here.
//  Everything is allocated in newEngineStart() and freed in newEngineStop().
// =====================================================================
#pragma once
#include "core.h"
#include "audio_output.h"
#include "byte_ring.h"
#include "mp3_stream_decoder.h"
#include "engine_speaker_output.h"
#include "test_tone_mp3.h"
#include "engine_network_source.h"
#include "mp3_file_info.h"
#include "ad_intro.h"
#include "tape_playback.h"
#include <algorithm>
#include <atomic>

static const size_t NEW_ENGINE_RING_BYTES = 16 * 1024;        // http streams: ~1 s at 128 kbps against Wi-Fi gaps
// SD files and the built-in tone: an SD read stalls for tens of ms, not seconds, so 8 KB (0.2 s at 320 kbps, 0.5 s at 128)
// is plenty and saves 8 KB while music, podcasts from SD and recordings play.
static const size_t NEW_ENGINE_RING_BYTES_FILE = 8 * 1024;
static const size_t NEW_ENGINE_WINDOW_BYTES = 3072;   // > 2 max-size frames (1441 B at 320 kbps / 32 kHz)
static const uint32_t NEW_ENGINE_DECODE_STACK = 20 * 1024;   // minimp3 frame decode: peak 17.5 KB measured
static constexpr UBaseType_t NEW_ENGINE_DECODE_PRIORITY = 10;
static constexpr UBaseType_t NEW_ENGINE_SOURCE_PRIORITY = 5;
static constexpr UBaseType_t NEW_ENGINE_REVERSE_PRIORITY = 4;   // source must be able to feed the speaker during rewind
static const uint32_t NEW_ENGINE_SOURCE_STACK = 8192;   // network + TLS + lwIP send: peak 6.0 KB seen on https (660 of 6656 free)
// https needs ~40 KB of mbedTLS buffers (16 KB records, precompiled), so an https stream gets a smaller ring.
static const size_t NEW_ENGINE_RING_BYTES_HTTPS = 6 * 1024;   // ~0.4 s at 128 kbps
static const char* const BUILT_IN_TONE_SOURCE = "builtin:tone";
static const char* const CONNECTION_LOST = "Connection lost. Enter carries on";

enum NewEngineSource : uint8_t { NEW_SOURCE_NONE, NEW_SOURCE_TONE, NEW_SOURCE_FILE, NEW_SOURCE_STREAM };

struct ReverseTapeBlock {
  uint32_t startByte = 0;
  uint16_t samples = 0;
  std::atomic<bool> ready{false};
};

struct NewAudioEngine {
  ByteRing ring;
  Mp3StreamDecoder decoder;
  uint8_t* window = nullptr;
  size_t windowLength = 0;
  int16_t* pcm = nullptr;
  TaskHandle_t decodeTask = nullptr, sourceTask = nullptr;
  std::atomic<bool> running{false}, exitRequested{false};
  std::atomic<bool> decoderMayRun{false}, decoderParked{true};   // the source task parks the decoder for a restart
  std::atomic<bool> decoderStopped{true};
  std::atomic<int> tasksAlive{0};
  std::atomic<bool> decoding{false}, paused{false}, sourceFinished{true};
  NewEngineSource source = NEW_SOURCE_NONE;
  File file;
  size_t toneOffset = 0;
  uint64_t samplesPlayed = 0;
  uint32_t sampleRate = 0;
  std::atomic<uint32_t> stallsWhilePlaying{0};
  uint32_t firstSoundMs = 0, finishedMs = 0;
  uint32_t lastResumeMs = 0;       // first sound after the decoder was parked (a start or a seek)
  Mp3FileInfo fileInfo;            // the open SD file's length / seek table
  // a PCM WAV file (the recorder's voice memos, radio recordings): no decoder, the samples go straight out
  uint16_t wavChannels = 0;        // 0 = MP3
  uint32_t streamBitrateKbps = 0;  // a podcast stream's bitrate (first frame): its length and where a seek lands
  uint32_t wavRate = 0, wavDataStart = 0, wavDataBytes = 0;
  uint32_t freeHeapBeforeStart = 0;
  uint32_t fileDecodeOffset = 0, fileBytes = 0;
  uint32_t tapePhase = 0, forwardTapeSpeed = TAPE_ONE;
  std::atomic<bool> tapeReversing{false};   // decoder prepares blocks, source task owns the speaker
  ReverseTapeBlock reverseBlocks[2];
  uint32_t reverseReadOffset = 0;
  uint8_t reverseFill = 0, reversePlay = 0;
  int16_t lastTapeSample = 0;
  bool joinTapeToForward = false;
};
NewAudioEngine newEngine;

bool streamOpenCancelled() {
  AudioRequestType request = pendingAudioRequest.load();
  return newEngine.exitRequested.load() || request == AUDIO_REQUEST_STOP ||
         request == AUDIO_REQUEST_STREAM || request == AUDIO_REQUEST_FILE;
}

// ---------------------------------------------------------------- restarts (source task, decoder parked)
// Stops the decoder touching the ring/window/decoder. seq_cst on both flags: once the source task sees decoderParked after
// clearing decoderMayRun, the decoder's next check sees decoderMayRun == false before it touches anything.
bool newEngineParkDecoder() {
  newEngine.decoderMayRun = false;
  uint32_t waitStartMs = millis();
  while (!newEngine.decoderParked.load() && millis() - waitStartMs < 1000) vTaskDelay(pdMS_TO_TICKS(2));
  if (!newEngine.decoderParked.load()) { logf(LEVEL_ERROR, "ENGINE", "decoder didn't park in 1 s"); return false; }
  return true;
}

// Drop what's playing and all buffered bytes. Only with the decoder parked.
void newEngineRestart() {
  newEngine.ring.clear();
  newEngine.windowLength = 0;
  newEngine.decoder.reset();
  newEngine.samplesPlayed = 0;
  newEngine.decoding = false;
  if (newEngine.file) newEngine.file.close();
  if (newEngine.source == NEW_SOURCE_STREAM) { rewindSuspend(); closeNetworkStream(); }
  std::string().swap(networkStream.currentUrl);
  newEngine.source = NEW_SOURCE_NONE;
  newEngine.sourceFinished = true;
  newEngine.toneOffset = 0;
  newEngine.paused = false;
  audioIsPaused = false;
  audioDecodedFrames.store(false);
  newEngine.fileInfo = Mp3FileInfo();
  newEngine.wavChannels = 0;
  newEngine.streamBitrateKbps = 0;
  newEngine.tapeReversing = false;
  newEngine.tapePhase = 0;
  newEngine.forwardTapeSpeed = TAPE_ONE;
  newEngine.lastTapeSample = 0;
  newEngine.joinTapeToForward = false;
}

// A RIFF/WAVE file: finds "fmt " (PCM, 16-bit, 1-2 channels) and "data". Source task, decoder parked (borrows the window).
// Returns false if it isn't a WAV; sets audioLastInfo and returns false with wavChannels 0 for a WAV it can't play.
bool newEngineReadWavInfo(bool& isWav) {
  File& file = newEngine.file;
  uint8_t* buffer = newEngine.window;
  file.seek(0);
  size_t got = file.read(buffer, 512);
  isWav = got >= 12 && memcmp(buffer, "RIFF", 4) == 0 && memcmp(buffer + 8, "WAVE", 4) == 0;
  if (!isWav) { file.seek(0); return false; }
  uint16_t format = 0, channels = 0, bits = 0; uint32_t rate = 0, dataStart = 0, dataBytes = 0;
  size_t position = 12;
  while (position + 8 <= got) {
    uint32_t chunkSize = buffer[position + 4] | (buffer[position + 5] << 8) | (buffer[position + 6] << 16) | ((uint32_t)buffer[position + 7] << 24);
    if (memcmp(buffer + position, "fmt ", 4) == 0 && position + 24 <= got) {
      format = buffer[position + 8] | (buffer[position + 9] << 8);
      channels = buffer[position + 10] | (buffer[position + 11] << 8);
      rate = buffer[position + 12] | (buffer[position + 13] << 8) | (buffer[position + 14] << 16) | ((uint32_t)buffer[position + 15] << 24);
      bits = buffer[position + 22] | (buffer[position + 23] << 8);
    } else if (memcmp(buffer + position, "data", 4) == 0) {
      dataStart = (uint32_t)position + 8; dataBytes = chunkSize; break;
    }
    if (chunkSize > got) break;   // junk, and adding it could even bring us back to where we were
    position += 8 + chunkSize + (chunkSize & 1);
  }
  uint32_t fileSize = (uint32_t)file.size();
  if (dataStart && (dataBytes == 0 || dataBytes > fileSize - dataStart)) dataBytes = fileSize - dataStart;   // header never finished, or a stream saved with "size unknown"
  if (format != 1 || bits != 16 || channels < 1 || channels > 2 || rate < 8000 || rate > 48000 || !dataStart) {
    logf(LEVEL_WARN, "ENGINE", "WAV DeckOS can't play: format %u, %u bit, %u ch, %lu Hz", format, bits, channels, (unsigned long)rate);
    snprintf(audioLastInfo, sizeof(audioLastInfo), "Only 16-bit PCM WAV files play");
    return false;
  }
  newEngine.wavChannels = channels; newEngine.wavRate = rate;
  newEngine.wavDataStart = dataStart; newEngine.wavDataBytes = dataBytes;
  audioDurationSeconds = dataBytes / (rate * channels * 2);
  file.seek(dataStart);
  return true;
}

// The ring is sized per source and only exists while one is open: a stream gets it AFTER its connection is up, so the TLS
// handshake doesn't have to squeeze around it (and no 16 KB block is freed and replaced by a 6 KB one: less fragmentation).
// Only the audio task touches the ring, and nothing reads it while no source is open.
bool newEngineSizeRing(size_t wantedBytes) {
  if (newEngine.ring.capacity() == wantedBytes) return true;
  newEngine.ring.end();
  uint32_t heapBeforeRing = ESP.getFreeHeap();
  if (newEngine.ring.begin(wantedBytes)) {
    logf(LEVEL_DEBUG, "ENGINE", "ring cost %ld bytes", (long)heapBeforeRing - (long)ESP.getFreeHeap());
    return true;
  }
  if (wantedBytes > NEW_ENGINE_RING_BYTES_HTTPS && newEngine.ring.begin(NEW_ENGINE_RING_BYTES_HTTPS)) {
    logf(LEVEL_WARN, "ENGINE", "only room for a %u KB ring", (unsigned)(NEW_ENGINE_RING_BYTES_HTTPS / 1024));
    return true;
  }
  snprintf(audioLastInfo, sizeof(audioLastInfo), "No memory for the sound buffer");
  logf(LEVEL_ERROR, "ENGINE", "no memory for a %u byte ring (%luK free, biggest %luK)", (unsigned)wantedBytes,
       (unsigned long)(ESP.getFreeHeap() / 1024), (unsigned long)(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) / 1024));
  return false;
}

// The file's length and seek table, from its first bytes and frames sampled at 25/50/75 %. Runs in the source task with
// the decoder parked, so it borrows the decoder's window as its read buffer. Leaves the file at the first frame.
void newEngineReadFileInfo() {
  File& file = newEngine.file;
  uint32_t fileSize = (uint32_t)file.size();
  uint8_t* buffer = newEngine.window;
  file.seek(0);
  size_t got = file.read(buffer, NEW_ENGINE_WINDOW_BYTES);
  uint32_t tagSize = (uint32_t)id3v2TagSize(buffer, got);
  if (tagSize && tagSize < fileSize) { file.seek(tagSize); got = file.read(buffer, NEW_ENGINE_WINDOW_BYTES); }
  else tagSize = 0;
  if (!parseMp3FileInfo(buffer, got, tagSize, fileSize, newEngine.fileInfo)) {
    logf(LEVEL_WARN, "ENGINE", "no MP3 frame in the first %u bytes: length unknown, no seeking", (unsigned)got);
    file.seek(0);
    return;
  }
  mp3SampleFrames(buffer, got, newEngine.fileInfo);
  for (int quarter = 1; quarter <= 3 && !newEngine.fileInfo.durationFromHeader; ++quarter) {
    file.seek(newEngine.fileInfo.dataStart + newEngine.fileInfo.dataBytes / 4 * quarter);
    got = file.read(buffer, NEW_ENGINE_WINDOW_BYTES);
    mp3SampleFrames(buffer, got, newEngine.fileInfo);
  }
  mp3FinishDuration(newEngine.fileInfo);
  audioDurationSeconds = (uint32_t)(newEngine.fileInfo.durationSeconds + 0.5f);
  file.seek(newEngine.fileInfo.dataStart);
}

// The source gave out before its end. The apps then keep the place instead of calling it finished.
void newEngineCutOff(const char* why) {
  snprintf(audioLastInfo, sizeof(audioLastInfo), "%s", why);
  audioCutOff = true;
}

// A podcast episode streamed from a web server: reopen at the byte for `seconds` with an HTTP Range request.
void newEngineSeekStream(int seconds) {
  if (networkStream.isLiveStream || !newEngine.streamBitrateKbps || networkStream.totalBytes <= 0) {
    logf(LEVEL_INFO, "ENGINE", "can't seek a live stream");
    return;
  }
  uint64_t offset = (uint64_t)seconds * newEngine.streamBitrateKbps * 125;
  if (offset >= (uint64_t)networkStream.totalBytes) offset = networkStream.totalBytes > 65536 ? networkStream.totalBytes - 65536 : 0;
  bool wasRunning = newEngine.decoderMayRun.load();
  if (!newEngineParkDecoder()) { newEngine.decoderMayRun = wasRunning; return; }
  newEngine.ring.clear();
  newEngine.windowLength = 0;
  newEngine.decoder.reset();
  networkStream.rangeStart = (uint32_t)offset;
  char failure[96] = "";
  int result = 0;
  for (int hop = 0; hop < 4 && result == 0; ++hop) result = openOneStreamHop(failure, sizeof(failure));
  bool honored = result == 1 && networkStream.lastRangeHonored;
  uint32_t landedSeconds = honored || result != 1 ? seconds : 0;   // a server that ignores Range starts from the beginning again
  if (result == 1 && !honored) networkStream.rangeStart = 0;
  uint32_t rate = newEngine.sampleRate ? newEngine.sampleRate : 44100;
  newEngine.samplesPlayed = (uint64_t)landedSeconds * rate;
  audioCurrentSeconds = landedSeconds;
  newEngine.sourceFinished = result != 1;
  audioFinished = false;
  logf(result == 1 ? LEVEL_INFO : LEVEL_ERROR, "ENGINE", "seek stream to %d s = byte %lu of %lld: %s", seconds, (unsigned long)offset,
       (long long)networkStream.totalBytes, result != 1 ? failure : honored ? "206" : "server ignored Range, from the start");
  audioCutOff = false;
  if (result != 1) { closeNetworkStream(); newEngineCutOff(CONNECTION_LOST); }
  if (wasRunning || newEngine.decoding.load()) newEngine.decoderMayRun = true;
}

// A seek in the open SD file (source task), or in a podcast stream.
void newEngineSeek(int seconds) {
  if (newEngine.source == NEW_SOURCE_STREAM) { newEngineSeekStream(seconds < 0 ? 0 : seconds); return; }
  if (newEngine.source != NEW_SOURCE_FILE || (!newEngine.fileInfo.valid && !newEngine.wavChannels)) {
    logf(LEVEL_INFO, "ENGINE", "can't seek this source");
    return;
  }
  if (seconds < 0) seconds = 0;
  if (audioDurationSeconds && (uint32_t)seconds >= audioDurationSeconds) seconds = (int)audioDurationSeconds - 1;
  bool wasRunning = newEngine.decoderMayRun.load();
  if (!newEngineParkDecoder()) { newEngine.decoderMayRun = wasRunning; return; }
  uint32_t offset = newEngine.wavChannels
      ? newEngine.wavDataStart + (uint32_t)seconds * newEngine.wavRate * newEngine.wavChannels * 2
      : mp3SeekOffset(newEngine.fileInfo, (float)seconds);
  bool moved = newEngine.file.seek(offset);
  if (moved) newEngine.fileDecodeOffset = offset;
  newEngine.ring.clear();
  newEngine.windowLength = 0;
  newEngine.decoder.reset();
  uint32_t rate = newEngine.sampleRate ? newEngine.sampleRate : newEngine.wavChannels ? newEngine.wavRate : newEngine.fileInfo.sampleRate;
  newEngine.samplesPlayed = (uint64_t)seconds * rate;
  audioCurrentSeconds = (uint32_t)seconds;
  newEngine.sourceFinished = !moved;
  audioFinished = false;
  logf(LEVEL_INFO, "ENGINE", "seek to %d s = byte %lu of %lu%s", seconds, (unsigned long)offset, (unsigned long)newEngine.file.size(),
       newEngine.fileInfo.hasSeekTable ? " (seek table)" : "");
  if (wasRunning || newEngine.decoding.load()) newEngine.decoderMayRun = true;
}

bool newEngineOpenSource(AudioRequestType request, const char* sourceText) {
  if (request != AUDIO_REQUEST_STREAM) pendingRewindStationKey[0] = 0;
  uint32_t introMuteMs = pendingIntroMuteMs.exchange(0);
  audioIntroMuteMs = request == AUDIO_REQUEST_STREAM ? introMuteMs : 0;
  audioStreamTitle[0] = 0; audioLastInfo[0] = 0; audioTagTitle[0] = 0; audioTagArtist[0] = 0;
  audioConnectFailed = false; audioFinished = false; audioRefusedAac = false; audioCutOff = false;
  audioCurrentSeconds = 0; audioDurationSeconds = 0;
  newEngine.firstSoundMs = newEngine.finishedMs = 0;
  clearScope();
  if (request == AUDIO_REQUEST_FILE && strcmp(sourceText, BUILT_IN_TONE_SOURCE) == 0) {
    if (!newEngineSizeRing(NEW_ENGINE_RING_BYTES_FILE)) return false;
    newEngine.source = NEW_SOURCE_TONE;
    audioDurationSeconds = 2;
    logf(LEVEL_INFO, "ENGINE", "play the built-in tone");
    return true;
  }
  if (request == AUDIO_REQUEST_FILE) {
    String lowerName = sourceText; lowerName.toLowerCase();
    if (lowerName.endsWith(".m4a") || lowerName.endsWith(".aac") || lowerName.endsWith(".mp4")) {
      audioRefusedAac = true;
      snprintf(audioLastInfo, sizeof(audioLastInfo), "AAC file - DeckOS plays MP3 only");
      return false;
    }
    if (!newEngineSizeRing(NEW_ENGINE_RING_BYTES_FILE)) return false;
    newEngine.file = SD.open(sourceText, FILE_READ);
    if (!newEngine.file) { logf(LEVEL_ERROR, "ENGINE", "can't open %s", sourceText); snprintf(audioLastInfo, sizeof(audioLastInfo), "Can't open the file"); return false; }
    newEngine.source = NEW_SOURCE_FILE;
    newEngine.fileBytes = (uint32_t)newEngine.file.size();
    bool isWav = false;
    if (newEngineReadWavInfo(isWav)) {
      newEngine.fileDecodeOffset = newEngine.wavDataStart;
      logf(LEVEL_INFO, "ENGINE", "play WAV %s (%lu Hz, %u ch, %lu s)", sourceText, (unsigned long)newEngine.wavRate,
           (unsigned)newEngine.wavChannels, (unsigned long)audioDurationSeconds);
      return true;
    }
    if (isWav) { newEngine.file.close(); newEngine.source = NEW_SOURCE_NONE; return false; }
    newEngineReadFileInfo();
    newEngine.fileDecodeOffset = newEngine.file.position();
    logf(LEVEL_INFO, "ENGINE", "play file %s (%lu bytes, %lu s%s, %lu Hz)", sourceText, (unsigned long)newEngine.file.size(),
         (unsigned long)audioDurationSeconds, newEngine.fileInfo.durationFromHeader ? " from its header" : "",
         (unsigned long)newEngine.fileInfo.sampleRate);
    return true;
  }
  logf(LEVEL_INFO, "ENGINE", "open stream from %s", WebsiteName(sourceText).text);
  newEngine.ring.end();   // connect first, then take the ring
  if (!openNetworkStream()) return false;
  bool https = networkStream.isHttps;
  if (!newEngineSizeRing(https ? NEW_ENGINE_RING_BYTES_HTTPS : NEW_ENGINE_RING_BYTES)) { closeNetworkStream(); return false; }
  // the radio's rewind (a podcast leaves the key empty: no rewind)
  char rewindKey[sizeof(pendingRewindStationKey)];
  snprintf(rewindKey, sizeof(rewindKey), "%s", pendingRewindStationKey);
  pendingRewindStationKey[0] = 0;
  rewindBeginStation(rewindKey);
  logf(LEVEL_INFO, "ENGINE", "ring %u KB, %luK free, biggest %luK", (unsigned)(newEngine.ring.capacity() / 1024),
       (unsigned long)(ESP.getFreeHeap() / 1024), (unsigned long)(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) / 1024));
  logf(LEVEL_INFO, "ENGINE", "source task stack: %lu of %lu bytes never used", (unsigned long)uxTaskGetStackHighWaterMark(nullptr),
       (unsigned long)NEW_ENGINE_SOURCE_STACK);
  newEngine.source = NEW_SOURCE_STREAM;
  return true;
}

// Moves bytes from the current source into the ring. Returns true if it did anything.
bool newEngineFeedRing() {
  size_t room = newEngine.ring.freeSpace();
  // rewound: the stream goes only to the rewind file, so keep reading it however full the decode ring is (the ring is
  // fed from the file); waiting on the ring stopped the live stream and playback caught up with it and stalled
  bool streamToRewindOnly = newEngine.source == NEW_SOURCE_STREAM && radioRewind.shifted;
  if ((room < 512 && !streamToRewindOnly) || newEngine.sourceFinished.load()) return false;
  uint8_t block[1024];
  size_t wanted = room < sizeof(block) ? room : sizeof(block);
  size_t got = 0;
  if (newEngine.source == NEW_SOURCE_TONE) {
    size_t left = TEST_TONE_MP3_BYTES - newEngine.toneOffset;
    got = wanted < left ? wanted : left;
    memcpy(block, testToneMp3 + newEngine.toneOffset, got);   // flash -> stack -> ring
    newEngine.toneOffset += got;
    if (newEngine.toneOffset >= TEST_TONE_MP3_BYTES) newEngine.sourceFinished = true;
  } else if (newEngine.source == NEW_SOURCE_FILE) {
    int read = newEngine.file.read(block, wanted);
    got = read > 0 ? (size_t)read : 0;
    if (read <= 0) {
      if (newEngine.file.position() < newEngine.fileBytes) newEngineCutOff("The SD card stopped. Enter tries again");
      newEngine.sourceFinished = true;
    }
  } else if (newEngine.source == NEW_SOURCE_STREAM) {
    int added = feedRingFromNetwork(newEngine.ring);   // writes straight into the ring
    if (added < 0) {
      // the server's last bytes may be a tag, so a little less than everything counts as the end
      if (networkStream.totalBytes > 0 && networkStream.rangeStart + networkStream.connectionBytes + 4096 < (uint64_t)networkStream.totalBytes)
        newEngineCutOff(CONNECTION_LOST);
      newEngine.sourceFinished = true; closeNetworkStream(); return false; }
    return added > 0;
  }
  if (got) newEngine.ring.write(block, got);
  return got > 0;
}

void newEngineHandleRequest() {
  portENTER_CRITICAL(&audioRequestLock);
  AudioRequestType request = pendingAudioRequest.exchange(AUDIO_REQUEST_NONE);
  if (request == AUDIO_REQUEST_STREAM || request == AUDIO_REQUEST_FILE)
    memcpy(plainHttpUrl, pendingAudioSource, AUDIO_SOURCE_CAPACITY);
  portEXIT_CRITICAL(&audioRequestLock);
  if (request == AUDIO_REQUEST_NONE) return;
  switch (request) {
    case AUDIO_REQUEST_STREAM:
    case AUDIO_REQUEST_FILE: {
      if (!newEngineParkDecoder()) { audioConnectFailed = true; break; }
      newEngineRestart();
      audioConnecting = true;
      bool opened = newEngineOpenSource(request, plainHttpUrl);
      audioConnecting = false;
      if (streamOpenCancelled()) break;
      if (opened) {
        newEngine.sourceFinished = false;
        newEngine.decoderMayRun = true;
      } else if (engineResumeRetriesLeft.load() > 0) {
        logf(LEVEL_WARN, "ENGINE", "the station didn't open yet, trying again (%d left)", engineResumeRetriesLeft.load());
      } else audioConnectFailed = true;
      break;
    }
    case AUDIO_REQUEST_STOP: if (newEngineParkDecoder()) newEngineRestart(); break;
    case AUDIO_REQUEST_PAUSE_TOGGLE:
      newEngine.paused = !newEngine.paused.load();
      audioIsPaused = newEngine.paused.load();
      break;
    case AUDIO_REQUEST_SEEK: newEngineSeek(pendingSeekSeconds); break;
    default: break;
  }
}

// Decodes one frame if there's enough input and plays it. Returns true if it played something.
bool newEngineDecodeAndPlay(bool& soundStarted) {
  if (newEngine.windowLength < NEW_ENGINE_WINDOW_BYTES)
    newEngine.windowLength += newEngine.ring.read(newEngine.window + newEngine.windowLength, NEW_ENGINE_WINDOW_BYTES - newEngine.windowLength);
  if (newEngine.windowLength == 0) {
    if (newEngine.sourceFinished.load()) {
      if (newEngine.decoding.load()) { newEngine.decoding = false; newEngine.finishedMs = millis(); audioFinished = true; }
    } else if (soundStarted) newEngine.stallsWhilePlaying++;
    return false;
  }
  size_t consumed = 0;
  Mp3FrameInfo info;
  int samples;
  if (newEngine.wavChannels) {
    // PCM WAV: up to one MP3 frame's worth of samples straight from the window (little-endian 16-bit, like the chip)
    size_t frameBytes = (size_t)newEngine.wavChannels * 2;
    size_t frames = newEngine.windowLength / frameBytes;
    size_t maximumFrames = MP3_MAX_SAMPLES_PER_FRAME / newEngine.wavChannels;
    if (frames > maximumFrames) frames = maximumFrames;
    if (frames == 0) {   // less than one sample frame left
      if (newEngine.sourceFinished.load() && newEngine.ring.available() == 0) newEngine.windowLength = 0;
      return false;
    }
    memcpy(newEngine.pcm, newEngine.window, frames * frameBytes);
    consumed = frames * frameBytes;
    samples = (int)frames;
    info.sampleRate = (int)newEngine.wavRate; info.channels = newEngine.wavChannels;
    info.bitrateKbps = (int)(newEngine.wavRate * newEngine.wavChannels * 16 / 1000); info.frameBytes = (int)consumed;
  } else {
    samples = newEngine.decoder.decodeFrame(newEngine.window, newEngine.windowLength, consumed, newEngine.pcm, info);
  }
  if (consumed) {
    if (consumed > newEngine.windowLength) consumed = newEngine.windowLength;
    if (newEngine.source == NEW_SOURCE_FILE) newEngine.fileDecodeOffset += consumed;
    memmove(newEngine.window, newEngine.window + consumed, newEngine.windowLength - consumed);
    newEngine.windowLength -= consumed;
  } else if (samples <= 0) {
    // needs more input; if the source is done, what's left is a partial frame
    if (newEngine.sourceFinished.load() && newEngine.ring.available() == 0) newEngine.windowLength = 0;
    return false;
  }
  if (samples <= 0) return false;
  if ((uint32_t)info.sampleRate != newEngine.sampleRate) {
    newEngine.sampleRate = info.sampleRate;
    if (!speakerOutput.channel) {
      // only after an alert gave the port back (the engine opens it at start)
      if (!beginSpeakerOutput(info.sampleRate)) {
        // no memory for the DMA: say so instead of decoding into nothing
        snprintf(audioLastInfo, sizeof(audioLastInfo), "Not enough memory for the speaker");
        audioConnectFailed = true;
        newEngine.decoding = false;
        newEngine.sampleRate = 0;
        newEngine.decoderMayRun = false;           // parks; the app sees audioConnectFailed and stops or retries
        return false;
      }
    } else setSpeakerSampleRate(info.sampleRate);
    logf(LEVEL_INFO, "ENGINE", "%s %d Hz, %d ch, %d kbps", newEngine.wavChannels ? "WAV" : "MP3", info.sampleRate, info.channels, info.bitrateKbps);
    if (newEngine.source == NEW_SOURCE_STREAM && !newEngine.streamBitrateKbps && info.bitrateKbps > 0) {
      newEngine.streamBitrateKbps = (uint32_t)info.bitrateKbps;
      if (!networkStream.isLiveStream && networkStream.totalBytes > 0)
        audioDurationSeconds = (uint32_t)(networkStream.totalBytes * 8 / ((int64_t)info.bitrateKbps * 1000));
    }
  }
  // the ad intro: muted, then a 2 s fade, counted from this stream's first sound
  uint32_t introMuteMs = audioIntroMuteMs.load();
  float gain = introMuteMs && newEngine.firstSoundMs ? adIntroGain(millis() - newEngine.firstSoundMs, introMuteMs, 2000)
             : introMuteMs ? 0.0f : 1.0f;
  audioGainPermille.store((uint16_t)(gain * 1000));
  speakerOutput.volume = (uint8_t)(speakerVolume * gain);
  if (audioTapeDirection.load() > 0) newEngine.forwardTapeSpeed = forwardTapeSpeedAt(millis() - audioTapePressedAt.load());
  else if (newEngine.forwardTapeSpeed > TAPE_ONE)
    newEngine.forwardTapeSpeed = TAPE_ONE + (newEngine.forwardTapeSpeed - TAPE_ONE) * 3 / 4;
  size_t playedFrames = samples;
  int playedChannels = info.channels;
  if (newEngine.forwardTapeSpeed >= TAPE_ONE + 384 || newEngine.joinTapeToForward) {
    playedFrames = renderTapeBlock(newEngine.pcm, samples, info.channels, newEngine.pcm, samples,
                                   newEngine.forwardTapeSpeed, newEngine.tapePhase, false);
    playedChannels = 1;
  } else {
    newEngine.tapePhase = 0;
    newEngine.forwardTapeSpeed = TAPE_ONE;
  }
  if (newEngine.joinTapeToForward) {
    softenTapeJoin(newEngine.pcm, playedFrames, newEngine.lastTapeSample);
    newEngine.joinTapeToForward = false;
  }
  if (playedFrames) newEngine.lastTapeSample = tapeMonoSample(newEngine.pcm, playedFrames - 1, playedChannels);
  writeSpeakerOutput(newEngine.pcm, playedFrames, playedChannels, 200);
  if (!soundStarted) {               // first frame since the decoder was let run (a new source, or a seek)
    soundStarted = true;
    newEngine.lastResumeMs = millis();
    if (!newEngine.firstSoundMs) {
      newEngine.firstSoundMs = newEngine.lastResumeMs;
      speakerOutput.underruns.store(0);   // the queue was empty before the first audio; count from here
      newEngine.stallsWhilePlaying.store(0);
      audioDecodedFrames.store(true);
    }
  }
  newEngine.decoding = true;
  feedScope(newEngine.pcm, playedFrames * playedChannels, playedChannels == 2);
  // the radio recorder (radio_recording.h) listens to the decoded audio
  if (decodedPcmListener.load()) {
    decodedPcmCallbacks.fetch_add(1);
    DecodedPcmListener listener = decodedPcmListener.load();
    if (listener) listener(newEngine.pcm, (uint16_t)playedFrames, (uint8_t)playedChannels, (uint32_t)info.sampleRate);
    decodedPcmCallbacks.fetch_sub(1);
  }
  newEngine.samplesPlayed += samples;
  audioCurrentSeconds = (uint32_t)(newEngine.samplesPlayed / (newEngine.sampleRate ? newEngine.sampleRate : 1));
  return true;
}

size_t reverseBlockCapacity() { return newEngine.ring.capacity() / (2 * sizeof(int16_t)); }

int16_t* reverseBlockSamples(uint8_t slot) {
  return reinterpret_cast<int16_t*>(newEngine.ring.scratchWhileParked()) + slot * reverseBlockCapacity();
}

uint32_t reverseSampleRate() { return newEngine.wavChannels ? newEngine.wavRate : newEngine.fileInfo.sampleRate; }

size_t reverseDecimation() { return reverseSampleRate() > 24000 ? 2 : 1; }

bool reverseDecodeRequested() {
  return newEngine.decoderMayRun.load() && !newEngine.exitRequested.load() &&
         !holdAudioForAlert.load() && audioTapeDirection.load() < 0;
}

bool prepareReverseWav(ReverseTapeBlock& block, int16_t* pcm, uint32_t cursor) {
  size_t decimation = reverseDecimation(), frameBytes = sizeof(int16_t) * newEngine.wavChannels;
  size_t frames = min<size_t>(reverseBlockCapacity(), (cursor - newEngine.wavDataStart) / (frameBytes * decimation));
  uint32_t start = cursor - frames * frameBytes * decimation;
  if (!frames || !newEngine.file.seek(start)) return false;
  for (size_t offset = 0; offset < frames;) {
    if (!reverseDecodeRequested()) return false;
    size_t count = min(frames - offset, NEW_ENGINE_WINDOW_BYTES / (frameBytes * decimation));
    size_t bytes = count * frameBytes * decimation;
    if (newEngine.file.read(newEngine.window, bytes) != bytes) return false;
    const auto* input = reinterpret_cast<const int16_t*>(newEngine.window);
    for (size_t index = 0; index < count; ++index) {
      int32_t sample = tapeMonoSample(input, index * decimation, newEngine.wavChannels);
      if (decimation == 2) sample = (sample + tapeMonoSample(input, index * 2 + 1, newEngine.wavChannels)) / 2;
      pcm[offset + index] = sample;
    }
    offset += count;
  }
  block.startByte = start;
  block.samples = frames;
  return true;
}

constexpr size_t REVERSE_MP3_MAX_SLOTS = 8;

// Prime the MP3 reservoir and synthesis state before collecting the frames to play.
bool readReverseMp3Block(ReverseTapeBlock& block, int16_t* pcm, uint32_t cursor, size_t slots, uint32_t scanBytes) {
  const Mp3FileInfo& fileInfo = newEngine.fileInfo;
  size_t decimation = reverseDecimation(), samplesPerSlot = fileInfo.samplesPerFrame / decimation;
  uint32_t offsets[REVERSE_MP3_MAX_SLOTS];
  uint32_t fileSize = fileInfo.dataStart + fileInfo.dataBytes;
  if (cursor > fileSize) return false;
  uint32_t readOffset = cursor - min(cursor - fileInfo.dataStart, scanBytes);
  uint32_t stopReadingAt = cursor + min<uint32_t>(1536, fileSize - cursor);
  if (!newEngine.file.seek(readOffset)) return false;
  size_t kept = 0, available = 0;
  newEngine.decoder.reset();
  while (readOffset < cursor) {
    if (!reverseDecodeRequested()) return false;
    // Reuse buffered lookahead instead of doing an SD read after each MP3 frame.
    if (available < NEW_ENGINE_WINDOW_BYTES / 2) {
      size_t wanted = min<size_t>(NEW_ENGINE_WINDOW_BYTES - available, stopReadingAt - readOffset - available);
      if (wanted) {
        size_t received = newEngine.file.read(newEngine.window + available, wanted);
        if (received > wanted) break;
        available += received;
      }
    }
    size_t consumed = 0;
    Mp3FrameInfo info{};
    int frames = newEngine.decoder.decodeFrame(newEngine.window, available, consumed, newEngine.pcm, info);
    if (!consumed || consumed > available || readOffset + consumed > cursor) break;
    if ((uint32_t)frames == fileInfo.samplesPerFrame && (uint32_t)info.sampleRate == fileInfo.sampleRate) {
      size_t slot = kept++ % slots;
      offsets[slot] = readOffset + info.frameOffset;
      for (size_t index = 0; index < samplesPerSlot; ++index) {
        size_t frame = index * decimation;
        int32_t sample = tapeMonoSample(newEngine.pcm, frame, info.channels);
        if (decimation == 2) {
          size_t left = frame ? frame - 1 : frame;
          size_t right = min(frame + 2, (size_t)frames - 1);
          sample = (tapeMonoSample(newEngine.pcm, left, info.channels) + 3 * sample +
                    3 * tapeMonoSample(newEngine.pcm, frame + 1, info.channels) +
                    tapeMonoSample(newEngine.pcm, right, info.channels)) / 8;
        }
        pcm[slot * samplesPerSlot + index] = sample;
      }
    }
    available -= consumed;
    memmove(newEngine.window, newEngine.window + consumed, available);
    readOffset += consumed;
  }
  if (!kept) return false;
  size_t oldest = kept > slots ? kept % slots : 0;
  block.startByte = offsets[oldest];
  block.samples = min(kept, slots) * samplesPerSlot;
  if (oldest) std::rotate(pcm, pcm + oldest * samplesPerSlot, pcm + block.samples);
  return true;
}

bool prepareReverseMp3(ReverseTapeBlock& block, int16_t* pcm, uint32_t cursor) {
  const Mp3FileInfo& fileInfo = newEngine.fileInfo;
  size_t samplesPerSlot = fileInfo.samplesPerFrame / reverseDecimation();
  if (!samplesPerSlot || !fileInfo.sampleRate) return false;
  size_t slots = min(REVERSE_MP3_MAX_SLOTS, reverseBlockCapacity() / samplesPerSlot);
  uint32_t frameBytes = fileInfo.bitrateKbps * 125 * fileInfo.samplesPerFrame / fileInfo.sampleRate;
  if (!slots || !frameBytes) return false;
  // For common constant-bit-rate files, two earlier frames cover the 511-byte reservoir and
  // one warm-up frame restores the synthesis history. Add a byte per frame for MP3 padding.
  uint32_t primingFrames = max<uint32_t>(3, (1100 + frameBytes - 1) / frameBytes);
  uint32_t scanBytes = max<uint32_t>(1024, (frameBytes + 1) * (slots + primingFrames));
  uint32_t precedingBytes = cursor - fileInfo.dataStart;
  bool prepared = readReverseMp3Block(block, pcm, cursor, slots, scanBytes);
  if (precedingBytes <= scanBytes || (prepared && block.samples == slots * samplesPerSlot)) return prepared;
  // A section with a higher bitrate than the file header can need a wider window.
  if (!reverseDecodeRequested()) return false;
  return readReverseMp3Block(block, pcm, cursor, slots, max<uint32_t>(scanBytes * 2, 1441 * (slots + 6)));
}

// The decoder can fill the next half of the existing file ring while the source task plays the other half.
bool prepareReverseTape() {
  uint32_t dataStart = newEngine.wavChannels ? newEngine.wavDataStart : newEngine.fileInfo.dataStart;
  if (newEngine.reverseReadOffset <= dataStart || !reverseBlockCapacity()) return false;
  ReverseTapeBlock& block = newEngine.reverseBlocks[newEngine.reverseFill];
  if (block.ready.load()) return false;
  int16_t* pcm = reverseBlockSamples(newEngine.reverseFill);
  bool prepared = newEngine.wavChannels ? prepareReverseWav(block, pcm, newEngine.reverseReadOffset) :
                                        prepareReverseMp3(block, pcm, newEngine.reverseReadOffset);
  if (!prepared) return false;
  newEngine.reverseReadOffset = block.startByte;
  block.ready.store(true);
  newEngine.reverseFill ^= 1;
  return true;
}

bool playReverseTape() {
  ReverseTapeBlock& block = newEngine.reverseBlocks[newEngine.reversePlay];
  if (!block.ready.load()) return false;
  uint32_t sampleRate = reverseSampleRate(), decimation = reverseDecimation();
  if (!speakerOutput.channel && !beginSpeakerOutput(sampleRate)) return false;
  if (speakerOutput.sampleRate != sampleRate && !setSpeakerSampleRate(sampleRate)) return false;
  newEngine.sampleRate = sampleRate;
  const int16_t* input = reverseBlockSamples(newEngine.reversePlay);
  uint32_t step = reverseTapeSpeedAt(millis() - audioTapePressedAt.load()) / decimation;
  uint32_t span = block.samples * TAPE_ONE;
  int16_t output[128];
  const uint32_t initialPhase = newEngine.tapePhase;
  speakerOutput.volume = speakerVolume;
  while (newEngine.tapePhase < span) {
    if (newEngine.exitRequested.load() || holdAudioForAlert.load() || audioTapeDirection.load() >= 0 ||
        pendingAudioRequest.load() != AUDIO_REQUEST_NONE) return false;
    uint32_t renderedPhase = newEngine.tapePhase;
    size_t count = renderTapeSamples(input, block.samples, 1, output, 128, step, renderedPhase, true);
    if (newEngine.tapePhase == initialPhase) softenTapeJoin(output, count, newEngine.lastTapeSample);
    size_t written = writeSpeakerOutput(output, count, 1, 25);
    if (written) {
      newEngine.tapePhase += written * step;
      newEngine.lastTapeSample = output[written - 1];
      feedScope(output, written, false);
    }
    if (written < count) return false;
  }
  newEngine.tapePhase -= span;
  newEngine.fileDecodeOffset = block.startByte;
  uint32_t dataStart = newEngine.wavChannels ? newEngine.wavDataStart : newEngine.fileInfo.dataStart;
  uint64_t traversed = (uint64_t)block.samples * decimation;
  newEngine.samplesPlayed = block.startByte <= dataStart ? 0 : newEngine.samplesPlayed - min(newEngine.samplesPlayed, traversed);
  audioCurrentSeconds = (uint32_t)(newEngine.samplesPlayed / sampleRate);
  block.ready.store(false);
  newEngine.reversePlay ^= 1;
  return true;
}

bool changeFileTapeDirection(bool reverse) {
  if (!newEngineParkDecoder()) return false;
  newEngine.tapeReversing = reverse;
  newEngine.tapePhase = 0;
  newEngine.forwardTapeSpeed = TAPE_ONE;
  newEngine.joinTapeToForward = !reverse;
  if (reverse) {
    newEngine.reverseReadOffset = newEngine.fileDecodeOffset;
    newEngine.reverseFill = newEngine.reversePlay = 0;
    for (ReverseTapeBlock& block : newEngine.reverseBlocks) block.ready.store(false);
  }
  newEngine.ring.clear();
  newEngine.windowLength = 0;
  newEngine.decoder.reset();
  newEngine.sourceFinished = !reverse && !newEngine.file.seek(newEngine.fileDecodeOffset);
  audioFinished = false;
  newEngine.decoderMayRun = true;
  return true;
}

// ---------------------------------------------------------------- the two tasks
void newEngineDecodeTask(void* unused) {
  bool soundStarted = false;
  bool lowPriority = false;
  while (!newEngine.exitRequested.load()) {
    newEngine.decoderParked = false;                 // first say we're active, THEN check (see newEngineParkDecoder)
    bool reverse = newEngine.tapeReversing.load();
    if (reverse != lowPriority) {
      // In reverse the source task plays the prepared banks and needs first access to the CPU.
      lowPriority = reverse;
      vTaskPrioritySet(nullptr, reverse ? NEW_ENGINE_REVERSE_PRIORITY : NEW_ENGINE_DECODE_PRIORITY);
    }
    if (reverse) {
      if (!newEngine.decoderMayRun.load()) {
        newEngine.decoderParked = true;
        soundStarted = false;
        vTaskDelay(pdMS_TO_TICKS(5));
      } else if (!reverseDecodeRequested() || !prepareReverseTape()) {
        vTaskDelay(pdMS_TO_TICKS(2));
      } else {
        vTaskDelay(1);
      }
      continue;
    }
    // An alarm/timer alert needs the speaker: hand the I2S port back (M5's Speaker plays the alert tone on it), and take it
    // again afterwards (sampleRate 0 makes the next frame reopen it). Touches only the speaker, so it counts as parked.
    if (holdAudioForAlert.load()) {
      if (!audioQuietForAlert.load()) {
        endSpeakerOutput();
        newEngine.sampleRate = 0;
        audioQuietForAlert.store(true);
        logf(LEVEL_INFO, "ENGINE", "speaker handed to an alert");
      }
      newEngine.decoderParked = true;
      soundStarted = true;                           // the resume isn't a "first sound"
      vTaskDelay(pdMS_TO_TICKS(5));
      continue;
    } else if (audioQuietForAlert.load()) {
      audioQuietForAlert.store(false);
    }
    if (!newEngine.decoderMayRun.load()) {
      newEngine.decoderParked = true;
      soundStarted = false;
      vTaskDelay(pdMS_TO_TICKS(5));
      continue;
    }
    if (newEngine.paused.load()) { vTaskDelay(pdMS_TO_TICKS(10)); continue; }
    if (!newEngineDecodeAndPlay(soundStarted)) vTaskDelay(pdMS_TO_TICKS(2));
  }
  if (!newEngine.tapeReversing.load()) endSpeakerOutput();
  newEngine.decoderParked = true;
  newEngine.decoderStopped = true;
  newEngine.tasksAlive--;
  vTaskDelete(nullptr);
}

void newEngineSourceTask(void* unused) {
  bool resumeStreamAfterAlert = false;
  char resumeRewindKey[sizeof(pendingRewindStationKey)] = "";
  uint32_t lastResumeTryMs = 0;
  while (!newEngine.exitRequested.load()) {
    if (newEngine.source == NEW_SOURCE_FILE) {
      bool reverse = pendingAudioRequest.load() == AUDIO_REQUEST_NONE && audioTapeDirection.load() < 0 &&
                     !newEngine.paused.load() && (newEngine.fileInfo.valid || newEngine.wavChannels);
      if (reverse != newEngine.tapeReversing && !changeFileTapeDirection(reverse)) {
        vTaskDelay(pdMS_TO_TICKS(5));
        continue;
      }
      if (newEngine.tapeReversing.load()) {
        if (holdAudioForAlert.load()) {
          if (!audioQuietForAlert.load()) {
            endSpeakerOutput();
            newEngine.sampleRate = 0;
            audioQuietForAlert.store(true);
          }
          vTaskDelay(pdMS_TO_TICKS(5));
        } else {
          audioQuietForAlert.store(false);
          if (!playReverseTape()) vTaskDelay(pdMS_TO_TICKS(2));
        }
        continue;
      }
    }
    AudioRequestType asked = pendingAudioRequest.load();
    if (asked != AUDIO_REQUEST_NONE) {
      if (asked != AUDIO_REQUEST_PAUSE_TOGGLE && asked != AUDIO_REQUEST_SEEK) resumeStreamAfterAlert = false;   // stopped, or something else wanted
      newEngineHandleRequest();
      continue;
    }
    // An alert (alarm, timer, pomodoro) takes the speaker. A live station is closed for it - its Wi-Fi/TLS memory is
    // freed and, more important, the server isn't left waiting on a stalled connection - and opened again, live, when
    // the alert ends. (Files and podcasts keep their place and carry on where they were.)
    if (holdAudioForAlert.load()) {
      if (!resumeStreamAfterAlert && newEngine.source == NEW_SOURCE_STREAM && networkStream.isLiveStream && newEngineParkDecoder()) {
        resumeStreamAfterAlert = true;
        snprintf(resumeRewindKey, sizeof(resumeRewindKey), "%s", radioRewind.current >= 0 ? radioRewind.tracks[radioRewind.current].stationKey : "");
        newEngineRestart();      // closes the connection, keeps pendingAudioSource (the station's link)
        logf(LEVEL_INFO, "ENGINE", "live stream closed for an alert (%luK free)", (unsigned long)(ESP.getFreeHeap() / 1024));
      }
      vTaskDelay(pdMS_TO_TICKS(20));
      continue;
    }
    if (resumeStreamAfterAlert) {
      resumeStreamAfterAlert = false;
      AudioRequestType expected = AUDIO_REQUEST_NONE;
      if (pendingAudioRequest.compare_exchange_strong(expected, AUDIO_REQUEST_STREAM)) {
        snprintf(pendingRewindStationKey, sizeof(pendingRewindStationKey), "%s", resumeRewindKey);
        engineResumeRetriesLeft = 3;
        logf(LEVEL_INFO, "ENGINE", "alert over: opening the station again, live");
        continue;
      }
    }
    // the retries of a resume that didn't connect: every 3 s, up to 3 times, without the screen seeing a failure
    if (engineResumeRetriesLeft.load() > 0) {
      if (newEngine.firstSoundMs) engineResumeRetriesLeft = 0;
      else if (newEngine.source == NEW_SOURCE_NONE && !audioConnecting && pendingAudioRequest == AUDIO_REQUEST_NONE && millis() - lastResumeTryMs > 3000) {
        lastResumeTryMs = millis();
        if (--engineResumeRetriesLeft <= 0) engineResumeRetriesLeft = 0;
        AudioRequestType expected = AUDIO_REQUEST_NONE;
        pendingAudioRequest.compare_exchange_strong(expected, AUDIO_REQUEST_STREAM);
        continue;
      }
    }
    static uint32_t lastHousekeepingMs = 0;
    if (millis() - lastHousekeepingMs >= 1000) { lastHousekeepingMs = millis(); rewindHousekeeping(); }
    if (newEngine.source == NEW_SOURCE_NONE || newEngine.sourceFinished.load()) { vTaskDelay(pdMS_TO_TICKS(10)); continue; }
    // the radio's rewind: requests (B / L / record), the timed flush, copying into a recording
    if (newEngine.source == NEW_SOURCE_STREAM)
      rewindService([]() {
                      if (!newEngineParkDecoder()) { newEngine.decoderMayRun = true; return false; }
                      newEngine.ring.clear();
                      newEngine.windowLength = 0;
                      newEngine.decoder.reset();
                      return true;
                    },
                    []() { newEngine.decoderMayRun = true; });
    bool movedBytes = false;
    for (int read = 0; read < 4 && newEngineFeedRing(); ++read) movedBytes = true;
    if (radioRewind.shifted) for (int read = 0; read < 4 && rewindFeedRing(newEngine.ring); ++read) movedBytes = true;
    if (!movedBytes) vTaskDelay(pdMS_TO_TICKS(5));   // ring full, or nothing has arrived yet
  }
  while (!newEngine.decoderStopped.load()) vTaskDelay(pdMS_TO_TICKS(5));
  if (newEngine.tapeReversing.load()) endSpeakerOutput();
  newEngineRestart();
  closeNetworkStream();
  newEngine.tasksAlive--;
  vTaskDelete(nullptr);
}

// ---------------------------------------------------------------- start / stop
void releaseNewEngineResources() {
  endSpeakerOutput();
  newEngine.decoder.end();
  newEngine.ring.end();
  free(newEngine.window); free(newEngine.pcm);
  newEngine.window = nullptr; newEngine.pcm = nullptr;
  newEngine.decodeTask = newEngine.sourceTask = nullptr;
  newEngine.source = NEW_SOURCE_NONE;
  newEngine.decoding = false;
  free(pendingAudioSource); pendingAudioSource = plainHttpUrl = nullptr;
  freeScopeBuffersIfUnused(true);
  newEngine.running = false;
}

void serviceNewEngineStop() {
  if (!newEngine.running.load() || !newEngine.exitRequested.load() || newEngine.tasksAlive.load() != 0) return;
  releaseNewEngineResources();
  logf(LEVEL_INFO, "ENGINE", "new engine stopped: %luK free", (unsigned long)(ESP.getFreeHeap() / 1024));
}

bool newEngineStart() {
  serviceNewEngineStop();
  if (newEngine.running.load()) return !newEngine.exitRequested.load();
  newEngine.freeHeapBeforeStart = ESP.getFreeHeap();
  if (M5Cardputer.Mic.isRunning()) M5Cardputer.Mic.end();
  if (!pendingAudioSource) {
    pendingAudioSource = (char*)malloc(2 * AUDIO_SOURCE_CAPACITY);
    if (!pendingAudioSource) { logf(LEVEL_ERROR, "ENGINE", "no memory for the link buffers"); return false; }
    pendingAudioSource[0] = 0;
    plainHttpUrl = pendingAudioSource + AUDIO_SOURCE_CAPACITY;
  }
  uint32_t heapStep = ESP.getFreeHeap();
  char costs[120]; size_t costsLength = 0;
  auto noteCost = [&](const char* what) {
    uint32_t now = ESP.getFreeHeap();
    if (costsLength < sizeof(costs) - 20) costsLength += snprintf(costs + costsLength, sizeof(costs) - costsLength, " %s %ld", what, (long)heapStep - (long)now);
    heapStep = now;
  };
  noteCost("links");
  ensureScopeBuffers(); noteCost("scope");
  newEngine.window = (uint8_t*)malloc(NEW_ENGINE_WINDOW_BYTES); noteCost("window");
  newEngine.pcm = (int16_t*)malloc(MP3_MAX_SAMPLES_PER_FRAME * sizeof(int16_t)); noteCost("pcm");
  bool ok = newEngine.window && newEngine.pcm && newEngine.decoder.begin();   // the ring comes with the source
  noteCost("decoder");
  // The speaker output (DMA ~5 KB) at the start, before any https connection can take the memory: a shortage then fails
  // here, cleanly, instead of mid-stream (through the Podcasts screen the DMA allocation failed after TLS connected).
  if (ok) ok = beginSpeakerOutput(44100);
  noteCost("speaker");
  newEngine.windowLength = 0;
  newEngine.source = NEW_SOURCE_NONE;
  newEngine.sourceFinished = true;
  newEngine.sampleRate = 0;
  // stats from the last session must not leak into this one (a stale firstSoundMs ended the next self-test at once)
  newEngine.firstSoundMs = newEngine.finishedMs = 0;
  newEngine.stallsWhilePlaying = 0;
  newEngine.samplesPlayed = 0;
  networkStream.bytesReceived = 0; networkStream.redirectsFollowed = 0; networkStream.isHttps = false;
  newEngine.exitRequested = false;
  newEngine.paused = false;
  newEngine.decoderMayRun = false;
  newEngine.decoderParked = true;
  newEngine.decoderStopped = true;
  engineResumeRetriesLeft = 0;
  pendingAudioRequest = AUDIO_REQUEST_NONE;
  if (ok) {
    // Count each worker before creation. It can run or exit before xTaskCreatePinnedToCore returns.
    newEngine.tasksAlive = 2;
    newEngine.decoderStopped = false;
    ok = xTaskCreatePinnedToCore(newEngineDecodeTask, "mp3 decode", NEW_ENGINE_DECODE_STACK, nullptr,
                                NEW_ENGINE_DECODE_PRIORITY, &newEngine.decodeTask, 0) == pdPASS;
    if (!ok) {
      newEngine.tasksAlive = 0;
      newEngine.decoderStopped = true;
    }
  }
  noteCost("decode_task");
  if (ok && xTaskCreatePinnedToCore(newEngineSourceTask, "mp3 source", NEW_ENGINE_SOURCE_STACK, nullptr,
                                   NEW_ENGINE_SOURCE_PRIORITY, &newEngine.sourceTask, 0) != pdPASS) {
    newEngine.tasksAlive--;
    ok = false;
  }
  if (!ok) {
    logf(LEVEL_ERROR, "ENGINE", "couldn't start (%luK free, biggest block %luK)", (unsigned long)(ESP.getFreeHeap() / 1024),
         (unsigned long)(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) / 1024));
    if (newEngine.tasksAlive.load() == 0) releaseNewEngineResources();
    else {
      newEngine.running = true;
      newEngineStop();
    }
    return false;
  }
  noteCost("source_task");
  logf(LEVEL_DEBUG, "ENGINE", "start costs (bytes):%s", costs);
  watchTaskStack(newEngine.decodeTask, "decode task (new)", NEW_ENGINE_DECODE_STACK);
  watchTaskStack(newEngine.sourceTask, "source task (new)", NEW_ENGINE_SOURCE_STACK);
  newEngine.running = true;
  logf(LEVEL_INFO, "ENGINE", "new engine started: %luK free, biggest block %luK", (unsigned long)(ESP.getFreeHeap() / 1024),
       (unsigned long)(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) / 1024));
  return true;
}

void newEngineStop() {
  if (!newEngine.running.load()) return;
  bool firstStop = !newEngine.exitRequested.load();
  if (firstStop) {
    stopWatchingTaskStack(newEngine.decodeTask);   // before the tasks delete themselves
    stopWatchingTaskStack(newEngine.sourceTask);
    newEngine.exitRequested = true;
    audioConnecting = false;
  }
  uint32_t waitStartMs = millis();
  while (newEngine.tasksAlive.load() > 0 && millis() - waitStartMs < 250) delay(5);
  // DNS and TLS may still be inside a library call. The screen will reap the buffers once both workers exit.
  if (newEngine.tasksAlive.load() > 0) {
    if (firstStop) logf(LEVEL_INFO, "ENGINE", "waiting for audio worker to close in the background");
  }
  else delay(10);   // let the idle task free the task stacks before another app allocates
  serviceNewEngineStop();
}

bool newEngineIsRunning() { return newEngine.running.load(); }

uint32_t audioIntroSecondsLeft() {
  uint32_t introMuteMs = audioIntroMuteMs.load();
  if (!introMuteMs || !newEngineIsRunning()) return 0;
  if (!newEngine.firstSoundMs) return (introMuteMs + 999) / 1000;
  return adIntroSecondsLeft(millis() - newEngine.firstSoundMs, introMuteMs);
}
// When the engine isn't running, the screen deletes rewind files that have outlived the 15 s (radio off).
void rewindHousekeepingWhileStopped() {
  static uint32_t lastCheckMs = 0;
  if (newEngineIsRunning() || millis() - lastCheckMs < 1000) return;
  lastCheckMs = millis();
  rewindHousekeeping();
}

uint32_t audioStreamBitrateKbps() { return newEngineIsRunning() ? newEngine.streamBitrateKbps : 0; }
bool newEngineIsPlaying() { return newEngine.running.load() && !newEngine.exitRequested.load() && newEngine.decoding.load() && !newEngine.paused.load(); }
