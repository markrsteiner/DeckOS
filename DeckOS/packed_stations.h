// =====================================================================
//  The radio's station list, packed into one block of text. A hundred stations as separate Strings took about 18 KB, which a
//  secure (https) station needs for itself. No hardware here: ralph/tests/test_packed_stations.cpp tries it on the PC.
// =====================================================================
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <vector>

class PackedStations {
 public:
  enum Field { CallSign, Frequency, Genre, Link, FIELDS };
  PackedStations() {}
  PackedStations(const PackedStations&) = delete;
  PackedStations& operator=(const PackedStations&) = delete;
  ~PackedStations() { clear(); }

  void clear() { free(text); text = nullptr; used = room = 0; std::vector<uint32_t>().swap(starts); }
  // Room for a stations.txt of this many bytes. False if there's no memory for it.
  bool begin(size_t fileBytes) {
    clear();
    text = (char*)malloc(fileBytes + 1);
    room = text ? fileBytes + 1 : 0;
    return text != nullptr;
  }
  bool add(const char* callSign, const char* frequency, const char* genre, const char* link) {
    int start = 0;   // most links begin in one of a few ways: one byte says which
    for (int i = 1; i <= LINK_START_COUNT && !start; ++i) if (!strncmp(link, LINK_STARTS[i - 1], strlen(LINK_STARTS[i - 1]))) start = i;
    if (start) link += strlen(LINK_STARTS[start - 1]);
    const char* fields[FIELDS] = { callSign, frequency, genre, link };
    size_t needed = start ? 1 : 0;
    for (const char* field : fields) needed += strlen(field) + 1;
    if (needed > room - used) return false;
    starts.push_back((uint32_t)used);
    for (int i = 0; i < FIELDS; ++i) {
      if (i == Link && start) text[used++] = (char)start;
      const size_t length = strlen(fields[i]) + 1;
      memcpy(text + used, fields[i], length);
      used += length;
    }
    return true;
  }
  // After the last one: gives back what wasn't needed.
  void finish() {
    if (starts.empty()) { clear(); return; }
    if (char* smaller = (char*)realloc(text, used)) { text = smaller; room = used; }
    starts.shrink_to_fit();
  }
  size_t size() const { return starts.size(); }
  bool empty() const { return starts.empty(); }
  size_t bytes() const { return room + starts.capacity() * sizeof(uint32_t); }
  // A link is linkStart() followed by field(index, Link).
  const char* field(size_t index, Field which) const {
    const char* at = text + starts[index];
    for (int i = 0; i < which; ++i) at += strlen(at) + 1;
    return which == Link && shortened(at) ? at + 1 : at;
  }
  const char* linkStart(size_t index) const {
    const char* at = text + starts[index];
    for (int i = 0; i < Link; ++i) at += strlen(at) + 1;
    return shortened(at) ? LINK_STARTS[at[0] - 1] : "";
  }

 private:
  static constexpr const char* LINK_STARTS[] = {
    "http://playerservices.streamtheworld.com/api/livestream-redirect/", "https://live.amperwave.net/direct/", "http://live.amperwave.net/direct/", "https://", "http://",
  };
  static constexpr int LINK_START_COUNT = sizeof(LINK_STARTS) / sizeof(LINK_STARTS[0]);
  static bool shortened(const char* link) { return link[0] >= 1 && link[0] <= LINK_START_COUNT; }
  char* text = nullptr;
  size_t used = 0, room = 0;
  std::vector<uint32_t> starts;   // where each station begins
};
