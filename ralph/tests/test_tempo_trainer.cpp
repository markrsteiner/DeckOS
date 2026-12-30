// REQUIRES: tempo_trainer.h
// TEMPO TRAINER: example (120 -> 140, +4 every 8 bars), going down, an uneven last step, and the 2-bar warning.
#include "test_support.h"
#include "tempo_trainer.h"

int main() {
  TempoTrainerPlan plan;   // 120 -> 140, +4 every 8 bars of 4
  CHECK_EQUAL_INT(trainerBeatsPerStep(plan), 32, "8 bars of 4 = 32 beats a step");
  CHECK_EQUAL_INT(trainerStepCount(plan), 5, "five changes: 124 128 132 136 140");
  CHECK_EQUAL_INT(trainerTempoForBeat(plan, 0), 120, "starts at 120");
  CHECK_EQUAL_INT(trainerTempoForBeat(plan, 31), 120, "the 32nd beat is still 120");
  CHECK_EQUAL_INT(trainerTempoForBeat(plan, 32), 124, "bar 9 is 124");
  CHECK_EQUAL_INT(trainerTempoForBeat(plan, 159), 136, "last beat before the finish");
  CHECK_EQUAL_INT(trainerTempoForBeat(plan, 160), 140, "140 from beat 160");
  CHECK_EQUAL_INT(trainerTempoForBeat(plan, 100000), 140, "and stays at 140");
  CHECK(!trainerReachedFinish(plan, 159) && trainerReachedFinish(plan, 160), "finish reached at beat 160");

  CHECK_EQUAL_INT(trainerBeatsUntilChange(plan, 0), 32, "32 beats to go at the start");
  CHECK_EQUAL_INT(trainerBeatsUntilChange(plan, 31), 1, "1 beat to go");
  CHECK_EQUAL_INT(trainerBeatsUntilChange(plan, 160), 0, "no more changes at the finish");
  CHECK(!trainerWarningShown(plan, 23), "no warning with 9 beats (more than 2 bars) to go");
  CHECK(trainerWarningShown(plan, 24), "warning starts 2 bars (8 beats) before the change");
  CHECK(trainerWarningShown(plan, 31), "still on the last beat");
  CHECK(!trainerWarningShown(plan, 32), "gone once the new tempo starts");
  CHECK(!trainerWarningShown(plan, 200), "no warning after the finish");

  TempoTrainerPlan down; down.startBpm = 140; down.finishBpm = 120; down.stepBpm = 5; down.measuresPerStep = 4; down.beatsPerBar = 3;
  CHECK_EQUAL_INT(trainerBeatsPerStep(down), 12, "4 bars of 3");
  CHECK_EQUAL_INT(trainerTempoForBeat(down, 12), 135, "going down: 135 in step 1");
  CHECK_EQUAL_INT(trainerTempoForBeat(down, 48), 120, "120 after four steps");
  CHECK_EQUAL_INT(trainerTempoForBeat(down, 60), 120, "stays at 120");

  TempoTrainerPlan uneven; uneven.startBpm = 100; uneven.finishBpm = 110; uneven.stepBpm = 4; uneven.measuresPerStep = 2;
  CHECK_EQUAL_INT(trainerStepCount(uneven), 3, "100 -> 104 -> 108 -> 110");
  CHECK_EQUAL_INT(trainerTempoForBeat(uneven, 16), 108, "step 2");
  CHECK_EQUAL_INT(trainerTempoForBeat(uneven, 24), 110, "last step is the smaller one, to 110");
  CHECK(trainerWarningShown(uneven, 0), "a 2-bar step is all warning");

  TempoTrainerPlan same; same.startBpm = same.finishBpm = 90;
  CHECK_EQUAL_INT(trainerStepCount(same), 0, "start = finish: no changes");
  CHECK(trainerReachedFinish(same, 0) && trainerTempoForBeat(same, 500) == 90, "just plays 90");
  return finishTests("test_tempo_trainer");
}
