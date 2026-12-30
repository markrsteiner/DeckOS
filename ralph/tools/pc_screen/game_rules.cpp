// Plays the real games without a screen: made-up players of different skill check scoring, winning, losing, starting again and
// what is saved. Nothing here touches a real Cardputer.
#include <M5Cardputer.h>
#include "lgfx/utility/lgfx_qrcode.h"
#define ARDUINO 10800   // only now: the drawing library must keep thinking it is on a PC
#include "sketch.h"
#include "pretend_world.h"
#include <set>
const uint8_t certificateListStart[1] = {}, certificateListEnd[1] = {};

static int passed = 0, failed = 0;
#define CHECK(ok, ...) do { if (ok) ++passed; else { ++failed; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

// what a restart of the device would read back
static GamesSave savedOnDevice() { GamesSave now = gamesSave; gamesSave = GamesSave(); gamesSaveLoaded = false; loadGamesSave(); GamesSave stored = gamesSave; gamesSave = now; return stored; }

// ---------------------------------------------------------------- Pong
// aim: how far from the paddle's middle it likes to hit (0..11); slip: how far off it guesses, like a person
static void pongPlayer(const PongState& st, ArcadeInput& in, float aim, float& slip, bool& away) {
  float mid = (PongState::COURT_TOP + PongState::COURT_BOT) / 2.0f, want = mid;
  if (st.ballVx < 0) {
    if (away) { away = false; slip = gameRandFloat(-aim, aim); }
    float back = SCREEN_WIDTH - st.ballX, land = pongPredictY(back, st.ballY, -st.ballVx, st.ballVy, SCREEN_WIDTH - 12);
    want = land + slip;
  } else away = true;
  in.up = st.playerY > want + 2; in.down = st.playerY < want - 2;
}
static void checkPong() {
  int ordinaryWins[DIFF_COUNT] = {};
  for (int d = 0; d < DIFF_COUNT; ++d) {
    gamesSave.difficulty = d;
    int won = 0, stuck = 0, games = 40; long frames = 0, points = 0;
    for (int game = 0; game < games; ++game) {
      PongState st; pongReset(st); float slip = 0; bool away = true; long f = 0; int before = gamesSave.pongWins + gamesSave.pongLosses;
      for (; f < 60000 && !st.gameOver; ++f) { ArcadeInput in; pongPlayer(st, in, 11, slip, away); pongUpdate(st, in); }
      frames += f; stuck += !st.gameOver; won += st.gameOver && st.playerScore == 7; points += st.playerScore;
      if (st.gameOver) CHECK(gamesSave.pongWins + gamesSave.pongLosses == before + 1 && max(st.playerScore, st.aiScore) == 7, "Pong counts one result per game");
    }
    printf("Pong %s: a very good player wins %d of %d, %d never end, %ld points each, %.0f s a game\n", difficultyFullName((GameDifficulty)d), won, games, stuck, points / games, frames / games * 0.022);
    CHECK(stuck == 0, "Pong %s: games that never end", difficultyFullName((GameDifficulty)d));
    CHECK(won > 0, "Pong %s can't be won", difficultyFullName((GameDifficulty)d));
    for (int game = 0; game < 200; ++game) {   // someone who misses about one ball in eight
      PongState st; pongReset(st); float slip = 0; bool away = true;
      for (long f = 0; f < 60000 && !st.gameOver; ++f) { ArcadeInput in; pongPlayer(st, in, 17.5f, slip, away); pongUpdate(st, in); }
      ordinaryWins[d] += st.playerScore == 7;
    }
    printf("Pong %s: an ordinary player wins %d of 200\n", difficultyFullName((GameDifficulty)d), ordinaryWins[d]);
    PongState idle; pongReset(idle); int losses = gamesSave.pongLosses;
    for (int f = 0; f < 60000 && !idle.gameOver; ++f) pongUpdate(idle, ArcadeInput());
    CHECK(idle.gameOver && idle.aiScore == 7 && gamesSave.pongLosses == losses + 1, "Pong %s: standing still loses", difficultyFullName((GameDifficulty)d));
    pongReset(idle); CHECK(!idle.gameOver && !idle.playerScore && !idle.aiScore, "Pong starts again at 0");
  }
  for (int d = 1; d < DIFF_COUNT; ++d) CHECK(ordinaryWins[d] <= ordinaryWins[d - 1] + 10, "Pong gets harder with every level");
  CHECK(savedOnDevice().pongWins == gamesSave.pongWins && savedOnDevice().pongLosses == gamesSave.pongLosses, "Pong results are saved");
}

// ---------------------------------------------------------------- Brick Breaker
static void checkBricks() {
  for (int d = 0; d < DIFF_COUNT; ++d) {
    gamesSave.difficulty = d; gamesSave.brickBest = 0;
    BrickState st; brkResetGame(st); int startLives = st.lives, bestLevel = 1; long f = 0; float slip = 0; uint32_t last = 0;
    for (; f < 400000 && !st.gameOver && st.level < 8; ++f) {
      ArcadeInput in; const BrickState::Ball* low = nullptr;
      for (auto& b : st.balls) if (b.active && (!low || b.y > low->y)) low = &b;
      if (f % 40 == 0) slip = gameRandFloat(-st.paddleW * 0.4f, st.paddleW * 0.4f);
      if (low) { in.left = st.paddleX > low->x + slip + 2; in.right = st.paddleX < low->x + slip - 2; }
      in.fire = f % 50 == 0;
      brkUpdate(st, in);
      CHECK(st.score >= last, "Brick Breaker's score only goes up"); last = st.score; bestLevel = max(bestLevel, st.level);
      int balls = 0; for (auto& b : st.balls) if (b.active) { ++balls; if (b.x < 0 || b.x > SCREEN_WIDTH || !isfinite(b.x) || !isfinite(b.y)) CHECK(false, "a ball left the field"); }
      if (!st.gameOver) CHECK(balls >= 1 && st.lives >= 1 && st.lives <= 5, "a ball and a life while playing");
    }
    printf("Brick Breaker %s: a good player reaches stage %d, score %lu, %.0f s\n", difficultyFullName((GameDifficulty)d), bestLevel, (unsigned long)st.score, f * 0.024);
    CHECK(bestLevel >= (d == DIFF_EXPERT ? 1 : 2), "Brick Breaker %s: stage 1 can be cleared", difficultyFullName((GameDifficulty)d));
    BrickState idle; brkResetGame(idle); CHECK(idle.lives == startLives && idle.score == 0 && idle.level == 1, "Brick Breaker starts again clean");
    int left = 0; for (auto& row : idle.bricks) for (uint8_t b : row) left += b > 0; CHECK(left == 60, "stage 1 has 60 bricks");
    ArcadeInput corner; corner.left = true; for (f = 0; f < 300000 && !idle.gameOver; ++f) { corner.fire = f % 50 == 0; brkUpdate(idle, corner); }
    CHECK(idle.gameOver && idle.lives == 0, "Brick Breaker ends after the last life");
    CHECK(gamesSave.brickBest >= idle.score && savedOnDevice().brickBest == gamesSave.brickBest, "Brick Breaker's best score is saved");
  }
}

// ---------------------------------------------------------------- Asteroids
static void checkAsteroids() {
  for (int d = 0; d < DIFF_COUNT; ++d) {
    gamesSave.difficulty = d; gamesSave.asteroidsBest = 0;
    AsteroidsState st; astResetGame(st);
    // one big rock is worth 20 + 2 x 50 + 4 x 100
    for (auto& r : st.rocks) r.active = false;
    astSpawnRock(st, 60, 60, 3, 1.0f); st.ufoSpawnTimer = 60000; uint32_t before = st.score;
    for (int f = 0; f < 20000 && st.wave == 1; ++f) {
      st.invulnFrames = 100;
      for (auto& r : st.rocks) if (r.active) { for (auto& b : st.bullets) b.active = false; auto& b = st.bullets[0]; b.active = true; b.fromUfo = false; b.x = r.x; b.y = r.y; b.vx = r.vx; b.vy = r.vy; b.ttl = 5; break; }
      astUpdate(st, ArcadeInput());
    }
    CHECK(st.score - before == 520, "Asteroids: a big rock gave %lu, not 520", (unsigned long)(st.score - before));
    int rocks = 0; for (auto& r : st.rocks) rocks += r.active;
    CHECK(st.wave == 2 && rocks == (d == 0 ? 4 : d == 1 ? 5 : 6), "Asteroids: wave 2 brings one more rock");
    // an average player: turns to the nearest rock and shoots
    astResetGame(st); CHECK(st.score == 0 && st.wave == 1 && !st.gameOver, "Asteroids starts again clean"); long f = 0; uint32_t last = 0;
    for (; f < 400000 && !st.gameOver; ++f) {
      ArcadeInput in; float best = 1e9f, aim = 0;
      for (auto& r : st.rocks) if (r.active) { float dx = r.x - st.shipX, dy = r.y - st.shipY, far = dx * dx + dy * dy; if (far < best) { best = far; float t = sqrtf(far) / 4.4f; aim = atan2f(dy + r.vy * t, dx + r.vx * t); } }
      float turn = remainderf(aim - st.shipAngle, 2 * PI); in.left = turn < -0.1f; in.right = turn > 0.1f; in.fire = best < 1e8f && fabsf(turn) < 0.2f;
      astUpdate(st, in); CHECK(st.score >= last && isfinite(st.shipX) && isfinite(st.shipY), "Asteroids stays sane"); last = st.score;
    }
    printf("Asteroids %s: an average player reaches wave %d, score %lu, %.0f s\n", difficultyFullName((GameDifficulty)d), st.wave, (unsigned long)st.score, f * 0.026);
    CHECK(st.gameOver && st.lives == 0 && gamesSave.asteroidsBest == st.score && savedOnDevice().asteroidsBest == st.score, "Asteroids ends and saves the best score");
    CHECK(st.wave >= (d == DIFF_EASY ? 2 : 1), "Asteroids Easy: wave 1 can be cleared");
  }
}

// ---------------------------------------------------------------- Roulette: every slot, every bet
static void checkRoulette() {
  for (int d = 0; d < DIFF_COUNT; ++d) {
    gamesSave.difficulty = d; const int slots = d < 2 ? 37 : d == 2 ? 38 : 39;
    for (int bet = 0; bet < RouletteState::BET_TYPES; ++bet) {
      long back = 0; int wins = 0;
      for (int slot = 0; slot < slots; ++slot) {
        RouletteState st; st.diff = (GameDifficulty)d; st.straightNum = 0; st.bets[bet] = 100; st.winSlot = slot; gamesSave.bankroll = 1000;
        roulResolve(st); back += gamesSave.bankroll - 1000; wins += gamesSave.bankroll > 1100; CHECK(roulTotalStake(st) == 0 && st.history[0] == slot, "the table is cleared after a spin");
      }
      long expect = bet == 9 ? 3600 : 3600 + (d == DIFF_EASY && bet < 6 ? 50 : 0);   // every bet returns 36 of the slots' stakes
      CHECK(back == expect && wins == (bet < 6 ? 18 : bet < 9 ? 12 : 1), "Roulette level %d bet %d: %d wins, $%ld back, not $%ld", d, bet, wins, back, expect);
    }
    long seen[39] = {}; for (int i = 0; i < 390000; ++i) ++seen[gameRandInt(slots)];
    for (int i = 0; i < slots; ++i) CHECK(fabs(seen[i] - 390000.0 / slots) < 650, "slot %d comes up %ld times", i, seen[i]);
  }
}

// ---------------------------------------------------------------- Craps: all 36 throws, worked out to the end
static double crapsWorth(CrapsState start, int throwNumber = 0) {   // what the bets on the table are worth, in dollars, once all are settled
  double sum = 0; int open = 0; int32_t total = crapsTotalBets(start);
  for (int a = 1; a <= 6; ++a) for (int b = 1; b <= 6; ++b) {
    CrapsState st = start; st.die1 = a; st.die2 = b; gamesSave.bankroll = 0; crapsResolve(st);
    int32_t now = crapsTotalBets(st); double got = gamesSave.bankroll + now - total;
    if (now == 0) sum += got; else if (st.point == start.point && now == total && got == 0) ++open; else sum += got + (throwNumber < 3 ? crapsWorth(st, throwNumber + 1) : 0);
  }
  return sum / (36 - open);
}
static void checkCraps() {
  gamesSave.difficulty = DIFF_MEDIUM; auto near = [](double a, double b) { return fabs(a - b) < 1e-6; };
  auto worth = [](int bet, int dollars, int point = 0, int line = 0, int lineBet = 0) { CrapsState st; st.point = point; st.bets[bet] = dollars; if (lineBet) st.bets[line] = lineBet; return crapsWorth(st); };
  double pass = worth(0, 990), dont = worth(1, 990); CrapsState fieldState; fieldState.bets[2] = 360; double field = crapsWorth(fieldState);
  printf("Craps, per $100: pass line %.3f, don't pass %.3f, field %.3f\n", pass / 9.9, dont / 9.9, field / 3.6);
  CHECK(near(pass, -990.0 * 7 / 495), "pass line costs 1.414%%"); CHECK(near(dont, -990.0 * 3 / 220), "don't pass costs 1.364%%"); CHECK(near(field, -10), "field costs 2.778%%");
  for (int point : { 4, 5, 6, 8, 9, 10 }) {   // free odds are fair on both sides: they add nothing and cost nothing
    double line = worth(0, 60, point), withOdds = worth(5, 60, point, 0, 60), against = worth(1, 60, point), withLaid = worth(5, 60, point, 1, 60);
    CHECK(near(line, withOdds), "point %d: pass odds are worth %.4f", point, withOdds - line); CHECK(near(against, withLaid), "point %d: don't pass odds are worth %.4f", point, withLaid - against);
    CrapsState st; st.point = point; st.bets[1] = st.bets[5] = 60; st.die1 = 3; st.die2 = 4; gamesSave.bankroll = 0; crapsResolve(st); CHECK(gamesSave.bankroll > 180 && strchr(st.msg, '+'), "don't pass and its odds win with the seven: %s", st.msg);
    st = CrapsState(); st.point = point; st.bets[1] = 60; st.die1 = point > 6 ? 6 : point - 1; st.die2 = point - st.die1; crapsResolve(st); CHECK(strstr(st.msg, "-$60"), "losing says so: %s", st.msg);
  }
  CrapsState place; place.point = 5; place.bets[3] = 60; place.die1 = 2; place.die2 = 4; gamesSave.bankroll = 0; crapsResolve(place); CHECK(gamesSave.bankroll == 70 && place.bets[3] == 60, "place 6 pays 7 to 6 and stays");
}

// ---------------------------------------------------------------- Blackjack: thousands of hands, played by the key tips
static void checkBlackjack() {
  auto value = [](const PlayingCard* h, int n) { int sum = 0; bool ace = false; for (int i = 0; i < n; ++i) { sum += min(10, h[i].rank == 14 ? 1 : (int)h[i].rank); ace |= h[i].rank == 14; } return ace && sum <= 11 ? sum + 10 : sum; };
  for (int d = 0; d < DIFF_COUNT; ++d) {
    auto table = std::make_unique<BlackjackState>(); BlackjackState& st = *table; st.diff = (GameDifficulty)d; st.bet = 100; bjReshuffle(st); gamesSave.difficulty = d; gamesSave.bankroll = 5000000;
    long hands = 200000, twice = 0; double start = gamesSave.bankroll; int splits = 0, doubles = 0, insured = 0;
    auto press = [&](char c, bool ok = false) { KeyPress key; key.any = true; key.typedCharacter = c; key.enter = ok; bjPress(st, key); };
    for (long hand = 0; hand < hands; ++hand) {
      if (gamesSave.bankroll < 1000000) { start += 4000000; gamesSave.bankroll += 4000000; }
      int32_t before = gamesSave.bankroll; press(0, true);
      if (st.phase == BlackjackState::PH_INSURANCE) { bool yes = gameRandInt(8) == 0; insured += yes; press(yes ? 'y' : 'n'); }
      for (int step = 0; step < 60 && st.phase != BlackjackState::PH_RESULT; ++step) {
        if (st.phase == BlackjackState::PH_DEALER) { delay(400); bjDealerTurn(st); continue; }
        const PlayingCard* mine = st.hands[st.activeHand]; int n = st.handCount[st.activeHand];
        if (n == 2 && st.numHands == 1 && mine[0].rank == mine[1].rank && (mine[0].rank == 8 || mine[0].rank == 14)) { ++splits; press('p'); continue; }
        GameDifficulty real = st.diff; st.diff = DIFF_EASY; std::string tip = bjBasicTip(st); st.diff = real;
        if (tip.find("Double") != tip.npos) { ++doubles; press('d'); } else press(tip.find("Stand") != tip.npos ? 's' : 'h');
      }
      CHECK(st.phase == BlackjackState::PH_RESULT, "a hand of Blackjack ends");
      // settle it again, independently
      int dealer = value(st.dealer, st.dealerCount); bool dealerNatural = st.dealerCount == 2 && dealer == 21; long net = st.insuranceBet ? (dealerNatural ? 2 : -1) * st.insuranceBet : 0;
      for (int h = 0; h < st.numHands; ++h) {
        int me = value(st.hands[h], st.handCount[h]), bet = st.handBets[h]; bool natural = st.numHands == 1 && st.handCount[h] == 2 && me == 21;
        net += natural && dealerNatural ? 0 : natural ? (d == DIFF_EXPERT ? bet * 6 / 5 : bet * 3 / 2) : dealerNatural || me > 21 ? -bet : dealer > 21 || me > dealer ? bet : me == dealer ? 0 : -bet;
      }
      CHECK(gamesSave.bankroll - before == net, "Blackjack paid %ld, should be %ld", (long)(gamesSave.bankroll - before), net);
      if (d == 0) { std::set<int> table; int cards = 0; auto add = [&](const PlayingCard* h, int n) { for (int i = 0; i < n; ++i, ++cards) table.insert(h[i].rank * 4 + h[i].suit); }; add(st.dealer, st.dealerCount); for (int h = 0; h < st.numHands; ++h) add(st.hands[h], st.handCount[h]); twice += (int)table.size() != cards; }
    }
    { st.phase = BlackjackState::PH_PLAY; st.numHands = 1; st.activeHand = 0; st.handCount[0] = 2; st.hands[0][0] = { 2, 0 }; st.hands[0][1] = { 3, 0 }; KeyPress held; held.any = held.autoRepeat = true; held.typedCharacter = 'h'; bjPress(st, held); CHECK(st.handCount[0] == 2, "a held key takes no second card"); st.phase = BlackjackState::PH_BET; }
    double edge = (gamesSave.bankroll - start) / hands;
    printf("Blackjack %s: $%.2f per $100 hand, %d splits, %d doubles, %d insured\n", difficultyFullName((GameDifficulty)d), edge, splits, doubles, insured);
    CHECK(edge < 1.5 && edge > -5, "Blackjack's odds look like a casino's: %.2f", edge); CHECK(twice == 0, "one deck, but %ld hands showed a card twice", twice); CHECK(splits > 1000 && doubles > 1000, "splits and doubles happen");
  }
}

// ---------------------------------------------------------------- Texas Hold'em
static void checkHoldem() {
  // every 5-card hand there is, counted: these numbers are in any book on poker
  PlayingCard deck[52]; int n = 0; for (uint8_t s = 0; s < 4; ++s) for (uint8_t r = 2; r <= 14; ++r) deck[n++] = { r, s };
  long kinds[9] = {}; PlayingCard h[7];
  for (int a = 0; a < 48; ++a) for (int b = a + 1; b < 49; ++b) for (int c = b + 1; c < 50; ++c) for (int d = c + 1; d < 51; ++d) for (int e = d + 1; e < 52; ++e) { h[0] = deck[a]; h[1] = deck[b]; h[2] = deck[c]; h[3] = deck[d]; h[4] = deck[e]; ++kinds[evalHoldemHand(h, 5) >> 20]; }
  const long book[9] = { 1302540, 1098240, 123552, 54912, 10200, 5108, 3744, 624, 40 };
  for (int k = 0; k < 9; ++k) CHECK(kinds[k] == book[k], "poker hand kind %d: %ld, not %ld", k, kinds[k], book[k]);
  // the best of 7 cards is the best of its 21 fives
  for (int round = 0; round < 20000; ++round) {
    for (int i = 0; i < 7; ++i) std::swap(deck[i], deck[i + gameRandInt(52 - i)]);
    uint32_t best = 0; for (int x = 0; x < 7; ++x) for (int y = x + 1; y < 7; ++y) { PlayingCard five[5]; int k = 0; for (int i = 0; i < 7; ++i) if (i != x && i != y) five[k++] = deck[i]; best = max(best, evalHoldemHand(five, 5)); }
    CHECK(evalHoldemHand(deck, 7) == best, "seven cards are worth their best five");
  }
  // who gets what: seats, what they put in, what they hold, what they should win
  struct Case { const char* what; int32_t in[4]; bool out[4]; PlayingCard hole[4][2]; int32_t gets[4]; };
  const PlayingCard AA[2] = { { 14, 0 }, { 14, 1 } }, KK[2] = { { 13, 0 }, { 13, 1 } }, QQ[2] = { { 12, 0 }, { 12, 1 } }, x7[2] = { { 7, 0 }, { 6, 1 } }, AAx[2] = { { 14, 2 }, { 14, 3 } };
  auto two = [](PlayingCard (&to)[2], const PlayingCard* from) { to[0] = from[0]; to[1] = from[1]; };
  Case cases[] = {
    { "a small all-in can't win everything", { 20, 500, 500, 0 }, { false, false, false, true }, {}, { 60, 960, 0, 0 } },
    { "equal hands share", { 100, 100, 100, 0 }, { false, false, false, true }, {}, { 150, 0, 150, 0 } },
    { "folded money goes to the winner", { 200, 50, 200, 200 }, { false, true, false, false }, {}, { 650, 0, 0, 0 } },
    { "what nobody matched comes back", { 100, 300, 100, 0 }, { false, false, false, true }, {}, { 300, 200, 0, 0 } },
  };
  two(cases[0].hole[0], AA); two(cases[0].hole[1], KK); two(cases[0].hole[2], QQ); two(cases[0].hole[3], x7);
  two(cases[1].hole[0], AA); two(cases[1].hole[1], KK); two(cases[1].hole[2], AAx); two(cases[1].hole[3], x7);
  two(cases[2].hole[0], AA); two(cases[2].hole[1], x7); two(cases[2].hole[2], KK); two(cases[2].hole[3], QQ);
  two(cases[3].hole[0], AA); two(cases[3].hole[1], KK); two(cases[3].hole[2], QQ); two(cases[3].hole[3], x7);
  const PlayingCard board[5] = { { 2, 2 }, { 3, 3 }, { 8, 2 }, { 9, 3 }, { 11, 2 } };
  for (auto& c : cases) {
    HoldemState st; for (int i = 0; i < 5; ++i) st.board[i] = board[i]; st.boardCount = 5;
    for (int i = 0; i < 4; ++i) { st.hole[i][0] = c.hole[i][0]; st.hole[i][1] = c.hole[i][1]; st.folded[i] = c.out[i]; st.totalContrib[i] = c.in[i]; st.pot += c.in[i]; st.stack[i] = 0; }
    heResolveShowdown(st); for (int i = 0; i < 4; ++i) CHECK(st.stack[i] == c.gets[i], "%s: seat %d gets $%ld, not $%ld (%s)", c.what, i, (long)st.stack[i], (long)c.gets[i], st.banner);
  }
  // whole games: no dollar appears or disappears, every hand ends, all-in runs out the cards by itself
  for (int d = 0; d < DIFF_COUNT; ++d) {
    gamesSave.difficulty = d; HoldemState st; st.diff = (GameDifficulty)d; long longest = 0; int allIns = 0, shown = 0, hands = d < 2 ? 5000 : 600;
    for (int hand = 0; hand < hands; ++hand) {
      if (st.stack[0] < 60) st.stack[0] = 500;
      heStartHand(st); int32_t total = st.pot; for (int32_t s : st.stack) total += s; long acts = 0; bool noOneLeft = false;
      for (; st.street != HoldemState::ST_SHOWDOWN && acts < 400; ++acts) {
        CHECK(!st.folded[st.actor] && !st.allIn[st.actor], "only a player with chips is asked");
        if (st.actor) heRunAiTurn(st); else { int r = gameRandInt(10); heApplyAction(st, 0, r < 2 ? 0 : r < 7 ? 1 : 2, r == 9 ? st.stack[0] : max(st.bigBlind, st.pot / 2)); }
        int32_t now = st.pot; for (int32_t s : st.stack) { now += s; CHECK(s >= 0, "no stack below zero"); } CHECK(now == total, "the table had $%ld, now $%ld", (long)total, (long)now);
      }
      for (bool a : st.allIn) allIns += a; shown += st.boardCount == 5; longest = max(longest, acts); CHECK(st.street == HoldemState::ST_SHOWDOWN && st.pot == 0, "the hand ends");
    }
    printf("Hold'em %s: %d hands, %d to the end, %d all-ins, longest %ld actions\n", difficultyFullName((GameDifficulty)d), hands, shown, allIns, longest); CHECK(allIns > 5 && shown > 50, "all-ins and showdowns happen");
  }
  PlayingCard empty[5]; float aces = holdemEquityEstimate(AA, empty, 0, 1, 20000, false), junk = holdemEquityEstimate(x7, empty, 0, 1, 20000, false), tight = holdemEquityEstimate(x7, empty, 0, 1, 20000, true);
  printf("Hold'em: aces win %.1f%%, 7-6 wins %.1f%%, %.1f%% against someone who raised\n", aces * 100, junk * 100, tight * 100); CHECK(fabs(aces - 0.852f) < 0.012f, "a pair of aces wins 85.2%%"); CHECK(tight < junk, "a raise is a bad sign");
}

// ---------------------------------------------------------------- Chess
static void chessSet(Chess::Engine& e, const char* fen) {
  static const char men[] = "PNBRQK", rights[] = "KQkq";
  e.reset(); memset(e.board, 0, sizeof(e.board)); int sq = 0; const char* p = fen;
  for (; *p && *p != ' '; ++p) if (isdigit(*p)) sq += *p - '0'; else if (*p != '/') { uint8_t kind = (uint8_t)(strchr(men, toupper(*p)) - men + 1), color = islower(*p) ? 1 : 0; if (kind == Chess::PT_K) e.kingSq[color] = sq; e.board[sq++] = Chess::makePiece(color, kind); }
  e.side = *++p == 'b'; p += 2; e.castle = 0; for (; *p && *p != ' '; ++p) if (const char* c = strchr(rights, *p)) e.castle |= 1 << (c - rights);
  if (*p) { ++p; e.epSq = *p == '-' ? -1 : (int8_t)Chess::Engine::parseSq(p); } e.computeHash(); e.refreshState();
}
static long perft(Chess::Engine& e, int depth) {
  if (!depth) return 1; Chess::Move moves[96]; int n = e.generatePseudo(moves); long sum = 0; Chess::UndoRec u; uint32_t before = e.hash;
  for (int i = 0; i < n; ++i) if (e.makeLegalMove(moves[i], u)) { uint32_t kept = e.hash; if (depth > 1) { e.computeHash(); CHECK(kept == e.hash, "the chess position's number is kept up to date"); } sum += perft(e, depth - 1); e.unmakeMove(u); CHECK(e.hash == before, "a move is taken back whole"); }
  return sum;
}
static Chess::Move chessFind(Chess::Engine& e, const char* text) { Chess::Move all[96]; int n = e.generateLegal(all); for (int i = 0; i < n; ++i) if (all[i].from == e.parseSq(text) && all[i].to == e.parseSq(text + 2)) return all[i]; return Chess::Move(); }
static void checkChess() {
  auto game = std::make_unique<Chess::Engine>(); Chess::Engine& e = *game; gamesSave.difficulty = DIFF_HARD;
  // counted by many chess programs: castling, en passant, promotion, pins, checks
  struct { const char* fen; int depth; long moves; } known[] = {
    { "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq -", 4, 197281 }, { "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq -", 3, 97862 },
    { "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - -", 5, 674624 }, { "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq -", 3, 9467 },
    { "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ -", 3, 62379 }, { "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - -", 3, 89890 } };
  for (auto& k : known) { chessSet(e, k.fen); long got = perft(e, k.depth); CHECK(got == k.moves, "chess: %ld ways to play %d moves, not %ld: %s", got, k.depth, k.moves, k.fen); }
  // how games end
  uint16_t wins = gamesSave.chessWins, losses = gamesSave.chessLosses;
  chessSet(e, "6k1/5ppp/8/8/8/8/8/R5K1 w - -"); e.commitMove(chessFind(e, "a1a8")); CHECK(e.gameOver && strstr(e.statusMsg, "You win") && gamesSave.chessWins == wins + 1, "mate wins: %s", e.statusMsg);
  e.undo(); CHECK(!e.gameOver && e.side == 0 && gamesSave.chessWins == wins && savedOnDevice().chessWins == wins, "taking back the mate takes back the win");
  chessSet(e, "r5k1/8/8/8/8/8/5PPP/6K1 b - -"); e.commitMove(chessFind(e, "a8a1")); CHECK(e.gameOver && strstr(e.statusMsg, "AI wins") && gamesSave.chessLosses == losses + 1, "being mated loses: %s", e.statusMsg);
  chessSet(e, "7k/8/5KQ1/8/8/8/8/8 w - -"); e.commitMove(chessFind(e, "g6f7")); CHECK(e.gameOver && strstr(e.statusMsg, "Stalemate") && gamesSave.chessWins == wins, "stalemate: %s", e.statusMsg);
  chessSet(e, "7k/8/8/8/8/8/6p1/5K2 w - -"); e.commitMove(chessFind(e, "f1g2")); CHECK(e.gameOver && strstr(e.statusMsg, "too few"), "two kings: %s", e.statusMsg);
  e.reset(); const char* dance[] = { "g1f3", "g8f6", "f3g1", "f6g8" };
  for (int i = 0; i < 8; ++i) { CHECK(!e.gameOver, "not a draw yet after %d half moves", i); e.commitMove(chessFind(e, dance[i % 4])); } CHECK(e.gameOver && strstr(e.statusMsg, "3 repeats"), "three times the same position: %s", e.statusMsg);
  // a very long game, then taking back: rooks walk about, a pawn move now and then keeps it going
  chessSet(e, "r6k/pppp4/8/8/8/8/4PPPP/K6R w - -"); std::vector<std::string> boards; std::string at((char*)e.board, 64);
  for (int i = 0; i < 300 && !e.gameOver; ++i) {
    boards.push_back(std::string((char*)e.board, 64)); Chess::Move all[96], pick; int n = e.generateLegal(all);
    for (int t = 0; t < 60; ++t) { pick = all[gameRandInt(n)]; if (e.board[pick.to] || pick.promo) continue; Chess::UndoRec u; e.makeMoveUnchecked(pick, u); bool fine = e.timesSeen() < 2 && !e.inCheck(e.side); Chess::Move next[96]; fine = fine && e.generateLegal(next) > 0; e.unmakeMove(u); if (fine) break; }
    e.commitMove(pick);
  }
  int played = (int)boards.size(); CHECK(played > 170, "the long game is long: %d (%s)", played, e.statusMsg);
  while (e.histLen > 1) { int before = e.histLen; e.undo(); played -= before - e.histLen; CHECK(boards[played] == std::string((char*)e.board, 64), "taking back to half move %d gives that board", played); if (failed > 20) break; }
  // it sees what it should
  auto finds = [&](const char* fen, const char* move, int level) { gamesSave.difficulty = level; chessSet(e, fen); Chess::Move m = e.findBestMove(); return m.from == e.parseSq(move) && m.to == e.parseSq(move + 2); };
  for (int level = 0; level < 4; ++level) CHECK(finds("r5k1/8/8/8/8/8/5PPP/6K1 b - -", "a8a1", level), "level %d mates in one", level);
  for (int level = 2; level < 4; ++level) CHECK(finds("3qk3/8/8/3Q4/8/8/8/4K3 b - -", "d8d5", level), "level %d takes a free queen", level);
  // whole games between the levels, from random openings; every one must end and the better level must be better
  double score[4] = {}; long half = 0; int unfinished = 0, games = 12;
  for (int pair = 0; pair < 4; ++pair) for (int g = 0; g < (pair == 3 ? 4 : games); ++g) {   // Expert thinks long: 9 of 12 when all were played
    gamesSave.difficulty = DIFF_EASY; e.reset(); for (int i = 0; i < 4; ++i) { Chess::Move all[96]; int n = e.generateLegal(all); e.commitMove(all[gameRandInt(n)]); }
    const int levels[4][2] = { { 1, 0 }, { 2, 1 }, { 2, 0 }, { 3, 2 } }; int strong = levels[pair][0], weak = levels[pair][1]; int strongSide = g & 1; int moves = 0;
    for (; moves < 400 && !e.gameOver; ++moves) { e.diff = (GameDifficulty)(e.side == strongSide ? strong : weak); Chess::Move m = e.findBestMove(); CHECK(m.valid(), "a move while the game goes on"); if (!m.valid()) break; e.commitMove(m); }
    half += moves; unfinished += !e.gameOver; score[pair] += strstr(e.statusMsg, "mate!") ? (e.side != strongSide) : 0.5;
  }
  printf("Chess: Medium beats Easy %.1f of %d, Hard beats Medium %.1f, Hard beats Easy %.1f, Expert beats Hard %.1f of 4; %ld half moves, %d unfinished\n", score[0], games, score[1], score[2], score[3], half, unfinished);
  CHECK(score[0] > games * 0.6 && score[1] > games * 0.55 && score[2] > games * 0.75 && score[3] >= 2, "each chess level plays better than the one below");
}

int main() {
  setvbuf(stdout, nullptr, _IONBF, 0);
  makePretendWorld(false); loadGamesSave(); gamesSave.soundOn = false; gameRngState = 12345;
  KeyPress held; held.any = held.space = true; uint32_t over = millis(); delay(800);
  CHECK(wantsAnotherGame(held, over, held.space), "a fresh press starts the next game");
  held.autoRepeat = true; CHECK(!wantsAnotherGame(held, over, held.space), "a key still held doesn't");
  held.autoRepeat = false; CHECK(!wantsAnotherGame(held, millis(), held.space), "nor a press in the same moment");
  checkPong(); checkBricks(); checkAsteroids(); checkRoulette(); checkCraps(); checkBlackjack(); checkHoldem(); checkChess();
  printf("%d passed, %d failed\n", passed, failed);
  fflush(stdout); _exit(failed ? 1 : 0);
}
