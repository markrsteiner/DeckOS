// =====================================================================
//  Flagged radio stations ("only ads"): hidden from the main list, shown in
//  the FLAGGED folder. Saved as /deckos/radio/flagged.txt, one station key
//  ("KEXP 90.3") per line. Plain C++ so ralph/tests can build it.
// =====================================================================
#pragma once
#include <string>
#include <vector>
#include <algorithm>

class StationFlagList {
public:
  bool isFlagged(const char* stationKey) const {
    return stationKey && std::find(flaggedKeys.begin(), flaggedKeys.end(), stationKey) != flaggedKeys.end();
  }

  void setFlagged(const char* stationKey, bool flagged) {
    if (!stationKey || !*stationKey) return;
    auto found = std::find(flaggedKeys.begin(), flaggedKeys.end(), stationKey);
    if (flagged && found == flaggedKeys.end()) flaggedKeys.push_back(stationKey);
    else if (!flagged && found != flaggedKeys.end()) flaggedKeys.erase(found);
  }

  bool toggle(const char* stationKey) {
    bool nowFlagged = !isFlagged(stationKey);
    setFlagged(stationKey, nowFlagged);
    return nowFlagged;
  }

  int count() const { return (int)flaggedKeys.size(); }
  std::vector<std::string> keys() const { return flaggedKeys; }

  // One key per line; trims spaces and \r; skips blank and # lines; no duplicates. Replaces the list.
  void loadFromText(const char* text) {
    flaggedKeys.clear();
    if (!text) return;
    const char* lineStart = text;
    while (*lineStart) {
      const char* lineEnd = lineStart;
      while (*lineEnd && *lineEnd != '\n') lineEnd++;
      const char* first = lineStart; const char* last = lineEnd;
      while (first < last && (*first == ' ' || *first == '\t' || *first == '\r')) first++;
      while (last > first && (last[-1] == ' ' || last[-1] == '\t' || last[-1] == '\r')) last--;
      if (last > first && *first != '#') {
        std::string key(first, last);
        setFlagged(key.c_str(), true);
      }
      lineStart = *lineEnd ? lineEnd + 1 : lineEnd;
    }
  }

  std::string saveToText() const {
    std::string text = "# DeckOS flagged stations\n";
    for (const auto& key : flaggedKeys) { text += key; text += '\n'; }
    return text;
  }

private:
  std::vector<std::string> flaggedKeys;   // in the order they were flagged
};
