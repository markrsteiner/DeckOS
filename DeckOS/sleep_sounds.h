// =====================================================================
//  SLEEP SOUNDS generator (pure C++, no Arduino), so the PC tests can check it. Every sound is made on the fly at 24 kHz
//  from a little random-number generator and a few filters: nothing is stored, nothing repeats.
//    white   flat hiss                 pink    softer hiss (-3 dB per octave)     brown   deep rumble (-6 dB per octave)
//    rain    pink hiss plus droplets   ocean   rumble that swells and breaks       fan     steady rumble with a motor hum
//    fire    low rumble with crackles and the odd snap
// =====================================================================
#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>

static const uint32_t SLEEP_SOUND_SAMPLE_RATE = 24000;

enum SleepSoundKind : uint8_t { SOUND_WHITE = 0, SOUND_PINK, SOUND_BROWN, SOUND_RAIN, SOUND_OCEAN, SOUND_FAN, SOUND_FIRE, SLEEP_SOUND_COUNT };
static const char* const sleepSoundNames[SLEEP_SOUND_COUNT] = { "White noise", "Pink noise", "Brown noise", "Rain", "Ocean", "Fan", "Campfire" };
static const char* const sleepSoundDescriptions[SLEEP_SOUND_COUNT] = {
  "Even hiss, masks everything", "Softer hiss, like a waterfall", "Deep rumble, like a far river",
  "Steady rain with droplets", "Waves rolling in and out", "A box fan on low", "Crackling logs" };

// Sleep timer choices in minutes (0 = no timer).
static const uint8_t sleepTimerChoicesMinutes[] = { 0, 15, 30, 45, 60, 90 };
static const int sleepTimerChoiceCount = sizeof(sleepTimerChoicesMinutes) / sizeof(sleepTimerChoicesMinutes[0]);
static const uint32_t SLEEP_FADE_OUT_MS = 60000, SLEEP_FADE_IN_MS = 2000;

// Loudness 0..1 for the timer: full until the last minute, then a smooth fade to 0 at the end. No timer: always 1.
// Also a 2 s fade-in from the start.
inline float sleepSoundGain(uint32_t elapsedMs, uint32_t timerMs) {
  float gain = elapsedMs >= SLEEP_FADE_IN_MS ? 1.0f : (float)elapsedMs / SLEEP_FADE_IN_MS;
  if (timerMs) {
    if (elapsedMs >= timerMs) return 0;
    uint32_t left = timerMs - elapsedMs;
    if (left < SLEEP_FADE_OUT_MS) { float fraction = (float)left / SLEEP_FADE_OUT_MS; gain *= fraction * fraction; }
  }
  return gain;
}

class SleepSoundGenerator {
public:
  void start(SleepSoundKind kind, uint32_t seed = 0x9E3779B9u) {
    memset(this, 0, sizeof(*this));
    soundKind = kind;
    randomState = seed ? seed : 1;
    waveLengthSamples = nextWaveLength();
  }
  SleepSoundKind kind() const { return soundKind; }

  // Fills `count` samples; gain 0..1 scales them (the timer's fade).
  void render(int16_t* out, int count, float gain) {
    for (int index = 0; index < count; ++index) {
      float sample = nextSample() * gain;
      if (sample > 1) sample = 1; else if (sample < -1) sample = -1;
      out[index] = (int16_t)lrintf(sample * 32000.0f);
    }
  }

private:
  SleepSoundKind soundKind;
  uint32_t randomState;
  float pinkB0, pinkB1, pinkB2, brownLevel, lowPass, previousWhite, sampleClock;
  // rain droplets and fire crackles: a few overlapping decaying bursts
  float burstLevel[6], burstDecay[6];
  float burstHighPass;
  // ocean
  uint32_t wavePosition, waveLengthSamples;
  float waveStrength;

  float white() {   // xorshift32, -1..1
    randomState ^= randomState << 13; randomState ^= randomState >> 17; randomState ^= randomState << 5;
    return (int32_t)randomState / 2147483648.0f;
  }
  float chance() { return (randomState >> 8) / 16777216.0f; }   // 0..1 from the last draw
  float pink(float input) {   // Paul Kellet's economy pink filter
    pinkB0 = 0.99765f * pinkB0 + input * 0.0990460f;
    pinkB1 = 0.96300f * pinkB1 + input * 0.2965164f;
    pinkB2 = 0.57000f * pinkB2 + input * 1.0526913f;
    return (pinkB0 + pinkB1 + pinkB2 + input * 0.1848f) * 0.16f;
  }
  float brown(float input) { brownLevel = (brownLevel + 0.02f * input) / 1.02f; return brownLevel * 3.2f; }
  uint32_t nextWaveLength() { white(); return (uint32_t)((7.0f + 5.0f * chance()) * SLEEP_SOUND_SAMPLE_RATE); }

  void startBurst(float level, float decayPerSample) {
    int quietest = 0;
    for (int slot = 1; slot < 6; ++slot) if (burstLevel[slot] < burstLevel[quietest]) quietest = slot;
    burstLevel[quietest] = level; burstDecay[quietest] = decayPerSample;
  }
  float bursts(float noise) {   // sharp high-passed noise under the bursts' envelopes
    float highPassed = noise - burstHighPass; burstHighPass = noise;
    float envelope = 0;
    for (int slot = 0; slot < 6; ++slot) { envelope += burstLevel[slot]; burstLevel[slot] *= burstDecay[slot]; }
    return highPassed * envelope;
  }

  float nextSample() {
    float noise = white();
    switch (soundKind) {
      case SOUND_WHITE: return noise * 0.32f;
      case SOUND_PINK:  return pink(noise) * 0.72f;
      case SOUND_BROWN: return brown(noise) * 0.9f;
      case SOUND_RAIN: {
        if (chance() < 40.0f / SLEEP_SOUND_SAMPLE_RATE) { white(); startBurst(0.08f + 0.25f * chance(), 0.990f + 0.006f * chance()); }
        sampleClock += 1.0f / SLEEP_SOUND_SAMPLE_RATE;
        float gusts = 0.85f + 0.15f * sinf(sampleClock * 0.21f) * sinf(sampleClock * 0.07f);
        return pink(noise) * 0.55f * gusts + bursts(white()) * 0.5f;
      }
      case SOUND_OCEAN: {
        if (++wavePosition >= waveLengthSamples) { wavePosition = 0; waveLengthSamples = nextWaveLength(); white(); waveStrength = 0.6f + 0.4f * chance(); }
        if (!waveStrength) waveStrength = 0.8f;
        float phase = (float)wavePosition / waveLengthSamples;                  // 0..1 over one wave
        float swell = 0.5f - 0.5f * cosf(phase * 6.2831853f);                   // rises and falls
        swell = swell * swell * waveStrength;
        float rumble = brown(noise), hiss = pink(white());
        return rumble * (0.25f + 0.55f * swell) + hiss * 0.45f * swell;         // the break adds hiss
      }
      case SOUND_FAN: {
        lowPass += 0.12f * (noise - lowPass);
        sampleClock += 1.0f / SLEEP_SOUND_SAMPLE_RATE;
        if (sampleClock > 100.0f) sampleClock -= 100.0f;                        // keep the sine's phase precise
        float hum = 0.035f * sinf(6.2831853f * 90.0f * sampleClock) + 0.015f * sinf(6.2831853f * 180.0f * sampleClock);
        return brown(white()) * 0.55f + lowPass * 0.55f + hum;
      }
      case SOUND_FIRE: {
        if (chance() < 9.0f / SLEEP_SOUND_SAMPLE_RATE) { white(); startBurst(0.2f + 0.5f * chance(), 0.90f + 0.06f * chance()); }
        else if (chance() < 0.4f / SLEEP_SOUND_SAMPLE_RATE) startBurst(0.9f, 0.97f);   // a snap
        lowPass += 0.05f * (noise - lowPass);
        return brown(white()) * 0.45f + lowPass * 0.6f + bursts(white()) * 0.7f;
      }
      default: return 0;
    }
  }
};
