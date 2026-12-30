// =====================================================================
//  Deep sleep planning: when should the unit wake itself, and when has it been idle long enough to sleep?
//  Plain C++ so ralph/tests can build it. The device side is deep_sleep.h.
//
//  Things that need the unit awake at a certain time (an alarm, a countdown timer, a Pomodoro phase end, a snoozed alert)
//  are each given as "this many seconds away". The unit wakes a little BEFORE the earliest of them: a wake is a full restart
//  (about 5 seconds), the sleep timer isn't exact, and an alarm also wants a moment to check the time over Wi-Fi.
// =====================================================================
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <stddef.h>

// What AUTO SLEEP can be set to, in minutes of nobody touching the keys. 0 = off.
static const uint16_t AUTO_SLEEP_CHOICES_MINUTES[] = { 0, 10, 20, 30, 60, 120 };
static const int AUTO_SLEEP_CHOICE_COUNT = sizeof(AUTO_SLEEP_CHOICES_MINUTES) / sizeof(AUTO_SLEEP_CHOICES_MINUTES[0]);
static const uint16_t AUTO_SLEEP_DEFAULT_MINUTES = 20;   

// The choice that follows (direction +1) or precedes (-1) the current one, wrapping around. A saved value that isn't one of
// the choices snaps to the nearest choice first, then steps.
inline uint16_t stepAutoSleepChoice(uint16_t currentMinutes, int direction) {
  int closest = 0;
  for (int choice = 1; choice < AUTO_SLEEP_CHOICE_COUNT; ++choice) {
    int64_t gapHere = (int64_t)AUTO_SLEEP_CHOICES_MINUTES[choice] - currentMinutes, gapBest = (int64_t)AUTO_SLEEP_CHOICES_MINUTES[closest] - currentMinutes;
    if (gapHere < 0) gapHere = -gapHere;
    if (gapBest < 0) gapBest = -gapBest;
    if (gapHere < gapBest) closest = choice;
  }
  return AUTO_SLEEP_CHOICES_MINUTES[(closest + AUTO_SLEEP_CHOICE_COUNT + (direction < 0 ? -1 : 1)) % AUTO_SLEEP_CHOICE_COUNT];
}

// True when nobody has touched a key for the chosen time. Unsigned arithmetic: the caller passes millis() differences.
inline bool autoSleepIsDue(uint32_t idleMilliseconds, uint16_t autoSleepMinutes) {
  return autoSleepMinutes != 0 && idleMilliseconds >= (uint32_t)autoSleepMinutes * 60000UL;
}

// How long to sleep for something that happens `secondsAway` from now. Returns at least 1.
// An alarm wakes 3 minutes + 2 % early (the same margin as the Alarm app's bedside sleep: the clock is checked over Wi-Fi after
// waking). Anything else wakes 10 seconds + 1 % early (the restart takes about 5 seconds). Never more than half the time away,
// so something only a minute off still gets a sleep rather than none.
inline uint32_t sleepSecondsBefore(uint32_t secondsAway, bool isAlarm) {
  uint32_t margin = isAlarm ? 180 + secondsAway / 50 : 10 + secondsAway / 100;
  if (margin > secondsAway / 2) margin = secondsAway / 2;
  uint32_t sleepSeconds = secondsAway - margin;
  return sleepSeconds ? sleepSeconds : 1;
}

// Collects what needs the unit awake, then says how long to sleep. Eight is more than DeckOS has (countdown, Pomodoro, alarm,
// four snoozes); an extra one is ignored rather than overrunning.
struct WakeSchedule {
  static const int CAPACITY = 8;
  uint32_t sleepSeconds[CAPACITY];
  int count = 0;

  void add(uint32_t secondsAway, bool isAlarm) {
    if (count < CAPACITY) sleepSeconds[count++] = sleepSecondsBefore(secondsAway, isAlarm);
  }
  bool anythingScheduled() const { return count > 0; }
  // 0 = nothing scheduled: sleep until the G0 button.
  uint32_t secondsUntilWake() const {
    uint32_t earliest = 0;
    for (int index = 0; index < count; ++index) if (earliest == 0 || sleepSeconds[index] < earliest) earliest = sleepSeconds[index];
    return earliest;
  }
};

// "2 d 3 h", "1 h 20 min", "45 min" or "30 s": how long the sleep will be, for the screen.
inline void describeSleepLength(uint32_t seconds, char* text, size_t capacity) {
  if (!text || !capacity) return;
  if (seconds >= 86400) snprintf(text, capacity, "%lu d %lu h", (unsigned long)(seconds / 86400), (unsigned long)((seconds % 86400) / 3600));
  else if (seconds >= 3600) snprintf(text, capacity, "%lu h %lu min", (unsigned long)(seconds / 3600), (unsigned long)((seconds % 3600) / 60));
  else if (seconds >= 60) snprintf(text, capacity, "%lu min", (unsigned long)(seconds / 60));
  else snprintf(text, capacity, "%lu s", (unsigned long)seconds);
}

// Hold G0 to sleep : after SHOW_MS a padlock appears and a circle inflates around it; once HOLD_MS has passed the
// lock snaps shut and the unit sleeps. Letting go earlier cancels it.
static const uint32_t SLEEP_BUTTON_SHOW_MS = 150;    // G0 held this long: the circle appears
static const uint32_t SLEEP_BUTTON_HOLD_MS = 2000;   // held this long: the lock closes and the unit sleeps

// How far the circle has inflated, 0-1000, for G0 held heldMs. Not linear: an ease-in-out curve (smoothstep). It starts slowly,
// speeds up through the middle and settles at the end, so the last stretch feels like a gentle landing.
inline int sleepHoldInflationPermille(uint32_t heldMs) {
  if (heldMs <= SLEEP_BUTTON_SHOW_MS) return 0;
  if (heldMs >= SLEEP_BUTTON_HOLD_MS) return 1000;
  int64_t linearPermille = (int64_t)(heldMs - SLEEP_BUTTON_SHOW_MS) * 1000 / (SLEEP_BUTTON_HOLD_MS - SLEEP_BUTTON_SHOW_MS);
  return (int)(linearPermille * linearPermille * (3000 - 2 * linearPermille) / 1000000);
}
