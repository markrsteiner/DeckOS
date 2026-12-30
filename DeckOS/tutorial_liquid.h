// =====================================================================
//  The screen as a glass of water: a few hundred particles that push each other apart and pull together (after Clavet,
//  Beaudoin and Poulin, "Particle-based Viscoelastic Fluid Simulation"), open at the top, to pour out by tipping it. No hardware
//  here: ralph/tests/test_tutorial_liquid.cpp pours it.
// =====================================================================
#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>

// ---------------------------------------------------------------- which way is down
// M5Unified doesn't say how the sensor sits in the Cardputer ADV, and not every Cardputer has one. So while they hold it to
// read the introduction, this learns which way "towards the bottom of the screen" is, to the nearest quarter turn.
class GlassTilt {
 public:
  static constexpr uint32_t QUIET_MS = 1000, FROZEN_MS = 4000;
  void start(uint32_t nowMs) { *this = GlassTilt(); lastGoodMs = lastChangeMs = nowMs; }

  // A reading in g. At rest it points up, away from the ground. `learning`: they are just reading the screen now.
  void feed(float x, float y, float z, uint32_t nowMs, bool learning) {
    float size = sqrtf(x * x + y * y + z * z);
    if (!(size > 0.05f && size < 20.0f)) return;   // also refuses "not a number"
    if (x != raw[0] || y != raw[1] || z != raw[2]) lastChangeMs = nowMs;   // a live sensor always flickers a little
    raw[0] = x; raw[1] = y; raw[2] = z;
    everRead = true; lastGoodMs = nowMs;
    if (!learning) return;
    sumX += (x - sumX) * 0.05f; sumY += (y - sumY) * 0.05f; sumZ += (z - sumZ) * 0.05f;
    if (++learned < 40 || sumX * sumX + sumY * sumY < 0.35f * 0.35f) return;   // lying flat says nothing about left and right
    // the screen's "up" is the nearest of the sensor's four directions; "right" follows from which side faces them
    if (fabsf(sumX) > fabsf(sumY)) { upX = sumX > 0 ? 1.0f : -1.0f; upY = 0; } else { upX = 0; upY = sumY > 0 ? 1.0f : -1.0f; }
    facing = sumZ < -0.15f ? -1.0f : 1.0f;
  }
  bool works(uint32_t nowMs) const { return everRead && nowMs - lastGoodMs < QUIET_MS && nowMs - lastChangeMs < FROZEN_MS; }
  // The pull on the water, in g: x to the right of the screen, y towards its bottom.
  void pull(float& x, float& y) const {
    const float up = raw[0] * upX + raw[1] * upY, right = (raw[0] * upY - raw[1] * upX) * facing;
    x = -right * 1.4f; y = up * 1.4f;   // a small tip should already do something
    const float size = sqrtf(x * x + y * y);
    if (size > 2.2f) { x *= 2.2f / size; y *= 2.2f / size; }   // a good shake splashes but doesn't explode
  }

 private:
  float raw[3] = { 0, 1, 0 }, sumX = 0, sumY = 0, sumZ = 0, upX = 0, upY = 1, facing = 1;
  int learned = 0;
  bool everRead = false;
  uint32_t lastGoodMs = 0, lastChangeMs = 0;
};

// ---------------------------------------------------------------- the water
class LiquidGlass {
 public:
  static constexpr int COUNT = 280, WIDTH = 240, HEIGHT = 135, LAST_DROPS = 34;   // with only this much left it counts as empty
  static constexpr uint32_t ARROW_MS = 1700;

  void start(uint32_t nowMs) {
    memset(this, 0, sizeof(*this));
    lastMs = nowMs; amount = COUNT;
    for (int i = 0; i < COUNT; ++i) {
      x[i] = 6 + (i % 28) * 8.4f + (i / 28 % 2) * 3; y[i] = 60 + (i / 28) * 7.2f;
      beforeX[i] = x[i]; beforeY[i] = y[i];
    }
  }
  // An arrow key tips it for a moment: for a Cardputer with no sensor, or anybody who would rather.
  void tip(float toX, float toY, uint32_t nowMs) { tipX = toX; tipY = toY; tippedMs = nowMs ? nowMs : 1; }

  // Moves the water on to now. True once it's empty.
  bool update(float pullX, float pullY, uint32_t nowMs) {
    if (tippedMs && nowMs - tippedMs < ARROW_MS) { pullX = tipX; pullY = tipY; } else tippedMs = 0;
    uint32_t passed = nowMs - lastMs; lastMs = nowMs;
    if (passed > 60) passed = 60;
    owedMs += (float)passed;
    for (int steps = 0; owedMs >= STEP_MS && steps < 4; ++steps, owedMs -= STEP_MS) move(pullX, pullY);
    if (owedMs > STEP_MS) owedMs = 0;   // too slow to keep up: run slower, never hang
    return amount <= LAST_DROPS;
  }
  float px(int i) const { return x[i]; }
  float py(int i) const { return y[i]; }
  float speed(int i) const { return fabsf(vx[i]) + fabsf(vy[i]); }
  int left() const { return amount; }   // particles 0 to left() - 1 are still in the glass
  float poured() const { return (float)(COUNT - amount) / (COUNT - LAST_DROPS); }   // 0 to 1, or a little over

 private:
  static constexpr float STEP_MS = 12.0f, REACH = 17.0f, REST = 1.2f, STIFF = 0.3f, NEAR_STIFF = 1.2f, PULL = 0.2f, TOP_SPEED = 9.0f;
  static constexpr int CELL_COLUMNS = 16, CELL_ROWS = 9;   // squares of REACH, a little spare at the edges
  static int cellOf(float px, float py) {
    int column = (int)(px / REACH), row = (int)(py / REACH);
    return (row < 0 ? 0 : row >= CELL_ROWS ? CELL_ROWS - 1 : row) * CELL_COLUMNS + (column < 0 ? 0 : column >= CELL_COLUMNS ? CELL_COLUMNS - 1 : column);
  }
  void keepInside(int i) {
    static constexpr float EDGE = 4.0f;
    if (x[i] < EDGE) x[i] = EDGE + (i % 7) * 0.02f; else if (x[i] > WIDTH - 1 - EDGE) x[i] = WIDTH - 1 - EDGE - (i % 7) * 0.02f;
    if (y[i] < EDGE) y[i] = EDGE + (i % 5) * 0.02f; else if (y[i] > HEIGHT - 1 - EDGE) y[i] = HEIGHT - 1 - EDGE - (i % 5) * 0.02f;
  }
  void move(float pullX, float pullY) {
    for (int i = 0; i < amount; ++i) {
      vx[i] = (vx[i] + pullX * PULL) * 0.995f; vy[i] = (vy[i] + pullY * PULL) * 0.995f;
      beforeX[i] = x[i]; beforeY[i] = y[i];
      x[i] += vx[i]; y[i] += vy[i];
      keepInside(i);
    }
    // sort into squares, so each particle only looks at its neighbors
    memset(first, 0, sizeof(first));
    for (int i = 0; i < amount; ++i) ++first[cellOf(x[i], y[i]) + 1];
    for (int c = 0; c < CELL_COLUMNS * CELL_ROWS; ++c) first[c + 1] = (uint16_t)(first[c + 1] + first[c]);
    memcpy(next, first, sizeof(next));
    for (int i = 0; i < amount; ++i) order[next[cellOf(x[i], y[i])]++] = (uint16_t)i;

    for (int i = 0; i < amount; ++i) {
      int column = (int)(x[i] / REACH), row = (int)(y[i] / REACH), found = 0;
      float density = 0, nearDensity = 0;
      for (int r = row - 1; r <= row + 1; ++r) for (int c = column - 1; c <= column + 1; ++c) {
        if (r < 0 || c < 0 || r >= CELL_ROWS || c >= CELL_COLUMNS) continue;
        for (int k = first[r * CELL_COLUMNS + c]; k < first[r * CELL_COLUMNS + c + 1] && found < MAX_NEAR; ++k) {
          int j = order[k]; if (j == i) continue;
          float dx = x[j] - x[i], dy = y[j] - y[i], away = dx * dx + dy * dy;
          if (away >= REACH * REACH) continue;
          float distance = sqrtf(away) + 0.0001f, q = 1 - distance / REACH;
          density += q * q; nearDensity += q * q * q;
          close[found] = (uint16_t)j; closeness[found] = q; towardX[found] = dx / distance; towardY[found] = dy / distance; ++found;
        }
      }
      const float push = STIFF * (density - REST), nearPush = NEAR_STIFF * nearDensity;
      float backX = 0, backY = 0;
      for (int n = 0; n < found; ++n) {
        const float q = closeness[n]; float shift = (push * q + nearPush * q * q) * 0.5f;
        if (shift > 1.5f) shift = 1.5f;
        const int j = close[n];
        x[j] += towardX[n] * shift; y[j] += towardY[n] * shift;
        backX -= towardX[n] * shift; backY -= towardY[n] * shift;
      }
      x[i] += backX; y[i] += backY;
    }
    bool out = false;
    for (int i = 0; i < amount; ++i) {
      if (!out && y[i] < 4.5f) {   // over the rim and gone: the last one takes its place. One a step, so it pours for a while
        out = true;
        --amount; x[i] = x[amount]; y[i] = y[amount]; beforeX[i] = beforeX[amount]; beforeY[i] = beforeY[amount]; --i;
        continue;
      }
      keepInside(i);
      vx[i] = x[i] - beforeX[i]; vy[i] = y[i] - beforeY[i];
      const float fast = fabsf(vx[i]) + fabsf(vy[i]);
      if (fast > TOP_SPEED) { vx[i] *= TOP_SPEED / fast; vy[i] *= TOP_SPEED / fast; }
    }
  }
  static constexpr int MAX_NEAR = 40;
  float x[COUNT], y[COUNT], vx[COUNT], vy[COUNT], beforeX[COUNT], beforeY[COUNT];
  uint16_t first[CELL_COLUMNS * CELL_ROWS + 1], next[CELL_COLUMNS * CELL_ROWS + 1], order[COUNT], close[MAX_NEAR];
  float closeness[MAX_NEAR], towardX[MAX_NEAR], towardY[MAX_NEAR];
  float owedMs, tipX, tipY;
  int amount;
  uint32_t lastMs, tippedMs;
};
