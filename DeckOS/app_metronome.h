// The ESP timer dispatches clicks independently of the screen refresh.
#pragma once
#include "background_alerts.h"
#include "metronome.h"
#include "chime.h"
#include <esp_timer.h>

std::atomic<bool> metronomeRunning{false}, metronomeSpeakerReady{false};
std::atomic<int> metronomeBeatsPerBar{4};
std::atomic<uint32_t> metronomeNextBeat{0}, metronomeLastBeatMs{0}, metronomeCallbacksInFlight{0};

void onMetronomeBeat(void*) {
  metronomeCallbacksInFlight.fetch_add(1);
  if (metronomeRunning.load()) {
    uint32_t beat = metronomeNextBeat.fetch_add(1);
    metronomeLastBeatMs.store(millis());
    bool accent = beatIsAccent(beat, metronomeBeatsPerBar.load());
    if (metronomeSpeakerReady.load() && !backgroundAlertShowing.load() && !serialTestMute) {
      // chime.h clicks, rendered once when the metronome opened: nothing to compute on the beat
      if (accent && metronomeClicks.accent) M5Cardputer.Speaker.playRaw(metronomeClicks.accent, metronomeClicks.accentSamples, CHIME_SAMPLE_RATE, false, 1, 6, true);
      else if (metronomeClicks.tick) M5Cardputer.Speaker.playRaw(metronomeClicks.tick, metronomeClicks.tickSamples, CHIME_SAMPLE_RATE, false, 1, 6, true);
    }
  }
  metronomeCallbacksInFlight.fetch_sub(1);
}

void stopMetronome(esp_timer_handle_t timer) {
  if (!metronomeRunning.exchange(false)) return;
  esp_timer_stop(timer);
  while (metronomeCallbacksInFlight.load()) delay(1);
  if (metronomeSpeakerReady.load()) M5Cardputer.Speaker.stop();
}

bool runTempoTrainerTab();   // app_tempo_trainer.h: the TRAINER tab (Tab key)

void drawMetronomeScreen(int bpm, int typedTempo, bool timerError) {
  clearScreen();
  drawBackgroundGrid(STATUS_BAR_HEIGHT, CONTENT_BOTTOM);
  drawStatusBar("METRONOME");
  bool playing = metronomeRunning.load();
  char digits[8];
  snprintf(digits, sizeof(digits), "%d", typedTempo >= 0 ? typedTempo : bpm);
  drawBigNumber(digits, 68, 54, 118, 48, typedTempo >= 0 ? theme.info : theme.bright, middle_center, true);
  screenCanvas.setFont(FONT_SMALL);
  screenCanvas.setTextDatum(middle_center);
  screenCanvas.setTextColor(theme.dim);
  screenCanvas.drawString("BPM", 68, 83);

  // Classic tabletop metronome silhouette + animated swinging pendulum arm on the right half
  int pivotX = 180, pivotY = 81, armLen = 43;
  // subtle trapezoid metronome body behind the pendulum
  screenCanvas.drawLine(pivotX - 18, pivotY + 2, pivotX - 7, 36, theme.dark);
  screenCanvas.drawLine(pivotX + 18, pivotY + 2, pivotX + 7, 36, theme.dark);
  screenCanvas.drawFastHLine(pivotX - 7, 36, 15, theme.dark);
  screenCanvas.drawFastHLine(pivotX - 20, pivotY + 2, 41, theme.dim);
  screenCanvas.drawArc(pivotX, pivotY, armLen - 1, armLen, 232, 308, theme.dark);
  for (float mark : { -0.62f, 0.0f, 0.62f }) {
    float a = -PI / 2 + mark;
    screenCanvas.fillCircle(pivotX + (int)roundf(cosf(a) * armLen), pivotY + (int)roundf(sinf(a) * armLen), 1, theme.dim);
  }
  uint32_t nextBeat = metronomeNextBeat.load();
  uint32_t lastBeatMs = metronomeLastBeatMs.load();
  float periodMs = max(100.0f, 60000.0f / max(1, bpm));
  float swingAngle = -PI / 2;
  if (playing && nextBeat) {
    float frac = min(1.0f, (millis() - lastBeatMs) / periodMs);
    bool goRight = (nextBeat % 2) == 0;
    float t = goRight ? (frac * 2.0f - 1.0f) : (1.0f - frac * 2.0f);
    swingAngle = -PI / 2 + t * 0.62f;
  }
  int bobDist = 31;   // sliding counterweight on the rod
  int bobX = pivotX + (int)roundf(cosf(swingAngle) * bobDist);
  int bobY = pivotY + (int)roundf(sinf(swingAngle) * bobDist);
  int tipX = pivotX + (int)roundf(cosf(swingAngle) * armLen);
  int tipY = pivotY + (int)roundf(sinf(swingAngle) * armLen);
  drawThickLine(pivotX, pivotY, tipX, tipY, 2, playing ? theme.bright : theme.dim);
  screenCanvas.fillCircle(bobX, bobY, 5, playing ? theme.accent : theme.bright);
  screenCanvas.drawCircle(bobX, bobY, 5, theme.normal);
  screenCanvas.fillCircle(pivotX, pivotY, 3, theme.dim);

  int beatsPerBar = metronomeBeatsPerBar.load();
  int firstDotX = SCREEN_WIDTH / 2 - (beatsPerBar - 1) * 10;
  int activeBeat = nextBeat ? (nextBeat - 1) % beatsPerBar : 0;
  bool showBeat = playing && nextBeat && millis() - lastBeatMs < 130;
  for (int beat = 0; beat < beatsPerBar; ++beat) {
    int x = firstDotX + beat * 20;
    bool accent = beatIsAccent(beat, beatsPerBar);
    if (showBeat && beat == activeBeat) {
      screenCanvas.fillCircle(x, 96, 6, accent ? theme.accent : theme.bright);
      screenCanvas.drawCircle(x, 96, 8, accent ? SLOT_ACCENT_SCAN : SLOT_BRIGHT_SCAN);
    } else {
      screenCanvas.fillCircle(x, 96, 4, theme.dark);
      screenCanvas.drawCircle(x, 96, 4, accent ? theme.accent : theme.dim);
    }
  }

  char detail[32];
  const char* status = timerError ? "Timer error" : !metronomeSpeakerReady.load() ? "Speaker error" : nullptr;
  screenCanvas.setFont(FONT_SMALL);
  if (status) {
    screenCanvas.setTextDatum(middle_center);
    screenCanvas.setTextColor(theme.alert);
    screenCanvas.drawString(status, SCREEN_WIDTH / 2, 114);
  } else {
    snprintf(detail, sizeof(detail), "%d/bar", beatsPerBar);
    screenCanvas.setTextDatum(middle_left);
    screenCanvas.setTextColor(theme.info);
    screenCanvas.drawString(detail, 12, 114);
    screenCanvas.drawString("VOL", 118, 114);
    drawSliderBar(140, 110, 66, 7, speakerVolume / 255.0f, theme.accent, false);
    screenCanvas.setTextDatum(middle_right);
    screenCanvas.setTextColor(theme.normal);
    screenCanvas.drawString(String(speakerVolume * 100 / 255) + "%", SCREEN_WIDTH - 8, 114);
  }
  drawHintBarPages(typedTempo >= 0 ? "OK set BPM  DEL erase" : playing ? "SPC stop  T tap  ;. tempo" : "SPC start  T tap  ;. tempo",
                   "0-9 BPM  ,/ beats  -= vol  TAB trainer");
}

void runMetronomeApp() {
  static int bpm = 120;
  esp_timer_handle_t timer = nullptr;
  esp_timer_create_args_t timerArgs = {};
  timerArgs.callback = onMetronomeBeat;
  timerArgs.name = "metronome";
  timerArgs.skip_unhandled_events = true;
  esp_err_t created = esp_timer_create(&timerArgs, &timer);
  bool timerError = created != ESP_OK;
  if (timerError) logf(LEVEL_ERROR, "METRONOME", "couldn't create timer (%d)", created);

  auto& speaker = M5Cardputer.Speaker;
  bool speakerWasRunning = speaker.isRunning();
  uint8_t previousVolume = speaker.getVolume();
  metronomeSpeakerReady.store(speakerWasRunning || speaker.begin());
  if (metronomeSpeakerReady.load()) speaker.setVolume(speakerVolume);
  if (!prepareMetronomeClicks()) logf(LEVEL_WARN, "METRONOME", "no memory for the click sounds");
  bool volumeChanged = false;
  uint32_t tapTimes[5] = {};
  int tapCount = 0;
  int typedTempo = -1, typedDigits = 0;
  auto setTempo = [&](int value) {
    bpm = clampTempo(value);
    if (metronomeRunning.load() && esp_timer_restart(timer, beatIntervalMicroseconds(bpm)) != ESP_OK) {
      stopMetronome(timer);
      timerError = true;
    }
  };
  auto startMetronome = [&]() {
    if (!timer) return;
    metronomeNextBeat.store(0);
    timerError = esp_timer_start_periodic(timer, beatIntervalMicroseconds(bpm)) != ESP_OK;
    if (timerError) return;
    metronomeRunning.store(true);
    onMetronomeBeat(nullptr);
  };

  for (;;) {
    M5Cardputer.update();
    KeyPress key = readNavigationKey();
    char character = key.typedCharacter;
    if (key.tab && !key.autoRepeat && typedTempo < 0) {   // the TRAINER tab: speeds up on its own
      stopMetronome(timer);
      if (runTempoTrainerTab()) break;
      continue;
    }
    if (key.back) {
      if (typedTempo < 0) break;
      if (key.backspace && typedDigits > 1) { typedTempo /= 10; --typedDigits; }
      else { typedTempo = -1; typedDigits = 0; }
    } else if (character >= '0' && character <= '9' && typedDigits < 3) {
      if (typedTempo < 0) typedTempo = 0;
      typedTempo = typedTempo * 10 + character - '0';
      ++typedDigits;
    } else if (key.enter || key.space) {
      if (typedTempo >= 0) {
        setTempo(typedTempo);
        typedTempo = -1;
        typedDigits = 0;
        if (!metronomeRunning.load()) startMetronome();
      } else if (metronomeRunning.load()) stopMetronome(timer);
      else startMetronome();
    } else if ((character == 't' || character == 'T') && (tapCount == 0 || tapTimes[tapCount - 1] != keyHeldSinceMs)) {
      if (tapCount == 5) { memmove(tapTimes, tapTimes + 1, 4 * sizeof(tapTimes[0])); --tapCount; }
      tapTimes[tapCount++] = keyHeldSinceMs;
      int tappedBpm = tempoFromTaps(tapTimes, tapCount);
      if (tappedBpm) setTempo(tappedBpm);
    } else if (character == '-' || character == '_' || character == '=' || character == '+') {
      // volume: - quieter, = louder, saved with the other settings on the way out
      int volume = speakerVolume + (character == '=' || character == '+' ? 16 : -16);
      speakerVolume = constrain(volume, 0, 255);
      if (metronomeSpeakerReady.load()) speaker.setVolume(speakerVolume);
      volumeChanged = true;
    } else if (key.up || key.down) {
      int step = millis() - keyHeldSinceMs > 1000 ? 5 : 1;
      setTempo(bpm + (key.up ? step : -step));
    } else if (key.left || key.right) {
      metronomeBeatsPerBar.store(constrain(metronomeBeatsPerBar.load() + (key.right ? 1 : -1), 1, 8));
    }
    drawMetronomeScreen(bpm, typedTempo, timerError);
    presentFrame();
    waitForNextFrame();
  }
  if (timer) {
    stopMetronome(timer);
    esp_timer_delete(timer);
  }
  if (metronomeSpeakerReady.exchange(false)) {
    speaker.stop();
    speaker.setVolume(previousVolume);
    if (!speakerWasRunning) speaker.end();
  }
  releaseMetronomeClicks();
  if (volumeChanged) saveSettings();
}
