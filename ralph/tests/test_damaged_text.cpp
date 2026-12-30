// PC checks: calendars, plane lists, web answers, remote files, station notes, dates and sound files with random damage in them are
// read without freezing, and what comes out stays in bounds.
// REQUIRES: ics_parser.h http_stream_parser.h ir_file_parser.h planes_logic.h mp3_file_info.h station_flags.h ad_intro.h countdowns.h grocery_logic.h
#include "test_support.h"
#include <chrono>
#include <random>
#include "ics_parser.h"
#include "http_stream_parser.h"
#include "ir_file_parser.h"
#include "planes_logic.h"
#include "mp3_file_info.h"
#include "station_flags.h"
#include "ad_intro.h"
#include "countdowns.h"
#include "grocery_logic.h"
static std::mt19937 dice(20261222);
static size_t roll(size_t below) { return below ? dice() % below : 0; }
static std::string damage(std::string text) {
  static const char* const odd[] = { "99999999999999999999", "-1", "-2147483648", "2147483647", "4294967295", "0", "00000000", "1e300", "nan", "", ":", ";", "=", "|", "\"", "{", "}", "[", "]", "\r\n", "\r\n ", "\r\n\r\n", "Z", "\\", "FFFFFFFF", "ffffffffffffffff" };
  for (size_t i = 1 + roll(8); i--;) {
    size_t at = roll(text.size() + 1);
    switch (roll(7)) {
      case 0: if (!text.empty()) text[at % text.size()] = (char)dice(); break;
      case 1: text.erase(at, roll(40)); break;
      case 2: text.insert(at, text.substr(roll(text.size() + 1), roll(200))); break;
      case 3: { size_t digits = text.find_first_of("0123456789", at); if (digits == text.npos) break; size_t end = text.find_first_not_of("0123456789", digits); text.replace(digits, (end == text.npos ? text.size() : end) - digits, odd[roll(9)]); break; }
      case 4: text.insert(at, odd[roll(sizeof(odd) / sizeof(*odd))]); break;
      case 5: text.insert(at, roll(3000), "A9 \r;,"[roll(6)]); break;
      case 6: for (size_t n = 0; n < 4 && !text.empty(); ++n) text[(at + n) % text.size()] = roll(2) ? '\xff' : '\0'; break;
    }
  }
  return text;
}
static bool ends(const char* text, size_t room) { return memchr(text, 0, room) != nullptr; }
template <class Read> static void hammer(const char* what, const std::string& good, int times, Read read) {
  double slowest = 0; std::string worst; bool sane = true;
  for (int i = 0; i < times; ++i) {
    std::string bad = damage(good); auto from = std::chrono::steady_clock::now(); sane &= read(bad);
    double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count(); if (ms > slowest) { slowest = ms; worst = bad; }
  }
  char text[120]; snprintf(text, sizeof(text), "%s: %d damaged ones, all in bounds", what, times); CHECK(sane, text);
  snprintf(text, sizeof(text), "%s: none takes long (%.0f ms)", what, slowest); if (slowest >= 250) printf("%s\n", worst.substr(0, 600).c_str()); CHECK(slowest < 250, text);
}

int main() {
  const int64_t now = 1798000000; IcsHomeZone zone; zone.local_to_epoch = [](int y, int m, int d, int h, int minute) { return icsDaysFromCivil(y, m, d) * 86400 + h * 3600 + minute * 60; };
  const std::string calendar = "BEGIN:VCALENDAR\r\nBEGIN:VEVENT\r\nDTSTART:20261222T203000Z\r\nSUMMARY:Dentist\\, again\r\nEND:VEVENT\r\nBEGIN:VEVENT\r\nDTSTART;TZID=America/New_York:20200106T090000\r\nRRULE:FREQ=WEEKLY;INTERVAL=2;BYDAY=MO,WE;UNTIL=20301231T000000Z\r\nSUMMARY:Class with a long\r\n er name\r\nEND:VEVENT\r\n"
    "BEGIN:VEVENT\r\nDTSTART;VALUE=DATE:19900314\r\nRRULE:FREQ=YEARLY\r\nSUMMARY:Pi\r\nEND:VEVENT\r\nBEGIN:VEVENT\r\nDTSTART:20260101T080000\r\nRRULE:FREQ=DAILY;INTERVAL=3\r\nSUMMARY:Water\r\nEND:VEVENT\r\nBEGIN:VEVENT\r\nDTSTART:20260131T080000\r\nRRULE:FREQ=MONTHLY\r\nSUMMARY:Rent\r\nEND:VEVENT\r\nEND:VCALENDAR\r\n";
  hammer("calendar", calendar, 20000, [&](const std::string& text) {
    static IcsReader reader; reader.begin(zone, now, now + 48 * 3600); for (char c : text) reader.feed(c); reader.end();
    bool fine = reader.result_count >= 0 && reader.result_count <= IcsReader::MAX_RESULTS; for (int i = 0; fine && i < reader.result_count; ++i) fine = ends(reader.results[i].title, sizeof(reader.results[i].title)) && reader.results[i].start_epoch >= now - 86400 && reader.results[i].start_epoch <= now + 49 * 3600; return fine; });

  hammer("planes", "{\"ac\":[{\"hex\":\"a00001\",\"flight\":\"XYZ26  \",\"r\":\"N001AB\",\"t\":\"B738\",\"alt_baro\":7050,\"gs\":237.0,\"track\":270.2,\"baro_rate\":1792,\"lat\":39.88,\"lon\":-104.87,\"mlat\":[],\"last\":{\"lat\":1}},{\"hex\":\"a2\",\"alt_baro\":\"ground\",\"lat\":1,\"lon\":2}],\"msg\":\"No error\",\"total\":2}", 40000, [](const std::string& text) {
    AdsbAircraftStreamReader reader; bool fine = true; for (char c : text) reader.feed(c, [&](const AircraftRecord& plane) { fine &= ends(plane.flightNumber, sizeof(plane.flightNumber)) && ends(plane.aircraftType, sizeof(plane.aircraftType)); }); return fine; });

  hammer("web answer", "HTTP/1.1 200 OK\r\nContent-Type: audio/mpeg\r\nTransfer-Encoding: chunked\r\nicy-metaint: 16\r\n\r\n2a\r\n0123456789abcdef\x01StreamTitle='a';0123456789\r\n10\r\n0123456789abcdef\r\n0\r\n\r\n", 60000, [](const std::string& text) {
    HttpStreamParser parser; parser.reset(); uint8_t sound[64]; size_t at = 0; bool fine = true;
    for (int turns = 0; at < text.size() && turns < 20000; ++turns) { size_t got = 0, used = parser.feed((const uint8_t*)text.data() + at, text.size() - at < 37 ? text.size() - at : 37, sound, sizeof(sound), got); fine &= got <= sizeof(sound) && used <= 37; at += used; if (!used && !got) break; } return fine; });

  hammer("remote file", "Filetype: IR signals file\nVersion: 1\n#\nname: Power\ntype: parsed\nprotocol: NEC\naddress: 04 00 00 00\ncommand: 08 00 00 00\n#\nname: Up\ntype: raw\nfrequency: 38000\nduty_cycle: 0.33\ndata: 9000 4500 560 560 560 1690 560\n#\nname: Mute\ntype: parsed\nprotocol: SIRC\naddress: 01 00 00 00\ncommand: 14 00 00 00\n", 30000, [](const std::string& text) {
    IrFileParser parser; for (size_t at = 0; at <= text.size();) { size_t end = text.find('\n', at); if (end == text.npos) end = text.size(); std::string line = text.substr(at, end - at); parser.feedLine(line.substr(0, IR_FILE_MAX_LINE), line.size() > IR_FILE_MAX_LINE); at = end + 1; } parser.finish();
    bool fine = parser.keys.size() <= IR_FILE_MAX_KEYS; for (auto& key : parser.keys) fine &= key.pulses.size() <= IR_FILE_MAX_RAW_PAIRS * 2 && !key.label.empty() && key.carrier_khz >= 10 && key.carrier_khz <= 100; return fine; });

  hammer("station notes", "# notes\nKONE 90.1 FM|12\nKTWO 91.2 FM|30\n", 30000, [](const std::string& text) {
    StationFlagList flags; flags.loadFromText(text.c_str()); AdIntroList intros; intros.loadFromText(text.c_str()); std::string again = flags.saveToText() + intros.saveToText(); return again.size() <= text.size() * 2 + 400; });
  hammer("dates", "2026-12-25|Christmas|yearly", 60000, [](const std::string& text) { CountdownEntry entry; if (!parseCountdownLine(text.c_str(), entry)) return true; return ends(entry.name, sizeof(entry.name)) && entry.date.month >= 1 && entry.date.month <= 12 && entry.date.day >= 1 && entry.date.day <= 31; });
  const auto master = parseGroceryItemsText("[Produce]\nApples\nBananas\n[Dairy]\nMilk\n"); GrocerySession full; full.startFresh(master); const std::string session = full.serialize();
  hammer("shopping list", "[Produce]\nApples\nBananas\n[Dairy]\nMilk\n", 20000, [](const std::string& text) { auto list = parseGroceryItemsText(text); return list.size() <= text.size(); });
  hammer("shopping answers", session, 20000, [&](const std::string& text) { GrocerySession run; if (run.restore(master, text)) { run.buildShoppingListText("today"); int at = run.currentIndex(); return at >= -1 && at < 10000; } return true; });

  // a sound file: the first bytes, whatever they claim about the file
  std::string sound(1500, '\0'); const uint8_t head[4] = { 0xff, 0xfb, 0x90, 0x00 }; memcpy(&sound[0], head, 4); memcpy(&sound[417], head, 4); memcpy(&sound[36], "Xing\0\0\0\x07\0\0\x10\0\0\x01\0\0", 16);
  hammer("sound file start", sound, 60000, [](const std::string& text) {
    Mp3FileInfo info; const uint8_t* data = (const uint8_t*)text.data(); id3v2TagSize(data, text.size()); if (!parseMp3FileInfo(data, text.size(), 0, 5000000, info)) return true; mp3SampleFrames(data, text.size(), info);
    for (float at : { -1.0f, 0.0f, 3.0f, 100000.0f }) if (mp3SeekOffset(info, at) > 5000000u) return false; return true; });
  return finishTests("damaged_text");
}
