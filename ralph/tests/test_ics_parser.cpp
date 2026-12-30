// REQUIRES: ics_parser.h
// The calendar reader. Home zone in the tests is a fixed UTC-5.
#include "test_support.h"
#include "ics_parser.h"
#include <string>

static int64_t homeLocalToEpoch(int year, int month, int day, int hour, int minute) {
  return icsDaysFromCivil(year, month, day) * 86400LL + hour * 3600 + minute * 60 + 5 * 3600;
}
static int64_t at(int y, int m, int d, int h, int mi) { return homeLocalToEpoch(y, m, d, h, mi); }

static IcsReader read(const std::string& text, int64_t now_epoch) {
  IcsReader reader;
  IcsHomeZone zone; zone.local_to_epoch = homeLocalToEpoch;
  reader.begin(zone, now_epoch, now_epoch + 48 * 3600);
  for (char c : text) reader.feed(c);
  reader.end();
  return reader;
}
static std::string event(const std::string& lines) { return "BEGIN:VCALENDAR\r\nVERSION:2.0\r\nBEGIN:VEVENT\r\n" + lines + "END:VEVENT\r\nEND:VCALENDAR\r\n"; }

int main() {
  const int64_t now = at(2026, 12, 2, 12, 0);   // Wednesday noon, home time

  CHECK(icsWeekday(2026, 12, 2) == 3 && icsWeekday(1970, 1, 1) == 4 && icsWeekday(2024, 2, 29) == 4, "weekday helper (Wed, Thu, Thu)");
  int y, m, d; icsCivilFromDays(icsDaysFromCivil(2026, 12, 2), &y, &m, &d);
  CHECK(y == 2026 && m == 12 && d == 2, "civil date round trip");

  IcsReader r = read(event("DTSTART:20261202T203000Z\r\nSUMMARY:Dentist\r\n"), now);
  // the end date breaks off right where the reader's copy of the rule ends: nothing after that may be looked at (seen by the memory checker)
  for (int year = 1; year <= 4; ++year) read(event(("DTSTART:20261202T203000Z\r\nRRULE:FREQ=DAILY;" + std::string(size_t(109 - 11 - 6 - year), ';') + "UNTIL=" + std::string("2026").substr(0, year) + "\r\n").c_str()), now);
  CHECK(r.result_count == 1 && r.results[0].start_epoch == at(2026, 12, 2, 15, 30) && !strcmp(r.results[0].title, "Dentist"), "a UTC event (20:30Z = 15:30 home)");

  r = read(event("DTSTART:20261203T090000\r\nSUMMARY:Floating\r\n"), now);
  CHECK(r.result_count == 1 && r.results[0].start_epoch == at(2026, 12, 3, 9, 0), "a floating time is home time");
  r = read(event("DTSTART;TZID=America/New_York:20261203T090000\r\nSUMMARY:Zoned\r\n"), now);
  CHECK(r.result_count == 1 && r.results[0].start_epoch == at(2026, 12, 3, 9, 0), "a TZID time is read as home time");

  r = read(event("DTSTART;VALUE=DATE:20261203\r\nSUMMARY:Birthday\r\n"), now);
  CHECK(r.result_count == 1 && r.results[0].all_day && r.results[0].start_epoch == at(2026, 12, 3, 8, 0), "an all-day event is 08:00 home time");

  r = read(event("DTSTART:20261203T100000Z\r\nSUMMARY:Team stand\r\n up meeting\r\n"), now);
  CHECK(r.result_count == 1 && !strcmp(r.results[0].title, "Team standup meeting"), "a folded line is joined");
  r = read(event("DTSTART:20261203T100000Z\r\nSUMMARY:Lunch\\, then\\nwalk\r\n"), now);
  CHECK_EQUAL_TEXT(r.results[0].title, "Lunch, then walk", "escapes in the title");
  r = read(event("DTSTART:20261203T100000Z\nSUMMARY:LF only\n"), now);
  CHECK(r.result_count == 1 && !strcmp(r.results[0].title, "LF only"), "plain LF line endings");

  r = read(event("DTSTART:20261201T070000\r\nRRULE:FREQ=DAILY\r\nSUMMARY:Daily\r\n"), now);
  CHECK(r.result_count == 2 && r.results[0].start_epoch == at(2026, 12, 3, 7, 0) && r.results[1].start_epoch == at(2026, 12, 4, 7, 0), "daily: tomorrow 07:00 and the day after (today's 07:00 has passed)");
  r = read(event("DTSTART:20261101T070000\r\nRRULE:FREQ=DAILY;INTERVAL=2\r\nSUMMARY:Every other\r\n"), now);
  CHECK(r.result_count == 1 && r.results[0].start_epoch == at(2026, 12, 3, 7, 0), "daily every 2: Dec 3 is 32 days after Nov 1 (Dec 4 is 33, so it is skipped)");

  r = read(event("DTSTART:20261102T180000\r\nRRULE:FREQ=WEEKLY;BYDAY=MO,WE\r\nSUMMARY:Class\r\n"), now);
  CHECK(r.result_count == 1 && r.results[0].start_epoch == at(2026, 12, 2, 18, 0), "weekly Mon+Wed: tonight (Wed)");
  r = read(event("DTSTART:20261102T180000\r\nRRULE:FREQ=WEEKLY;INTERVAL=2;BYDAY=WE\r\nSUMMARY:Biweekly\r\n"), now);
  CHECK(r.result_count == 1, "every 2 weeks: this is an on-week");
  r = read(event("DTSTART:20261102T180000\r\nRRULE:FREQ=WEEKLY;INTERVAL=3;BYDAY=WE\r\nSUMMARY:Triweekly\r\n"), now);
  CHECK(r.result_count == 0, "every 3 weeks: this is an off-week");
  r = read(event("DTSTART:20261104T180000\r\nRRULE:FREQ=WEEKLY\r\nSUMMARY:Weekly Wednesday\r\n"), now);
  CHECK(r.result_count == 1 && r.results[0].start_epoch == at(2026, 12, 2, 18, 0), "weekly without BYDAY uses the start's weekday");

  r = read(event("DTSTART:20261003T100000\r\nRRULE:FREQ=MONTHLY\r\nSUMMARY:Monthly\r\n"), now);
  CHECK(r.result_count == 1 && r.results[0].start_epoch == at(2026, 12, 3, 10, 0), "monthly on the 3rd");
  r = read(event("DTSTART:20261003T100000\r\nRRULE:FREQ=MONTHLY;INTERVAL=2\r\nSUMMARY:Bimonthly\r\n"), now);
  CHECK(r.result_count == 1, "every 2 months from October hits December");
  r = read(event("DTSTART:20261103T100000\r\nRRULE:FREQ=MONTHLY;INTERVAL=2\r\nSUMMARY:Off month\r\n"), now);
  CHECK(r.result_count == 0, "every 2 months from November skips December");
  r = read(event("DTSTART:20201203T093000\r\nRRULE:FREQ=YEARLY\r\nSUMMARY:Anniversary\r\n"), now);
  CHECK(r.result_count == 1 && r.results[0].start_epoch == at(2026, 12, 3, 9, 30), "yearly");

  r = read(event("DTSTART:20261101T070000\r\nRRULE:FREQ=DAILY;UNTIL=20261201T070000Z\r\nSUMMARY:Ended\r\n"), now);
  CHECK(r.result_count == 0, "a repeat past its UNTIL date is gone");
  r = read(event("DTSTART:20261203T070000\r\nSTATUS:CANCELLED\r\nSUMMARY:Cancelled\r\n"), now);
  CHECK(r.result_count == 0, "a cancelled event is skipped");
  r = read(event("DTSTART:20261230T070000\r\nSUMMARY:Far away\r\n"), now);
  CHECK(r.result_count == 0, "outside the window");
  r = read(event("DTSTART:20261202T110000\r\nSUMMARY:Already over\r\n"), now);
  CHECK(r.result_count == 0, "an event before now is not a reminder");
  r = read("BEGIN:VCALENDAR\r\nBEGIN:VTODO\r\nDTSTART:20261203T070000\r\nSUMMARY:A task\r\nEND:VTODO\r\nEND:VCALENDAR\r\n", now);
  CHECK(r.result_count == 0 && r.events_read == 0, "to-dos are ignored");

  std::string many;
  for (int i = 0; i < 20; ++i) many += event("DTSTART:20261203T1" + std::to_string(i % 10) + "0000Z\r\nSUMMARY:E" + std::to_string(i) + "\r\n");
  r = read(many, now);
  CHECK(r.result_count == 16 && r.results_overflowed && r.events_read == 20, "more than 16 keeps the first 16 and says so");

  // a long line (over the line buffer) doesn't crash or run over
  std::string longTitle(500, 'x');
  r = read(event("DTSTART:20261203T100000Z\r\nSUMMARY:" + longTitle + "\r\n"), now);
  CHECK(r.result_count == 1 && strlen(r.results[0].title) == 63, "a very long title is cut to 63 characters");
  // a real-world style block, fed one character at a time with the end missing its final newline
  r = read("BEGIN:VCALENDAR\r\nPRODID:-//Google Inc//Google Calendar 70.9054//EN\r\nBEGIN:VEVENT\r\nDTSTART:20261203T150000Z\r\nDTEND:20261203T160000Z\r\nSUMMARY:Standup\r\nEND:VEVENT", now);
  CHECK(r.result_count == 1, "a file whose last line has no newline");
  return finishTests("ics_parser");
}
