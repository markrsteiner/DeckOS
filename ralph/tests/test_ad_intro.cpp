// REQUIRES: ad_intro.h
// "Ad intro" stations: the stream starts silent with a
// "Commercials playing... 25 s" countdown, then fades in. Per station, saved as /deckos/radio/ad-intro.txt lines
// "KEXP 90.3|30".
//
// DeckOS/ad_intro.h (plain C++ with std::string / std::vector):
//   // 0..1 volume: 0 for the first muteMs after sound starts, then a straight fade up over fadeMs. muteMs 0 = always 1.
//   float adIntroGain(uint32_t msSinceSound, uint32_t muteMs, uint32_t fadeMs);
//   // Seconds left of the silent part, rounded up (for the countdown); 0 once it's over.
//   uint32_t adIntroSecondsLeft(uint32_t msSinceSound, uint32_t muteMs);
//   class AdIntroList {
//   public:
//     int secondsFor(const char* stationKey) const;            // 0 if the station isn't listed
//     void setSeconds(const char* stationKey, int seconds);    // 0 removes it; clamped to 0..180
//     int count() const;
//     void loadFromText(const char* text);                     // "KEY|seconds" lines; trims; skips blank/#/bad lines
//     std::string saveToText() const;                          // "# DeckOS ad intros (station|seconds)\n" + lines
//   };
#include "test_support.h"
#include "ad_intro.h"
#include <math.h>

int main() {
  CHECK(fabsf(adIntroGain(0, 30000, 2000)) < 0.001f, "silent at the start");
  CHECK(fabsf(adIntroGain(29999, 30000, 2000)) < 0.001f, "silent just before 30 s");
  CHECK(fabsf(adIntroGain(31000, 30000, 2000) - 0.5f) < 0.01f, "halfway up the fade");
  CHECK(fabsf(adIntroGain(32000, 30000, 2000) - 1.0f) < 0.001f, "full volume after the fade");
  CHECK(fabsf(adIntroGain(500000, 30000, 2000) - 1.0f) < 0.001f, "stays full");
  CHECK(fabsf(adIntroGain(0, 0, 2000) - 1.0f) < 0.001f, "no ad intro: full volume");
  CHECK(fabsf(adIntroGain(30000, 30000, 0) - 1.0f) < 0.001f, "no fade: straight to full");
  CHECK_EQUAL_INT(adIntroSecondsLeft(0, 30000), 30, "30 s left at the start");
  CHECK_EQUAL_INT(adIntroSecondsLeft(4100, 30000), 26, "rounded up");
  CHECK_EQUAL_INT(adIntroSecondsLeft(30000, 30000), 0, "over");
  CHECK_EQUAL_INT(adIntroSecondsLeft(100, 0), 0, "none");

  AdIntroList list;
  CHECK_EQUAL_INT(list.secondsFor("KEXP 90.3"), 0, "not listed");
  list.setSeconds("KNX 97.1", 30);
  list.setSeconds("WXPN 88.5", 999);
  CHECK_EQUAL_INT(list.secondsFor("KNX 97.1"), 30, "set");
  CHECK_EQUAL_INT(list.secondsFor("WXPN 88.5"), 180, "clamped to 180");
  list.setSeconds("KNX 97.1", 45);
  CHECK_EQUAL_INT(list.count(), 2, "updating doesn't duplicate");
  CHECK(list.saveToText() == "# DeckOS ad intros (station|seconds)\nKNX 97.1|45\nWXPN 88.5|180\n", "save format");
  list.setSeconds("KNX 97.1", 0);
  CHECK_EQUAL_INT(list.count(), 1, "0 removes");
  AdIntroList loaded;
  loaded.loadFromText("# comment\r\n KEXP 90.3 | 25 \r\n\r\nbroken line\nWWOZ 90.7|abc\nKNX 97.1|30\n");
  CHECK_EQUAL_INT(loaded.count(), 2, "skips blank, comment and bad lines");
  CHECK_EQUAL_INT(loaded.secondsFor("KEXP 90.3"), 25, "trimmed key and number");
  return finishTests("Ad intro");
}
