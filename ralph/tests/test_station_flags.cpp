// REQUIRES: station_flags.h
// Flagged radio stations ("this one is all ads"), saved as /deckos/radio/flagged.txt, one station key per line.
// The radio list hides flagged stations; a FLAGGED folder shows only them, so they can be checked again.
//
// DeckOS/station_flags.h (plain C++ with std::string / std::vector):
//   class StationFlagList {
//   public:
//     bool isFlagged(const char* stationKey) const;          // keys look like "KEXP 90.3" (exact match)
//     void setFlagged(const char* stationKey, bool flagged);
//     bool toggle(const char* stationKey);                    // returns the new state
//     int count() const;
//     std::vector<std::string> keys() const;                  // in the order they were flagged
//     void loadFromText(const char* text);                    // one key per line; trims spaces and \r; skips blanks and # lines; no duplicates
//     std::string saveToText() const;                         // "# DeckOS flagged stations\n" then one key per line
//   };
#include "test_support.h"
#include "station_flags.h"

int main() {
  StationFlagList flags;
  CHECK_EQUAL_INT(flags.count(), 0, "starts empty");
  CHECK(!flags.isFlagged("KEXP 90.3"), "nothing flagged");
  CHECK(flags.toggle("KNX 97.1"), "toggle on");
  CHECK(flags.isFlagged("KNX 97.1"), "flagged");
  CHECK(!flags.isFlagged("KNX 1070"), "exact match only");
  CHECK(!flags.toggle("KNX 97.1"), "toggle off");
  CHECK_EQUAL_INT(flags.count(), 0, "empty again");

  flags.setFlagged("WXPN 88.5", true);
  flags.setFlagged("WFMU 91.1", true);
  flags.setFlagged("WXPN 88.5", true);
  CHECK_EQUAL_INT(flags.count(), 2, "no duplicates");
  CHECK(flags.keys().size() == 2 && flags.keys()[0] == "WXPN 88.5" && flags.keys()[1] == "WFMU 91.1", "keeps the order");

  std::string saved = flags.saveToText();
  CHECK(saved == "# DeckOS flagged stations\nWXPN 88.5\nWFMU 91.1\n", "save format");

  StationFlagList loaded;
  loaded.loadFromText("# DeckOS flagged stations\r\n  WXPN 88.5  \r\n\r\n# a comment\nWFMU 91.1\nWFMU 91.1\n");
  CHECK_EQUAL_INT(loaded.count(), 2, "loads, skipping blanks, comments, duplicates");
  CHECK(loaded.isFlagged("WXPN 88.5") && loaded.isFlagged("WFMU 91.1"), "trimmed keys match");
  loaded.loadFromText("");
  CHECK_EQUAL_INT(loaded.count(), 0, "loading replaces the list");

  return finishTests("Station flags");
}
