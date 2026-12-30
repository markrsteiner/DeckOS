// =====================================================================
//  Metronome timing math. The click is played on the device on an esp_timer
//  schedule; this is the part the PC can test. Plain C++.
// =====================================================================
#pragma once
#include <stdint.h>

static const int METRONOME_SLOWEST_BPM = 30, METRONOME_FASTEST_BPM = 600;   // up to 600 BPM

inline int clampTempo(int beatsPerMinute) {
  return beatsPerMinute < METRONOME_SLOWEST_BPM ? METRONOME_SLOWEST_BPM
       : beatsPerMinute > METRONOME_FASTEST_BPM ? METRONOME_FASTEST_BPM : beatsPerMinute;
}

inline uint32_t beatIntervalMicroseconds(int beatsPerMinute) { return 60000000UL / (uint32_t)clampTempo(beatsPerMinute); }

// Beat 0 of every bar is the accented click; 0 or 1 beats a bar = no accents.
inline bool beatIsAccent(uint32_t beatIndex, int beatsPerBar) {
  if (beatsPerBar <= 1) return false;
  return beatIndex % (uint32_t)beatsPerBar == 0;
}

// Tap tempo from tap times (ms, oldest first). Only taps after the last gap longer than 2 s count; then the average
// of the last (up to) 4 intervals. Fewer than 2 usable taps -> 0.
inline int tempoFromTaps(const uint32_t* tapTimesMs, int tapCount) {
  if (!tapTimesMs || tapCount < 2) return 0;
  static const uint32_t TAP_GAP_STARTS_OVER_MS = 2000;
  int firstUsable = 0;
  for (int index = 1; index < tapCount; ++index)
    if (tapTimesMs[index] - tapTimesMs[index - 1] > TAP_GAP_STARTS_OVER_MS) firstUsable = index;
  int usableTaps = tapCount - firstUsable;
  if (usableTaps < 2) return 0;
  int intervalCount = usableTaps - 1 > 4 ? 4 : usableTaps - 1;
  uint32_t totalMs = tapTimesMs[tapCount - 1] - tapTimesMs[tapCount - 1 - intervalCount];
  if (totalMs == 0) return METRONOME_FASTEST_BPM;
  uint32_t beatsPerMinute = (60000UL * (uint32_t)intervalCount + totalMs / 2) / totalMs;   // rounded
  return clampTempo((int)(beatsPerMinute > 100000 ? 100000 : beatsPerMinute));
}
