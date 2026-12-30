// Text from outside (news, song names, phone notifications, calendars) made drawable. The screen fonts only have plain
// ASCII: accents become their plain letter, curly quotes and long dashes the simple ones, letters of other alphabets one
// "?" a run, and emoji are left out. Used by the screen itself (core.h), so every app gets it. No Arduino needed here.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

inline bool isPlainAscii(const char* text) {
  for (; *text; ++text) if ((uint8_t)*text >= 0x80) return false;
  return true;
}

// Always ends `to` with a zero. A letter cut in half at the end (or a stray byte) is left out. Returns the length.
inline size_t plainScreenText(const char* from, char* to, size_t room) {
  static const char latin[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty"   // U+00C0 to U+00FF
    "AaAaAaCcCcCcCcDdDdEeEeEeEeEeGgGgGgGgHhHhIiIiIiIiIiIiJjKkkLlLlLlLlLlNnNnNnnNnOoOoOoOoRrRrRrSsSsSsSsTtTtTtUuUuUuUuUuUuWwYyYZzZzZzs";   // to U+017F
  static const char vietnamese[] = "AaAaAaAaAaAaAaAaAaAaAaAaEeEeEeEeEeEeEeEeIiIiOoOoOoOoOoOoOoOoOoOoOoOoUuUuUuUuUuUuUuYyYyYyYy";   // U+1EA0 to U+1EF9
  size_t used = 0; bool strange = false;
  auto put = [&](const char* text) { while (*text && used + 1 < room) to[used++] = *text++; };
  if (!room) return 0;
  for (const uint8_t* p = (const uint8_t*)from; *p && used + 1 < room;) {
    uint32_t code = *p++;
    if (code < 0x80) { to[used++] = (char)code; strange = false; continue; }
    int more = code >= 0xF0 ? 3 : code >= 0xE0 ? 2 : code >= 0xC0 ? 1 : 0;
    if (!more) continue;
    code &= more == 3 ? 7 : more == 2 ? 15 : 31;
    for (; more && (*p & 0xC0) == 0x80; --more) code = code << 6 | (*p++ & 0x3F);
    if (more) continue;
    const bool wasStrange = strange; strange = false;
    if (code == 0xC6) put("AE"); else if (code == 0xE6) put("ae"); else if (code == 0xDF) put("ss");
    else if (code == 0xDE) put("Th"); else if (code == 0xFE) put("th"); else if (code == 0x152) put("OE"); else if (code == 0x153) put("oe");
    else if (code >= 0xC0 && code <= 0x17F) { const char letter[2] = { latin[code - 0xC0], 0 }; put(letter); }
    else if (code >= 0x1EA0 && code <= 0x1EF9) { const char letter[2] = { vietnamese[code - 0x1EA0], 0 }; put(letter); }
    else if (code >= 0x218 && code <= 0x21B) { const char letter[2] = { "SsTt"[code - 0x218], 0 }; put(letter); }
    else if (code == 0x1A0 || code == 0x1A1) put(code & 1 ? "o" : "O"); else if (code == 0x1AF || code == 0x1B0) put(code & 1 ? "U" : "u");
    else if (code == 0xA0 || (code >= 0x2000 && code <= 0x200A) || code == 0x202F) put(" ");
    else if (code >= 0x2010 && code <= 0x2015) put("-"); else if (code == 0x2212) put("-");
    else if (code >= 0x2018 && code <= 0x201B) put("'"); else if (code == 0x2032 || code == 0xB4) put("'");
    else if (code >= 0x201C && code <= 0x201F) put("\""); else if (code == 0xAB || code == 0xBB || code == 0x2033) put("\"");
    else if (code == 0x2039) put("<"); else if (code == 0x203A) put(">");
    else if (code == 0x2026) put("..."); else if (code == 0x2022 || code == 0xB7) put("*"); else if (code == 0x2192) put("->"); else if (code == 0xD7) put("x");
    else if (code == 0x20AC) put("EUR"); else if (code == 0xA3) put("GBP"); else if (code == 0xA9) put("(c)"); else if (code == 0xAE) put("(R)"); else if (code == 0xBF) put("?"); else if (code == 0xA1) put("!");
    else if (code == 0xBD) put("1/2"); else if (code == 0xBC) put("1/4"); else if (code == 0xBE) put("3/4"); else if (code == 0xB2) put("2"); else if (code == 0xB3) put("3");
    else if ((code >= 0x370 && code < 0x2000) || (code >= 0x2E80 && code < 0xFB00) || (code >= 0x20000 && code < 0x30000)) { if (!wasStrange) put("?"); strange = true; }
    // the rest (emoji, joiners, accents that stand alone) isn't shown
  }
  to[used] = 0;
  return used;
}
