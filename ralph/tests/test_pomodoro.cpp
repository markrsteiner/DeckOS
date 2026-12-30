// REQUIRES: pomodoro.h
// The pomodoro timer's logic. It runs in the background (the app's screen doesn't have to be open), so it only
// depends on millis() values handed to it, and copes with being checked late.
//
// DeckOS/pomodoro.h (plain C++):
//   enum PomodoroPhase : uint8_t { POMODORO_IDLE, POMODORO_WORK, POMODORO_SHORT_BREAK, POMODORO_LONG_BREAK };
//   struct PomodoroSettings { uint16_t workMinutes = 25, shortBreakMinutes = 5, longBreakMinutes = 15; uint8_t workRoundsBeforeLongBreak = 4; };
//   class PomodoroTimer {
//   public:
//     void configure(const PomodoroSettings& settings);   // takes effect from the next phase (or now, if idle)
//     void start(uint32_t nowMs);                           // work round 1 begins now
//     void stop();                                          // back to idle, round count reset
//     void pause(uint32_t nowMs);  void resume(uint32_t nowMs);  bool isPaused() const;
//     // Call often. Returns true when the phase changed since the last call (that's when the chime plays).
//     // If it's called late, it steps through every phase that ended meanwhile, keeping the schedule.
//     bool update(uint32_t nowMs);
//     PomodoroPhase phase() const;
//     uint32_t remainingMs(uint32_t nowMs) const;           // 0 when idle
//     int completedWorkRounds() const;
//   };
// After a work round: a long break every workRoundsBeforeLongBreak rounds, otherwise a short break.
// After any break: the next work round. millis() wraps after 49 days; differences must be unsigned.
#include "test_support.h"
#include "pomodoro.h"

static const uint32_t MINUTE = 60000;

int main() {
  PomodoroTimer pomodoro;
  PomodoroSettings settings;   // 25 / 5 / 15, long break every 4
  pomodoro.configure(settings);
  CHECK_EQUAL_INT(pomodoro.phase(), POMODORO_IDLE, "starts idle");
  CHECK_EQUAL_INT(pomodoro.remainingMs(0), 0, "idle has no time left");

  uint32_t start = 1000;
  pomodoro.start(start);
  CHECK_EQUAL_INT(pomodoro.phase(), POMODORO_WORK, "work after start");
  CHECK_EQUAL_INT(pomodoro.remainingMs(start + 10 * MINUTE), 15 * MINUTE, "15 min left after 10");
  CHECK(!pomodoro.update(start + 24 * MINUTE), "no change during work");
  CHECK(pomodoro.update(start + 25 * MINUTE), "change at 25 min");
  CHECK_EQUAL_INT(pomodoro.phase(), POMODORO_SHORT_BREAK, "short break");
  CHECK_EQUAL_INT(pomodoro.completedWorkRounds(), 1, "one round done");
  CHECK(!pomodoro.update(start + 25 * MINUTE + 1), "change reported once");
  CHECK(pomodoro.update(start + 30 * MINUTE), "back to work at 30");
  CHECK_EQUAL_INT(pomodoro.phase(), POMODORO_WORK, "work round 2");

  // rounds 2-4: the 4th work round ends in a long break
  uint32_t now = start + 30 * MINUTE;
  for (int round = 2; round <= 4; ++round) {
    now += 25 * MINUTE; pomodoro.update(now);
    if (round < 4) { CHECK_EQUAL_INT(pomodoro.phase(), POMODORO_SHORT_BREAK, "short break after rounds 2-3"); now += 5 * MINUTE; pomodoro.update(now); }
  }
  CHECK_EQUAL_INT(pomodoro.phase(), POMODORO_LONG_BREAK, "long break after round 4");
  CHECK_EQUAL_INT(pomodoro.completedWorkRounds(), 4, "four rounds done");
  CHECK_EQUAL_INT(pomodoro.remainingMs(now), 15 * MINUTE, "15 min long break");

  // checked late: 56 minutes pass in one go -> work (0-25), short break (25-30), work (30-55) all end -> second short break
  PomodoroTimer late; late.configure(settings); late.start(0);
  CHECK(late.update(25 * MINUTE + 5 * MINUTE + 25 * MINUTE + 60000), "late check reports a change");
  CHECK_EQUAL_INT(late.phase(), POMODORO_SHORT_BREAK, "late: stepped through to the second short break");
  CHECK_EQUAL_INT(late.completedWorkRounds(), 2, "late: two rounds counted");
  CHECK_EQUAL_INT(late.remainingMs(25 * MINUTE + 5 * MINUTE + 25 * MINUTE + 60000), 4 * MINUTE, "late: schedule kept");

  // pause / resume
  PomodoroTimer paused; paused.configure(settings); paused.start(0);
  paused.pause(10 * MINUTE);
  CHECK(paused.isPaused(), "paused");
  CHECK(!paused.update(50 * MINUTE), "no change while paused");
  CHECK_EQUAL_INT(paused.remainingMs(50 * MINUTE), 15 * MINUTE, "time frozen while paused");
  paused.resume(50 * MINUTE);
  CHECK_EQUAL_INT(paused.remainingMs(55 * MINUTE), 10 * MINUTE, "counts again after resume");

  // custom settings, and millis() wrapping
  PomodoroSettings custom; custom.workMinutes = 50; custom.shortBreakMinutes = 10; custom.longBreakMinutes = 30; custom.workRoundsBeforeLongBreak = 2;
  PomodoroTimer wrap; wrap.configure(custom);
  uint32_t nearWrap = 0xFFFFFFFFu - 10 * MINUTE;
  wrap.start(nearWrap);
  CHECK_EQUAL_INT(wrap.remainingMs(nearWrap + 20 * MINUTE), 30 * MINUTE, "remaining across the millis() wrap");
  CHECK(wrap.update(nearWrap + 50 * MINUTE), "phase change across the wrap");
  CHECK_EQUAL_INT(wrap.phase(), POMODORO_SHORT_BREAK, "custom short break");

  pomodoro.stop();
  CHECK_EQUAL_INT(pomodoro.phase(), POMODORO_IDLE, "stop -> idle");
  CHECK_EQUAL_INT(pomodoro.completedWorkRounds(), 0, "stop resets rounds");

  return finishTests("Pomodoro");
}
