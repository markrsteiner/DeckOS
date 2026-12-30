// PC checks for DeckOS/packed_stations.h: what goes into the radio's station list comes out the same, in much less memory.
// REQUIRES: packed_stations.h
#include "test_support.h"
#include "packed_stations.h"
#include <string>

static std::string linkOf(const PackedStations& list, size_t i) { return std::string(list.linkStart(i)) + list.field(i, PackedStations::Link); }
static std::string fieldOf(const PackedStations& list, size_t i, PackedStations::Field f) { return list.field(i, f); }

int main() {
  const char* links[] = {
    "http://playerservices.streamtheworld.com/api/livestream-redirect/WPITAM.mp3", "https://live.amperwave.net/direct/audacy-kdkafmmp3-imc",
    "http://live.amperwave.net/direct/audacy-wfanammp3-imc", "https://fm939.wnyc.org/wnycfm", "http://stream.wrct.org:8000/wrct-hi.mp3",
    "HTTP://EXAMPLE.COM/loud", "stream.example.com/no-start", "http://", "https://live.amperwave.net/direct/", "http://playerservices.streamtheworld.com/api/other",
  };
  const int count = sizeof(links) / sizeof(links[0]);
  size_t fileBytes = 0;
  for (const char* link : links) fileBytes += strlen("WXYZ|0.0|Some kind of music|") + strlen(link) + 1;

  PackedStations list;
  CHECK(list.empty() && list.size() == 0, "starts empty");
  CHECK(list.begin(fileBytes), "room for the file");
  bool allFit = true;
  for (int i = 0; i < count; ++i) allFit = allFit && list.add(i % 2 ? "" : "WXYZ", "0.0", "Some kind of music", links[i]);
  CHECK(allFit, "a whole file always fits in its own size");
  list.finish();
  CHECK_EQUAL_INT((int)list.size(), count, "every station is there");
  bool same = true;
  for (int i = 0; i < count; ++i)
    same = same && linkOf(list, i) == links[i] && fieldOf(list, i, PackedStations::CallSign) == (i % 2 ? "" : "WXYZ") &&
           fieldOf(list, i, PackedStations::Frequency) == "0.0" && fieldOf(list, i, PackedStations::Genre) == "Some kind of music";
  CHECK(same, "every field comes back as it went in, blank ones too");
  CHECK(list.bytes() < fileBytes, "smaller than the file");

  CHECK(list.begin(20) && list.empty(), "begin forgets the old list");
  CHECK(!list.add("WXYZ", "105.9", "Alternative", "stream.example.com/x"), "one that doesn't fit is refused");
  CHECK(list.empty(), "and leaves nothing behind");
  CHECK(list.add("A", "1", "B", "http://c"), "a small one still fits");
  CHECK(linkOf(list, 0) == "http://c", "and comes back");
  list.finish(); list.clear(); list.clear();
  CHECK(list.empty() && list.bytes() == 0, "clear gives everything back, and twice is fine");
  CHECK(list.begin(0), "an empty file"); list.finish();
  CHECK(list.empty() && list.bytes() == 0, "is an empty list");
  return finishTests("packed_stations");
}
