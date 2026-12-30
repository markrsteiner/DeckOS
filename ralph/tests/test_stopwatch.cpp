// REQUIRES: stopwatch_format.h
// Stopwatch display with hundredths, and the line it saves to /deckos/stopwatch-log.csv.
//
// DeckOS/stopwatch_format.h (plain C++, includes deckos_dates.h):
//   // Under an hour "MM:SS.cc", from an hour "H:MM:SS.cc" (cc = hundredths, cut, not rounded).
//   void formatStopwatchTime(uint32_t elapsedMs, char* text, size_t capacity);
//   struct ClockTime { int hour; int minute; int second; };
//   // The header line of the CSV file:
//   extern const char* const STOPWATCH_LOG_HEADER;   // "start,end,duration,laps,note"
//   // One CSV line (no newline): "2026-11-27 20:30:01,2026-11-27 20:31:05,01:04.32,3,\"note\""
//   // The note is always in quotes, a " inside it becomes "", and newlines/tabs become spaces.
//   // Returns false if it doesn't fit in capacity (then line is empty).
//   bool buildStopwatchLogLine(CalendarDate startDate, ClockTime startTime, CalendarDate endDate, ClockTime endTime,
//                              uint32_t elapsedMs, int lapCount, const char* note, char* line, size_t capacity);
#include "test_support.h"
#include "stopwatch_format.h"

int main() {
  char text[32];
  formatStopwatchTime(0, text, sizeof(text));            CHECK_EQUAL_TEXT(text, "00:00.00", "zero");
  formatStopwatchTime(65439, text, sizeof(text));        CHECK_EQUAL_TEXT(text, "01:05.43", "hundredths are cut, not rounded");
  formatStopwatchTime(3599999, text, sizeof(text));      CHECK_EQUAL_TEXT(text, "59:59.99", "just under an hour");
  formatStopwatchTime(3600000, text, sizeof(text));      CHECK_EQUAL_TEXT(text, "1:00:00.00", "an hour");
  formatStopwatchTime(45296780, text, sizeof(text));     CHECK_EQUAL_TEXT(text, "12:34:56.78", "twelve hours");
  formatStopwatchTime(9, text, sizeof(text));            CHECK_EQUAL_TEXT(text, "00:00.00", "under a hundredth");
  formatStopwatchTime(10, text, sizeof(text));           CHECK_EQUAL_TEXT(text, "00:00.01", "one hundredth");

  CHECK_EQUAL_TEXT(STOPWATCH_LOG_HEADER, "start,end,duration,laps,note", "CSV header");
  char line[160];
  CHECK(buildStopwatchLogLine({ 2026, 11, 27 }, { 20, 30, 1 }, { 2026, 11, 27 }, { 20, 31, 5 }, 64320, 3, "Plank", line, sizeof(line)), "build line");
  CHECK_EQUAL_TEXT(line, "2026-11-27 20:30:01,2026-11-27 20:31:05,01:04.32,3,\"Plank\"", "CSV line");
  CHECK(buildStopwatchLogLine({ 2026, 12, 31 }, { 23, 59, 50 }, { 2027, 1, 1 }, { 0, 0, 10 }, 20000, 0, "", line, sizeof(line)), "empty note");
  CHECK_EQUAL_TEXT(line, "2026-12-31 23:59:50,2027-01-01 00:00:10,00:20.00,0,\"\"", "across midnight, empty note");
  CHECK(buildStopwatchLogLine({ 2026, 11, 27 }, { 9, 5, 0 }, { 2026, 11, 27 }, { 9, 6, 0 }, 60000, 1, "say \"hi\"\nthen go", line, sizeof(line)), "quotes and newline");
  CHECK_EQUAL_TEXT(line, "2026-11-27 09:05:00,2026-11-27 09:06:00,01:00.00,1,\"say \"\"hi\"\" then go\"", "quotes doubled, newline to space");
  char tiny[20];
  CHECK(!buildStopwatchLogLine({ 2026, 11, 27 }, { 9, 5, 0 }, { 2026, 11, 27 }, { 9, 6, 0 }, 60000, 1, "x", tiny, sizeof(tiny)), "too small fails");
  CHECK_EQUAL_TEXT(tiny, "", "and leaves it empty");

  return finishTests("Stopwatch");
}
