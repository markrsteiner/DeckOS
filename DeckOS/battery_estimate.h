// =====================================================================
//  Battery "time left" (pure logic, PC-tested in ralph/tests/test_battery_estimate.cpp).
//  It watches the percent fall while the device runs on the battery and extrapolates:
//  needs a 3-point drop over at least 30 minutes before it says anything. Charging or a
//  rising percent starts over. Kept in RAM on the uptime clock, so a restart starts over too.
// =====================================================================
#pragma once
#include <stdint.h>
#include <stdio.h>

struct BatteryEstimator {
  bool has_reference = false;
  uint32_t reference_seconds = 0, latest_seconds = 0;
  int reference_percent = 0, latest_percent = 0;
};

static const int BATTERY_MIN_DROP_PERCENT = 3;
static const uint32_t BATTERY_MIN_WATCH_SECONDS = 30 * 60;

static inline void batteryEstimatorSample(BatteryEstimator& estimator, uint32_t now_seconds, int percent, bool charging) {
  if (percent < 0 || percent > 100) return;                       // no reading
  if (charging || !estimator.has_reference || percent > estimator.latest_percent) {   // start over from here
    estimator.has_reference = !charging;
    estimator.reference_seconds = estimator.latest_seconds = now_seconds;
    estimator.reference_percent = estimator.latest_percent = percent;
    return;
  }
  estimator.latest_seconds = now_seconds;
  estimator.latest_percent = percent;
}

// Hours of use left at the measured rate; false until there is enough to go on.
static inline bool batteryHoursLeft(const BatteryEstimator& estimator, float* hours_out) {
  if (!estimator.has_reference) return false;
  int dropped_percent = estimator.reference_percent - estimator.latest_percent;
  uint32_t watched_seconds = estimator.latest_seconds - estimator.reference_seconds;
  if (dropped_percent < BATTERY_MIN_DROP_PERCENT || watched_seconds < BATTERY_MIN_WATCH_SECONDS) return false;
  float percent_per_hour = dropped_percent * 3600.0f / watched_seconds;
  *hours_out = estimator.latest_percent / percent_per_hour;
  return true;
}

// "~5 H LEFT", "~2.1 DAYS LEFT", "MEASURING", "CHARGING".
static inline void batteryLeftText(const BatteryEstimator& estimator, bool charging, char* out, size_t capacity) {
  float hours = 0;
  if (charging) snprintf(out, capacity, "CHARGING");
  else if (!batteryHoursLeft(estimator, &hours)) snprintf(out, capacity, "MEASURING");
  else if (hours < 1.0f) snprintf(out, capacity, "~%d MIN LEFT", (int)(hours * 60.0f + 0.5f));
  else if (hours < 48.0f) snprintf(out, capacity, "~%d H LEFT", (int)(hours + 0.5f));
  else snprintf(out, capacity, "~%.1f DAYS LEFT", hours / 24.0f);
}
