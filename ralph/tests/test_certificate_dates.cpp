// PC checks for DeckOS/certificate_dates.h: does DeckOS notice a certificate that has run out?
// REQUIRES: certificate_dates.h
#include "test_support.h"
#include "certificate_dates.h"

int main() {
  CHECK_EQUAL_INT(utcSeconds(1970, 1, 1, 0, 0, 0), 0, "the beginning");
  CHECK_EQUAL_INT(utcSeconds(2000, 2, 29, 12, 0, 0), 951825600, "a leap day");
  CHECK_EQUAL_INT(utcSeconds(2026, 12, 25, 0, 0, 0), 1798156800, "Christmas");
  CHECK_EQUAL_INT(utcSeconds(2049, 12, 31, 23, 59, 59), 2524607999LL, "past 2038, where 32-bit clocks end");
  CHECK_EQUAL_INT(utcSeconds(9999, 12, 31, 23, 59, 59), 253402300799LL, "the date that means 'never'");
  int64_t day = 0; bool allRight = true;
  static const int lengths[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
  for (int year = 1970; year <= 2120; ++year) for (int month = 1; month <= 12; ++month) {
    const bool leap = year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
    for (int d = 1; d <= lengths[month - 1] + (month == 2 && leap); ++d) allRight &= utcSeconds(year, month, d, 0, 0, 0) == day++ * 86400;
  }
  CHECK(allRight, "every day from 1970 to 2120");
  const int64_t until = utcSeconds(2026, 12, 25, 8, 30, 0);
  CHECK(!certificateRanOut((uint32_t)until, until), "good through its last second");
  CHECK(certificateRanOut((uint32_t)until + 1, until), "then it has run out");
  CHECK(certificateRanOut((uint32_t)until, utcSeconds(2015, 4, 12, 23, 59, 59)), "long gone");
  CHECK(!certificateRanOut(0, utcSeconds(2015, 4, 12, 23, 59, 59)), "without a clock nobody can tell");
  CHECK(!certificateRanOut((uint32_t)until, utcSeconds(9999, 12, 31, 23, 59, 59)), "never means never");
  return finishTests("certificate_dates");
}
