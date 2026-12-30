// =====================================================================
//  Has a website's certificate run out? The chip's own TLS library is built without date checks, so secure_web.h asks here.
//  No hardware in this file: tested in ralph/tests/test_certificate_dates.cpp.
// =====================================================================
#pragma once
#include <stdint.h>

// Seconds since 1970 for a UTC date.
inline int64_t utcSeconds(int year, int month, int day, int hour, int minute, int second) {
  const int64_t y = month <= 2 ? year - 1 : year, era = y / 400, yearOfEra = y - era * 400;
  const int64_t dayOfYear = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
  const int64_t days = era * 146097 + yearOfEra * 365 + yearOfEra / 4 - yearOfEra / 100 + dayOfYear - 719468;
  return days * 86400 + hour * 3600 + minute * 60 + second;
}

// now: seconds since 1970, or 0 while the clock isn't set yet (then nobody can tell, and the other checks have to do).
inline bool certificateRanOut(uint32_t now, int64_t validUntil) { return now != 0 && (int64_t)now > validUntil; }
