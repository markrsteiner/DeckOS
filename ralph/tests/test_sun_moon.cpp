// REQUIRES: sun_moon.h
// Sunrise, sunset, day length and moon phase against published values.
// Sun reference: https://api.sunrise-sunset.org. Moon: published phase times (see below).
#include "test_support.h"
#include "sun_moon.h"

struct SunReference { const char* place; double latitude, longitude; int year, month, day; double sunrise_utc_minutes, sunset_utc_minutes, day_minutes; };
static const SunReference references[] = {
  { "New York", 40.7128, -74.0060, 2024, 12, 21, 736.77, 1292.10, 555.33 },
  { "New York", 40.7128, -74.0060, 2025, 3, 20, 658.38, 1388.30, 729.92 },
  { "New York", 40.7128, -74.0060, 2025, 6, 21, 565.07, 1470.82, 905.75 },
  { "New York", 40.7128, -74.0060, 2025, 9, 22, 644.02, 1373.12, 729.10 },
  { "New York", 40.7128, -74.0060, 2026, 12, 2, 721.80, 1289.18, 567.38 },
  { "Sydney", -33.8688, 151.2093, 2024, 12, 21, -319.10, 545.62, 864.72 },
  { "Sydney", -33.8688, 151.2093, 2025, 3, 20, -241.73, 487.07, 728.80 },
  { "Sydney", -33.8688, 151.2093, 2025, 6, 21, -180.03, 413.92, 593.95 },
  { "Sydney", -33.8688, 151.2093, 2025, 9, 22, -255.45, 471.30, 726.75 },
  { "Sydney", -33.8688, 151.2093, 2026, 12, 2, -322.93, 531.72, 854.65 },
  { "Singapore", 1.3521, 103.8198, 2024, 12, 21, -58.50, 664.27, 722.77 },
  { "Singapore", 1.3521, 103.8198, 2025, 3, 20, -51.22, 675.58, 726.80 },
  { "Singapore", 1.3521, 103.8198, 2025, 6, 21, -59.50, 672.57, 732.07 },
  { "Singapore", 1.3521, 103.8198, 2025, 9, 22, -65.98, 660.85, 726.83 },
  { "Singapore", 1.3521, 103.8198, 2026, 12, 2, -67.50, 655.50, 723.00 },
  { "Reykjavik", 64.1466, -21.9426, 2024, 12, 21, 682.17, 930.03, 247.87 },
  { "Reykjavik", 64.1466, -21.9426, 2025, 3, 20, 446.68, 1183.58, 736.90 },
  { "Reykjavik", 64.1466, -21.9426, 2025, 6, 21, 175.02, 1444.30, 1269.28 },
  { "Reykjavik", 64.1466, -21.9426, 2025, 9, 22, 431.93, 1168.80, 736.87 },
  { "Reykjavik", 64.1466, -21.9426, 2026, 12, 2, 648.55, 945.82, 297.27 },
};

static double circularDifference(double a, double b) { double d = fabs(sunMoonWrap(a - b, 1440.0)); return d > 720 ? 1440 - d : d; }

static double julianDayAt(int y, int mo, int d, int hour, int minute) { return julianDayAtMidnightUtc(y, mo, d) + (hour * 60 + minute) / 1440.0; }

int main() {
  CHECK(fabs(julianDayAtMidnightUtc(2000, 1, 1) - 2451544.5) < 1e-9, "Julian day of 2000-01-01 00:00 UTC");
  CHECK(fabs(julianDayAtMidnightUtc(2026, 12, 2) - 2461376.5) < 1e-9, "Julian day of 2026-12-02");
  CHECK(fabs(julianDayAtMidnightUtc(2026, 12, 0) - julianDayAtMidnightUtc(2026, 11, 30)) < 1e-9, "day 0 is the day before");

  double worst_minutes = 0;
  for (const SunReference& ref : references) {
    SunTimes times = sunTimesForDate(ref.year, ref.month, ref.day, ref.latitude, ref.longitude);
    char label[96];
    snprintf(label, sizeof(label), "%s %d-%02d-%02d has a sunrise and sunset", ref.place, ref.year, ref.month, ref.day);
    CHECK(times.has_sunrise_and_sunset, label);
    double rise_error = circularDifference(times.sunrise_utc_minutes, ref.sunrise_utc_minutes);
    double set_error = circularDifference(times.sunset_utc_minutes, ref.sunset_utc_minutes);
    if (rise_error > worst_minutes) worst_minutes = rise_error;
    if (set_error > worst_minutes) worst_minutes = set_error;
    snprintf(label, sizeof(label), "%s %d-%02d-%02d sunrise within 2 min (off by %.2f)", ref.place, ref.year, ref.month, ref.day, rise_error);
    CHECK(rise_error <= 2.0, label);
    snprintf(label, sizeof(label), "%s %d-%02d-%02d sunset within 2 min (off by %.2f)", ref.place, ref.year, ref.month, ref.day, set_error);
    CHECK(set_error <= 2.0, label);
    snprintf(label, sizeof(label), "%s %d-%02d-%02d day length within 3 min", ref.place, ref.year, ref.month, ref.day);
    CHECK(fabs(times.day_length_minutes - ref.day_minutes) <= 3.0, label);
  }
  printf("sun: worst sunrise/sunset error %.2f minutes over %d cases\n", worst_minutes, (int)(sizeof(references) / sizeof(references[0])));

  {  // civil twilight (zenith 96): dawn comes 25-40 minutes before sunrise and dusk that long after sunset at mid latitudes
    SunTimes edge = sunTimesForDate(2026, 12, 2, 40.7128, -74.0060), civil = sunTimesForDate(2026, 12, 2, 40.7128, -74.0060, SUN_ZENITH_CIVIL_TWILIGHT);
    double dawn_gap = edge.sunrise_utc_minutes - civil.sunrise_utc_minutes, dusk_gap = civil.sunset_utc_minutes - edge.sunset_utc_minutes;
    CHECK(dawn_gap > 25 && dawn_gap < 40, "civil dawn is 25-40 minutes before sunrise");
    CHECK(dusk_gap > 25 && dusk_gap < 40, "civil dusk is 25-40 minutes after sunset");
  }
  // New York on 2026-12-02 in local time (EST, UTC-5): sunrise 7:02 AM, sunset 4:29 PM, 9 h 27 m
  SunTimes newYork = sunTimesForDate(2026, 12, 2, 40.7128, -74.0060);
  int rise_local = localMinutesOfDay(newYork.sunrise_utc_minutes, -300), set_local = localMinutesOfDay(newYork.sunset_utc_minutes, -300);
  CHECK(abs(rise_local - (7 * 60 + 2)) <= 2, "New York local sunrise about 7:02 AM");
  CHECK(abs(set_local - (16 * 60 + 29)) <= 2, "New York local sunset about 4:29 PM");
  CHECK(localMinutesOfDay(100, -300) == 1240, "local minutes wrap past midnight");
  CHECK(fabs(daylightProgress(7 * 60 + 2, 16 * 60 + 29, 11 * 60 + 45) - 0.5) < 0.01, "solar noon is half way through the daylight");
  CHECK(daylightProgress(7 * 60, 17 * 60, 6 * 60) < 0 && daylightProgress(7 * 60, 17 * 60, 18 * 60) > 1, "before sunrise < 0, after sunset > 1");
  // days get shorter into December and longer after: Dec 2 shorter than Dec 21 is longer than... check the trend either side of the solstice
  SunTimes dec_20 = sunTimesForDate(2026, 12, 20, 40.7128, -74.0060), dec_22 = sunTimesForDate(2026, 12, 22, 40.7128, -74.0060);
  CHECK(dec_20.day_length_minutes < newYork.day_length_minutes, "Dec 20 is shorter than Dec 2");
  CHECK(fabs(dec_22.day_length_minutes - dec_20.day_length_minutes) < 1.0, "days barely change at the solstice");

  // polar day and night (Tromso, 69.65 N)
  SunTimes tromso_winter = sunTimesForDate(2025, 12, 21, 69.6492, 18.9553), tromso_summer = sunTimesForDate(2025, 6, 21, 69.6492, 18.9553);
  CHECK(!tromso_winter.has_sunrise_and_sunset && !tromso_winter.sun_stays_up && tromso_winter.day_length_minutes == 0, "Tromso Dec 21: polar night");
  CHECK(!tromso_summer.has_sunrise_and_sunset && tromso_summer.sun_stays_up && tromso_summer.day_length_minutes == 1440, "Tromso Jun 21: midnight sun");

  // moon: published phase instants (UTC, from the usual almanac tables) - the lit fraction must be where it should be
  struct MoonInstant { const char* what; int y, mo, d, h, mi; double expected_lit; bool waxing; };
  const MoonInstant moons[] = {
    { "first quarter 2025-01-06 23:56", 2025, 1, 6, 23, 56, 0.50, true },
    { "full moon 2025-01-13 22:27", 2025, 1, 13, 22, 27, 1.00, true },
    { "last quarter 2025-01-21 20:31", 2025, 1, 21, 20, 31, 0.50, false },
    { "new moon 2025-01-29 12:36", 2025, 1, 29, 12, 36, 0.00, false },
    { "first quarter 2024-12-08 15:26", 2024, 12, 8, 15, 26, 0.50, true },
    { "full moon 2024-12-15 09:02", 2024, 12, 15, 9, 2, 1.00, true },
    { "last quarter 2024-12-22 22:18", 2024, 12, 22, 22, 18, 0.50, false },
    { "new moon 2024-12-30 22:27", 2024, 12, 30, 22, 27, 0.00, false },
  };
  for (const MoonInstant& instant : moons) {
    MoonState moon = moonAtJulianDay(julianDayAt(instant.y, instant.mo, instant.d, instant.h, instant.mi));
    char label[96];
    snprintf(label, sizeof(label), "moon at %s: lit %.1f%% (expected %.0f%%)", instant.what, moon.lit_fraction * 100, instant.expected_lit * 100);
    CHECK(fabs(moon.lit_fraction - instant.expected_lit) <= 0.03, label);
  }
  CHECK(moonAtJulianDay(julianDayAt(2025, 1, 10, 0, 0)).waxing && moonAtJulianDay(julianDayAt(2025, 1, 10, 0, 0)).phase_name == MOON_WAXING_GIBBOUS, "Jan 10 2025 is a waxing gibbous");
  CHECK(moonAtJulianDay(julianDayAt(2025, 1, 25, 0, 0)).phase_name == MOON_WANING_CRESCENT, "Jan 25 2025 is a waning crescent");
  CHECK(moonAtJulianDay(julianDayAt(2025, 1, 13, 22, 27)).phase_name == MOON_FULL, "named FULL MOON at the full moon");
  CHECK(moonAtJulianDay(julianDayAt(2025, 1, 29, 12, 36)).phase_name == MOON_NEW, "named NEW MOON at the new moon");
  CHECK(moonAtJulianDay(julianDayAt(2025, 1, 6, 23, 56)).phase_name == MOON_FIRST_QUARTER, "named FIRST QUARTER");
  CHECK(moonAtJulianDay(julianDayAt(2025, 1, 21, 20, 31)).phase_name == MOON_LAST_QUARTER, "named LAST QUARTER");
  MoonState jan_10 = moonAtJulianDay(julianDayAt(2025, 1, 10, 0, 0));
  double days_to_full = moonDaysUntil(jan_10, 180), days_to_new = moonDaysUntil(jan_10, 0);
  CHECK(fabs(days_to_full - 3.9) < 0.6, "from Jan 10 the full moon is about 3.9 days away");
  CHECK(fabs(days_to_new - 19.4) < 1.0, "from Jan 10 the new moon is about 19.4 days away");
  CHECK_EQUAL_TEXT(moonPhaseText(MOON_WANING_GIBBOUS), "WANING GIBBOUS", "phase text");
  // the lit span for drawing
  double left = 0, right = 0;
  moonLitSpan(1.0, true, &left, &right); CHECK(left == -1.0 && right == 1.0, "full: whole disk lit");
  moonLitSpan(0.5, true, &left, &right); CHECK(left == 0.0 && right == 1.0, "first quarter: right half lit");
  moonLitSpan(0.5, false, &left, &right); CHECK(left == -1.0 && right == 0.0, "last quarter: left half lit");
  moonLitSpan(0.0, true, &left, &right); CHECK(left == 1.0 && right == 1.0, "new: nothing lit");
  return finishTests("sun_moon");
}
