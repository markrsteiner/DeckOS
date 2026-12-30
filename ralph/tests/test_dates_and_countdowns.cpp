// REQUIRES: deckos_dates.h countdowns.h
// Calendar math for the DAYS UNTIL app, and its /deckos/countdowns.txt lines.
//
// DeckOS/deckos_dates.h (plain C++, no Arduino):
//   struct CalendarDate { int year; int month; int day; };          // month 1-12, day 1-31
//   bool isLeapYear(int year);
//   int  daysInMonth(int year, int month);
//   long dayNumber(CalendarDate date);                               // days since a fixed epoch; only differences matter
//   int  daysBetween(CalendarDate from, CalendarDate to);            // to - from, negative if to is earlier
//   int  dayOfWeek(CalendarDate date);                               // 0 = Sunday ... 6 = Saturday
//   bool parseIsoDate(const char* text, CalendarDate& date);         // "2026-12-25" -> true; rejects bad months/days
//
// DeckOS/countdowns.h (plain C++, includes deckos_dates.h):
//   struct CountdownEntry { CalendarDate date; char name[40]; bool yearly; };
//   // A line is "YYYY-MM-DD|Name" or "YYYY-MM-DD|Name|yearly". Blank lines and lines starting with # give false.
//   // Spaces around the parts are ignored; a name longer than 39 characters is cut.
//   bool parseCountdownLine(const char* line, CountdownEntry& entry);
//   // The line to save, without a newline: "2026-12-25|Christmas|yearly" or "2027-03-01|Trip".
//   void formatCountdownLine(const CountdownEntry& entry, char* line, size_t capacity);
//   // The date it next happens: the date itself for one-off entries; for yearly ones, this year's date if it
//   // hasn't passed (today counts), else next year's. Feb 29 in a non-leap year becomes Feb 28.
//   CalendarDate nextOccurrence(const CountdownEntry& entry, CalendarDate today);
//   int daysUntil(const CountdownEntry& entry, CalendarDate today);  // 0 = today, negative = a one-off that's past
#include "test_support.h"
#include "countdowns.h"

int main() {
  // ---- dates
  CHECK(isLeapYear(2024) && !isLeapYear(2026) && isLeapYear(2000) && !isLeapYear(2100), "leap years");
  CHECK_EQUAL_INT(daysInMonth(2026, 2), 28, "Feb 2026");
  CHECK_EQUAL_INT(daysInMonth(2028, 2), 29, "Feb 2028");
  CHECK_EQUAL_INT(daysInMonth(2026, 11), 30, "Nov");
  CHECK_EQUAL_INT(daysBetween({ 2026, 11, 27 }, { 2026, 12, 25 }), 28, "Thanksgiving 2026 to Christmas");
  CHECK_EQUAL_INT(daysBetween({ 2026, 12, 31 }, { 2027, 1, 1 }), 1, "across New Year");
  CHECK_EQUAL_INT(daysBetween({ 2028, 2, 28 }, { 2028, 3, 1 }), 2, "across a leap day");
  CHECK_EQUAL_INT(daysBetween({ 2026, 12, 25 }, { 2026, 11, 27 }), -28, "backwards is negative");
  CHECK_EQUAL_INT(daysBetween({ 2026, 1, 1 }, { 2027, 1, 1 }), 365, "a whole year");
  CHECK_EQUAL_INT(dayOfWeek({ 2026, 11, 27 }), 5, "2026-11-27 is a Friday");
  CHECK_EQUAL_INT(dayOfWeek({ 2000, 1, 1 }), 6, "2000-01-01 was a Saturday");
  CalendarDate parsed = { 0, 0, 0 };
  CHECK(parseIsoDate("2026-12-25", parsed) && parsed.year == 2026 && parsed.month == 12 && parsed.day == 25, "parse ISO date");
  CHECK(!parseIsoDate("2026-13-01", parsed), "month 13 rejected");
  CHECK(!parseIsoDate("2026-02-30", parsed), "Feb 30 rejected");
  CHECK(!parseIsoDate("tomorrow", parsed), "junk rejected");

  // ---- countdown lines
  CountdownEntry entry;
  CHECK(parseCountdownLine("2026-12-25|Christmas|yearly", entry), "yearly line parses");
  CHECK_EQUAL_TEXT(entry.name, "Christmas", "name");
  CHECK(entry.yearly, "yearly flag");
  CHECK(parseCountdownLine("  2027-03-01 | Trip to Japan  ", entry), "spaces around parts");
  CHECK_EQUAL_TEXT(entry.name, "Trip to Japan", "name trimmed");
  CHECK(!entry.yearly, "not yearly");
  CHECK(!parseCountdownLine("# my dates", entry), "comment line");
  CHECK(!parseCountdownLine("", entry), "blank line");
  CHECK(!parseCountdownLine("2026-12-25", entry), "no name");
  CHECK(parseCountdownLine("2026-06-01|A very long countdown name that keeps going and going", entry), "long name accepted");
  CHECK_EQUAL_INT(strlen(entry.name), 39, "long name cut to 39 characters");

  char line[80];
  CountdownEntry christmas; parseCountdownLine("2026-12-25|Christmas|yearly", christmas);
  formatCountdownLine(christmas, line, sizeof(line));
  CHECK_EQUAL_TEXT(line, "2026-12-25|Christmas|yearly", "format yearly");
  CountdownEntry trip; parseCountdownLine("2027-03-01|Trip", trip);
  formatCountdownLine(trip, line, sizeof(line));
  CHECK_EQUAL_TEXT(line, "2027-03-01|Trip", "format one-off");

  // ---- days until
  CalendarDate today = { 2026, 11, 27 };
  CHECK_EQUAL_INT(daysUntil(christmas, today), 28, "Christmas from Thanksgiving");
  CHECK_EQUAL_INT(daysUntil(christmas, CalendarDate{ 2026, 12, 25 }), 0, "it's today");
  CHECK_EQUAL_INT(daysUntil(christmas, CalendarDate{ 2026, 12, 26 }), 364, "yearly rolls to next year");
  CHECK_EQUAL_INT(daysUntil(trip, today), daysBetween(today, CalendarDate{ 2027, 3, 1 }), "one-off");
  CountdownEntry pastEvent; parseCountdownLine("2026-11-01|Halloween party", pastEvent);
  CHECK(daysUntil(pastEvent, today) < 0, "a past one-off is negative");
  CountdownEntry leapBirthday; parseCountdownLine("2024-02-29|Leap birthday|yearly", leapBirthday);
  CalendarDate nextLeap = nextOccurrence(leapBirthday, today);
  CHECK(nextLeap.year == 2027 && nextLeap.month == 2 && nextLeap.day == 28, "Feb 29 in a non-leap year -> Feb 28");
  CalendarDate leapYearDate = nextOccurrence(leapBirthday, CalendarDate{ 2027, 11, 1 });
  CHECK(leapYearDate.year == 2028 && leapYearDate.month == 2 && leapYearDate.day == 29, "Feb 29 in a leap year stays");

  return finishTests("Dates and countdowns");
}
