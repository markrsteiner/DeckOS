// =====================================================================
//  An optional personal message near the end of the tutorial. This file is public: everything in it is blank, and then the
//  tutorial doesn't mention a message at all. To add one, create DeckOS/gift_private.h (git ignores it) with any of these lines, then build:
//      #define GIFT_TO "their name"
//      #define GIFT_FROM "your name"
//      #define GIFT_MESSAGE "What you want to say."
//  Firmware built with that file contains those words. build.bat puts PRIVATE in its name: don't share it.
//  No hardware here: tested in ralph/tests/test_gift_message.cpp.
// =====================================================================
#pragma once
#include <stdint.h>
#include <string.h>
#if !defined(GIFT_TEST) && __has_include("gift_private.h")
#include "gift_private.h"
#endif
#ifndef GIFT_TO
#define GIFT_TO ""
#endif
#ifndef GIFT_FROM
#define GIFT_FROM ""
#endif
#ifndef GIFT_MESSAGE
#define GIFT_MESSAGE ""
#endif

// The fonts only have plain ASCII. Accents become their plain letter, curly quotes and long dashes their simple ones, and
// anything else (emoji, other alphabets) is left out. Spaces are tidied; new lines are kept if `keepLines`.
inline void cleanGiftText(const char* from, char* to, int room, bool keepLines) {
  static const char latin[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty";   // U+00C0 to U+00FF
  int used = 0; bool space = false, line = false;
  auto put = [&](char c) {
    if (used && (space || line)) { if (used + 2 >= room) { used = room; return; } to[used++] = line ? '\n' : ' '; }
    space = line = false;
    if (used + 1 < room) to[used++] = c; else used = room;
  };
  if (room <= 0) return;
  for (const uint8_t* p = (const uint8_t*)from; *p && used < room;) {
    uint32_t code = *p++;
    if (code >= 0x80) {
      int more = code >= 0xF0 ? 3 : code >= 0xE0 ? 2 : code >= 0xC0 ? 1 : 0;
      code &= more == 3 ? 7 : more == 2 ? 15 : 31;
      if (!more) continue;
      for (; more && (*p & 0xC0) == 0x80; --more) code = code << 6 | (*p++ & 0x3F);
      if (more) continue;   // cut off in the middle
    }
    if (code == '\n') { if (keepLines) line = true; else space = true; }
    else if (code <= ' ' || code == 0xA0) space = true;
    else if (code < 0x7F) put((char)code);
    else if (code == 0xDF) { put('s'); put('s'); }
    else if (code >= 0xC0 && code <= 0xFF) put(latin[code - 0xC0]);
    else if (code == 0x2018 || code == 0x2019) put('\'');
    else if (code == 0x201C || code == 0x201D) put('"');
    else if (code >= 0x2010 && code <= 0x2015) put('-');
    else if (code == 0x2026) { put('.'); put('.'); put('.'); }
  }
  if (used >= room) used = room - 1;
  to[used] = 0;
}

struct GiftMessage {
  char to[48], from[48], body[481];
  void set(const char* recipient, const char* giver, const char* message) {
    cleanGiftText(recipient, to, sizeof(to), false);
    cleanGiftText(giver, from, sizeof(from), false);
    cleanGiftText(message, body, sizeof(body), true);
  }
  bool isEmpty() const { return !body[0]; }
};

// How many characters of `words` fit on one line. Breaks at spaces, and inside a word only if it's wider than the line.
// `width` is a callable: width(text) in pixels. `next` receives where the following line starts.
template <class Width>
int giftLineLength(const char* words, int maxWidth, Width&& width, const char*& next) {
  char line[64]; int fits = 0, lastSpace = -1, i = 0;
  for (; words[i] && words[i] != '\n' && i < (int)sizeof(line) - 1; ++i) {
    if (words[i] == ' ') lastSpace = i;
    line[i] = words[i]; line[i + 1] = 0;
    if (width(line) > maxWidth) break;
    fits = i + 1;
  }
  if (!words[i] || words[i] == '\n') { next = words + i + (words[i] == '\n'); return i; }
  if (lastSpace > 0 && lastSpace <= fits) { next = words + lastSpace + 1; return lastSpace; }
  if (fits < 1) fits = 1;
  next = words + fits; return fits;
}

// Card layout: the message starts higher when there is no To line. From always has its place at the bottom.
static constexpr int GIFT_TEXT_WIDTH = 212, GIFT_LINE_HEIGHT = 15;
inline int giftFirstLineY(const GiftMessage& gift) { return gift.to[0] ? 33 : 19; }
inline int giftLinesPerPage(const GiftMessage& gift) { return (94 - giftFirstLineY(gift)) / GIFT_LINE_HEIGHT; }
template <class Width>
int giftPageCount(const GiftMessage& gift, Width&& width) {
  int lines = 0;
  for (const char* p = gift.body; *p; ++lines) { const char* next; giftLineLength(p, GIFT_TEXT_WIDTH, width, next); p = next; }
  int perPage = giftLinesPerPage(gift);
  return lines ? (lines + perPage - 1) / perPage : 1;
}
