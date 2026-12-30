// Daily alarm, including weekday, tone and snooze settings.
#pragma once
#include "background_alerts.h"
#include "driver/rtc_io.h"

struct StoredAlarmOptions {
  uint8_t hour, minute, weekdays, enabled, tone, snoozeMinutes;
};

void loadAlarmSettings() {
  Preferences preferences;
  if (!preferences.begin("dg_alarm", true)) return;
  StoredAlarmOptions stored;
  size_t received = preferences.getBytesLength("options") == sizeof(stored)
                    ? preferences.getBytes("options", &stored, sizeof(stored)) : 0;
  preferences.end();
  if (received != sizeof(stored) || stored.hour > 23 || stored.minute > 59 || stored.weekdays > ALARM_EVERY_DAY ||
      stored.tone >= sizeof(alarmFrequencies) / sizeof(alarmFrequencies[0]) || stored.snoozeMinutes < 1 || stored.snoozeMinutes > 30) return;
  alarmSetting = { stored.enabled != 0, stored.hour, stored.minute, stored.weekdays };
  alarmTone = stored.tone;
  alarmSnoozeMinutes = stored.snoozeMinutes;
}

bool saveAlarmSettings() {
  Preferences preferences;
  if (!preferences.begin("dg_alarm", false)) return false;
  StoredAlarmOptions stored = { alarmSetting.hour, alarmSetting.minute, alarmSetting.weekdayMask,
                                (uint8_t)alarmSetting.enabled, alarmTone, alarmSnoozeMinutes };
  bool saved = preferences.putBytes("options", &stored, sizeof(stored)) == sizeof(stored);
  preferences.end();
  return saved;
}

enum AlarmField : uint8_t { ALARM_HOUR, ALARM_MINUTE, ALARM_DAYS, ALARM_TONE, ALARM_SNOOZE, ALARM_FIELD_COUNT };

void drawAlarmScreen(int field) {
  clearScreen();
  drawBackgroundGrid(STATUS_BAR_HEIGHT, CONTENT_BOTTOM);
  drawStatusBar("ALARM");

  char digits[8];
  if (use24HourClock) snprintf(digits, sizeof(digits), "%02u:%02u", alarmSetting.hour, alarmSetting.minute);
  else snprintf(digits, sizeof(digits), "%d:%02u", displayHour(alarmSetting.hour), alarmSetting.minute);
  drawBigNumber(digits, SCREEN_WIDTH / 2, 43, SCREEN_WIDTH - 16, 46, alarmSetting.enabled ? theme.bright : theme.dim, middle_center, true);
  if (!use24HourClock) {   // morning or evening: worth knowing before going to bed
    const int digitsRight = SCREEN_WIDTH / 2 + screenCanvas.textWidth(digits) / 2;
    screenCanvas.setFont(FONT_BODY);
    screenCanvas.setTextDatum(middle_left);
    screenCanvas.setTextColor(alarmSetting.enabled ? theme.accent : theme.dim);
    screenCanvas.drawString(alarmSetting.hour < 12 ? "AM" : "PM", digitsRight + 8, 47);
  }

  // Sleek ON/OFF pill badge top-right
  screenCanvas.fillRoundRect(SCREEN_WIDTH - 36, 20, 30, 12, 6, alarmSetting.enabled ? theme.good : theme.dark);
  if (!alarmSetting.enabled) screenCanvas.drawRoundRect(SCREEN_WIDTH - 36, 20, 30, 12, 6, theme.dim);
  screenCanvas.setFont(FONT_SMALL);
  screenCanvas.setTextDatum(middle_center);
  screenCanvas.setTextColor(alarmSetting.enabled ? SLOT_BLACK : theme.dim);
  screenCanvas.drawString(alarmSetting.enabled ? "ON" : "OFF", SCREEN_WIDTH - 21, 27);

  // Visual 7-day toggle pill strip (Mon..Sun matches 1-7 keys; Sun is bit 0)
  static const char dayLetters[7] = { 'M', 'T', 'W', 'T', 'F', 'S', 'S' };
  static const uint8_t dayBits[7] = { 1 << 1, 1 << 2, 1 << 3, 1 << 4, 1 << 5, 1 << 6, 1 << 0 };
  int pillW = 24, pillGap = 4, stripX = (SCREEN_WIDTH - (7 * pillW + 6 * pillGap)) / 2, stripY = 70;
  for (int d = 0; d < 7; ++d) {
    bool active = (alarmSetting.weekdayMask & dayBits[d]) != 0;
    int px = stripX + d * (pillW + pillGap);
    uint16_t fill = active ? (field == ALARM_DAYS ? theme.bright : theme.accent) : theme.dark;
    screenCanvas.fillRoundRect(px, stripY, pillW, 13, 3, fill);
    if (!active) screenCanvas.drawRoundRect(px, stripY, pillW, 13, 3, field == ALARM_DAYS ? theme.bright : theme.dim);
    char ch[2] = { dayLetters[d], 0 };
    screenCanvas.setTextColor(active ? SLOT_BLACK : theme.dim);
    screenCanvas.drawString(ch, px + pillW / 2, stripY + 7);
  }

  const char* fieldNames[] = { "Hour", "Minute", "Days", "Sound", "Snooze" };
  const char* toneNames[] = { "Marimba", "Classic", "Gentle" };   // chime.h motifs
  char sound[42], nextRing[32];
  snprintf(sound, sizeof(sound), "%s  |  Snooze %u min", toneNames[alarmTone], alarmSnoozeMinutes);

  struct tm localTime;
  bool clockKnown = readLocalTime(localTime);
  if (!clockKnown) snprintf(nextRing, sizeof(nextRing), "Clock not set");
  else if (!alarmSetting.enabled) snprintf(nextRing, sizeof(nextRing), "Alarm is off");
  else {
    int minutes = minutesUntilAlarm(alarmSetting, localTime.tm_wday, localTime.tm_hour, localTime.tm_min);
    if (!minutes) snprintf(nextRing, sizeof(nextRing), "Rings this minute");
    else if (minutes < 60) snprintf(nextRing, sizeof(nextRing), "Rings in %d min", minutes);
    else snprintf(nextRing, sizeof(nextRing), "Rings in %d h %d min", minutes / 60, minutes % 60);
  }

  char fieldText[24];
  snprintf(fieldText, sizeof(fieldText), "< %s >", fieldNames[field]);
  int fpW = (int)screenCanvas.textWidth(fieldText) + 12;
  screenCanvas.fillRoundRect((SCREEN_WIDTH - fpW) / 2, 87, fpW, 13, 3, theme.dark);
  screenCanvas.drawRoundRect((SCREEN_WIDTH - fpW) / 2, 87, fpW, 13, 3, theme.accent);
  screenCanvas.setTextColor(theme.accent);
  screenCanvas.drawString(fieldText, SCREEN_WIDTH / 2, 94);

  screenCanvas.setTextColor(field == ALARM_TONE || field == ALARM_SNOOZE ? theme.bright : theme.info);
  screenCanvas.drawString(sound, SCREEN_WIDTH / 2, 107);
  screenCanvas.setTextColor(clockKnown ? (alarmSetting.enabled ? theme.good : theme.dim) : theme.alert);
  screenCanvas.drawString(nextRing, SCREEN_WIDTH / 2, 118);
  drawHintBarPages(",/ field  ;. change  OK on/off", field == ALARM_DAYS ? "1-7 toggle Mon-Sun  DEL save" : "Z sleep till alarm  DEL save");
}

// Save the clock and timers, then deep-sleep. sleepSeconds is how long until the unit wakes itself (0 = only the G0 button wakes it).
// The G0 button or the timer wakes it (a full restart: the normal boot restores the clock and the timers, joins Wi-Fi to check the
// time, and an alarm or timer rings as usual). Also used by the G0 hold and the idle sleep (deep_sleep.h).
void goToBedsideSleep(uint32_t sleepSeconds) {
  logf(LEVEL_INFO, "ALARM", "bedside deep sleep for %lu s", (unsigned long)sleepSeconds);
  flushLogToSd();
  stopAudioEngine();
  if (M5Cardputer.Speaker.isRunning()) M5Cardputer.Speaker.end();
  saveDeckOSBeforeRestart();   // the clock, a running countdown, the Pomodoro phase, snoozed alerts: they carry on across the sleep
  bedsideSleepMagic = BEDSIDE_SLEEP_MAGIC;
  M5Cardputer.Display.setBrightness(0);
  M5Cardputer.Display.sleep();
  if (sleepSeconds) esp_sleep_enable_timer_wakeup((uint64_t)sleepSeconds * 1000000ULL * 1000 / BEDSIDE_RTC_REAL_PER_1000);   // the timer runs a little fast: ask for more of it
  rtc_gpio_pullup_en(GPIO_NUM_0);      // G0 reads high until pressed, also while the rest is asleep
  rtc_gpio_pulldown_dis(GPIO_NUM_0);
  esp_sleep_enable_ext0_wakeup(GPIO_NUM_0, 0);   // the G0 button
  // G0 still held (it was the sleep button) would wake the unit again at once: wait for the finger to come off.
  uint32_t waitStartMs = millis();
  while (digitalRead(0) == LOW && millis() - waitStartMs < 5000) delay(10);
  delay(60);
  esp_deep_sleep_start();
}

void showTimedMessage(const char* title, const char* text, uint32_t showMs) {
  clearScreen();
  drawStatusBar("ALARM");
  drawMessagePanel(title, text, "", true);
  presentFrame();
  delay(showMs);
}

bool timersRunningNow() { return countdownRunning || pomodoroTimer.phase() != POMODORO_IDLE; }

void offerBedsideSleep() {
  struct tm localTime;
  if (!readLocalTime(localTime)) { showTimedMessage("SLEEP", "Set the clock first", 1500); return; }
  if (!alarmSetting.enabled) { showTimedMessage("SLEEP", "Turn the alarm on first", 1500); return; }
  uint32_t sleepSeconds = bedsideSleepSeconds(minutesUntilAlarm(alarmSetting, localTime.tm_wday, localTime.tm_hour, localTime.tm_min), localTime.tm_sec);
  if (!sleepSeconds) { showTimedMessage("SLEEP", "Alarm is too close", 1500); return; }
  if (timersRunningNow()) { showTimedMessage("SLEEP", "Timers would stop", 1500); return; }
  char question[56];
  snprintf(question, sizeof(question), "Sleep %lu h %lu min? G0 wakes", (unsigned long)(sleepSeconds / 3600), (unsigned long)((sleepSeconds / 60) % 60));
  if (askYesNo("BEDSIDE SLEEP", question, false)) goToBedsideSleep(sleepSeconds);
}

void runAlarmApp() {
  int field = ALARM_HOUR;
  bool changed = false;
  for (;;) {
    M5Cardputer.update();
    serviceNetwork();
    KeyPress key = readNavigationKey();
    if (key.back) break;
    if (key.typedCharacter == 'z' || key.typedCharacter == 'Z') {
      if (changed && saveAlarmSettings()) changed = false;
      offerBedsideSleep();
    }
    if (key.enter) {
      alarmSetting.enabled = !alarmSetting.enabled;
      if (!alarmSetting.enabled) {
        pendingBackgroundAlerts &= ~BACKGROUND_ALARM;
        snoozedBackgroundAlerts &= ~BACKGROUND_ALARM;
      }
      changed = true;
    }
    if (key.left || key.right || key.tab) field = (field + ALARM_FIELD_COUNT + (key.left ? -1 : 1)) % ALARM_FIELD_COUNT;
    if (key.up || key.down) {
      int step = key.up ? 1 : -1;
      switch (field) {
        case ALARM_HOUR: alarmSetting.hour = (alarmSetting.hour + 24 + step) % 24; break;
        case ALARM_MINUTE: alarmSetting.minute = (alarmSetting.minute + 60 + step) % 60; break;
        case ALARM_DAYS: {
          const uint8_t presets[] = { ALARM_EVERY_DAY, ALARM_WEEKDAYS, ALARM_WEEKENDS };
          int current = alarmSetting.weekdayMask == ALARM_WEEKDAYS ? 1 : alarmSetting.weekdayMask == ALARM_WEEKENDS ? 2 : 0;
          alarmSetting.weekdayMask = presets[(current + 3 + step) % 3];
          break;
        }
        case ALARM_TONE: alarmTone = (alarmTone + 3 + step) % 3; break;
        case ALARM_SNOOZE: alarmSnoozeMinutes = constrain(alarmSnoozeMinutes + step, 1, 30); break;
      }
      changed = true;
    }
    if (field == ALARM_DAYS && key.typedCharacter >= '1' && key.typedCharacter <= '7') {
      uint8_t weekdays = alarmSetting.weekdayMask ? alarmSetting.weekdayMask : ALARM_EVERY_DAY;
      uint8_t toggled = weekdays ^ (1 << ((key.typedCharacter - '0') % 7));
      if (toggled) { alarmSetting.weekdayMask = toggled; changed = true; }
    }
    drawAlarmScreen(field);
    presentFrame();
    waitForNextFrame();
  }
  if (changed && !saveAlarmSettings()) {
    clearScreen();
    drawStatusBar("ALARM");
    drawMessagePanel("SAVE FAILED", "Couldn't save the alarm", "", true);
    presentFrame();
    delay(1200);
  }
}
