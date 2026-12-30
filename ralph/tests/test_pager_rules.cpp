// REQUIRES: pager_rules.h
// Quiet hours (also across midnight), per-app sounds, quiet-hours text, history trimming and line format.
#include "test_support.h"
#include "pager_rules.h"
#include <string>

int main() {
  // quiet hours
  CHECK(!pagerIsQuietTime(false, 23 * 60, 22 * 60, 7 * 60), "off: never quiet");
  CHECK(pagerIsQuietTime(true, 23 * 60, 22 * 60, 7 * 60), "23:00 is inside 22:00-07:00");
  CHECK(pagerIsQuietTime(true, 0, 22 * 60, 7 * 60) && pagerIsQuietTime(true, 6 * 60 + 59, 22 * 60, 7 * 60), "after midnight and until 06:59 is quiet");
  CHECK(!pagerIsQuietTime(true, 7 * 60, 22 * 60, 7 * 60), "07:00 sharp is not quiet (end is exclusive)");
  CHECK(pagerIsQuietTime(true, 22 * 60, 22 * 60, 7 * 60), "22:00 sharp is quiet (start is inclusive)");
  CHECK(!pagerIsQuietTime(true, 12 * 60, 22 * 60, 7 * 60), "noon is not quiet");
  CHECK(pagerIsQuietTime(true, 13 * 60, 12 * 60, 14 * 60) && !pagerIsQuietTime(true, 14 * 60, 12 * 60, 14 * 60), "a same-day window");
  CHECK(!pagerIsQuietTime(true, 5, 600, 600), "start equal to end means no quiet time");
  for (int minute = 0; minute < 1440; ++minute)
    CHECK(pagerIsQuietTime(true, minute, 22 * 60, 7 * 60) == (minute >= 22 * 60 || minute < 7 * 60), "every minute of the day agrees with the rule");
  // text
  int start = -1, end = -1;
  CHECK(parseQuietHoursText("22:00-07:00", &start, &end) && start == 1320 && end == 420, "22:00-07:00");
  CHECK(parseQuietHoursText("22-7", &start, &end) && start == 1320 && end == 420, "22-7");
  CHECK(parseQuietHoursText(" 9:30 - 17:15 ", &start, &end) && start == 570 && end == 1035, "9:30 - 17:15");
  CHECK(!parseQuietHoursText("25:00-07:00", &start, &end) && !parseQuietHoursText("22:60-7", &start, &end) && !parseQuietHoursText("night", &start, &end) && !parseQuietHoursText("22", &start, &end), "bad times are refused");
  // sounds
  CHECK(pagerSoundGroupForApp("com.apple.MobileSMS", false) == PAGER_SOUND_MESSAGE, "Messages");
  CHECK(pagerSoundGroupForApp("com.apple.mobilemail", false) == PAGER_SOUND_MAIL, "Mail");
  CHECK(pagerSoundGroupForApp("com.apple.reminders", false) == PAGER_SOUND_CALENDAR && pagerSoundGroupForApp("com.apple.mobilecal", false) == PAGER_SOUND_CALENDAR, "Reminders and Calendar");
  CHECK(pagerSoundGroupForApp("com.example.game", false) == PAGER_SOUND_OTHER && pagerSoundGroupForApp(nullptr, false) == PAGER_SOUND_OTHER && pagerSoundGroupForApp("", false) == PAGER_SOUND_OTHER, "other apps");
  CHECK(pagerSoundGroupForApp("com.apple.MobileSMS", true) == PAGER_SOUND_CALL, "a call always rings as a call");
  // history
  std::string text;
  for (int line = 0; line < 100; ++line) text += "line number " + std::to_string(line) + "\n";
  size_t keep = pagerHistoryKeepFrom(text.c_str(), text.size(), 300);
  CHECK(text.size() - keep <= 300 && keep > 0, "trimmed to 300 bytes or less");
  CHECK(keep == 0 || text[keep - 1] == '\n', "kept text starts at a line");
  CHECK(text.substr(keep).find("line number 99\n") != std::string::npos, "the newest line is kept");
  CHECK(text.substr(keep).find("line number 0\n") == std::string::npos, "the oldest line went");
  CHECK(pagerHistoryKeepFrom("short\n", 6, 300) == 0, "short text is untouched");
  CHECK(pagerHistoryKeepFrom("a\nbb\n", 5, 3) == 5 || pagerHistoryKeepFrom("a\nbb\n", 5, 3) == 2 || pagerHistoryKeepFrom("a\nbb\n", 5, 3) == 3, "tiny limits still land on a line start");
  char line_text[200];
  int length = pagerHistoryFormatLine(line_text, sizeof(line_text), "2026-11-27 16:04", "com.apple.MobileSMS", "Mom", "Dinner at 6?\nBring pie | thanks");
  CHECK_EQUAL_TEXT(line_text, "2026-11-27 16:04 | com.apple.MobileSMS | Mom | Dinner at 6? Bring pie   thanks\n", "one clean line");
  CHECK(length == (int)strlen(line_text), "length matches");
  char small[32];
  pagerHistoryFormatLine(small, sizeof(small), "2026-11-27 16:04", "app", "A very long title that does not fit", "msg");
  CHECK(strlen(small) < sizeof(small) && small[strlen(small) - 1] == '\n', "a long line is cut but still ends with a newline");
  char date_text[24];
  pagerHistoryDateText("20261127T160412", date_text, sizeof(date_text));
  CHECK_EQUAL_TEXT(date_text, "2026-11-27 16:04", "phone date formatted");
  pagerHistoryDateText("", date_text, sizeof(date_text));
  CHECK_EQUAL_TEXT(date_text, "", "empty phone date stays empty");
  return finishTests("pager_rules");
}
