// =====================================================================
//  BLACKJACK: authentic multi-deck casino blackjack with Hit, Stand,
//  Double, Split, Insurance, shared bankroll, and fair rule-based tiers:
//  Easy (1D S17 3:2 + hint), Med (4D S17 3:2), Hard (6D H17 3:2),
//  Expert (8D H17 6:5 Vegas rules — never rigged).
// =====================================================================
#pragma once
#include "games_common.h"

struct BlackjackState {
  static constexpr int MAX_SHOE = 52 * 8;
  static constexpr int MAX_HAND = 12;

  enum Phase : uint8_t { PH_BET, PH_INSURANCE, PH_PLAY, PH_DEALER, PH_RESULT };

  PlayingCard shoe[MAX_SHOE];
  int shoeSize = 52 * 4;
  int shoePos = 0;

  PlayingCard dealer[MAX_HAND];
  int dealerCount = 0;

  PlayingCard hands[2][MAX_HAND];
  int handCount[2] = { 0, 0 };
  int handBets[2] = { 0, 0 };
  int numHands = 1;
  int activeHand = 0;

  int bet = 25;
  int insuranceBet = 0;
  Phase phase = PH_BET;
  uint32_t dealerStepMs = 0;
  char msg[44] = "";
  char subMsg[44] = "";
  uint16_t msgColor = 0;
  GameDifficulty diff = DIFF_MEDIUM;
};

static inline int bjDeckCount(GameDifficulty d) {
  return d == DIFF_EASY ? 1 : d == DIFF_MEDIUM ? 4 : d == DIFF_HARD ? 6 : 8;
}
static inline bool bjHitsSoft17(GameDifficulty d) { return d >= DIFF_HARD; }
static inline int bjMinBet(GameDifficulty d) { return d == DIFF_EXPERT ? 25 : 10; }

static inline void bjReshuffle(BlackjackState& st) {
  int decks = bjDeckCount(st.diff);
  st.shoeSize = decks * 52;
  fillAndShuffleDeck(st.shoe, decks);
  st.shoePos = 0;
}

static inline PlayingCard bjDrawCard(BlackjackState& st) {
  if (st.shoePos >= st.shoeSize) bjReshuffle(st);   // never mid-hand in practice: bjStartDeal leaves enough
  return st.shoe[st.shoePos++];
}

static inline int bjHandValue(const PlayingCard* h, int count, bool* outSoft = nullptr) {
  int total = 0, aces = 0;
  for (int i = 0; i < count; ++i) {
    uint8_t r = h[i].rank;
    if (r == 14) { total += 11; aces++; }
    else if (r >= 10) total += 10;
    else total += r;
  }
  while (total > 21 && aces > 0) { total -= 10; aces--; }
  if (outSoft) *outSoft = (aces > 0);
  return total;
}

static inline bool bjIsBlackjack(const PlayingCard* h, int count) {
  return count == 2 && bjHandValue(h, count) == 21;
}

static inline const char* bjBasicTip(const BlackjackState& st) {
  if (st.phase != BlackjackState::PH_PLAY || st.diff != DIFF_EASY) return "";
  bool soft = false;
  int tot = bjHandValue(st.hands[st.activeHand], st.handCount[st.activeHand], &soft);
  int up = st.dealer[0].rank == 14 ? 11 : min(10, (int)st.dealer[0].rank);
  if (tot >= 17 && !soft) return "TIP: Stand";
  if (soft && tot >= 19) return "TIP: Stand";
  if (soft && tot == 18 && up <= 8) return "TIP: Stand";
  if (!soft && tot == 11 && st.handCount[st.activeHand] == 2) return "TIP: Double";
  if (!soft && tot >= 13 && tot <= 16 && up <= 6) return "TIP: Stand";
  if (!soft && tot == 12 && up >= 4 && up <= 6) return "TIP: Stand";
  return "TIP: Hit";
}

static inline void bjSettle(BlackjackState& st) {
  int dVal = bjHandValue(st.dealer, st.dealerCount);
  bool dBj = bjIsBlackjack(st.dealer, st.dealerCount);
  int32_t net = 0;
  int32_t returned = 0;
  for (int i = 0; i < st.numHands; ++i) {
    int pVal = bjHandValue(st.hands[i], st.handCount[i]);
    bool pBj = (st.numHands == 1) && bjIsBlackjack(st.hands[i], st.handCount[i]);
    int b = st.handBets[i];
    if (pBj && !dBj) {
      int payout = (st.diff == DIFF_EXPERT) ? (b * 6 / 5) : (b * 3 / 2);
      returned += b + payout;
      net += payout;
    } else if (dBj && !pBj) {
      net -= b;
    } else if (pVal > 21) {
      net -= b;
    } else if (dVal > 21 || pVal > dVal) {
      returned += b * 2;
      net += b;
    } else if (pVal == dVal) {
      returned += b;
    } else {
      net -= b;
    }
  }
  if (st.insuranceBet > 0) {
    if (dBj) { returned += st.insuranceBet * 3; net += st.insuranceBet * 2; }
    else net -= st.insuranceBet;
  }
  gamesSave.bankroll += returned;
  saveGamesState();
  st.phase = BlackjackState::PH_RESULT;
  if (net > 0) {
    snprintf(st.msg, sizeof(st.msg), "YOU WIN +$%ld", (long)net);
    st.msgColor = theme.good;
    gameBeep(880, 90);
  } else if (net == 0) {
    strcpy(st.msg, "PUSH (TIE)");
    st.msgColor = theme.info;
    gameBeep(440, 60);
  } else {
    snprintf(st.msg, sizeof(st.msg), "HOUSE WINS -$%ld", (long)(-net));
    st.msgColor = theme.alert;
    gameBeep(190, 120);
  }
  snprintf(st.subMsg, sizeof(st.subMsg), "Dealer %d", dVal);
}

static inline void bjStartDeal(BlackjackState& st) {
  int minB = bjMinBet(st.diff);
  if (st.bet < minB) st.bet = minB;
  if (gamesSave.bankroll < st.bet) {
    if (!ensureCasinoBankroll("BLACKJACK", minB)) return;
    st.bet = min(st.bet, (int)gamesSave.bankroll);
  }
  if (st.shoePos >= st.shoeSize - 26) bjReshuffle(st);   // between hands, like a dealer: no card is on the table twice
  gamesSave.bankroll -= st.bet;
  st.insuranceBet = 0;
  st.numHands = 1;
  st.activeHand = 0;
  st.handBets[0] = st.bet;
  st.handCount[0] = st.handCount[1] = 0;
  st.dealerCount = 0;
  st.hands[0][st.handCount[0]++] = bjDrawCard(st);
  st.dealer[st.dealerCount++] = bjDrawCard(st);
  st.hands[0][st.handCount[0]++] = bjDrawCard(st);
  st.dealer[st.dealerCount++] = bjDrawCard(st);
  st.msg[0] = st.subMsg[0] = 0;
  gameBeep(520, 22);

  if (st.dealer[0].rank == 14 && gamesSave.bankroll >= st.bet / 2) {
    st.phase = BlackjackState::PH_INSURANCE;
    strcpy(st.msg, "Insurance?");
    return;
  }
  if (bjIsBlackjack(st.dealer, st.dealerCount) || bjIsBlackjack(st.hands[0], st.handCount[0])) {
    bjSettle(st);
  } else {
    st.phase = BlackjackState::PH_PLAY;
  }
}

static inline void bjAdvanceOrDealer(BlackjackState& st) {
  if (st.activeHand + 1 < st.numHands) {
    st.activeHand++;
    return;
  }
  bool anyAlive = false;
  for (int i = 0; i < st.numHands; ++i)
    if (bjHandValue(st.hands[i], st.handCount[i]) <= 21) anyAlive = true;
  if (!anyAlive) { bjSettle(st); return; }
  st.phase = BlackjackState::PH_DEALER;
  st.dealerStepMs = millis() + 360;
}

static inline void bjDraw(const BlackjackState& st) {
  clearScreen();
  drawStatusBar("BLACKJACK");

  // Top bankroll / rules / difficulty row
  screenCanvas.setFont(FONT_SMALL);
  screenCanvas.setTextDatum(top_left);
  screenCanvas.setTextColor(theme.good);
  char buf[32];
  snprintf(buf, sizeof(buf), "$%ld", (long)gamesSave.bankroll);
  screenCanvas.drawString(buf, 5, STATUS_BAR_HEIGHT + 3);
  screenCanvas.setTextColor(theme.dim);
  snprintf(buf, sizeof(buf), "%dD %s %s", bjDeckCount(st.diff), bjHitsSoft17(st.diff) ? "H17" : "S17",
           st.diff == DIFF_EXPERT ? "6:5" : "3:2");
  screenCanvas.drawString(buf, 70, STATUS_BAR_HEIGHT + 3);
  drawDifficultyPill(SCREEN_WIDTH - 4, STATUS_BAR_HEIGHT + 2, st.diff);

  // Dealer area
  bool hideHole = (st.phase == BlackjackState::PH_PLAY || st.phase == BlackjackState::PH_INSURANCE);
  screenCanvas.setTextColor(theme.info);
  screenCanvas.setTextDatum(top_left);
  if (st.dealerCount > 0) {
    char db[24];
    if (hideHole) snprintf(db, sizeof(db), "DEALER");
    else snprintf(db, sizeof(db), "DEALER  %d", bjHandValue(st.dealer, st.dealerCount));
    screenCanvas.drawString(db, 6, 31);
    for (int i = 0; i < st.dealerCount; ++i) {
      int step = min(24, 92 / max(1, st.dealerCount - 1));   // many cards move closer: the result sits to their right
      drawPlayingCard(6 + i * step, 42, 26, 36, st.dealer[i], !(hideHole && i == 1));
    }
  } else {
    screenCanvas.drawString("PLACE YOUR BET", 6, 34);
    screenCanvas.setFont(&fonts::FreeSansBold18pt7b);
    screenCanvas.setTextDatum(middle_center);
    screenCanvas.setTextColor(theme.accent);
    screenCanvas.drawString("$" + String(st.bet), SCREEN_WIDTH / 2, 74);
  }

  // Player hand(s)
  if (st.dealerCount > 0) {
    for (int h = 0; h < st.numHands; ++h) {
      int baseX = st.numHands == 1 ? 6 : (h == 0 ? 6 : 122);
      int y = 89;
      bool active = (st.phase == BlackjackState::PH_PLAY && h == st.activeHand);
      bool soft = false;
      int val = bjHandValue(st.hands[h], st.handCount[h], &soft);
      char hb[28];
      snprintf(hb, sizeof(hb), "%s%d%s  $%d", st.numHands > 1 ? (h == 0 ? "H1 " : "H2 ") : "YOU ",
               val, soft && val <= 21 ? "s" : "", st.handBets[h]);
      screenCanvas.setFont(FONT_SMALL);
      screenCanvas.setTextDatum(top_left);
      screenCanvas.setTextColor(val > 21 ? theme.alert : active ? theme.accent : theme.normal);
      screenCanvas.drawString(hb, baseX, y - 10);
      int spacing = min(st.numHands == 1 ? 24 : 18, (st.numHands == 1 ? 200 : 86) / max(1, st.handCount[h] - 1));
      for (int i = 0; i < st.handCount[h]; ++i) {
        drawPlayingCard(baseX + i * spacing, y, 25, 36, st.hands[h][i], true, active && i == st.handCount[h] - 1);
      }
    }
  }

  // Tip (Easy only) or Result badge on right side
  if (st.phase == BlackjackState::PH_PLAY && st.diff == DIFF_EASY) {
    const char* tip = bjBasicTip(st);
    screenCanvas.setFont(FONT_SMALL);
    screenCanvas.setTextDatum(top_right);
    screenCanvas.setTextColor(theme.good);
    screenCanvas.drawString(tip, SCREEN_WIDTH - 6, 42);
  } else if (st.phase == BlackjackState::PH_RESULT || st.phase == BlackjackState::PH_INSURANCE) {
    screenCanvas.fillRoundRect(128, 42, 108, 34, 4, theme.background);
    screenCanvas.drawRoundRect(128, 42, 108, 34, 4, st.phase == BlackjackState::PH_INSURANCE ? theme.accent : st.msgColor);
    screenCanvas.setFont(FONT_SMALL);
    screenCanvas.setTextDatum(middle_center);
    screenCanvas.setTextColor(st.phase == BlackjackState::PH_INSURANCE ? theme.accent : st.msgColor);
    screenCanvas.drawString(st.msg, 182, 53);
    screenCanvas.setTextColor(theme.dim);
    screenCanvas.drawString(st.phase == BlackjackState::PH_INSURANCE ? "Y yes  N no" : st.subMsg, 182, 66);
  }

  // The keys, in the free corner, while there is room
  screenCanvas.setFont(FONT_SMALL);
  auto keyAt = [&](int x, int y, const char* cap, const char* what) {
    x += drawHintCap(cap, x, y) + 4; screenCanvas.setTextColor(theme.info); screenCanvas.drawString(what, x, y);
  };
  if (st.phase == BlackjackState::PH_BET) {
    keyAt(24, 118, "OK", "deal");
    keyAt(104, 118, ",", ""); keyAt(120, 118, "/", "change the bet");
  } else if (st.numHands == 1 && st.handCount[0] <= 5) {
    const PlayingCard* mine = st.hands[0];
    if (st.phase == BlackjackState::PH_PLAY) {
      keyAt(142, 98, "H", "hit"); keyAt(190, 98, "S", "stand");
      if (st.handCount[0] == 2 && gamesSave.bankroll >= st.handBets[0]) {
        keyAt(142, 113, "D", "double");
        if (mine[0].rank == mine[1].rank) keyAt(142, 128, "P", "split");
      }
    } else if (st.phase == BlackjackState::PH_RESULT) keyAt(142, 98, "OK", "next hand");
  }

  if (st.phase == BlackjackState::PH_BET)
    drawHintBar(",/ bet  OK deal  DEL back");
  else if (st.phase == BlackjackState::PH_INSURANCE)
    drawHintBar("Y insure  N decline  DEL back");
  else if (st.phase == BlackjackState::PH_PLAY)
    drawHintBarPages("H hit  S stand  D double  P split", "DEL back");
  else
    drawHintBar("OK next hand  ,/ bet  DEL back");
}

// The dealer's cards come one at a time.
static inline void bjDealerTurn(BlackjackState& st) {
  if (st.phase == BlackjackState::PH_DEALER && millis() >= st.dealerStepMs) {
    bool soft = false;
    int val = bjHandValue(st.dealer, st.dealerCount, &soft);
    bool mustHit = (val < 17) || (val == 17 && soft && bjHitsSoft17(st.diff));
    if (mustHit && st.dealerCount < BlackjackState::MAX_HAND) {
      st.dealer[st.dealerCount++] = bjDrawCard(st);
      gameBeep(480, 20);
      st.dealerStepMs = millis() + 360;
    } else {
      bjSettle(st);
    }
  }
}

static inline void bjPress(BlackjackState& st, const KeyPress& key) {
  char c = key.typedCharacter;
  int minB = bjMinBet(st.diff);
  if (key.autoRepeat && !key.left && !key.right && !key.up && !key.down) return;   // a key held a little long takes one card, not two
  if (st.phase == BlackjackState::PH_BET || st.phase == BlackjackState::PH_RESULT) {
    if (key.left  || key.down) st.bet = max(minB, st.bet - 15);
    if (key.right || key.up)   st.bet = min(500, st.bet + 15);
    if (key.enter || key.space) bjStartDeal(st);
  } else if (st.phase == BlackjackState::PH_INSURANCE) {
    if (c == 'y' || c == 'Y') {
      int ins = st.bet / 2;
      if (gamesSave.bankroll >= ins) { gamesSave.bankroll -= ins; st.insuranceBet = ins; }
      if (bjIsBlackjack(st.dealer, st.dealerCount) || bjIsBlackjack(st.hands[0], st.handCount[0])) bjSettle(st);
      else st.phase = BlackjackState::PH_PLAY;
    } else if (c == 'n' || c == 'N' || key.enter) {
      if (bjIsBlackjack(st.dealer, st.dealerCount) || bjIsBlackjack(st.hands[0], st.handCount[0])) bjSettle(st);
      else st.phase = BlackjackState::PH_PLAY;
    }
  } else if (st.phase == BlackjackState::PH_PLAY) {
    auto& hc = st.handCount[st.activeHand];
    if ((c == 'h' || c == 'H') && hc < BlackjackState::MAX_HAND) {
      st.hands[st.activeHand][hc++] = bjDrawCard(st);
      gameBeep(560, 18);
      if (bjHandValue(st.hands[st.activeHand], hc) >= 21) bjAdvanceOrDealer(st);
    } else if (c == 's' || c == 'S' || key.enter) {
      bjAdvanceOrDealer(st);
    } else if ((c == 'd' || c == 'D') && hc == 2 && gamesSave.bankroll >= st.handBets[st.activeHand]) {
      gamesSave.bankroll -= st.handBets[st.activeHand];
      st.handBets[st.activeHand] *= 2;
      st.hands[st.activeHand][hc++] = bjDrawCard(st);
      gameBeep(680, 28);
      bjAdvanceOrDealer(st);
    } else if ((c == 'p' || c == 'P') && st.numHands == 1 && hc == 2 &&
               st.hands[0][0].rank == st.hands[0][1].rank &&
               gamesSave.bankroll >= st.handBets[0]) {
      gamesSave.bankroll -= st.handBets[0];
      st.numHands = 2;
      st.handBets[1] = st.handBets[0];
      st.hands[1][0] = st.hands[0][1];
      st.handCount[0] = 1;
      st.handCount[1] = 1;
      st.hands[0][st.handCount[0]++] = bjDrawCard(st);
      st.hands[1][st.handCount[1]++] = bjDrawCard(st);
      gameBeep(720, 32);
    }
  }
}

inline void runBlackjackGame() {
  auto st = newGame<BlackjackState>("BLACKJACK");
  if (!st) return;
  st->diff = currentDifficulty();
  st->bet = bjMinBet(st->diff);
  if (st->bet < 25) st->bet = 25;
  bjReshuffle(*st);
  if (!ensureCasinoBankroll("BLACKJACK", bjMinBet(st->diff))) return;

  for (;;) {
    M5Cardputer.update();
    bjDealerTurn(*st);

    KeyPress key = readNavigationKey();
    if (key.any) {
      if (key.back) { saveGamesState(); releaseGameSpeaker(); return; }
      bjPress(*st, key);
    }
    bjDraw(*st);
    presentFrame();
    waitGameFrame(26);
  }
}
