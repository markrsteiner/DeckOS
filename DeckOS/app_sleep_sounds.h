// =====================================================================
//  SLEEP SOUNDS: white, pink and brown noise, rain, ocean, fan and campfire, made on the fly
//  (sleep_sounds.h) and streamed to M5's Speaker in two 200 ms pieces, the way the chimes are. A sleep timer fades them out
//  over the last minute. They keep playing with the screen off (the screen just isn't drawn); the unit won't idle-sleep
//  while they play (deep_sleep.h). Its own volume, kept apart from music, plus the last sound and timer, live in NVS.
//  Everything is allocated while the app is open and freed when it closes.
// =====================================================================
#pragma once
#include "core.h"
#include "sleep_sounds.h"


static const uint8_t SLEEP_SOUNDS_SPEAKER_CHANNEL = 5;
static const int SLEEP_SOUNDS_CHUNK_SAMPLES = 4800;   // 200 ms at 24 kHz; two of them queued = 400 ms of slack

// A small picture for each sound, drawn at (x, y) about 30 px wide.
static void drawSleepSoundPicture(SleepSoundKind kind, int x, int y, uint16_t color, uint16_t accent) {
  switch (kind) {
    case SOUND_WHITE: case SOUND_PINK: case SOUND_BROWN: {   // three bars of different heights
      int heights[3] = { kind == SOUND_WHITE ? 18 : kind == SOUND_PINK ? 20 : 22, 14, kind == SOUND_WHITE ? 18 : kind == SOUND_PINK ? 9 : 5 };
      for (int bar = 0; bar < 3; ++bar) screenCanvas.fillRoundRect(x + bar * 10, y + 22 - heights[bar], 7, heights[bar], 2, bar == 0 ? accent : color);
      break;
    }
    case SOUND_RAIN:
      screenCanvas.fillCircle(x + 10, y + 7, 6, color); screenCanvas.fillCircle(x + 18, y + 5, 7, color); screenCanvas.fillCircle(x + 24, y + 8, 5, color);
      screenCanvas.fillRect(x + 6, y + 8, 22, 5, color);
      for (int drop = 0; drop < 4; ++drop) screenCanvas.drawLine(x + 7 + drop * 6, y + 16, x + 4 + drop * 6, y + 22, accent);
      break;
    case SOUND_OCEAN:
      for (int line = 0; line < 2; ++line)
        for (int step = 0; step < 30; ++step) screenCanvas.drawPixel(x + step, y + 10 + line * 8 + (int)(3 * sinf(step * 0.42f + line)), line ? color : accent);
      break;
    case SOUND_FAN:
      screenCanvas.drawCircle(x + 15, y + 11, 11, color);
      for (int blade = 0; blade < 3; ++blade) {
        float angle = blade * 2.094f + millis() / 200.0f;
        screenCanvas.fillTriangle(x + 15, y + 11, x + 15 + (int)(9 * cosf(angle)), y + 11 + (int)(9 * sinf(angle)),
                                  x + 15 + (int)(9 * cosf(angle + 0.6f)), y + 11 + (int)(9 * sinf(angle + 0.6f)), accent);
      }
      break;
    case SOUND_FIRE:
      screenCanvas.fillTriangle(x + 6, y + 20, x + 24, y + 20, x + 15, y + 2, accent);
      screenCanvas.fillTriangle(x + 10, y + 20, x + 20, y + 20, x + 15, y + 9, color);
      screenCanvas.fillRect(x + 4, y + 21, 22, 3, color);
      break;
    default: break;
  }
}

void runSleepSoundsApp() {
  Preferences store;
  int soundIndex = 1, timerChoice = 2; uint8_t volume = 90;
  if (store.begin("dg_sleep", true)) {
    soundIndex = constrain((int)store.getUChar("sound", 1), 0, SLEEP_SOUND_COUNT - 1);
    timerChoice = constrain((int)store.getUChar("timer", 2), 0, sleepTimerChoiceCount - 1);
    volume = store.getUChar("volume", 90);
    store.end();
  }
  bool settingsChanged = false;

  auto& speaker = M5Cardputer.Speaker;
  bool speakerWasRunning = speaker.isRunning();
  uint8_t previousVolume = speaker.getVolume();
  int16_t* buffers[2] = { (int16_t*)malloc(SLEEP_SOUNDS_CHUNK_SAMPLES * sizeof(int16_t)), (int16_t*)malloc(SLEEP_SOUNDS_CHUNK_SAMPLES * sizeof(int16_t)) };
  SleepSoundGenerator* generator = new (std::nothrow) SleepSoundGenerator();
  bool ready = buffers[0] && buffers[1] && generator && (speakerWasRunning || speaker.begin());
  logf(LEVEL_INFO, "SLEEPSND", "opened, %s%s", memorySnapshot().c_str(), ready ? "" : " - NOT READY (memory or speaker)");

  bool playing = false;
  int nextBuffer = 0, lastFilled = -1;
  uint32_t startedAtMs = 0, lastDrawMs = 0;
  auto stopPlaying = [&]() {
    if (playing) speaker.stop(SLEEP_SOUNDS_SPEAKER_CHANNEL);
    playing = false; sleepSoundsPlaying.store(false);
  };
  auto startPlaying = [&]() {
    if (!ready) return;
    generator->start((SleepSoundKind)soundIndex, esp_random());
    speaker.setVolume(volume);
    playing = true; sleepSoundsPlaying.store(true); startedAtMs = millis();
    logf(LEVEL_INFO, "SLEEPSND", "playing %s, timer %d min, volume %u", sleepSoundNames[soundIndex], sleepTimerChoicesMinutes[timerChoice], volume);
  };
  auto timerMs = [&]() { return (uint32_t)sleepTimerChoicesMinutes[timerChoice] * 60000UL; };

  for (;;) {
    M5Cardputer.update(); serviceNetwork();
    KeyPress press = readNavigationKey();
    char key = tolower((unsigned char)press.typedCharacter);
    if (press.back) break;
    if (press.up || press.down) {
      soundIndex = (soundIndex + (press.down ? 1 : SLEEP_SOUND_COUNT - 1)) % SLEEP_SOUND_COUNT; settingsChanged = true;
      if (playing) { uint32_t keptStart = startedAtMs; generator->start((SleepSoundKind)soundIndex, esp_random()); startedAtMs = keptStart; }
    }
    if (press.enter || press.space) { if (playing) stopPlaying(); else startPlaying(); }
    if (key == 't') {
      timerChoice = (timerChoice + 1) % sleepTimerChoiceCount; settingsChanged = true;
      if (playing) startedAtMs = millis() - min<uint32_t>(millis() - startedAtMs, SLEEP_FADE_IN_MS);   // the new timer counts from now
    }
    if (volumeStepFromKey(press)) {
      volume = constrain(volume + 8 * volumeStepFromKey(press), 0, 255); settingsChanged = true;
      if (playing) speaker.setVolume(volume);
    }

    // keep two pieces queued
    if (playing) {
      if (speaker.getVolume() != volume) speaker.setVolume(volume);   // an alarm or timer alert may have changed it
      uint32_t elapsed = millis() - startedAtMs;
      if (timerMs() && elapsed >= timerMs()) { logf(LEVEL_INFO, "SLEEPSND", "sleep timer ended"); stopPlaying(); }
      while (playing && speaker.isPlaying(SLEEP_SOUNDS_SPEAKER_CHANNEL) < 2) {
        int16_t* buffer = buffers[nextBuffer];
        generator->render(buffer, SLEEP_SOUNDS_CHUNK_SAMPLES, sleepSoundGain(millis() - startedAtMs, timerMs()));
        if (!speaker.playRaw(buffer, SLEEP_SOUNDS_CHUNK_SAMPLES, SLEEP_SOUND_SAMPLE_RATE, false, 1, SLEEP_SOUNDS_SPEAKER_CHANNEL, false)) break;
        lastFilled = nextBuffer; nextBuffer ^= 1;
      }
    }

    // the screen: not drawn while it's off; slower while nothing moves
    if (displayTimedOut) { waitForNextFrame(); continue; }
    if (!press.any && lastDrawMs && millis() - lastDrawMs < (playing ? 50u : 300u)) { waitForNextFrame(); continue; }
    clearScreen(); drawStatusBar("SLEEP SOUNDS");
    if (!ready) {
      drawMessagePanel("NO SOUND", "Not enough memory, or the", "speaker didn't start", true);
    } else {
      SleepSoundKind kind = (SleepSoundKind)soundIndex;
      drawSleepSoundPicture(kind, 8, 24, theme.normal, playing ? theme.accent : theme.info);
      screenCanvas.setTextDatum(top_left);
      screenCanvas.setFont(&fonts::DejaVu18); screenCanvas.setTextColor(theme.bright);
      screenCanvas.drawString(sleepSoundNames[kind], 46, 22);
      screenCanvas.setFont(FONT_SMALL); screenCanvas.setTextColor(theme.info);
      screenCanvas.drawString(fitTextToWidth(sleepSoundDescriptions[kind], SCREEN_WIDTH - 50), 46, 42);
      // the waveform being played (or a flat line)
      const int waveTop = 56, waveHeight = 40, waveMiddle = waveTop + waveHeight / 2;
      screenCanvas.drawRoundRect(4, waveTop, SCREEN_WIDTH - 8, waveHeight, 4, theme.dark);
      if (playing && lastFilled >= 0) {
        const int16_t* samples = buffers[lastFilled];
        int offset = (millis() * 24) % (SLEEP_SOUNDS_CHUNK_SAMPLES - 232 * 8);
        int previousY = waveMiddle;
        for (int column = 0; column < SCREEN_WIDTH - 12; ++column) {
          int32_t value = samples[offset + column * 8];
          int y = waveMiddle - (int)(value * (waveHeight / 2 - 3) / 16000);
          y = constrain(y, waveTop + 2, waveTop + waveHeight - 3);
          screenCanvas.drawLine(6 + column - 1, previousY, 6 + column, y, theme.accent);
          previousY = y;
        }
      } else {
        screenCanvas.setTextDatum(middle_center); screenCanvas.setFont(FONT_BODY); screenCanvas.setTextColor(theme.normal);
        screenCanvas.drawString("Press OK to play", SCREEN_WIDTH / 2, waveMiddle);
        screenCanvas.setTextDatum(top_left);
      }
      // the state, timer and volume
      screenCanvas.setFont(FONT_BODY); screenCanvas.setTextColor(playing ? theme.good : theme.dim);
      screenCanvas.drawString(playing ? "Playing" : "Stopped", 6, 101);
      screenCanvas.setTextDatum(top_right);
      String timerText;
      if (!sleepTimerChoicesMinutes[timerChoice]) timerText = "No timer";
      else if (playing) {
        uint32_t leftSeconds = (timerMs() - min(timerMs(), millis() - startedAtMs) + 999) / 1000;
        char text[24]; snprintf(text, sizeof(text), "Stops in %lu:%02lu", (unsigned long)(leftSeconds / 60), (unsigned long)(leftSeconds % 60));
        timerText = text;
      } else timerText = String("Timer ") + sleepTimerChoicesMinutes[timerChoice] + " min";
      screenCanvas.setTextColor(theme.accent); screenCanvas.drawString(timerText, SCREEN_WIDTH - 6, 101);
      // volume bar
      screenCanvas.setFont(FONT_SMALL); screenCanvas.setTextDatum(top_left); screenCanvas.setTextColor(theme.dim);
      screenCanvas.drawString("VOL", 6, 120);
      screenCanvas.drawRoundRect(30, 121, SCREEN_WIDTH - 36, 7, 3, theme.dim);
      screenCanvas.fillRoundRect(31, 122, (SCREEN_WIDTH - 38) * volume / 255, 5, 2, theme.info);
    }
    drawHintBarPages(";. sound  OK or SPC play or stop", "T timer  - = volume  DEL back");
    presentFrame(); lastDrawMs = millis(); waitForNextFrame();
  }

  stopPlaying();
  if (!speakerWasRunning) speaker.end(); else speaker.setVolume(previousVolume);
  free(buffers[0]); free(buffers[1]); delete generator;
  if (settingsChanged && store.begin("dg_sleep", false)) {
    store.putUChar("sound", soundIndex); store.putUChar("timer", timerChoice); store.putUChar("volume", volume); store.end();
  }
  logf(LEVEL_INFO, "SLEEPSND", "closed, %s", memorySnapshot().c_str());
}
