// =====================================================================
//  PONG: classic 1P table tennis with spin/angle control and honest,
//  physics-based 4-tier AI (Hard and Expert work out where the ball lands,
//  and misjudge it a little more the faster the rally gets, so they can be
//  beaten; the paddle's speed is limited too — never teleports or cheats).
// =====================================================================
#pragma once
#include "games_common.h"

struct PongState {
  static constexpr int COURT_TOP = STATUS_BAR_HEIGHT + 1;
  static constexpr int COURT_BOT = CONTENT_BOTTOM;
  static constexpr int PADDLE_W = 5;
  static constexpr int PADDLE_H = 24;
  static constexpr int WIN_SCORE = 7;

  float playerY = 74, aiY = 74;
  float ballX = 120, ballY = 74, ballVx = 0, ballVy = 0;
  float trailX[4] = {}, trailY[4] = {};
  float aiTargetY = 74;
  float aiNoise = 0;
  int playerScore = 0, aiScore = 0;
  int rally = 0;
  uint16_t serveTimer = 0;
  bool gameOver = false;
  bool paused = false;
  GameDifficulty diff = DIFF_MEDIUM;
};

static inline float pongPredictY(float x, float y, float vx, float vy, float targetX) {
  if (vx <= 0.01f) return (PongState::COURT_TOP + PongState::COURT_BOT) * 0.5f;
  float t = (targetX - x) / vx;
  if (t < 0) return y;
  float py = y + vy * t;
  float top = PongState::COURT_TOP + 3.0f;
  float bot = PongState::COURT_BOT - 3.0f;
  float span = bot - top;
  // Exact multi-bounce reflection across top/bottom walls (triangle wave folding).
  float rel = py - top;
  float period = span * 2.0f;
  rel = fmodf(rel, period);
  if (rel < 0) rel += period;
  if (rel > span) rel = period - rel;
  return top + rel;
}

// How far off the computer judges this shot. A hit needs 15 pixels or less.
static inline float pongAiMisjudge(GameDifficulty diff, float ballSpeed) {
  float most = diff == DIFF_EASY ? 18.0f : diff == DIFF_MEDIUM ? 7.0f : diff == DIFF_HARD ? 8.0f + max(0.0f, ballSpeed - 3.2f) * 4.0f : 2.0f + max(0.0f, ballSpeed - 3.5f) * 3.0f;
  return gameRandFloat(-most, most);
}

static inline void pongServe(PongState& st, int dir) {
  st.ballX = SCREEN_WIDTH / 2.0f;
  st.ballY = (PongState::COURT_TOP + PongState::COURT_BOT) * 0.5f;
  float base = st.diff == DIFF_EASY ? 2.4f : st.diff == DIFF_MEDIUM ? 2.8f : st.diff == DIFF_HARD ? 3.2f : 3.5f;
  float angle = gameRandFloat(-0.45f, 0.45f);
  st.ballVx = cosf(angle) * base * dir;
  st.ballVy = sinf(angle) * base;
  st.rally = 0;
  st.serveTimer = 28;
  for (int i = 0; i < 4; ++i) { st.trailX[i] = st.ballX; st.trailY[i] = st.ballY; }
  if (dir > 0) {
    float raw = pongPredictY(st.ballX, st.ballY, st.ballVx, st.ballVy, SCREEN_WIDTH - 12);
    st.aiNoise = pongAiMisjudge(st.diff, base);
    st.aiTargetY = raw + st.aiNoise;
  }
}

static inline void pongReset(PongState& st) {
  st.diff = currentDifficulty();
  float mid = (PongState::COURT_TOP + PongState::COURT_BOT) * 0.5f;
  st.playerY = st.aiY = mid;
  st.playerScore = st.aiScore = 0;
  st.gameOver = false;
  st.paused = false;
  pongServe(st, 1);
}

static inline void pongUpdate(PongState& st, const ArcadeInput& in) {
  if (st.gameOver || st.paused) return;
  float playerSpd = 3.5f;
  if (in.up)   st.playerY -= playerSpd;
  if (in.down) st.playerY += playerSpd;
  float minY = PongState::COURT_TOP + PongState::PADDLE_H * 0.5f + 1;
  float maxY = PongState::COURT_BOT - PongState::PADDLE_H * 0.5f - 1;
  st.playerY = constrain(st.playerY, minY, maxY);

  // Honest, physics-respecting AI with fair max speed cap.
  float aiMaxSpd = st.diff == DIFF_EASY ? 1.8f : st.diff == DIFF_MEDIUM ? 2.65f : st.diff == DIFF_HARD ? 3.35f : 3.9f;
  float midY = (PongState::COURT_TOP + PongState::COURT_BOT) * 0.5f;
  float desiredY = midY;
  if (st.ballVx > 0) {
    if (st.diff == DIFF_EASY) {
      desiredY = st.ballY + st.aiNoise;
    } else if (st.diff == DIFF_MEDIUM) {
      desiredY = st.ballX > 95 ? st.ballY + st.aiNoise : midY;
    } else if (st.diff == DIFF_HARD) {
      desiredY = st.ballX > 105 ? pongPredictY(st.ballX, st.ballY, st.ballVx, st.ballVy, SCREEN_WIDTH - 12) + st.aiNoise : midY;
    } else {
      // Expert: exact landing prediction + purposeful offset to fire sharp corner returns away from player.
      float landY = pongPredictY(st.ballX, st.ballY, st.ballVx, st.ballVy, SCREEN_WIDTH - 12);
      float aimSign = (st.playerY < midY) ? 1.0f : -1.0f;   // hit low if player is high, vice versa
      desiredY = landY - aimSign * 7.5f + st.aiNoise;
    }
  } else if (st.diff == DIFF_EXPERT) {
    desiredY = midY + (st.ballY - midY) * 0.25f;   // calm center coverage between volleys
  }
  float diffY = desiredY - st.aiY;
  float deadzone = st.diff == DIFF_EASY ? 4.0f : st.diff == DIFF_MEDIUM ? 2.0f : 0.6f;
  if (fabsf(diffY) > deadzone) st.aiY += constrain(diffY, -aiMaxSpd, aiMaxSpd);
  st.aiY = constrain(st.aiY, minY, maxY);

  if (st.serveTimer > 0) { st.serveTimer--; return; }

  for (int i = 3; i > 0; --i) { st.trailX[i] = st.trailX[i - 1]; st.trailY[i] = st.trailY[i - 1]; }
  st.trailX[0] = st.ballX; st.trailY[0] = st.ballY;

  st.ballX += st.ballVx;
  st.ballY += st.ballVy;

  if (st.ballY <= PongState::COURT_TOP + 3) { st.ballY = PongState::COURT_TOP + 3; st.ballVy = fabsf(st.ballVy); gameBeep(360, 14); }
  if (st.ballY >= PongState::COURT_BOT - 3) { st.ballY = PongState::COURT_BOT - 3; st.ballVy = -fabsf(st.ballVy); gameBeep(360, 14); }

  auto bounceOffPaddle = [&](float px, float py, int outDir) {
    st.rally++;
    float rel = constrain((st.ballY - py) / (PongState::PADDLE_H * 0.5f), -1.0f, 1.0f);
    float spd = min(6.2f, sqrtf(st.ballVx * st.ballVx + st.ballVy * st.ballVy) + 0.16f);
    float angle = rel * 1.02f;
    st.ballVx = cosf(angle) * spd * outDir;
    st.ballVy = sinf(angle) * spd;
    st.ballX = px + outDir * 6.0f;
    if (outDir > 0) {
      st.aiNoise = pongAiMisjudge(st.diff, spd);
    }
    gameBeep(outDir > 0 ? 540 : 480, 18);
  };

  if (st.ballVx < 0 && st.ballX <= 12 && st.ballX >= 5 && fabsf(st.ballY - st.playerY) <= PongState::PADDLE_H * 0.5f + 3)
    bounceOffPaddle(9, st.playerY, 1);
  if (st.ballVx > 0 && st.ballX >= SCREEN_WIDTH - 12 && st.ballX <= SCREEN_WIDTH - 5 && fabsf(st.ballY - st.aiY) <= PongState::PADDLE_H * 0.5f + 3)
    bounceOffPaddle(SCREEN_WIDTH - 9, st.aiY, -1);

  if (st.ballX < 0) {
    st.aiScore++;
    gameBeep(160, 100);
    if (st.aiScore >= PongState::WIN_SCORE) { st.gameOver = true; gamesSave.pongLosses++; saveGamesState(); }
    else pongServe(st, 1);
  } else if (st.ballX > SCREEN_WIDTH) {
    st.playerScore++;
    gameBeep(820, 100);
    if (st.playerScore >= PongState::WIN_SCORE) { st.gameOver = true; gamesSave.pongWins++; saveGamesState(); }
    else pongServe(st, -1);
  }
}

static inline void pongDraw(const PongState& st) {
  clearScreen();
  drawStatusBar("PONG");

  // Dashed center net
  for (int y = PongState::COURT_TOP + 3; y < PongState::COURT_BOT; y += 8)
    screenCanvas.fillRect(SCREEN_WIDTH / 2 - 1, y, 2, 4, theme.dark);

  // Scores
  screenCanvas.setFont(&fonts::FreeSansBold18pt7b);
  screenCanvas.setTextDatum(top_center);
  screenCanvas.setTextColor(theme.bright);
  screenCanvas.drawString(String(st.playerScore), SCREEN_WIDTH / 2 - 36, PongState::COURT_TOP + 5);
  screenCanvas.setTextColor(theme.accent);
  screenCanvas.drawString(String(st.aiScore), SCREEN_WIDTH / 2 + 36, PongState::COURT_TOP + 5);

  screenCanvas.setFont(FONT_SMALL);
  screenCanvas.setTextDatum(top_left);
  screenCanvas.setTextColor(theme.dim);
  screenCanvas.drawString("YOU", 18, PongState::COURT_TOP + 4);
  drawDifficultyPill(SCREEN_WIDTH - 14, PongState::COURT_TOP + 3, st.diff);
  if (st.rally >= 3) {
    screenCanvas.setTextDatum(bottom_center);
    screenCanvas.setTextColor(theme.info);
    char rb[16];
    snprintf(rb, sizeof(rb), "RALLY %d", st.rally);
    screenCanvas.drawString(rb, SCREEN_WIDTH / 2, PongState::COURT_BOT - 3);
  }

  // Paddles
  screenCanvas.fillRoundRect(6, (int)roundf(st.playerY - PongState::PADDLE_H * 0.5f), PongState::PADDLE_W, PongState::PADDLE_H, 2, theme.bright);
  screenCanvas.fillRoundRect(SCREEN_WIDTH - 11, (int)roundf(st.aiY - PongState::PADDLE_H * 0.5f), PongState::PADDLE_W, PongState::PADDLE_H, 2, theme.accent);

  // Ball trail & ball
  screenCanvas.fillCircle((int)roundf(st.trailX[3]), (int)roundf(st.trailY[3]), 1, theme.dark);
  screenCanvas.fillCircle((int)roundf(st.trailX[2]), (int)roundf(st.trailY[2]), 1, theme.dim);
  screenCanvas.fillCircle((int)roundf(st.trailX[1]), (int)roundf(st.trailY[1]), 2, theme.info);
  screenCanvas.fillCircle((int)roundf(st.ballX), (int)roundf(st.ballY), 3, SLOT_PAPER);

  if (st.paused) drawGameBanner("PAUSED", "Press SPC to resume", theme.info);
  else if (st.gameOver) {
    bool won = st.playerScore > st.aiScore;
    char sub[36];
    snprintf(sub, sizeof(sub), "%d - %d  (W%u-L%u)  OK retry", st.playerScore, st.aiScore, gamesSave.pongWins, gamesSave.pongLosses);
    drawGameBanner(won ? "YOU WIN!" : "AI WINS", sub, won ? theme.good : theme.alert);
  }
  drawHintBarPages(";. move  SPC pause  R retry", "DEL back");
}

inline void runPongGame() {
  auto st = newGame<PongState>("PONG");
  if (!st) return;
  pongReset(*st);
  gameFrameStartMs = millis();
  for (;;) {
    M5Cardputer.update();
    KeyPress key = readNavigationKey();
    if (key.any) {
      if (key.back) { releaseGameSpeaker(); return; }
      char c = key.typedCharacter;
      if (key.space && !st->gameOver && !key.autoRepeat) st->paused = !st->paused;
      if (c == 'r' || c == 'R' || (st->gameOver && key.enter)) pongReset(*st);
    }
    ArcadeInput in = readArcadeHeldKeys();
    pongUpdate(*st, in);
    pongDraw(*st);
    presentFrame();
    waitGameFrame(22);
  }
}
