// =====================================================================
//  Singing in the tutorial: turns blocks of sound into one loudness number each, and counts how long somebody has been
//  making noise. Five seconds from the middle stay in memory (SongSnippet), to be played back once and wiped. No hardware here: ralph/tests/test_tutorial_ear.cpp feeds it made-up
//  sound. The limits come from the MIC TEST screen's own guide (quiet about 10, speech over 1000). Check them on a real unit.
// =====================================================================
#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>

// The loudest sample, measured from the middle of the wave. stride 2 = left and right mixed in one block.
inline int soundLevel(const int16_t* samples, int count, int stride) {
  int loudest = 0;
  for (int side = 0; side < stride; ++side) {
    int64_t sum = 0; int used = 0;
    for (int i = side; i < count; i += stride) { sum += samples[i]; ++used; }
    int middle = used ? (int)(sum / used) : 0;
    for (int i = side; i < count; i += stride) { int away = samples[i] - middle; if (away < 0) away = -away; if (away > loudest) loudest = away; }
  }
  return loudest;
}

// The bit of singing that gets played back. It lives in memory lent by the app and nowhere else; forget() wipes it.
// 8000 samples a second in one byte each, like a phone line: the byte is the square root, so quiet parts keep their detail.
class SongSnippet {
 public:
  static constexpr int RATE = 8000, SAMPLES = RATE * 5, ENOUGH = RATE * 3 / 2;

  void borrow(int8_t* memory) { room = memory; used = 0; loudest = 0; settled = false; }   // SAMPLES bytes, or nullptr for none
  void forget() { if (room) memset(room, 0, SAMPLES); borrow(nullptr); }
  bool full() const { return !room || used >= SAMPLES; }
  bool ready() const { return room && used >= ENOUGH && loudest > 0; }
  uint32_t lengthMs() const { return (uint32_t)used * 1000 / RATE; }
  // A block straight from the microphone, 16000 a second. stride 2 = left and right mixed: the louder side is kept.
  void feed(const int16_t* samples, int count, int stride) {
    int side = 0;
    if (stride == 2) { int64_t left = 0, right = 0; for (int i = 0; i + 1 < count; i += 2) { left += samples[i] < 0 ? -samples[i] : samples[i]; right += samples[i + 1] < 0 ? -samples[i + 1] : samples[i + 1]; } side = right > left; }
    for (int i = side; i + stride < count && !full(); i += stride * 2) {
      const float value = (samples[i] + samples[i + stride]) * 0.5f;
      if (!settled) { middle = value; settled = true; }
      middle += (value - middle) * 0.01f;   // the wave's own middle isn't always zero
      float away = value - middle; const bool below = away < 0; if (below) away = -away;
      if (away > 32767) away = 32767;
      const int root = (int)(sqrtf(away / 32767) * 127 + 0.5f);
      if (root > loudest) loudest = root;
      room[used++] = (int8_t)(below ? -root : root);
    }
  }
  // Samples to play, quiet singers turned up. Silence before the start and after the end.
  void render(int from, int16_t* out, int count) const {
    const float top = (float)loudest * loudest, turnedUp = top > 0 ? 26000 / top : 0, most = 32767.0f / (127 * 127) * 24, gain = turnedUp < most ? turnedUp : most;
    for (int i = 0; i < count; ++i) {
      const int at = from + i;
      if (!room || at < 0 || at >= used) { out[i] = 0; continue; }
      const int edge = at < used - at ? at : used - at, value = room[at];
      out[i] = (int16_t)(value * (value < 0 ? -value : value) * gain * (edge < 240 ? edge / 240.0f : 1));
    }
  }
  // How loud it is at this moment, 0 to 1, for the picture.
  float level(uint32_t ms) const {
    const int from = (int)(ms * (RATE / 1000)); int best = 0;
    for (int at = from; room && at < from + 320 && at < used; ++at) { const int value = room[at] < 0 ? -room[at] : room[at]; if (value > best) best = value; }
    return loudest ? (float)(best * best) / (loudest * loudest) : 0;
  }

 private:
  int8_t* room = nullptr;
  int used = 0, loudest = 0;
  float middle = 0;
  bool settled = false;
};

class SingMeter {
 public:
  static constexpr uint32_t WARM_UP_MS = 1000, DEAD_MS = 2500, SONG_MS = 12000, BREATH_MS = 350;   // the microphone chip pops and settles for about a second
  static constexpr int SMALLEST_NOISE = 600, BARS = 40;

  void start(uint32_t nowMs) { *this = SingMeter(); startedMs = lastMs = nowMs; }

  // One block's loudness. Returns true once they have sung for SONG_MS in all. Stopping for a breath loses nothing.
  bool feed(int level, uint32_t nowMs) {
    if (level > 0) alive = true;
    const uint32_t passed = nowMs - lastMs > 200 ? 200 : nowMs - lastMs;
    lastMs = nowMs;
    if (nowMs - startedMs < WARM_UP_MS) return false;
    if (room < 0) room = level < 800 ? (float)level : 800.0f;   // louder than that is somebody already singing
    const float needed = threshold();
    const bool loud = level >= needed;
    if (!loud) room += (level < room ? 0.5f : 0.02f) * (level - room);   // follows the quiet parts only, so a long song isn't mistaken for the room
    if (loud) { lastLoudMs = nowMs; everSang = true; }
    if (everSang && nowMs - lastLoudMs <= BREATH_MS) sungMs += passed;
    float height = level > needed / 4 ? log2f(level / (needed / 4)) / 6 : 0;
    bars[newest = (newest + 1) % BARS] = (uint8_t)(255 * (height > 1 ? 1 : height));
    return sungMs >= SONG_MS;
  }
  float threshold() const { return room * 3 > SMALLEST_NOISE ? room * 3 : (float)SMALLEST_NOISE; }
  bool works(uint32_t nowMs) const { return alive || nowMs - startedMs < DEAD_MS; }   // even a quiet room is never exactly zero
  bool singingNow(uint32_t nowMs) const { return everSang && nowMs - lastLoudMs <= BREATH_MS; }
  bool atTheGoodPart() const { return part() >= 0.3f; }   // from here, five seconds sit in the middle of the song
  float part() const { return sungMs >= SONG_MS ? 1.0f : (float)sungMs / SONG_MS; }
  int bar(int back) const { return bars[(newest + BARS - back % BARS) % BARS]; }   // 0 = the newest, 0 to 255
  const char* cheer(uint32_t nowMs) const {
    const float done = part();
    if (!singingNow(nowMs)) return done == 0 ? "Sing for us!" : done < 0.7f ? "Hey... why'd you stop?" : "DO NOT QUIT.";
    return done < 0.2f ? "Louder!" : done < 0.45f ? "That's the stuff!" : done < 0.75f ? "Keep it up! To the chorus!" : "Belt it! Finish strong.";
  }
  const char* verdict() const { return part() >= 1 ? "Wow. I've heard a lot of singers. You were definitely one of them." : sungMs > 1500 ? "Short set. Leave them wanting more. Smart." : "Very quiet. Critics say it was brave."; }

 private:
  bool alive = false, everSang = false;
  float room = -1;
  uint8_t bars[BARS] = {};
  int newest = 0;
  uint32_t startedMs = 0, lastMs = 0, lastLoudMs = 0, sungMs = 0;
};
