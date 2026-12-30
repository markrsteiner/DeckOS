// =====================================================================
//  IR press helpers. A capture of a HELD button holds the real frame followed by "button still held" frames (NEC repeat codes, or the
//  same frame again); replaying all of it makes fans, heaters and amplifiers step several times. The device sends captures as they are,
//  so the export must already be one press per button: irSinglePressLength() is the PC test's proof of that (test_ir_frames.cpp).
//  irKeyRepeatsWhenHeld() decides which keys repeat while held. Units are 1/32768 s ticks.
// =====================================================================
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

// A tap sends once. Holding a key that makes sense to hold (volume, arrows, speed...) repeats it, like a real remote.
static const uint32_t IR_HOLD_DELAY_MS = 450, IR_MIN_GAP_BETWEEN_SENDS_MS = 120;

// Held-key repeat speed (Settings > IR HOLD). The keyboard itself ticks every 70 ms, so FAST (every tick, about 14 a second) is the ceiling.
static const uint8_t IR_HOLD_SPEED_COUNT = 3;
static inline uint32_t irRepeatEveryMs(uint8_t speed) { return speed == 0 ? 220 : speed == 1 ? 110 : 60; }
static inline const char* irHoldSpeedText(uint8_t speed) { return speed == 0 ? "SLOW 4/S" : speed == 1 ? "MED 9/S" : "FAST 14/S"; }

// LED strength (Settings > IR POWER): the carrier's on-time share (more on-time = more light per pulse) and the pin's drive current
// (0 = about 5 mA ... 3 = about 40 mA; matters only if the LED hangs straight off the pin).
static const uint8_t IR_POWER_COUNT = 3;
static inline float irCarrierDuty(uint8_t level) { return level == 0 ? 0.25f : level == 1 ? 0.33f : 0.50f; }
static inline uint8_t irPinDriveStrength(uint8_t level) { return level == 0 ? 1 : level == 1 ? 2 : 3; }
static inline const char* irPowerText(uint8_t level) { return level == 0 ? "LOW" : level == 1 ? "MEDIUM" : "HIGH"; }

static const uint16_t IR_FRAME_GAP_UNITS = 196;   // a space of 6 ms or more ends a frame (NEC and Samsung leader spaces are 4.5 ms)

// NEC "still held" code: a 9 ms mark, a 2.25 ms space, one short mark.
static inline bool irIsNecRepeatCode(const uint16_t* pulses, size_t length) {
  return length >= 3 && length <= 4 && pulses[0] >= 250 && pulses[0] <= 340 && pulses[1] >= 55 && pulses[1] <= 100 && pulses[2] <= 30;
}

static inline bool irFramesMatch(const uint16_t* first, size_t first_length, const uint16_t* other, size_t other_length) {
  if (first_length != other_length) return false;
  for (size_t index = 0; index < first_length; ++index) {
    int difference = (int)first[index] - (int)other[index];
    if (difference < 0) difference = -difference;
    if (difference > 3 + (int)first[index] / 4) return false;
  }
  return true;
}

// Sony's 12/15-bit remotes start with a 2.4 ms mark and send a tap as three identical frames (their receivers expect that).
static inline bool irLooksLikeSony(const uint16_t* pulses, size_t count) { return count >= 4 && pulses[0] >= 70 && pulses[0] <= 90 && pulses[1] <= 30; }

// How many numbers of the capture to send for one press. Drops everything from the first "held" frame on (an NEC repeat code, or a
// frame identical to the first one beyond what the protocol needs); different later parts (two-part messages such as air conditioners)
// are kept. The result ends on a mark, so no trailing gap is sent.
static inline size_t irSinglePressLength(const uint16_t* pulses, size_t count) {
  const int frames_wanted = irLooksLikeSony(pulses, count) ? 3 : 1;
  int identical_frames_kept = 1;
  size_t first_end = 0;   // the first frame, including its closing gap
  while (first_end < count) {
    bool long_space = (first_end & 1) && pulses[first_end] >= IR_FRAME_GAP_UNITS;
    ++first_end;
    if (long_space) break;
  }
  size_t keep = count, start = first_end;
  while (start < count) {
    size_t end = start;
    while (end < count) {
      bool long_space = ((end - start) & 1) && pulses[end] >= IR_FRAME_GAP_UNITS;
      ++end;
      if (long_space) break;
    }
    bool is_repeat_code = irIsNecRepeatCode(pulses + start, end - start);
    bool is_same_frame = !is_repeat_code && irFramesMatch(pulses, first_end, pulses + start, end - start);
    if (is_same_frame && identical_frames_kept < frames_wanted) ++identical_frames_kept;
    else if (is_repeat_code || is_same_frame) { keep = start; break; }
    start = end;
  }
  if (keep > 0 && keep < count && keep % 2 == 0) --keep;   // end on a mark: the gap before the dropped frame goes too
  return keep;
}

// Should holding this button repeat it? Volume, arrows, speed and the like, yes; power, mute, mode, menu and inputs, no (they toggle).
static inline bool irKeyRepeatsWhenHeld(const char* label) {
  if (strstr(label, "VOL") || strchr(label, '+') || strchr(label, '-') || strstr(label, "TONE") || strstr(label, "BRIGHT") || strstr(label, "CONTRAST") ||
      strstr(label, "KEYSTONE") || strstr(label, "WARMER") || strstr(label, "COOLER")) return true;
  char word[16]; size_t length = 0;   // whole words, so SETUP is not UP
  for (const char* letter = label;; ++letter) {
    if (*letter && *letter != ' ' && *letter != '/') { if (length < sizeof(word) - 1) word[length++] = *letter; continue; }
    word[length] = 0;
    if (!strcmp(word, "UP") || !strcmp(word, "DOWN") || !strcmp(word, "LEFT") || !strcmp(word, "RIGHT")) return true;
    length = 0;
    if (!*letter) return false;
  }
}
