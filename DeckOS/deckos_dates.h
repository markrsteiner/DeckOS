// =====================================================================
//  Calendar math (DAYS UNTIL, the alarm's weekdays, stopwatch log dates).
//  Plain C++ so ralph/tests can build it on the PC.
// =====================================================================
#pragma once
#include <stdint.h>
#include <stdio.h>

struct CalendarDate { int year; int month; int day; };   // month 1-12, day 1-31

inline bool isLeapYear(int year) { return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0; }

inline int daysInMonth(int year, int month) {
  static const int monthLengths[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
  if (month < 1 || month > 12) return 0;
  return month == 2 && isLeapYear(year) ? 29 : monthLengths[month - 1];
}

// Days since 1970-01-01 (Howard Hinnant's days_from_civil). Only differences matter.
inline long dayNumber(CalendarDate date) {
  int year = date.year - (date.month <= 2 ? 1 : 0);
  long era = (year >= 0 ? year : year - 399) / 400;
  long yearOfEra = year - era * 400;
  long dayOfYear = (153L * (date.month + (date.month > 2 ? -3 : 9)) + 2) / 5 + date.day - 1;
  long dayOfEra = yearOfEra * 365 + yearOfEra / 4 - yearOfEra / 100 + dayOfYear;
  return era * 146097 + dayOfEra - 719468;
}

inline int daysBetween(CalendarDate from, CalendarDate to) { return (int)(dayNumber(to) - dayNumber(from)); }

// 0 = Sunday ... 6 = Saturday (1970-01-01 was a Thursday).
inline int dayOfWeek(CalendarDate date) {
  long days = dayNumber(date);
  return (int)((days % 7 + 7 + 4) % 7);
}

// "2026-12-25" -> true. Rejects anything that isn't a real date.
inline bool parseIsoDate(const char* text, CalendarDate& date) {
  if (!text) return false;
  int year = 0, month = 0, day = 0, consumed = 0;
  if (sscanf(text, "%4d-%2d-%2d%n", &year, &month, &day, &consumed) != 3 || consumed != 10) return false;
  if (year < 1900 || year > 2999 || month < 1 || month > 12 || day < 1 || day > daysInMonth(year, month)) return false;
  date = { year, month, day };
  return true;
}
