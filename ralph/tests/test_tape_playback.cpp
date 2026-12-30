#include "../../DeckOS/tape_playback.h"
#include <assert.h>
#include <stdio.h>

int main() {
  assert(forwardTapeSpeedAt(0) == TAPE_ONE && reverseTapeSpeedAt(0) == TAPE_ONE);
  for (uint32_t elapsed = 1; elapsed <= 12000; ++elapsed) {
    assert(forwardTapeSpeedAt(elapsed) >= forwardTapeSpeedAt(elapsed - 1));
    assert(reverseTapeSpeedAt(elapsed) >= reverseTapeSpeedAt(elapsed - 1));
  }
  assert(forwardTapeSpeedAt(100) >= 105 * TAPE_ONE / 100);
  assert(forwardTapeSpeedAt(2650) == 2 * TAPE_ONE);
  assert(forwardTapeSpeedAt(5000) < 215 * TAPE_ONE / 100);
  assert(forwardTapeSpeedAt(8000) == 225 * TAPE_ONE / 100);
  assert(forwardTapeSpeedAt(12000) == 236 * TAPE_ONE / 100);
  assert(reverseTapeSpeedAt(6100) == 192 * TAPE_ONE / 100);

  const int16_t samples[] = {50, 120, -260, -420, 30};
  int16_t result[5] = {};
  uint32_t phase = 0;
  assert(renderTapeBlock(samples, 5, 1, result, 5, TAPE_ONE, phase, true) == 5);
  for (size_t index = 0; index < 5; ++index) assert(result[index] == samples[4 - index]);
  assert(renderTapeBlock(samples, 5, 1, result, 5, 2 * TAPE_ONE, phase, false) == 3);
  assert(result[0] == 50 && result[1] == -260 && result[2] == 30);
  assert(renderTapeBlock(samples, 5, 1, result, 5, 2 * TAPE_ONE, phase, false) == 2);
  assert(result[0] == 120 && result[1] == -420);

  int16_t stereo[] = {100, 200, 300, 500, -500, -700, 10, 50};
  phase = 0;
  assert(renderTapeBlock(stereo, 4, 2, stereo, 4, TAPE_ONE + TAPE_ONE / 2, phase, false) == 3);
  assert(stereo[0] == 150 && stereo[1] == -100 && stereo[2] == 30);
  phase = 0;
  assert(renderTapeSamples(samples, 5, 1, result, 2, TAPE_ONE, phase, true) == 2);
  assert(renderTapeSamples(samples, 5, 1, result + 2, 3, TAPE_ONE, phase, true) == 3);
  for (size_t index = 0; index < 5; ++index) assert(result[index] == samples[4 - index]);
  int16_t join[32] = {};
  softenTapeJoin(join, 32, 3200);
  assert(join[0] == 3100 && join[15] == 1600 && join[31] == 0);
  puts("Tape playback: ramp, reverse order, interpolation, and phase across frames passed");
}
