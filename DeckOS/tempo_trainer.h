// =====================================================================
//  TEMPO TRAINER plan : start at one tempo, change by `stepBpm` every `measuresPerStep` bars until the
//  finish tempo, then stay there. Works going down too (start 140, finish 120). Everything is worked out from the index
//  of the beat, so the timer callback and the screen always agree. Pure C++ for the PC tests.
//  Example: 120 -> 140, +4 every 8 bars of 4: 120 for beats 0-31, 124 for 32-63, ... 140 from beat 160 on.
// =====================================================================
#pragma once
#include <stdint.h>

static const int TRAINER_WARNING_MEASURES = 2;   // the on-screen heads-up before each change

struct TempoTrainerPlan {
  int startBpm = 120, finishBpm = 140, stepBpm = 4, measuresPerStep = 8, beatsPerBar = 4;
};

inline int trainerBeatsPerStep(const TempoTrainerPlan& plan) {
  int bars = plan.measuresPerStep < 1 ? 1 : plan.measuresPerStep, beats = plan.beatsPerBar < 1 ? 1 : plan.beatsPerBar;
  return bars * beats;
}

// How many changes it takes to get from start to finish (the last one may be smaller than stepBpm).
inline int trainerStepCount(const TempoTrainerPlan& plan) {
  int distance = plan.finishBpm - plan.startBpm;
  if (distance < 0) distance = -distance;
  int step = plan.stepBpm < 1 ? 1 : plan.stepBpm;
  return (distance + step - 1) / step;
}

// Which step a beat is in (0 = the start tempo); never past the last step.
inline int trainerStepForBeat(const TempoTrainerPlan& plan, uint32_t beatIndex) {
  uint32_t step = beatIndex / (uint32_t)trainerBeatsPerStep(plan);
  int last = trainerStepCount(plan);
  return step > (uint32_t)last ? last : (int)step;
}

inline int trainerTempoForStep(const TempoTrainerPlan& plan, int step) {
  int step_size = plan.stepBpm < 1 ? 1 : plan.stepBpm;
  if (plan.finishBpm >= plan.startBpm) {
    int tempo = plan.startBpm + step * step_size;
    return tempo > plan.finishBpm ? plan.finishBpm : tempo;
  }
  int tempo = plan.startBpm - step * step_size;
  return tempo < plan.finishBpm ? plan.finishBpm : tempo;
}

inline int trainerTempoForBeat(const TempoTrainerPlan& plan, uint32_t beatIndex) {
  return trainerTempoForStep(plan, trainerStepForBeat(plan, beatIndex));
}

inline bool trainerReachedFinish(const TempoTrainerPlan& plan, uint32_t beatIndex) {
  return trainerStepForBeat(plan, beatIndex) >= trainerStepCount(plan);
}

// Beats left at the current tempo before it changes (counting this one); 0 once the finish tempo is reached.
inline uint32_t trainerBeatsUntilChange(const TempoTrainerPlan& plan, uint32_t beatIndex) {
  if (trainerReachedFinish(plan, beatIndex)) return 0;
  uint32_t perStep = (uint32_t)trainerBeatsPerStep(plan);
  return perStep - beatIndex % perStep;
}

// The heads-up: true during the last TRAINER_WARNING_MEASURES bars before a change (the whole step if it's shorter).
inline bool trainerWarningShown(const TempoTrainerPlan& plan, uint32_t beatIndex) {
  uint32_t left = trainerBeatsUntilChange(plan, beatIndex);
  int beats = plan.beatsPerBar < 1 ? 1 : plan.beatsPerBar;
  return left > 0 && left <= (uint32_t)(TRAINER_WARNING_MEASURES * beats);
}
