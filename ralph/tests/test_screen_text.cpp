// screen_text.h: what names and news from outside look like on a screen that only has plain ASCII.
#include <cstdio>
#include <string>
#include "../../DeckOS/screen_text.h"
static int passed = 0, failed = 0;
static void is(const char* from, const char* wanted, size_t room = 256) {
  char out[300]; memset(out, 'X', sizeof(out)); size_t n = plainScreenText(from, out, room);
  bool ok = !strcmp(out, wanted) && n == strlen(out) && n < room && out[room] == 'X' && isPlainAscii(out); if (ok) ++passed; else { ++failed; printf("FAIL \"%s\" became \"%s\", not \"%s\"\n", from, out, wanted); }
}
int main() {
  is("Plain text, 100%!", "Plain text, 100%!"); is("", "");
  is(u8"Caf\u00e9 Zo\u00eb, \u00c5ngstr\u00f6m, Stra\u00dfe, \u00c6on, \u00feorn", "Cafe Zoe, Angstrom, Strasse, AEon, thorn");
  is(u8"\u0141\u00f3d\u017a, Dvo\u0159\u00e1k, \u0130stanbul, \u011euler, \u0152uvre, \u0218i, Nguy\u1ec5n \u1ef6 \u01b0", "Lodz, Dvorak, Istanbul, Guler, OEuvre, Si, Nguyen Y u");
  is(u8"\u201cIt\u2019s \u2018fine\u2019\u201d \u2013 he said\u2026", "\"It's 'fine'\" - he said...");
  is(u8"e\u0301te\u0301", "ete");                                    // names from a Mac: the accent is a letter of its own
  is(u8"Hi \U0001F600\U0001F468\u200D\U0001F469 there", "Hi  there");  // emoji
  is(u8"\u041f\u0440\u0438\u0432\u0435\u0442 \u4f60\u597d!", "? ?!");
  is(u8"\u20ac5 \u00a35 5\u00b7 \u00bd", "EUR5 GBP5 5* 1/2"); is("a\xC3", "a"); is("a\xE2\x80", "a"); is("\xFF\x80z", "z");
  is(u8"\u00e9\u00e9\u00e9\u00e9", "eee", 4); is(u8"ab\u2026", "ab.", 4); is("abc", "", 1);
  std::string all; for (int hi = 1; hi < 256; ++hi) for (int lo = 1; lo < 256; ++lo) { all = { (char)hi, (char)lo, (char)(lo ^ hi), 'z' }; char out[16]; plainScreenText(all.c_str(), out, sizeof(out)); if (!isPlainAscii(out)) { ++failed; printf("FAIL %02x %02x\n", hi, lo); } }
  ++passed; printf("screen_text: %d passed, %d failed\n", passed, failed); return failed != 0;
}
