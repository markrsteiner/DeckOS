// Damaged data: what a dying card, a half-broken server or somebody's homemade file can hold. The same number gives the same damage.
#pragma once
struct Junk {
  uint32_t state; explicit Junk(uint32_t seed) : state(seed * 2654435761u + 12345u) {}
  uint32_t next(uint32_t below) { state ^= state << 13; state ^= state >> 17; state ^= state << 5; return below ? state % below : 0; }
  std::string damage(std::string text) {
    static const char* const odd[] = { "99999999999999999999", "-1", "-99999999", "0", "NaN", "1e300", "4294967295", "2147483648", "", "null", "\"", "[", "]", "{", "}", "<", ">", "|", "\t", "\n", "\\", "&#", "&#x110000;", "&amp", "<![CDATA[", "]]>", "%s%n", "\xff\xfe", "\xc3", "\xf0\x9f\x98\x80" };
    const int times = 1 + next(12);
    for (int i = 0; i < times; ++i) {
      const size_t size = text.size(), at = next((uint32_t)size + 1);
      switch (next(9)) {
        case 0: if (size) text[at % size] = (char)next(256); break;
        case 1: text.erase(at, next(next(2) ? 12 : 900)); break;
        case 2: text.insert(at, text.substr(next((uint32_t)size + 1), next(700))); break;
        case 3: { size_t digits = text.find_first_of("0123456789", at); if (digits == text.npos) break; size_t end = text.find_first_not_of("0123456789.", digits); text.replace(digits, (end == text.npos ? size : end) - digits, odd[next(8)]); break; }
        case 4: text.insert(at, odd[next(sizeof(odd) / sizeof(*odd))]); break;
        case 5: { std::string noise; for (int n = next(300); n--;) noise += (char)next(256); text.insert(at, noise); break; }
        case 6: text.insert(at, next(6000), "a9 \"<\n["[next(7)]); break;
        case 7: if (next(4) == 0) text.resize(at); break;
        case 8: for (int n = 4; n-- && size;) text[(at + n) % size] = next(2) ? '\xff' : '\0'; break;   // a size in a file's header
      }
    }
    return text;
  }
  void damageCard() { for (auto& f : pcCard.files) if (next(4)) f.second = std::make_shared<std::string>(damage(next(3) ? *f.second : f.second->substr(0, 200) + damage(f.second->substr(std::min<size_t>(200, f.second->size()))))); }
  void damageSettings() { for (auto& s : pc::saved) if (next(3) == 0) for (auto& c : s.second) if (next(2)) c = (char)next(256); }
};
// One of every file DeckOS reads, on top of the usual pretend card.
inline std::string pretendWav(uint32_t rate, uint16_t channels, uint32_t claimed, size_t bytes, const std::string& extra = "") {
  std::string w = "RIFF"; auto put = [&](uint32_t v, int n) { while (n--) { w += (char)v; v >>= 8; } }; put(claimed + 36, 4); w += "WAVE"; w += extra; w += "fmt "; put(16, 4); put(1, 2); put(channels, 2); put(rate, 4); put(rate * channels * 2, 4); put(channels * 2, 2); put(16, 2); w += "data"; put(claimed, 4);
  for (size_t i = 0; i < bytes; ++i) w += (char)(i * 7); return w;
}
inline void putEveryFile() {
  auto file = [](const char* path, const std::string& text) { pcCard.files[std::string("/deckos/") + path] = std::make_shared<std::string>(text); };
  file("radio/stations.txt", "# DeckOS stations v6  (MP3 only, no iHeart)\nKONE|90.1 FM|Jazz|https://radio.example/one\nKTWO|91.2 FM|Talk|https://radio.example/two\nKTRE||News|http://radio.example:8000/three\n");
  file("radio/flagged.txt", "KONE 90.1 FM\nKTWO 91.2 FM\n"); file("radio/ad-intro.txt", "KONE 90.1 FM|12\nKTWO 91.2 FM|30\n");
  file("planes/atc.txt", "# feeds\nKXYZ Tower|http://atc.example:8000/tower.mp3\n"); file("wifi.txt", "Pretend Wi-Fi\nmade-up-password\n");
  file("notes/Junk.md", "# Junk\n\n- [ ] one\n- [x] two\n\nsome *words* and more of them\n"); file("pager-history.txt", "12-22 10:11|com.example.chat|Jo|hello\n12-22 10:12|com.example.mail|Al|a long message about nothing\n");
  file("grocery/items.txt", "[Produce]\nApples\nBananas\n[Dairy]\nMilk\nEggs\n"); file("grocery/last-list.txt", "Grocery list\n- Apples\n- Milk\n");
  file("remote/Pretend TV.ir", "Filetype: IR signals file\nVersion: 1\n#\nname: Power\ntype: parsed\nprotocol: NEC\naddress: 04 00 00 00\ncommand: 08 00 00 00\n#\nname: Vol_up\ntype: raw\nfrequency: 38000\nduty_cycle: 0.330000\ndata: 9000 4500 560 560 560 1690 560 560 560 1690 560\n#\nname: Mute\ntype: parsed\nprotocol: SIRC\naddress: 01 00 00 00\ncommand: 14 00 00 00\n");
  file("recordings/2026-12-01 junk.wav", pretendWav(16000, 1, 64000, 64000)); file("music/a sound.wav", pretendWav(44100, 2, 90000, 90000)); file("music/unknown size.wav", pretendWav(22050, 1, 0xffffffff, 220500));
  file("music/loops.wav", pretendWav(22050, 1, 40000, 40000, std::string("junk\xf8\xff\xff\xff", 8))); file("music/empty.mp3", ""); file("music/tag.mp3", std::string("ID3\x04\x00\x40\x7f\x7f\x7f\x7f", 10) + pretendTone(false));
}
