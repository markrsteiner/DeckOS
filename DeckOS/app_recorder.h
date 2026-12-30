// =====================================================================
//  RECORDER: voice memos as .wav files in /deckos/recordings, with player
// =====================================================================
#pragma once
#include "core.h"
#include "audio_output.h"
#include "cassette_view.h"
#include "deckos_network.h"
#include "wav_format.h"
#include <algorithm>
#include <driver/i2s_std.h>   // LOOPBACK runs its own play+record I2S channel

static const uint32_t RECORD_SAMPLE_RATE = 16000;     // 16 kHz mono 16-bit = 32 KB per second
static const int RECORD_BLOCK_SAMPLES = 1600;          // 100 ms per block
static const int RECORD_BLOCK_COUNT = 4;

struct RecordingInfo { String fileName; time_t lastWritten; uint32_t sizeBytes; };

String recordingPath(const String& fileName) { return String(RECORDINGS_FOLDER) + "/" + fileName; }

std::vector<RecordingInfo> listRecordings() {
  std::vector<RecordingInfo> recordings;
  File folder = SD.open(RECORDINGS_FOLDER);
  if (!folder || !folder.isDirectory()) return recordings;
  for (File entry = folder.openNextFile(); entry; entry = folder.openNextFile()) {
    if (!entry.isDirectory()) {
      String name = entry.name();
      int slash = name.lastIndexOf('/');
      if (slash >= 0) name = name.substring(slash + 1);
      String lower = name; lower.toLowerCase();
      if ((lower.endsWith(".wav") || lower.endsWith(".mp3")) && !name.startsWith(".")) recordings.push_back({ name, entry.getLastWrite(), (uint32_t)entry.size() });
    }
    entry.close();
  }
  folder.close();
  std::sort(recordings.begin(), recordings.end(), [](const RecordingInfo& a, const RecordingInfo& b) { return a.lastWritten > b.lastWritten; });
  return recordings;
}

String formatDuration(uint32_t totalSeconds) {
  char text[12];
  if (totalSeconds >= 3600) snprintf(text, sizeof(text), "%lu:%02lu:%02lu", (unsigned long)(totalSeconds / 3600), (unsigned long)((totalSeconds / 60) % 60), (unsigned long)(totalSeconds % 60));
  else snprintf(text, sizeof(text), "%lu:%02lu", (unsigned long)(totalSeconds / 60), (unsigned long)(totalSeconds % 60));
  return String(text);
}

void waitForAnyKey() {
  for (;;) { M5Cardputer.update(); if (readNavigationKey().any) return; delay(20); }
}

void showRecorderError(const char* title, const String& message) {
  clearScreen(); drawStatusBar("RECORDER"); drawMessagePanel(title, message, "Press any key", true); presentFrame();
  waitForAnyKey();
}

// ---------------------------------------------------------------- recording
// The stop key makes a click in the last moment of a recording. Looks through
// the tail (up to 200 ms) in 5 ms windows for the first sudden jump: a window
// over 4x louder than the one before it, and loud enough to be a click (> 1500).
// Returns how many samples to keep: up to 10 ms before the click, or, if no
// click stands out, all but the last 60 ms.
template <typename SampleAt>
int findStopClickStart(int tailSamples, SampleAt sampleAt, bool& clickFound) {
  clickFound = false;
  const int windowSamples = RECORD_SAMPLE_RATE * 5 / 1000;   // 80
  const int windowCount = tailSamples / windowSamples;
  int previousPeak = -1;
  for (int window = 0; window < windowCount; ++window) {
    int peak = 0;
    for (int index = 0; index < windowSamples; ++index) peak = max(peak, abs((int)sampleAt(window * windowSamples + index)));
    bool suddenJump = previousPeak >= 0 && window >= 4 && peak > 1500 && peak > previousPeak * 4;
    if (suddenJump) { clickFound = true; return max(0, (window - 2) * windowSamples); }
    previousPeak = peak;
  }
  return max(0, tailSamples - (int)(RECORD_SAMPLE_RATE * 60 / 1000));
}
void runRecordingScreen() {
  if (!requireSdCard("RECORDER")) return;

  // name the file by date and time if the clock is set, otherwise by number
  String fileName;
  struct tm now;
  bool namingWithClock = readLocalTime(now);
  if (namingWithClock) {
    char stamp[40];
    strftime(stamp, sizeof(stamp), "Rec %Y-%m-%d %H%M%S", &now);
    fileName = String(stamp) + ".wav";
    for (int copy = 2; copy < 100 && SD.exists(recordingPath(fileName)); ++copy)
      fileName = String(stamp) + " " + String(copy) + ".wav";
  } else {
    for (int number = 1; number < 10000; ++number) {
      char stamp[24]; snprintf(stamp, sizeof(stamp), "Rec %04d.wav", number);
      if (!SD.exists(recordingPath(stamp))) { fileName = stamp; break; }
    }
  }
  if (fileName.isEmpty() || SD.exists(recordingPath(fileName))) {
    showRecorderError("CAN'T RECORD", "No free file name");
    return;
  }

  uint64_t freeBytes = SD.totalBytes() - SD.usedBytes();
  if (freeBytes < 256 * 1024) { showRecorderError("CARD FULL", "Less than 256 KB free on SD"); return; }

  File wavFile = SD.open(recordingPath(fileName), FILE_WRITE);
  if (!wavFile) { showRecorderError("CAN'T RECORD", "Couldn't create the file on SD"); return; }
  WavHeader header;
  wavFile.write((const uint8_t*)&header, sizeof(header));

  // Setup 4 captures both I2S channels and keeps whichever one has the mic on it.
  const bool captureStereo = micSetupIsStereo(micSetupMode);
  const int blockStride = captureStereo ? RECORD_BLOCK_SAMPLES * 2 : RECORD_BLOCK_SAMPLES;
  int16_t* recordBlocks = (int16_t*)heap_caps_malloc(blockStride * RECORD_BLOCK_COUNT * sizeof(int16_t), MALLOC_CAP_8BIT);
  if (!recordBlocks) { wavFile.close(); SD.remove(recordingPath(fileName)); showRecorderError("MEMORY", "Not enough memory to record"); return; }

  switchToMicrophone();
  clearScope();
  // The mic hands over 100 ms at a time; pushing a whole block into the scope at once made it jump 10 times a second.
  // So the newest block is copied here and fed to the scope as the time passes (16 samples a ms), every frame.
  int16_t* scopeBlock = (int16_t*)malloc(RECORD_BLOCK_SAMPLES * sizeof(int16_t));
  int scopeBlockFed = RECORD_BLOCK_SAMPLES;
  uint32_t scopeBlockStartMs = 0;
  auto feedScopeAsTimePasses = [&]() {
    if (!scopeBlock || scopeBlockFed >= RECORD_BLOCK_SAMPLES) return;
    int due = min((int)((millis() - scopeBlockStartMs) * (RECORD_SAMPLE_RATE / 1000)), RECORD_BLOCK_SAMPLES);
    if (due > scopeBlockFed) { feedScope(scopeBlock + scopeBlockFed, due - scopeBlockFed, false); scopeBlockFed = due; }
  };

  { String line = "=== RECORD " + fileName; queueLogLine(line.c_str()); }
  uint32_t dataBytesWritten = 0;
  uint32_t startMs = millis();
  String recordingTitle = fileName.substring(0, fileName.length() - 4);
  TextScroll recordingTitleScroll;
  bool writeFailed = false;
  bool stopRequested = false;
  int blockNumber = 0;

  // Debug: once a second, log the loudest sample and how many were exactly zero.
  int16_t loggedPeak = 0; int loggedZeroSamples = 0; int loggedBlocks = 0; int recordCallFailures = 0;
  auto blockAt = [&](int number) { return recordBlocks + (number % RECORD_BLOCK_COUNT) * blockStride; };
  auto foldBlockToMono = [&](int16_t* block) {   // stereo setups: keep the louder side, in place
    if (!captureStereo) return;
    int64_t leftEnergy = 0, rightEnergy = 0;
    for (int frame = 0; frame < RECORD_BLOCK_SAMPLES; ++frame) { leftEnergy += abs(block[frame * 2]); rightEnergy += abs(block[frame * 2 + 1]); }
    int channel = rightEnergy > leftEnergy ? 1 : 0;
    for (int frame = 0; frame < RECORD_BLOCK_SAMPLES; ++frame) block[frame] = block[frame * 2 + channel];
  };
  // samplesToKeep < a full block = the end of the recording, cut there (the stop-key click is trimmed off)
  auto writeFinishedBlock = [&](int finishedBlockNumber, int samplesToKeep = RECORD_BLOCK_SAMPLES, bool alreadyMono = false) {
    int16_t* block = blockAt(finishedBlockNumber);
    if (!alreadyMono) foldBlockToMono(block);
    if (samplesToKeep <= 0) return;
    for (int sampleIndex = 0; sampleIndex < RECORD_BLOCK_SAMPLES; ++sampleIndex) {
      int16_t magnitude = abs(block[sampleIndex]);
      if (magnitude > loggedPeak) loggedPeak = magnitude;
      if (block[sampleIndex] == 0) loggedZeroSamples++;
    }
    if (++loggedBlocks >= 10) {
      logf(LEVEL_INFO, "MIC", "1 s: peak %d, zero samples %d of %d, record() failures %d", loggedPeak, loggedZeroSamples,
           loggedBlocks * RECORD_BLOCK_SAMPLES, recordCallFailures);
      loggedPeak = 0; loggedZeroSamples = 0; loggedBlocks = 0;
    }
    if (scopeBlock) {
      if (scopeBlockFed < RECORD_BLOCK_SAMPLES) feedScope(scopeBlock + scopeBlockFed, RECORD_BLOCK_SAMPLES - scopeBlockFed, false);
      memcpy(scopeBlock, block, RECORD_BLOCK_SAMPLES * sizeof(int16_t));
      scopeBlockFed = 0; scopeBlockStartMs = millis();
    } else {
      feedScope(block, RECORD_BLOCK_SAMPLES, false);
    }
    size_t bytes = samplesToKeep * sizeof(int16_t);
    if (wavFile.write((const uint8_t*)block, bytes) != bytes) {
      writeFailed = true;
      logf(LEVEL_ERROR, "RECORDER", "SD write failed after %lu bytes", (unsigned long)dataBytesWritten);
    }
    else dataBytesWritten += bytes;
  };

  while (!stopRequested && !writeFailed) {
    serviceBackgroundTasks();
    int16_t* nextBlock = recordBlocks + (blockNumber % RECORD_BLOCK_COUNT) * blockStride;
    // record() queues the block and waits only if two are already queued,
    // so when it returns, the block from two calls ago is finished.
    if (!M5Cardputer.Mic.record(nextBlock, blockStride, RECORD_SAMPLE_RATE, captureStereo)) recordCallFailures++;
    if (blockNumber >= 2) writeFinishedBlock(blockNumber - 2);
    blockNumber++;

    // stop if the card is nearly full
    if (dataBytesWritten + 128 * 1024 > freeBytes) stopRequested = true;

    M5Cardputer.update();
    KeyPress press = readNavigationKey();
    if (press.any && (press.space || press.enter || press.back)) stopRequested = true;

    // screen
    uint32_t elapsedSeconds = (millis() - startMs) / 1000;
    clearScreen();
    drawStatusBar("RECORDER");
    bool blinkOn = (millis() / 500) % 2 == 0;
    if (blinkOn) screenCanvas.fillCircle(14, 28, 5, theme.alert);
    screenCanvas.drawCircle(14, 28, 7, theme.alert);
    screenCanvas.setFont(&fonts::FreeMonoBold9pt7b);
    screenCanvas.setTextDatum(middle_left);
    screenCanvas.setTextColor(theme.alert);
    screenCanvas.drawString("REC", 26, 28);
    drawBigNumber(formatDuration(elapsedSeconds).c_str(), SCREEN_WIDTH - 6, 18, SCREEN_WIDTH - 80, 24, theme.bright, top_right);
    screenCanvas.setFont(FONT_BODY);
    screenCanvas.setTextColor(theme.info);
    drawScrollingText(recordingTitle.c_str(), 8, 40, SCREEN_WIDTH - 16, 15, recordingTitleScroll);
    if (!namingWithClock) {
      screenCanvas.setFont(FONT_SMALL);
      screenCanvas.setTextDatum(middle_right);
      screenCanvas.drawString("(clock not set)", SCREEN_WIDTH - 8, 47);
    }
    feedScopeAsTimePasses();
    drawOscilloscope(4, 55, SCREEN_WIDTH - 8, 48, true);
    screenCanvas.setFont(FONT_SMALL);
    screenCanvas.setTextDatum(middle_left);
    screenCanvas.setTextColor(theme.info);
    screenCanvas.drawString("MIC", 4, 112);
    drawLevelMeter(26, 108, 30, 6, 8, currentAudioLevel());
    drawHintBar("OK or SPC stop and save");   // one key per keycap (the old text drew a "SPACE," cap)
    presentFrame();
  }

  // let the last two queued blocks finish, then save them
  uint32_t waitStartMs = millis();
  while (M5Cardputer.Mic.isRecording() && millis() - waitStartMs < 1000) {
    serviceBackgroundTasks();
    delay(5);
  }
  if (!writeFailed) {
    // The stop key's click lands in these last two blocks (the last 200 ms), which are still in memory: find
    // where it starts and cut just before it, with a short fade so the cut doesn't pop.
    int tailBlockCount = blockNumber >= 2 ? 2 : (blockNumber >= 1 ? 1 : 0);
    if (tailBlockCount) {
      int16_t* tailBlocks[2] = { blockAt(blockNumber - tailBlockCount), tailBlockCount == 2 ? blockAt(blockNumber - 1) : nullptr };
      for (int index = 0; index < tailBlockCount; ++index) foldBlockToMono(tailBlocks[index]);
      int tailSamples = tailBlockCount * RECORD_BLOCK_SAMPLES;
      auto tailSample = [&](int position) -> int16_t& { return tailBlocks[position / RECORD_BLOCK_SAMPLES][position % RECORD_BLOCK_SAMPLES]; };
      bool clickFound = false;
      int keptSamples = findStopClickStart(tailSamples, tailSample, clickFound);
      int fadeSamples = min(keptSamples, (int)(RECORD_SAMPLE_RATE * 15 / 1000));   // 15 ms fade-out
      for (int step = 0; step < fadeSamples; ++step) {
        int16_t& sample = tailSample(keptSamples - fadeSamples + step);
        sample = (int16_t)((int32_t)sample * (fadeSamples - step) / fadeSamples);
      }
      logf(LEVEL_INFO, "RECORDER", "trimmed the last %d ms (%s)", (tailSamples - keptSamples) * 1000 / (int)RECORD_SAMPLE_RATE,
           clickFound ? "key click found" : "no click found, fixed 60 ms");
      writeFinishedBlock(blockNumber - tailBlockCount, min(keptSamples, RECORD_BLOCK_SAMPLES), true);
      if (tailBlockCount == 2) writeFinishedBlock(blockNumber - 1, max(0, keptSamples - RECORD_BLOCK_SAMPLES), true);
    }
  }
  releaseMicrophone();
  heap_caps_free(recordBlocks);
  free(scopeBlock);
  logf(LEVEL_INFO, "RECORDER", "done: %lu bytes (%lu s)", (unsigned long)dataBytesWritten, (unsigned long)(dataBytesWritten / 2 / RECORD_SAMPLE_RATE));
  if (recordCallFailures) logf(LEVEL_WARN, "RECORDER", "Mic.record() refused %d blocks", recordCallFailures);
  flushLogToSd();

  // fill in the real sizes
  header.dataSize = dataBytesWritten;
  header.riffSize = 36 + dataBytesWritten;
  bool headerOk = wavFile.seek(0) && wavFile.write((const uint8_t*)&header, sizeof(header)) == sizeof(header);
  wavFile.close();
  if (!headerOk) logf(LEVEL_ERROR, "RECORDER", "couldn't write the WAV header of %s", fileName.c_str());

  if (writeFailed || !headerOk) {
    showRecorderError("SAVE PROBLEM", writeFailed ? "Write failed. Card full or removed?" : "Couldn't finish the file header");
    sdCardStillPresent();
  } else if (dataBytesWritten < RECORD_SAMPLE_RATE) {   // under half a second: throw away
    logf(LEVEL_INFO, "RECORDER", "under half a second, not kept");
    SD.remove(recordingPath(fileName));
  }
}

// ---------------------------------------------------------------- playback
void runPlaybackScreen(const String& fileName) {
  String recordingTitle = fileName.substring(0, fileName.length() - 4);
  TextScroll recordingTitleScroll;
  if (!requireSdCard("RECORDER")) return;
  if (!SD.exists(recordingPath(fileName))) { showRecorderError("CAN'T PLAY", "The file is gone"); return; }
  if (!startAudioEngine()) { showRecorderError("AUDIO ERROR", audioEngineRunning() ? "Previous audio is closing" : "Not enough memory to play"); return; }
  String fullPath = recordingPath(fileName);
  setAudioTapeDirection(0);
  requestAudio(AUDIO_REQUEST_FILE, fullPath.c_str());
  bool volumeChanged = false;
  CassetteDeck cassette_deck;

  for (;;) {
    M5Cardputer.update();
    KeyPress press = readNavigationKey();
    bool finished = audioFinished || (!audioConnecting && !audioIsPlaying() && !audioIsPaused);
    int8_t tape = !finished && audioIsPlaying() ? tapeDirectionFromKeys() : 0;
    setAudioTapeDirection(tape);
    if (press.any) {
      if (press.back) break;
      if (press.space || press.enter) {
        if (finished) requestAudio(AUDIO_REQUEST_FILE, fullPath.c_str());
        else requestAudio(AUDIO_REQUEST_PAUSE_TOGGLE, nullptr);
      }
      if ((press.left || press.right) && !finished) {
        int target = (int)audioCurrentSeconds + (press.right ? 5 : -5);
        pendingSeekSeconds = max(0, target);
        requestAudio(AUDIO_REQUEST_SEEK, nullptr);
      }
      if (volumeStepFromKey(press)) {
        int newVolume = speakerVolume + 12 * volumeStepFromKey(press);
        speakerVolume = constrain(newVolume, 0, 255);
        volumeChanged = true;
      }
    }

    uint32_t playedSeconds = audioCurrentSeconds, totalSeconds = audioDurationSeconds;
    clearScreen();
    drawStatusBar("PLAYER");
    screenCanvas.setFont(FONT_BODY);
    screenCanvas.setTextColor(theme.normal);
    drawScrollingText(recordingTitle.c_str(), 6, 18, SCREEN_WIDTH - 82, 15, recordingTitleScroll);
    const char* stateText = audioConnectFailed ? "ERROR" : finished ? "DONE" : tape < 0 ? "REWIND" :
                            tape > 0 ? "WIND" : audioIsPaused ? "PAUSED" : "PLAYING";
    uint16_t stateColor = audioConnectFailed ? theme.alert : finished ? theme.dim : audioIsPaused ? theme.accent : theme.good;
    screenCanvas.setFont(FONT_SMALL);
    screenCanvas.setTextDatum(middle_right);
    int badgeWidth = screenCanvas.textWidth(stateText) + 10;
    screenCanvas.fillRoundRect(SCREEN_WIDTH - badgeWidth - 4, 19, badgeWidth, 13, 3, stateColor);
    screenCanvas.setTextColor(theme.background);
    screenCanvas.drawString(stateText, SCREEN_WIDTH - 9, 26);
    if (audioConnectFailed && strlen(audioLastInfo)) {
      screenCanvas.setFont(FONT_SMALL); screenCanvas.setTextDatum(top_left); screenCanvas.setTextColor(theme.alert);
      screenCanvas.drawString(fitTextToWidth(audioLastInfo, SCREEN_WIDTH - 12), 6, 34);
    }
    // cassette instead of a progress bar: the tape pack on each reel shows how far along it is
    float played_fraction = totalSeconds ? (float)min(playedSeconds, totalSeconds) / totalSeconds : -1.0f;
    cassette_deck.update(played_fraction, !finished && audioIsPlaying() && !audioIsPaused, tape);
    cassette_deck.draw(played_fraction);
    drawOscilloscope(CASSETTE_SIDE_LEFT, 46, SCREEN_WIDTH - CASSETTE_SIDE_LEFT - 4, 52, true);
    screenCanvas.setFont(FONT_SMALL);
    screenCanvas.setTextDatum(top_left);
    screenCanvas.setTextColor(theme.accent);
    screenCanvas.drawString(formatDuration(playedSeconds), CASSETTE_SIDE_LEFT, 102);
    screenCanvas.setTextDatum(top_right);
    screenCanvas.setTextColor(theme.normal);
    screenCanvas.drawString(formatDuration(totalSeconds), SCREEN_WIDTH - 4, 102);
    screenCanvas.setTextDatum(top_left);
    screenCanvas.setTextColor(theme.info);
    screenCanvas.drawString("VOL " + String(speakerVolume * 100 / 255) + "%", CASSETTE_SIDE_LEFT, 112);
    if (finished) drawHintBar("SPC replay  DEL back");
    else drawHintBarPages("SPC pause  ,/ -5s +5s", "Hold Q/E tape  -= vol  DEL back");
    presentFrame();
    waitForNextFrame();   // paces to ~25 ms a frame instead of a fixed delay after it
  }
  setAudioTapeDirection(0);
  requestAudio(AUDIO_REQUEST_STOP, nullptr);
  delay(50);
  stopAudioEngine();
  if (volumeChanged) saveSettings();
}

// ---------------------------------------------------------------- LOOPBACK test
// Plays a 1 kHz tone through the speaker while recording, once per mic setup,
// and logs how loud the tone came back: "LOOPBACK setup N: tone T, peak P
// (silence: tone t, peak p)". The speaker and the mic share BCLK/LRCK (41/43),
// so M5's Speaker and Mic can't run together: this test opens ONE full-duplex
// I2S channel itself (out on 42, in on 46) and sets the codec up for both
// directions. Everything is allocated here and freed before it returns.
// Note: it tests the codec setup, not M5's Mic driver that recordings use.
static const uint32_t LOOPBACK_SAMPLE_RATE = 16000;
static const int LOOPBACK_BLOCK_FRAMES = 256;           // 16 ms of stereo per block
static const float LOOPBACK_TONE_HZ = 1000.0f;
static const int16_t LOOPBACK_TONE_AMPLITUDE = 6000;    // about -15 dB full scale

struct LoopbackMeasurement { float toneLevel; int peak; };

// Goertzel filter: how strong one frequency is, separately from noise.
struct ToneDetector {
  float coefficient, previous = 0, beforePrevious = 0; int sampleCount = 0;
  explicit ToneDetector(float frequency) : coefficient(2.0f * cosf(2.0f * PI * frequency / LOOPBACK_SAMPLE_RATE)) {}
  void add(int16_t sample) { float current = sample + coefficient * previous - beforePrevious; beforePrevious = previous; previous = current; sampleCount++; }
  float amplitude() const {
    if (!sampleCount) return 0;
    float power = previous * previous + beforePrevious * beforePrevious - coefficient * previous * beforePrevious;
    return 2.0f * sqrtf(max(0.0f, power)) / sampleCount;
  }
};

// The codec set up for playing and recording at once: M5's mic table plus
// its speaker table, with all clocks on (01: ADC clocks = BA, DAC clocks = B5, both = BF).
void writeLoopbackCodecBase() {
  static const uint8_t baseRegisters[][2] = {
    { 0x00, 0x80 }, { 0x01, 0xBF }, { 0x02, 0x18 }, { 0x0D, 0x01 }, { 0x0E, 0x02 }, { 0x12, 0x00 }, { 0x13, 0x10 },
    { 0x14, 0x10 }, { 0x17, 0xBF }, { 0x1C, 0x6A }, { 0x32, 0xBF }, { 0x37, 0x08 } };
  for (auto& registerPair : baseRegisters) writeCodecRegister(registerPair[0], registerPair[1]);
}

// Plays (tone or silence) and records for durationMs; measures the louder input channel.
LoopbackMeasurement playAndMeasure(i2s_chan_handle_t output, i2s_chan_handle_t input, int16_t* playBlock, int16_t* recordBlock,
                                   uint32_t durationMs, bool playTone, float& tonePhase) {
  ToneDetector leftTone(LOOPBACK_TONE_HZ), rightTone(LOOPBACK_TONE_HZ);
  int peakLeft = 0, peakRight = 0;
  const float phaseStep = 2.0f * PI * LOOPBACK_TONE_HZ / LOOPBACK_SAMPLE_RATE;
  const size_t blockBytes = LOOPBACK_BLOCK_FRAMES * 2 * sizeof(int16_t);
  uint32_t startMs = millis();
  while (millis() - startMs < durationMs) {
    serviceBackgroundTasks();
    if (pendingBackgroundAlerts) break;
    for (int frame = 0; frame < LOOPBACK_BLOCK_FRAMES; ++frame) {
      int16_t value = playTone ? (int16_t)(LOOPBACK_TONE_AMPLITUDE * sinf(tonePhase)) : 0;
      tonePhase += phaseStep; if (tonePhase > 2.0f * PI) tonePhase -= 2.0f * PI;
      playBlock[frame * 2] = value; playBlock[frame * 2 + 1] = value;
    }
    size_t bytesMoved = 0;
    i2s_channel_write(output, playBlock, blockBytes, &bytesMoved, 100);
    bytesMoved = 0;
    if (i2s_channel_read(input, recordBlock, blockBytes, &bytesMoved, 100) != ESP_OK) continue;
    int framesRead = bytesMoved / (2 * sizeof(int16_t));
    for (int frame = 0; frame < framesRead; ++frame) {
      int16_t left = recordBlock[frame * 2], right = recordBlock[frame * 2 + 1];
      leftTone.add(left); rightTone.add(right);
      peakLeft = max(peakLeft, abs((int)left)); peakRight = max(peakRight, abs((int)right));
    }
  }
  bool rightIsLouder = rightTone.amplitude() > leftTone.amplitude();
  return { rightIsLouder ? rightTone.amplitude() : leftTone.amplitude(), rightIsLouder ? peakRight : peakLeft };
}

// Returns the setup that heard the tone best (0 if none did, or it was cancelled).
uint8_t runMicLoopbackTest() {
  if (M5.getBoard() != m5::board_t::board_M5CardputerADV) { showRecorderError("LOOPBACK", "Only for the Cardputer ADV"); return 0; }
  stopAudioEngine();
  releaseMicrophone();
  if (M5Cardputer.Speaker.isRunning()) M5Cardputer.Speaker.end();
  const size_t blockBytes = LOOPBACK_BLOCK_FRAMES * 2 * sizeof(int16_t);
  int16_t* playBlock = (int16_t*)heap_caps_malloc(blockBytes, MALLOC_CAP_8BIT);
  int16_t* recordBlock = (int16_t*)heap_caps_malloc(blockBytes, MALLOC_CAP_8BIT);
  i2s_chan_handle_t output = nullptr, input = nullptr;
  auto cleanUp = [&]() {
    if (output) { i2s_channel_disable(output); i2s_del_channel(output); }
    if (input) { i2s_channel_disable(input); i2s_del_channel(input); }
    output = input = nullptr;
    backgroundAlertDeferred = false;
    heap_caps_free(playBlock); heap_caps_free(recordBlock);
  };
  if (!playBlock || !recordBlock) { cleanUp(); showRecorderError("MEMORY", "Not enough memory for LOOPBACK"); return 0; }

  i2s_chan_config_t channelConfig = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
  channelConfig.dma_desc_num = 4;
  channelConfig.dma_frame_num = LOOPBACK_BLOCK_FRAMES;
  esp_err_t status = i2s_new_channel(&channelConfig, &output, &input);
  i2s_std_config_t standardConfig = {
    .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(LOOPBACK_SAMPLE_RATE),
    .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
    .gpio_cfg = { .mclk = I2S_GPIO_UNUSED, .bclk = (gpio_num_t)CARDPUTER_I2S_BCLK_PIN, .ws = (gpio_num_t)CARDPUTER_I2S_LRCK_PIN,
                  .dout = (gpio_num_t)CARDPUTER_I2S_DATA_PIN, .din = GPIO_NUM_46, .invert_flags = { false, false, false } },
  };
  if (status == ESP_OK) status = i2s_channel_init_std_mode(output, &standardConfig);
  if (status == ESP_OK) status = i2s_channel_init_std_mode(input, &standardConfig);
  if (status == ESP_OK) status = i2s_channel_enable(output);
  if (status == ESP_OK) status = i2s_channel_enable(input);
  if (status != ESP_OK) {
    logf(LEVEL_ERROR, "MIC", "LOOPBACK couldn't open the I2S channel: %s", esp_err_to_name(status));
    cleanUp(); showRecorderError("LOOPBACK", String("I2S didn't start: ") + esp_err_to_name(status)); return 0;
  }
  backgroundAlertDeferred = true;
  logf(LEVEL_INFO, "MIC", "LOOPBACK start (1 kHz tone, 16 kHz duplex on I2S0), %s", memorySnapshot().c_str());

  LoopbackMeasurement toneResults[MIC_SETUP_COUNT] = {};
  float tonePhase = 0;
  bool cancelled = false;
  for (int setupNumber = 1; setupNumber <= MIC_SETUP_COUNT && !cancelled; ++setupNumber) {
    clearScreen(); drawStatusBar("LOOPBACK");
    drawMessagePanel("LISTENING", micSetupNames[setupNumber - 1], "Beeps OK. DEL stops", false);
    presentFrame();
    writeLoopbackCodecBase();
    applyMicSetup(setupNumber);                                   // arms the codec for 5-9 (the clock is running)
    playAndMeasure(output, input, playBlock, recordBlock, 1000, false, tonePhase);   // analog warm-up, discarded
    LoopbackMeasurement silence = playAndMeasure(output, input, playBlock, recordBlock, 300, false, tonePhase);
    LoopbackMeasurement tone = playAndMeasure(output, input, playBlock, recordBlock, 500, true, tonePhase);
    playAndMeasure(output, input, playBlock, recordBlock, 100, false, tonePhase);    // let the tone die away
    toneResults[setupNumber - 1] = tone;
    logf(LEVEL_INFO, "MIC", "LOOPBACK setup %d: tone %.0f, peak %d (silence: tone %.0f, peak %d)", setupNumber, tone.toneLevel, tone.peak,
         silence.toneLevel, silence.peak);
    flushLogToSd();
    M5Cardputer.update();
    if (readNavigationKey().back || pendingBackgroundAlerts) cancelled = true;
  }
  cleanUp();
  // the codec is left as is: M5's Mic.begin() / Speaker.begin() write their own tables when they start again
  if (cancelled) { logf(LEVEL_INFO, "MIC", "LOOPBACK cancelled"); return 0; }

  uint8_t bestSetup = 0; float bestLevel = 0;
  for (int index = 0; index < MIC_SETUP_COUNT; ++index)
    if (toneResults[index].toneLevel > bestLevel) { bestLevel = toneResults[index].toneLevel; bestSetup = index + 1; }
  const float HEARD_THE_TONE = 50.0f;   // in sample units; a dead input gives single digits
  if (bestLevel < HEARD_THE_TONE) bestSetup = 0;
  logf(bestSetup ? LEVEL_INFO : LEVEL_ERROR, "MIC", "LOOPBACK result: %s (best tone level %.0f)",
       bestSetup ? micSetupNames[bestSetup - 1] : "no setup heard the tone", bestLevel);

  // results screen: two columns of tone levels, ENTER keeps the best setup
  for (;;) {
    M5Cardputer.update();
    clearScreen(); drawStatusBar("LOOPBACK");
    screenCanvas.setFont(FONT_SMALL); screenCanvas.setTextDatum(top_left);
    for (int index = 0; index < MIC_SETUP_COUNT; ++index) {
      int column = index < 5 ? 0 : 1, row = index < 5 ? index : index - 5;
      screenCanvas.setTextColor(index + 1 == bestSetup ? theme.good : theme.normal);
      char cell[24]; snprintf(cell, sizeof(cell), "SETUP %d: %.0f", index + 1, toneResults[index].toneLevel);
      screenCanvas.drawString(cell, 8 + column * 118, 22 + row * 14);
    }
    screenCanvas.setFont(FONT_BODY); screenCanvas.setTextColor(bestSetup ? theme.good : theme.alert);
    screenCanvas.drawString(bestSetup ? ("BEST: " + String(micSetupNames[bestSetup - 1])).c_str() : "NO SETUP HEARD THE TONE", 8, 96);
    drawHintBar(bestSetup ? "OK keep best setup  DEL back" : "DEL back");
    presentFrame();
    KeyPress press = readNavigationKey();
    if (press.back) return 0;
    if (press.enter && bestSetup) return bestSetup;
    waitForNextFrame();   // paces to ~25 ms a frame instead of a fixed delay after it
  }
}

// ---------------------------------------------------------------- mic test
// Talk into the Cardputer and flip between the mic setups (keys 1-9).
// Whichever one moves the meter, press ENTER to keep it for recordings.
void runMicTestScreen() {
  const uint8_t savedMode = micSetupMode;
  // 3 rotating blocks of 800 stereo frames (or 800 mono samples); only allocated while this screen is open
  int16_t (*testBlocks)[1600] = (int16_t (*)[1600])heap_caps_malloc(3 * 1600 * sizeof(int16_t), MALLOC_CAP_8BIT);
  if (!testBlocks) { showRecorderError("MEMORY", "Not enough memory for the mic test"); return; }
  int blockNumber = 0;
  int16_t peakLeft = 0, peakRight = 0, shownPeakLeft = 0, shownPeakRight = 0;
  uint32_t lastPeakResetMs = millis();
  switchToMicrophone();
  clearScope();
  for (;;) {
    bool stereo = micSetupIsStereo(micSetupMode);
    int16_t* nextBlock = testBlocks[blockNumber % 3];
    M5Cardputer.Mic.record(nextBlock, stereo ? 1600 : 800, RECORD_SAMPLE_RATE, stereo);
    if (blockNumber >= 2) {
      int16_t* doneBlock = testBlocks[(blockNumber - 2) % 3];
      if (stereo) {
        for (int frame = 0; frame < 800; ++frame) {
          peakLeft = max(peakLeft, (int16_t)abs(doneBlock[frame * 2]));
          peakRight = max(peakRight, (int16_t)abs(doneBlock[frame * 2 + 1]));
        }
        feedScope(doneBlock, 1600, true);
      } else {
        for (int sample = 0; sample < 800; ++sample) peakLeft = max(peakLeft, (int16_t)abs(doneBlock[sample]));
        feedScope(doneBlock, 800, false);
      }
    }
    blockNumber++;
    if (millis() - lastPeakResetMs > 1000) {
      lastPeakResetMs = millis();
      shownPeakLeft = peakLeft; shownPeakRight = peakRight;
      char line[80];
      if (stereo) snprintf(line, sizeof(line), "MICTEST setup %d: peak L %d  R %d", micSetupMode, peakLeft, peakRight);
      else snprintf(line, sizeof(line), "MICTEST setup %d: peak %d", micSetupMode, peakLeft);
      queueLogLine(line);
      flushLogToSd();
      peakLeft = 0; peakRight = 0;
    }

    M5Cardputer.update();
    KeyPress press = readNavigationKey();
    if (press.any) {
      if (press.typedCharacter >= '1' && press.typedCharacter <= '0' + MIC_SETUP_COUNT) {
        micSetupMode = press.typedCharacter - '0';
        releaseMicrophone();
        switchToMicrophone();
        blockNumber = 0; clearScope();
      }
      if (press.typedCharacter == 'l' || press.typedCharacter == 'L') {
        releaseMicrophone();
        uint8_t bestSetup = runMicLoopbackTest();
        if (bestSetup) { micSetupMode = bestSetup; logf(LEVEL_INFO, "MIC", "LOOPBACK picked setup %d (ENTER on MIC TEST saves it)", bestSetup); }
        switchToMicrophone();
        blockNumber = 0; clearScope();
      }
      if (press.enter) { saveSettings(); logf(LEVEL_INFO, "MIC", "MIC TEST saved setup %d", micSetupMode); break; }
      if (press.back) { micSetupMode = savedMode; break; }
    }

    clearScreen();
    drawStatusBar("MIC TEST");
    screenCanvas.setFont(FONT_BODY);
    screenCanvas.setTextDatum(top_left);
    screenCanvas.setTextColor(theme.accent);
    String peakText = stereo ? "L " + String(shownPeakLeft) + "  R " + String(shownPeakRight) : "PEAK " + String(shownPeakLeft);
    screenCanvas.drawString(fitTextToWidth(micSetupNames[micSetupMode - 1], SCREEN_WIDTH - 18 - screenCanvas.textWidth(peakText)), 6, 19);
    screenCanvas.setTextColor(theme.info);
    screenCanvas.setTextDatum(top_right);
    screenCanvas.drawString(peakText, SCREEN_WIDTH - 6, 19);
    drawOscilloscope(4, 35, SCREEN_WIDTH - 8, 56, true);
    screenCanvas.setFont(FONT_SMALL);
    screenCanvas.setTextDatum(middle_left);
    screenCanvas.setTextColor(theme.info);
    screenCanvas.drawString("LEVEL", 4, 101);
    drawLevelMeter(36, 97, 32, 5, 8, currentAudioLevel());
    screenCanvas.setTextColor(theme.dim);
    screenCanvas.drawString("Quiet: ~10  Speech: 1000+", 4, CONTENT_BOTTOM - 7);
    drawHintBarPages("1-9 pick  L loopback  OK keep", "DEL back");
    presentFrame();
  }
  uint32_t waitStartMs = millis();
  while (M5Cardputer.Mic.isRecording() && millis() - waitStartMs < 500) {
    serviceBackgroundTasks();
    delay(5);   // let queued blocks finish before freeing
  }
  releaseMicrophone();
  heap_caps_free(testBlocks);
}

// ---------------------------------------------------------------- list
void drawRecordingsList(const std::vector<RecordingInfo>& recordings, int selectedIndex, int firstVisibleIndex) {
  clearScreen();
  drawStatusBar("RECORDER");
  const int rowHeight = 15, listTop = STATUS_BAR_HEIGHT + 1, visibleRows = 7;
  if (recordings.empty()) {
    // big mic graphic
    int centerX = SCREEN_WIDTH / 2, centerY = 58;
    screenCanvas.drawRoundRect(centerX - 9, centerY - 26, 18, 32, 9, theme.bright);
    screenCanvas.drawArc(centerX, centerY - 6, 16, 14, 0, 180, theme.normal);
    screenCanvas.drawFastVLine(centerX, centerY + 10, 8, theme.normal);
    screenCanvas.drawFastHLine(centerX - 8, centerY + 18, 17, theme.normal);
    screenCanvas.setFont(FONT_BODY);
    screenCanvas.setTextDatum(top_center);
    screenCanvas.setTextColor(theme.info);
    screenCanvas.drawString("No recordings yet. Press R.", centerX, centerY + 24);
  }
  if (!recordings.empty() && selectedIndex >= firstVisibleIndex) beginListRows(listTop, rowHeight, selectedIndex - firstVisibleIndex);
  for (int row = 0; row < visibleRows; ++row) {
    int itemIndex = firstVisibleIndex + row;
    if (itemIndex >= (int)recordings.size()) break;
    String shownName = recordings[itemIndex].fileName;
    shownName = shownName.substring(0, shownName.length() - 4);
    // a voice memo's length follows from its size; a radio recording (.mp3, the station's own bitrate) shows its size
    char rightText[12];
    const String& itemName = recordings[itemIndex].fileName;
    bool isMp3 = itemName.endsWith(".mp3") || itemName.endsWith(".MP3");
    if (isMp3) {
      uint32_t kilobytes = recordings[itemIndex].sizeBytes / 1024;
      if (kilobytes >= 1024) snprintf(rightText, sizeof(rightText), "%lu.%lu MB", (unsigned long)(kilobytes / 1024), (unsigned long)(kilobytes % 1024 * 10 / 1024));
      else snprintf(rightText, sizeof(rightText), "%lu KB", (unsigned long)kilobytes);
    } else {
      uint32_t seconds = recordings[itemIndex].sizeBytes > 44 ? (recordings[itemIndex].sizeBytes - 44) / (RECORD_SAMPLE_RATE * 2) : 0;
      snprintf(rightText, sizeof(rightText), "%s", formatDuration(seconds).c_str());
    }
    drawListRow(listTop + row * rowHeight, rowHeight, itemIndex == selectedIndex, shownName, rightText, theme.normal, theme.accent, 50);
  }
  drawHintBarPages("R record  OK play  D delete", clockIsSet() ? "M mic test  DEL back" : "M mic test  (clock not set)  DEL back");
  presentFrame();
}

void runRecorderApp() {
  if (!requireSdCard("RECORDER")) return;
  static String lastSelectedFile;
  std::vector<RecordingInfo> recordings = listRecordings();
  int selectedIndex = 0, firstVisibleIndex = 0;
  auto lastRecording = std::find_if(recordings.begin(), recordings.end(), [&](const RecordingInfo& recording) {
    return recording.fileName == lastSelectedFile;
  });
  if (lastRecording != recordings.end()) selectedIndex = lastRecording - recordings.begin();
  for (;;) {
    M5Cardputer.update();
    KeyPress press = readNavigationKey();
    if (press.any) {
      if (press.back) break;
      if (press.up && selectedIndex > 0) selectedIndex--;
      if (press.down && selectedIndex < (int)recordings.size() - 1) selectedIndex++;
      if (press.typedCharacter == 'r' || press.typedCharacter == 'R' || press.space) {
        runRecordingScreen();
        if (!requireSdCard("RECORDER")) break;
        recordings = listRecordings(); selectedIndex = 0; firstVisibleIndex = 0;
      }
      if (press.typedCharacter == 'm' || press.typedCharacter == 'M') runMicTestScreen();
      if (!recordings.empty() && press.enter) {
        runPlaybackScreen(recordings[selectedIndex].fileName);
        if (!requireSdCard("RECORDER")) break;
      }
      if (!recordings.empty() && (press.typedCharacter == 'd' || press.typedCharacter == 'D')) {
        String shownName = recordings[selectedIndex].fileName;
        if (askYesNo("DELETE RECORDING", "Delete \"" + shownName.substring(0, shownName.length() - 4) + "\"?")) {
          if (!SD.remove(recordingPath(recordings[selectedIndex].fileName))) showRecorderError("DELETE FAILED", "The card may be missing");
          recordings = listRecordings();
          if (selectedIndex >= (int)recordings.size()) selectedIndex = max(0, (int)recordings.size() - 1);
        }
      }
    }
    if (selectedIndex < firstVisibleIndex) firstVisibleIndex = selectedIndex;
    if (selectedIndex >= firstVisibleIndex + 7) firstVisibleIndex = selectedIndex - 6;
    drawRecordingsList(recordings, selectedIndex, firstVisibleIndex);
    waitForNextFrame();   // paces to ~25 ms a frame instead of a fixed delay after it
  }
  lastSelectedFile = recordings.empty() ? String() : recordings[selectedIndex].fileName;
}
