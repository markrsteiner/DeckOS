// =====================================================================
//  "Ad intro" stations: the stream starts silent with a "Commercials
//  playing... 25 s" countdown, then fades in. Per station, saved as
//  /deckos/radio/ad-intro.txt lines "KEXP 90.3|30". Plain C++.
// =====================================================================
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string>
#include <vector>

inline float adIntroGain(uint32_t msSinceSound, uint32_t muteMs, uint32_t fadeMs) {
  if (muteMs == 0 || msSinceSound >= muteMs + fadeMs) return 1.0f;
  if (msSinceSound < muteMs) return 0.0f;
  return fadeMs ? (float)(msSinceSound - muteMs) / (float)fadeMs : 1.0f;
}

inline uint32_t adIntroSecondsLeft(uint32_t msSinceSound, uint32_t muteMs) {
  if (msSinceSound >= muteMs) return 0;
  return (muteMs - msSinceSound + 999) / 1000;
}

class AdIntroList {
public:
  int secondsFor(const char* stationKey) const {
    for (const auto& entry : entries) if (entry.key == stationKey) return entry.seconds;
    return 0;
  }

  void setSeconds(const char* stationKey, int seconds) {
    if (!stationKey || !*stationKey) return;
    if (seconds < 0) seconds = 0;
    if (seconds > 180) seconds = 180;
    for (size_t index = 0; index < entries.size(); ++index) {
      if (entries[index].key != stationKey) continue;
      if (seconds == 0) entries.erase(entries.begin() + index); else entries[index].seconds = seconds;
      return;
    }
    if (seconds) entries.push_back({ stationKey, seconds });
  }

  int count() const { return (int)entries.size(); }

  void loadFromText(const char* text) {
    entries.clear();
    if (!text) return;
    std::string all = text;
    size_t lineStart = 0;
    while (lineStart < all.size()) {
      size_t lineEnd = all.find('\n', lineStart);
      if (lineEnd == std::string::npos) lineEnd = all.size();
      std::string line = trim(all.substr(lineStart, lineEnd - lineStart));
      lineStart = lineEnd + 1;
      if (line.empty() || line[0] == '#') continue;
      size_t bar = line.find('|');
      if (bar == std::string::npos) continue;
      std::string key = trim(line.substr(0, bar)), number = trim(line.substr(bar + 1));
      if (key.empty() || number.empty() || number.find_first_not_of("0123456789") != std::string::npos) continue;
      setSeconds(key.c_str(), atoi(number.c_str()));
    }
  }

  std::string saveToText() const {
    std::string text = "# DeckOS ad intros (station|seconds)\n";
    for (const auto& entry : entries) text += entry.key + "|" + std::to_string(entry.seconds) + "\n";
    return text;
  }

private:
  struct Entry { std::string key; int seconds; };
  std::vector<Entry> entries;
  static std::string trim(const std::string& text) {
    size_t first = text.find_first_not_of(" \t\r"), last = text.find_last_not_of(" \t\r");
    return first == std::string::npos ? std::string() : text.substr(first, last - first + 1);
  }
};
