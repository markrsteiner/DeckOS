// =====================================================================
//  ASTEROIDS: classic vector space shooter with jagged splitting rocks,
//  thrust/hyperspace, particle bursts, and lead-targeting UFO saucer AI.
// =====================================================================
#pragma once
#include "games_common.h"

struct AsteroidsState {
  static constexpr int MAX_ROCKS = 24;
  static constexpr int MAX_BULLETS = 8;
  static constexpr int MAX_SPARKS = 24;
  static constexpr int MAX_STARS = 22;
  static constexpr int PLAY_TOP = STATUS_BAR_HEIGHT + 1;
  static constexpr int PLAY_BOT = CONTENT_BOTTOM;

  struct Rock {
    bool active = false;
    float x = 0, y = 0, vx = 0, vy = 0, angle = 0, spin = 0;
    uint8_t size = 3;   // 3=large, 2=med, 1=small
    int8_t shape[8] = {};
  };
  struct Bullet {
    bool active = false;
    bool fromUfo = false;
    float x = 0, y = 0, vx = 0, vy = 0;
    uint16_t ttl = 0;
  };
  struct Spark {
    bool active = false;
    float x = 0, y = 0, vx = 0, vy = 0;
    uint8_t ttl = 0;
    uint16_t color = 0;
  };
  struct Star { uint8_t x, y; };

  Rock rocks[MAX_ROCKS];
  Bullet bullets[MAX_BULLETS];
  Spark sparks[MAX_SPARKS];
  Star stars[MAX_STARS];

  float shipX = 120, shipY = 74, shipVx = 0, shipVy = 0, shipAngle = -PI / 2;
  bool thrusting = false;
  uint16_t invulnFrames = 0;
  uint16_t fireCooldown = 0;
  uint16_t warpCooldown = 0;

  bool ufoActive = false;
  bool ufoSmall = false;
  float ufoX = 0, ufoY = 0, ufoVx = 0, ufoVy = 0;
  uint16_t ufoFireTimer = 0;
  uint16_t ufoSpawnTimer = 0;

  uint32_t score = 0;
  int wave = 1;
  int lives = 3;
  bool gameOver = false;
  uint32_t gameOverAtMs = 0;
  bool newBest = false;
  bool paused = false;
  uint16_t waveClearTimer = 0;
  GameDifficulty diff = DIFF_MEDIUM;
};

static inline float astRockRadius(uint8_t size) {
  return size == 3 ? 11.0f : size == 2 ? 7.0f : 4.0f;
}

static inline void astWrap(float& x, float& y) {
  if (x < 0) x += SCREEN_WIDTH;
  if (x >= SCREEN_WIDTH) x -= SCREEN_WIDTH;
  int h = AsteroidsState::PLAY_BOT - AsteroidsState::PLAY_TOP;
  if (y < AsteroidsState::PLAY_TOP) y += h;
  if (y >= AsteroidsState::PLAY_BOT) y -= h;
}

static inline void astSpawnSparks(AsteroidsState& st, float x, float y, int count, uint16_t color) {
  for (int i = 0; i < count; ++i) {
    for (auto& sp : st.sparks) {
      if (!sp.active) {
        float a = gameRandFloat(0, 2 * PI);
        float spd = gameRandFloat(0.6f, 2.5f);
        sp.active = true;
        sp.x = x; sp.y = y;
        sp.vx = cosf(a) * spd; sp.vy = sinf(a) * spd;
        sp.ttl = 10 + gameRandInt(14);
        sp.color = color;
        break;
      }
    }
  }
}

static inline void astSpawnRock(AsteroidsState& st, float x, float y, uint8_t size, float speedMul) {
  for (auto& r : st.rocks) {
    if (!r.active) {
      r.active = true;
      r.x = x; r.y = y; r.size = size;
      float a = gameRandFloat(0, 2 * PI);
      float baseSpd = (size == 3 ? 0.55f : size == 2 ? 0.9f : 1.35f) * speedMul;
      float spd = baseSpd * gameRandFloat(0.75f, 1.3f);
      r.vx = cosf(a) * spd;
      r.vy = sinf(a) * spd;
      r.angle = gameRandFloat(0, 2 * PI);
      r.spin = gameRandFloat(-0.06f, 0.06f);
      for (int v = 0; v < 8; ++v) r.shape[v] = (int8_t)(gameRandInt(5) - 2);
      return;
    }
  }
}

static inline float astSpeedMul(GameDifficulty d, int wave) {
  float base = d == DIFF_EASY ? 0.75f : d == DIFF_MEDIUM ? 1.0f : d == DIFF_HARD ? 1.25f : 1.48f;
  return base + min(0.8f, (wave - 1) * 0.12f);
}

static inline void astSpawnWave(AsteroidsState& st) {
  int startCount = (st.diff == DIFF_EASY ? 3 : st.diff == DIFF_MEDIUM ? 4 : 5) + min(4, st.wave - 1);
  float mul = astSpeedMul(st.diff, st.wave);
  for (int i = 0; i < startCount; ++i) {
    float rx, ry;
    for (int tries = 0; tries < 10; ++tries) {
      rx = gameRandFloat(6, SCREEN_WIDTH - 6);
      ry = gameRandFloat(AsteroidsState::PLAY_TOP + 6, AsteroidsState::PLAY_BOT - 6);
      float dx = rx - st.shipX, dy = ry - st.shipY;
      if (dx * dx + dy * dy > 36 * 36) break;
    }
    astSpawnRock(st, rx, ry, 3, mul);
  }
  st.ufoSpawnTimer = st.diff == DIFF_EASY ? 520 : st.diff == DIFF_MEDIUM ? 380 : st.diff == DIFF_HARD ? 260 : 180;
}

static inline void astResetGame(AsteroidsState& st) {
  st.diff = currentDifficulty();
  for (auto& r : st.rocks) r.active = false;
  for (auto& b : st.bullets) b.active = false;
  for (auto& sp : st.sparks) sp.active = false;
  st.shipX = SCREEN_WIDTH / 2.0f;
  st.shipY = (AsteroidsState::PLAY_TOP + AsteroidsState::PLAY_BOT) / 2.0f;
  st.shipVx = st.shipVy = 0;
  st.shipAngle = -PI / 2;
  st.invulnFrames = 65;
  st.fireCooldown = st.warpCooldown = 0;
  st.ufoActive = false;
  st.score = 0;
  st.wave = 1;
  st.lives = st.diff == DIFF_EASY ? 4 : st.diff == DIFF_EXPERT ? 2 : 3;
  st.gameOver = st.newBest = false;
  st.paused = false;
  st.waveClearTimer = 0;
  for (auto& star : st.stars) {
    star.x = (uint8_t)gameRandInt(SCREEN_WIDTH);
    star.y = (uint8_t)(AsteroidsState::PLAY_TOP + gameRandInt(AsteroidsState::PLAY_BOT - AsteroidsState::PLAY_TOP));
  }
  astSpawnWave(st);
}

static inline void astFireUfo(AsteroidsState& st) {
  for (auto& b : st.bullets) {
    if (!b.active) {
      float aimAngle = gameRandFloat(0, 2 * PI);
      float bulletSpd = 2.6f;
      if (st.diff == DIFF_MEDIUM) {
        aimAngle = atan2f(st.shipY - st.ufoY, st.shipX - st.ufoX) + gameRandFloat(-0.45f, 0.45f);
      } else if (st.diff == DIFF_HARD) {
        aimAngle = atan2f(st.shipY - st.ufoY, st.shipX - st.ufoX) + gameRandFloat(-0.16f, 0.16f);
      } else if (st.diff == DIFF_EXPERT) {
        // Exact linear intercept lead targeting (pure physics from visible ship pos + vel, no cheating).
        float dx = st.shipX - st.ufoX, dy = st.shipY - st.ufoY;
        float dist = sqrtf(dx * dx + dy * dy);
        float t = dist / max(0.5f, bulletSpd);
        float tx = st.shipX + st.shipVx * t;
        float ty = st.shipY + st.shipVy * t;
        aimAngle = atan2f(ty - st.ufoY, tx - st.ufoX) + gameRandFloat(-0.04f, 0.04f);
        bulletSpd = 3.0f;
      }
      b.active = true;
      b.fromUfo = true;
      b.x = st.ufoX; b.y = st.ufoY;
      b.vx = cosf(aimAngle) * bulletSpd;
      b.vy = sinf(aimAngle) * bulletSpd;
      b.ttl = 58;
      gameBeep(220, 35);
      return;
    }
  }
}

static inline void astKillShip(AsteroidsState& st) {
  astSpawnSparks(st, st.shipX, st.shipY, 16, theme.accent);
  gameBeep(110, 140);
  st.lives--;
  if (st.lives <= 0) {
    st.gameOver = true; st.gameOverAtMs = millis();
    if (st.score > gamesSave.asteroidsBest) {
      st.newBest = true;
      gamesSave.asteroidsBest = st.score;
      saveGamesState();
    }
    return;
  }
  st.shipX = SCREEN_WIDTH / 2.0f;
  st.shipY = (AsteroidsState::PLAY_TOP + AsteroidsState::PLAY_BOT) / 2.0f;
  st.shipVx = st.shipVy = 0;
  st.shipAngle = -PI / 2;
  st.invulnFrames = 85;
}

static inline void astUpdate(AsteroidsState& st, const ArcadeInput& in) {
  if (st.gameOver || st.paused) return;
  if (st.invulnFrames) st.invulnFrames--;
  if (st.fireCooldown) st.fireCooldown--;
  if (st.warpCooldown) st.warpCooldown--;

  if (in.left)  st.shipAngle -= 0.14f;
  if (in.right) st.shipAngle += 0.14f;
  st.thrusting = in.up;
  if (st.thrusting) {
    st.shipVx += cosf(st.shipAngle) * 0.11f;
    st.shipVy += sinf(st.shipAngle) * 0.11f;
  }
  // gentle inertial drag & max speed cap
  st.shipVx *= 0.985f;
  st.shipVy *= 0.985f;
  float spd = sqrtf(st.shipVx * st.shipVx + st.shipVy * st.shipVy);
  if (spd > 3.6f) { st.shipVx = st.shipVx * 3.6f / spd; st.shipVy = st.shipVy * 3.6f / spd; }
  st.shipX += st.shipVx;
  st.shipY += st.shipVy;
  astWrap(st.shipX, st.shipY);

  if (in.fire && !st.fireCooldown) {
    int activePlayer = 0;
    for (auto& b : st.bullets) if (b.active && !b.fromUfo) activePlayer++;
    if (activePlayer < 5) {
      for (auto& b : st.bullets) {
        if (!b.active) {
          b.active = true;
          b.fromUfo = false;
          b.x = st.shipX + cosf(st.shipAngle) * 7.0f;
          b.y = st.shipY + sinf(st.shipAngle) * 7.0f;
          b.vx = cosf(st.shipAngle) * 4.4f + st.shipVx * 0.25f;
          b.vy = sinf(st.shipAngle) * 4.4f + st.shipVy * 0.25f;
          b.ttl = 38;
          st.fireCooldown = 7;
          gameBeep(880, 22);
          break;
        }
      }
    }
  }

  // UFO spawning & movement
  if (!st.ufoActive) {
    if (st.ufoSpawnTimer > 0) st.ufoSpawnTimer--;
    else {
      st.ufoActive = true;
      st.ufoSmall = (st.diff >= DIFF_HARD) || (st.score >= 1500 && gameRandInt(2) == 0);
      bool fromLeft = gameRandInt(2) == 0;
      st.ufoX = fromLeft ? 2.0f : SCREEN_WIDTH - 2.0f;
      st.ufoY = gameRandFloat(AsteroidsState::PLAY_TOP + 18, AsteroidsState::PLAY_BOT - 18);
      st.ufoVx = fromLeft ? 1.05f : -1.05f;
      st.ufoVy = 0;
      st.ufoFireTimer = 45;
    }
  } else {
    if (gameRandInt(45) == 0) st.ufoVy = gameRandFloat(-0.9f, 0.9f);
    st.ufoX += st.ufoVx;
    st.ufoY += st.ufoVy;
    if (st.ufoY < AsteroidsState::PLAY_TOP + 10) { st.ufoY = AsteroidsState::PLAY_TOP + 10; st.ufoVy = fabsf(st.ufoVy); }
    if (st.ufoY > AsteroidsState::PLAY_BOT - 10) { st.ufoY = AsteroidsState::PLAY_BOT - 10; st.ufoVy = -fabsf(st.ufoVy); }
    if (st.ufoX < -10 || st.ufoX > SCREEN_WIDTH + 10) {
      st.ufoActive = false;
      st.ufoSpawnTimer = st.diff == DIFF_EASY ? 600 : st.diff == DIFF_MEDIUM ? 420 : st.diff == DIFF_HARD ? 300 : 210;
    } else if (st.ufoFireTimer > 0) {
      st.ufoFireTimer--;
    } else {
      astFireUfo(st);
      st.ufoFireTimer = st.diff == DIFF_EASY ? 75 : st.diff == DIFF_MEDIUM ? 56 : st.diff == DIFF_HARD ? 42 : 30;
    }
  }

  // Update rocks
  int rockCount = 0;
  for (auto& r : st.rocks) {
    if (!r.active) continue;
    rockCount++;
    r.x += r.vx; r.y += r.vy; r.angle += r.spin;
    astWrap(r.x, r.y);
    if (!st.invulnFrames) {
      float dx = r.x - st.shipX, dy = r.y - st.shipY;
      float hit = astRockRadius(r.size) + 4.0f;
      if (dx * dx + dy * dy < hit * hit) {
        r.active = false;
        astKillShip(st);
        return;
      }
    }
  }

  // Update bullets & collisions
  float mul = astSpeedMul(st.diff, st.wave);
  for (auto& b : st.bullets) {
    if (!b.active) continue;
    b.x += b.vx; b.y += b.vy;
    astWrap(b.x, b.y);
    if (b.ttl == 0 || --b.ttl == 0) { b.active = false; continue; }

    if (b.fromUfo) {
      if (!st.invulnFrames) {
        float dx = b.x - st.shipX, dy = b.y - st.shipY;
        if (dx * dx + dy * dy < 36) { b.active = false; astKillShip(st); return; }
      }
      continue;
    }

    if (st.ufoActive) {
      float dx = b.x - st.ufoX, dy = b.y - st.ufoY;
      float hitR = st.ufoSmall ? 7.0f : 10.0f;
      if (dx * dx + dy * dy < hitR * hitR) {
        b.active = false;
        st.ufoActive = false;
        st.score += st.ufoSmall ? 1000 : 200;
        astSpawnSparks(st, st.ufoX, st.ufoY, 14, theme.bright);
        gameBeep(520, 90);
        st.ufoSpawnTimer = 320;
        continue;
      }
    }

    for (auto& r : st.rocks) {
      if (!r.active) continue;
      float dx = b.x - r.x, dy = b.y - r.y;
      float hitR = astRockRadius(r.size) + 1.5f;
      if (dx * dx + dy * dy < hitR * hitR) {
        b.active = false;
        r.active = false;
        st.score += r.size == 3 ? 20 : r.size == 2 ? 50 : 100;
        astSpawnSparks(st, r.x, r.y, 8, theme.info);
        gameBeep(r.size == 3 ? 160 : r.size == 2 ? 240 : 340, 35);
        if (r.size > 1) {
          const AsteroidsState::Rock broken = r;   // a copy: the first piece moves into this rock's place
          astSpawnRock(st, broken.x, broken.y, broken.size - 1, mul);
          astSpawnRock(st, broken.x, broken.y, broken.size - 1, mul);
        }
        break;
      }
    }
  }

  // UFO collides with ship
  if (st.ufoActive && !st.invulnFrames) {
    float dx = st.ufoX - st.shipX, dy = st.ufoY - st.shipY;
    if (dx * dx + dy * dy < 12 * 12) { st.ufoActive = false; astKillShip(st); return; }
  }

  // Update sparks
  for (auto& sp : st.sparks) {
    if (!sp.active) continue;
    sp.x += sp.vx; sp.y += sp.vy;
    if (sp.ttl == 0 || --sp.ttl == 0) sp.active = false;
  }

  if (rockCount == 0 && !st.ufoActive) {
    if (st.waveClearTimer == 0) st.waveClearTimer = 40;
    else if (--st.waveClearTimer == 0) {
      st.wave++;
      astSpawnWave(st);
      gameBeep(660, 80);
    }
  }
}

static inline void astDraw(const AsteroidsState& st) {
  clearScreen();
  drawStatusBar("ASTEROIDS");

  screenCanvas.setClipRect(0, AsteroidsState::PLAY_TOP, SCREEN_WIDTH, AsteroidsState::PLAY_BOT - AsteroidsState::PLAY_TOP);
  for (const auto& star : st.stars) screenCanvas.drawPixel(star.x, star.y, theme.dark);

  // Rocks
  for (const auto& r : st.rocks) {
    if (!r.active) continue;
    float baseR = astRockRadius(r.size);
    int px[8], py[8];
    for (int v = 0; v < 8; ++v) {
      float a = r.angle + v * (2 * PI / 8.0f);
      float rad = baseR + r.shape[v];
      px[v] = (int)roundf(r.x + cosf(a) * rad);
      py[v] = (int)roundf(r.y + sinf(a) * rad);
    }
    uint16_t col = r.size == 3 ? theme.normal : r.size == 2 ? theme.info : theme.bright;
    for (int v = 0; v < 8; ++v) {
      int n = (v + 1) & 7;
      screenCanvas.drawLine(px[v], py[v], px[n], py[n], col);
    }
  }

  // UFO
  if (st.ufoActive) {
    int ux = (int)roundf(st.ufoX), uy = (int)roundf(st.ufoY);
    int w = st.ufoSmall ? 12 : 18;
    screenCanvas.drawEllipse(ux, uy, w / 2, 3, theme.alert);
    screenCanvas.drawArc(ux, uy - 1, w / 4, w / 4, 180, 360, theme.accent);
    screenCanvas.drawFastHLine(ux - w / 2 + 1, uy, w - 2, theme.accent);
  }

  // Player ship
  bool showShip = !st.gameOver && (!st.invulnFrames || ((st.invulnFrames / 4) & 1) == 0);
  if (showShip) {
    float c = cosf(st.shipAngle), s = sinf(st.shipAngle);
    int nx = (int)roundf(st.shipX + c * 7.5f);
    int ny = (int)roundf(st.shipY + s * 7.5f);
    int lx = (int)roundf(st.shipX + cosf(st.shipAngle + 2.45f) * 6.0f);
    int ly = (int)roundf(st.shipY + sinf(st.shipAngle + 2.45f) * 6.0f);
    int rx = (int)roundf(st.shipX + cosf(st.shipAngle - 2.45f) * 6.0f);
    int ry = (int)roundf(st.shipY + sinf(st.shipAngle - 2.45f) * 6.0f);
    screenCanvas.drawLine(nx, ny, lx, ly, theme.bright);
    screenCanvas.drawLine(nx, ny, rx, ry, theme.bright);
    screenCanvas.drawLine(lx, ly, rx, ry, theme.normal);
    if (st.thrusting && ((millis() / 40) & 1)) {
      int tx = (int)roundf(st.shipX - c * 8.5f);
      int ty = (int)roundf(st.shipY - s * 8.5f);
      int mx1 = (lx + (int)roundf(st.shipX)) / 2;
      int my1 = (ly + (int)roundf(st.shipY)) / 2;
      int mx2 = (rx + (int)roundf(st.shipX)) / 2;
      int my2 = (ry + (int)roundf(st.shipY)) / 2;
      screenCanvas.drawLine(mx1, my1, tx, ty, theme.accent);
      screenCanvas.drawLine(mx2, my2, tx, ty, theme.accent);
    }
  }

  // Bullets & sparks
  for (const auto& b : st.bullets) {
    if (!b.active) continue;
    screenCanvas.fillCircle((int)roundf(b.x), (int)roundf(b.y), 1, b.fromUfo ? theme.alert : theme.accent);
  }
  for (const auto& sp : st.sparks) {
    if (!sp.active) continue;
    screenCanvas.drawPixel((int)roundf(sp.x), (int)roundf(sp.y), sp.color);
  }
  screenCanvas.clearClipRect();

  // Compact HUD overlay
  screenCanvas.setFont(FONT_SMALL);
  screenCanvas.setTextDatum(top_left);
  screenCanvas.setTextColor(theme.normal);
  char buf[32];
  snprintf(buf, sizeof(buf), "%lu  W%d", (unsigned long)st.score, st.wave);
  screenCanvas.drawString(buf, 4, AsteroidsState::PLAY_TOP + 2);
  for (int i = 0; i < st.lives; ++i) {
    int ix = 8 + i * 10, iy = AsteroidsState::PLAY_TOP + 16;
    screenCanvas.drawTriangle(ix, iy - 4, ix - 3, iy + 3, ix + 3, iy + 3, theme.bright);
  }
  drawDifficultyPill(SCREEN_WIDTH - 4, AsteroidsState::PLAY_TOP + 2, st.diff);

  if (st.paused) {
    drawGameBanner("PAUSED", "Press P to resume", theme.info);
  } else if (st.gameOver) {
    char sub[36];
    snprintf(sub, sizeof(sub), "Score %lu  Best %lu  OK retry", (unsigned long)st.score, (unsigned long)gamesSave.asteroidsBest);
    drawGameBanner(st.newBest ? "NEW BEST!" : "GAME OVER", sub, st.newBest ? theme.good : theme.alert);
  }

  drawHintBarPages(",/ turn  ; thrust  SPC fire", "H warp  P pause  DEL back");
}

inline void runAsteroidsGame() {
  auto st = newGame<AsteroidsState>("ASTEROIDS");
  if (!st) return;
  astResetGame(*st);
  gameFrameStartMs = millis();
  for (;;) {
    M5Cardputer.update();
    KeyPress key = readNavigationKey();
    if (key.any) {
      if (key.back) {
        if (st->score > gamesSave.asteroidsBest) { gamesSave.asteroidsBest = st->score; saveGamesState(); }
        releaseGameSpeaker();
        return;
      }
      char c = key.typedCharacter;
      if ((c == 'p' || c == 'P') && !st->gameOver && !key.autoRepeat) st->paused = !st->paused;
      if ((c == 'h' || c == 'H') && !st->gameOver && !st->paused && !st->warpCooldown) {
        st->shipX = gameRandFloat(20, SCREEN_WIDTH - 20);
        st->shipY = gameRandFloat(AsteroidsState::PLAY_TOP + 18, AsteroidsState::PLAY_BOT - 18);
        st->shipVx = st->shipVy = 0;
        st->warpCooldown = 60;
        st->invulnFrames = 25;
        gameBeep(440, 60);
      }
      if (st->gameOver && wantsAnotherGame(key, st->gameOverAtMs, key.enter || key.space || c == 'r' || c == 'R')) astResetGame(*st);
    }
    ArcadeInput in = readArcadeHeldKeys();
    astUpdate(*st, in);
    astDraw(*st);
    presentFrame();
    waitGameFrame(26);
  }
}
