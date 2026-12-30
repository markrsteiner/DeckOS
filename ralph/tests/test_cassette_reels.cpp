// REQUIRES: cassette_reels.h
// Tape is conserved between the reels, the emptier reel spins faster, rewind reverses, fraction is clamped.
#include "test_support.h"
#include "cassette_reels.h"

static float packArea(float radius) { return radius * radius; }

int main() {
  CassetteReels reels;
  const float hub = reels.hub_radius, full = reels.full_pack_radius;
  CHECK(fabsf(reels.supplyRadius(0) - full) < 0.01f && fabsf(reels.takeupRadius(0) - hub) < 0.01f, "start: supply full, take-up empty");
  CHECK(fabsf(reels.supplyRadius(1) - hub) < 0.01f && fabsf(reels.takeupRadius(1) - full) < 0.01f, "end: supply empty, take-up full");
  float total_tape = packArea(full) + packArea(hub);
  for (int step = 0; step <= 100; ++step) {
    float f = step / 100.0f;
    float sum = packArea(reels.supplyRadius(f)) + packArea(reels.takeupRadius(f));
    CHECK(fabsf(sum - total_tape) < 0.05f, "tape conserved: left area + right area constant");
  }
  CHECK(fabsf(reels.supplyRadius(0.5f) - reels.takeupRadius(0.5f)) < 0.001f, "half way: equal packs");
  CHECK(reels.supplyRadius(-0.3f) == reels.supplyRadius(0) && reels.takeupRadius(1.7f) == reels.takeupRadius(1), "fraction clamped");
  CHECK(reels.supplyRadius(NAN) == reels.supplyRadius(0), "NaN treated as the start");
  // constant tape speed: angular speed ratio is the inverse radius ratio
  float f = 0.2f;
  float ratio = reels.angularSpeed(reels.takeupRadius(f), 1) / reels.angularSpeed(reels.supplyRadius(f), 1);
  CHECK(fabsf(ratio - reels.supplyRadius(f) / reels.takeupRadius(f)) < 0.001f, "speed ratio = inverse radius ratio");
  CHECK(ratio > 1.0f, "emptier take-up reel spins faster early on");
  CHECK(reels.angularSpeed(10, -2) == -2 * reels.angularSpeed(10, 1), "rewind reverses and scales");
  CHECK(reels.angularSpeed(10, 0) == 0, "paused: stopped");
  // advance by elapsed time, not frames: two half steps equal one whole step
  CassetteReels one_step, two_steps;
  one_step.advance(0.2f, 0.3f, 1);
  two_steps.advance(0.1f, 0.3f, 1);
  two_steps.advance(0.1f, 0.3f, 1);
  CHECK(fabsf(one_step.takeup_reel_angle - two_steps.takeup_reel_angle) < 0.001f, "angle follows elapsed time");
  CassetteReels backwards;
  backwards.advance(0.1f, 0.3f, -1);
  CHECK(backwards.supply_reel_angle < 0, "rewind turns the reels the other way");
  printf("cassette reels: %d passed, %d failed\n", passedChecks, failedChecks);
  return failedChecks ? 1 : 0;
}
