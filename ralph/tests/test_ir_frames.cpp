// REQUIRES: ir_frames.h remote_profiles.h
// One button press from a pulse capture: repeat frames are dropped, real frames are kept.
#include "test_support.h"
#include "ir_frames.h"
#include "remote_profiles.h"
#include <stdio.h>
#include <string.h>

int main() {
  // Example NEC frame + four NEC repeat codes (the 302,75 pairs)
  static const uint16_t fan_power[] = {
    149, 150, 19, 48, 19, 48, 19, 49, 18, 49, 18, 49, 19, 48, 19, 83, 18, 49, 19, 48, 19, 83, 18, 49, 18, 83, 19, 49, 18, 49, 18, 83,
    19, 48, 19, 49, 151, 150, 18, 49, 18, 49, 19, 49, 18, 49, 18, 49, 18, 49, 19, 83, 18, 49, 18, 49, 19, 83, 18, 49, 18, 83, 19, 48,
    19, 49, 18, 83, 19, 48, 19, 449, 302, 75, 18, 1701, 303, 74, 19, 1700, 303, 74, 19, 1700, 303, 74, 19, 1700, 303, 74, 19 };
  size_t fan_count = sizeof(fan_power) / sizeof(fan_power[0]);
  size_t fan_keep = irSinglePressLength(fan_power, fan_count);
  CHECK_EQUAL_INT((int)fan_keep, 71, "fan power: the frame up to its last mark, repeat codes dropped");
  CHECK(fan_keep % 2 == 1, "the result ends on a mark");
  CHECK(irIsNecRepeatCode(fan_power + 72, 3), "302,75,18 is a repeat code");
  CHECK(!irIsNecRepeatCode(fan_power, 4), "a real leader (149,150) is not a repeat code");

  // a frame sent twice (Samsung style): the second copy goes
  static const uint16_t twice[] = { 150, 150, 19, 48, 19, 83, 19, 48, 19, 600, 150, 150, 19, 48, 19, 83, 19, 48, 19, 600 };
  CHECK_EQUAL_INT((int)irSinglePressLength(twice, 20), 9, "an identical second frame is dropped");

  // a two-part message (different halves) is kept whole
  static const uint16_t two_parts[] = { 100, 50, 20, 40, 20, 90, 20, 900, 70, 70, 30, 30, 30, 90, 30, 1500 };
  CHECK_EQUAL_INT((int)irSinglePressLength(two_parts, 16), 16, "two different parts are both kept");

  // a single frame with no repeats is untouched
  static const uint16_t single[] = { 150, 150, 19, 48, 19, 83, 19 };
  CHECK_EQUAL_INT((int)irSinglePressLength(single, 7), 7, "a single frame stays as it is");
  CHECK_EQUAL_INT((int)irSinglePressLength(single, 0), 0, "empty stays empty");

  // Sony: a tap is three identical frames; a fourth (or any NEC repeat) is dropped
  static const uint16_t sony_one[] = { 79, 20, 40, 20, 20, 20, 40, 20, 20, 900 };
  uint16_t sony_four[40]; size_t sony_count = 0;
  for (int copy = 0; copy < 4; ++copy) for (uint16_t value : sony_one) sony_four[sony_count++] = value;
  CHECK(irLooksLikeSony(sony_four, sony_count), "a 2.4 ms leader is Sony");
  CHECK_EQUAL_INT((int)irSinglePressLength(sony_four, sony_count), 29, "Sony keeps three frames, ending on a mark");
  CHECK(!irLooksLikeSony(fan_power, fan_count), "the fan is not Sony");

  // which keys repeat while held
  CHECK(irKeyRepeatsWhenHeld("VOL +"), "VOL + repeats");
  CHECK(irKeyRepeatsWhenHeld("SPEED -"), "SPEED - repeats");
  CHECK(irKeyRepeatsWhenHeld("UP") && irKeyRepeatsWhenHeld("LEFT/SOURCE") && irKeyRepeatsWhenHeld("WARMER"), "arrows and temperature repeat");
  CHECK(!irKeyRepeatsWhenHeld("POWER") && !irKeyRepeatsWhenHeld("MUTE") && !irKeyRepeatsWhenHeld("SETUP") && !irKeyRepeatsWhenHeld("OK") && !irKeyRepeatsWhenHeld("HDMI 1"), "toggles do not repeat");

  // Verify every built-in raw key (if any) ends on a mark and has reasonable pulse count.
  int raw_checked = 0, bad = 0;
  for (const RemoteProfile& profile : remotes) {
    for (int index = 0; index < profile.count; ++index) {
      const RemoteKey& key = profile.keys[index];
      if (key.format != IrFormat::Raw) continue;
      ++raw_checked;
      if (!key.pulses || key.count < 3 || (key.count % 2) == 0) { ++bad; printf("  odd raw: %s %s count=%u\n", profile.label, key.label, key.count); }
    }
  }
  printf("ir_frames: checked %d Flipper-IRDB raw signals\n", raw_checked);
  CHECK_EQUAL_INT(bad, 0, "every raw IR signal has odd length (ends on a mark)");
  return finishTests("ir_frames");
}
