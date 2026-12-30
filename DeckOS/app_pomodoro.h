// Adjustable focus sessions. The shared service advances phases in any app.
#pragma once
#include "background_alerts.h"

PomodoroSettings pomodoroOptions;

void loadPomodoroSettings() {
  Preferences preferences;
  if (preferences.begin("dg_pomo", true)) {
    pomodoroOptions.workMinutes = constrain(preferences.getUChar("work", 25), 1, 180);
    pomodoroOptions.shortBreakMinutes = constrain(preferences.getUChar("short", 5), 1, 180);
    pomodoroOptions.longBreakMinutes = constrain(preferences.getUChar("long", 15), 1, 180);
    pomodoroOptions.workRoundsBeforeLongBreak = constrain(preferences.getUChar("rounds", 4), 1, 8);
    preferences.end();
  }
  pomodoroTimer.configure(pomodoroOptions);
}

bool savePomodoroSettings() {
  Preferences preferences;
  if (!preferences.begin("dg_pomo", false)) return false;
  bool saved = preferences.putUChar("work", pomodoroOptions.workMinutes) == 1;
  saved &= preferences.putUChar("short", pomodoroOptions.shortBreakMinutes) == 1;
  saved &= preferences.putUChar("long", pomodoroOptions.longBreakMinutes) == 1;
  saved &= preferences.putUChar("rounds", pomodoroOptions.workRoundsBeforeLongBreak) == 1;
  preferences.end();
  return saved;
}

void drawPomodoroScreen(int selectedSetting, int typedDigits) {
  clearScreen();
  drawBackgroundGrid(STATUS_BAR_HEIGHT, CONTENT_BOTTOM);
  drawStatusBar("POMODORO");

  PomodoroPhase phase = pomodoroTimer.phase();
  bool idle = phase == POMODORO_IDLE;
  bool paused = pomodoroTimer.isPaused();
  uint32_t remainingMs = idle ? pomodoroOptions.workMinutes * 60000UL : pomodoroTimer.remainingMs(millis());
  float fraction = idle ? 1.0f : (float)remainingMs / pomodoroTimer.phaseLength();
  uint16_t phaseColor = idle || paused ? theme.dim : phase == POMODORO_WORK ? theme.accent : theme.good;
  drawProgressRing(54, 68, 44, 5, fraction, phaseColor);
  if (!idle && fraction > 0.01f) {
    float tipAngle = (-90.0f + 360.0f * fraction) * (PI / 180.0f);
    screenCanvas.fillCircle(54 + (int)roundf(cosf(tipAngle) * 41.5f), 68 + (int)roundf(sinf(tipAngle) * 41.5f), 3, theme.normal);
  }
  uint32_t seconds = (remainingMs + 999) / 1000;
  char digits[12];
  snprintf(digits, sizeof(digits), "%02lu:%02lu", (unsigned long)(seconds / 60), (unsigned long)(seconds % 60));
  drawBigNumber(digits, 54, 63, 74, 24, theme.bright);
  screenCanvas.setFont(FONT_SMALL);
  screenCanvas.setTextDatum(middle_center);
  screenCanvas.setTextColor(phaseColor);
  const char* phaseLabel = idle ? "Ready" : paused ? "Paused" : phase == POMODORO_WORK ? "Work" :
                           phase == POMODORO_SHORT_BREAK ? "Short break" : "Long break";
  screenCanvas.drawString(phaseLabel, 54, 83);

  screenCanvas.fillRoundRect(108, 24, SCREEN_WIDTH - 113, 92, 5, theme.dark);
  screenCanvas.drawRoundRect(108, 24, SCREEN_WIDTH - 113, 92, 5, theme.dim);
  const char* labels[] = { "Work", "Short break", "Long break", "Rounds" };
  int values[] = { pomodoroOptions.workMinutes, pomodoroOptions.shortBreakMinutes, pomodoroOptions.longBreakMinutes,
                   pomodoroOptions.workRoundsBeforeLongBreak };
  for (int row = 0; row < 4; ++row) {
    int centerY = 36 + row * 17;
    bool selected = row == selectedSetting;
    if (selected) screenCanvas.fillRoundRect(111, centerY - 7, SCREEN_WIDTH - 119, 15, 3, theme.bright);
    screenCanvas.setTextDatum(middle_left);
    screenCanvas.setTextColor(selected ? theme.selectText : theme.normal);
    screenCanvas.drawString(labels[row], 116, centerY);
    screenCanvas.setTextDatum(middle_right);
    char value[12];
    snprintf(value, sizeof(value), "%d%s%s", values[row], selected && typedDigits == 1 ? "_" : "", row == 3 ? "" : " min");
    screenCanvas.setTextColor(selected ? theme.selectText : theme.accent);
    screenCanvas.drawString(value, SCREEN_WIDTH - 11, centerY);
  }
  int rounds = pomodoroOptions.workRoundsBeforeLongBreak;
  int completed = phase == POMODORO_LONG_BREAK ? rounds : pomodoroTimer.completedWorkRounds() % rounds;
  for (int round = 0; round < rounds; ++round) {
    int x = 119 + round * 14;
    if (round < completed) screenCanvas.fillCircle(x, 106, 3, theme.accent);
    else screenCanvas.drawCircle(x, 106, 3, theme.dim);
  }
  drawHintBarPages(idle ? "SPC start  ;. setting  ,/ change" : paused ? "SPC resume  ;. setting  ,/ change" :
                   "SPC pause  ;. setting  ,/ change", "0-9 type minutes  R reset");
}

void runPomodoroApp() {
  int selectedSetting = 0;
  bool changed = false;
  // Number keys type the minutes (up to 2 digits) on Work / Short break / Long break; 1-8 sets Rounds.
  int typedValue = 0, typedDigits = 0; uint32_t typedAtMs = 0;
  for (;;) {
    M5Cardputer.update();
    serviceNetwork();
    KeyPress key = readNavigationKey();
    if (key.back) break;
    if (key.enter || key.space) {
      if (pomodoroTimer.phase() == POMODORO_IDLE) pomodoroTimer.start(millis());
      else if (pomodoroTimer.isPaused()) pomodoroTimer.resume(millis());
      else pomodoroTimer.pause(millis());
    }
    if (key.typedCharacter == 'r' || key.typedCharacter == 'R') {
      pomodoroTimer.stop();
      pendingBackgroundAlerts &= ~BACKGROUND_POMODORO;
      snoozedBackgroundAlerts &= ~BACKGROUND_POMODORO;
    }
    if (key.up || key.down || key.tab) { selectedSetting = (selectedSetting + (key.up ? 3 : 1)) % 4; typedDigits = 0; }
    if (typedDigits && millis() - typedAtMs > 2500) typedDigits = 0;   // a pause ends the number
    if (key.typedCharacter >= '0' && key.typedCharacter <= '9' && !key.autoRepeat && !key.fn && !key.ctrl) {
      int digit = key.typedCharacter - '0';
      if (selectedSetting == 3) {
        if (digit >= 1 && digit <= 8) { pomodoroOptions.workRoundsBeforeLongBreak = digit; changed = true; }
      } else {
        typedValue = typedDigits == 1 ? typedValue * 10 + digit : digit;
        typedDigits = typedDigits == 1 ? 0 : 1;   // the second digit finishes it
        typedAtMs = millis();
        int minutes = max(1, typedValue);
        if (selectedSetting == 0) pomodoroOptions.workMinutes = minutes;
        else if (selectedSetting == 1) pomodoroOptions.shortBreakMinutes = minutes;
        else pomodoroOptions.longBreakMinutes = minutes;
        changed = true;
      }
      pomodoroTimer.configure(pomodoroOptions);
    }
    if (key.left || key.right) {
      typedDigits = 0;
      int change = key.left ? -1 : 1;
      switch (selectedSetting) {
        case 0: pomodoroOptions.workMinutes = constrain(pomodoroOptions.workMinutes + change, 1, 180); break;
        case 1: pomodoroOptions.shortBreakMinutes = constrain(pomodoroOptions.shortBreakMinutes + change, 1, 180); break;
        case 2: pomodoroOptions.longBreakMinutes = constrain(pomodoroOptions.longBreakMinutes + change, 1, 180); break;
        case 3: pomodoroOptions.workRoundsBeforeLongBreak = constrain(pomodoroOptions.workRoundsBeforeLongBreak + change, 1, 8); break;
      }
      pomodoroTimer.configure(pomodoroOptions);
      changed = true;
    }
    drawPomodoroScreen(selectedSetting, typedDigits);
    presentFrame();
    waitForNextFrame();
  }
  if (changed && !savePomodoroSettings()) {
    clearScreen();
    drawStatusBar("POMODORO");
    drawMessagePanel("SAVE FAILED", "Settings could not save", "", true);
    presentFrame();
    delay(1200);
  }
}
