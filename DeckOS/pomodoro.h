// =====================================================================
//  Pomodoro timer logic. Runs in the background (serviceBackgroundTasks),
//  so it only uses millis() values handed to it and copes with being checked
//  late: it steps through every phase that ended meanwhile, keeping the
//  schedule. Unsigned differences, so millis() wrapping after 49 days is fine.
//  Plain C++ so ralph/tests can build it.
// =====================================================================
#pragma once
#include <stdint.h>

enum PomodoroPhase : uint8_t { POMODORO_IDLE, POMODORO_WORK, POMODORO_SHORT_BREAK, POMODORO_LONG_BREAK };

struct PomodoroSettings {
  uint16_t workMinutes = 25, shortBreakMinutes = 5, longBreakMinutes = 15;
  uint8_t workRoundsBeforeLongBreak = 4;
};

class PomodoroTimer {
public:
  // Takes effect from the next phase (or right away when idle).
  void configure(const PomodoroSettings& settings) { pomodoroSettings = settings; }

  void start(uint32_t nowMs) {
    currentPhase = POMODORO_WORK;
    completedRounds = 0;
    paused = false;
    phaseStartMs = nowMs;
    phaseLengthMs = lengthOf(POMODORO_WORK);
  }

  void stop() { currentPhase = POMODORO_IDLE; completedRounds = 0; paused = false; }

  void pause(uint32_t nowMs) { if (currentPhase != POMODORO_IDLE && !paused) { paused = true; pausedAtMs = nowMs; } }
  void resume(uint32_t nowMs) { if (paused) { phaseStartMs += nowMs - pausedAtMs; paused = false; } }
  bool isPaused() const { return paused; }

  // True when the phase changed since the last call (the moment for the chime).
  bool update(uint32_t nowMs) {
    if (currentPhase == POMODORO_IDLE || paused) return false;
    bool phaseChanged = false;
    while (nowMs - phaseStartMs >= phaseLengthMs) {
      phaseStartMs += phaseLengthMs;
      if (currentPhase == POMODORO_WORK) {
        completedRounds++;
        int roundsPerSet = pomodoroSettings.workRoundsBeforeLongBreak ? pomodoroSettings.workRoundsBeforeLongBreak : 1;
        currentPhase = completedRounds % roundsPerSet == 0 ? POMODORO_LONG_BREAK : POMODORO_SHORT_BREAK;
      } else {
        currentPhase = POMODORO_WORK;
      }
      phaseLengthMs = lengthOf(currentPhase);
      phaseChanged = true;
    }
    return phaseChanged;
  }

  PomodoroPhase phase() const { return currentPhase; }

  uint32_t remainingMs(uint32_t nowMs) const {
    if (currentPhase == POMODORO_IDLE) return 0;
    uint32_t elapsed = (paused ? pausedAtMs : nowMs) - phaseStartMs;
    return elapsed >= phaseLengthMs ? 0 : phaseLengthMs - elapsed;
  }

  int completedWorkRounds() const { return completedRounds; }
  uint32_t phaseLength() const { return phaseLengthMs; }   // for the progress ring

  // Keep the running phase on its original schedule when millis() restarts.
  void rebaseAfterRestart(uint32_t millisAtSave, uint32_t millisNow, uint32_t elapsedDuringRestart) {
    if (currentPhase == POMODORO_IDLE) return;
    uint32_t elapsedInPhase = (paused ? pausedAtMs : millisAtSave) - phaseStartMs;
    phaseStartMs = millisNow - elapsedInPhase - (paused ? 0 : elapsedDuringRestart);
    if (paused) pausedAtMs = millisNow;
  }

private:
  uint32_t lengthOf(PomodoroPhase phase) const {
    uint32_t minutes = phase == POMODORO_WORK ? pomodoroSettings.workMinutes
                     : phase == POMODORO_SHORT_BREAK ? pomodoroSettings.shortBreakMinutes : pomodoroSettings.longBreakMinutes;
    if (minutes == 0) minutes = 1;   // a 0-minute phase would loop forever
    return minutes * 60000UL;
  }

  PomodoroSettings pomodoroSettings;
  PomodoroPhase currentPhase = POMODORO_IDLE;
  int completedRounds = 0;
  bool paused = false;
  uint32_t phaseStartMs = 0, phaseLengthMs = 0, pausedAtMs = 0;
};
