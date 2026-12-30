// REQUIRES: pickup_detector.h
// PICK UP TO WAKE: lying still never wakes, one jolt doesn't, slow drift doesn't, a 20 degree tilt does, a 5 degree one doesn't.
#include "test_support.h"
#include "pickup_detector.h"
#include <math.h>

static bool tiltWakes(float degrees, int readings) {
  PickupDetector detector;
  for (int index = 0; index < 20; ++index) detector.feed(0, 0, 1);   // flat on the desk
  float radians = degrees * 3.14159265f / 180.0f;
  for (int index = 0; index < readings; ++index) if (detector.feed(sinf(radians), 0, cosf(radians))) return true;
  return false;
}

int main() {
  { PickupDetector detector; bool woke = false;
    for (int index = 0; index < 600; ++index) {   // a minute of a still desk with sensor noise of +/- 0.02 g
      float noise = ((index * 7919) % 41 - 20) / 1000.0f;
      woke |= detector.feed(noise, -noise, 1 + noise);
    }
    CHECK(!woke, "a still desk with sensor noise never wakes"); }

  { PickupDetector detector; for (int index = 0; index < 10; ++index) detector.feed(0, 0, 1);
    bool woke = detector.feed(0.6f, 0.2f, 1.3f);           // one knock
    for (int index = 0; index < 10; ++index) woke |= detector.feed(0, 0, 1);
    CHECK(!woke, "one jolt alone doesn't wake"); }

  CHECK(tiltWakes(20, 3), "picked up and tilted 20 degrees wakes");
  CHECK(tiltWakes(45, 2), "tilted 45 degrees wakes within two readings");
  CHECK(!tiltWakes(5, 30), "a 5 degree nudge doesn't wake");
  CHECK(!tiltWakes(20, 1), "a single tilted reading isn't enough yet");

  { PickupDetector detector; bool woke = false;   // the desk warms and the reading creeps 15 degrees over 10 minutes
    for (int index = 0; index <= 6000; ++index) {
      float radians = 15.0f * index / 6000.0f * 3.14159265f / 180.0f;
      woke |= detector.feed(sinf(radians), 0, cosf(radians));
    }
    CHECK(!woke, "slow drift is followed, not counted as a pick-up"); }

  { PickupDetector detector; detector.feed(0, 0, 1);
    CHECK(!detector.feed(0, 0, 0.05f) && !detector.feed(0, 0, 0.05f), "free fall readings are ignored"); }

  { PickupDetector detector; for (int index = 0; index < 5; ++index) detector.feed(0, 0, 1);
    detector.feed(0.7f, 0, 0.7f); bool first = detector.feed(0.7f, 0, 0.7f);
    bool again = false; for (int index = 0; index < 10; ++index) again |= detector.feed(0.7f, 0, 0.7f);
    CHECK(first && !again, "after waking, the new position is the resting one (no repeat wakes)"); }

  return finishTests("test_pickup_detector");
}
