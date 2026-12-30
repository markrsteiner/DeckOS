#pragma once
#include <stddef.h>
#include <stdint.h>

constexpr uint32_t TAPE_ONE = 65536;

template <size_t Count>
inline uint32_t tapeSpeedAt(uint32_t heldMs, const uint16_t (&times)[Count], const uint16_t (&speeds)[Count]) {
  for (size_t index = 1; index < Count; ++index) {
    if (heldMs >= times[index]) continue;
    uint32_t low = speeds[index - 1] * TAPE_ONE / 100;
    uint32_t rise = (speeds[index] - speeds[index - 1]) * TAPE_ONE / 100;
    return low + rise * (heldMs - times[index - 1]) / (times[index] - times[index - 1]);
  }
  return speeds[Count - 1] * TAPE_ONE / 100;
}

inline uint32_t forwardTapeSpeedAt(uint32_t heldMs) {
  constexpr uint16_t times[] = {0, 100, 330, 750, 1450, 2650, 4750, 8000, 11200};
  constexpr uint16_t speeds[] = {100, 106, 118, 134, 160, 200, 213, 225, 236};
  return tapeSpeedAt(heldMs, times, speeds);
}

inline uint32_t reverseTapeSpeedAt(uint32_t heldMs) {
  constexpr uint16_t times[] = {0, 300, 900, 2000, 3900, 6100};
  constexpr uint16_t speeds[] = {100, 110, 125, 145, 167, 192};
  return tapeSpeedAt(heldMs, times, speeds);
}

inline int32_t tapeMonoSample(const int16_t* samples, size_t frame, int channels) {
  return channels == 2 ? ((int32_t)samples[2 * frame] + samples[2 * frame + 1]) / 2 : samples[frame];
}

// Forward can compress in place. Reverse uses a separate output buffer and reads the input backward.
inline size_t renderTapeSamples(const int16_t* input, size_t frames, int channels, int16_t* output, size_t outputRoom,
                                uint32_t step, uint32_t& phase, bool reverse) {
  size_t rendered = 0;
  while ((phase >> 16) < frames && rendered < outputRoom) {
    size_t first = phase >> 16, next = first + 1 < frames ? first + 1 : first;
    if (reverse) { first = frames - 1 - first; next = frames - 1 - next; }
    int32_t low = tapeMonoSample(input, first, channels), high = tapeMonoSample(input, next, channels);
    output[rendered++] = low + (int32_t)(((int64_t)(high - low) * (phase & 0xffff)) >> 16);
    phase += step;
  }
  return rendered;
}

inline size_t renderTapeBlock(const int16_t* input, size_t frames, int channels, int16_t* output, size_t outputRoom,
                              uint32_t step, uint32_t& phase, bool reverse) {
  size_t rendered = renderTapeSamples(input, frames, channels, output, outputRoom, step, phase, reverse);
  uint32_t span = (uint32_t)frames * TAPE_ONE;
  phase = phase >= span ? phase - span : 0;
  return rendered;
}

inline void softenTapeJoin(int16_t* samples, size_t count, int16_t previousSample) {
  constexpr size_t joinSamples = 32;
  if (count > joinSamples) count = joinSamples;
  for (size_t index = 0; index < count; ++index) {
    int32_t weight = index + 1;
    samples[index] = (previousSample * (int32_t)(joinSamples - weight) + samples[index] * weight) / (int32_t)joinSamples;
  }
}
