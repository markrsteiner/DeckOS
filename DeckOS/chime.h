// =====================================================================
//  DeckOS's little sound chip (retro console style: thwack,
//  blip, ding). Each sound is a short recipe of layers:
//  a wave (sine, triangle, square, 25 % pulse or noise), a pitch that can
//  glide from one note to another, a fast attack and an exponential decay.
//  The layers are mixed at 24 kHz with a soft clip into a buffer that only
//  exists while the sound plays, and M5's Speaker plays it (playRaw).
//  The metronome keeps its two clicks rendered while it runs (tight timing).
// =====================================================================
#pragma once
#include "core.h"
#include <math.h>

static const uint32_t CHIME_SAMPLE_RATE = 24000;

enum ChimeWave : uint8_t { WAVE_SINE, WAVE_TRIANGLE, WAVE_SQUARE, WAVE_PULSE, WAVE_NOISE };

struct ChimeLayer {
  uint16_t startMs, lengthMs;
  ChimeWave wave;
  float startHz, endHz;      // the pitch glides from startHz to endHz over the layer (blips, thumps)
  float level;               // 0..1 before the mix
  float attackMs, decayMs;   // decayMs: time for the level to fall to 1/e (37 %)
};

struct ChimeRecipe { const char* name; const ChimeLayer* layers; uint8_t count; uint16_t lengthMs; };

// ---------------------------------------------------------------- the sounds
// Tuned levels: call (unchanged); pager ~10 % softer; blip softer; ticks longer and the
// accent clearly different; "Bright" and the timer replaced; Classic and Gentle lower so nothing clips.
// Pager: a soft pulse blip into a two-note bell (G6 then C7) with a little shimmer.
static const ChimeLayer PAGER_LAYERS[] = {
  {   0,  16, WAVE_PULSE,    4186, 3300, 0.13f, 0, 5   },
  {   0, 420, WAVE_SINE,     1568, 1568, 0.49f, 3, 150 },
  {   0, 260, WAVE_SINE,     3136, 3136, 0.13f, 3, 70  },
  {   0, 120, WAVE_SINE,     5488, 5488, 0.05f, 2, 30  },
  {  95, 520, WAVE_SINE,     2093, 2093, 0.49f, 3, 190 },
  {  95, 300, WAVE_SINE,     4186, 4186, 0.11f, 3, 80  },
  {  95, 130, WAVE_SINE,     7325, 7325, 0.04f, 2, 30  },
};
// A phone call: the same bell, rung twice as a falling pair. 
static const ChimeLayer CALL_LAYERS[] = {
  {   0,  16, WAVE_PULSE,    3520, 2900, 0.18f, 0, 5   },
  {   0, 300, WAVE_SINE,     1319, 1319, 0.55f, 2, 110 },
  {   0, 200, WAVE_SINE,     2637, 2637, 0.15f, 2, 60  },
  { 150, 300, WAVE_SINE,     1047, 1047, 0.55f, 2, 120 },
  { 150, 200, WAVE_SINE,     2093, 2093, 0.15f, 2, 60  },
  { 330,  16, WAVE_PULSE,    3520, 2900, 0.18f, 0, 5   },
  { 330, 300, WAVE_SINE,     1319, 1319, 0.55f, 2, 110 },
  { 480, 340, WAVE_SINE,     1047, 1047, 0.55f, 2, 140 },
};
// Alarm 1 "Marimba" (replaces "Bright"): a wooden mallet motif - sine bodies with the marimba's ~4x partial that dies
// fast - up a third and back, A5 C#6 E6 C#6.
static const ChimeLayer ALARM_MARIMBA_LAYERS[] = {
  {   0, 220, WAVE_SINE,  880,  880, 0.42f, 1, 70 }, {   0,  40, WAVE_SINE, 3520, 3520, 0.10f, 0, 8 },
  { 120, 220, WAVE_SINE, 1109, 1109, 0.42f, 1, 70 }, { 120,  40, WAVE_SINE, 4436, 4436, 0.09f, 0, 8 },
  { 240, 220, WAVE_SINE, 1319, 1319, 0.42f, 1, 70 }, { 240,  40, WAVE_SINE, 5274, 5274, 0.08f, 0, 8 },
  { 360, 320, WAVE_SINE, 1109, 1109, 0.40f, 1, 110 }, { 360,  40, WAVE_SINE, 4436, 4436, 0.08f, 0, 8 },
};
// Alarm 2 "Classic": a two-tone bell, high then a fourth lower (levels down: it clipped a little).
static const ChimeLayer ALARM_CLASSIC_LAYERS[] = {
  {   0, 380, WAVE_SINE, 1760, 1760, 0.40f, 2, 140 }, {   0, 220, WAVE_SINE, 3520, 3520, 0.10f, 2, 60 },
  { 160, 420, WAVE_SINE, 1319, 1319, 0.40f, 2, 170 }, { 160, 240, WAVE_SINE, 2637, 2637, 0.10f, 2, 70 },
};
// Alarm 3 "Gentle": soft-attack low bells, C5 then G5, no thump and no bright overtones (the old end clipped and wasn't gentle).
static const ChimeLayer ALARM_GENTLE_LAYERS[] = {
  {   0, 700, WAVE_SINE,      523,  523, 0.36f, 25, 260 }, {   0, 400, WAVE_SINE, 1046, 1046, 0.07f, 25, 120 },
  { 260, 760, WAVE_SINE,      784,  784, 0.32f, 25, 280 }, { 260, 400, WAVE_SINE, 1568, 1568, 0.06f, 25, 120 },
};
// Timer / pomodoro done (replaces the falling bells + noise, "sounds like a car door"): a soft rising kalimba pluck,
// G5 B5 D6 then G6, each a sine with a quick 2x partial.
static const ChimeLayer TIMER_LAYERS[] = {
  {   0, 260, WAVE_SINE,  784,  784, 0.38f, 1, 90 },  {   0,  60, WAVE_SINE, 1568, 1568, 0.10f, 0, 15 },
  {  90, 260, WAVE_SINE,  988,  988, 0.38f, 1, 90 },  {  90,  60, WAVE_SINE, 1976, 1976, 0.10f, 0, 15 },
  { 180, 260, WAVE_SINE, 1175, 1175, 0.38f, 1, 90 },  { 180,  60, WAVE_SINE, 2349, 2349, 0.10f, 0, 15 },
  { 270, 520, WAVE_SINE, 1568, 1568, 0.42f, 1, 200 }, { 270,  80, WAVE_SINE, 3136, 3136, 0.10f, 0, 20 },
};
// Metronome: a woody tick (a noise tick over a falling sine, longer than before); the first beat a clearly different,
// higher block with a triangle crack.
static const ChimeLayer TICK_LAYERS[] = {
  { 0, 10, WAVE_NOISE,    0,    0,    0.30f, 0, 2  },
  { 0, 70, WAVE_SINE,     1250, 950,  0.55f, 0, 18 },
};
static const ChimeLayer TICK_ACCENT_LAYERS[] = {
  { 0, 12, WAVE_NOISE,    0,    0,    0.40f, 0, 2.5f },
  { 0, 90, WAVE_TRIANGLE, 2800, 2300, 0.50f, 0, 22   },
  { 0, 90, WAVE_SINE,     1870, 1500, 0.35f, 0, 26   },
};
// Settings > SOUND TEST: a soft blip up (triangle, quieter).
static const ChimeLayer BLIP_LAYERS[] = {
  {  0, 70, WAVE_TRIANGLE, 880, 1320, 0.22f, 2, 30 },
  { 55, 90, WAVE_TRIANGLE, 1320, 1760, 0.18f, 2, 35 },
};

#define CHIME_RECIPE(name, layers, lengthMs) { name, layers, (uint8_t)(sizeof(layers) / sizeof(layers[0])), lengthMs }
enum ChimeSound : uint8_t { CHIME_PAGER, CHIME_CALL, CHIME_ALARM_BRIGHT, CHIME_ALARM_CLASSIC, CHIME_ALARM_GENTLE, CHIME_TIMER,
                            CHIME_TICK, CHIME_TICK_ACCENT, CHIME_BLIP, CHIME_COUNT };
static const ChimeRecipe CHIME_RECIPES[CHIME_COUNT] = {
  CHIME_RECIPE("PAGER", PAGER_LAYERS, 620),
  CHIME_RECIPE("CALL", CALL_LAYERS, 830),
  CHIME_RECIPE("ALARM MARIMBA", ALARM_MARIMBA_LAYERS, 690),
  CHIME_RECIPE("ALARM CLASSIC", ALARM_CLASSIC_LAYERS, 590),
  CHIME_RECIPE("ALARM GENTLE", ALARM_GENTLE_LAYERS, 1030),
  CHIME_RECIPE("TIMER", TIMER_LAYERS, 800),
  CHIME_RECIPE("TICK", TICK_LAYERS, 72),
  CHIME_RECIPE("TICK ACCENT", TICK_ACCENT_LAYERS, 92),
  CHIME_RECIPE("BLIP", BLIP_LAYERS, 150),
};

// ---------------------------------------------------------------- rendering
// Renders samples [from, from + count) of a recipe into out. The sound is made a few milliseconds at a time, so playing
// one never needs a big block of memory (the first version rendered the whole sound at once: 38-49 KB, which wasn't there
// while a radio stream was playing, so the alert came out silent - found on the device, 2026-11-28).
size_t chimeLengthSamples(ChimeSound sound) { return (size_t)CHIME_RECIPES[sound].lengthMs * CHIME_SAMPLE_RATE / 1000; }

void renderChimeRange(ChimeSound sound, size_t from, size_t count, int16_t* out) {
  const ChimeRecipe& recipe = CHIME_RECIPES[sound];
  static uint32_t noiseState = 0x9E3779B9u;
  for (size_t position = 0; position < count; ++position) {
    float timeMs = (from + position) * 1000.0f / CHIME_SAMPLE_RATE;
    float mix = 0;
    for (uint8_t layerIndex = 0; layerIndex < recipe.count; ++layerIndex) {
      const ChimeLayer& layer = recipe.layers[layerIndex];
      float local = timeMs - layer.startMs;
      if (local < 0 || local >= layer.lengthMs) continue;
      float progress = local / layer.lengthMs;
      // the phase of a gliding pitch: integral of the frequency over time
      float seconds = local / 1000.0f;
      float glide = layer.endHz - layer.startHz;
      float cycles = layer.startHz * seconds + 0.5f * glide * seconds * progress;
      float phase = cycles - floorf(cycles);
      float value;
      switch (layer.wave) {
        case WAVE_SINE:     value = sinf(phase * 6.2831853f); break;
        case WAVE_TRIANGLE: value = phase < 0.5f ? phase * 4 - 1 : 3 - phase * 4; break;
        case WAVE_SQUARE:   value = phase < 0.5f ? 0.7f : -0.7f; break;   // squares are loud: a little lower
        case WAVE_PULSE:    value = phase < 0.25f ? 0.7f : -0.7f; break;
        default:            noiseState ^= noiseState << 13; noiseState ^= noiseState >> 17; noiseState ^= noiseState << 5;
                            value = ((int32_t)(noiseState & 0xFFFF) - 32768) / 32768.0f; break;
      }
      float envelope = layer.attackMs > 0 && local < layer.attackMs ? local / layer.attackMs : expf(-(local - layer.attackMs) / layer.decayMs);
      float tailMs = layer.lengthMs - local;   // a short fade at the very end so a layer never stops with a click
      if (tailMs < 3) envelope *= tailMs / 3;
      mix += value * envelope * layer.level;
    }
    float soft = mix / (1.0f + fabsf(mix) * 0.6f);   // soft clip: several layers together never crack
    out[position] = (int16_t)(soft * 30000);
  }
}

// The whole sound in one buffer (free() it): only for short sounds such as the metronome's clicks.
int16_t* renderChime(ChimeSound sound, size_t& samples) {
  samples = chimeLengthSamples(sound);
  int16_t* out = (int16_t*)malloc(samples * sizeof(int16_t));
  if (out) renderChimeRange(sound, 0, samples, out);
  return out;
}

// ---------------------------------------------------------------- playing
// M5's Speaker queues two pieces per channel; two 75 ms buffers (3.6 KB) are filled alternately as pieces finish.
// chimeService() must be called while a sound plays (the alert loop and the blocking waits below do).
static const size_t CHIME_CHUNK_SAMPLES = 1800;
static const uint8_t CHIME_SPEAKER_CHANNEL = 7;
struct ChimePlayer {
  int16_t* buffers[2] = { nullptr, nullptr };
  int nextBuffer = 0;
  ChimeSound sound = CHIME_PAGER;
  size_t total = 0, rendered = 0;
  bool active = false;
};
ChimePlayer chimePlayer;

void chimeRelease() {
  if (chimePlayer.active) M5Cardputer.Speaker.stop(CHIME_SPEAKER_CHANNEL);
  chimePlayer.active = false;
  free(chimePlayer.buffers[0]); free(chimePlayer.buffers[1]);
  chimePlayer.buffers[0] = chimePlayer.buffers[1] = nullptr;
}

bool chimeIsActive() { return chimePlayer.active; }

void chimeService() {
  ChimePlayer& player = chimePlayer;
  if (!player.active) return;
  while (player.rendered < player.total && M5Cardputer.Speaker.isPlaying(CHIME_SPEAKER_CHANNEL) < 2) {
    size_t count = min(CHIME_CHUNK_SAMPLES, player.total - player.rendered);
    int16_t* buffer = player.buffers[player.nextBuffer];
    renderChimeRange(player.sound, player.rendered, count, buffer);
    if (!M5Cardputer.Speaker.playRaw(buffer, count, CHIME_SAMPLE_RATE, false, 1, CHIME_SPEAKER_CHANNEL, false)) break;
    player.nextBuffer ^= 1;
    player.rendered += count;
  }
  if (player.rendered >= player.total && M5Cardputer.Speaker.isPlaying(CHIME_SPEAKER_CHANNEL) == 0) chimeRelease();   // done: the memory goes back
}

// Starts a sound. wait = true returns when it has finished; false returns at once and the caller keeps calling chimeService().
bool playChime(ChimeSound sound, bool wait) {
  chimeRelease();
  ChimePlayer& player = chimePlayer;
  player.buffers[0] = (int16_t*)malloc(CHIME_CHUNK_SAMPLES * sizeof(int16_t));
  player.buffers[1] = (int16_t*)malloc(CHIME_CHUNK_SAMPLES * sizeof(int16_t));
  if (!player.buffers[0] || !player.buffers[1]) {
    logf(LEVEL_WARN, "SOUND", "no memory for the %s sound (%luK free, biggest block %luK)", CHIME_RECIPES[sound].name,
         (unsigned long)(ESP.getFreeHeap() / 1024), (unsigned long)(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) / 1024));
    chimeRelease();
    return false;
  }
  player.sound = sound; player.total = chimeLengthSamples(sound); player.rendered = 0; player.nextBuffer = 0; player.active = true;
  chimeService();
  if (wait) {
    uint32_t startMs = millis();
    while (player.active && millis() - startMs < 4000) { chimeService(); delay(2); }
    chimeRelease();
  }
  return true;
}

// The metronome's two clicks, rendered once while it runs (played from its timer, so no work per beat).
struct MetronomeClicks { int16_t* tick = nullptr; int16_t* accent = nullptr; size_t tickSamples = 0, accentSamples = 0; };
MetronomeClicks metronomeClicks;
bool prepareMetronomeClicks() {
  if (!metronomeClicks.tick) metronomeClicks.tick = renderChime(CHIME_TICK, metronomeClicks.tickSamples);
  if (!metronomeClicks.accent) metronomeClicks.accent = renderChime(CHIME_TICK_ACCENT, metronomeClicks.accentSamples);
  return metronomeClicks.tick && metronomeClicks.accent;
}
void releaseMetronomeClicks() {
  free(metronomeClicks.tick); free(metronomeClicks.accent);
  metronomeClicks = MetronomeClicks();
}
