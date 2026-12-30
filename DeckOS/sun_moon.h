// =====================================================================
//  Sun and moon (pure math, no network; PC-tested in ralph/tests/test_sun_moon.cpp).
//  Sunrise and sunset: the NOAA solar position method (declination + equation of time,
//  refined once). Moon: Meeus' phase angle with the six biggest corrections, good to
//  about 1 percent of the lit fraction. Everything takes plain numbers so the PC can test it.
// =====================================================================
#pragma once
#include <math.h>

static const double SUN_MOON_PI = 3.14159265358979323846;
static inline double sunMoonRadians(double degrees) { return degrees * SUN_MOON_PI / 180.0; }
static inline double sunMoonDegrees(double radians) { return radians * 180.0 / SUN_MOON_PI; }
static inline double sunMoonWrap(double value, double period) { double wrapped = fmod(value, period); return wrapped < 0 ? wrapped + period : wrapped; }

// Julian day at 00:00 UTC of a calendar date. Day 0 or 32 simply means the neighbouring day.
static inline double julianDayAtMidnightUtc(int year, int month, int day) {
  if (month <= 2) { year -= 1; month += 12; }
  int century = year / 100;
  int gregorian_fix = 2 - century + century / 4;
  return floor(365.25 * (year + 4716)) + floor(30.6001 * (month + 1)) + day + gregorian_fix - 1524.5;
}

struct SunTimes {
  bool has_sunrise_and_sunset = false;   // false in polar day or polar night
  bool sun_stays_up = false;             // polar day (when has_sunrise_and_sunset is false)
  double sunrise_utc_minutes = 0;        // minutes after 00:00 UTC of that date; may be below 0 or above 1440
  double sunset_utc_minutes = 0;
  double day_length_minutes = 0;         // 0 in polar night, 1440 in polar day
};

struct SunMoonSolar { double declination_degrees; double equation_of_time_minutes; };

static inline SunMoonSolar sunSolarPosition(double julian_day) {
  double t = (julian_day - 2451545.0) / 36525.0;
  double mean_longitude = sunMoonWrap(280.46646 + t * (36000.76983 + t * 0.0003032), 360.0);
  double mean_anomaly = 357.52911 + t * (35999.05029 - 0.0001537 * t);
  double eccentricity = 0.016708634 - t * (0.000042037 + 0.0000001267 * t);
  double anomaly_radians = sunMoonRadians(mean_anomaly);
  double center = sin(anomaly_radians) * (1.914602 - t * (0.004817 + 0.000014 * t)) +
                  sin(2 * anomaly_radians) * (0.019993 - 0.000101 * t) + sin(3 * anomaly_radians) * 0.000289;
  double omega = 125.04 - 1934.136 * t;
  double apparent_longitude = mean_longitude + center - 0.00569 - 0.00478 * sin(sunMoonRadians(omega));
  double mean_obliquity = 23.0 + (26.0 + (21.448 - t * (46.815 + t * (0.00059 - t * 0.001813))) / 60.0) / 60.0;
  double obliquity = mean_obliquity + 0.00256 * cos(sunMoonRadians(omega));
  SunMoonSolar position;
  position.declination_degrees = sunMoonDegrees(asin(sin(sunMoonRadians(obliquity)) * sin(sunMoonRadians(apparent_longitude))));
  double y = tan(sunMoonRadians(obliquity) / 2); y *= y;
  double longitude_radians = sunMoonRadians(mean_longitude);
  position.equation_of_time_minutes = 4.0 * sunMoonDegrees(
      y * sin(2 * longitude_radians) - 2 * eccentricity * sin(anomaly_radians) +
      4 * eccentricity * y * sin(anomaly_radians) * cos(2 * longitude_radians) -
      0.5 * y * y * sin(4 * longitude_radians) - 1.25 * eccentricity * eccentricity * sin(2 * anomaly_radians));
  return position;
}

// One sunrise (rising = true) or sunset, in minutes after 00:00 UTC of the given date. Returns false in polar day/night.
// zenith_degrees: 90.833 = the sun's edge at the horizon (sunrise/sunset); 96 = civil twilight (sun 6 degrees below the horizon).
static const double SUN_ZENITH_HORIZON = 90.833, SUN_ZENITH_CIVIL_TWILIGHT = 96.0;
static inline bool sunEventUtcMinutes(double julian_day_midnight, double latitude, double longitude, bool rising, double* minutes_out, bool* sun_up_out, double zenith_degrees = SUN_ZENITH_HORIZON) {
  double minutes = 720.0;
  for (int pass = 0; pass < 2; ++pass) {
    SunMoonSolar solar = sunSolarPosition(julian_day_midnight + minutes / 1440.0);
    double lat = sunMoonRadians(latitude), dec = sunMoonRadians(solar.declination_degrees);
    double cos_hour_angle = cos(sunMoonRadians(zenith_degrees)) / (cos(lat) * cos(dec)) - tan(lat) * tan(dec);
    if (cos_hour_angle > 1.0) { *sun_up_out = false; return false; }   // never rises
    if (cos_hour_angle < -1.0) { *sun_up_out = true; return false; }   // never sets
    double hour_angle = sunMoonDegrees(acos(cos_hour_angle));
    minutes = 720.0 - 4.0 * (longitude + (rising ? hour_angle : -hour_angle)) - solar.equation_of_time_minutes;
  }
  *minutes_out = minutes;
  return true;
}

// Longitude is positive east, latitude positive north. The date is the local calendar date.
static inline SunTimes sunTimesForDate(int year, int month, int day, double latitude, double longitude, double zenith_degrees = SUN_ZENITH_HORIZON) {
  SunTimes times;
  double julian_day = julianDayAtMidnightUtc(year, month, day);
  bool sun_up = false, rise_ok = sunEventUtcMinutes(julian_day, latitude, longitude, true, &times.sunrise_utc_minutes, &sun_up, zenith_degrees);
  bool set_ok = sunEventUtcMinutes(julian_day, latitude, longitude, false, &times.sunset_utc_minutes, &sun_up, zenith_degrees);
  if (!rise_ok || !set_ok) {
    times.sun_stays_up = sun_up;
    times.day_length_minutes = sun_up ? 1440.0 : 0.0;
    return times;
  }
  times.has_sunrise_and_sunset = true;
  times.day_length_minutes = sunMoonWrap(times.sunset_utc_minutes - times.sunrise_utc_minutes, 1440.0);
  return times;
}

// A UTC-minutes value as local minutes after midnight, 0..1439.
static inline int localMinutesOfDay(double utc_minutes, int utc_offset_minutes) {
  return (int)floor(sunMoonWrap(utc_minutes + utc_offset_minutes, 1440.0) + 0.5) % 1440;
}

// How far through the daylight we are: 0 at sunrise, 1 at sunset, below 0 before, above 1 after. Minutes are local minutes of the day.
static inline double daylightProgress(int sunrise_local_minutes, int sunset_local_minutes, double now_local_minutes) {
  double length = sunset_local_minutes - sunrise_local_minutes;
  if (length <= 0) length += 1440.0;
  return (now_local_minutes - sunrise_local_minutes) / length;
}

// ---------------------------------------------------------------- moon
enum MoonPhaseName { MOON_NEW, MOON_WAXING_CRESCENT, MOON_FIRST_QUARTER, MOON_WAXING_GIBBOUS, MOON_FULL, MOON_WANING_GIBBOUS, MOON_LAST_QUARTER, MOON_WANING_CRESCENT };

struct MoonState {
  double elongation_degrees = 0;   // 0 new, 90 first quarter, 180 full, 270 last quarter
  double lit_fraction = 0;         // 0..1
  bool waxing = true;
  MoonPhaseName phase_name = MOON_NEW;
};

static inline const char* moonPhaseText(MoonPhaseName name) {
  static const char* const names[8] = { "NEW MOON", "WAXING CRESCENT", "FIRST QUARTER", "WAXING GIBBOUS", "FULL MOON", "WANING GIBBOUS", "LAST QUARTER", "WANING CRESCENT" };
  return names[name];
}

// The moon at a Julian day (UT, any time of day). Pass julianDayAtMidnightUtc(...) + hours / 24.
static inline MoonState moonAtJulianDay(double julian_day) {
  double t = (julian_day - 2451545.0) / 36525.0;
  double d = sunMoonWrap(297.8501921 + 445267.1114034 * t - 0.0018819 * t * t, 360.0);        // mean elongation
  double m = sunMoonWrap(357.5291092 + 35999.0502909 * t - 0.0001536 * t * t, 360.0);         // the sun's mean anomaly
  double mp = sunMoonWrap(134.9633964 + 477198.8675055 * t + 0.0087414 * t * t, 360.0);       // the moon's mean anomaly
  double dr = sunMoonRadians(d), mr = sunMoonRadians(m), mpr = sunMoonRadians(mp);
  double elongation = d + 6.289 * sin(mpr) - 2.100 * sin(mr) + 1.274 * sin(2 * dr - mpr) + 0.658 * sin(2 * dr) +
                      0.214 * sin(2 * mpr) + 0.110 * sin(dr);
  MoonState moon;
  moon.elongation_degrees = sunMoonWrap(elongation, 360.0);
  moon.lit_fraction = (1.0 - cos(sunMoonRadians(moon.elongation_degrees))) / 2.0;
  moon.waxing = moon.elongation_degrees < 180.0;
  double e = moon.elongation_degrees;
  const double band = 7.5;   // degrees either side of the four main phases (about 15 hours)
  if (e < band || e >= 360 - band) moon.phase_name = MOON_NEW;
  else if (e < 90 - band) moon.phase_name = MOON_WAXING_CRESCENT;
  else if (e < 90 + band) moon.phase_name = MOON_FIRST_QUARTER;
  else if (e < 180 - band) moon.phase_name = MOON_WAXING_GIBBOUS;
  else if (e < 180 + band) moon.phase_name = MOON_FULL;
  else if (e < 270 - band) moon.phase_name = MOON_WANING_GIBBOUS;
  else if (e < 270 + band) moon.phase_name = MOON_LAST_QUARTER;
  else moon.phase_name = MOON_WANING_CRESCENT;
  return moon;
}

// About how many days until the moon reaches target_elongation (0 new, 180 full). The moon gains ~12.19 degrees a day.
static inline double moonDaysUntil(const MoonState& moon, double target_elongation_degrees) {
  return sunMoonWrap(target_elongation_degrees - moon.elongation_degrees, 360.0) / 12.19;
}

// For drawing: the x range of the lit part of the disk on one scanline, as fractions of that line's half width (-1 = left edge).
// Waxing moons are lit on the right (northern hemisphere), waning on the left.
static inline void moonLitSpan(double lit_fraction, bool waxing, double* left_out, double* right_out) {
  double terminator = 1.0 - 2.0 * lit_fraction;   // +1 new ... -1 full
  if (waxing) { *left_out = terminator; *right_out = 1.0; }
  else { *left_out = -1.0; *right_out = -terminator; }
}
