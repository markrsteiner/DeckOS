// =====================================================================
//  DAYS UNTIL: countdown entries, one per line in /deckos/countdowns.txt:
//    2026-12-25|Christmas|yearly
//    2027-03-01|Trip to Japan
//  Plain C++ so ralph/tests can build it on the PC.
// =====================================================================
#pragma once
#include <string.h>
#include <ctype.h>
#include "deckos_dates.h"

struct CountdownEntry { CalendarDate date; char name[40]; bool yearly; };

namespace countdown_detail {
  // Copies [start, end) without spaces around it into target (capacity includes the terminator).
  inline void copyTrimmed(const char* start, const char* end, char* target, size_t capacity) {
    while (start < end && isspace((unsigned char)*start)) start++;
    while (end > start && isspace((unsigned char)end[-1])) end--;
    size_t length = (size_t)(end - start);
    if (length > capacity - 1) length = capacity - 1;
    memcpy(target, start, length);
    target[length] = 0;
  }
}

// "YYYY-MM-DD|Name" or "YYYY-MM-DD|Name|yearly". Blank lines, # comments and lines without a name give false.
inline bool parseCountdownLine(const char* line, CountdownEntry& entry) {
  if (!line) return false;
  const char* lineEnd = line + strlen(line);
  while (lineEnd > line && (lineEnd[-1] == '\n' || lineEnd[-1] == '\r')) lineEnd--;
  const char* firstBar = (const char*)memchr(line, '|', (size_t)(lineEnd - line));
  if (!firstBar) return false;
  char dateText[16];
  countdown_detail::copyTrimmed(line, firstBar, dateText, sizeof(dateText));
  if (dateText[0] == '#') return false;
  CalendarDate date;
  if (!parseIsoDate(dateText, date)) return false;
  const char* nameStart = firstBar + 1;
  const char* secondBar = (const char*)memchr(nameStart, '|', (size_t)(lineEnd - nameStart));
  char name[sizeof(entry.name)];
  countdown_detail::copyTrimmed(nameStart, secondBar ? secondBar : lineEnd, name, sizeof(name));
  if (!name[0]) return false;
  bool yearly = false;
  if (secondBar) {
    char flagText[16];
    countdown_detail::copyTrimmed(secondBar + 1, lineEnd, flagText, sizeof(flagText));
    for (char* character = flagText; *character; ++character) *character = (char)tolower((unsigned char)*character);
    yearly = strcmp(flagText, "yearly") == 0;
  }
  entry.date = date;
  memcpy(entry.name, name, sizeof(entry.name));
  entry.yearly = yearly;
  return true;
}

// The line to save (no newline).
inline void formatCountdownLine(const CountdownEntry& entry, char* line, size_t capacity) {
  snprintf(line, capacity, "%04d-%02d-%02d|%s%s", entry.date.year, entry.date.month, entry.date.day, entry.name, entry.yearly ? "|yearly" : "");
}

// When it next happens. Yearly entries: this year's date unless it has passed (today counts), else next year's.
// Feb 29 in a non-leap year becomes Feb 28.
inline CalendarDate nextOccurrence(const CountdownEntry& entry, CalendarDate today) {
  if (!entry.yearly) return entry.date;
  auto inYear = [&](int year) {
    int day = entry.date.day;
    int lastDay = daysInMonth(year, entry.date.month);
    if (day > lastDay) day = lastDay;
    return CalendarDate{ year, entry.date.month, day };
  };
  CalendarDate thisYear = inYear(today.year);
  return daysBetween(today, thisYear) >= 0 ? thisYear : inYear(today.year + 1);
}

// 0 = today, negative = a one-off date that has passed.
inline int daysUntil(const CountdownEntry& entry, CalendarDate today) { return daysBetween(today, nextOccurrence(entry, today)); }
