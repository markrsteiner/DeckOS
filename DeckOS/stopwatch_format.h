// =====================================================================
//  Stopwatch: the hundredths display, and the CSV line each saved run adds
//  to /deckos/stopwatch-log.csv. Plain C++ so ralph/tests can build it.
// =====================================================================
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "deckos_dates.h"

struct ClockTime { int hour; int minute; int second; };

// Under an hour "MM:SS.cc", from an hour "H:MM:SS.cc". Hundredths are cut, not rounded.
inline void formatStopwatchTime(uint32_t elapsedMs, char* text, size_t capacity) {
  uint32_t hundredths = (elapsedMs / 10) % 100;
  uint32_t totalSeconds = elapsedMs / 1000;
  uint32_t seconds = totalSeconds % 60, minutes = (totalSeconds / 60) % 60, hours = totalSeconds / 3600;
  if (hours) snprintf(text, capacity, "%lu:%02lu:%02lu.%02lu", (unsigned long)hours, (unsigned long)minutes, (unsigned long)seconds, (unsigned long)hundredths);
  else snprintf(text, capacity, "%02lu:%02lu.%02lu", (unsigned long)minutes, (unsigned long)seconds, (unsigned long)hundredths);
}

static const char* const STOPWATCH_LOG_HEADER = "start,end,duration,laps,note";

inline void formatStopwatchTimestamp(CalendarDate date, ClockTime time, char* text, size_t capacity) {
  if (!date.year) { if (capacity) text[0] = 0; return; }
  snprintf(text, capacity, "%04d-%02d-%02d %02d:%02d:%02d", date.year, date.month, date.day, time.hour, time.minute, time.second);
}

// "2026-11-27 20:30:01,2026-11-27 20:31:05,01:04.32,3,"note"". The note is always quoted, " becomes "",
// newlines and tabs become spaces. False (and an empty line) if it doesn't fit.
inline bool buildStopwatchLogLine(CalendarDate startDate, ClockTime startTime, CalendarDate endDate, ClockTime endTime,
                                  uint32_t elapsedMs, int lapCount, const char* note, char* line, size_t capacity) {
  if (!line || capacity == 0) return false;
  line[0] = 0;
  char duration[20];
  formatStopwatchTime(elapsedMs, duration, sizeof(duration));
  char startTimestamp[24], endTimestamp[24];
  formatStopwatchTimestamp(startDate, startTime, startTimestamp, sizeof(startTimestamp));
  formatStopwatchTimestamp(endDate, endTime, endTimestamp, sizeof(endTimestamp));
  int written = snprintf(line, capacity, "%s,%s,%s,%d,\"", startTimestamp, endTimestamp, duration, lapCount);
  if (written < 0 || (size_t)written >= capacity) { line[0] = 0; return false; }
  size_t position = (size_t)written;
  for (const char* character = note ? note : ""; *character; ++character) {
    char value = *character;
    if (value == '\n' || value == '\r' || value == '\t') value = ' ';
    size_t needed = value == '"' ? 2 : 1;
    if (position + needed + 2 > capacity) { line[0] = 0; return false; }   // room for the closing quote + terminator
    if (value == '"') line[position++] = '"';
    line[position++] = value;
  }
  if (position + 2 > capacity) { line[0] = 0; return false; }
  line[position++] = '"';
  line[position] = 0;
  return true;
}
