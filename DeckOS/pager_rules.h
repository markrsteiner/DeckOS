// =====================================================================
//  Pager rules (pure logic, PC-tested in ralph/tests/test_pager_rules.cpp):
//  quiet hours, which sound an app gets, and the notification history file.
// =====================================================================
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>

enum PagerSoundGroup : uint8_t { PAGER_SOUND_MESSAGE, PAGER_SOUND_CALL, PAGER_SOUND_MAIL, PAGER_SOUND_CALENDAR, PAGER_SOUND_OTHER };

// Which sound an app gets: messages, mail, calendar and reminders, and everything else sound different; a call always rings.
static inline PagerSoundGroup pagerSoundGroupForApp(const char* app_identifier, bool is_incoming_call) {
  if (is_incoming_call) return PAGER_SOUND_CALL;
  if (!app_identifier) return PAGER_SOUND_OTHER;
  static const char* const message_apps[] = { "com.apple.MobileSMS", "net.whatsapp.WhatsApp", "org.whispersystems.signal", "ph.telegra.Telegraph", "com.facebook.Messenger", "com.apple.facetime" };
  for (const char* known : message_apps) if (!strcmp(app_identifier, known)) return PAGER_SOUND_MESSAGE;
  if (strstr(app_identifier, "mail") || strstr(app_identifier, "Mail") || strstr(app_identifier, "outlook")) return PAGER_SOUND_MAIL;
  if (!strcmp(app_identifier, "com.apple.mobilecal") || !strcmp(app_identifier, "com.apple.reminders") || strstr(app_identifier, "calendar")) return PAGER_SOUND_CALENDAR;
  return PAGER_SOUND_OTHER;
}

// Minutes after midnight. The quiet time may cross midnight (22:00 to 07:00). Equal start and end means no quiet time.
static inline bool pagerIsQuietTime(bool quiet_hours_on, int minute_of_day, int start_minute, int end_minute) {
  if (!quiet_hours_on || start_minute == end_minute) return false;
  if (start_minute < end_minute) return minute_of_day >= start_minute && minute_of_day < end_minute;
  return minute_of_day >= start_minute || minute_of_day < end_minute;
}

// "22:00-07:00", "22-7" or "9:30 - 17:15" -> minutes after midnight. False when it isn't two times.
static inline bool parseQuietHoursText(const char* text, int* start_minute, int* end_minute) {
  int numbers[4] = { 0, 0, 0, 0 }, count = 0;
  const char* cursor = text;
  int times_found = 0;
  while (*cursor && times_found < 2) {
    while (*cursor && !isdigit((unsigned char)*cursor)) ++cursor;
    if (!*cursor) break;
    int hour = 0, minute = 0;
    while (isdigit((unsigned char)*cursor)) hour = hour * 10 + (*cursor++ - '0');
    if (*cursor == ':') { ++cursor; while (isdigit((unsigned char)*cursor)) minute = minute * 10 + (*cursor++ - '0'); }
    if (hour > 23 || minute > 59) return false;
    numbers[count++] = hour * 60 + minute;
    ++times_found;
  }
  if (times_found != 2) return false;
  *start_minute = numbers[0]; *end_minute = numbers[1];
  return true;
}

// The history file keeps the newest part: returns the offset to keep from, so that what is left is at most max_bytes and starts at a line.
static inline size_t pagerHistoryKeepFrom(const char* text, size_t length, size_t max_bytes) {
  if (length <= max_bytes) return 0;
  size_t start = length - max_bytes;
  while (start < length && text[start - 1] != '\n') ++start;   // never start in the middle of a line
  return start;
}

// "2026-11-27 16:04 | com.apple.MobileSMS | Title | Message\n" on one line (newlines and bars inside the text become spaces).
static inline int pagerHistoryFormatLine(char* out, size_t capacity, const char* date_text, const char* app_identifier, const char* title, const char* message) {
  if (capacity < 8) return 0;
  int written = snprintf(out, capacity, "%s | %s | %s | %s", date_text ? date_text : "", app_identifier ? app_identifier : "", title ? title : "", message ? message : "");
  if (written < 0) written = 0;
  if ((size_t)written > capacity - 2) written = (int)capacity - 2;
  // the separators we added are the first three " | "; inside the text, bars and line breaks must not break the format
  int separators_left = 3;
  for (int index = 0; index < written; ++index) {
    char& character = out[index];
    if (separators_left > 0 && character == '|' && index > 0 && out[index - 1] == ' ' && out[index + 1] == ' ') { --separators_left; continue; }
    if (character == '\n' || character == '\r' || character == '\t' || character == '|') character = ' ';
  }
  out[written] = '\n'; out[written + 1] = 0;
  return written + 1;
}

// "20261127T160412" (from the phone) -> "2026-11-27 16:04"; anything else is copied as it is.
static inline void pagerHistoryDateText(const char* phone_date, char* out, size_t capacity) {
  if (strlen(phone_date) >= 13 && phone_date[8] == 'T') snprintf(out, capacity, "%.4s-%.2s-%.2s %.2s:%.2s", phone_date, phone_date + 4, phone_date + 6, phone_date + 9, phone_date + 11);
  else snprintf(out, capacity, "%s", phone_date);
}
