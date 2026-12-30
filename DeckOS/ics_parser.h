// =====================================================================
//  Calendar (ICS) reader for reminders. Pure logic, PC-tested in ralph/tests/test_ics_parser.cpp.
//  It is fed the file one character at a time (no whole-file buffer), keeps one event's fields in a few small
//  fixed buffers, and writes the events that happen inside a time window into a small fixed list.
//  Handles: line folding, UTC ("Z"), floating and TZID times (a TZID other than the home zone is read as home time,
//  the one known limit), all-day dates, and RRULE FREQ=DAILY/WEEKLY/MONTHLY/YEARLY with INTERVAL, BYDAY, UNTIL.
//  Not handled: COUNT, EXDATE, edited single occurrences (RECURRENCE-ID); cancelled events are skipped.
// =====================================================================
#pragma once
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <time.h>

struct CalendarReminder {
  int64_t start_epoch = 0;     // UTC; for an all-day event, 08:00 home time that day
  bool all_day = false;
  char title[64] = "";
};

// Home time: the conversion between a local date and time and UTC (the device uses its time zone; the PC test a fixed offset).
struct IcsHomeZone {
  int64_t (*local_to_epoch)(int year, int month, int day, int hour, int minute) = nullptr;
};

static inline int64_t icsDaysFromCivil(int y, int m, int d) {   // days since 1970-01-01 (proleptic Gregorian)
  y -= m <= 2;
  int64_t era = (y >= 0 ? y : y - 399) / 400;
  int yoe = (int)(y - era * 400);
  int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + doe - 719468;
}
static inline int icsWeekday(int y, int m, int d) { int64_t days = icsDaysFromCivil(y, m, d); return (int)(((days % 7) + 11) % 7); }   // 0 = Sunday
static inline void icsCivilFromDays(int64_t z, int* y, int* m, int* d) {
  z += 719468;
  int64_t era = (z >= 0 ? z : z - 146096) / 146097;
  int doe = (int)(z - era * 146097);
  int yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  int64_t year = yoe + era * 400;
  int doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  int mp = (5 * doy + 2) / 153;
  *d = doy - (153 * mp + 2) / 5 + 1;
  *m = mp + (mp < 10 ? 3 : -9);
  *y = (int)(year + (*m <= 2));
}

enum IcsFrequency : uint8_t { ICS_ONCE, ICS_DAILY, ICS_WEEKLY, ICS_MONTHLY, ICS_YEARLY };

struct IcsEvent {   // one VEVENT while it is being read
  bool has_start = false, start_is_utc = false, all_day = false, cancelled = false;
  int year = 0, month = 0, day = 0, hour = 0, minute = 0;
  IcsFrequency frequency = ICS_ONCE;
  int interval = 1;
  uint8_t by_day_mask = 0;          // bit 0 = Sunday
  bool has_until = false;
  int until_year = 0, until_month = 0, until_day = 0;
  char title[64] = "";
};

class IcsReader {
 public:
  static const int MAX_RESULTS = 16;
  CalendarReminder results[MAX_RESULTS];
  int result_count = 0;
  bool results_overflowed = false;
  int events_read = 0;

  void begin(const IcsHomeZone& zone, int64_t window_start_epoch, int64_t window_end_epoch) {
    zone_ = zone; window_start_ = window_start_epoch; window_end_ = window_end_epoch;
    result_count = 0; results_overflowed = false; events_read = 0;
    line_length_ = 0; pending_cr_ = false; in_event_ = false; skipping_fold_check_ = false;
  }

  // Feed characters in order. Lines are unfolded: a line starting with a space or tab continues the previous one.
  void feed(char character) {
    if (character == '\r') return;
    if (character == '\n') { newline_seen_ = true; return; }
    if (newline_seen_) {
      newline_seen_ = false;
      if (character == ' ' || character == '\t') { /* folded: continue the line, dropping the fold space */ return; }
      finishLine();
      line_length_ = 0;
    }
    if (line_length_ < LINE_CAPACITY - 1) line_[line_length_++] = character;
  }

  void end() { if (line_length_) finishLine(); line_length_ = 0; }

 private:
  static const int LINE_CAPACITY = 200;
  char line_[LINE_CAPACITY];
  int line_length_ = 0;
  bool pending_cr_ = false, newline_seen_ = false, in_event_ = false, skipping_fold_check_ = false;
  IcsHomeZone zone_;
  int64_t window_start_ = 0, window_end_ = 0;
  IcsEvent event_;

  static bool startsWithIgnoreCase(const char* text, const char* prefix) {
    while (*prefix) { if (toupper((unsigned char)*text) != toupper((unsigned char)*prefix)) return false; ++text; ++prefix; }
    return true;
  }
  static int readDigits(const char* text, int count) {
    int value = 0;
    for (int index = 0; index < count; ++index) { if (!isdigit((unsigned char)text[index])) return -1; value = value * 10 + (text[index] - '0'); }
    return value;
  }

  // One after the other: a date that breaks off ends the text, and nothing after that may be looked at.
  static bool readDate(const char* text, int& year, int& month, int& day) {
    return (year = readDigits(text, 4)) >= 0 && (month = readDigits(text + 4, 2)) >= 1 && month <= 12 && (day = readDigits(text + 6, 2)) >= 1 && day <= 31;
  }

  void parseDateTime(const char* value, bool date_only) {
    int year = 0, month = 0, day = 0;
    if (!readDate(value, year, month, day)) return;
    event_.year = year; event_.month = month; event_.day = day;
    event_.all_day = date_only;
    if (!date_only) {
      if (value[8] != 'T') return;
      int hour = readDigits(value + 9, 2), minute = hour < 0 ? -1 : readDigits(value + 11, 2);
      if (hour < 0 || minute < 0) return;
      event_.hour = hour; event_.minute = minute;
      size_t length = strlen(value);
      event_.start_is_utc = length >= 16 && (value[15] == 'Z' || value[15] == 'z');
    } else { event_.hour = 8; event_.minute = 0; }
    event_.has_start = true;
  }

  void parseRule(const char* rule) {
    char copy[110];
    strncpy(copy, rule, sizeof(copy) - 1); copy[sizeof(copy) - 1] = 0;
    for (char* part = strtok(copy, ";"); part; part = strtok(nullptr, ";")) {
      if (startsWithIgnoreCase(part, "FREQ=")) {
        const char* value = part + 5;
        event_.frequency = startsWithIgnoreCase(value, "DAILY") ? ICS_DAILY : startsWithIgnoreCase(value, "WEEKLY") ? ICS_WEEKLY :
                           startsWithIgnoreCase(value, "MONTHLY") ? ICS_MONTHLY : startsWithIgnoreCase(value, "YEARLY") ? ICS_YEARLY : ICS_ONCE;
      } else if (startsWithIgnoreCase(part, "INTERVAL=")) {
        event_.interval = maxInt(1, atoi(part + 9));
      } else if (startsWithIgnoreCase(part, "BYDAY=")) {
        static const char* const names[7] = { "SU", "MO", "TU", "WE", "TH", "FR", "SA" };
        for (const char* cursor = part + 6; *cursor; ++cursor)
          for (int weekday = 0; weekday < 7; ++weekday)
            if (toupper((unsigned char)cursor[0]) == names[weekday][0] && toupper((unsigned char)cursor[1]) == names[weekday][1]) event_.by_day_mask |= 1 << weekday;
      } else if (startsWithIgnoreCase(part, "UNTIL=")) {
        int year = 0, month = 0, day = 0;
        if (readDate(part + 6, year, month, day)) { event_.has_until = true; event_.until_year = year; event_.until_month = month; event_.until_day = day; }
      }
    }
  }

  static int maxInt(int a, int b) { return a > b ? a : b; }

  void finishLine() {
    line_[line_length_] = 0;
    if (!strcmp(line_, "BEGIN:VEVENT")) { event_ = IcsEvent(); in_event_ = true; return; }
    if (!strcmp(line_, "END:VEVENT")) { if (in_event_) finishEvent(); in_event_ = false; return; }
    if (!in_event_) return;
    char* colon = strchr(line_, ':');
    if (!colon) return;
    *colon = 0;
    const char* name = line_;
    const char* value = colon + 1;
    if (startsWithIgnoreCase(name, "DTSTART")) parseDateTime(value, strstr(name, "VALUE=DATE") && !strstr(name, "VALUE=DATE-TIME"));
    else if (startsWithIgnoreCase(name, "SUMMARY")) {
      size_t out = 0;
      for (const char* cursor = value; *cursor && out < sizeof(event_.title) - 1; ++cursor) {
        if (*cursor == '\\' && cursor[1]) { ++cursor; if (*cursor == 'n' || *cursor == 'N') { event_.title[out++] = ' '; continue; } }
        event_.title[out++] = *cursor;
      }
      event_.title[out] = 0;
    } else if (startsWithIgnoreCase(name, "RRULE")) parseRule(value);
    else if (startsWithIgnoreCase(name, "STATUS") && startsWithIgnoreCase(value, "CANCELLED")) event_.cancelled = true;
  }

  int64_t startEpochOn(int year, int month, int day) const {
    if (event_.start_is_utc) {   // a UTC time keeps its UTC moment; for a repeat, the same UTC time on that date
      return icsDaysFromCivil(year, month, day) * 86400LL + event_.hour * 3600 + event_.minute * 60;
    }
    return zone_.local_to_epoch ? zone_.local_to_epoch(year, month, day, event_.hour, event_.minute) : 0;
  }

  void addIfInWindow(int year, int month, int day) {
    int64_t start = startEpochOn(year, month, day);
    if (start < window_start_ || start >= window_end_) return;
    if (result_count >= MAX_RESULTS) { results_overflowed = true; return; }
    CalendarReminder& reminder = results[result_count++];
    reminder.start_epoch = start; reminder.all_day = event_.all_day;
    strncpy(reminder.title, event_.title[0] ? event_.title : "(no title)", sizeof(reminder.title) - 1);
    reminder.title[sizeof(reminder.title) - 1] = 0;
  }

  void finishEvent() {
    if (!event_.has_start || event_.cancelled) return;
    ++events_read;
    // the dates worth checking: every calendar day touching the window (one extra either side for time zone slack)
    int64_t first_day = window_start_ / 86400 - 1, last_day = window_end_ / 86400 + 1;
    int64_t start_day = icsDaysFromCivil(event_.year, event_.month, event_.day);
    if (event_.frequency == ICS_ONCE) {
      for (int64_t day = first_day; day <= last_day; ++day) if (day == start_day) addIfInWindow(event_.year, event_.month, event_.day);
      return;
    }
    int64_t until_day = event_.has_until ? icsDaysFromCivil(event_.until_year, event_.until_month, event_.until_day) : INT64_MAX;
    for (int64_t day = first_day; day <= last_day; ++day) {
      if (day < start_day || day > until_day) continue;
      int year, month, date;
      icsCivilFromDays(day, &year, &month, &date);
      bool happens = false;
      switch (event_.frequency) {
        case ICS_DAILY: happens = (day - start_day) % event_.interval == 0; break;
        case ICS_WEEKLY: {
          int weekday = icsWeekday(year, month, date);
          uint8_t mask = event_.by_day_mask ? event_.by_day_mask : (1 << icsWeekday(event_.year, event_.month, event_.day));
          int64_t weeks_apart = ((day - (weekday)) - (start_day - icsWeekday(event_.year, event_.month, event_.day))) / 7;   // whole weeks, weeks start on Sunday
          happens = (mask >> weekday & 1) && weeks_apart % event_.interval == 0;
          break;
        }
        case ICS_MONTHLY: {
          int months_apart = (year - event_.year) * 12 + (month - event_.month);
          happens = date == event_.day && months_apart >= 0 && months_apart % event_.interval == 0;
          break;
        }
        case ICS_YEARLY: happens = month == event_.month && date == event_.day && (year - event_.year) % event_.interval == 0; break;
        default: break;
      }
      if (happens) addIfInWindow(year, month, date);
    }
  }
};
