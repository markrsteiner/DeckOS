// PC checks for the tutorial's optional message (DeckOS/gift_message.h): blank, partial, very long and unsupported text, in the device's
// own fonts. Never uses gift_private.h.
// REQUIRES: gift_message.h
#define GIFT_TEST
#include "../tools/tutorial_fonts.h"
#include "tutorial_screen.h"
#include "test_support.h"
#include <random>
#include <string>
static int bodyWidth(const char* words) { return tutorialTextWidth(words, 1); }
struct Card { std::string text; bool fits = true, leave = false, ok = false; };
static Card draw(const GiftMessage& gift, int page) {
  static const TutorialColors c = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10 };
  MockCanvas canvas(240, 135); Card card; int lastBottom = 0;
  drawGiftCard(canvas, [&](const char* words, int x, int top, int size, bool centered, uint16_t color) {
    int w = tutorialTextWidth(words, size), left = centered ? x - w / 2 : x;
    card.fits = card.fits && left >= 0 && left + w <= (top < 110 ? 232 : 240) && top >= lastBottom && top + (size == 0 ? 9 : 12) <= 135; lastBottom = top + (size == 0 ? 9 : 12);
    card.text += words; card.text += '|'; card.leave = card.leave || strstr(words, LEAVE_HINT); card.ok = card.ok || strstr(words, "OK:");
    drawTutorialText(canvas, words, x, top, size, centered, color);
  }, bodyWidth, gift, page, c);
  return card;
}
static std::string clean(const char* s, int room = 200, bool lines = true) { char out[600]; memset(out, 'X', sizeof(out)); cleanGiftText(s, out, room, lines); return out; }
static std::string squeeze(const std::string& s) { std::string out; for (char ch : s) if (ch != ' ' && ch != '\n' && ch != '|') out += ch; return out; }

int main() {
  CHECK(!GIFT_TO[0] && !GIFT_FROM[0] && !GIFT_MESSAGE[0], "the public copy is blank");
  { GiftMessage none; none.set(GIFT_TO, GIFT_FROM, GIFT_MESSAGE); CHECK(none.isEmpty(), "so the public tutorial has no message in it"); }
  CHECK(clean("Jos\xC3\xA9 \xE2\x80\x9Chi\xE2\x80\x9D \xE2\x80\x94 it\xE2\x80\x99s ok\xE2\x80\xA6") == "Jose \"hi\" - it's ok...", "accents, quotes, dashes");
  CHECK(clean("\xF0\x9F\x8E\x84 Merry \xF0\x9F\x8E\x81 day \xE4\xBD\xA0") == "Merry day", "emoji and other alphabets are left out neatly");
  CHECK(clean("Stra\xC3\x9F" "e \xC3\x98 \xC3\xBF") == "Strasse O y", "a few special letters");
  CHECK(clean("  a \t b\n\n c  ") == "a b\nc" && clean("a\nb", 200, false) == "a b", "spaces and lines");
  CHECK(clean("ab\xC3") == "ab" && clean("\x80\xBF" "ab\xE2\x80") == "ab", "broken text is safe");
  CHECK(clean("abcdef", 4) == "abc" && clean("ab cd", 4).size() <= 3 && clean("abc", 1).empty(), "never writes past its room");

  CHECK(clean("a\xC3" "b") == "ab", "a broken letter leaves nothing behind");
  bool inside = true;   // guard bytes after the room, with every kind of character on the edge
  for (const char* piece : { "x", " x", "\n", "\xE2\x80\xA6", "\xC3\x9F", " \xE2\x80\xA6" }) for (int room = 1; room < 40; ++room) {
    std::string many; for (int i = 0; i < 60; ++i) many += piece; char out[60]; memset(out, '#', sizeof(out)); cleanGiftText(many.c_str(), out, room, true);
    for (int i = room; i < 60; ++i) inside = inside && out[i] == '#'; inside = inside && (int)strlen(out) < room;
  }
  CHECK(inside, "never touches memory past its room");

  const char* longName = "Bartholomew Wolfeschlegelsteinhausenbergerdorff the Third of Somewhere";
  std::string longWord(300, 'W'), longText; for (int i = 0; i < 90; ++i) longText += "exploring is fun ";
  const char* names[] = { "", "Sam", longName, "\xF0\x9F\x8E\x84" };
  std::string bodies[] = { "", "Hi.", "Line one\nLine two\nLine three\nLine four\nLine five\nLine six\nLine seven", longWord, longText, "\xE4\xBD\xA0\xE5\xA5\xBD" };
  for (const char* to : names) for (const char* from : names) for (const std::string& body : bodies) {
    GiftMessage gift; gift.set(to, from, body.c_str()); int pages = giftPageCount(gift, bodyWidth); std::string seen; bool good = true;
    for (int page = 0; page < pages; ++page) { Card card = draw(gift, page); good = good && card.fits && card.leave && card.ok; std::string t = card.text; if (gift.to[0]) t = t.substr(t.find('|') + 1); seen += t.substr(0, t.find(gift.from[0] ? "|From " : "|OK:") + 1); }
    CHECK(good, "every page fits and says how to go on or leave"); CHECK(squeeze(seen).find(squeeze(gift.body)) != std::string::npos || pages > 1, "a one-page message is all there");
    CHECK(pages >= 1 && pages <= 20, "a sensible number of pages");
    if (!to[0] || to == names[3]) CHECK(draw(gift, 0).text.find("To |") == std::string::npos && !gift.to[0], "no empty To line");
    if (!from[0]) CHECK(draw(gift, 0).text.find("From") == std::string::npos, "no empty From line");
    if (squeeze(body).empty() || body[0] == '\xE4') CHECK(gift.isEmpty(), "nothing readable means no message at all");
  }
  // every character of a long message appears exactly once, in order, over its pages
  GiftMessage gift; gift.set("Sam", "Alex", longText.c_str()); std::string all;
  for (const char* p = gift.body; *p;) { const char* next; int n = giftLineLength(p, GIFT_TEXT_WIDTH, bodyWidth, next); all += std::string(p, n); CHECK(next > p, "always moves on"); p = next; }
  CHECK(squeeze(all) == squeeze(gift.body), "nothing lost between lines");
  GiftMessage plain; plain.set("", "", ""); CHECK_EQUAL_INT(giftPageCount(plain, bodyWidth), 1, "an empty one is harmless");
  std::mt19937 dice(3); bool safe = true;
  for (int i = 0; i < 3000; ++i) { std::string junk; for (int n = dice() % 700; n; --n) junk += (char)(1 + dice() % 255); GiftMessage g; g.set(junk.c_str(), junk.c_str(), junk.c_str()); for (const char* p = g.body; *p; ++p) safe = safe && (*p == '\n' || (*p >= ' ' && *p < 127)); safe = safe && giftPageCount(g, bodyWidth) <= 100; }
  CHECK(safe, "random bytes are safe");
  return finishTests("gift_message");
}
