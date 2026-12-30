// =====================================================================
//  METRONOME > TRAINER tab (Tab in METRONOME): a metronome that speeds up (or slows down) on its own. Set the start and finish
//  tempo, how many bpm to change, and after how many bars; e.g. 120 -> 140, +4 every 8 bars. Two bars before each change
//  a gentle banner says what's coming. It uses the metronome's clicks (chime.h) on its own esp_timer; the tempo changes
//  inside the timer callback on the bar line, so the change is exact. While it runs the screen stays on and the unit
//  won't idle-sleep (metronomeRunning). Settings are kept in NVS "trainer".
// =====================================================================
#pragma once
#include "app_metronome.h"
#include "tempo_trainer.h"

static TempoTrainerPlan trainerPlan;                 // read by the timer callback while it runs (not changed then)
static esp_timer_handle_t trainerTimer = nullptr;
static std::atomic<uint32_t> trainerNextBeat{0}, trainerCallbacksInFlight{0}, trainerLastBeatMs{0};

void onTrainerBeat(void*) {
  trainerCallbacksInFlight.fetch_add(1);
  if (metronomeRunning.load()) {
    uint32_t beat = trainerNextBeat.fetch_add(1);
    trainerLastBeatMs.store(millis());
    bool accent = beatIsAccent(beat, trainerPlan.beatsPerBar);
    if (metronomeSpeakerReady.load() && !backgroundAlertShowing.load() && !serialTestMute) {
      if (accent && metronomeClicks.accent) M5Cardputer.Speaker.playRaw(metronomeClicks.accent, metronomeClicks.accentSamples, CHIME_SAMPLE_RATE, false, 1, 6, true);
      else if (metronomeClicks.tick) M5Cardputer.Speaker.playRaw(metronomeClicks.tick, metronomeClicks.tickSamples, CHIME_SAMPLE_RATE, false, 1, 6, true);
    }
    int now = trainerTempoForBeat(trainerPlan, beat), next = trainerTempoForBeat(trainerPlan, beat + 1);
    if (next != now && trainerTimer) esp_timer_restart(trainerTimer, beatIntervalMicroseconds(next));   // the next beat comes at the new tempo
  }
  trainerCallbacksInFlight.fetch_sub(1);
}

static void loadTrainerPlan(TempoTrainerPlan& plan) {
  Preferences store;
  if (!store.begin("dg_train", true)) return;
  plan.startBpm = clampTempo(store.getUShort("start", 120));
  plan.finishBpm = clampTempo(store.getUShort("finish", 140));
  plan.stepBpm = constrain((int)store.getUShort("step", 4), 1, 100);
  plan.measuresPerStep = constrain((int)store.getUShort("bars", 8), 1, 64);
  plan.beatsPerBar = constrain((int)store.getUChar("beats", 4), 1, 12);
  store.end();
}
static void saveTrainerPlan(const TempoTrainerPlan& plan) {
  Preferences store;
  if (!store.begin("dg_train", false)) return;
  store.putUShort("start", plan.startBpm); store.putUShort("finish", plan.finishBpm); store.putUShort("step", plan.stepBpm);
  store.putUShort("bars", plan.measuresPerStep); store.putUChar("beats", plan.beatsPerBar);
  store.end();
}

// Runs the TRAINER tab inside METRONOME, which owns the speaker and the click sounds. Returns true when DEL should leave
// METRONOME altogether, false when Tab goes back to the plain metronome.
bool runTempoTrainerTab() {
  loadTrainerPlan(trainerPlan);
  TempoTrainerPlan plan = trainerPlan;
  esp_timer_create_args_t timerArgs = {};
  timerArgs.callback = onTrainerBeat; timerArgs.name = "trainer"; timerArgs.skip_unhandled_events = true;
  bool timerError = esp_timer_create(&timerArgs, &trainerTimer) != ESP_OK;
  if (timerError) { trainerTimer = nullptr; logf(LEVEL_ERROR, "TRAINER", "couldn't create the timer"); }
  auto& speaker = M5Cardputer.Speaker;   // already started by METRONOME
  bool leaveApp = false;

  static const char* const fieldLabels[] = { "START", "FINISH", "CHANGE BY", "EVERY", "BEATS A BAR" };
  const int fieldCount = 5;
  int selectedField = 0, typedValue = -1, typedDigits = 0;
  bool planChanged = false, volumeChanged = false;
  uint32_t lastDrawMs = 0;
  auto fieldValue = [&](int field) -> int& {
    switch (field) { case 0: return plan.startBpm; case 1: return plan.finishBpm; case 2: return plan.stepBpm; case 3: return plan.measuresPerStep; default: return plan.beatsPerBar; }
  };
  auto fieldLimits = [&](int field, int& low, int& high) {
    switch (field) { case 0: case 1: low = METRONOME_SLOWEST_BPM; high = METRONOME_FASTEST_BPM; break; case 2: low = 1; high = 100; break; case 3: low = 1; high = 64; break; default: low = 1; high = 12; }
  };
  auto commitTyped = [&]() {
    if (typedValue < 0) return;
    int low, high; fieldLimits(selectedField, low, high);
    fieldValue(selectedField) = constrain(typedValue, low, high);
    typedValue = -1; typedDigits = 0; planChanged = true;
  };
  auto stopTrainer = [&]() {
    if (!metronomeRunning.exchange(false)) return;
    esp_timer_stop(trainerTimer);
    while (trainerCallbacksInFlight.load()) delay(1);
    if (metronomeSpeakerReady.load()) speaker.stop();
  };
  auto startTrainer = [&]() {
    if (!trainerTimer) return;
    commitTyped();
    trainerPlan = plan;   // the callback reads this; it isn't touched while running
    trainerNextBeat.store(0);
    metronomeRunning.store(true);
    if (esp_timer_start_periodic(trainerTimer, beatIntervalMicroseconds(trainerTempoForBeat(trainerPlan, 0))) != ESP_OK) { metronomeRunning.store(false); timerError = true; return; }
    onTrainerBeat(nullptr);   // the first click now
    logf(LEVEL_INFO, "TRAINER", "%d -> %d bpm, %+d every %d bars of %d", plan.startBpm, plan.finishBpm,
         plan.finishBpm >= plan.startBpm ? plan.stepBpm : -plan.stepBpm, plan.measuresPerStep, plan.beatsPerBar);
  };

  for (;;) {
    M5Cardputer.update(); serviceNetwork();
    KeyPress key = readNavigationKey();
    bool running = metronomeRunning.load();
    if (running) lastDisplayInputMs = millis();   // Keep the screen awake while the trainer plays
    char character = key.typedCharacter;
    if (key.tab && !key.autoRepeat) break;   // back to the plain metronome
    if (key.back) {
      if (typedValue >= 0 && key.backspace && typedDigits > 1) { typedValue /= 10; --typedDigits; }
      else if (typedValue >= 0) { typedValue = -1; typedDigits = 0; }
      else { leaveApp = true; break; }
    } else if (key.space || (key.enter && typedValue < 0)) {
      if (running) stopTrainer(); else startTrainer();
    } else if (key.enter) {
      commitTyped();
    } else if (!running && character >= '0' && character <= '9' && !key.autoRepeat && !key.fn && !key.ctrl) {
      if (typedValue < 0) typedValue = 0;
      typedValue = typedValue * 10 + (character - '0');
      if (++typedDigits >= 3) commitTyped();
    } else if (!running && (key.up || key.down)) {
      commitTyped();
      selectedField = (selectedField + (key.up ? fieldCount - 1 : 1)) % fieldCount;
    } else if (!running && (key.left || key.right)) {
      commitTyped();
      int low, high; fieldLimits(selectedField, low, high);
      int step = key.autoRepeat && selectedField <= 1 ? 5 : 1;
      fieldValue(selectedField) = constrain(fieldValue(selectedField) + (key.left ? -step : step), low, high);
      planChanged = true;
    } else if (character == 'r' || character == 'R') {
      if (running) { stopTrainer(); startTrainer(); }   // from the top
    }
    if (volumeStepFromKey(key)) {
      speakerVolume = constrain(speakerVolume + 12 * volumeStepFromKey(key), 0, 255);
      if (metronomeSpeakerReady.load()) speaker.setVolume(speakerVolume);
      volumeChanged = true;
    }

    // ~25 fps while it plays (the beat dots), slower while setting up
    if (!key.any && lastDrawMs && millis() - lastDrawMs < (running ? 40u : 250u)) { waitForNextFrame(); continue; }
    clearScreen(); drawStatusBar("TRAINER");
    running = metronomeRunning.load();
    if (!running) {
      // ---- setting up: five rows and a summary
      const int rowHeight = 16, firstRowY = 19;
      for (int field = 0; field < fieldCount; ++field) {
        int y = firstRowY + field * rowHeight;
        bool selected = field == selectedField;
        String value;
        if (selected && typedValue >= 0) value = String(typedValue) + "_";
        else value = String(fieldValue(field));
        value += field <= 1 ? " bpm" : field == 2 ? " bpm" : field == 3 ? (fieldValue(3) == 1 ? " bar" : " bars") : "";
        drawListRow(y, rowHeight - 1, selected, fieldLabels[field], value, theme.normal, theme.accent, 90);
      }
      screenCanvas.setFont(FONT_SMALL); screenCanvas.setTextDatum(top_left); screenCanvas.setTextColor(theme.info);
      int steps = trainerStepCount(plan);
      uint32_t totalBeats = (uint32_t)steps * trainerBeatsPerStep(plan);
      double minutes = 0;
      for (int step = 0; step < steps; ++step) minutes += (double)trainerBeatsPerStep(plan) / trainerTempoForStep(plan, step);
      String summary = steps == 0 ? String("Start = finish: a steady ") + plan.startBpm + " bpm"
                     : String(steps) + (steps == 1 ? " change, " : " changes, ") + String(minutes, 1) + " min to reach " + plan.finishBpm;
      (void)totalBeats;
      screenCanvas.drawString(briefLabel(summary, SCREEN_WIDTH - 10), 6, firstRowY + fieldCount * rowHeight + 2);
      if (timerError) { screenCanvas.setTextColor(theme.alert); screenCanvas.drawString("Timer error - reopen the app", 6, 118); }
      drawHintBarPages(";. field  ,/ or 0-9 change", "SPC start  TAB metronome  DEL back");
    } else {
      // ---- playing
      uint32_t beatsPlayed = trainerNextBeat.load();
      uint32_t beat = beatsPlayed ? beatsPlayed - 1 : 0;   // the beat that last sounded
      int tempo = trainerTempoForBeat(trainerPlan, beat);
      int step = trainerStepForBeat(trainerPlan, beat), steps = trainerStepCount(trainerPlan);
      bool finished = trainerReachedFinish(trainerPlan, beat);
      bool warning = trainerWarningShown(trainerPlan, beat);
      // the tempo, big
      char digits[8]; snprintf(digits, sizeof(digits), "%d", tempo);
      drawBigNumber(digits, 70, 50, 120, 40, theme.bright);
      screenCanvas.setFont(FONT_SMALL); screenCanvas.setTextDatum(top_center); screenCanvas.setTextColor(theme.dim);
      screenCanvas.drawString("BPM", 70, 74);
      // the right side: where it's going
      screenCanvas.setTextDatum(top_left); screenCanvas.setFont(FONT_SMALL); screenCanvas.setTextColor(theme.info);
      screenCanvas.drawString(finished ? "FINISH TEMPO" : step == 0 ? "START TEMPO" : (String("STEP ") + step + " OF " + steps).c_str(), 140, 22);
      screenCanvas.setFont(FONT_BODY); screenCanvas.setTextColor(theme.normal);
      screenCanvas.drawString(String(trainerPlan.startBpm) + " to " + trainerPlan.finishBpm, 140, 34);
      int perStep = trainerBeatsPerStep(trainerPlan);
      int barInStep = (int)((beat % perStep) / trainerPlan.beatsPerBar) + 1;
      screenCanvas.setFont(FONT_SMALL); screenCanvas.setTextColor(theme.dim);
      if (!finished) screenCanvas.drawString(String("bar ") + barInStep + " of " + trainerPlan.measuresPerStep, 140, 52);
      else screenCanvas.drawString("holding here", 140, 52);
      // the beat dots, the one that just played lit
      int beatInBar = (int)(beat % trainerPlan.beatsPerBar);
      bool lit = millis() - trainerLastBeatMs.load() < 120;
      int dotSpacing = min(16, 96 / max(1, trainerPlan.beatsPerBar));
      for (int dot = 0; dot < trainerPlan.beatsPerBar; ++dot) {
        int x = 144 + dot * dotSpacing, y = 70;
        if (dot == beatInBar && lit) screenCanvas.fillCircle(x, y, 4, dot == 0 ? theme.accent : theme.bright);
        else screenCanvas.drawCircle(x, y, 4, dot == beatInBar ? theme.normal : theme.dim);
      }
      // the gentle heads-up, two bars before a change
      if (warning) {
        uint32_t left = trainerBeatsUntilChange(trainerPlan, beat);
        int barsLeft = (int)((left + trainerPlan.beatsPerBar - 1) / trainerPlan.beatsPerBar);
        int next = trainerTempoForStep(trainerPlan, step + 1);
        uint16_t bannerColor = (millis() / 600) % 2 ? theme.dark : theme.background;   // a slow, soft pulse
        screenCanvas.fillRoundRect(4, 88, SCREEN_WIDTH - 8, 26, 5, bannerColor);
        screenCanvas.drawRoundRect(4, 88, SCREEN_WIDTH - 8, 26, 5, theme.info);
        screenCanvas.setFont(FONT_BODY); screenCanvas.setTextDatum(middle_center); screenCanvas.setTextColor(theme.info);
        String text = String(next > tempo ? "Speeding up to " : "Slowing to ") + next + (barsLeft <= 1 ? " next bar" : String(" in ") + barsLeft + " bars");
        screenCanvas.drawString(briefLabel(text, SCREEN_WIDTH - 16), SCREEN_WIDTH / 2, 101);
      } else if (finished) {
        screenCanvas.setFont(FONT_BODY); screenCanvas.setTextDatum(middle_center); screenCanvas.setTextColor(theme.good);
        screenCanvas.drawString(String("Made it: ") + trainerPlan.finishBpm + " bpm", SCREEN_WIDTH / 2, 101);
      } else {
        // progress toward the finish
        int total = max(1, steps * perStep);
        int done = min((int)beat, total);
        screenCanvas.drawRoundRect(6, 97, SCREEN_WIDTH - 12, 8, 3, theme.dim);
        screenCanvas.fillRoundRect(7, 98, (SCREEN_WIDTH - 14) * done / total, 6, 2, theme.accent);
      }
      drawHintBarPages("SPC stop  R from the top", "TAB metronome  - = vol  DEL back");
    }
    presentFrame(); lastDrawMs = millis(); waitForNextFrame();
  }

  stopTrainer();
  if (trainerTimer) { esp_timer_delete(trainerTimer); trainerTimer = nullptr; }
  if (planChanged) saveTrainerPlan(plan);
  if (volumeChanged) saveSettings();
  return leaveApp;
}
