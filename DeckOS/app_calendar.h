// =====================================================================
//  Calendar reminders. A private calendar link (ICS) is kept as line 1 of /deckos/calendar.txt and is never logged or shown.
//  Every 30 minutes, when it is quiet (Wi-Fi up, screen awake and idle, no audio playing, enough free memory), the file is read as it
//  streams in (ics_parser.h: no whole-file buffer) and the next 48 hours of events are kept in a 16-slot list. Settings >
//  CALENDAR ALERT sets how many minutes ahead the ding comes (a full-screen CALENDAR alert like the timer's).
// =====================================================================
#pragma once
#include "core.h"
#include "ics_parser.h"
#include "web_fetch.h"
#include "background_alerts.h"

static const char* CALENDAR_FILE = "/deckos/calendar.txt";
static const uint32_t CALENDAR_POLL_EVERY_MS = 30UL * 60 * 1000, CALENDAR_RETRY_MS = 5UL * 60 * 1000;
static const uint32_t CALENDAR_READ_LIMIT_BYTES = 4UL * 1024 * 1024, CALENDAR_READ_LIMIT_MS = 90UL * 1000;

struct CalendarPoll { WebFetch fetch; IcsReader reader; uint32_t startedMs = 0, bytesRead = 0; };
CalendarPoll* calendarPoll = nullptr;
CalendarReminder upcomingReminders[IcsReader::MAX_RESULTS];
int upcomingReminderCount = 0;
int64_t remindedStartEpochs[IcsReader::MAX_RESULTS * 2];
int remindedCount = 0;
char calendarStatusText[48] = "";   // what the last poll did (no link in it)

int64_t calendarLocalToEpoch(int year, int month, int day, int hour, int minute) {
  struct tm wanted = {};
  wanted.tm_year = year - 1900; wanted.tm_mon = month - 1; wanted.tm_mday = day; wanted.tm_hour = hour; wanted.tm_min = minute; wanted.tm_isdst = -1;
  return (int64_t)mktime(&wanted);
}

bool readCalendarLink(String& link) {
  if (!sdCardMounted) return false;
  File file = SD.open(CALENDAR_FILE, FILE_READ);
  if (!file) return false;
  link = "";
  while (file.available() && !link.length()) {
    String line = file.readStringUntil('\n');
    line.trim();
    if (line.length() && line[0] != '#') link = line;
  }
  file.close();
  return link.startsWith("http://") || link.startsWith("https://");
}

void formatReminderText(const CalendarReminder& reminder, char* out, size_t capacity) {
  time_t startTime = (time_t)reminder.start_epoch;
  struct tm local;
  localtime_r(&startTime, &local);
  int hour12 = local.tm_hour % 12 == 0 ? 12 : local.tm_hour % 12;
  if (reminder.all_day) snprintf(out, capacity, "Today: %s", reminder.title);
  else snprintf(out, capacity, "%d:%02d%c %s", hour12, local.tm_min, local.tm_hour < 12 ? 'a' : 'p', reminder.title);
}

static void finishCalendarPoll(bool succeeded, const char* why) {
  if (calendarPoll) {
    if (succeeded) {
      calendarPoll->reader.end();
      // keep the events in start order; the reminded list says which already buzzed
      CalendarReminder* found = calendarPoll->reader.results;
      int count = calendarPoll->reader.result_count;
      for (int a = 1; a < count; ++a) for (int b = a; b > 0 && found[b].start_epoch < found[b - 1].start_epoch; --b) { CalendarReminder swap = found[b]; found[b] = found[b - 1]; found[b - 1] = swap; }
      for (int index = 0; index < count; ++index) upcomingReminders[index] = found[index];
      upcomingReminderCount = count;
      snprintf(calendarStatusText, sizeof(calendarStatusText), "%d events read, %d coming up%s", calendarPoll->reader.events_read, count, calendarPoll->reader.results_overflowed ? " (more than 16)" : "");
      logf(LEVEL_INFO, "CALENDAR", "%s, %lu KB in %lu ms, %luK free after", calendarStatusText, (unsigned long)(calendarPoll->bytesRead / 1024),
           (unsigned long)(millis() - calendarPoll->startedMs), (unsigned long)(ESP.getFreeHeap() / 1024));
    } else {
      snprintf(calendarStatusText, sizeof(calendarStatusText), "%s", why);
      logf(LEVEL_WARN, "CALENDAR", "poll failed: %s", why);
    }
    calendarPoll->fetch.close();
    delete calendarPoll;
    calendarPoll = nullptr;
  }
  calendarNextPollMs = millis() + (succeeded ? CALENDAR_POLL_EVERY_MS : CALENDAR_RETRY_MS);
}

static bool calendarIsQuietEnoughToPoll() {
  return WiFi.status() == WL_CONNECTED && !audioEngineRunning() && !displayTimedOut && !screenDimmed &&
         millis() - lastDisplayInputMs > 4000 && !backgroundAlertShowing.load() &&
         ESP.getFreeHeap() >= 100 * 1024 && heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) >= 60 * 1024;
}

static void startCalendarPoll() {
  String link;
  if (!readCalendarLink(link)) { calendarNextPollMs = millis() + CALENDAR_RETRY_MS; snprintf(calendarStatusText, sizeof(calendarStatusText), "no usable link in calendar.txt"); return; }
  calendarPoll = new (std::nothrow) CalendarPoll();
  if (!calendarPoll) { calendarNextPollMs = millis() + CALENDAR_RETRY_MS; return; }
  calendarPoll->fetch.hideUrlInLogs = true;
  calendarPoll->startedMs = millis();
  time_t now = time(nullptr);
  IcsHomeZone zone; zone.local_to_epoch = calendarLocalToEpoch;
  calendarPoll->reader.begin(zone, (int64_t)now - 60, (int64_t)now + 48 * 3600);
  if (!calendarPoll->fetch.open(link, 10000)) { finishCalendarPoll(false, calendarPoll->fetch.errorText.c_str()); return; }
}

static void readCalendarChunk() {
  Stream* stream = calendarPoll->fetch.stream();
  if (!stream) { finishCalendarPoll(false, "no data stream"); return; }
  uint8_t chunk[512];
  for (int round = 0; round < 12; ++round) {
    int available = stream->available();
    if (available <= 0) break;
    int got = stream->readBytes(chunk, min(available, (int)sizeof(chunk)));
    for (int index = 0; index < got; ++index) calendarPoll->reader.feed((char)chunk[index]);
    calendarPoll->bytesRead += got;
  }
  bool finished = !calendarPoll->fetch.stillConnected() && stream->available() <= 0;
  if (finished || calendarPoll->bytesRead >= CALENDAR_READ_LIMIT_BYTES) finishCalendarPoll(true, "");
  else if (millis() - calendarPoll->startedMs > CALENDAR_READ_LIMIT_MS) finishCalendarPoll(calendarPoll->bytesRead > 20000, "read took too long");
}

// Called from every screen's frame (the background hook): cheap unless it is time to poll or to ding.
void serviceCalendarReminders() {
  if (!calendarLeadMinutes) { if (calendarPoll) finishCalendarPoll(false, "turned off"); return; }
  if (calendarPoll) { readCalendarChunk(); return; }
  static uint32_t lastCheckMs = 0;
  uint32_t nowMs = millis();
  if (nowMs - lastCheckMs < 1000) return;
  lastCheckMs = nowMs;
  time_t now = time(nullptr);
  if (now < FIRST_VALID_CLOCK_EPOCH) return;

  // ding for events that start within the lead time (all-day events at their 08:00)
  for (int index = 0; index < upcomingReminderCount; ++index) {
    const CalendarReminder& reminder = upcomingReminders[index];
    int64_t dingFrom = reminder.start_epoch - (reminder.all_day ? 0 : calendarLeadMinutes * 60LL);
    if (now < dingFrom || now >= reminder.start_epoch + (reminder.all_day ? 3600 : 0)) continue;
    bool already = false;
    for (int seen = 0; seen < remindedCount; ++seen) if (remindedStartEpochs[seen] == reminder.start_epoch) already = true;
    if (already) continue;
    if (remindedCount >= (int)(sizeof(remindedStartEpochs) / sizeof(remindedStartEpochs[0]))) { memmove(remindedStartEpochs, remindedStartEpochs + 1, sizeof(remindedStartEpochs) - sizeof(int64_t)); --remindedCount; }
    remindedStartEpochs[remindedCount++] = reminder.start_epoch;
    formatReminderText(reminder, calendarAlertText, sizeof(calendarAlertText));
    pendingBackgroundAlerts |= BACKGROUND_CALENDAR;
    logf(LEVEL_INFO, "CALENDAR", "reminder due");
    break;   // one at a time; the next one is found a second later
  }
  if (nowMs >= calendarNextPollMs && calendarIsQuietEnoughToPoll()) startCalendarPoll();
}
