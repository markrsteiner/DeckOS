// =====================================================================
//  PICK UP TO WAKE : while the screen is off (not deep sleep, where only G0 wakes it), the BMI270's
//  gravity reading is checked about 10 times a second. Picking the unit up tilts it: when the reading moves more than
//  PICKUP_THRESHOLD_G from where it rested (about 11 degrees of tilt) on two readings in a row, the screen wakes.
//  One jolt alone (a key press, a knock on the desk) doesn't count, and slow drift is followed. Pure C++ for the PC tests.
// =====================================================================
#pragma once
#include <math.h>

static const float PICKUP_THRESHOLD_G = 0.20f;     // 2*sin(11.5 deg / 2) ~ 0.20 g of change in the gravity vector
static const int PICKUP_READINGS_NEEDED = 2;        // in a row, at ~100 ms apart
static const float PICKUP_BASELINE_FOLLOW = 0.05f;  // how fast the resting position follows slow drift

class PickupDetector {
public:
  void reset() { hasBaseline = false; readingsOverThreshold = 0; }

  // One accelerometer reading in g. True when the unit has been picked up or tilted; the resting position then restarts.
  bool feed(float x, float y, float z) {
    float magnitude = sqrtf(x * x + y * y + z * z);
    if (magnitude < 0.3f || magnitude > 3.0f) return false;   // free fall or a hard hit: not a reading to judge by
    if (!hasBaseline) { baseX = x; baseY = y; baseZ = z; hasBaseline = true; readingsOverThreshold = 0; return false; }
    float dx = x - baseX, dy = y - baseY, dz = z - baseZ;
    float change = sqrtf(dx * dx + dy * dy + dz * dz);
    if (change > PICKUP_THRESHOLD_G) {
      if (++readingsOverThreshold >= PICKUP_READINGS_NEEDED) { reset(); return true; }
      return false;   // don't let one spike move the resting position
    }
    readingsOverThreshold = 0;
    baseX += PICKUP_BASELINE_FOLLOW * dx; baseY += PICKUP_BASELINE_FOLLOW * dy; baseZ += PICKUP_BASELINE_FOLLOW * dz;
    return false;
  }

private:
  bool hasBaseline = false;
  int readingsOverThreshold = 0;
  float baseX = 0, baseY = 0, baseZ = 0;
};
