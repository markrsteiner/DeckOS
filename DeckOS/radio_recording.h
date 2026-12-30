// The decoder publishes mono PCM into RAM. Only the Radio screen writes SD.
#pragma once
#include "audio_output.h"
#include "wav_format.h"
#include "radio_rewind.h"

constexpr uint32_t RADIO_CAPTURE_RATE = 16000;
constexpr uint32_t RADIO_CAPTURE_RING_SAMPLES = 8192;
constexpr uint32_t RADIO_CAPTURE_RING_MASK = RADIO_CAPTURE_RING_SAMPLES - 1;
// New engine: the station's own MP3 bytes (no re-encoding, the quality it was sent in). 16 KB = 1 s at 128 kbps, the same
// memory the PCM ring takes; allocated only while recording.
constexpr uint32_t RADIO_MP3_RING_BYTES = 16384;
constexpr uint32_t RADIO_MP3_RING_MASK = RADIO_MP3_RING_BYTES - 1;

struct RadioRecording {
  File output;
  String path;
  int16_t* samples = nullptr;        // 16 kHz mono PCM -> .wav
  uint8_t* mp3Bytes = nullptr;       // the stream's MP3 bytes -> .mp3
  bool viaRewind = false;            // the engine copies the station's rewind (up to 60 s back) and on (radio_rewind.h)
  std::atomic<uint32_t> produced{0}, consumed{0}, dropped{0};
  uint32_t outputBytes = 0, byteLimit = 0;
  uint32_t inputRate = 0, phase = 0;

  bool active() const { return samples != nullptr || mp3Bytes != nullptr || viaRewind; }
};
RadioRecording* radioPcmRecording = nullptr;
String lastRadioRecordingPath;   // the newest saved recording (deckos:testfiles clean removes it only when a test made it)

void receiveRadioPcm(const int16_t* samples, uint16_t frames, uint8_t channels, uint32_t rate) {
  RadioRecording& recording = *radioPcmRecording;
  if (!rate || !channels) return;
  if (recording.inputRate != rate) {
    recording.inputRate = rate;
    recording.phase = 0;
  }
  uint32_t writeAt = recording.produced.load();
  uint32_t remainingSpace = RADIO_CAPTURE_RING_SAMPLES - (writeAt - recording.consumed.load());
  uint32_t dropped = 0;
  for (uint16_t frame = 0; frame < frames; ++frame) {
    int32_t mono = samples[(size_t)frame * channels];
    if (channels > 1) mono = (mono + samples[(size_t)frame * channels + 1]) / 2;
    recording.phase += RADIO_CAPTURE_RATE;
    while (recording.phase >= rate) {
      recording.phase -= rate;
      if (remainingSpace) {
        recording.samples[writeAt++ & RADIO_CAPTURE_RING_MASK] = mono;
        --remainingSpace;
      } else ++dropped;
    }
  }
  recording.produced.store(writeAt);
  if (dropped) recording.dropped.fetch_add(dropped);
}

// Source task (core 0): copy into the ring, count what doesn't fit. Single producer, the radio screen is the consumer.
void receiveRadioMp3(const uint8_t* bytes, size_t length) {
  RadioRecording& recording = *radioPcmRecording;
  uint32_t writeAt = recording.produced.load();
  uint32_t space = RADIO_MP3_RING_BYTES - (writeAt - recording.consumed.load());
  size_t taken = length < space ? length : space;
  for (size_t index = 0; index < taken; ++index) recording.mp3Bytes[(writeAt + index) & RADIO_MP3_RING_MASK] = bytes[index];
  recording.produced.store(writeAt + (uint32_t)taken);
  if (taken < length) recording.dropped.fetch_add((uint32_t)(length - taken));
}

const char* beginRadioRecording(RadioRecording& recording, const String& station) {
  uint64_t total = SD.totalBytes(), used = SD.usedBytes();
  constexpr uint32_t availableReserve = 256 * 1024;
  if (total <= used + availableReserve) return "SD card is nearly full";
  recording.byteLimit = min<uint64_t>(total - used - availableReserve, UINT32_MAX - sizeof(WavHeader)) & ~1UL;
  bool asMp3 = newEngineIsRunning();
  bool viaRewind = asMp3 && rewindIsReady();
  if (viaRewind) {}   // no buffers here: the engine's source task writes the file
  else if (asMp3) recording.mp3Bytes = (uint8_t*)malloc(RADIO_MP3_RING_BYTES);
  else recording.samples = (int16_t*)malloc(RADIO_CAPTURE_RING_SAMPLES * sizeof(int16_t));
  if (!viaRewind && !recording.samples && !recording.mp3Bytes) return "Not enough memory";

  char label[29], stamp[24];
  size_t length = min<size_t>(station.length(), sizeof(label) - 1);
  for (size_t index = 0; index < length; ++index) {
    unsigned char character = station[index];
    label[index] = isalnum(character) || character == '.' || character == '-' || character == ' ' ? character : '_';
  }
  label[length] = 0;
  struct tm localTime;
  if (readLocalTime(localTime)) strftime(stamp, sizeof(stamp), "%Y-%m-%d %H%M%S", &localTime);
  else snprintf(stamp, sizeof(stamp), "%lu", (unsigned long)(millis() / 1000));
  String basePath = String(RECORDINGS_FOLDER) + "/Radio " + label + " " + stamp;
  const char* extension = asMp3 ? ".mp3" : ".wav";
  recording.path = basePath + extension;
  for (int suffix = 2; SD.exists(recording.path) && suffix < 100; ++suffix)
    recording.path = basePath + " " + String(suffix) + extension;
  if (viaRewind) {
    if (SD.exists(recording.path) || !rewindStartRecording(recording.path)) return "Couldn't start the recording";
    recording.viaRewind = true;
    recording.outputBytes = 0;
    recording.dropped.store(0);
    logf(LEVEL_INFO, "RADIO", "recording %s (from up to %lu s back)", recording.path.c_str(), (unsigned long)radioRewind.bufferedSeconds.load());
    return nullptr;
  }
  if (!SD.exists(recording.path)) recording.output = SD.open(recording.path, FILE_WRITE);
  WavHeader header;
  if (!recording.output || (!asMp3 && recording.output.write((const uint8_t*)&header, sizeof(header)) != sizeof(header))) {
    if (recording.output) { recording.output.close(); SD.remove(recording.path); }
    free(recording.samples); free(recording.mp3Bytes);
    recording.samples = nullptr; recording.mp3Bytes = nullptr;
    return "Couldn't start the WAV";
  }
  recording.produced.store(0);
  recording.consumed.store(0);
  recording.dropped.store(0);
  recording.inputRate = recording.phase = recording.outputBytes = 0;
  radioPcmRecording = &recording;
  if (asMp3) streamBytesListener.store(receiveRadioMp3);
  else decodedPcmListener.store(receiveRadioPcm);
  logf(LEVEL_INFO, "RADIO", "recording %s", recording.path.c_str());
  return nullptr;
}

bool drainRadioRecording(RadioRecording& recording, uint32_t maximumBytes) {
  if (recording.viaRewind) { recording.outputBytes = radioRewind.recordedBytes.load(); return true; }
  if (recording.mp3Bytes) {
    uint32_t readAt = recording.consumed.load();
    uint32_t bytesToWrite = min(recording.produced.load() - readAt, min(maximumBytes, recording.byteLimit - recording.outputBytes));
    while (bytesToWrite) {
      uint32_t offset = readAt & RADIO_MP3_RING_MASK;
      uint32_t count = min(bytesToWrite, RADIO_MP3_RING_BYTES - offset);
      size_t written = recording.output.write(recording.mp3Bytes + offset, count);
      recording.outputBytes += written;
      if (written != count) return false;
      readAt += count;
      bytesToWrite -= count;
      recording.consumed.store(readAt);
      serviceBackgroundTasks();
    }
    return true;
  }
  uint32_t readAt = recording.consumed.load();
  uint32_t availableSamples = recording.produced.load() - readAt;
  uint32_t samplesToWrite = min(availableSamples, min(maximumBytes, recording.byteLimit - recording.outputBytes) / 2);
  while (samplesToWrite) {
    uint32_t offset = readAt & RADIO_CAPTURE_RING_MASK;
    uint32_t count = min(samplesToWrite, RADIO_CAPTURE_RING_SAMPLES - offset);
    size_t bytes = recording.output.write((const uint8_t*)(recording.samples + offset), count * 2);
    recording.outputBytes += bytes & ~1UL;
    if (bytes != count * 2) return false;
    readAt += count;
    samplesToWrite -= count;
    recording.consumed.store(readAt);
    serviceBackgroundTasks();
  }
  return true;
}

bool finishRadioRecording(RadioRecording& recording, bool outputHealthy = true) {
  if (!recording.active()) return true;
  if (recording.viaRewind) {
    // the engine finishes copying what it has, then closes the file (it stops by itself if the station changed)
    rewindStopRecordingRequest();
    uint32_t waitStartMs = millis();
    while ((radioRewind.recordingNow.load() || radioRewind.requestRecordStop.load()) && newEngineIsRunning() && millis() - waitStartMs < 8000) {
      serviceBackgroundTasks();
      delay(5);
    }
    radioRewind.requestRecordStop = false;
    recording.outputBytes = radioRewind.recordedBytes.load();
    recording.viaRewind = false;
    if (recording.outputBytes) lastRadioRecordingPath = recording.path; else SD.remove(recording.path);
    logf(LEVEL_INFO, "RADIO", "recording %s: %lu B (with the rewind)", recording.path.c_str(), (unsigned long)recording.outputBytes);
    return true;
  }
  bool asMp3 = recording.mp3Bytes != nullptr;
  decodedPcmListener.store(nullptr);
  streamBytesListener.store(nullptr);
  while (decodedPcmCallbacks.load() || streamBytesCallbacks.load()) delay(1);
  radioPcmRecording = nullptr;
  if (outputHealthy) outputHealthy = drainRadioRecording(recording, asMp3 ? RADIO_MP3_RING_BYTES : RADIO_CAPTURE_RING_SAMPLES * 2);
  bool headerSaved = true;           // an MP3 file has no header to finish
  if (!asMp3) {
    WavHeader header;
    header.dataSize = recording.outputBytes;
    header.riffSize = 36 + header.dataSize;
    headerSaved = recording.output.seek(0) && recording.output.write((const uint8_t*)&header, sizeof(header)) == sizeof(header);
  }
  recording.output.close();
  if (recording.outputBytes) lastRadioRecordingPath = recording.path;
  free(recording.samples); free(recording.mp3Bytes);
  recording.samples = nullptr; recording.mp3Bytes = nullptr;
  if (!recording.outputBytes) SD.remove(recording.path);
  logf(outputHealthy && headerSaved ? LEVEL_INFO : LEVEL_ERROR, "RADIO", "recording %s: %lu B, %lu %s dropped",
       recording.path.c_str(), (unsigned long)recording.outputBytes, (unsigned long)recording.dropped.load(), asMp3 ? "bytes" : "samples");
  return outputHealthy && headerSaved;
}
