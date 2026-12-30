// REQUIRES: hid_keyboard.h
// The keyboard report builder.
#include "test_support.h"
#include "hid_keyboard.h"
#include <initializer_list>

static void report(uint8_t mods, bool fn, std::initializer_list<uint8_t> keys, uint8_t out[8]) {
  uint8_t usages[16]; size_t n = 0; for (uint8_t k : keys) usages[n++] = k;
  hidBuildKeyboardReport(mods, fn, usages, n, out);
}
static bool is(const uint8_t* got, std::initializer_list<uint8_t> want) { size_t i = 0; for (uint8_t w : want) if (got[i++] != w) return false; return true; }

int main() {
  uint8_t r[8];
  report(0, false, {}, r);                          CHECK(is(r, {0,0,0,0,0,0,0,0}), "no keys is the release report");
  report(0, false, {0x04}, r);                      CHECK(is(r, {0,0,0x04,0,0,0,0,0}), "a (usage 04)");
  report(0x02, false, {0x04}, r);                   CHECK(is(r, {2,0,0x04,0,0,0,0,0}), "shift + a");
  report(0x01 | 0x02 | 0x04, false, {0x04}, r);     CHECK(r[0] == 7, "ctrl+shift+alt bits");
  report(0xF8, false, {}, r);                       CHECK(r[0] == 0, "unknown modifier bits are dropped");
  report(0, false, {0x28}, r);                      CHECK(r[2] == 0x28, "enter passes straight through");
  report(0, false, {0x2A}, r);                      CHECK(r[2] == 0x2A, "backspace stays backspace");
  report(0, true, {0x2A}, r);                       CHECK(r[2] == HID_USAGE_DELETE, "Fn + backspace is delete");
  report(0, true, {0x33}, r);                       CHECK(r[2] == HID_USAGE_UP, "Fn + ; is up");
  report(0, true, {0x37}, r);                       CHECK(r[2] == HID_USAGE_DOWN, "Fn + . is down");
  report(0, true, {0x36}, r);                       CHECK(r[2] == HID_USAGE_LEFT, "Fn + , is left");
  report(0, true, {0x38}, r);                       CHECK(r[2] == HID_USAGE_RIGHT, "Fn + / is right");
  report(0, true, {0x35}, r);                       CHECK(r[2] == HID_USAGE_ESCAPE, "Fn + ` is escape");
  report(0, true, {0x04}, r);                       CHECK(r[2] == 0x04, "Fn leaves other keys alone");
  report(0, false, {0x33}, r);                      CHECK(r[2] == 0x33, "without Fn, ; is ;");
  report(0, false, {0x04, 0x05, 0x06}, r);          CHECK(is(r, {0,0,0x04,0x05,0x06,0,0,0}), "three keys at once");
  report(0, false, {0x04, 0x04}, r);                CHECK(is(r, {0,0,0x04,0,0,0,0,0}), "a repeated key is listed once");
  report(0, false, {0x04, 0, 0x05}, r);             CHECK(is(r, {0,0,0x04,0x05,0,0,0,0}), "zero usages are skipped");
  report(0, false, {4,5,6,7,8,9}, r);               CHECK(is(r, {0,0,4,5,6,7,8,9}), "exactly six keys fit");
  report(0, false, {4,5,6,7,8,9,10}, r);            CHECK(is(r, {0,0,1,1,1,1,1,1}), "seven keys is the rollover error");
  CHECK(sizeof(HID_KEYBOARD_REPORT_MAP) > 40 && HID_KEYBOARD_REPORT_MAP[0] == 0x05 && HID_KEYBOARD_REPORT_MAP[sizeof(HID_KEYBOARD_REPORT_MAP) - 1] == 0xC0, "report map is one closed collection");
  int opens = 0, closes = 0;
  for (size_t i = 0; i < sizeof(HID_KEYBOARD_REPORT_MAP); ++i) { if (HID_KEYBOARD_REPORT_MAP[i] == 0xA1 && i > 0 && HID_KEYBOARD_REPORT_MAP[i - 1] == 0x06 + 0) ++opens; }
  CHECK(opens == 1, "report map opens its Keyboard application collection");
  (void)closes;
  return finishTests("hid_keyboard");
}
