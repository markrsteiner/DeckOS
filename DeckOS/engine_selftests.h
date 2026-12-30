// =====================================================================
//  On-device self-tests for DeckOS's own audio engine, run over USB by
//  ralph/tools/device_test.ps1 (run_tests.py --device). Each one MEASURES
//  the real thing and reports the numbers; PASS only when the condition
//  listed next to its command in ralph/run_tests.py holds.
// =====================================================================
#pragma once
#include "core.h"
#include "serial_commands.h"
#include "mp3_stream_decoder.h"
#include "test_tone_mp3.h"
#include "engine_speaker_output.h"
#include "deckos_audio_engine.h"
#include "radio_recording.h"
#include <NetworkServer.h>
#include <math.h>

// ---------------------------------------------------------------- selftest_decode
// Decodes the built-in tone MP3 on the chip, in a task shaped like the engine's decode task (core 1, 24 KB stack:
// minimp3 keeps ~16 KB of scratch on the stack per frame), output to nowhere.
// PASS: every frame decodes (78 frames, measured on the PC), 44100 Hz / 2 ch, the 1 kHz tone is there,
// and the average decode time per frame is < 25% of a frame's duration (1152 samples = 26.1 ms at 44.1 kHz).
struct DecodeSelfTestResult {
  volatile bool finished;
  bool decoderStarted;
  uint32_t frames;
  int sampleRate, channels;
  uint32_t totalDecodeUs, worstDecodeUs;
  double toneAmplitude, totalRms;
  uint32_t stackBytesNeverUsed;
  uint32_t freeHeapWhileDecoding;   // sampled inside the task, with its stack and buffers allocated
};

void decodeSelfTestTask(void* parameter) {
  DecodeSelfTestResult* result = (DecodeSelfTestResult*)parameter;
  Mp3StreamDecoder decoder;
  int16_t* pcm = (int16_t*)malloc(MP3_MAX_SAMPLES_PER_FRAME * sizeof(int16_t));
  result->decoderStarted = pcm && decoder.begin();
  result->freeHeapWhileDecoding = ESP.getFreeHeap();
  if (result->decoderStarted) {
    size_t position = 0;
    double coefficient = 0, previous = 0, beforePrevious = 0, sumSquares = 0;
    long samplesSoFar = 0, toneSamples = 0;
    while (position < TEST_TONE_MP3_BYTES) {
      size_t windowLength = TEST_TONE_MP3_BYTES - position;
      if (windowLength > 4096) windowLength = 4096;   // the same window the engine will keep
      size_t consumed = 0;
      Mp3FrameInfo info;
      int64_t startUs = esp_timer_get_time();
      int samples = decoder.decodeFrame(testToneMp3 + position, windowLength, consumed, pcm, info);
      uint32_t elapsedUs = (uint32_t)(esp_timer_get_time() - startUs);
      if (samples > 0) {
        result->totalDecodeUs += elapsedUs;
        if (elapsedUs > result->worstDecodeUs) result->worstDecodeUs = elapsedUs;
        if (!result->sampleRate) {
          result->sampleRate = info.sampleRate; result->channels = info.channels;
          coefficient = 2 * cos(2 * M_PI * 1000.0 / info.sampleRate);
        }
        for (int index = 0; index < samples; ++index) {
          if (samplesSoFar + index <= info.sampleRate / 10) continue;   // skip the encoder's start-up, like the PC test
          double sample = pcm[index * info.channels];
          double current = sample + coefficient * previous - beforePrevious;
          beforePrevious = previous; previous = current;
          sumSquares += sample * sample; toneSamples++;
        }
        samplesSoFar += samples;
      }
      if (consumed == 0) break;   // the whole file is in memory: "need more" means the end
      position += consumed;
    }
    if (toneSamples) {
      double power = previous * previous + beforePrevious * beforePrevious - coefficient * previous * beforePrevious;
      result->toneAmplitude = 2 * sqrt(power > 0 ? power : 0) / toneSamples;
      result->totalRms = sqrt(sumSquares / toneSamples);
    }
    result->frames = decoder.framesDecoded();
  }
  decoder.end();
  free(pcm);
  result->stackBytesNeverUsed = uxTaskGetStackHighWaterMark(nullptr);
  result->finished = true;
  vTaskDelete(nullptr);
}

void handleDecodeSelfTest(const char* arguments) {
  static const uint32_t DECODE_TASK_STACK_BYTES = 24 * 1024;
  uint32_t freeBefore = ESP.getFreeHeap();
  uint32_t biggestBefore = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
  DecodeSelfTestResult* result = (DecodeSelfTestResult*)calloc(1, sizeof(DecodeSelfTestResult));
  if (!result) { reportSerialResult(currentSerialTestName(), false, "no memory for the result"); return; }
  TaskHandle_t task = nullptr;
  BaseType_t created = xTaskCreatePinnedToCore(decodeSelfTestTask, "mp3 selftest", DECODE_TASK_STACK_BYTES, result, 5, &task, 1);
  if (created != pdPASS) {
    free(result);
    reportSerialResult(currentSerialTestName(), false, "couldn't start a task with a %lu-byte stack (free %lu, biggest %lu)",
                       (unsigned long)DECODE_TASK_STACK_BYTES, (unsigned long)freeBefore, (unsigned long)biggestBefore);
    return;
  }
  uint32_t lowestFreeDuring = freeBefore;
  uint32_t startMs = millis();
  while (!result->finished && millis() - startMs < 20000) {
    uint32_t freeNow = ESP.getFreeHeap();
    if (freeNow < lowestFreeDuring) lowestFreeDuring = freeNow;
    delay(5);
  }
  if (!result->finished) {
    reportSerialResult(currentSerialTestName(), false, "decode task didn't finish within 20 s (frames so far %lu)", (unsigned long)result->frames);
    return;   // the task still owns `result`; leak it rather than free memory it may write to
  }
  delay(20);   // let the idle task free the deleted task's stack
  uint32_t freeAfter = ESP.getFreeHeap();
  static const uint32_t EXPECTED_FRAMES = 78;              // measured on the PC with the same file
  static const double FRAME_US_AT_44K = 1152.0 * 1e6 / 44100.0;
  double averageUs = result->frames ? (double)result->totalDecodeUs / result->frames : 0;
  double cpuShare = averageUs / FRAME_US_AT_44K;
  double toneShare = result->totalRms > 0 ? result->toneAmplitude / sqrt(2.0) / result->totalRms : 0;
  bool passed = result->decoderStarted && result->frames >= EXPECTED_FRAMES && result->sampleRate == 44100 && result->channels == 2 &&
                toneShare > 0.9 && result->toneAmplitude > 2048 * 0.6 && result->toneAmplitude < 2048 * 1.3 && cpuShare < 0.25;
  reportSerialResult(currentSerialTestName(), passed,
                     "frames=%lu/%lu rate=%d ch=%d tone=%.0f pure=%.3f us_per_frame=%.0f worst_us=%lu cpu=%.1f%% stack_unused=%lu "
                     "heap_before=%lu while_decoding=%lu (task+decoder use %lu) after=%lu",
                     (unsigned long)result->frames, (unsigned long)EXPECTED_FRAMES, result->sampleRate, result->channels, result->toneAmplitude,
                     toneShare, averageUs, (unsigned long)result->worstDecodeUs, cpuShare * 100, (unsigned long)result->stackBytesNeverUsed,
                     (unsigned long)freeBefore, (unsigned long)result->freeHeapWhileDecoding,
                     (unsigned long)(freeBefore - result->freeHeapWhileDecoding), (unsigned long)freeAfter);
  (void)lowestFreeDuring;
  free(result);
}

// ---------------------------------------------------------------- selftest_speaker
// The built-in tone, decoded and played straight through the new speaker output (no ring yet), quietly.
// PASS: output starts at 44.1 kHz, 0 underruns between the first and last write, and it takes 2.04 s +-10%
// (78 frames x 1152 samples / 44100 Hz = 2.037 s).
struct SpeakerSelfTestResult { volatile bool finished; bool outputStarted; uint32_t frames, underruns, playMs; uint32_t stackBytesNeverUsed; };

void speakerSelfTestTask(void* parameter) {
  SpeakerSelfTestResult* result = (SpeakerSelfTestResult*)parameter;
  Mp3StreamDecoder decoder;
  int16_t* pcm = (int16_t*)malloc(MP3_MAX_SAMPLES_PER_FRAME * sizeof(int16_t));
  if (pcm && decoder.begin() && beginSpeakerOutput(44100)) {
    result->outputStarted = true;
    uint8_t savedVolume = speakerOutput.volume;
    speakerOutput.volume = 40;                       // quiet: it's a test tone
    size_t position = 0;
    uint32_t startMs = 0;
    bool first = true;
    while (position < TEST_TONE_MP3_BYTES) {
      size_t windowLength = TEST_TONE_MP3_BYTES - position < 4096 ? TEST_TONE_MP3_BYTES - position : 4096;
      size_t consumed = 0; Mp3FrameInfo info;
      int samples = decoder.decodeFrame(testToneMp3 + position, windowLength, consumed, pcm, info);
      if (samples > 0) {
        writeSpeakerOutput(pcm, samples, info.channels, 100);
        if (first) { first = false; startMs = millis(); speakerOutput.underruns.store(0); }   // count from the first real audio
      }
      if (consumed == 0) break;
      position += consumed;
    }
    result->underruns = speakerOutput.underruns.load();   // before the queue drains at the end
    result->playMs = millis() - startMs;
    result->frames = decoder.framesDecoded();
    delay(60);                                             // let the last DMA buffers play out
    speakerOutput.volume = savedVolume;
    endSpeakerOutput();
  }
  decoder.end();
  free(pcm);
  result->stackBytesNeverUsed = uxTaskGetStackHighWaterMark(nullptr);
  result->finished = true;
  vTaskDelete(nullptr);
}

void handleSpeakerSelfTest(const char* arguments) {
  stopAudioEngine();          // the engine owns the speaker while it runs
  releaseMicrophone();
  SpeakerSelfTestResult* result = (SpeakerSelfTestResult*)calloc(1, sizeof(SpeakerSelfTestResult));
  if (!result) { reportSerialResult(currentSerialTestName(), false, "no memory for the result"); return; }
  if (xTaskCreatePinnedToCore(speakerSelfTestTask, "spk selftest", 24 * 1024, result, 5, nullptr, 1) != pdPASS) {
    free(result); reportSerialResult(currentSerialTestName(), false, "couldn't start the task"); return;
  }
  uint32_t startMs = millis();
  while (!result->finished && millis() - startMs < 15000) delay(10);
  if (!result->finished) { reportSerialResult(currentSerialTestName(), false, "didn't finish within 15 s"); return; }
  double expectedMs = 78 * 1152 * 1000.0 / 44100;
  bool timingOk = result->playMs > expectedMs * 0.9 && result->playMs < expectedMs * 1.1;
  bool passed = result->outputStarted && result->frames >= 78 && result->underruns == 0 && timingOk;
  reportSerialResult(currentSerialTestName(), passed, "output=%s frames=%lu underruns=%lu play_ms=%lu (expected %.0f) dma=%dx%d stack_unused=%lu free=%lu",
                     result->outputStarted ? "ok" : "FAILED", (unsigned long)result->frames, (unsigned long)result->underruns,
                     (unsigned long)result->playMs, expectedMs, SPEAKER_DMA_BUFFERS, SPEAKER_DMA_FRAMES,
                     (unsigned long)result->stackBytesNeverUsed, (unsigned long)ESP.getFreeHeap());
  free(result);
}

// ---------------------------------------------------------------- selftest_playback
// The built-in tone through the WHOLE engine: requestAudio -> source task -> ring -> decode task -> speaker.
// PASS: all 78 frames, 0 underruns from the first sound to the end, and 2.04 s +-10% from the first sound to the end.
void handlePlaybackSelfTest(const char* arguments) {
  stopAudioEngine();
  releaseMicrophone();
  uint8_t savedVolume = speakerVolume;
  speakerVolume = 30;   // quiet: it's a test tone
  uint32_t freeBefore = ESP.getFreeHeap();
  if (!startAudioEngine()) {
    speakerVolume = savedVolume;
    reportSerialResult(currentSerialTestName(), false, "engine didn't start (free %lu, biggest %lu)", (unsigned long)ESP.getFreeHeap(),
                       (unsigned long)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
    return;
  }
  uint32_t freeAfterStart = ESP.getFreeHeap();
  requestAudio(AUDIO_REQUEST_FILE, BUILT_IN_TONE_SOURCE);
  uint32_t lowestFree = freeAfterStart, startMs = millis();
  while (!audioFinished && !audioConnectFailed && millis() - startMs < 10000) {
    uint32_t freeNow = ESP.getFreeHeap();
    if (freeNow < lowestFree) lowestFree = freeNow;
    delay(5);
  }
  uint32_t underruns = speakerOutput.underruns.load(), stalls = newEngine.stallsWhilePlaying.load();
  uint32_t frames = newEngine.decoder.framesDecoded();
  uint32_t playedMs = newEngine.finishedMs && newEngine.firstSoundMs ? newEngine.finishedMs - newEngine.firstSoundMs : 0;
  uint32_t firstSoundAfterMs = newEngine.firstSoundMs ? newEngine.firstSoundMs - startMs : 0;
  bool finished = audioFinished;
  stopAudioEngine();
  delay(30);
  uint32_t freeAfterStop = ESP.getFreeHeap();
  speakerVolume = savedVolume;
  double expectedMs = 78 * 1152 * 1000.0 / 44100;
  bool passed = finished && frames >= 78 && underruns == 0 && playedMs > expectedMs * 0.9 && playedMs < expectedMs * 1.1;
  reportSerialResult(currentSerialTestName(), passed,
                     "finished=%d frames=%lu underruns=%lu ring_stalls=%lu first_sound_ms=%lu played_ms=%lu (expected %.0f) "
                     "engine_uses=%lu (start %lu + playing %lu) heap_before=%lu after_stop=%lu",
                     finished, (unsigned long)frames, (unsigned long)underruns, (unsigned long)stalls, (unsigned long)firstSoundAfterMs,
                     (unsigned long)playedMs, expectedMs, (unsigned long)(freeBefore - lowestFree), (unsigned long)(freeBefore - freeAfterStart),
                     (unsigned long)(freeAfterStart - lowestFree), (unsigned long)freeBefore, (unsigned long)freeAfterStop);
}

// ---------------------------------------------------------------- selftest_stream / selftest_https
// Plays a station from the real station list through the engine, quietly.
// PASS (stream): first sound within 10 s, 20 s of play, 0 underruns after the first 3 s, free heap never below 30 KB.
// PASS (https): the same, except free heap never below 24 KB (measured ~27 KB: TLS + Wi-Fi
// receive buffers are fixed in the core), and the link is https and the connection that plays is TLS (no http fallback).
int findStationForSelfTest(const char* name) {
  if (radioStations.empty()) loadRadioStations();
  for (size_t index = 0; index < radioStations.size(); ++index) {
    String key = stationKey(radioStations[index]);
    if (key == name || radioStations[index].callSign == name || key.startsWith(String(name) + " ")) return (int)index;
  }
  return -1;
}

// describeExtras (optional) adds a note to the report just before the engine stops (is the Bluetooth link still up?).
void runStreamUrlSelfTest(const String& url, bool requireHttps, void (*describeExtras)(char* text, size_t capacity) = nullptr) {
  if (WiFi.status() != WL_CONNECTED) { reportSerialResult(currentSerialTestName(), false, "Wi-Fi not connected"); return; }
  stopAudioEngine();
  releaseMicrophone();
  uint8_t savedVolume = speakerVolume;
  speakerVolume = 20;
  uint32_t freeBefore = ESP.getFreeHeap();
  if (!startAudioEngine()) {
    speakerVolume = savedVolume;
    reportSerialResult(currentSerialTestName(), false, "engine didn't start (free %lu)", (unsigned long)ESP.getFreeHeap());
    return;
  }
  requestAudio(AUDIO_REQUEST_STREAM, url.c_str());
  static const uint32_t FIRST_SOUND_LIMIT_MS = 10000, PLAY_MS = 20000, SETTLE_MS = 3000;
  uint32_t startMs = millis(), lowestFree = ESP.getFreeHeap(), lowestBiggest = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
  uint32_t underrunsAtSettle = 0; bool settled = false;
  uint32_t lowestFreeBeforeSound = lowestFree, lowestFreeWhilePlaying = 0xFFFFFFFF;
  while (true) {
    uint32_t now = millis();
    uint32_t freeNow = ESP.getFreeHeap(), biggestNow = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
    if (freeNow < lowestFree) lowestFree = freeNow;
    if (biggestNow < lowestBiggest) lowestBiggest = biggestNow;
    uint32_t firstSound = newEngine.firstSoundMs;
    if (firstSound && (int32_t)(firstSound - startMs) < 0) firstSound = 0;   // only a first sound after our own request counts
    if (!firstSound) { if (freeNow < lowestFreeBeforeSound) lowestFreeBeforeSound = freeNow; }
    else if (freeNow < lowestFreeWhilePlaying) lowestFreeWhilePlaying = freeNow;
    if (audioConnectFailed) break;
    if (!firstSound && now - startMs > FIRST_SOUND_LIMIT_MS) break;
    if (firstSound && !settled && now - firstSound >= SETTLE_MS) { settled = true; underrunsAtSettle = speakerOutput.underruns.load(); }
    if (firstSound && now - firstSound >= PLAY_MS) break;
    if (audioFinished) break;
    delay(20);
  }
  uint32_t firstSoundMs = newEngine.firstSoundMs ? newEngine.firstSoundMs - startMs : 0;
  uint32_t playedMs = newEngine.firstSoundMs ? millis() - newEngine.firstSoundMs : 0;
  uint32_t underrunsAfterSettle = settled ? speakerOutput.underruns.load() - underrunsAtSettle : 0;
  uint32_t stalls = newEngine.stallsWhilePlaying.load();
  bool playedOverHttps = networkStream.isHttps;
  uint32_t sourceStackUnused = newEngine.sourceTask ? uxTaskGetStackHighWaterMark(newEngine.sourceTask) : 0;
  uint32_t decodeStackUnused = newEngine.decodeTask ? uxTaskGetStackHighWaterMark(newEngine.decodeTask) : 0;
  uint32_t ringBytes = newEngine.ring.capacity();
  int redirects = networkStream.redirectsFollowed;
  unsigned long kilobytes = (unsigned long)(networkStream.bytesReceived / 1024);
  uint32_t rate = newEngine.sampleRate;
  char title[48]; snprintf(title, sizeof(title), "%s", audioStreamTitle);
  char failure[64]; snprintf(failure, sizeof(failure), "%s", audioLastInfo);
  char extras[72] = ""; if (describeExtras) describeExtras(extras, sizeof(extras));
  bool failed = audioConnectFailed;
  stopAudioEngine();
  speakerVolume = savedVolume;
  bool passed = !failed && newEngine.firstSoundMs && firstSoundMs <= FIRST_SOUND_LIMIT_MS && playedMs >= PLAY_MS && settled &&
                underrunsAfterSettle == 0 && lowestFree >= (requireHttps ? 24u : 30u) * 1024;
  if (requireHttps) passed = passed && url.startsWith("https://") && playedOverHttps;
  reportSerialResult(currentSerialTestName(), passed,
                     "%s stack_free src=%lu dec=%lu first_sound_ms=%lu played_ms=%lu underruns_after_3s=%lu ring_stalls=%lu %s redirects=%d kb=%lu rate=%lu "
                     "lowest_free=%lu (connecting %lu, playing %lu) lowest_biggest=%lu heap_before=%lu ring=%lu title=\"%.24s\"%s%s%s",
                     failed ? "FAILED" : "ok", (unsigned long)sourceStackUnused, (unsigned long)decodeStackUnused, (unsigned long)firstSoundMs, (unsigned long)playedMs, (unsigned long)underrunsAfterSettle,
                     (unsigned long)stalls, playedOverHttps ? "https" : "http", redirects, kilobytes, (unsigned long)rate,
                     (unsigned long)lowestFree, (unsigned long)lowestFreeBeforeSound, (unsigned long)lowestFreeWhilePlaying, (unsigned long)lowestBiggest, (unsigned long)freeBefore, (unsigned long)ringBytes,
                     title,
                     failure[0] ? " info=" : "", failure, extras);
}

void runStreamSelfTest(const char* stationName, bool requireHttps) {
  int stationIndex = findStationForSelfTest(stationName);
  if (stationIndex < 0) { reportSerialResult(currentSerialTestName(), false, "no station \"%s\" in the list", stationName); return; }
  String url = radioStations[stationIndex].streamUrl;
  runStreamUrlSelfTest(url, requireHttps);
}

void handleStreamSelfTest(const char* arguments) { runStreamSelfTest(arguments, false); }
void handleHttpsSelfTest(const char* arguments) { runStreamSelfTest(arguments, true); }

// ---------------------------------------------------------------- selftest_file_seek
// An SD file through the engine, with seeks. The file is the built-in tone 10 times over (326000 bytes, 20.4 s; its first
// frame's Info header only describes 2 s, so the length must come from the file itself).
// PASS: first sound <= 3 s; length 18-22 s; a seek to 12 s plays again within 1 s; 3 s later the position is 14-16 s;
// 0 underruns from 0.5 s after the seek; a seek to 19 s reaches the end (audioFinished) within 4 s.
void handleFileSeekSelfTest(const char* unused) {
  static const char* SEEK_TEST_PATH = "/deckos/test/seek-test.mp3";
  static const int COPIES = 10;
  if (!sdCardMounted) { reportSerialResult(currentSerialTestName(), false, "no SD card"); return; }
  if (!SD.exists("/deckos/test")) SD.mkdir("/deckos/test");
  File existing = SD.open(SEEK_TEST_PATH, FILE_READ);
  bool haveFile = existing && existing.size() == (size_t)TEST_TONE_MP3_BYTES * COPIES;
  if (existing) existing.close();
  if (!haveFile) {
    File out = SD.open(SEEK_TEST_PATH, FILE_WRITE);
    size_t written = 0;
    for (int copy = 0; out && copy < COPIES; ++copy) written += out.write(testToneMp3, TEST_TONE_MP3_BYTES);
    if (out) out.close();
    if (written != (size_t)TEST_TONE_MP3_BYTES * COPIES) { reportSerialResult(currentSerialTestName(), false, "couldn't write the test file (%u bytes)", (unsigned)written); return; }
  }
  stopAudioEngine();
  releaseMicrophone();
  uint8_t savedVolume = speakerVolume;
  speakerVolume = 20;
  uint32_t freeBefore = ESP.getFreeHeap();
  if (!startAudioEngine()) {
    speakerVolume = savedVolume;
    reportSerialResult(currentSerialTestName(), false, "engine didn't start"); return;
  }
  uint32_t startMs = millis();
  requestAudio(AUDIO_REQUEST_FILE, SEEK_TEST_PATH);
  while (!newEngine.firstSoundMs && !audioConnectFailed && millis() - startMs < 3000) delay(10);
  uint32_t firstSoundMs = newEngine.firstSoundMs ? newEngine.firstSoundMs - startMs : 0;
  uint32_t lengthSeconds = audioDurationSeconds;
  uint32_t seekResumeMs = 0, positionAfter3s = 0, underrunsAfterSeek = 0, finishMs = 0;
  bool firstSoundOk = newEngine.firstSoundMs != 0;
  if (firstSoundOk) {
    delay(2000);
    uint32_t seekAskedMs = millis();
    pendingSeekSeconds = 12;
    requestAudio(AUDIO_REQUEST_SEEK, nullptr);
    while ((int32_t)(newEngine.lastResumeMs - seekAskedMs) <= 0 && millis() - seekAskedMs < 2000) delay(5);
    if ((int32_t)(newEngine.lastResumeMs - seekAskedMs) > 0) {
      seekResumeMs = newEngine.lastResumeMs - seekAskedMs;
      delay(500);
      uint32_t underrunsAtSettle = speakerOutput.underruns.load();
      delay(2500);
      positionAfter3s = audioCurrentSeconds;
      underrunsAfterSeek = speakerOutput.underruns.load() - underrunsAtSettle;
    }
    uint32_t endSeekMs = millis();
    pendingSeekSeconds = 19;
    requestAudio(AUDIO_REQUEST_SEEK, nullptr);
    delay(50);
    while (!audioFinished && millis() - endSeekMs < 4000) delay(10);
    if (audioFinished) finishMs = millis() - endSeekMs;
  }
  uint32_t frames = newEngine.decoder.framesDecoded();
  stopAudioEngine();
  speakerVolume = savedVolume;
  uint32_t freeAfter = ESP.getFreeHeap();
  bool passed = firstSoundOk && firstSoundMs <= 3000 && lengthSeconds >= 18 && lengthSeconds <= 22 && seekResumeMs > 0 &&
                seekResumeMs <= 1000 && positionAfter3s >= 14 && positionAfter3s <= 16 && underrunsAfterSeek == 0 && finishMs > 0;
  reportSerialResult(currentSerialTestName(), passed,
                     "first_sound_ms=%lu length_s=%lu seek12_resume_ms=%lu position_3s_later=%lu underruns_after_seek=%lu "
                     "seek19_finish_ms=%lu frames=%lu heap_before=%lu after=%lu",
                     (unsigned long)firstSoundMs, (unsigned long)lengthSeconds, (unsigned long)seekResumeMs, (unsigned long)positionAfter3s,
                     (unsigned long)underrunsAfterSeek, (unsigned long)finishMs, (unsigned long)frames, (unsigned long)freeBefore,
                     (unsigned long)freeAfter);
}

// ---------------------------------------------------------------- selftest_engine_memory
// Starts and stops the engine 5 times, playing the built-in tone for 3 s each time (it's 2 s long: played again when it
// ends). Per cycle: heap before, lowest free while running (sampled every 5 ms from this task, plus the engine's start drop),
// heap after stop. PASS: every cycle's heap after stop is within 2 KB of that cycle's heap before, and the largest footprint
// (heap before - lowest free) is within FOOTPRINT_LIMIT.
void handleEngineMemorySelfTest(const char* unused) {
  static const int CYCLES = 5;
  static const uint32_t PLAY_MS = 3000, FOOTPRINT_LIMIT = 66 * 1024,   // measured ~64 KB
                        LEAK_LIMIT = 2048;
  stopAudioEngine();
  releaseMicrophone();
  uint8_t savedVolume = speakerVolume;
  speakerVolume = 20;
  uint32_t worstFootprint = 0, worstLeak = 0, worstStartDrop = 0, firstBefore = ESP.getFreeHeap(), lastAfter = 0;
  int32_t worstLeakSigned = 0;
  int cyclesThatPlayed = 0;
  uint32_t totalUnderruns = 0;
  char perCycle[90] = ""; size_t perCycleLength = 0;
  for (int cycle = 0; cycle < CYCLES; ++cycle) {
    delay(50);
    uint32_t before = ESP.getFreeHeap();
    if (!startAudioEngine()) { reportSerialResult(currentSerialTestName(), false, "cycle %d: engine didn't start (free %lu)", cycle + 1, (unsigned long)ESP.getFreeHeap()); speakerVolume = savedVolume; return; }
    uint32_t lowest = ESP.getFreeHeap();
    uint32_t startDrop = before - lowest;
    uint32_t startMs = millis();
    requestAudio(AUDIO_REQUEST_FILE, BUILT_IN_TONE_SOURCE);
    bool played = false;
    while (millis() - startMs < PLAY_MS) {
      uint32_t freeNow = ESP.getFreeHeap();
      if (freeNow < lowest) lowest = freeNow;
      if (newEngine.firstSoundMs) played = true;
      if (audioFinished) { requestAudio(AUDIO_REQUEST_FILE, BUILT_IN_TONE_SOURCE); delay(20); }
      delay(5);
    }
    totalUnderruns += speakerOutput.underruns.load();
    stopAudioEngine();
    delay(50);   // let the idle task free the task stacks
    uint32_t after = ESP.getFreeHeap();
    lastAfter = after;
    if (played) cyclesThatPlayed++;
    uint32_t footprint = before - lowest;
    int32_t leak = (int32_t)before - (int32_t)after;
    if (footprint > worstFootprint) worstFootprint = footprint;
    if (startDrop > worstStartDrop) worstStartDrop = startDrop;
    if (leak > worstLeakSigned) worstLeakSigned = leak;
    if (perCycleLength < sizeof(perCycle) - 16)
      perCycleLength += snprintf(perCycle + perCycleLength, sizeof(perCycle) - perCycleLength, "%s%lu/%ld", cycle ? "," : "",
                                 (unsigned long)(footprint / 1024), (long)leak);
  }
  worstLeak = worstLeakSigned > 0 ? (uint32_t)worstLeakSigned : 0;
  speakerVolume = savedVolume;
  bool passed = cyclesThatPlayed == CYCLES && worstLeak <= LEAK_LIMIT && worstFootprint <= FOOTPRINT_LIMIT;
  reportSerialResult(currentSerialTestName(), passed,
                     "footprint_max=%lu (limit %lu) start_drop_max=%lu leak_max=%lu (limit %lu) played=%d/%d underruns=%lu "
                     "heap_first=%lu last_after=%lu cycles(KB/leak)=%s",
                     (unsigned long)worstFootprint, (unsigned long)FOOTPRINT_LIMIT, (unsigned long)worstStartDrop, (unsigned long)worstLeak,
                     (unsigned long)LEAK_LIMIT, cyclesThatPlayed, CYCLES, (unsigned long)totalUnderruns, (unsigned long)firstBefore,
                     (unsigned long)lastAfter, perCycle);
}

// ---------------------------------------------------------------- selftest_wav, selftest_alert_handoff
// A 2 s, 16 kHz mono, 1 kHz WAV like the recorder writes. PASS: first sound <= 2 s, length 2 s, finishes within 3.5 s,
// the scope saw the tone (level > 2000), 0 underruns.
#include "wav_format.h"
void handleWavSelfTest(const char* unused) {
  static const char* WAV_TEST_PATH = "/deckos/test/wav-test.wav";
  static const uint32_t RATE = 16000, SECONDS = 2;
  if (!sdCardMounted) { reportSerialResult(currentSerialTestName(), false, "no SD card"); return; }
  if (!SD.exists("/deckos/test")) SD.mkdir("/deckos/test");
  File out = SD.open(WAV_TEST_PATH, FILE_WRITE);
  if (!out) { reportSerialResult(currentSerialTestName(), false, "can't write the WAV"); return; }
  WavHeader header; header.sampleRate = RATE; header.byteRate = RATE * 2; header.dataSize = RATE * SECONDS * 2; header.riffSize = 36 + header.dataSize;
  out.write((const uint8_t*)&header, sizeof(header));
  int16_t block[160];
  for (uint32_t sample = 0; sample < RATE * SECONDS; sample += 160) {
    for (int index = 0; index < 160; ++index) block[index] = (int16_t)(8000.0f * sinf(2.0f * 3.14159265f * 1000.0f * (sample + index) / RATE));
    out.write((const uint8_t*)block, sizeof(block));
  }
  out.close();
  stopAudioEngine(); releaseMicrophone();
  uint8_t savedVolume = speakerVolume;
  speakerVolume = 20;
  if (!startAudioEngine()) { speakerVolume = savedVolume; reportSerialResult(currentSerialTestName(), false, "engine didn't start"); return; }
  uint32_t startMs = millis();
  requestAudio(AUDIO_REQUEST_FILE, WAV_TEST_PATH);
  int peakLevel = 0;
  while (!audioFinished && !audioConnectFailed && millis() - startMs < 3500) {
    if (scopeHistory) for (int index = 0; index < SCOPE_HISTORY_SAMPLES; ++index) { int level = abs(scopeHistory[index]); if (level > peakLevel) peakLevel = level; }
    delay(50);
  }
  uint32_t firstSoundMs = newEngine.firstSoundMs ? newEngine.firstSoundMs - startMs : 0;
  uint32_t finishMs = audioFinished ? newEngine.finishedMs - startMs : 0;
  uint32_t length = audioDurationSeconds, underruns = speakerOutput.underruns.load(), rate = newEngine.sampleRate;
  char info[48]; snprintf(info, sizeof(info), "%s", audioLastInfo);
  stopAudioEngine();
  speakerVolume = savedVolume;
  bool passed = newEngine.firstSoundMs && firstSoundMs <= 2000 && length == SECONDS && finishMs > 0 && finishMs <= 3500 && peakLevel > 2000 && underruns == 0;
  reportSerialResult(currentSerialTestName(), passed, "first_sound_ms=%lu length_s=%lu finish_ms=%lu peak=%d underruns=%lu rate=%lu info=\"%s\"",
                     (unsigned long)firstSoundMs, (unsigned long)length, (unsigned long)finishMs, peakLevel, (unsigned long)underruns,
                     (unsigned long)rate, info);
}

// What an alarm does to a playing engine (background_alerts.h): hold, M5's Speaker plays a tone on the same I2S port, release.
// PASS: the engine goes quiet within 500 ms, M5's Speaker starts, and after the release playback goes on (position moves
// >= 1 s in the 2 s after) with no crash.
void handleAlertHandoffSelfTest(const char* unused) {
  static const char* SEEK_TEST_PATH = "/deckos/test/seek-test.mp3";
  if (!sdCardMounted || !SD.exists(SEEK_TEST_PATH)) { reportSerialResult(currentSerialTestName(), false, "run selftest_file_seek first (needs %s)", SEEK_TEST_PATH); return; }
  stopAudioEngine(); releaseMicrophone();
  uint8_t savedVolume = speakerVolume;
  speakerVolume = 20;
  if (!startAudioEngine()) { speakerVolume = savedVolume; reportSerialResult(currentSerialTestName(), false, "engine didn't start"); return; }
  requestAudio(AUDIO_REQUEST_FILE, SEEK_TEST_PATH);
  uint32_t startMs = millis();
  while (!newEngine.firstSoundMs && millis() - startMs < 3000) delay(10);
  delay(1000);
  uint32_t holdMs = millis();
  holdAudioForAlert.store(true);
  while (!audioQuietForAlert.load() && millis() - holdMs < 1000) delay(5);
  uint32_t quietMs = audioQuietForAlert.load() ? millis() - holdMs : 0;
  bool speakerStarted = quietMs && M5Cardputer.Speaker.begin();
  if (speakerStarted) { M5Cardputer.Speaker.setVolume(40); M5Cardputer.Speaker.tone(2093, 150); delay(400); M5Cardputer.Speaker.stop(); M5Cardputer.Speaker.end(); }
  uint32_t waitMs = millis();
  while (M5Cardputer.Speaker.isRunning() && millis() - waitMs < 500) delay(2);
  uint32_t positionAtRelease = audioCurrentSeconds;
  holdAudioForAlert.store(false);
  delay(2000);
  uint32_t positionAfter = audioCurrentSeconds;
  bool stillDecoding = newEngine.decoding.load();
  stopAudioEngine();
  speakerVolume = savedVolume;
  bool passed = quietMs > 0 && quietMs <= 500 && speakerStarted && stillDecoding && positionAfter >= positionAtRelease + 1;
  reportSerialResult(currentSerialTestName(), passed, "quiet_ms=%lu m5_speaker_started=%d position %lu -> %lu in 2 s after release, decoding=%d",
                     (unsigned long)quietMs, speakerStarted ? 1 : 0, (unsigned long)positionAtRelease, (unsigned long)positionAfter, stillDecoding ? 1 : 0);
}

// ---------------------------------------------------------------- selftest_radio_record
// Records 10 s of a station with the radio screen's own code (beginRadioRecording / drainRadioRecording /
// finishRadioRecording), then plays the saved .mp3 back. The test file is deleted afterwards.
// PASS: an .mp3 of 10 s x the station's bitrate (+-35 %), 0 bytes dropped; it plays back (first sound <= 2 s), its measured
// length is 8-12 s, 0 underruns over 2 s of playback.
void handleRadioRecordSelfTest(const char* arguments) {
  const char* stationName = arguments && arguments[0] ? arguments : "KEXP 90.3";
  int stationIndex = findStationForSelfTest(stationName);
  if (stationIndex < 0) { reportSerialResult(currentSerialTestName(), false, "no station \"%s\"", stationName); return; }
  if (!sdCardMounted || WiFi.status() != WL_CONNECTED) { reportSerialResult(currentSerialTestName(), false, "needs SD card and Wi-Fi"); return; }
  stopAudioEngine(); releaseMicrophone();
  uint8_t savedVolume = speakerVolume;
  speakerVolume = 20;
  if (!startAudioEngine()) { speakerVolume = savedVolume; reportSerialResult(currentSerialTestName(), false, "engine didn't start"); return; }
  requestAudio(AUDIO_REQUEST_STREAM, radioStations[stationIndex].streamUrl.c_str());
  uint32_t startMs = millis();
  while (!newEngine.firstSoundMs && !audioConnectFailed && millis() - startMs < 10000) delay(20);
  if (!newEngine.firstSoundMs) { stopAudioEngine(); speakerVolume = savedVolume; reportSerialResult(currentSerialTestName(), false, "station didn't play"); return; }
  delay(1000);
  uint32_t bitrateKbps = 0;
  RadioRecording recording;
  const char* error = beginRadioRecording(recording, radioStations[stationIndex].displayName());
  if (error) { stopAudioEngine(); speakerVolume = savedVolume; reportSerialResult(currentSerialTestName(), false, "beginRadioRecording: %s", error); return; }
  bool asMp3 = recording.mp3Bytes != nullptr;
  uint32_t recordStartMs = millis();
  bool wroteAll = true;
  while (millis() - recordStartMs < 10000 && wroteAll) { wroteAll = drainRadioRecording(recording, 4096); delay(20); }
  uint32_t recordedMs = millis() - recordStartMs;
  uint32_t dropped = recording.dropped.load();
  String path = recording.path;
  bool saved = finishRadioRecording(recording, wroteAll);
  File check = SD.open(path, FILE_READ);
  uint32_t fileBytes = check ? (uint32_t)check.size() : 0;
  if (check) check.close();
  // the station's bitrate: from the first frame of the file
  {
    File head = SD.open(path, FILE_READ);
    uint8_t buffer[2048]; size_t got = head ? head.read(buffer, sizeof(buffer)) : 0;
    if (head) head.close();
    Mp3FileInfo info;
    if (parseMp3FileInfo(buffer, got, 0, fileBytes, info)) bitrateKbps = info.bitrateKbps;
  }
  // play the recording back
  uint32_t playStartMs = millis();
  requestAudio(AUDIO_REQUEST_FILE, path.c_str());
  delay(30);
  uint32_t playbackFirstSoundMs = 0, playbackLength = 0, playbackUnderruns = 0;
  while (millis() - playStartMs < 2000 && !audioConnectFailed) {
    if (newEngine.firstSoundMs && (int32_t)(newEngine.firstSoundMs - playStartMs) > 0) break;
    delay(10);
  }
  if (newEngine.firstSoundMs && (int32_t)(newEngine.firstSoundMs - playStartMs) > 0) {
    playbackFirstSoundMs = newEngine.firstSoundMs - playStartMs;
    playbackLength = audioDurationSeconds;
    delay(2000);
    playbackUnderruns = speakerOutput.underruns.load();
  }
  stopAudioEngine();
  speakerVolume = savedVolume;
  SD.remove(path);
  uint32_t expectedBytes = bitrateKbps * 125 * recordedMs / 1000;
  bool sizeOk = expectedBytes && fileBytes > expectedBytes * 65 / 100 && fileBytes < expectedBytes * 135 / 100;
  bool passed = asMp3 && saved && wroteAll && dropped == 0 && sizeOk && playbackFirstSoundMs > 0 && playbackFirstSoundMs <= 2000 &&
                playbackLength >= 8 && playbackLength <= 12 && playbackUnderruns == 0;
  reportSerialResult(currentSerialTestName(), passed,
                     "mp3=%d saved=%d bytes=%lu expected~%lu (%lu kbps, %lu ms) dropped=%lu playback: first_sound_ms=%lu length_s=%lu underruns=%lu",
                     asMp3 ? 1 : 0, saved ? 1 : 0, (unsigned long)fileBytes, (unsigned long)expectedBytes, (unsigned long)bitrateKbps,
                     (unsigned long)recordedMs, (unsigned long)dropped, (unsigned long)playbackFirstSoundMs, (unsigned long)playbackLength,
                     (unsigned long)playbackUnderruns);
}

// ---------------------------------------------------------------- selftest_podcast
// Reads the Up First feed with the Podcasts app's own loadEpisodes(), then streams the newest episode through the engine.
// PASS (run_tests.py: "newest Up First episode makes sound within 15 s"): an MP3 episode, first sound <= 15 s after the
// request. Reported too: heap and biggest block before/after the feed (fragmentation), lowest free while playing, underruns
// in the 5 s after the first 3 s, http vs https.
void handlePodcastSelfTest(const char* unused) {
  if (WiFi.status() != WL_CONNECTED) { reportSerialResult(currentSerialTestName(), false, "Wi-Fi not connected"); return; }
  stopAudioEngine(); releaseMicrophone();
  PodcastShow show{ "Up First", "https://feeds.npr.org/510318/podcast.xml" };
  loadPodcastShows();
  for (const PodcastShow& candidate : podcastShows) if (candidate.name.startsWith("Up First")) { show = candidate; break; }
  uint32_t freeBeforeFeed = ESP.getFreeHeap(), biggestBeforeFeed = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
  uint32_t feedStartMs = millis();
  std::vector<PodcastEpisode> episodes;
  String errorText;
  bool feedOk = loadEpisodes(show, episodes, errorText);
  uint32_t feedMs = millis() - feedStartMs;
  uint32_t freeAfterFeed = ESP.getFreeHeap(), biggestAfterFeed = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
  if (!feedOk || episodes.empty()) {
    reportSerialResult(currentSerialTestName(), false, "feed failed: %s (biggest block %lu -> %lu)", errorText.c_str(),
                       (unsigned long)biggestBeforeFeed, (unsigned long)biggestAfterFeed);
    return;
  }
  PodcastEpisode episode = episodes[0];
  episodes.clear(); episodes.shrink_to_fit();
  bool isMp3 = episodeFormat(episode) != EPISODE_FORMAT_AAC;
  uint8_t savedVolume = speakerVolume;
  speakerVolume = 20;
  uint32_t freeBeforeEngine = ESP.getFreeHeap(), biggestBeforeEngine = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
  if (!startAudioEngine()) {
    speakerVolume = savedVolume;
    reportSerialResult(currentSerialTestName(), false, "engine didn't start (free %lu, biggest %lu)", (unsigned long)ESP.getFreeHeap(),
                       (unsigned long)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
    return;
  }
  uint32_t startMs = millis(), lowestFree = ESP.getFreeHeap();
  requestAudio(AUDIO_REQUEST_STREAM, episode.audioUrl.c_str());
  uint32_t underrunsAtSettle = 0; bool settled = false;
  while (millis() - startMs < 25000 && !audioConnectFailed) {
    uint32_t freeNow = ESP.getFreeHeap(); if (freeNow < lowestFree) lowestFree = freeNow;
    uint32_t firstSound = newEngine.firstSoundMs;
    if (!firstSound && millis() - startMs > 15000) break;
    if (firstSound && !settled && millis() - firstSound >= 3000) { settled = true; underrunsAtSettle = speakerOutput.underruns.load(); }
    if (firstSound && millis() - firstSound >= 8000) break;
    delay(20);
  }
  uint32_t firstSoundMs = newEngine.firstSoundMs ? newEngine.firstSoundMs - startMs : 0;
  uint32_t underruns = settled ? speakerOutput.underruns.load() - underrunsAtSettle : 0;
  bool overHttps = networkStream.isHttps;
  int redirects = networkStream.redirectsFollowed;
  char info[48]; snprintf(info, sizeof(info), "%s", audioLastInfo);
  stopAudioEngine();
  speakerVolume = savedVolume;
  bool passed = isMp3 && newEngine.firstSoundMs && firstSoundMs <= 15000;
  reportSerialResult(currentSerialTestName(), passed,
                     "mp3=%d first_sound_ms=%lu %s redirects=%d underruns_3-8s=%lu lowest_free=%lu feed %lu ms: free %lu->%lu "
                     "biggest %lu->%lu, engine start biggest=%lu info=\"%s\"",
                     isMp3 ? 1 : 0, (unsigned long)firstSoundMs, overHttps ? "https" : "http", redirects, (unsigned long)underruns,
                     (unsigned long)lowestFree, (unsigned long)feedMs, (unsigned long)freeBeforeFeed, (unsigned long)freeAfterFeed,
                     (unsigned long)biggestBeforeFeed, (unsigned long)biggestAfterFeed, (unsigned long)biggestBeforeEngine, info);
}

// ---------------------------------------------------------------- selftest_podcast_resume
// Streams the newest Up First episode and seeks to 120 s the way the media player resumes (pendingSeekSeconds + SEEK).
// PASS: the length is known (> 120 s, from Content-Length / bitrate), the server honored the Range (206), sound again within
// 5 s of the seek, 3 s later the position is 122-125 s, 0 underruns from 1 s after the resume.
void handlePodcastResumeSelfTest(const char* unused) {
  if (WiFi.status() != WL_CONNECTED) { reportSerialResult(currentSerialTestName(), false, "Wi-Fi not connected"); return; }
  stopAudioEngine(); releaseMicrophone();
  PodcastShow show{ "Up First", "https://feeds.npr.org/510318/podcast.xml" };
  loadPodcastShows();
  for (const PodcastShow& candidate : podcastShows) if (candidate.name.startsWith("Up First")) { show = candidate; break; }
  std::vector<PodcastEpisode> episodes; String errorText;
  if (!loadEpisodes(show, episodes, errorText) || episodes.empty()) { reportSerialResult(currentSerialTestName(), false, "feed failed: %s", errorText.c_str()); return; }
  String url = episodes[0].audioUrl;
  episodes.clear(); episodes.shrink_to_fit();
  uint8_t savedVolume = speakerVolume;
  speakerVolume = 20;
  if (!startAudioEngine()) { speakerVolume = savedVolume; reportSerialResult(currentSerialTestName(), false, "engine didn't start"); return; }
  uint32_t startMs = millis();
  requestAudio(AUDIO_REQUEST_STREAM, url.c_str());
  while (!newEngine.firstSoundMs && !audioConnectFailed && millis() - startMs < 15000) delay(20);
  uint32_t lengthSeconds = 0, resumeMs = 0, positionLater = 0, underruns = 0; bool honored = false;
  if (newEngine.firstSoundMs) {
    delay(2000);
    lengthSeconds = audioDurationSeconds;
    uint32_t seekAskedMs = millis();
    pendingSeekSeconds = 120;
    requestAudio(AUDIO_REQUEST_SEEK, nullptr);
    while ((int32_t)(newEngine.lastResumeMs - seekAskedMs) <= 0 && !audioConnectFailed && millis() - seekAskedMs < 8000) delay(10);
    if ((int32_t)(newEngine.lastResumeMs - seekAskedMs) > 0) {
      resumeMs = newEngine.lastResumeMs - seekAskedMs;
      honored = networkStream.lastRangeHonored;
      delay(1000);
      uint32_t underrunsAtSettle = speakerOutput.underruns.load();
      delay(2000);
      positionLater = audioCurrentSeconds;
      underruns = speakerOutput.underruns.load() - underrunsAtSettle;
    }
  }
  uint32_t bitrate = newEngine.streamBitrateKbps;
  long long totalBytes = (long long)networkStream.totalBytes;
  char info[48]; snprintf(info, sizeof(info), "%s", audioLastInfo);
  stopAudioEngine();
  speakerVolume = savedVolume;
  bool passed = lengthSeconds > 120 && honored && resumeMs > 0 && resumeMs <= 5000 && positionLater >= 122 && positionLater <= 125 && underruns == 0;
  reportSerialResult(currentSerialTestName(), passed,
                     "length_s=%lu (%lld bytes, %lu kbps) range_206=%d resume_ms=%lu position_3s_later=%lu underruns=%lu info=\"%s\"",
                     (unsigned long)lengthSeconds, totalBytes, (unsigned long)bitrate, honored ? 1 : 0, (unsigned long)resumeMs,
                     (unsigned long)positionLater, (unsigned long)underruns, info);
}

// ---------------------------------------------------------------- selftest_podcast_download
// Downloads the newest Up First episode with the Podcasts app's own downloadEpisode(), plays the file from the SD card,
// then deletes it (unless it was already on the card). PASS: the download completes (file size = the server's length),
// it plays from SD (first sound <= 3 s, 0 underruns over 3 s).
void handlePodcastDownloadSelfTest(const char* unused) {
  if (WiFi.status() != WL_CONNECTED || !sdCardMounted) { reportSerialResult(currentSerialTestName(), false, "needs Wi-Fi and the SD card"); return; }
  stopAudioEngine(); releaseMicrophone();
  PodcastShow show{ "Up First", "https://feeds.npr.org/510318/podcast.xml" };
  loadPodcastShows();
  for (const PodcastShow& candidate : podcastShows) if (candidate.name.startsWith("Up First")) { show = candidate; break; }
  std::vector<PodcastEpisode> episodes; String errorText;
  if (!loadEpisodes(show, episodes, errorText) || episodes.empty()) { reportSerialResult(currentSerialTestName(), false, "feed failed: %s", errorText.c_str()); return; }
  PodcastEpisode episode = episodes[0];
  episodes.clear(); episodes.shrink_to_fit();
  String path = episodeFilePath(show, episode);
  bool wasOnCard = SD.exists(path);
  uint32_t startMs = millis();
  bool downloaded = wasOnCard || downloadEpisode(show, episode, errorText);
  uint32_t downloadMs = millis() - startMs;
  File check = SD.open(path, FILE_READ);
  uint32_t fileBytes = check ? (uint32_t)check.size() : 0;
  if (check) check.close();
  uint32_t firstSoundMs = 0, underruns = 0, length = 0;
  if (downloaded && fileBytes) {
    uint8_t savedVolume = speakerVolume;
    speakerVolume = 20;
    if (startAudioEngine()) {
      uint32_t playMs = millis();
      requestAudio(AUDIO_REQUEST_FILE, path.c_str());
      while (!newEngine.firstSoundMs && !audioConnectFailed && millis() - playMs < 3000) delay(10);
      if (newEngine.firstSoundMs) {
        firstSoundMs = newEngine.firstSoundMs - playMs;
        length = audioDurationSeconds;
        delay(3000);
        underruns = speakerOutput.underruns.load();
      }
      stopAudioEngine();
    }
    speakerVolume = savedVolume;
  }
  if (!wasOnCard) SD.remove(path);
  bool passed = downloaded && fileBytes > 1000000 && firstSoundMs > 0 && firstSoundMs <= 3000 && underruns == 0;
  reportSerialResult(currentSerialTestName(), passed,
                     "downloaded=%d%s bytes=%lu in %lu ms (%lu KB/s) error=\"%s\" sd_play first_sound_ms=%lu length_s=%lu underruns=%lu",
                     downloaded ? 1 : 0, wasOnCard ? " (was on card)" : "", (unsigned long)fileBytes, (unsigned long)downloadMs,
                     (unsigned long)(downloadMs ? fileBytes / downloadMs : 0), errorText.c_str(), (unsigned long)firstSoundMs,
                     (unsigned long)length, (unsigned long)underruns);
}

// ---------------------------------------------------------------- selftest_chimes (chime.h)
// Renders every DeckOS sound. PASS: each renders, no sample at full scale (the soft clip holds), each has real level
// (rms > 1500), and the longest render takes < 400 ms. Use the same range renderer as the player.
#include "chime.h"
void handleChimesSelfTest(const char* unused) {
  char details[200] = ""; size_t length = 0;
  bool passed = true;
  uint32_t slowestMs = 0;
  constexpr size_t testChunkSamples = 512;
  int16_t buffer[testChunkSamples];
  for (int sound = 0; sound < CHIME_COUNT; ++sound) {
    uint32_t startMs = millis();
    size_t samples = chimeLengthSamples((ChimeSound)sound);
    int peak = 0; double sumOfSquares = 0;
    for (size_t offset = 0; offset < samples; offset += testChunkSamples) {
      size_t count = min(testChunkSamples, samples - offset);
      renderChimeRange((ChimeSound)sound, offset, count, buffer);
      for (size_t index = 0; index < count; ++index) {
        peak = max(peak, abs(buffer[index]));
        sumOfSquares += (double)buffer[index] * buffer[index];
      }
    }
    uint32_t renderMs = millis() - startMs;
    int rms = (int)sqrt(sumOfSquares / max<size_t>(1, samples));
    if (peak >= 32700 || rms < 1500) passed = false;
    if (renderMs > slowestMs) slowestMs = renderMs;
    if (length < sizeof(details) - 24) length += snprintf(details + length, sizeof(details) - length, "%d:%lums/%d/%d ", sound, (unsigned long)renderMs, peak, rms);
  }
  passed = passed && slowestMs < 400;
  reportSerialResult(currentSerialTestName(), passed, "slowest=%lums (sound:render/peak/rms) %s", (unsigned long)slowestMs, details);
}

// A loopback peer accepts TCP and leaves the TLS handshake waiting, as a stalled server would.
void handleAudioCancelSelfTest(const char* unused) {
  stopAudioEngine();
  NetworkServer stalledServer(IPAddress(127, 0, 0, 1), 31876, 1);
  stalledServer.begin();
  if (!stalledServer) {
    reportSerialResult(currentSerialTestName(), false, "couldn't open loopback fixture");
    return;
  }
  const uint32_t heapBefore = ESP.getFreeHeap();
  uint32_t slowestStopMs = 0;
  int completed = 0;
  for (int attempt = 0; attempt < 3; ++attempt) {
    if (!startAudioEngine()) break;
    requestAudio(AUDIO_REQUEST_STREAM, "https://127.0.0.1:31876/");
    uint32_t waitStarted = millis();
    NetworkClient peer;
    while (!peer && millis() - waitStarted < 2000) { peer = stalledServer.accept(); delay(5); }
    while (peer && !peer.available() && millis() - waitStarted < 2000) delay(5);
    bool handshakeWaiting = peer && peer.available();
    uint32_t stopStarted = millis();
    stopAudioEngine();
    slowestStopMs = max<uint32_t>(slowestStopMs, millis() - stopStarted);
    bool safelyClosing = handshakeWaiting && newEngineIsRunning() && !speakerOutput.channel && !startAudioEngine();
    // Keep the first worker blocked past the old 3-second shutdown deadline.
    if (attempt == 0 && safelyClosing) {
      delay(3200);
      safelyClosing = newEngineIsRunning() && newEngine.tasksAlive.load() == 1;
    }
    peer.stop();
    waitStarted = millis();
    while (newEngineIsRunning() && millis() - waitStarted < 6500) { serviceNewEngineStop(); delay(10); }
    if (!safelyClosing || newEngineIsRunning() || pendingAudioSource) break;
    completed++;
  }
  int32_t heapChange = (int32_t)ESP.getFreeHeap() - (int32_t)heapBefore;
  reportSerialResult(currentSerialTestName(), completed == 3 && slowestStopMs <= 450 && heapChange >= -2048,
                     "stalled TLS stops=%d/3 slowest=%lu ms heap_change=%ld", completed, (unsigned long)slowestStopMs, (long)heapChange);
}

// Uses the same source task and I2S output as Music and Podcasts.
void handleTapeSelfTest(const char* arguments) {
  bool wav = strcmp(arguments, "wav") == 0;
  const char* path = arguments[0] == '/' ? arguments : wav ? "/deckos/test/wav-test.wav" : "/deckos/test/seek-test.mp3";
  stopAudioEngine();
  if (!sdCardMounted || !SD.exists(path) || !startAudioEngine()) {
    reportSerialResult(currentSerialTestName(), false, "can't start tape test with %s", path);
    return;
  }
  uint8_t savedVolume = speakerVolume;
  speakerVolume = min<int>(20, savedVolume);
  requestAudio(AUDIO_REQUEST_FILE, path);
  uint32_t deadline = millis() + 3000;
  while (!audioDecodedFrames.load() && !audioConnectFailed && (int32_t)(millis() - deadline) < 0) delay(5);
  bool started = audioDecodedFrames.load();
  uint32_t beforeForward = audioCurrentSeconds, afterForward = beforeForward, beforeReverse = 0, afterReverse = 0, settled = 0;
  uint32_t reverseUnderruns = 0;
  bool audibleReverse = false;
  if (started) {
    setAudioTapeDirection(1);
    delay(wav ? 850 : 3300);
    setAudioTapeDirection(0);
    delay(170);
    afterForward = audioCurrentSeconds;
    if (!wav) {
      pendingSeekSeconds = 12;
      requestAudio(AUDIO_REQUEST_SEEK, nullptr);
      delay(450);
    }
    beforeReverse = audioCurrentSeconds;
    uint32_t reverseSince = millis();
    setAudioTapeDirection(-1);
    delay(200);
    uint32_t underrunsAtSettle = speakerOutput.underruns.load();
    delay(wav ? 440 : 4000);
    reverseUnderruns = speakerOutput.underruns.load() - underrunsAtSettle;
    afterReverse = audioCurrentSeconds;
    audibleReverse = (int32_t)(scopeLastUpdateMs - reverseSince) > 280;
    setAudioTapeDirection(0);
    delay(1300);
    settled = audioCurrentSeconds;
  }
  stopAudioEngine();
  speakerVolume = savedVolume;
  bool passed = started && afterForward >= beforeForward + (wav ? 1 : 4) && beforeReverse > afterReverse &&
                reverseUnderruns == 0 && audibleReverse && settled > afterReverse && !audioEngineRunning();
  reportSerialResult(currentSerialTestName(), passed, "%s forward=%lu>%lu reverse=%lu>%lu resumed=%lu reverse_pcm=%d reverse_underruns=%lu",
                     wav ? "WAV" : "MP3", (unsigned long)beforeForward, (unsigned long)afterForward,
                     (unsigned long)beforeReverse, (unsigned long)afterReverse, (unsigned long)settled, audibleReverse,
                     (unsigned long)reverseUnderruns);
}

// Good and bad websites (badssl.com exists for this): the bad ones have to be refused, the good ones let in. Needs Wi-Fi and a set clock.
void handleCertificatesSelfTest(const char* unused) {
  struct Site { const char* host; bool good; };
  static const Site sites[] = { { "ntfy.sh", true }, { "feeds.npr.org", true }, { "ipwho.is", true }, { "feeds.megaphone.fm", true }, { "rss.dw.com", true }, { "www.channelnewsasia.com", true },
                                { "expired.badssl.com", false }, { "wrong.host.badssl.com", false }, { "self-signed.badssl.com", false }, { "untrusted-root.badssl.com", false } };
  const uint32_t heapBefore = ESP.getFreeHeap();
  uint32_t slowestMs = 0; int right = 0; char wrong[96] = "";
  for (const Site& site : sites) {
    SecureWebClient client;
    const uint32_t startedMs = millis();
    const bool connected = client.connect(site.host, 443, 8000);
    slowestMs = max<uint32_t>(slowestMs, millis() - startedMs);
    if (site.good ? connected : !connected && client.refused) ++right;
    else snprintf(wrong + strlen(wrong), sizeof(wrong) - strlen(wrong), " %s", site.host);
    client.stop();
  }
  const int total = sizeof(sites) / sizeof(sites[0]);
  reportSerialResult(currentSerialTestName(), right == total && clockIsSet(), "%d/%d right, clock %s, slowest %lu ms, heap %+ld, lowest ever %lu, wrong:%s", right, total,
                     clockIsSet() ? "set" : "NOT set", (unsigned long)slowestMs, (long)ESP.getFreeHeap() - (long)heapBefore, (unsigned long)esp_get_minimum_free_heap_size(), wrong[0] ? wrong : " none");
}

void registerEngineSelfTests() {
  registerSerialCommand("selftest_certificates", handleCertificatesSelfTest);
  registerSerialCommand("selftest_tape", handleTapeSelfTest);
  registerSerialCommand("selftest_audio_cancel", handleAudioCancelSelfTest);
  registerSerialCommand("selftest_chimes", handleChimesSelfTest);
  registerSerialCommand("selftest_podcast_download", handlePodcastDownloadSelfTest);
  registerSerialCommand("selftest_podcast_resume", handlePodcastResumeSelfTest);
  registerSerialCommand("selftest_podcast", handlePodcastSelfTest);
  registerSerialCommand("selftest_radio_record", handleRadioRecordSelfTest);
  registerSerialCommand("selftest_wav", handleWavSelfTest);
  registerSerialCommand("selftest_alert_handoff", handleAlertHandoffSelfTest);
  registerSerialCommand("selftest_engine_memory", handleEngineMemorySelfTest);
  registerSerialCommand("selftest_file_seek", handleFileSeekSelfTest);
  registerSerialCommand("selftest_stream", handleStreamSelfTest);
  registerSerialCommand("selftest_https", handleHttpsSelfTest);
  registerSerialCommand("selftest_playback", handlePlaybackSelfTest);
  registerSerialCommand("selftest_decode", handleDecodeSelfTest);
  registerSerialCommand("selftest_speaker", handleSpeakerSelfTest);
}
