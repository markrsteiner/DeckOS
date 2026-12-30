// PC checks for the glass of water (DeckOS/tutorial_liquid.h): it runs the right way, never explodes, stays in while
// it's held upright, and can be poured out by tipping, by any arrow but down, and however the sensor happens to be mounted.
// REQUIRES: tutorial_liquid.h
#include "tutorial_liquid.h"
#include "test_support.h"
#include <memory>
#include <random>
#include <utility>

struct Middle { float x, y; };
static Middle middleOf(const LiquidGlass& glass) { Middle m = { 0, 0 }; for (int i = 0; i < glass.left(); ++i) { m.x += glass.px(i) / glass.left(); m.y += glass.py(i) / glass.left(); } return m; }
static bool inside(const LiquidGlass& glass) { for (int i = 0; i < glass.left(); ++i) if (!(glass.px(i) >= 0 && glass.px(i) < 240 && glass.py(i) >= 0 && glass.py(i) < 135)) return false; return true; }
static void pour(LiquidGlass& glass, uint32_t& now, float x, float y, int ms) { for (int t = 0; t < ms; t += 25) glass.update(x, y, now += 25); }
// Seconds until it's empty, or 99.
static float emptied(float x, float y) { std::unique_ptr<LiquidGlass> glass(new LiquidGlass()); uint32_t now = 1000; glass->start(now); pour(*glass, now, 0, 1, 2000); for (int t = 0; t < 30000; t += 25) if (glass->update(x, y, now += 25)) return t / 1000.0f; return 99; }

int main() {
  std::unique_ptr<LiquidGlass> glass(new LiquidGlass());
  uint32_t now = 1000; glass->start(now); pour(*glass, now, 0, 1, 4000);
  CHECK(inside(*glass) && middleOf(*glass).y > 95, "held upright it lies at the bottom"); CHECK(glass->left() == LiquidGlass::COUNT, "and not a drop gets out");
  float calm = 0, top = 135; for (int i = 0; i < LiquidGlass::COUNT; ++i) { calm += glass->speed(i) / LiquidGlass::COUNT; if (glass->py(i) < top) top = glass->py(i); }
  CHECK(calm < 1.0f, "it settles"); CHECK(top < 100 && top > 50, "it fills a good part of the glass");
  pour(*glass, now, 0.15f, 1.0f, 1500); CHECK(middleOf(*glass).x > 130 && glass->left() > LiquidGlass::COUNT * 9 / 10, "tipped a little to the right, it runs right and stays in");
  for (const auto& way : { std::pair<float, float>(0, -1), std::pair<float, float>(0.9f, -0.4f), std::pair<float, float>(-0.9f, -0.4f), std::pair<float, float>(0.3f, -0.6f) }) {
    const float seconds = emptied(way.first, way.second); char what[80]; snprintf(what, sizeof(what), "tipped over %.1f, %.1f it's empty in %.1f s", way.first, way.second, seconds); printf("  %s\n", what); CHECK(seconds > 0.5f && seconds < 9, what); }
  { const float seconds = emptied(1, 0.0f); printf("  flat on its side: %.1f s\n", seconds); CHECK(emptied(0, 1) == 99, "held upright it never empties"); }

  const float keys[3][2] = { { 1.3f, -0.5f }, { -1.3f, -0.5f }, { 0, -1.3f } };
  for (const auto& key : keys) { glass->start(now); int presses = 0; bool empty = false; while (!empty && presses < 9) { glass->tip(key[0], key[1], now); ++presses; for (int t = 0; t < 1700 && !empty; t += 25) empty = glass->update(0, 1, now += 25); } printf("  an arrow: %d presses\n", presses); CHECK(empty && presses <= 5, "a few presses of an arrow pour it out, so it can be done without a sensor"); }

  { std::mt19937 dice(7); glass->start(now); bool sane = true; for (int i = 0; i < 6000; ++i) { float x = (int)(dice() % 440) / 100.0f - 2.2f, y = (int)(dice() % 440) / 100.0f - 2.2f; glass->update(x, y, now += dice() % 90); if (i % 50 == 0) sane = sane && inside(*glass); }
    CHECK(sane && inside(*glass), "two minutes of violent shaking: no explosions"); CHECK(glass->update(0, 1, now), "and that empties it too"); }
  { glass->start(0xFFFFFF00u); uint32_t late = 0xFFFFFF00u; pour(*glass, late, 0, 1, 3000); CHECK(inside(*glass) && middleOf(*glass).y > 90, "the clock may wrap"); glass->update(0, 1, late + 600000); CHECK(inside(*glass), "a ten-minute pause is only a pause"); }

  // The sensor, mounted any way round and on either side of the board. Tipped right must always mean right.
  for (int turn = 0; turn < 4; ++turn) for (float side : { 1.0f, -1.0f }) {
    GlassTilt tilt; uint32_t t = 0; tilt.start(t); char what[80];
    auto feel = [&](float right, float up, float out, bool learning, int times) {   // what the sensor would say: the screen's own directions, turned
      const float c = turn == 0 ? 1.0f : turn == 2 ? -1.0f : 0, s = turn == 1 ? 1.0f : turn == 3 ? -1.0f : 0, r = right * side;
      for (int i = 0; i < times; ++i) tilt.feed(r * c - up * s, r * s + up * c, out * side + (i % 2) * 0.001f, t += 20, learning);
    };
    feel(0.05f, 0.7f, 0.7f, true, 100); float x, y; snprintf(what, sizeof(what), "mounted %d quarter turns round, facing %s", turn, side > 0 ? "up" : "down");
    tilt.pull(x, y); CHECK(fabsf(x) < 0.2f && y > 0.7f, what); feel(-0.7f, 0.2f, 0.6f, false, 5); tilt.pull(x, y); CHECK(x > 0.7f, what); feel(0.7f, 0.2f, 0.6f, false, 5); tilt.pull(x, y); CHECK(x < -0.7f, what); feel(0, -0.8f, 0.5f, false, 5); tilt.pull(x, y); CHECK(y < -0.7f, what);
  }
  { GlassTilt tilt; tilt.start(0); CHECK(!tilt.works(10), "no sensor, no tilt"); tilt.feed(0, 0.7f, 0.7f, 100, false); CHECK(tilt.works(200) && !tilt.works(1200), "one that stops answering is noticed"); for (uint32_t t = 200; t < 9000; t += 50) tilt.feed(0, 0.7f, 0.7f, t, false); CHECK(!tilt.works(9000), "so is one that is stuck");
    tilt.feed(NAN, 1, 1, 9100, false); tilt.feed(900, 1, 1, 9100, false); float x, y; tilt.pull(x, y); CHECK(x == x && fabsf(x) < 3 && fabsf(y) < 3, "nonsense is ignored");
    tilt.start(0); for (uint32_t t = 0; t < 4000; t += 20) tilt.feed(0.02f, 0.03f, 1.0f, t, true); tilt.feed(0, 0.7f, 0.7f, 4000, false); tilt.pull(x, y); CHECK(y > 0.7f, "lying flat teaches it nothing wrong"); }
  return finishTests("tutorial_liquid");
}
