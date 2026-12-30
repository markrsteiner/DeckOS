// =====================================================================
//  Alarm clock: "is it time?" and "how long until?". The ringing itself runs
//  in serviceBackgroundTasks() on every screen and in pager mode.
//  Plain C++ so ralph/tests can build it.
// =====================================================================
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>

struct AlarmSetting {
  bool enabled = false;
  uint8_t hour = 7, minute = 0;      // 24-hour
  uint8_t weekdayMask = 0;           // bit 0 = Sunday ... bit 6 = Saturday; 0 = every day
};

static const uint8_t ALARM_WEEKDAYS = 0b0111110, ALARM_WEEKENDS = 0b1000001, ALARM_EVERY_DAY = 0b1111111;

inline bool alarmRingsOnWeekday(const AlarmSetting& alarm, int weekday) {
  return alarm.weekdayMask == 0 || (alarm.weekdayMask >> (weekday % 7)) & 1;
}

inline bool alarmMatches(const AlarmSetting& alarm, int weekday, int hour, int minute) {
  return alarm.enabled && alarm.hour == hour && alarm.minute == minute && alarmRingsOnWeekday(alarm, weekday);
}

// Minutes until it next rings (0 = this minute), or -1 if it's off.
inline int minutesUntilAlarm(const AlarmSetting& alarm, int weekday, int hour, int minute) {
  if (!alarm.enabled) return -1;
  int nowMinuteOfDay = hour * 60 + minute, alarmMinuteOfDay = alarm.hour * 60 + alarm.minute;
  for (int dayOffset = 0; dayOffset <= 7; ++dayOffset) {
    int minutesAway = dayOffset * 1440 + alarmMinuteOfDay - nowMinuteOfDay;
    if (minutesAway >= 0 && alarmRingsOnWeekday(alarm, (weekday + dayOffset) % 7)) return minutesAway;
  }
  return -1;
}

// How long the bedside deep sleep lasts. It wakes early on purpose: the sleep clock isn't exact (the wake checks the
// time over Wi-Fi), so the margin is 3 minutes plus 2 % of the sleep. Returns 0 when the alarm is too close to be worth it.
inline uint32_t bedsideSleepSeconds(int minutes_until_alarm, int seconds_into_minute) {
  if (minutes_until_alarm < 0) return 0;
  int64_t seconds_until_alarm = (int64_t)minutes_until_alarm * 60 - seconds_into_minute;
  int64_t margin_seconds = 180 + seconds_until_alarm / 50;
  int64_t sleep_seconds = seconds_until_alarm - margin_seconds;
  return sleep_seconds >= 300 ? (uint32_t)sleep_seconds : 0;   // under 5 minutes of sleep isn't worth a reboot
}

// "Mon-Fri", "Sat-Sun", "Every day", or a list in week order starting Monday, e.g. "Mon Wed Fri".
inline void describeAlarmDays(uint8_t weekdayMask, char* text, size_t capacity) {
  if (!text || !capacity) return;
  uint8_t mask = weekdayMask & ALARM_EVERY_DAY;
  if (mask == 0 || mask == ALARM_EVERY_DAY) { snprintf(text, capacity, "Every day"); return; }
  if (mask == ALARM_WEEKDAYS) { snprintf(text, capacity, "Mon-Fri"); return; }
  if (mask == ALARM_WEEKENDS) { snprintf(text, capacity, "Sat-Sun"); return; }
  static const char* const dayNames[7] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };
  static const int mondayFirst[7] = { 1, 2, 3, 4, 5, 6, 0 };
  text[0] = 0;
  size_t used = 0;
  for (int position = 0; position < 7; ++position) {
    int day = mondayFirst[position];
    if (!((mask >> day) & 1)) continue;
    int written = snprintf(text + used, capacity - used, "%s%s", used ? " " : "", dayNames[day]);
    if (written < 0 || used + (size_t)written >= capacity) break;
    used += (size_t)written;
  }
}
