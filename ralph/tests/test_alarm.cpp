// REQUIRES: alarm_schedule.h
// When the alarm clock rings. The ringing runs in the background on every screen (and in pager mode); this is
// only the "is it time?" part.
//
// DeckOS/alarm_schedule.h (plain C++):
//   struct AlarmSetting {
//     bool enabled = false;
//     uint8_t hour = 7, minute = 0;      // 24-hour
//     uint8_t weekdayMask = 0;           // bit 0 = Sunday ... bit 6 = Saturday; 0 = every day
//   };
//   static const uint8_t ALARM_WEEKDAYS = 0b0111110, ALARM_WEEKENDS = 0b1000001;
//   bool alarmMatches(const AlarmSetting& alarm, int weekday, int hour, int minute);   // weekday 0 = Sunday
//   // Minutes from now (weekday/hour/minute) until it next rings; 0 if it's this very minute; -1 if it's off.
//   int minutesUntilAlarm(const AlarmSetting& alarm, int weekday, int hour, int minute);
//   // "Mon-Fri", "Sat-Sun", "Every day", or a list like "Mon Wed Fri" (for the screen).
//   void describeAlarmDays(uint8_t weekdayMask, char* text, size_t capacity);
#include "test_support.h"
#include "alarm_schedule.h"

int main() {
  AlarmSetting weekdayAlarm; weekdayAlarm.enabled = true; weekdayAlarm.hour = 6; weekdayAlarm.minute = 45; weekdayAlarm.weekdayMask = ALARM_WEEKDAYS;
  CHECK(alarmMatches(weekdayAlarm, 1, 6, 45), "Monday 6:45 rings");
  CHECK(!alarmMatches(weekdayAlarm, 0, 6, 45), "Sunday 6:45 doesn't");
  CHECK(!alarmMatches(weekdayAlarm, 1, 6, 46), "6:46 doesn't");
  AlarmSetting off = weekdayAlarm; off.enabled = false;
  CHECK(!alarmMatches(off, 1, 6, 45), "off never rings");
  CHECK_EQUAL_INT(minutesUntilAlarm(off, 1, 6, 0), -1, "off: -1");

  CHECK_EQUAL_INT(minutesUntilAlarm(weekdayAlarm, 1, 6, 45), 0, "this minute");
  CHECK_EQUAL_INT(minutesUntilAlarm(weekdayAlarm, 1, 6, 0), 45, "45 min to go");
  CHECK_EQUAL_INT(minutesUntilAlarm(weekdayAlarm, 1, 22, 0), 8 * 60 + 45, "Monday night -> Tuesday morning");
  CHECK_EQUAL_INT(minutesUntilAlarm(weekdayAlarm, 5, 7, 0), 2 * 24 * 60 + 23 * 60 + 45, "Friday after the alarm -> Monday");
  CHECK_EQUAL_INT(minutesUntilAlarm(weekdayAlarm, 6, 12, 0), 24 * 60 + 18 * 60 + 45, "Saturday noon -> Monday");

  AlarmSetting daily; daily.enabled = true; daily.hour = 0; daily.minute = 0; daily.weekdayMask = 0;
  CHECK(alarmMatches(daily, 3, 0, 0) && alarmMatches(daily, 6, 0, 0), "every day at midnight");
  CHECK_EQUAL_INT(minutesUntilAlarm(daily, 3, 23, 59), 1, "one minute to midnight");

  char text[40];
  describeAlarmDays(ALARM_WEEKDAYS, text, sizeof(text));  CHECK_EQUAL_TEXT(text, "Mon-Fri", "weekdays");
  describeAlarmDays(ALARM_WEEKENDS, text, sizeof(text));  CHECK_EQUAL_TEXT(text, "Sat-Sun", "weekends");
  describeAlarmDays(0, text, sizeof(text));                CHECK_EQUAL_TEXT(text, "Every day", "every day (0)");
  describeAlarmDays(0b1111111, text, sizeof(text));        CHECK_EQUAL_TEXT(text, "Every day", "every day (all bits)");
  describeAlarmDays(0b0101010, text, sizeof(text));        CHECK_EQUAL_TEXT(text, "Mon Wed Fri", "a list");

  // bedside deep sleep
  CHECK(bedsideSleepSeconds(-1, 0) == 0, "alarm off: no sleep");
  CHECK(bedsideSleepSeconds(5, 0) == 0, "a 5 minute wait is too short to sleep through");
  CHECK(bedsideSleepSeconds(8 * 60, 0) == 8 * 3600 - (180 + 8 * 3600 / 50), "8 hours: wake 3 min + 2% early");
  CHECK(bedsideSleepSeconds(8 * 60, 45) == (8 * 3600 - 45) - (180 + (8 * 3600 - 45) / 50), "the seconds already into this minute count");
  CHECK(bedsideSleepSeconds(20, 0) == 1200 - (180 + 24), "20 minutes");
  CHECK(bedsideSleepSeconds(8, 0) == 0 && bedsideSleepSeconds(9, 0) == 540 - 190, "9 minutes is the shortest worthwhile sleep (350 s)");
  for (int minutes = 0; minutes < 3000; minutes += 7)
    for (int seconds = 0; seconds < 60; seconds += 13) {
      uint32_t sleep = bedsideSleepSeconds(minutes, seconds);
      CHECK(sleep == 0 || sleep + 180 < (uint32_t)minutes * 60 - seconds, "it always wakes before the alarm");
    }

  return finishTests("Alarm");
}
