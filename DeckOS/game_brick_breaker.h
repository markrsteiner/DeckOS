// =====================================================================
//  BRICK BREAKER: 10x6 multi-HP rounded brick layouts, 5 stages, angled
//  paddle bounce, multi-ball trail, and falling power-ups.
// =====================================================================
#pragma once
#include "games_common.h"

struct BrickState {
  static constexpr int COLS = 10;
  static constexpr int ROWS = 6;
  static constexpr int MAX_BALLS = 3;
  static constexpr int MAX_DROPS = 6;
  static constexpr int GRID_LEFT = 5;
  static constexpr int GRID_TOP = 29;
  static constexpr int BRICK_W = 22;
  static constexpr int BRICK_H = 7;
  static constexpr int GAP = 1;
  static constexpr int PADDLE_Y = CONTENT_BOTTOM - 7;

  struct Ball {
    bool active = false;
    bool stuck = false;
    float x = 0, y = 0, vx = 0, vy = 0;
    float trailX[3] = {}, trailY[3] = {};
  };
  struct Drop {
    bool active = false;
    float x = 0, y = 0, vy = 0;
    char kind = 'W';   // W=wide, M=multi-ball, S=slow, +=life
  };

  uint8_t bricks[ROWS][COLS] = {};
  Ball balls[MAX_BALLS];
  Drop drops[MAX_DROPS];

  float paddleX = 120;
  int basePaddleW = 34;
  int paddleW = 34;
  uint16_t wideTimer = 0;
  uint16_t slowTimer = 0;

  uint32_t score = 0;
  int level = 1;
  int lives = 3;
  bool gameOver = false;
  uint32_t gameOverAtMs = 0;
  bool newBest = false;
  bool paused = false;
  GameDifficulty diff = DIFF_MEDIUM;
};

static inline float brkBallSpeed(GameDifficulty d, int level, bool slow) {
  float base = d == DIFF_EASY ? 1.85f : d == DIFF_MEDIUM ? 2.25f : d == DIFF_HARD ? 2.65f : 3.05f;
  float spd = base + min(1.3f, (level - 1) * 0.16f);
  return slow ? spd * 0.72f : spd;
}

static inline void brkAttachBall(BrickState& st) {
  for (auto& b : st.balls) b.active = false;
  auto& b = st.balls[0];
  b.active = true; b.stuck = true;
  b.x = st.paddleX; b.y = BrickState::PADDLE_Y - 4;
  b.vx = 0; b.vy = 0;
  for (int i = 0; i < 3; ++i) { b.trailX[i] = b.x; b.trailY[i] = b.y; }
}

static inline void brkBuildLevel(BrickState& st) {
  int pattern = (st.level - 1) % 5;
  int extraHp = (st.diff == DIFF_HARD ? 1 : st.diff == DIFF_EXPERT ? 2 : 0);
  for (int r = 0; r < BrickState::ROWS; ++r) {
    for (int c = 0; c < BrickState::COLS; ++c) {
      bool on = true;
      if (pattern == 1) on = ((r + c) & 1) == 0 || r < 2;
      else if (pattern == 2) on = (c >= r / 2 && c < BrickState::COLS - r / 2);
      else if (pattern == 3) on = !(c == 4 || c == 5) || r == 0 || r == 5;
      else if (pattern == 4) on = (r % 2 == 0) || (c % 3 != 1);
      if (!on) { st.bricks[r][c] = 0; continue; }
      int hp = (r < 1 ? 3 : r < 3 ? 2 : 1);
      if (st.diff == DIFF_EASY) hp = max(1, hp - 1);
      else hp = min(3, hp + (r < extraHp ? 1 : 0));
      st.bricks[r][c] = (uint8_t)hp;
    }
  }
  for (auto& dr : st.drops) dr.active = false;
  st.wideTimer = st.slowTimer = 0;
  st.paddleW = st.basePaddleW;
  brkAttachBall(st);
}

static inline void brkResetGame(BrickState& st) {
  st.diff = currentDifficulty();
  st.basePaddleW = st.diff == DIFF_EASY ? 44 : st.diff == DIFF_MEDIUM ? 34 : st.diff == DIFF_HARD ? 26 : 20;
  st.paddleW = st.basePaddleW;
  st.paddleX = SCREEN_WIDTH / 2.0f;
  st.score = 0;
  st.level = 1;
  st.lives = st.diff == DIFF_EASY ? 4 : st.diff == DIFF_EXPERT ? 2 : 3;
  st.gameOver = st.newBest = false;
  st.paused = false;
  brkBuildLevel(st);
}

static inline void brkSpawnDrop(BrickState& st, float x, float y) {
  int chance = st.diff == DIFF_EASY ? 3 : st.diff == DIFF_MEDIUM ? 5 : st.diff == DIFF_HARD ? 7 : 9;
  if (gameRandInt(chance) != 0) return;
  for (auto& dr : st.drops) {
    if (!dr.active) {
      dr.active = true; dr.x = x; dr.y = y; dr.vy = 1.05f;
      int pick = gameRandInt(10);
      dr.kind = pick < 4 ? 'W' : pick < 7 ? 'M' : pick < 9 ? 'S' : '+';
      return;
    }
  }
}

static inline void brkUpdate(BrickState& st, const ArcadeInput& in) {
  if (st.gameOver || st.paused) return;
  if (st.wideTimer > 0 && --st.wideTimer == 0) st.paddleW = st.basePaddleW;
  if (st.slowTimer > 0) st.slowTimer--;

  float paddleSpd = 3.8f;
  if (in.left)  st.paddleX -= paddleSpd;
  if (in.right) st.paddleX += paddleSpd;
  float halfW = st.paddleW / 2.0f;
  if (st.paddleX < halfW + 2) st.paddleX = halfW + 2;
  if (st.paddleX > SCREEN_WIDTH - halfW - 2) st.paddleX = SCREEN_WIDTH - halfW - 2;

  float targetSpd = brkBallSpeed(st.diff, st.level, st.slowTimer > 0);
  int aliveBalls = 0;
  for (auto& b : st.balls) {
    if (!b.active) continue;
    aliveBalls++;
    if (b.stuck) {
      b.x = st.paddleX; b.y = BrickState::PADDLE_Y - 4;
      if (in.fire || in.up) {
        b.stuck = false;
        float angle = -PI / 2 + gameRandFloat(-0.32f, 0.32f);
        b.vx = cosf(angle) * targetSpd;
        b.vy = sinf(angle) * targetSpd;
        gameBeep(520, 25);
      }
      continue;
    }

    for (int t = 2; t > 0; --t) { b.trailX[t] = b.trailX[t - 1]; b.trailY[t] = b.trailY[t - 1]; }
    b.trailX[0] = b.x; b.trailY[0] = b.y;

    float curSpd = sqrtf(b.vx * b.vx + b.vy * b.vy);
    if (curSpd > 0.1f) { b.vx = b.vx * targetSpd / curSpd; b.vy = b.vy * targetSpd / curSpd; }
    b.x += b.vx; b.y += b.vy;

    if (b.x < 4) { b.x = 4; b.vx = fabsf(b.vx); gameBeep(330, 14); }
    if (b.x > SCREEN_WIDTH - 4) { b.x = SCREEN_WIDTH - 4; b.vx = -fabsf(b.vx); gameBeep(330, 14); }
    if (b.y < STATUS_BAR_HEIGHT + 3) { b.y = STATUS_BAR_HEIGHT + 3; b.vy = fabsf(b.vy); gameBeep(330, 14); }

    // Paddle hit
    if (b.vy > 0 && b.y >= BrickState::PADDLE_Y - 3 && b.y <= BrickState::PADDLE_Y + 4 &&
        b.x >= st.paddleX - halfW - 2 && b.x <= st.paddleX + halfW + 2) {
      float rel = constrain((b.x - st.paddleX) / halfW, -1.0f, 1.0f);
      float angle = -PI / 2 + rel * 1.08f;
      b.vx = cosf(angle) * targetSpd;
      b.vy = sinf(angle) * targetSpd;
      b.y = BrickState::PADDLE_Y - 4;
      gameBeep(440, 18);
    }

    // Brick hits
    for (int r = 0; r < BrickState::ROWS; ++r) {
      bool hit = false;
      for (int c = 0; c < BrickState::COLS; ++c) {
        if (!st.bricks[r][c]) continue;
        int bx = BrickState::GRID_LEFT + c * (BrickState::BRICK_W + BrickState::GAP);
        int by = BrickState::GRID_TOP + r * (BrickState::BRICK_H + BrickState::GAP);
        if (b.x + 2 >= bx && b.x - 2 <= bx + BrickState::BRICK_W &&
            b.y + 2 >= by && b.y - 2 <= by + BrickState::BRICK_H) {
          float prevY = b.y - b.vy;
          if (prevY + 2 < by || prevY - 2 > by + BrickState::BRICK_H) b.vy = -b.vy;
          else b.vx = -b.vx;
          st.bricks[r][c]--;
          st.score += st.bricks[r][c] == 0 ? 50 : 15;
          gameBeep(st.bricks[r][c] == 0 ? 680 + r * 30 : 380, 18);
          if (st.bricks[r][c] == 0) brkSpawnDrop(st, bx + BrickState::BRICK_W / 2.0f, by + BrickState::BRICK_H / 2.0f);
          hit = true;
          break;
        }
      }
      if (hit) break;
    }

    if (b.y > SCREEN_HEIGHT + 2) {
      b.active = false;
      aliveBalls--;
    }
  }

  // Drops
  for (auto& dr : st.drops) {
    if (!dr.active) continue;
    dr.y += dr.vy;
    if (dr.y >= BrickState::PADDLE_Y - 4 && dr.y <= BrickState::PADDLE_Y + 6 &&
        fabsf(dr.x - st.paddleX) <= halfW + 4) {
      dr.active = false;
      gameBeep(920, 45);
      if (dr.kind == 'W') { st.paddleW = min(64, st.basePaddleW + 16); st.wideTimer = 360; }
      else if (dr.kind == 'S') { st.slowTimer = 300; }
      else if (dr.kind == '+') { st.lives = min(5, st.lives + 1); }
      else if (dr.kind == 'M') {
        for (auto& nb : st.balls) {
          if (!nb.active) {
            nb.active = true; nb.stuck = false;
            nb.x = st.paddleX; nb.y = BrickState::PADDLE_Y - 8;
            float a = -PI / 2 + gameRandFloat(-0.6f, 0.6f);
            nb.vx = cosf(a) * targetSpd; nb.vy = sinf(a) * targetSpd;
            break;
          }
        }
      }
    } else if (dr.y > SCREEN_HEIGHT) dr.active = false;
  }

  if (aliveBalls <= 0) {
    st.lives--;
    gameBeep(140, 110);
    if (st.lives <= 0) {
      st.gameOver = true; st.gameOverAtMs = millis();
      if (st.score > gamesSave.brickBest) { st.newBest = true; gamesSave.brickBest = st.score; saveGamesState(); }
    } else brkAttachBall(st);
    return;
  }

  int left = 0;
  for (int r = 0; r < BrickState::ROWS; ++r)
    for (int c = 0; c < BrickState::COLS; ++c)
      if (st.bricks[r][c]) left++;
  if (left == 0) {
    st.score += 250 * st.level;
    st.level++;
    brkBuildLevel(st);
    gameBeep(780, 90);
  }
}

static inline void brkDraw(const BrickState& st) {
  clearScreen();
  drawStatusBar("BRICK BREAKER");

  // Top HUD row
  screenCanvas.setFont(FONT_SMALL);
  screenCanvas.setTextDatum(top_left);
  screenCanvas.setTextColor(theme.normal);
  char buf[32];
  snprintf(buf, sizeof(buf), "%lu  L%d", (unsigned long)st.score, st.level);
  screenCanvas.drawString(buf, 5, STATUS_BAR_HEIGHT + 3);
  for (int i = 0; i < st.lives; ++i)
    screenCanvas.fillCircle(96 + i * 8, STATUS_BAR_HEIGHT + 7, 2, theme.accent);
  drawDifficultyPill(SCREEN_WIDTH - 4, STATUS_BAR_HEIGHT + 2, st.diff);

  // Bricks
  for (int r = 0; r < BrickState::ROWS; ++r) {
    for (int c = 0; c < BrickState::COLS; ++c) {
      uint8_t hp = st.bricks[r][c];
      if (!hp) continue;
      int bx = BrickState::GRID_LEFT + c * (BrickState::BRICK_W + BrickState::GAP);
      int by = BrickState::GRID_TOP + r * (BrickState::BRICK_H + BrickState::GAP);
      uint16_t fill = hp == 3 ? theme.accent : hp == 2 ? theme.bright : (r & 1) ? theme.info : theme.good;
      screenCanvas.fillRoundRect(bx, by, BrickState::BRICK_W, BrickState::BRICK_H, 2, fill);
      screenCanvas.drawFastHLine(bx + 2, by + 1, BrickState::BRICK_W - 4, SLOT_PAPER);
      if (hp >= 2) screenCanvas.drawFastHLine(bx + 2, by + BrickState::BRICK_H - 2, BrickState::BRICK_W - 4, theme.dark);
    }
  }

  // Drops
  for (const auto& dr : st.drops) {
    if (!dr.active) continue;
    int dx = (int)roundf(dr.x) - 5, dy = (int)roundf(dr.y) - 4;
    uint16_t col = dr.kind == '+' ? theme.good : dr.kind == 'M' ? theme.accent : theme.bright;
    screenCanvas.fillRoundRect(dx, dy, 11, 9, 2, col);
    char k[2] = { dr.kind, 0 };
    screenCanvas.setFont(FONT_SMALL);
    screenCanvas.setTextDatum(middle_center);
    screenCanvas.setTextColor(SLOT_BLACK);
    screenCanvas.drawString(k, dx + 5, dy + 5);
  }

  // Paddle
  int px = (int)roundf(st.paddleX) - st.paddleW / 2;
  screenCanvas.fillRoundRect(px, BrickState::PADDLE_Y, st.paddleW, 5, 2, st.wideTimer ? theme.good : theme.bright);
  screenCanvas.drawFastHLine(px + 2, BrickState::PADDLE_Y + 1, st.paddleW - 4, SLOT_PAPER);

  // Waiting to launch: say how
  bool waiting = false;
  for (const auto& b : st.balls) waiting = waiting || (b.active && b.stuck);
  if (waiting && !st.paused && !st.gameOver) {
    screenCanvas.setFont(FONT_SMALL);
    screenCanvas.setTextDatum(middle_center);
    screenCanvas.setTextColor(theme.info);
    screenCanvas.drawString("OK: launch    left and right: move", SCREEN_WIDTH / 2, (BrickState::GRID_TOP + BrickState::ROWS * (BrickState::BRICK_H + BrickState::GAP) + BrickState::PADDLE_Y) / 2);
  }

  // Balls + subtle phosphor trail
  for (const auto& b : st.balls) {
    if (!b.active) continue;
    if (!b.stuck) {
      screenCanvas.fillCircle((int)roundf(b.trailX[2]), (int)roundf(b.trailY[2]), 1, theme.dark);
      screenCanvas.fillCircle((int)roundf(b.trailX[1]), (int)roundf(b.trailY[1]), 1, theme.dim);
      screenCanvas.fillCircle((int)roundf(b.trailX[0]), (int)roundf(b.trailY[0]), 2, theme.info);
    }
    screenCanvas.fillCircle((int)roundf(b.x), (int)roundf(b.y), 2, SLOT_PAPER);
  }

  if (st.paused) drawGameBanner("PAUSED", "Press P to resume", theme.info);
  else if (st.gameOver) {
    char sub[36];
    snprintf(sub, sizeof(sub), "Score %lu  Best %lu  OK retry", (unsigned long)st.score, (unsigned long)gamesSave.brickBest);
    drawGameBanner(st.newBest ? "NEW BEST!" : "GAME OVER", sub, st.newBest ? theme.good : theme.alert);
  }
  drawHintBarPages(",/ move  OK launch  P pause", "DEL back");
}

inline void runBrickBreakerGame() {
  auto st = newGame<BrickState>("BRICK BREAKER");
  if (!st) return;
  brkResetGame(*st);
  gameFrameStartMs = millis();
  for (;;) {
    M5Cardputer.update();
    KeyPress key = readNavigationKey();
    if (key.any) {
      if (key.back) {
        if (st->score > gamesSave.brickBest) { gamesSave.brickBest = st->score; saveGamesState(); }
        releaseGameSpeaker();
        return;
      }
      char c = key.typedCharacter;
      if ((c == 'p' || c == 'P') && !st->gameOver && !key.autoRepeat) st->paused = !st->paused;
      if (st->gameOver && wantsAnotherGame(key, st->gameOverAtMs, key.enter || key.space || c == 'r' || c == 'R')) brkResetGame(*st);
    }
    ArcadeInput in = readArcadeHeldKeys();
    brkUpdate(*st, in);
    brkDraw(*st);
    presentFrame();
    waitGameFrame(24);
  }
}
