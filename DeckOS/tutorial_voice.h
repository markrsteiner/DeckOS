// =====================================================================
//  How the Cardputer talks: when each letter of a line appears, and the muffled horn that sings its vowels. Also the drums,
//  plucked notes and backing track of the tutorial's games. Only arithmetic: ralph/tests/test_tutorial_voice.cpp checks it.
//
//  Everything here is a function of time, so the picture and the sound can't drift apart, and with the sound off the words
//  still arrive at the same pace.
// =====================================================================
#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>

static constexpr int VOICE_RATE = 16000;   // samples a second

// A cheap sine: turns (0 to 1 is a whole wave) to -1..1. Close enough for drums, and far quicker than sinf on the device.
inline float quickSine(float turns) {
  turns -= floorf(turns);
  float x = turns < 0.5f ? turns * 4 - 1 : turns * 4 - 3, half = 1 - x * x;
  return turns < 0.5f ? half : -half;
}
struct VoiceNoise {
  uint32_t state = 0x1234567;
  float next() { state ^= state << 13; state ^= state >> 17; state ^= state << 5; return (int32_t)state * (1.0f / 2147483648.0f); }
};

// ---------------------------------------------------------------- vowels
// Every vowel letter always makes the same sound: A "ah", E "eh", I and Y "ee", O "oh", U "oo". What tells them apart is where
// two parts of the horn's buzz stand out, in Hz.
struct VowelSound { float first, second, firstLoud, secondLoud; };
static constexpr VowelSound VOWELS[5] = { { 880, 1480, 0.80f, 0.55f }, { 540, 1900, 0.75f, 0.85f }, { 320, 2500, 0.80f, 1.25f }, { 540, 950, 0.75f, 0.50f }, { 300, 600, 0.85f, 0.22f } };
inline int vowelOf(char letter) {   // 0 to 4, or -1
  switch (letter | 32) { case 'a': return 0; case 'e': return 1; case 'i': case 'y': return 2; case 'o': return 3; case 'u': return 4; default: return -1; }
}

// ---------------------------------------------------------------- the pace of a sentence
class SpeechLine {
 public:
  static constexpr int MAX_LETTERS = 127, MAX_SYLLABLES = 56;
  // pitch in Hz; bend: how far it slides by the end; vowel: the first and last one in it ("you" goes from Y to U)
  struct Syllable { uint16_t startMs, lengthMs; float pitch, bend; uint8_t vowel, lastVowel; };

  // `slowness` 1 is its normal pace; 1.3 takes its time.
  void set(const char* line, float slowness = 1) {
    letters = 0; syllables = 0; total = 0;
    if (!line) line = "";
    float cursor = 60;
    int count = (int)strlen(line);
    if (count > MAX_LETTERS) count = MAX_LETTERS;
    for (int i = 0; i < count;) {
      if (!isWord(line[i])) { at[i] = (uint16_t)cursor; cursor += pauseAfter(line, i, count) * slowness; ++i; continue; }
      int end = i;
      while (end < count && (isWord(line[end]) || line[end] == '\'')) ++end;
      const uint32_t seed = hash(line + i, end - i);
      const float each = ((end - i <= 3 ? 50.0f : 40.0f) + (float)(seed % 13)) * slowness;   // some words come out quicker than others
      const float wordStart = cursor;
      for (int k = i; k < end; ++k) { at[k] = (uint16_t)cursor; cursor += each; }
      addSyllables(line, i, end, count, wordStart, each, seed);
      i = end;
    }
    letters = count;
    total = (uint32_t)cursor;
    for (int i = 0; i < syllables; ++i) {   // a voice sinks towards the end of what it has to say
      float along = syllables > 1 ? (float)i / (syllables - 1) : 0;
      sounds[i].pitch *= 1.12f - 0.24f * along;
    }
  }
  int length() const { return letters; }
  uint32_t durationMs() const { return total; }
  int lettersShown(uint32_t passedMs) const {
    if (passedMs >= total) return letters;
    int shown = 0;
    while (shown < letters && at[shown] <= passedMs) ++shown;
    return shown;
  }
  int syllableCount() const { return syllables; }
  const Syllable& syllable(int index) const { return sounds[index]; }
  // Which sound is being made at this moment, or -1 between words.
  int syllableAt(float ms) const {
    for (int i = 0; i < syllables; ++i) if (ms >= sounds[i].startMs && ms < sounds[i].startMs + sounds[i].lengthMs) return i;
    return -1;
  }
  // How far open its mouth is, 0 to 1.
  float mouth(uint32_t passedMs) const {
    int index = syllableAt((float)passedMs);
    if (index < 0) return 0;
    float along = (passedMs - sounds[index].startMs) / (float)sounds[index].lengthMs;
    return 0.35f + 0.65f * quickSine(along * 0.5f);
  }

 private:
  static bool isWord(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'); }
  static bool isVowel(char c) { return vowelOf(c) >= 0; }
  static uint32_t hash(const char* word, int length) { uint32_t h = 2166136261u; for (int i = 0; i < length; ++i) h = (h ^ (uint8_t)(word[i] | 32)) * 16777619u; return h ^ h >> 15; }
  static float pauseAfter(const char* line, int i, int count) {
    if (i + 1 >= count) return 40;   // nothing left to say
    switch (line[i]) {
      case ' ': return 45;
      case ',': return 170;
      case ':': return 230;
      case '.': case '!': case '?': return line[i + 1] == ' ' || line[i + 1] == '\n' ? 400.0f : 60.0f;
      default: return 45;
    }
  }
  void addSyllables(const char* line, int from, int end, int count, float wordStart, float each, uint32_t seed) {
    int starts[8], found = 0;
    bool inVowel = false, shout = end - from > 1;
    for (int k = from; k < end; ++k) {
      bool vowel = isVowel(line[k]);
      if (line[k] >= 'a' && line[k] <= 'z') shout = false;
      bool silentE = (line[k] | 32) == 'e' && k == end - 1 && found > 0;
      if (vowel && !inVowel && !silentE && found < 8) starts[found++] = k;
      inVowel = vowel;
    }
    if (!found) starts[found++] = from;   // "FN", "4"
    char after = end < count ? line[end] : '.';
    for (int s = 0; s < found && syllables < MAX_SYLLABLES; ++s) {
      float begin = s == 0 ? wordStart : wordStart + (starts[s] - from - 0.6f) * each;
      float finish = s + 1 < found ? wordStart + (starts[s + 1] - from - 0.6f) * each : wordStart + (end - from) * each + 25;
      const bool last = s + 1 == found;
      if (last && (after == '.' || after == '!' || after == '?')) finish += 90;   // wahhh
      uint32_t roll = seed >> (s * 5 % 24);
      Syllable& sound = sounds[syllables++];
      int k = starts[s], vowel = vowelOf(line[k]);
      if (vowel < 0) vowel = line[k] >= '0' && line[k] <= '9' ? DIGIT_VOWELS[line[k] - '0'] : 1;   // "FN" is "eff en"
      sound.vowel = sound.lastVowel = (uint8_t)vowel;
      while (k + 1 < end && isVowel(line[k]) && isVowel(line[k + 1])) sound.lastVowel = (uint8_t)vowelOf(line[++k]);
      sound.startMs = (uint16_t)begin;
      sound.lengthMs = (uint16_t)(finish - begin < 70 ? 70 : finish - begin);
      sound.pitch = 165.0f * (0.86f + (roll % 32) * 0.0095f) * (shout ? 1.18f : 1.0f);
      sound.bend = last && after == '?' ? 0.38f : last && after == '.' ? -0.22f : ((roll >> 5) % 16) * 0.016f - 0.12f;
    }
  }

  static constexpr uint8_t DIGIT_VOWELS[10] = { 3, 4, 4, 2, 3, 0, 2, 1, 1, 0 };   // zerO, One like U, twO like U, thrEE like I, fOur...
  uint16_t at[MAX_LETTERS + 1] = {};
  Syllable sounds[MAX_SYLLABLES] = {};
  int letters = 0, syllables = 0;
  uint32_t total = 0;
};

// The voice: a buzzing horn with a hand over the bell. The hand opens once a syllable, onto that syllable's vowel.
class WahVoice {
 public:
  void reset() { phase = low = band = low2 = band2 = loud = 0; }
  // `count` samples of `line`, starting `fromMs` into it. Fills the rest with silence.
  void render(const SpeechLine& line, float fromMs, int16_t* out, int count) {
    int index = -1;
    for (int i = 0; i < count; ++i) {
      const float ms = fromMs + i * (1000.0f / VOICE_RATE);
      if ((i & 15) == 0) {   // a millisecond at a time is smooth enough for the slow parts
        index = line.syllableAt(ms);
        if (index >= 0) {
          const SpeechLine::Syllable& s = line.syllable(index);
          const float along = (ms - s.startMs) / s.lengthMs;
          float open = 1.7f * quickSine(along * 0.5f); if (open > 1) open = 1;   // opens quickly and stays there, so the vowel can be heard
          if (s.lengthMs > 300) open *= 0.8f + 0.2f * quickSine(along * 2 + 0.25f);   // long ones waver
          float glide = (along - 0.3f) * 2.2f; glide = glide < 0 ? 0 : glide > 1 ? 1 : glide * glide * (3 - 2 * glide);
          const VowelSound &from = VOWELS[s.vowel], &to = VOWELS[s.lastVowel];
          const auto between = [glide](float a, float b) { return a + (b - a) * glide; };
          const float firstHz = 260 + (between(from.first, to.first) - 260) * open, second = between(from.second, to.second), secondHz = second + (1100 - second) * 0.3f * (1 - open);
          step = s.pitch * (1 + s.bend * along + 0.02f * quickSine(ms * 0.0055f)) / VOICE_RATE;
          tune = 2 * sinf(3.14159f * firstHz / VOICE_RATE); tune2 = 2 * sinf(3.14159f * secondHz / VOICE_RATE);   // the quick sine is a quarter off down here
          loud1 = between(from.firstLoud, to.firstLoud); loud2 = between(from.secondLoud, to.secondLoud) * (0.4f + 0.6f * open);
          const float left = s.lengthMs * (1 - along);
          target = (0.45f + 0.55f * open) * (left < 35 ? left / 35 : 1);
        } else target = 0;
      }
      loud += (target - loud) * 0.012f;
      phase += step; if (phase >= 1) phase -= 1;
      const float horn = phase * 2 - 1 + (phase < 0.3f ? 0.5f : -0.2f);
      low += tune * band;
      const float high = horn - low - 0.32f * band;
      band += tune * high;
      low2 += tune2 * band2;
      band2 += tune2 * (horn - low2 - 0.16f * band2);
      float wave = (band * loud1 + low * 0.25f + band2 * loud2) * loud;
      wave = wave / (1 + fabsf(wave) * 0.55f);
      out[i] = (int16_t)(wave * 27000);
    }
  }

 private:
  float phase = 0, step = 0, tune = 0.1f, tune2 = 0.4f, low = 0, band = 0, low2 = 0, band2 = 0, loud = 0, loud1 = 0.8f, loud2 = 0.4f, target = 0;
};

// ---------------------------------------------------------------- drums and notes
enum class DrumSound : uint8_t { Snare, Tom, Cymbal, Kick, Hat };
// How loud and where a drum is, `s` seconds after it was hit. `noise` is fresh noise, -1 to 1.
inline float drumWave(DrumSound drum, float s, float noise) {
  if (s < 0) return 0;
  switch (drum) {
    case DrumSound::Snare:  return s > 0.16f ? 0 : (noise * 0.75f + quickSine(s * 215) * 0.5f) * (1 - s / 0.16f) * (1 - s / 0.16f);
    case DrumSound::Tom:    return s > 0.24f ? 0 : quickSine(s * (150 - s * 210)) * 1.1f * (1 - s / 0.24f);
    case DrumSound::Kick:   return s > 0.16f ? 0 : quickSine(s * (165 - s * 420)) * 1.2f * (1 - s / 0.16f);
    case DrumSound::Hat:    return s > 0.04f ? 0 : noise * 0.35f * (1 - s / 0.04f);
    case DrumSound::Cymbal: { if (s > 0.6f) return 0; float left = 1 - s / 0.6f; return noise * 0.8f * left * left; }
  }
  return 0;
}
inline int drumSamples(DrumSound drum) { return (int)(VOICE_RATE * (drum == DrumSound::Cymbal ? 0.6f : drum == DrumSound::Tom ? 0.24f : 0.16f)); }
inline int8_t loudnessByte(float wave) { float v = wave * 110; return (int8_t)(v > 127 ? 127 : v < -127 ? -127 : v); }
// One hit, ready to play. Cymbals lose their low part, so they hiss instead of roar.
inline int renderDrum(DrumSound drum, int8_t* out, int room) {
  int count = drumSamples(drum); if (count > room) count = room;
  VoiceNoise noise; float before = 0;
  for (int i = 0; i < count; ++i) {
    float n = noise.next(), sharp = drum == DrumSound::Cymbal || drum == DrumSound::Hat ? (n - before) * 0.7f : n;
    before = n;
    out[i] = loudnessByte(drumWave(drum, (float)i / VOICE_RATE, sharp));
  }
  return count;
}
// A plucked string (a short loop of noise that softens as it goes round). Louder lows would only rattle the tiny speaker.
inline int renderPluck(float hz, float seconds, int8_t* out, int room) {
  float loop[128]; int period = (int)(VOICE_RATE / hz + 0.5f);
  if (period < 8) period = 8;
  if (period > 128) period = 128;
  // the loop can only be a whole number of samples long, and softening shortens it by 0.45: read it a little faster or slower
  const float speed = hz * (period - 0.45f) / VOICE_RATE;
  VoiceNoise noise;
  for (int i = 0; i < period; ++i) loop[i] = (i < period / 2 ? 0.7f : -0.7f) + noise.next() * 0.3f;
  int count = (int)(VOICE_RATE * seconds); if (count > room) count = room;
  float older = 0, newer = 0, ahead = 1;
  for (int i = 0, k = 0; i < count; ++i) {
    for (ahead += speed; ahead >= 1; ahead -= 1) {
      int next = k + 1 == period ? 0 : k + 1;
      older = newer; newer = loop[k];
      loop[k] = (loop[k] * 0.55f + loop[next] * 0.45f) * 0.998f;
      k = next;
    }
    const float value = older + (newer - older) * ahead;
    float tail = count - i < 400 ? (count - i) / 400.0f : 1;
    float driven = value * 1.8f; driven /= 1 + fabsf(driven);
    out[i] = loudnessByte(driven * 1.3f * tail);
  }
  return count;
}
// A short electronic note that slides from one pitch to another: the clicks and buzzes of the menus here.
inline int renderBlip(float fromHz, float toHz, float seconds, int8_t* out, int room) {
  int count = (int)(VOICE_RATE * seconds); if (count > room) count = room;
  float turns = 0;
  for (int i = 0; i < count; ++i) {
    float along = (float)i / count;
    turns += (fromHz + (toHz - fromHz) * along) / VOICE_RATE;
    float wave = quickSine(turns); wave = wave * 2.2f / (1 + fabsf(wave * 2.2f));
    out[i] = loudnessByte(wave * 0.8f * (1 - along) * (i < 24 ? i / 24.0f : 1));
  }
  return count;
}

// ---------------------------------------------------------------- the song
// The whole chorus of "Jingle Bells" (James Pierpont, 1857, so it belongs to everybody): sixteen bars and a count-in. Each note: which eighth it lands on, which of the four keys, how many half steps above A.
struct SongNote { uint8_t eighth, lane, pitch; };
static constexpr SongNote SONG_NOTES[] = {
  { 0, 0, 9 }, { 2, 0, 9 }, { 4, 0, 9 },                              // jin-gle bells
  { 8, 1, 9 }, { 10, 1, 9 }, { 12, 1, 9 },                            // jin-gle bells
  { 16, 2, 9 }, { 18, 3, 12 }, { 20, 0, 5 }, { 23, 1, 7 },            // jin-gle all the
  { 24, 2, 9 },                                                       // way
  { 32, 3, 10 }, { 34, 3, 10 }, { 36, 3, 10 }, { 39, 3, 10 },         // oh what fun it
  { 40, 3, 10 }, { 42, 2, 9 }, { 44, 2, 9 }, { 46, 2, 9 }, { 47, 2, 9 },   // is to ride in a
  { 48, 2, 9 }, { 50, 1, 7 }, { 52, 1, 7 }, { 54, 2, 9 },             // one-horse o-pen
  { 56, 1, 7 }, { 60, 3, 12 },                                        // sleigh, hey!
  { 64, 0, 9 }, { 66, 0, 9 }, { 68, 0, 9 },                           // and once more
  { 72, 1, 9 }, { 74, 1, 9 }, { 76, 1, 9 },
  { 80, 2, 9 }, { 82, 3, 12 }, { 84, 0, 5 }, { 87, 1, 7 },
  { 88, 2, 9 },
  { 96, 3, 10 }, { 98, 3, 10 }, { 100, 3, 10 }, { 103, 3, 10 },
  { 104, 3, 10 }, { 106, 2, 9 }, { 108, 2, 9 }, { 110, 2, 9 }, { 111, 2, 9 },
  { 112, 3, 12 }, { 114, 3, 12 }, { 116, 2, 10 }, { 118, 1, 7 },      // one-horse o-pen
  { 120, 0, 5 },                                                      // sleigh
};
static constexpr int SONG_NOTE_COUNT = sizeof(SONG_NOTES) / sizeof(SONG_NOTES[0]);
static constexpr int SONG_EIGHTH_MS = 220, SONG_COUNT_IN_MS = 8 * SONG_EIGHTH_MS, SONG_EIGHTHS = 128;
static constexpr int SONG_LENGTH_MS = SONG_COUNT_IN_MS + SONG_EIGHTHS * SONG_EIGHTH_MS + 900;
inline int songNoteMs(int index) { return SONG_COUNT_IN_MS + SONG_NOTES[index].eighth * SONG_EIGHTH_MS; }
inline float songNoteHz(int index) { return 220.0f * powf(2.0f, SONG_NOTES[index].pitch / 12.0f); }

// A shake of the sleigh bells: a hiss with a few tiny bells in it that don't agree with each other.
inline float sleighBells(float s, float hiss) {
  if (s < 0 || s > 0.13f) return 0;
  const float left = 1 - s / 0.13f;
  return (hiss * 0.5f + quickSine(s * 3650) * 0.22f + quickSine(s * 4730) * 0.2f + quickSine(s * 5570) * 0.16f) * left * left;
}

// Drums, bass and bells. The tune is theirs: it only sounds when they hit it.
class SongBacking {
 public:
  void render(float fromMs, int16_t* out, int count) {
    static constexpr uint8_t BASS[SONG_EIGHTHS / 8] = { 5, 5, 5, 5, 10, 5, 7, 12, 5, 5, 5, 5, 10, 5, 12, 5 };   // half steps above A, one for each bar
    for (int i = 0; i < count; ++i) {
      const float ms = fromMs + i * (1000.0f / VOICE_RATE);
      if (ms < 0 || ms >= SONG_COUNT_IN_MS + SONG_EIGHTHS * SONG_EIGHTH_MS + 600) { out[i] = 0; continue; }
      const int eighth = (int)(ms / SONG_EIGHTH_MS);
      const float s = (ms - eighth * SONG_EIGHTH_MS) * 0.001f, n = noise.next(), sharp = (n - before) * 0.7f;
      before = n;
      float wave = 0;
      if (eighth < 8) { if (eighth % 2 == 0) wave = quickSine(s * 900) * 0.7f * (s < 0.05f ? 1 - s / 0.05f : 0); }   // sticks: one two three four
      else if (eighth < 8 + SONG_EIGHTHS) {
        const int beat = (eighth - 8) % 8, bar = (eighth - 8) / 8;
        if (beat == 0 || beat == 4 || beat == 5) wave += drumWave(DrumSound::Kick, s, n) * 0.8f;
        if (beat == 2 || beat == 6) wave += drumWave(DrumSound::Snare, s, n) * 0.55f;
        wave += sleighBells(s, sharp) * (beat % 2 ? 0.45f : 1.0f);
        if (eighth != lastEighth) { lastEighth = eighth; bassStep = 110.0f * powf(2.0f, BASS[bar] / 12.0f) / VOICE_RATE; }
        bassTurns += bassStep; if (bassTurns >= 1) bassTurns -= 1;
        float bass = bassTurns * 2 - 1; bass = quickSine(bassTurns) * 0.6f + bass * 0.4f;
        wave += bass * 0.3f * (s < 0.2f ? 1 : s < 0.24f ? (0.24f - s) / 0.04f : 0);
      } else wave = drumWave(DrumSound::Cymbal, (ms - SONG_COUNT_IN_MS - SONG_EIGHTHS * SONG_EIGHTH_MS) * 0.001f, sharp);
      wave = wave / (1 + fabsf(wave) * 0.4f);
      out[i] = (int16_t)(wave * 17000);
    }
  }
 private:
  VoiceNoise noise;
  float before = 0, bassTurns = 0, bassStep = 0;
  int lastEighth = -1;
};
