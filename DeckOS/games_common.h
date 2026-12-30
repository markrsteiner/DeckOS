// =====================================================================
//  GAMES shared framework: save data, 4-tier difficulty, real-time input,
//  retro sound FX, crisp playing cards, dice faces, and UI badges.
//  All game states are heap-allocated while running (0 big static RAM).
// =====================================================================
#pragma once
#include "core.h"
#include "audio_output.h"
#include <memory>

enum GameDifficulty : uint8_t {
  DIFF_EASY = 0,
  DIFF_MEDIUM = 1,
  DIFF_HARD = 2,
  DIFF_EXPERT = 3,
  DIFF_COUNT = 4
};

inline const char* difficultyShortName(GameDifficulty d) {
  switch (d) {
    case DIFF_EASY:   return "EASY";
    case DIFF_MEDIUM: return "MED";
    case DIFF_HARD:   return "HARD";
    case DIFF_EXPERT: return "EXPERT";
    default:          return "MED";
  }
}

inline const char* difficultyFullName(GameDifficulty d) {
  switch (d) {
    case DIFF_EASY:   return "Easy";
    case DIFF_MEDIUM: return "Medium";
    case DIFF_HARD:   return "Hard";
    case DIFF_EXPERT: return "Expert";
    default:          return "Medium";
  }
}

inline uint16_t difficultyColor(GameDifficulty d) {
  switch (d) {
    case DIFF_EASY:   return theme.good;
    case DIFF_MEDIUM: return theme.info;
    case DIFF_HARD:   return theme.accent;
    case DIFF_EXPERT: return theme.alert;
    default:          return theme.info;
  }
}

struct GamesSave {
  uint8_t difficulty = DIFF_MEDIUM;
  bool soundOn = true;
  int32_t bankroll = 1000;
  uint32_t asteroidsBest = 0;
  uint32_t brickBest = 0;
  uint16_t pongWins = 0;
  uint16_t pongLosses = 0;
  uint16_t chessWins = 0;
  uint16_t chessLosses = 0;
  uint16_t holdemWins = 0;
};

static GamesSave gamesSave;
static bool gamesSaveLoaded = false;

inline GameDifficulty currentDifficulty() {
  return gamesSave.difficulty < DIFF_COUNT ? (GameDifficulty)gamesSave.difficulty : DIFF_MEDIUM;
}

inline void loadGamesSave() {
  if (gamesSaveLoaded) return;
  gamesSaveLoaded = true;
  Preferences store;
  if (store.begin("dg_games", true)) {
    gamesSave.difficulty = min<uint8_t>(DIFF_EXPERT, store.getUChar("diff", DIFF_MEDIUM));
    gamesSave.soundOn = store.getBool("sfx", true);
    gamesSave.bankroll = store.getInt("bank", 1000);
    gamesSave.asteroidsBest = store.getUInt("astHi", 0);
    gamesSave.brickBest = store.getUInt("brkHi", 0);
    gamesSave.pongWins = store.getUShort("pgW", 0);
    gamesSave.pongLosses = store.getUShort("pgL", 0);
    gamesSave.chessWins = store.getUShort("chW", 0);
    gamesSave.chessLosses = store.getUShort("chL", 0);
    gamesSave.holdemWins = store.getUShort("heW", 0);
    store.end();
  }
  if (gamesSave.bankroll < 0 || gamesSave.bankroll > 10000000) gamesSave.bankroll = 1000;
}

inline void saveGamesState() {
  Preferences store;
  if (!store.begin("dg_games", false)) return;
  store.putUChar("diff", gamesSave.difficulty);
  store.putBool("sfx", gamesSave.soundOn);
  store.putInt("bank", gamesSave.bankroll);
  store.putUInt("astHi", gamesSave.asteroidsBest);
  store.putUInt("brkHi", gamesSave.brickBest);
  store.putUShort("pgW", gamesSave.pongWins);
  store.putUShort("pgL", gamesSave.pongLosses);
  store.putUShort("chW", gamesSave.chessWins);
  store.putUShort("chL", gamesSave.chessLosses);
  store.putUShort("heW", gamesSave.holdemWins);
  store.end();
}

// Fast xorshift32 PRNG seeded from hardware entropy.
static uint32_t gameRngState = 0;
inline void seedGameRng() {
  if (!gameRngState) gameRngState = esp_random() ^ (micros() * 2654435761u) ^ 0x9E3779B9u;
  if (!gameRngState) gameRngState = 0xA5A5F00Du;
}
inline uint32_t gameRand() {
  seedGameRng();
  uint32_t x = gameRngState;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  gameRngState = x;
  return x;
}
inline int gameRandInt(int bound) {
  return bound > 0 ? (int)(gameRand() % (uint32_t)bound) : 0;
}
inline float gameRandFloat(float lo, float hi) {
  return lo + (float)(gameRand() & 0xFFFFu) * (hi - lo) / 65535.0f;
}

// Real-time held-key state for smooth arcade games (bypasses 420ms repeat delay).
struct ArcadeInput {
  bool left = false, right = false, up = false, down = false, fire = false;
};
inline ArcadeInput readArcadeHeldKeys() {
  ArcadeInput in;
  if (!M5Cardputer.Keyboard.isPressed()) return in;
  Keyboard_Class::KeysState st = M5Cardputer.Keyboard.keysState();
  if (st.enter) in.fire = true;
  for (char c : st.word) {
    char lc = (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c;
    if (lc == ',' || lc == 'a') in.left = true;
    else if (lc == '/' || lc == 'd') in.right = true;
    else if (lc == ';' || lc == 'w') in.up = true;
    else if (lc == '.' || lc == 's') in.down = true;
    else if (lc == ' ') in.fire = true;
  }
  return in;
}

// Short retro sound effects — silent when sound FX disabled, muted, or audio playing.
inline bool gameSpeakerReady = false;
inline void gameBeep(uint16_t freq, uint16_t ms) {
  if (!gamesSave.soundOn || serialTestMute || audioIsPlaying() || screenDimmed) return;
  if (!M5Cardputer.Speaker.isRunning()) {
    if (!M5Cardputer.Speaker.begin()) return;
    gameSpeakerReady = true;
  }
  uint8_t vol = (uint8_t)max(16, (int)speakerVolume / 2);
  M5Cardputer.Speaker.setVolume(vol);
  M5Cardputer.Speaker.tone(freq, ms);
}
inline void releaseGameSpeaker() {
  if (gameSpeakerReady && !audioIsPlaying()) {
    M5Cardputer.Speaker.stop();
    M5Cardputer.Speaker.end();
    gameSpeakerReady = false;
  }
}

// Smooth frame pacing while servicing background alarms/timers.
inline uint32_t gameFrameStartMs = 0;
inline void waitGameFrame(uint32_t targetMs = 25) {
  uint32_t now = millis();
  uint32_t elapsed = now - gameFrameStartMs;
  if (elapsed < targetMs) delay(targetMs - elapsed);
  gameFrameStartMs = millis();
  serviceBackgroundTasks();
}

// Compact rounded difficulty pill badge, right-aligned at rightX, top at topY.
inline void drawDifficultyPill(int rightX, int topY, GameDifficulty d) {
  const char* label = difficultyShortName(d);
  screenCanvas.setFont(FONT_SMALL);
  int w = (int)screenCanvas.textWidth(label) + 8;
  int h = 11;
  int x = rightX - w;
  uint16_t c = difficultyColor(d);
  screenCanvas.fillRoundRect(x, topY, w, h, 3, theme.dark);
  screenCanvas.drawRoundRect(x, topY, w, h, 3, c);
  uint8_t prevDatum = screenCanvas.getTextDatum();
  screenCanvas.setTextDatum(middle_center);
  screenCanvas.setTextColor(c);
  screenCanvas.drawString(label, x + w / 2, topY + h / 2 + 1);
  screenCanvas.setTextDatum((textdatum_t)prevDatum);
}

// Offer a clean $1000 rebuy if casino bankroll falls below minBet.
inline bool ensureCasinoBankroll(const char* title, int minBet) {
  if (gamesSave.bankroll >= minBet) return true;
  if (askYesNo(title, "Bankroll $" + String(gamesSave.bankroll) + ". Rebuy $1000?", false)) {
    gamesSave.bankroll = 1000;
    saveGamesState();
    return true;
  }
  return false;
}

// ---------------------------------------------------------------- playing cards
// rank: 2..14 (11=J, 12=Q, 13=K, 14=A), suit: 0=Spades, 1=Hearts, 2=Diamonds, 3=Clubs
struct PlayingCard {
  uint8_t rank = 0;
  uint8_t suit = 0;
  bool valid() const { return rank >= 2 && rank <= 14 && suit < 4; }
  bool isRed() const { return suit == 1 || suit == 2; }
};

inline const char* cardRankLabel(uint8_t rank) {
  static const char* const labels[15] = {
    "", "", "2", "3", "4", "5", "6", "7", "8", "9", "10", "J", "Q", "K", "A"
  };
  return rank < 15 ? labels[rank] : "?";
}

// Crisp hand-drawn pixel suit pip centered at (cx, cy). Works cleanly down to 7x7.
inline void drawSuitPip(int cx, int cy, uint8_t suit, uint16_t color, bool large = false) {
  if (!large) {
    switch (suit) {
      case 0: // Spade
        screenCanvas.fillTriangle(cx, cy - 3, cx - 3, cy + 1, cx + 3, cy + 1, color);
        screenCanvas.fillCircle(cx - 1, cy + 1, 1, color);
        screenCanvas.fillCircle(cx + 1, cy + 1, 1, color);
        screenCanvas.fillRect(cx, cy + 2, 1, 2, color);
        break;
      case 1: // Heart
        screenCanvas.fillCircle(cx - 1, cy - 1, 1, color);
        screenCanvas.fillCircle(cx + 1, cy - 1, 1, color);
        screenCanvas.fillTriangle(cx - 3, cy, cx + 3, cy, cx, cy + 3, color);
        break;
      case 2: // Diamond
        screenCanvas.fillTriangle(cx, cy - 3, cx - 3, cy, cx + 3, cy, color);
        screenCanvas.fillTriangle(cx, cy + 3, cx - 3, cy, cx + 3, cy, color);
        break;
      case 3: // Club
        screenCanvas.fillCircle(cx, cy - 2, 1, color);
        screenCanvas.fillCircle(cx - 2, cy + 1, 1, color);
        screenCanvas.fillCircle(cx + 2, cy + 1, 1, color);
        screenCanvas.fillRect(cx - 1, cy, 3, 1, color);
        screenCanvas.fillRect(cx, cy + 1, 1, 3, color);
        break;
    }
    return;
  }
  switch (suit) {
    case 0: // Spade (large)
      screenCanvas.fillTriangle(cx, cy - 5, cx - 5, cy + 1, cx + 5, cy + 1, color);
      screenCanvas.fillCircle(cx - 2, cy + 1, 2, color);
      screenCanvas.fillCircle(cx + 2, cy + 1, 2, color);
      screenCanvas.fillRect(cx - 1, cy + 2, 3, 3, color);
      break;
    case 1: // Heart (large)
      screenCanvas.fillCircle(cx - 2, cy - 2, 2, color);
      screenCanvas.fillCircle(cx + 2, cy - 2, 2, color);
      screenCanvas.fillTriangle(cx - 5, cy - 1, cx + 5, cy - 1, cx, cy + 5, color);
      break;
    case 2: // Diamond (large)
      screenCanvas.fillTriangle(cx, cy - 5, cx - 4, cy, cx + 4, cy, color);
      screenCanvas.fillTriangle(cx, cy + 5, cx - 4, cy, cx + 4, cy, color);
      break;
    case 3: // Club (large)
      screenCanvas.fillCircle(cx, cy - 3, 2, color);
      screenCanvas.fillCircle(cx - 3, cy + 1, 2, color);
      screenCanvas.fillCircle(cx + 3, cy + 1, 2, color);
      screenCanvas.fillRect(cx - 1, cy - 1, 3, 6, color);
      break;
  }
}

inline void drawPlayingCard(int x, int y, int w, int h, PlayingCard c, bool faceUp = true, bool highlight = false) {
  if (!faceUp || !c.valid()) {
    screenCanvas.fillRoundRect(x, y, w, h, 3, theme.dark);
    screenCanvas.drawRoundRect(x, y, w, h, 3, highlight ? theme.accent : theme.bright);
    // crisp diagonal hatch pattern
    for (int d = 4; d < w + h - 4; d += 5) {
      int x0 = x + max(2, d - (h - 3));
      int y0 = y + min(h - 3, d);
      int x1 = x + min(w - 3, d);
      int y1 = y + max(2, d - (w - 3));
      if (x0 <= x1 && y1 <= y0) screenCanvas.drawLine(x0, y0, x1, y1, theme.dim);
    }
    return;
  }
  screenCanvas.fillRoundRect(x, y, w, h, 3, SLOT_PAPER);
  screenCanvas.drawRoundRect(x, y, w, h, 3, highlight ? theme.accent : theme.dim);
  uint16_t ink = c.isRed() ? theme.alert : SLOT_BLACK;
  const bool roomy = w >= 25 && h >= 34;
  screenCanvas.setFont(roomy ? FONT_BODY : FONT_SMALL);
  screenCanvas.setTextDatum(top_left);
  screenCanvas.setTextColor(ink);
  screenCanvas.drawString(cardRankLabel(c.rank), x + 3, y + 2);
  if (h >= 30 && w >= 22) {
    drawSuitPip(x + w / 2, y + h / 2 + (roomy ? 7 : 4), c.suit, ink, roomy);
  } else {
    drawSuitPip(x + w / 2, y + h - 6, c.suit, ink, false);
  }
}

// Fisher-Yates deck builder/shuffler for standard 52-card decks.
inline void fillAndShuffleDeck(PlayingCard* deck, int numDecks) {
  int idx = 0;
  for (int d = 0; d < numDecks; ++d)
    for (uint8_t s = 0; s < 4; ++s)
      for (uint8_t r = 2; r <= 14; ++r)
        deck[idx++] = { r, s };
  for (int i = idx - 1; i > 0; --i) {
    int j = gameRandInt(i + 1);
    PlayingCard tmp = deck[i];
    deck[i] = deck[j];
    deck[j] = tmp;
  }
}

// ---------------------------------------------------------------- dice
inline void drawDieFace(int x, int y, int size, int value, bool rolling = false) {
  screenCanvas.fillRoundRect(x, y, size, size, 4, SLOT_PAPER);
  screenCanvas.drawRoundRect(x, y, size, size, 4, rolling ? theme.accent : theme.dim);
  int pipR = max(1, size / 11);
  int cx = x + size / 2;
  int cy = y + size / 2;
  int off = size / 4;
  auto pip = [&](int px, int py) { screenCanvas.fillCircle(px, py, pipR, SLOT_BLACK); };
  if (value == 1 || value == 3 || value == 5) pip(cx, cy);
  if (value >= 2) { pip(cx - off, cy - off); pip(cx + off, cy + off); }
  if (value >= 4) { pip(cx + off, cy - off); pip(cx - off, cy + off); }
  if (value == 6) { pip(cx - off, cy); pip(cx + off, cy); }
}

void waitForAnyKey();   // app_recorder.h

// A game's memory, or a word about it when the radio and friends have taken it all (a plain new would restart the device).
template <class Game> std::unique_ptr<Game> newGame(const char* title) {
  std::unique_ptr<Game> game(new (std::nothrow) Game());
  if (!game) {
    clearScreen(); drawStatusBar(title);
    drawMessagePanel("NOT ENOUGH MEMORY", "Stop the radio or podcast", "Any key goes back", true);
    presentFrame(); waitForAnyKey();
  }
  return game;
}

// The fire key is often still down when the last life goes: only a fresh press, a moment later, starts the next game.
inline bool wantsAnotherGame(const KeyPress& key, uint32_t gameOverAtMs, bool chosenKey) {
  return chosenKey && !key.autoRepeat && millis() - gameOverAtMs > 700;
}

// Small centered banner card used for end-of-game / round callouts.
inline void drawGameBanner(const char* title, const char* subtitle, uint16_t accent) {
  screenCanvas.setFont(FONT_SMALL);
  int w = min(SCREEN_WIDTH - 6, max(176, (int)screenCanvas.textWidth(subtitle) + 16)), h = 44;
  int x = (SCREEN_WIDTH - w) / 2, y = (SCREEN_HEIGHT - h) / 2 + 4;
  screenCanvas.fillRoundRect(x + 2, y + 2, w, h, 4, SLOT_BLACK);
  screenCanvas.fillRoundRect(x, y, w, h, 4, theme.background);
  screenCanvas.drawRoundRect(x, y, w, h, 4, accent);
  screenCanvas.setFont(FONT_BODY);
  screenCanvas.setTextDatum(middle_center);
  screenCanvas.setTextColor(accent);
  screenCanvas.drawString(title, x + w / 2, y + 16);
  screenCanvas.setFont(FONT_SMALL);
  screenCanvas.setTextColor(theme.normal);
  screenCanvas.drawString(subtitle, x + w / 2, y + 32);
}
