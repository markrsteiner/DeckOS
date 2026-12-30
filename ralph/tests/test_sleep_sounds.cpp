// REQUIRES: sleep_sounds.h
// SLEEP SOUNDS: every sound is audible but not clipping, centred on zero, the ocean swells, rain and fire have bursts,
// the same seed makes the same sound, and the timer fades in over 2 s and out over the last minute.
#include "test_support.h"
#include "sleep_sounds.h"
#include <math.h>
#include <vector>

struct SoundStats { double rms, mean, clippedFraction, peakToRms, loudestWindowRms, quietestWindowRms; };

static SoundStats measure(SleepSoundKind kind, int seconds) {
  SleepSoundGenerator generator; generator.start(kind, 12345);
  std::vector<int16_t> samples(SLEEP_SOUND_SAMPLE_RATE * seconds);
  for (size_t at = 0; at < samples.size(); at += 2400) generator.render(&samples[at], 2400, 1.0f);
  double sum = 0, squares = 0, peak = 0; size_t clipped = 0;
  for (int16_t sample : samples) { sum += sample; squares += (double)sample * sample; if (abs(sample) >= 31990) ++clipped; if (abs(sample) > peak) peak = abs(sample); }
  SoundStats stats{};
  stats.rms = sqrt(squares / samples.size()) / 32000.0;
  stats.mean = sum / samples.size() / 32000.0;
  stats.clippedFraction = (double)clipped / samples.size();
  stats.peakToRms = peak / 32000.0 / stats.rms;
  stats.loudestWindowRms = 0; stats.quietestWindowRms = 1e9;
  const size_t window = SLEEP_SOUND_SAMPLE_RATE;   // one second
  for (size_t start = SLEEP_SOUND_SAMPLE_RATE * 2; start + window <= samples.size(); start += window) {
    double windowSquares = 0;
    for (size_t index = start; index < start + window; ++index) windowSquares += (double)samples[index] * samples[index];
    double windowRms = sqrt(windowSquares / window) / 32000.0;
    if (windowRms > stats.loudestWindowRms) stats.loudestWindowRms = windowRms;
    if (windowRms < stats.quietestWindowRms) stats.quietestWindowRms = windowRms;
  }
  return stats;
}

int main() {
  SoundStats stats[SLEEP_SOUND_COUNT];
  for (int kind = 0; kind < SLEEP_SOUND_COUNT; ++kind) {
    stats[kind] = measure((SleepSoundKind)kind, 30);
    char label[96];
    printf("%-12s rms %.3f mean %+.4f clipped %.5f peak/rms %.1f windows %.3f..%.3f\n", sleepSoundNames[kind], stats[kind].rms, stats[kind].mean,
           stats[kind].clippedFraction, stats[kind].peakToRms, stats[kind].quietestWindowRms, stats[kind].loudestWindowRms);
    snprintf(label, sizeof(label), "%s is audible (rms 0.04-0.40)", sleepSoundNames[kind]);
    CHECK(stats[kind].rms > 0.04 && stats[kind].rms < 0.40, label);
    snprintf(label, sizeof(label), "%s hardly clips (< 0.1%% of samples)", sleepSoundNames[kind]);
    CHECK(stats[kind].clippedFraction < 0.001, label);
    snprintf(label, sizeof(label), "%s is centred (|mean| < 0.03)", sleepSoundNames[kind]);
    CHECK(fabs(stats[kind].mean) < 0.03, label);
  }
  CHECK(stats[SOUND_OCEAN].loudestWindowRms > 1.8 * stats[SOUND_OCEAN].quietestWindowRms, "the ocean swells (loudest second > 1.8x the quietest)");
  CHECK(stats[SOUND_WHITE].loudestWindowRms < 1.1 * stats[SOUND_WHITE].quietestWindowRms, "white noise is steady");
  CHECK(stats[SOUND_FAN].loudestWindowRms < 1.25 * stats[SOUND_FAN].quietestWindowRms, "the fan is steady");
  CHECK(stats[SOUND_FIRE].peakToRms > stats[SOUND_BROWN].peakToRms, "the fire crackles (peaks above the plain rumble)");
  CHECK(stats[SOUND_RAIN].peakToRms > stats[SOUND_PINK].peakToRms, "rain has droplets (peaks above plain pink noise)");

  // same seed, same sound; different seed, different sound
  { SleepSoundGenerator first, second, third; int16_t a[512], b[512], c[512];
    first.start(SOUND_RAIN, 7); second.start(SOUND_RAIN, 7); third.start(SOUND_RAIN, 8);
    first.render(a, 512, 1); second.render(b, 512, 1); third.render(c, 512, 1);
    CHECK(memcmp(a, b, sizeof(a)) == 0, "same seed, same samples");
    CHECK(memcmp(a, c, sizeof(a)) != 0, "another seed, other samples"); }
  { SleepSoundGenerator silent; int16_t out[256]; silent.start(SOUND_PINK); silent.render(out, 256, 0);
    bool allZero = true; for (int16_t sample : out) if (sample) allZero = false;
    CHECK(allZero, "gain 0 is silence"); }

  // the timer's fade
  CHECK(fabs(sleepSoundGain(0, 0) - 0) < 1e-6, "starts silent");
  CHECK(fabs(sleepSoundGain(1000, 0) - 0.5f) < 1e-6, "half way through the 2 s fade-in");
  CHECK(fabs(sleepSoundGain(5000, 0) - 1) < 1e-6, "full after the fade-in, no timer");
  CHECK(fabs(sleepSoundGain(10UL * 60000, 30UL * 60000) - 1) < 1e-6, "full with 20 minutes left");
  CHECK(fabs(sleepSoundGain(30UL * 60000 - 30000, 30UL * 60000) - 0.25f) < 1e-6, "a quarter with 30 s left (squared fade)");
  CHECK(sleepSoundGain(30UL * 60000, 30UL * 60000) == 0, "silent when the timer ends");
  CHECK(sleepSoundGain(31UL * 60000, 30UL * 60000) == 0, "and after it");
  CHECK_EQUAL_INT(sleepTimerChoicesMinutes[0], 0, "first timer choice is off");

  return finishTests("test_sleep_sounds");
}
