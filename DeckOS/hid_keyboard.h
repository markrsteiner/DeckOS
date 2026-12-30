// =====================================================================
//  Bluetooth keyboard: turns what the Cardputer's keys say into a standard 8-byte USB/BLE keyboard report.
//  Pure logic, PC-tested in ralph/tests/test_hid_keyboard.cpp. The keyboard library already reports real HID usage
//  codes and the HID modifier byte (Ctrl = bit 0, Shift = bit 1, Alt = bit 2); what is added here is the Fn layer
//  (Fn + ; . , / are the arrows, Fn + ` is Esc, Fn + Backspace is Delete) and the "more than six keys" rule.
// =====================================================================
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

static const uint8_t HID_USAGE_ESCAPE = 0x29, HID_USAGE_DELETE = 0x4C, HID_USAGE_RIGHT = 0x4F, HID_USAGE_LEFT = 0x50,
                     HID_USAGE_DOWN = 0x51, HID_USAGE_UP = 0x52, HID_USAGE_BACKSPACE = 0x2A, HID_USAGE_ROLLOVER_ERROR = 0x01;

static inline uint8_t hidUsageWithFnLayer(uint8_t usage, bool fn_held) {
  if (!fn_held) return usage;
  switch (usage) {
    case 0x33: return HID_USAGE_UP;        // ;
    case 0x37: return HID_USAGE_DOWN;      // .
    case 0x36: return HID_USAGE_LEFT;      // ,
    case 0x38: return HID_USAGE_RIGHT;     // /
    case 0x35: return HID_USAGE_ESCAPE;    // `
    case HID_USAGE_BACKSPACE: return HID_USAGE_DELETE;
    default: return usage;
  }
}

// byte 0 modifiers, byte 1 reserved, bytes 2-7 up to six keys. A key is listed once; zero usages are skipped.
static inline void hidBuildKeyboardReport(uint8_t modifiers, bool fn_held, const uint8_t* usages, size_t usage_count, uint8_t report[8]) {
  memset(report, 0, 8);
  report[0] = modifiers & 0x07;   // only Ctrl, Shift and Alt exist on this keyboard
  size_t slot = 0;
  for (size_t index = 0; index < usage_count; ++index) {
    uint8_t usage = hidUsageWithFnLayer(usages[index], fn_held);
    if (!usage) continue;
    bool already = false;
    for (size_t earlier = 0; earlier < slot; ++earlier) if (report[2 + earlier] == usage) already = true;
    if (already) continue;
    if (slot == 6) { memset(report + 2, HID_USAGE_ROLLOVER_ERROR, 6); return; }   // too many keys at once
    report[2 + slot++] = usage;
  }
}

static const uint8_t HID_KEYBOARD_REPORT_MAP[] = {
  0x05, 0x01, 0x09, 0x06, 0xA1, 0x01,          // Generic Desktop, Keyboard, Application collection
  0x05, 0x07, 0x19, 0xE0, 0x29, 0xE7,          // Keyboard usages E0-E7: the modifier bits
  0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x08, 0x81, 0x02,
  0x95, 0x01, 0x75, 0x08, 0x81, 0x01,          // reserved byte
  0x95, 0x06, 0x75, 0x08, 0x15, 0x00, 0x25, 0x65,
  0x05, 0x07, 0x19, 0x00, 0x29, 0x65, 0x81, 0x00,   // six key usages
  0xC0
};
