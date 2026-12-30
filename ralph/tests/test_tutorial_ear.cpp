// PC checks for singing in the tutorial (DeckOS/tutorial_ear.h), with made-up loudness.
// REQUIRES: tutorial_ear.h
#include "tutorial_ear.h"
#include "test_support.h"
#include <algorithm>
#include <math.h>
#include <random>
#include <vector>

static uint32_t sing(SingMeter& ear, uint32_t& now, int level, uint32_t forMs) { for (uint32_t end = now + forMs; now < end;) { now += 64; if (ear.feed(level, now)) return now; } return 0; }

int main() {
  int16_t wave[256]; for (int i = 0; i < 256; ++i) wave[i] = (int16_t)(500 + (i % 2 ? 300 : -300));
  CHECK_EQUAL_INT(soundLevel(wave, 256, 1), 300, "loudness is measured from the middle of the wave");
  for (int i = 0; i < 256; i += 2) { wave[i] = 100; wave[i + 1] = (int16_t)(i % 4 ? 900 : -900); }
  CHECK_EQUAL_INT(soundLevel(wave, 256, 2), 900, "in stereo the louder side counts"); CHECK_EQUAL_INT(soundLevel(wave, 0, 1), 0, "nothing is silent");

  { SingMeter ear; uint32_t now = 1000; ear.start(now); CHECK(!sing(ear, now, 12, 60000) && ear.part() == 0 && !ear.singingNow(now), "a quiet room never finishes"); CHECK(ear.works(now), "but the microphone works"); }
  { SingMeter ear; uint32_t now = 0; ear.start(now); sing(ear, now, 20000, 960); CHECK(ear.part() == 0, "the microphone's own pop while it settles isn't singing"); }
  { SingMeter ear; uint32_t now = 0; ear.start(now); sing(ear, now, 40, 1500); uint32_t from = now, done = sing(ear, now, 4000, 60000);
    CHECK(done && done - from >= 11500 && done - from <= 12800, "about twelve seconds of singing"); CHECK(ear.part() == 1 && !strcmp(ear.verdict(), "Wow. I've heard a lot of singers. You were definitely one of them."), "and it was heard"); }
  { SingMeter ear; uint32_t now = 0; ear.start(now); sing(ear, now, 40, 1500); sing(ear, now, 4000, 5000); float before = ear.part(); sing(ear, now, 40, 9000);
    CHECK(ear.part() >= before && ear.part() < before + 0.06f && !strcmp(ear.cheer(now), "Hey... why'd you stop?"), "stopping loses nothing and gains nothing"); CHECK(sing(ear, now, 4000, 9000) != 0, "they carry on where they were"); }
  { SingMeter ear; uint32_t now = 0; ear.start(now); sing(ear, now, 900, 1500); CHECK(!sing(ear, now, 1000, 60000), "a noisy fan isn't singing"); CHECK(sing(ear, now, 5000, 20000) != 0, "singing over the fan is"); }
  { SingMeter ear; uint32_t now = 0; ear.start(now); CHECK(ear.works(2000), "it gets time to start"); sing(ear, now, 0, 3000); CHECK(!ear.works(now) && ear.part() == 0, "exactly zero for three seconds is a dead microphone"); }
  { std::vector<int8_t> memory(SongSnippet::SAMPLES + 1, 77); SongSnippet kept; std::vector<int16_t> in(2048), out(SongSnippet::SAMPLES + 400); CHECK(kept.full() && !kept.ready(), "no memory: nothing to do, no harm"); kept.feed(in.data(), 2048, 1); kept.render(0, out.data(), 10); kept.forget();
    for (int stride : { 1, 2 }) for (int loud : { 900, 30000 }) {
      kept.borrow(memory.data()); int at = 0; while (!kept.full()) { for (int i = 0; i < 2048; ++i) in[i] = stride == 2 && i % 2 == 0 ? (int16_t)(i % 4 ? 5 : -5) : (int16_t)(400 + loud * sin((at + i / stride) * 6.2831853 * 440 / 16000)); at += 2048 / stride; kept.feed(in.data(), 2048, stride); }
      CHECK(kept.lengthMs() == 5000 && kept.ready() && memory[SongSnippet::SAMPLES] == 77, "five seconds and not a byte more"); kept.render(-200, out.data(), (int)out.size()); int peak = 0, rises = 0; for (int i = 8200; i < 16200; ++i) { peak = std::max(peak, abs(out[i])); rises += out[i - 1] < 0 && out[i] >= 0; }
      CHECK(peak > 18000 && peak < 32000, "a quiet singer is turned up, a loud one doesn't clip"); CHECK(rises >= 438 && rises <= 442, "at the same pitch"); CHECK(out[0] == 0 && out[199] == 0 && abs(out[202]) < 1500 && out.back() == 0, "it starts softly, with silence on both sides"); CHECK(kept.level(1000) > 0.8f && kept.level(9000) == 0, "the picture can follow it"); }
    kept.forget(); bool clean = true; for (int i = 0; i < SongSnippet::SAMPLES; ++i) clean = clean && memory[i] == 0; CHECK(clean && !kept.ready() && kept.full(), "forgetting wipes every byte"); }
  { std::mt19937 dice(22); SingMeter ear; uint32_t now = 0xFFFFF000u; ear.start(now); bool sane = true; for (int i = 0; i < 20000; ++i) { now += dice() % 500; ear.feed((int)(dice() % 32768), now); for (int b = 0; b < SingMeter::BARS; b += 7) sane = sane && ear.bar(b) >= 0 && ear.bar(b) <= 255; sane = sane && ear.part() >= 0 && ear.part() <= 1 && ear.cheer(now)[0]; }
    CHECK(sane, "random noise and a clock that wraps do no harm"); }
  return finishTests("tutorial_ear");
}
