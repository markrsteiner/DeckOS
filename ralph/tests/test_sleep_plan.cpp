// REQUIRES: sleep_plan.h
// Deep sleep planning: when the unit wakes itself, and when idle time is long enough to sleep.
//
// DeckOS/sleep_plan.h (plain C++):
//   AUTO_SLEEP_CHOICES_MINUTES = { 0, 10, 20, 30, 60, 120 }       // 0 = off; the default is 20
//   uint16_t stepAutoSleepChoice(uint16_t currentMinutes, int direction);   // next/previous choice, wrapping
//   bool autoSleepIsDue(uint32_t idleMilliseconds, uint16_t autoSleepMinutes);
//   uint32_t sleepSecondsBefore(uint32_t secondsAway, bool isAlarm);        // sleep length for something secondsAway from now
//   void describeSleepLength(uint32_t seconds, char* text, size_t capacity);   // "1 h 20 min"
//   int sleepHoldInflationPermille(uint32_t heldMs);   // 0-1000, the circle while G0 is held: ease-in-out, shown from 150 ms, full at 2000 ms
//   struct WakeSchedule { void add(uint32_t secondsAway, bool isAlarm); bool anythingScheduled(); uint32_t secondsUntilWake(); }
#include "test_support.h"
#include "sleep_plan.h"

int main() {
  // idle time
  CHECK(!autoSleepIsDue(0, 20), "just touched: not due");
  CHECK(!autoSleepIsDue(19 * 60000UL + 59999UL, 20), "19 min 59.999 s: not due");
  CHECK(autoSleepIsDue(20 * 60000UL, 20), "exactly 20 min: due");
  CHECK(autoSleepIsDue(5UL * 3600 * 1000, 20), "hours idle: due");
  CHECK(!autoSleepIsDue(5UL * 3600 * 1000, 0), "setting off: never due");
  CHECK(autoSleepIsDue(120 * 60000UL, 120), "the longest choice works (no 32-bit overflow)");

  // the setting steps through its choices and wraps
  CHECK_EQUAL_INT(AUTO_SLEEP_DEFAULT_MINUTES, 20, "default is 20 minutes");
  CHECK_EQUAL_INT(stepAutoSleepChoice(20, 1), 30, "20 -> 30");
  CHECK_EQUAL_INT(stepAutoSleepChoice(20, -1), 10, "20 -> 10");
  CHECK_EQUAL_INT(stepAutoSleepChoice(10, -1), 0, "10 -> off");
  CHECK_EQUAL_INT(stepAutoSleepChoice(0, -1), 120, "off wraps back to the longest");
  CHECK_EQUAL_INT(stepAutoSleepChoice(120, 1), 0, "the longest wraps to off");
  CHECK_EQUAL_INT(stepAutoSleepChoice(25, 1), 30, "an odd saved value (25) snaps to 20, steps up to 30");
  CHECK_EQUAL_INT(stepAutoSleepChoice(65535, 1), 0, "a huge saved value snaps to 120, steps up to off");

  // how early to wake
  CHECK_EQUAL_INT(sleepSecondsBefore(3600, false), 3600 - (10 + 36), "a timer an hour away wakes 46 s early");
  CHECK_EQUAL_INT(sleepSecondsBefore(3600, true), 3600 - (180 + 72), "an alarm an hour away wakes 4 min 12 s early");
  CHECK_EQUAL_INT(sleepSecondsBefore(8 * 3600, true), 8 * 3600 - (180 + 576), "an 8-hour sleep to an alarm wakes 12 min 36 s early (the existing bedside margin)");
  CHECK_EQUAL_INT(sleepSecondsBefore(60, false), 60 - 10, "a timer a minute away: 10 s early");
  CHECK_EQUAL_INT(sleepSecondsBefore(60, true), 30, "an alarm a minute away: the margin is capped at half");
  CHECK_EQUAL_INT(sleepSecondsBefore(10, false), 5, "10 s away: half");
  CHECK_EQUAL_INT(sleepSecondsBefore(1, false), 1, "1 s away: still at least 1");
  CHECK_EQUAL_INT(sleepSecondsBefore(0, false), 1, "0 s away: at least 1");
  CHECK_EQUAL_INT(sleepSecondsBefore(60UL * 86400, true), 60UL * 86400 - (180 + 60UL * 86400 / 50), "60 days away fits in 32 bits");

  // several things at once: the earliest wins
  WakeSchedule nothing;
  CHECK(!nothing.anythingScheduled(), "empty: nothing scheduled");
  CHECK_EQUAL_INT(nothing.secondsUntilWake(), 0, "empty: 0 means sleep until G0");

  WakeSchedule busy;
  busy.add(7200, true);      // an alarm in 2 h
  busy.add(1500, false);     // a 25-minute Pomodoro phase
  busy.add(90000, false);    // something a day away
  CHECK(busy.anythingScheduled(), "something scheduled");
  CHECK_EQUAL_INT(busy.secondsUntilWake(), sleepSecondsBefore(1500, false), "the Pomodoro phase end comes first");

  WakeSchedule alarmFirst;
  alarmFirst.add(1500, false);
  alarmFirst.add(1500, true);   // same time, but an alarm needs the longer margin, so it wakes earlier
  CHECK_EQUAL_INT(alarmFirst.secondsUntilWake(), sleepSecondsBefore(1500, true), "at the same moment the alarm's bigger margin wins");

  WakeSchedule overfull;
  for (int index = 0; index < 20; ++index) overfull.add(1000 + index, false);
  CHECK_EQUAL_INT(overfull.count, WakeSchedule::CAPACITY, "extra entries are ignored, not overrun");

  char text[24];
  describeSleepLength(30, text, sizeof(text)); CHECK_EQUAL_TEXT(text, "30 s", "30 seconds");
  describeSleepLength(59, text, sizeof(text)); CHECK_EQUAL_TEXT(text, "59 s", "59 seconds");
  describeSleepLength(60, text, sizeof(text)); CHECK_EQUAL_TEXT(text, "1 min", "one minute");
  describeSleepLength(45 * 60 + 59, text, sizeof(text)); CHECK_EQUAL_TEXT(text, "45 min", "45 minutes, seconds dropped");
  describeSleepLength(3600, text, sizeof(text)); CHECK_EQUAL_TEXT(text, "1 h 0 min", "one hour");
  describeSleepLength(4800, text, sizeof(text)); CHECK_EQUAL_TEXT(text, "1 h 20 min", "1 h 20 min");
  describeSleepLength(2 * 86400 + 3 * 3600 + 59, text, sizeof(text)); CHECK_EQUAL_TEXT(text, "2 d 3 h", "2 days 3 hours");
  describeSleepLength(100, text, 6); CHECK_EQUAL_TEXT(text, "1 min", "fits a small buffer");
  describeSleepLength(86400 * 3, text, 4); CHECK(strlen(text) == 3, "a too-small buffer is cut, not overrun");

  // the hold-to-sleep circle
  CHECK_EQUAL_INT(SLEEP_BUTTON_SHOW_MS, 150, "the circle shows after 150 ms");
  CHECK_EQUAL_INT(SLEEP_BUTTON_HOLD_MS, 2000, "the lock closes after 2 s");
  CHECK_EQUAL_INT(sleepHoldInflationPermille(0), 0, "not held: empty");
  CHECK_EQUAL_INT(sleepHoldInflationPermille(150), 0, "at 150 ms the circle is just appearing");
  CHECK_EQUAL_INT(sleepHoldInflationPermille(2000), 1000, "at 2 s: full");
  CHECK_EQUAL_INT(sleepHoldInflationPermille(60000), 1000, "held far longer: still full, no overflow");
  CHECK_EQUAL_INT(sleepHoldInflationPermille(1075), 500, "halfway through the time: halfway inflated");
  CHECK(sleepHoldInflationPermille(150 + 185) < 50, "the first tenth of the time inflates under 5 percent (slow start)");
  CHECK(sleepHoldInflationPermille(2000 - 185) > 950, "the last tenth inflates the last 5 percent (soft landing)");
  CHECK(sleepHoldInflationPermille(150 + 462) < 250, "a quarter of the time: well under a quarter (not linear)");
  bool inflatesSteadily = true;
  for (uint32_t heldMs = 1; heldMs <= 2400; ++heldMs) if (sleepHoldInflationPermille(heldMs) < sleepHoldInflationPermille(heldMs - 1)) inflatesSteadily = false;
  CHECK(inflatesSteadily, "never shrinks while held");
  return finishTests("sleep_plan");
}
