// =====================================================================
//  CRAPS: Pass, Don't Pass, Field, Place 6/8, Free Odds, animated 2d6
//  tumbling dice, ON/OFF puck, and honest fair odds limits per tier:
//  Easy (10x odds $5 min), Med (3-4-5x $10), Hard (2x $25), Expert (1x $50).
// =====================================================================
#pragma once
#include "games_common.h"

struct CrapsState {
  static constexpr int BET_TYPES = 6;
  // 0=PASS, 1=DON'T PASS, 2=FIELD, 3=PLACE 6, 4=PLACE 8, 5=FREE ODDS
  int32_t bets[BET_TYPES] = {};
  int cursor = 0;
  int chip = 25;
  int point = 0;   // 0=OFF (come-out)
  int die1 = 4, die2 = 3;
  bool rolling = false;
  int rollFrames = 0;
  char msg[38] = "SPACE rolls";
  uint16_t msgColor = 0;
  GameDifficulty diff = DIFF_MEDIUM;
};

static inline int crapsMinBet(GameDifficulty d) {
  return d == DIFF_EASY ? 5 : d == DIFF_MEDIUM ? 10 : d == DIFF_HARD ? 25 : 50;
}
static inline int crapsOddsMax(const CrapsState& st) {
  int32_t line = st.bets[0] > 0 ? st.bets[0] : st.bets[1];
  if (!st.point || line <= 0) return 0;
  if (st.diff == DIFF_EASY) return line * 10;
  if (st.diff == DIFF_MEDIUM) {
    int mult = (st.point == 4 || st.point == 10) ? 3 : (st.point == 5 || st.point == 9) ? 4 : 5;
    return line * mult;
  }
  if (st.diff == DIFF_HARD) return line * 2;
  return line;
}
// Odds behind Don't Pass bet against the point: they win with the seven, at the turned-around price.
static inline bool crapsOddsAreLaid(const CrapsState& st) { return st.bets[0] <= 0 && st.bets[1] > 0; }
static inline int32_t crapsOddsWin(int point, int32_t odds, bool laid) {
  bool far = point == 4 || point == 10, middle = point == 5 || point == 9;
  if (laid) return far ? odds / 2 : middle ? odds * 2 / 3 : odds * 5 / 6;
  return far ? odds * 2 : middle ? odds * 3 / 2 : odds * 6 / 5;
}
static inline int32_t crapsTotalBets(const CrapsState& st) {
  int32_t s = 0;
  for (int i = 0; i < CrapsState::BET_TYPES; ++i) s += st.bets[i];
  return s;
}

static inline void crapsResolve(CrapsState& st) {
  int sum = st.die1 + st.die2;
  int32_t returned = 0;
  const int32_t betsBefore = crapsTotalBets(st);
  const bool oddsLaid = crapsOddsAreLaid(st);
  const char* said = "";
  auto pay = [&](int idx, int32_t ret) {
    returned += ret;
    st.bets[idx] = 0;
  };

  // Field (one-roll bet: 2 pays 2:1, 12 pays 3:1)
  if (st.bets[2] > 0) {
    if (sum == 2) pay(2, st.bets[2] * 3);
    else if (sum == 12) pay(2, st.bets[2] * 4);
    else if (sum == 3 || sum == 4 || sum == 9 || sum == 10 || sum == 11) pay(2, st.bets[2] * 2);
    else pay(2, 0);
  }

  if (st.point == 0) {
    if (sum == 7 || sum == 11) {
      if (st.bets[0]) pay(0, st.bets[0] * 2);
      if (st.bets[1]) pay(1, 0);
      said = "NATURAL";
    } else if (sum == 2 || sum == 3 || sum == 12) {
      if (st.bets[0]) pay(0, 0);
      if (st.bets[1]) pay(1, sum == 12 ? st.bets[1] : st.bets[1] * 2);
      said = "CRAPS";
    } else {
      st.point = sum;
      snprintf(st.msg, sizeof(st.msg), "POINT IS %d", sum);
      st.msgColor = theme.accent;
    }
  } else {
    // Place 6 / 8 work while point is ON
    if (sum == 6 && st.bets[3]) {
      returned += (st.bets[3] * 7) / 6;   // wins 7:6, bet stays working
    }
    if (sum == 8 && st.bets[4]) {
      returned += (st.bets[4] * 7) / 6;
    }
    if (sum == st.point) {
      int pt = st.point;
      if (st.bets[0]) pay(0, st.bets[0] * 2);
      if (st.bets[1]) pay(1, 0);
      if (st.bets[5]) {
        pay(5, oddsLaid ? 0 : st.bets[5] + crapsOddsWin(pt, st.bets[5], false));
      }
      st.point = 0;
      said = "POINT HIT";
    } else if (sum == 7) {
      if (st.bets[0]) pay(0, 0);
      if (st.bets[1]) pay(1, st.bets[1] * 2);
      if (st.bets[3]) pay(3, 0);
      if (st.bets[4]) pay(4, 0);
      if (st.bets[5]) pay(5, oddsLaid ? st.bets[5] + crapsOddsWin(st.point, st.bets[5], true) : 0);
      st.point = 0;
      said = "SEVEN OUT";
    } else {
      snprintf(st.msg, sizeof(st.msg), "Rolled %d (pt %d)", sum, st.point);
      st.msgColor = theme.normal;
    }
  }
  gamesSave.bankroll += returned;
  saveGamesState();
  // what this roll did to your money, whichever side you bet on
  const int32_t net = returned + crapsTotalBets(st) - betsBefore;
  if (net) {
    char what[16];
    if (*said) snprintf(what, sizeof(what), "%s", said); else snprintf(what, sizeof(what), "ROLLED %d", sum);
    snprintf(st.msg, sizeof(st.msg), "%s %s$%ld", what, net > 0 ? "+" : "-", labs((long)net));
    st.msgColor = net > 0 ? theme.good : theme.alert;
  } else if (*said) {
    snprintf(st.msg, sizeof(st.msg), "%s  PUSH", said);
    st.msgColor = theme.info;
  }
  gameBeep(net > 0 ? 840 : net < 0 ? 220 : 480, 75);
}

static inline void crapsDraw(const CrapsState& st) {
  clearScreen();
  drawStatusBar("CRAPS");

  // Top strip: bankroll + difficulty
  screenCanvas.setFont(FONT_SMALL);
  screenCanvas.setTextDatum(top_left);
  screenCanvas.setTextColor(theme.good);
  screenCanvas.drawString("$" + String(gamesSave.bankroll), 5, STATUS_BAR_HEIGHT + 3);
  drawDifficultyPill(SCREEN_WIDTH - 4, STATUS_BAR_HEIGHT + 2, st.diff);

  // Point number boxes across top
  static const int pts[6] = { 4, 5, 6, 8, 9, 10 };
  for (int i = 0; i < 6; ++i) {
    int bx = 5 + i * 38;
    bool isPt = (st.point == pts[i]);
    screenCanvas.fillRoundRect(bx, 31, 34, 17, 3, isPt ? theme.accent : theme.dark);
    screenCanvas.drawRoundRect(bx, 31, 34, 17, 3, isPt ? SLOT_PAPER : theme.dim);
    screenCanvas.setFont(FONT_BODY);
    screenCanvas.setTextDatum(middle_center);
    screenCanvas.setTextColor(isPt ? SLOT_BLACK : theme.normal);
    screenCanvas.drawString(String(pts[i]), bx + 17, 40);
  }

  // Left: tumbling dice + sum callout
  drawDieFace(14, 58, 34, st.die1, st.rolling);
  drawDieFace(56, 58, 34, st.die2, st.rolling);
  screenCanvas.setFont(FONT_BODY);
  screenCanvas.setTextDatum(middle_center);
  screenCanvas.setTextColor(theme.bright);
  screenCanvas.drawString(st.rolling ? "..." : String(st.die1 + st.die2), 52, 102);
  screenCanvas.setFont(FONT_SMALL);
  screenCanvas.setTextColor(st.msgColor ? st.msgColor : theme.dim);
  screenCanvas.drawString(fitTextToWidth(st.msg, 102), 52, 117);

  // Right: betting list
  static const char* const names[6] = { "PASS LINE", "DON'T PASS", "FIELD", "PLACE 6", "PLACE 8", "FREE ODDS" };
  int rx = 108, topY = 54, rowH = 12;
  for (int i = 0; i < CrapsState::BET_TYPES; ++i) {
    int y = topY + i * rowH;
    bool sel = (i == st.cursor);
    if (sel) screenCanvas.fillRoundRect(rx - 2, y, 130, rowH - 1, 2, theme.bright);
    screenCanvas.setFont(FONT_SMALL);
    screenCanvas.setTextDatum(middle_left);
    screenCanvas.setTextColor(sel ? SLOT_BLACK : theme.normal);
    screenCanvas.drawString(names[i], rx + 2, y + 5);
    if (st.bets[i] > 0) {
      screenCanvas.setTextDatum(middle_right);
      screenCanvas.setTextColor(sel ? SLOT_BLACK : theme.accent);
      screenCanvas.drawString("$" + String(st.bets[i]), rx + 125, y + 5);
    }
  }

  drawHintBar(";. bet  OK add  SPC roll  DEL back");
}

inline void runCrapsGame() {
  auto st = newGame<CrapsState>("CRAPS");
  if (!st) return;
  st->diff = currentDifficulty();
  st->chip = crapsMinBet(st->diff);
  if (!ensureCasinoBankroll("CRAPS", st->chip)) return;

  for (;;) {
    M5Cardputer.update();
    if (st->rolling) {
      st->die1 = 1 + gameRandInt(6);
      st->die2 = 1 + gameRandInt(6);
      if (--st->rollFrames <= 0) {
        st->rolling = false;
        crapsResolve(*st);
      }
    }

    KeyPress key = readNavigationKey();
    if (key.any) {
      if (key.back) {
        gamesSave.bankroll += crapsTotalBets(*st);
        saveGamesState();
        releaseGameSpeaker();
        return;
      }
      if (!st->rolling) {
        if (key.up)   st->cursor = (st->cursor + CrapsState::BET_TYPES - 1) % CrapsState::BET_TYPES;
        if (key.down) st->cursor = (st->cursor + 1) % CrapsState::BET_TYPES;
        if (key.enter) {
          if (st->cursor == 5 && st->bets[5] + st->chip > crapsOddsMax(*st)) {
            if (crapsOddsMax(*st)) snprintf(st->msg, sizeof(st->msg), "Odds limit $%d", crapsOddsMax(*st));
            else strcpy(st->msg, "Odds need a point");
            st->msgColor = theme.accent;
          } else if (st->cursor == 1 && st->point) {   // with a point on, Don't Pass would be nearly free money
            strcpy(st->msg, "Before a point only");
            st->msgColor = theme.accent;
          } else if (gamesSave.bankroll >= st->chip) {
            gamesSave.bankroll -= st->chip;
            st->bets[st->cursor] += st->chip;
            gameBeep(620, 16);
          } else if (crapsTotalBets(*st) == 0) {
            ensureCasinoBankroll("CRAPS", st->chip);
          }
        }
        if (key.space && !key.autoRepeat) {
          if (crapsTotalBets(*st) == 0 && gamesSave.bankroll >= st->chip) {
            gamesSave.bankroll -= st->chip;
            st->bets[0] = st->chip;
          }
          if (crapsTotalBets(*st) > 0) {
            st->rolling = true;
            st->rollFrames = 14;
            gameBeep(340, 30);
          }
        }
      }
    }
    crapsDraw(*st);
    presentFrame();
    waitGameFrame(28);
  }
}
