// =====================================================================
//  TEXAS HOLD'EM: 4-player No-Limit table with exact 7-card evaluator,
//  rotating Dealer button, blinds, all-in/side-pot payout, showdown,
//  and STRICT non-cheating 4-tier AI (Monte Carlo equity + pot odds +
//  range narrowing on Expert — never inspects your hole cards or deck).
// =====================================================================
#pragma once
#include "games_common.h"

// Exact fast 7-card evaluator. Returns strictly comparable score:
// (cat << 20) | (k0 << 16) | (k1 << 12) | (k2 << 8) | (k3 << 4) | k4
// cat: 0=High, 1=Pair, 2=2Pair, 3=Trips, 4=Straight, 5=Flush, 6=FullHouse, 7=Quads, 8=StrFlush
inline uint32_t evalHoldemHand(const PlayingCard* cards, int count, const char** outName = nullptr) {
  uint8_t rankCount[15] = {};
  uint8_t suitCount[4] = {};
  uint16_t suitMask[4] = {};
  uint16_t allMask = 0;

  for (int i = 0; i < count; ++i) {
    uint8_t r = cards[i].rank, s = cards[i].suit;
    if (r < 2 || r > 14 || s >= 4) continue;
    rankCount[r]++;
    suitCount[s]++;
    uint16_t bit = (uint16_t)(1u << r);
    suitMask[s] |= bit;
    allMask |= bit;
  }

  auto findStraightHigh = [](uint16_t mask) -> int {
    // Handle A-2-3-4-5 wheel straight by copying Ace bit (14) to bit 1
    if (mask & (1u << 14)) mask |= (1u << 1);
    for (int hi = 14; hi >= 5; --hi) {
      uint16_t pat = (uint16_t)(0x1Fu << (hi - 4));
      if ((mask & pat) == pat) return hi;
    }
    return 0;
  };

  int flushSuit = -1;
  for (int s = 0; s < 4; ++s) if (suitCount[s] >= 5) flushSuit = s;

  // 1) Straight flush
  if (flushSuit >= 0) {
    int sfHi = findStraightHigh(suitMask[flushSuit]);
    if (sfHi) {
      if (outName) *outName = sfHi == 14 ? "ROYAL FLUSH" : "STRAIGHT FLUSH";
      return (8u << 20) | ((uint32_t)sfHi << 16);
    }
  }

  // Gather quads, trips, pairs, kickers
  int quad = 0, trip1 = 0, trip2 = 0, pair1 = 0, pair2 = 0;
  for (int r = 14; r >= 2; --r) {
    if (rankCount[r] == 4 && !quad) quad = r;
    else if (rankCount[r] == 3) { if (!trip1) trip1 = r; else if (!trip2) trip2 = r; }
    else if (rankCount[r] == 2) { if (!pair1) pair1 = r; else if (!pair2) pair2 = r; }
  }

  // 2) Quads
  if (quad) {
    int kick = 0;
    for (int r = 14; r >= 2; --r) if (r != quad && rankCount[r]) { kick = r; break; }
    if (outName) *outName = "FOUR OF A KIND";
    return (7u << 20) | ((uint32_t)quad << 16) | ((uint32_t)kick << 12);
  }
  // 3) Full house
  if (trip1 && (trip2 || pair1)) {
    int p = trip2 ? trip2 : pair1;
    if (outName) *outName = "FULL HOUSE";
    return (6u << 20) | ((uint32_t)trip1 << 16) | ((uint32_t)p << 12);
  }
  // 4) Flush
  if (flushSuit >= 0) {
    uint32_t sc = 5u << 20;
    int shift = 16;
    for (int r = 14; r >= 2 && shift >= 0; --r) {
      if (suitMask[flushSuit] & (1u << r)) { sc |= (uint32_t)r << shift; shift -= 4; }
    }
    if (outName) *outName = "FLUSH";
    return sc;
  }
  // 5) Straight
  int stHi = findStraightHigh(allMask);
  if (stHi) {
    if (outName) *outName = "STRAIGHT";
    return (4u << 20) | ((uint32_t)stHi << 16);
  }
  // 6) Three of a kind
  if (trip1) {
    uint32_t sc = (3u << 20) | ((uint32_t)trip1 << 16);
    int shift = 12;
    for (int r = 14; r >= 2 && shift >= 8; --r) {
      if (r != trip1 && rankCount[r]) { sc |= (uint32_t)r << shift; shift -= 4; }
    }
    if (outName) *outName = "THREE OF A KIND";
    return sc;
  }
  // 7) Two pair
  if (pair1 && pair2) {
    int kick = 0;
    for (int r = 14; r >= 2; --r) if (r != pair1 && r != pair2 && rankCount[r]) { kick = r; break; }
    if (outName) *outName = "TWO PAIR";
    return (2u << 20) | ((uint32_t)pair1 << 16) | ((uint32_t)pair2 << 12) | ((uint32_t)kick << 8);
  }
  // 8) One pair
  if (pair1) {
    uint32_t sc = (1u << 20) | ((uint32_t)pair1 << 16);
    int shift = 12;
    for (int r = 14; r >= 2 && shift >= 4; --r) {
      if (r != pair1 && rankCount[r]) { sc |= (uint32_t)r << shift; shift -= 4; }
    }
    if (outName) *outName = "PAIR";
    return sc;
  }
  // 9) High card
  uint32_t sc = 0;
  int shift = 16;
  for (int r = 14; r >= 2 && shift >= 0; --r) {
    if (rankCount[r]) { sc |= (uint32_t)r << shift; shift -= 4; }
  }
  if (outName) *outName = "HIGH CARD";
  return sc;
}

struct HoldemState {
  static constexpr int SEATS = 4;   // 0=YOU, 1=AI-1, 2=AI-2, 3=AI-3
  enum Street : uint8_t { ST_PREFLOP, ST_FLOP, ST_TURN, ST_RIVER, ST_SHOWDOWN };

  PlayingCard deck[52];
  int deckPos = 0;
  PlayingCard board[5];
  int boardCount = 0;

  PlayingCard hole[SEATS][2];
  int32_t stack[SEATS] = { 500, 500, 500, 500 };
  int32_t betThisRound[SEATS] = {};
  int32_t totalContrib[SEATS] = {};
  bool folded[SEATS] = {};
  bool allIn[SEATS] = {};
  bool acted[SEATS] = {};

  int32_t startingBuyin = 500;
  int dealer = 0;
  int actor = 0;
  int32_t pot = 0;
  int32_t currentBet = 0;
  int32_t bigBlind = 20;
  int raisesThisStreet = 0;
  Street street = ST_PREFLOP;
  uint32_t nextAiMs = 0;
  char lastAction[SEATS][14] = {};
  char banner[44] = "";
  GameDifficulty diff = DIFF_MEDIUM;
};

static inline float chenPreflopScore(PlayingCard c1, PlayingCard c2) {
  int hi = max((int)c1.rank, (int)c2.rank);
  int lo = min((int)c1.rank, (int)c2.rank);
  float score = (hi == 14) ? 10 : (hi == 13) ? 8 : (hi == 12) ? 7 : (hi == 11) ? 6 : (hi * 0.5f);
  if (hi == lo) { score = max(5.0f, score * 2.0f); }
  else {
    if (c1.suit == c2.suit) score += 2.0f;
    int gap = hi - lo - 1;
    if (gap == 1) score -= 1;
    else if (gap == 2) score -= 2;
    else if (gap == 3) score -= 4;
    else if (gap >= 4) score -= 5;
    if (gap <= 1 && hi < 12) score += 1;
  }
  return score;
}

// Honest Monte Carlo equity estimator: samples ONLY unseen cards (never looks at opponents' actual hands!).
static inline float holdemEquityEstimate(const PlayingCard* hole, const PlayingCard* board, int boardCount, int activeOpps, int trials, bool tightRanges) {
  if (activeOpps <= 0) return 1.0f;
  // Build unseen pool of cards known to this seat only.
  PlayingCard pool[52];
  int poolN = 0;
  auto isKnown = [&](uint8_t r, uint8_t s) {
    if (hole[0].rank == r && hole[0].suit == s) return true;
    if (hole[1].rank == r && hole[1].suit == s) return true;
    for (int i = 0; i < boardCount; ++i)
      if (board[i].rank == r && board[i].suit == s) return true;
    return false;
  };
  for (uint8_t s = 0; s < 4; ++s)
    for (uint8_t r = 2; r <= 14; ++r)
      if (!isKnown(r, s)) pool[poolN++] = { r, s };

  int needBoard = 5 - boardCount;
  float wins = 0;
  PlayingCard simBoard[7];
  for (int i = 0; i < boardCount; ++i) simBoard[i] = board[i];
  simBoard[5] = hole[0]; simBoard[6] = hole[1];

  for (int t = 0; t < trials; ++t) {
    // Partial Fisher-Yates for only the cards we need
    int drawN = needBoard + activeOpps * 2;
    if (drawN > poolN) drawN = poolN;
    for (int i = 0; i < drawN; ++i) {
      int j = i + gameRandInt(poolN - i);
      PlayingCard tmp = pool[i]; pool[i] = pool[j]; pool[j] = tmp;
    }
    int idx = 0;
    for (int i = boardCount; i < 5; ++i) simBoard[i] = pool[idx++];
    uint32_t myScore = evalHoldemHand(simBoard, 7);
    bool beatAll = true;
    int ties = 0;
    for (int o = 0; o < activeOpps; ++o) {
      PlayingCard opp[7];
      for (int i = 0; i < 5; ++i) opp[i] = simBoard[i];
      opp[5] = pool[idx++];
      opp[6] = pool[idx++];
      // On Expert, an opponent who raised seldom holds junk: think of another hand for them instead.
      for (int again = 0; tightRanges && again < 4 && poolN - drawN >= 2 && chenPreflopScore(opp[5], opp[6]) < 4.5f && (gameRand() & 3); ++again) {
        for (int card = 0; card < 2; ++card) {
          int other = drawN + gameRandInt(poolN - drawN);
          PlayingCard tmp = pool[idx - 2 + card]; pool[idx - 2 + card] = pool[other]; pool[other] = tmp;
          opp[5 + card] = pool[idx - 2 + card];
        }
      }
      uint32_t os = evalHoldemHand(opp, 7);
      if (os > myScore) { beatAll = false; break; }
      else if (os == myScore) ties++;
    }
    if (beatAll) wins += 1.0f / (1.0f + ties);
  }
  return wins / max(1, trials);
}

static inline int heActiveCount(const HoldemState& st) {
  int c = 0;
  for (int i = 0; i < HoldemState::SEATS; ++i) if (!st.folded[i]) c++;
  return c;
}

static inline void heStartHand(HoldemState& st) {
  st.bigBlind = st.diff == DIFF_EXPERT ? 40 : st.diff == DIFF_HARD ? 30 : 20;
  for (int i = 1; i < HoldemState::SEATS; ++i) {
    if (st.stack[i] < st.bigBlind) st.stack[i] = 500;
  }
  st.banner[0] = 0;
  fillAndShuffleDeck(st.deck, 1);
  st.deckPos = 0;
  st.boardCount = 0;
  st.pot = 0;
  st.currentBet = 0;
  st.raisesThisStreet = 0;
  st.street = HoldemState::ST_PREFLOP;
  st.dealer = (st.dealer + 1) % HoldemState::SEATS;
  for (int i = 0; i < HoldemState::SEATS; ++i) {
    st.hole[i][0] = st.deck[st.deckPos++];
    st.hole[i][1] = st.deck[st.deckPos++];
    st.betThisRound[i] = 0;
    st.totalContrib[i] = 0;
    st.folded[i] = false;
    st.allIn[i] = false;
    st.acted[i] = false;
    st.lastAction[i][0] = 0;
  }
  // Post SB & BB
  int sbSeat = (st.dealer + 1) % HoldemState::SEATS;
  int bbSeat = (st.dealer + 2) % HoldemState::SEATS;
  auto post = [&](int seat, int32_t amt, const char* lbl) {
    int32_t pay = min(amt, st.stack[seat]);
    st.stack[seat] -= pay;
    st.betThisRound[seat] += pay;
    st.totalContrib[seat] += pay;
    st.pot += pay;
    if (st.stack[seat] == 0) st.allIn[seat] = true;
    strcpy(st.lastAction[seat], lbl);
  };
  post(sbSeat, st.bigBlind / 2, "SB");
  post(bbSeat, st.bigBlind, "BB");
  st.currentBet = st.bigBlind;
  st.actor = (st.dealer + 3) % HoldemState::SEATS;
  st.nextAiMs = millis() + 450;
}

static inline void heResolveShowdown(HoldemState& st) {
  st.street = HoldemState::ST_SHOWDOWN;
  while (st.boardCount < 5) st.board[st.boardCount++] = st.deck[st.deckPos++];
  uint32_t score[HoldemState::SEATS] = {};
  const char* names[HoldemState::SEATS] = { "", "", "", "" };
  for (int i = 0; i < HoldemState::SEATS; ++i) {
    if (st.folded[i]) continue;
    PlayingCard seven[7];
    for (int b = 0; b < 5; ++b) seven[b] = st.board[b];
    seven[5] = st.hole[i][0]; seven[6] = st.hole[i][1];
    score[i] = evalHoldemHand(seven, 7, &names[i]) + 1;   // 0 stays "folded"
  }
  // The pot in layers: you can win from each player only as much as you put in yourself, and equal hands share.
  int32_t left[HoldemState::SEATS], won[HoldemState::SEATS] = {};
  for (int i = 0; i < HoldemState::SEATS; ++i) left[i] = st.totalContrib[i];
  int topSeat = -1, topShared = 1;
  for (;;) {
    uint32_t best = 0;
    for (int i = 0; i < HoldemState::SEATS; ++i) if (left[i] > 0) best = max(best, score[i]);
    if (!best) break;
    int winners = 0;
    int32_t layer = INT32_MAX, sum = 0;
    for (int i = 0; i < HoldemState::SEATS; ++i) if (left[i] > 0 && score[i] == best) { ++winners; layer = min(layer, left[i]); }
    bool sharesThis[HoldemState::SEATS];
    for (int i = 0; i < HoldemState::SEATS; ++i) sharesThis[i] = left[i] > 0 && score[i] == best;
    for (int i = 0; i < HoldemState::SEATS; ++i) { int32_t part = min(left[i], layer); if (part > 0) { sum += part; left[i] -= part; } }
    int32_t share = sum / winners, odd = sum % winners;   // odd dollars go to the first winner after the dealer
    for (int step = 1; step <= HoldemState::SEATS; ++step) {
      int seat = (st.dealer + step) % HoldemState::SEATS;
      if (!sharesThis[seat]) continue;
      won[seat] += share + odd; odd = 0;
      if (topSeat < 0 || (seat == 0 && topShared > 1 && score[0] == score[topSeat])) { topSeat = seat; topShared = winners; }
    }
  }
  for (int i = 0; i < HoldemState::SEATS; ++i) { st.stack[i] += won[i]; st.pot -= won[i]; }
  for (int i = 0; i < HoldemState::SEATS; ++i) st.stack[i] += left[i];   // nobody left to win it: back to its owner
  const int32_t profit = won[0] - st.totalContrib[0];
  if (won[0] > 0 && profit > 0) {
    gamesSave.holdemWins++;
    saveGamesState();
    snprintf(st.banner, sizeof(st.banner), topShared > 1 && topSeat == 0 ? "SPLIT +$%ld (%s)" : "YOU WIN $%ld (%s)", (long)(topShared > 1 && topSeat == 0 ? profit : won[0]), names[0]);
    gameBeep(880, 120);
  } else if (topShared > 1) {
    snprintf(st.banner, sizeof(st.banner), "SPLIT POT (%s)", names[topSeat]);
    gameBeep(440, 90);
  } else if (topSeat >= 0) {
    snprintf(st.banner, sizeof(st.banner), "AI-%d WINS (%s)", topSeat, names[topSeat]);
    gameBeep(220, 110);
  }
  st.pot = 0;
}

static inline void heAdvanceTurn(HoldemState& st) {
  if (heActiveCount(st) <= 1) {
    for (int i = 0; i < HoldemState::SEATS; ++i) {
      if (!st.folded[i]) {
        st.stack[i] += st.pot;
        if (i == 0) {
          gamesSave.holdemWins++;
          saveGamesState();
          snprintf(st.banner, sizeof(st.banner), "YOU WIN $%ld", (long)st.pot);
          gameBeep(820, 90);
        } else {
          snprintf(st.banner, sizeof(st.banner), "AI-%d takes pot", i);
          gameBeep(240, 80);
        }
        st.pot = 0;
        st.street = HoldemState::ST_SHOWDOWN;
        return;
      }
    }
  }

  // Check if betting round is complete
  bool roundDone = true;
  for (int i = 0; i < HoldemState::SEATS; ++i) {
    if (st.folded[i] || st.allIn[i]) continue;
    if (!st.acted[i] || st.betThisRound[i] < st.currentBet) { roundDone = false; break; }
  }

  int canStillBet = 0;
  for (int i = 0; i < HoldemState::SEATS; ++i) canStillBet += !st.folded[i] && !st.allIn[i];
  if (roundDone) {
    // Everyone (or everyone but one) is all-in: nothing left to decide, so the rest of the cards are dealt at once
    if (st.street == HoldemState::ST_RIVER || canStillBet <= 1) { heResolveShowdown(st); return; }
    st.street = (HoldemState::Street)((int)st.street + 1);
    if (st.street == HoldemState::ST_FLOP) {
      st.board[st.boardCount++] = st.deck[st.deckPos++];
      st.board[st.boardCount++] = st.deck[st.deckPos++];
      st.board[st.boardCount++] = st.deck[st.deckPos++];
    } else {
      st.board[st.boardCount++] = st.deck[st.deckPos++];
    }
    st.currentBet = 0;
    st.raisesThisStreet = 0;
    for (int i = 0; i < HoldemState::SEATS; ++i) {
      st.betThisRound[i] = 0;
      st.acted[i] = false;
      if (!st.folded[i] && !st.allIn[i]) st.lastAction[i][0] = 0;
    }
    st.actor = (st.dealer + 1) % HoldemState::SEATS;
  } else {
    st.actor = (st.actor + 1) % HoldemState::SEATS;
  }

  // Skip folded/all-in seats
  for (int tries = 0; tries < HoldemState::SEATS; ++tries) {
    if (!st.folded[st.actor] && !st.allIn[st.actor]) break;
    st.actor = (st.actor + 1) % HoldemState::SEATS;
  }
  st.nextAiMs = millis() + 420;
}

// Three raises a round at most, and only with more chips than it takes to call
static inline bool heCanRaise(const HoldemState& st, int seat) {
  return st.raisesThisStreet < 3 && st.stack[seat] > st.currentBet - st.betThisRound[seat];
}

static inline void heApplyAction(HoldemState& st, int seat, int action, int32_t raiseAmt = 0) {
  // action: 0=fold, 1=check/call, 2=raise
  st.acted[seat] = true;
  int32_t toCall = max((int32_t)0, st.currentBet - st.betThisRound[seat]);
  if (action == 0 && toCall > 0) {
    st.folded[seat] = true;
    strcpy(st.lastAction[seat], "FOLD");
    gameBeep(220, 20);
  } else if (action == 2 && heCanRaise(st, seat)) {
    int32_t target = max(st.currentBet + st.bigBlind, st.currentBet + raiseAmt);
    int32_t pay = min(st.stack[seat], target - st.betThisRound[seat]);
    st.stack[seat] -= pay;
    st.betThisRound[seat] += pay;
    st.totalContrib[seat] += pay;
    st.pot += pay;
    if (st.betThisRound[seat] > st.currentBet) st.currentBet = st.betThisRound[seat];
    if (st.stack[seat] == 0) st.allIn[seat] = true;
    st.raisesThisStreet++;
    snprintf(st.lastAction[seat], sizeof(st.lastAction[seat]), "RAISE $%ld", (long)st.currentBet);
    gameBeep(680, 24);
  } else {
    int32_t pay = min(st.stack[seat], toCall);
    st.stack[seat] -= pay;
    st.betThisRound[seat] += pay;
    st.totalContrib[seat] += pay;
    st.pot += pay;
    if (st.stack[seat] == 0 && pay > 0) st.allIn[seat] = true;
    strcpy(st.lastAction[seat], toCall == 0 ? "CHECK" : "CALL");
    gameBeep(460, 18);
  }
  heAdvanceTurn(st);
}

static inline void heRunAiTurn(HoldemState& st) {
  int s = st.actor;
  int32_t toCall = max((int32_t)0, st.currentBet - st.betThisRound[s]);
  float potOdds = toCall > 0 ? (float)toCall / (float)(st.pot + toCall) : 0.0f;
  int opps = max(1, heActiveCount(st) - 1);

  if (st.diff == DIFF_EASY) {
    // Loose-passive calling station
    if (toCall == 0) heApplyAction(st, s, gameRandInt(6) == 0 ? 2 : 1, st.bigBlind);
    else if (gameRandInt(10) < 7 || toCall <= st.bigBlind * 2) heApplyAction(st, s, 1);
    else heApplyAction(st, s, 0);
    return;
  }

  if (st.diff == DIFF_MEDIUM) {
    // Straightforward ABC poker (Chen preflop, hand category postflop)
    if (st.street == HoldemState::ST_PREFLOP) {
      float ch = chenPreflopScore(st.hole[s][0], st.hole[s][1]);
      if (ch >= 10) heApplyAction(st, s, 2, st.bigBlind * 2);
      else if (ch >= 6 || toCall == 0) heApplyAction(st, s, 1);
      else heApplyAction(st, s, 0);
    } else {
      PlayingCard seven[7];
      for (int i = 0; i < st.boardCount; ++i) seven[i] = st.board[i];
      seven[st.boardCount] = st.hole[s][0]; seven[st.boardCount + 1] = st.hole[s][1];
      uint32_t cat = evalHoldemHand(seven, st.boardCount + 2) >> 20;
      if (cat >= 2) heApplyAction(st, s, 2, max(st.bigBlind, st.pot / 2));
      else if (cat >= 1 || toCall == 0 || toCall <= st.pot / 4) heApplyAction(st, s, 1);
      else heApplyAction(st, s, 0);
    }
    return;
  }

  // Hard (40 trials) & Expert (110 trials + tightened opponent range + balanced bluffing)
  int trials = st.diff == DIFF_EXPERT ? 110 : 40;
  bool tightRanges = (st.diff == DIFF_EXPERT && st.raisesThisStreet > 0);
  float eq = holdemEquityEstimate(st.hole[s], st.board, st.boardCount, opps, trials, tightRanges);
  float margin = st.diff == DIFF_EXPERT ? 0.03f : 0.06f;

  // Balanced bluff frequency (Expert only, never against huge raises)
  bool bluff = (st.diff == DIFF_EXPERT && toCall == 0 && st.raisesThisStreet == 0 && gameRandInt(100) < 18);
  if (eq > 0.62f || (eq > 0.50f && toCall == 0) || bluff) {
    int32_t size = (int32_t)(st.pot * (eq > 0.75f ? 0.75f : 0.5f));
    size = max(st.bigBlind, (size / 10) * 10);
    heApplyAction(st, s, 2, size);
  } else if (toCall == 0 || eq + margin >= potOdds) {
    heApplyAction(st, s, 1);
  } else {
    heApplyAction(st, s, 0);
  }
}

static inline void heDraw(const HoldemState& st) {
  clearScreen();
  drawStatusBar("HOLD'EM");

  screenCanvas.setFont(FONT_SMALL);
  screenCanvas.setTextDatum(top_left);
  screenCanvas.setTextColor(theme.accent);
  if (st.pot) screenCanvas.drawString("POT $" + String(st.pot), 5, STATUS_BAR_HEIGHT + 3);
  drawDifficultyPill(SCREEN_WIDTH - 4, STATUS_BAR_HEIGHT + 2, st.diff);

  // 3 AI seats along top
  for (int i = 1; i <= 3; ++i) {
    int sx = 6 + (i - 1) * 78;
    int sy = 30;
    bool active = (st.street != HoldemState::ST_SHOWDOWN && st.actor == i);
    screenCanvas.fillRoundRect(sx, sy, 74, 24, 3, st.folded[i] ? theme.background : theme.dark);
    screenCanvas.drawRoundRect(sx, sy, 74, 24, 3, active ? theme.accent : theme.dim);
    screenCanvas.setTextDatum(top_left);
    screenCanvas.setTextColor(st.folded[i] ? theme.dim : theme.normal);
    char hdr[16];
    snprintf(hdr, sizeof(hdr), "AI%d%s", i, st.dealer == i ? "*" : "");
    screenCanvas.drawString(hdr, sx + 3, sy + 2);
    screenCanvas.setTextDatum(top_right);
    screenCanvas.setTextColor(theme.good);
    screenCanvas.drawString("$" + String(st.stack[i]), sx + 71, sy + 2);
    screenCanvas.setTextDatum(top_left);
    if (st.street == HoldemState::ST_SHOWDOWN && !st.folded[i]) {
      int x = sx + 4;
      for (const PlayingCard& card : st.hole[i]) {
        screenCanvas.setTextColor(theme.bright);
        screenCanvas.drawString(cardRankLabel(card.rank), x, sy + 13);
        x += screenCanvas.textWidth(cardRankLabel(card.rank)) + 5;
        drawSuitPip(x, sy + 17, card.suit, card.suit == 1 || card.suit == 2 ? theme.alert : theme.bright);
        x += 11;
      }
    } else {
      screenCanvas.setTextColor(st.folded[i] ? theme.dim : theme.info);
      screenCanvas.drawString(st.lastAction[i][0] ? st.lastAction[i] : "--", sx + 4, sy + 13);
    }
  }

  // Community board cards (center)
  for (int i = 0; i < 5; ++i) {
    int cx = 42 + i * 32;
    if (i < st.boardCount) drawPlayingCard(cx, 58, 28, 34, st.board[i], true);
    else screenCanvas.drawRoundRect(cx, 58, 28, 34, 3, theme.dark);
  }

  // Bottom: player hole cards + hand name + stack
  drawPlayingCard(8, 94, 28, 36, st.hole[0][0], true, st.actor == 0 && st.street != HoldemState::ST_SHOWDOWN);
  drawPlayingCard(40, 94, 28, 36, st.hole[0][1], true, st.actor == 0 && st.street != HoldemState::ST_SHOWDOWN);
  screenCanvas.setFont(FONT_SMALL);
  screenCanvas.setTextDatum(top_left);
  screenCanvas.setTextColor(theme.good);
  screenCanvas.drawString("YOU $" + String(st.stack[0]) + (st.dealer == 0 ? " (D)" : ""), 74, 96);

  if (st.banner[0]) {
    screenCanvas.setTextColor(theme.accent);
    screenCanvas.drawString(fitTextToWidth(st.banner, 162), 74, 108);
    screenCanvas.setTextColor(theme.bright);
    screenCanvas.drawString("next hand", 74 + drawHintCap("OK", 74, 125) + 3, 125);
  } else {
    PlayingCard seven[7];
    for (int i = 0; i < st.boardCount; ++i) seven[i] = st.board[i];
    seven[st.boardCount] = st.hole[0][0]; seven[st.boardCount + 1] = st.hole[0][1];
    const char* hname = "";
    evalHoldemHand(seven, st.boardCount + 2, &hname);
    screenCanvas.setTextColor(theme.info);
    screenCanvas.drawString(hname, 74, 108);
    int32_t toCall = min(st.stack[0], max((int32_t)0, st.currentBet - st.betThisRound[0]));
    if (st.street != HoldemState::ST_SHOWDOWN && st.actor == 0) {
      if (toCall) {
        screenCanvas.setTextDatum(top_right);
        screenCanvas.setTextColor(theme.accent);
        screenCanvas.drawString("$" + String(toCall) + " to call", SCREEN_WIDTH - 5, 96);
      }
      int x = 74;
      const char* const keys[3][2] = { { "C", toCall ? "call" : "check" }, { "R", "raise" }, { "F", "fold" } };
      for (const auto& key : keys) {
        if (key[0][0] == 'R' && !heCanRaise(st, 0)) continue;
        x += drawHintCap(key[0], x, 125) + 3;
        screenCanvas.setTextColor(theme.bright); screenCanvas.drawString(key[1], x, 125);
        x += screenCanvas.textWidth(key[1]) + 8;
      }
    } else if (st.lastAction[0][0]) {
      screenCanvas.setTextColor(theme.dim);
      screenCanvas.drawString(st.lastAction[0], 74, 120);
    }
  }

  if (st.street == HoldemState::ST_SHOWDOWN)
    drawHintBar("OK next hand  DEL back");
  else
    drawHintBar("C call  R raise  F fold  DEL back");
}

inline void runHoldemGame() {
  auto st = newGame<HoldemState>("HOLD'EM");
  if (!st) return;
  st->diff = currentDifficulty();
  if (!ensureCasinoBankroll("HOLD'EM", 50)) return;
  int32_t buyin = min<int32_t>(500, gamesSave.bankroll);
  st->startingBuyin = buyin;
  st->stack[0] = buyin;
  gamesSave.bankroll -= buyin;
  heStartHand(*st);
  auto nextHand = [&]() -> bool {   // false: out of money and no new chips wanted
    if (st->stack[0] < st->bigBlind) {   // new chips come out of the bankroll, like at any table
      gamesSave.bankroll += st->stack[0];
      st->stack[0] = 0;
      saveGamesState();
      if (!ensureCasinoBankroll("HOLD'EM", 50)) return false;
      const int32_t chips = min<int32_t>(500, gamesSave.bankroll);
      gamesSave.bankroll -= chips;
      st->stack[0] = chips;
      heStartHand(*st);
      snprintf(st->lastAction[0], sizeof(st->lastAction[0]), "REBUY $%ld", (long)chips);
      return true;
    }
    heStartHand(*st);
    return true;
  };

  for (;;) {
    M5Cardputer.update();
    if (st->street != HoldemState::ST_SHOWDOWN && st->actor != 0 && millis() >= st->nextAiMs) {
      heRunAiTurn(*st);
    }

    KeyPress key = readNavigationKey();
    if (key.any) {
      if (key.back) {
        gamesSave.bankroll += st->stack[0];
        saveGamesState();
        releaseGameSpeaker();
        return;
      }
      char c = key.typedCharacter;
      if (st->street == HoldemState::ST_SHOWDOWN) {
        if ((key.enter || key.space) && !key.autoRepeat && !nextHand()) { releaseGameSpeaker(); return; }
      } else if (st->actor == 0 && !key.autoRepeat) {   // a key held too long is one action, not several
        if (c == 'f' || c == 'F') heApplyAction(*st, 0, 0);
        else if (c == 'c' || c == 'C' || key.space || key.enter) heApplyAction(*st, 0, 1);
        else if ((c == 'r' || c == 'R') && heCanRaise(*st, 0)) heApplyAction(*st, 0, 2, max(st->bigBlind, st->pot / 2));
      }
    }
    heDraw(*st);
    presentFrame();
    waitGameFrame(28);
  }
}
