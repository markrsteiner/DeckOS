// =====================================================================
//  ROULETTE: animated wheel with decelerating ball, multi-bet stacking,
//  spin history, shared bankroll, and fair authentic wheel configs:
//  Easy (EU 0 + La Partage), Med (EU 0), Hard (US 0/00), Expert (0/00/000).
// =====================================================================
#pragma once
#include "games_common.h"

struct RouletteState {
  static constexpr int BET_TYPES = 10;
  // 0=RED, 1=BLK, 2=EVEN, 3=ODD, 4=1-18, 5=19-36, 6=1st12, 7=2nd12, 8=3rd12, 9=STRAIGHT
  int32_t bets[BET_TYPES] = {};
  int straightNum = 17;   // 0..36
  int cursor = 0;
  int chip = 25;

  bool spinning = false;
  float wheelAngle = 0;
  float ballAngle = 0;
  float spinVel = 0;
  int winSlot = -1;       // 0..36, 37="00", 38="000"
  int history[5] = { -1, -1, -1, -1, -1 };
  int histCount = 0;
  char msg[36] = "OK bets, SPACE spins";
  uint16_t msgColor = 0;
  GameDifficulty diff = DIFF_MEDIUM;
};

static inline int roulSlotCount(GameDifficulty d) {
  return d <= DIFF_MEDIUM ? 37 : d == DIFF_HARD ? 38 : 39;
}
static inline int roulMinBet(GameDifficulty d) { return d == DIFF_EXPERT ? 25 : 10; }
static inline bool roulIsRed(int num) {
  if (num <= 0 || num > 36) return false;
  static const uint8_t reds[18] = { 1,3,5,7,9,12,14,16,18,19,21,23,25,27,30,32,34,36 };
  for (uint8_t r : reds) if (r == num) return true;
  return false;
}
static inline const char* roulSlotLabel(int s, char* buf, size_t cap) {
  if (s == 37) { strcpy(buf, "00"); return buf; }
  if (s == 38) { strcpy(buf, "000"); return buf; }
  snprintf(buf, cap, "%d", s);
  return buf;
}
static inline int32_t roulTotalStake(const RouletteState& st) {
  int32_t sum = 0;
  for (int i = 0; i < RouletteState::BET_TYPES; ++i) sum += st.bets[i];
  return sum;
}

static inline void roulResolve(RouletteState& st) {
  int n = st.winSlot;
  int32_t returned = 0;
  int32_t stake = roulTotalStake(st);
  bool isZero = (n == 0 || n >= 37);
  bool laPartage = (st.diff == DIFF_EASY && n == 0);

  if (!isZero) {
    bool red = roulIsRed(n);
    if (red && st.bets[0]) returned += st.bets[0] * 2;
    if (!red && st.bets[1]) returned += st.bets[1] * 2;
    if ((n % 2 == 0) && st.bets[2]) returned += st.bets[2] * 2;
    if ((n % 2 == 1) && st.bets[3]) returned += st.bets[3] * 2;
    if (n <= 18 && st.bets[4]) returned += st.bets[4] * 2;
    if (n >= 19 && st.bets[5]) returned += st.bets[5] * 2;
    if (n <= 12 && st.bets[6]) returned += st.bets[6] * 3;
    if (n >= 13 && n <= 24 && st.bets[7]) returned += st.bets[7] * 3;
    if (n >= 25 && st.bets[8]) returned += st.bets[8] * 3;
  } else if (laPartage) {
    for (int i = 0; i < 6; ++i) returned += st.bets[i] / 2;
  }
  if (n == st.straightNum && st.bets[9]) returned += st.bets[9] * 36;

  gamesSave.bankroll += returned;
  saveGamesState();
  for (int i = 4; i > 0; --i) st.history[i] = st.history[i - 1];
  st.history[0] = n;
  if (st.histCount < 5) st.histCount++;

  int32_t net = returned - stake;
  char lbl[8];
  roulSlotLabel(n, lbl, sizeof(lbl));
  if (net > 0) {
    snprintf(st.msg, sizeof(st.msg), "%s! WON +$%ld", lbl, (long)net);
    st.msgColor = theme.good;
    gameBeep(880, 95);
  } else if (net == 0) {
    snprintf(st.msg, sizeof(st.msg), "%s  PUSH", lbl);
    st.msgColor = theme.info;
    gameBeep(440, 50);
  } else {
    snprintf(st.msg, sizeof(st.msg), "%s  -$%ld", lbl, (long)(-net));
    st.msgColor = theme.alert;
    gameBeep(200, 110);
  }
  memset(st.bets, 0, sizeof(st.bets));
}

static inline void roulDraw(const RouletteState& st) {
  clearScreen();
  drawStatusBar("ROULETTE");

  // Left: animated wheel
  int cx = 54, cy = 68, outerR = 42, innerR = 29;
  int slots = roulSlotCount(st.diff);
  screenCanvas.fillCircle(cx, cy, outerR + 3, theme.dark);
  screenCanvas.drawCircle(cx, cy, outerR + 3, theme.accent);
  float segAng = 2 * PI / slots;
  for (int i = 0; i < slots; ++i) {
    float a0 = st.wheelAngle + i * segAng;
    float a1 = a0 + segAng;
    uint16_t col = (i == 0 || i >= 37) ? theme.good : roulIsRed(i) ? theme.alert : SLOT_BLACK;
    int x0 = cx + (int)roundf(cosf(a0) * innerR), y0 = cy + (int)roundf(sinf(a0) * innerR);
    int x3 = cx + (int)roundf(cosf(a1) * innerR), y3 = cy + (int)roundf(sinf(a1) * innerR);
    int x1 = cx + (int)roundf(cosf(a0) * outerR);
    int y1 = cy + (int)roundf(sinf(a0) * outerR);
    int x2 = cx + (int)roundf(cosf(a1) * outerR);
    int y2 = cy + (int)roundf(sinf(a1) * outerR);
    screenCanvas.fillTriangle(x0, y0, x1, y1, x2, y2, col);
    screenCanvas.fillTriangle(x0, y0, x3, y3, x2, y2, col);
  }
  screenCanvas.fillCircle(cx, cy, innerR - 2, theme.background);
  screenCanvas.drawCircle(cx, cy, innerR - 2, theme.dim);
  if (st.winSlot < 0 || st.spinning) screenCanvas.fillCircle(cx, cy, 4, theme.accent);   // the number takes its place
  // Ball
  int br = innerR + 5 + (st.spinning ? (int)constrain((st.spinVel - 0.015f) * 90.0f, 0.0f, outerR - innerR - 8.0f) : 0);
  int bx = cx + (int)roundf(cosf(st.ballAngle) * br);
  int by = cy + (int)roundf(sinf(st.ballAngle) * br);
  screenCanvas.fillCircle(bx, by, 3, SLOT_PAPER);
  // Center winning number
  if (st.winSlot >= 0 && !st.spinning) {
    char lbl[8];
    roulSlotLabel(st.winSlot, lbl, sizeof(lbl));
    uint16_t col = (st.winSlot == 0 || st.winSlot >= 37) ? theme.good : roulIsRed(st.winSlot) ? theme.alert : theme.normal;
    screenCanvas.setFont(&fonts::FreeSansBold18pt7b);
    if (screenCanvas.textWidth(lbl) > 44) screenCanvas.setFont(&fonts::FreeSansBold9pt7b);
    screenCanvas.setTextDatum(middle_center);
    screenCanvas.setTextColor(col);
    screenCanvas.drawString(lbl, cx, cy);
  }

  // Last 5 spin pills along bottom-left
  for (int i = 0; i < st.histCount; ++i) {
    int s = st.history[i];
    char lbl[8];
    roulSlotLabel(s, lbl, sizeof(lbl));
    uint16_t col = (s == 0 || s >= 37) ? theme.good : roulIsRed(s) ? theme.alert : theme.dark;
    int px = 6 + i * 20;
    screenCanvas.fillRoundRect(px, 117, 18, 12, 3, col);
    screenCanvas.drawRoundRect(px, 117, 18, 12, 3, theme.dim);
    screenCanvas.setFont(FONT_SMALL);
    screenCanvas.setTextDatum(middle_center);
    screenCanvas.setTextColor(SLOT_PAPER);
    screenCanvas.drawString(lbl, px + 9, 124);
  }

  // Right: betting panel
  int rx = 108;
  screenCanvas.setFont(FONT_SMALL);
  screenCanvas.setTextDatum(top_left);
  screenCanvas.setTextColor(theme.good);
  screenCanvas.drawString("$" + String(gamesSave.bankroll), rx, STATUS_BAR_HEIGHT + 3);
  drawDifficultyPill(SCREEN_WIDTH - 4, STATUS_BAR_HEIGHT + 2, st.diff);

  static const char* const labels[10] = {
    "RED 2x", "BLACK 2x", "EVEN 2x", "ODD 2x", "1-18 2x",
    "19-36 2x", "1st 12 3x", "2nd 12 3x", "3rd 12 3x", "NUM 36x"
  };
  int listTop = 30;
  int rowH = 9;
  for (int i = 0; i < RouletteState::BET_TYPES; ++i) {
    int y = listTop + i * rowH;
    bool sel = (i == st.cursor);
    if (sel) screenCanvas.fillRoundRect(rx - 2, y, 130, rowH, 2, theme.bright);
    screenCanvas.setTextDatum(middle_left);
    screenCanvas.setTextColor(sel ? SLOT_BLACK : theme.normal);
    if (i == 9) {
      char nb[20];
      snprintf(nb, sizeof(nb), "#%d 36x", st.straightNum);
      screenCanvas.drawString(nb, rx + 2, y + 5);
    } else {
      screenCanvas.drawString(labels[i], rx + 2, y + 5);
    }
    if (st.bets[i] > 0) {
      screenCanvas.setTextDatum(middle_right);
      screenCanvas.setTextColor(sel ? SLOT_BLACK : theme.accent);
      screenCanvas.drawString("$" + String(st.bets[i]), rx + 125, y + 5);
    }
  }
  screenCanvas.setTextDatum(top_left);
  screenCanvas.setTextColor(st.msgColor ? st.msgColor : theme.dim);
  screenCanvas.drawString(fitTextToWidth(st.msg, 128), rx, 121);

  drawHintBarPages(";. pick  OK bet  SPC spin  DEL back", ",/ num  C clear  DEL back");
}

inline void runRouletteGame() {
  auto st = newGame<RouletteState>("ROULETTE");
  if (!st) return;
  st->diff = currentDifficulty();
  st->chip = roulMinBet(st->diff);
  if (!ensureCasinoBankroll("ROULETTE", roulMinBet(st->diff))) return;

  for (;;) {
    M5Cardputer.update();
    if (st->spinning) {
      st->wheelAngle += st->spinVel * 0.45f;
      st->ballAngle -= st->spinVel;
      if (st->spinVel < 0.07f) {   // slowing down: the ball drifts into its pocket instead of jumping there at the end
        float segment = 2 * PI / roulSlotCount(st->diff);
        st->ballAngle += remainderf(st->wheelAngle + (st->winSlot + 0.5f) * segment - st->ballAngle, 2 * PI) * 0.16f;
      }
      st->spinVel *= 0.962f;
      if (st->spinVel < 0.015f) {
        st->spinning = false;
        int slots = roulSlotCount(st->diff);
        float segAng = 2 * PI / slots;
        st->ballAngle = st->wheelAngle + st->winSlot * segAng + segAng * 0.5f;
        roulResolve(*st);
      }
    }

    KeyPress key = readNavigationKey();
    if (key.any) {
      if (key.back) {
        // Refund unspun bets on exit
        gamesSave.bankroll += roulTotalStake(*st);
        saveGamesState();
        releaseGameSpeaker();
        return;
      }
      if (!st->spinning) {
        char c = key.typedCharacter;
        if (key.up)   st->cursor = (st->cursor + RouletteState::BET_TYPES - 1) % RouletteState::BET_TYPES;
        if (key.down) st->cursor = (st->cursor + 1) % RouletteState::BET_TYPES;
        if (key.left && st->cursor == 9)  st->straightNum = (st->straightNum + 36) % 37;
        if (key.right && st->cursor == 9) st->straightNum = (st->straightNum + 1) % 37;
        if (key.enter) {
          if (gamesSave.bankroll >= st->chip) {
            gamesSave.bankroll -= st->chip;
            st->bets[st->cursor] += st->chip;
            gameBeep(620, 16);
          } else if (roulTotalStake(*st) == 0) {
            ensureCasinoBankroll("ROULETTE", roulMinBet(st->diff));
          }
        }
        if ((c == 'c' || c == 'C') && roulTotalStake(*st) > 0) {
          gamesSave.bankroll += roulTotalStake(*st);
          memset(st->bets, 0, sizeof(st->bets));
          strcpy(st->msg, "Bets cleared");
          st->msgColor = theme.dim;
        }
        if (key.space && !key.autoRepeat && roulTotalStake(*st) > 0) {
          int slots = roulSlotCount(st->diff);
          st->winSlot = gameRandInt(slots);   // 100% uniform honest spin
          st->spinVel = gameRandFloat(0.28f, 0.36f);
          st->spinning = true;
          strcpy(st->msg, "Spinning...");
          st->msgColor = theme.accent;
          gameBeep(320, 40);
        }
      }
    }
    roulDraw(*st);
    presentFrame();
    waitGameFrame(26);
  }
}
