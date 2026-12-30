// REQUIRES: battery_estimate.h
// The battery time-left estimate.
#include "test_support.h"
#include "battery_estimate.h"
#include <string.h>

int main() {
  BatteryEstimator estimator;
  float hours = 0;
  char text[40];
  batteryLeftText(estimator, false, text, sizeof(text));
  CHECK_EQUAL_TEXT(text, "MEASURING", "nothing watched yet");
  batteryEstimatorSample(estimator, 100, 90, false);
  CHECK(!batteryHoursLeft(estimator, &hours), "one sample says nothing");
  // 90% -> 87% in 40 minutes: 4.5 %/h, 87% left -> 19.3 h
  batteryEstimatorSample(estimator, 100 + 40 * 60, 87, false);
  CHECK(batteryHoursLeft(estimator, &hours) && hours > 19.2f && hours < 19.4f, "3 points in 40 minutes -> about 19.3 hours");
  batteryLeftText(estimator, false, text, sizeof(text));
  CHECK_EQUAL_TEXT(text, "~19 H LEFT", "hours text");
  // too early: 3 points in only 10 minutes is not enough watching
  BatteryEstimator hasty;
  batteryEstimatorSample(hasty, 0, 50, false);
  batteryEstimatorSample(hasty, 600, 46, false);
  CHECK(!batteryHoursLeft(hasty, &hours), "10 minutes is too short to trust");
  // too little drop
  BatteryEstimator slow;
  batteryEstimatorSample(slow, 0, 50, false);
  batteryEstimatorSample(slow, 7200, 49, false);
  CHECK(!batteryHoursLeft(slow, &hours), "a 1 point drop is too little");
  // days text: 100 -> 97 in 3 hours = 1 %/h, 97 h left = 4.0 days
  BatteryEstimator patient;
  batteryEstimatorSample(patient, 0, 100, false);
  batteryEstimatorSample(patient, 3 * 3600, 97, false);
  batteryLeftText(patient, false, text, sizeof(text));
  CHECK_EQUAL_TEXT(text, "~4.0 DAYS LEFT", "days text above 48 hours");
  // minutes text
  BatteryEstimator low;
  batteryEstimatorSample(low, 0, 8, false);
  batteryEstimatorSample(low, 1800, 5, false);   // 6 %/h, 5% left -> 50 min
  batteryLeftText(low, false, text, sizeof(text));
  CHECK_EQUAL_TEXT(text, "~50 MIN LEFT", "minutes text under an hour");
  // charging and a rising percent start over
  batteryEstimatorSample(estimator, 5000, 88, true);
  batteryLeftText(estimator, true, text, sizeof(text));
  CHECK_EQUAL_TEXT(text, "CHARGING", "charging text");
  CHECK(!batteryHoursLeft(estimator, &hours), "charging clears the measurement");
  batteryEstimatorSample(estimator, 6000, 90, false);
  batteryEstimatorSample(estimator, 6000 + 3600, 86, false);
  CHECK(batteryHoursLeft(estimator, &hours) && hours > 21.0f && hours < 22.0f, "after unplugging it measures again (4 %/h, 86% -> 21.5 h)");
  batteryEstimatorSample(estimator, 12000, 92, false);   // percent went up without "charging": start over
  CHECK(!batteryHoursLeft(estimator, &hours), "a rising percent starts over");
  // readings outside 0..100 are ignored
  BatteryEstimator odd;
  batteryEstimatorSample(odd, 0, -1, false);
  batteryEstimatorSample(odd, 0, 101, false);
  CHECK(!odd.has_reference, "bad readings ignored");
  return finishTests("battery_estimate");
}
