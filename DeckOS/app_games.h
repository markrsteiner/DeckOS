// =====================================================================
//  GAMES: unified podcast-style picker for all 8 single-player games
//  (Asteroids, Brick Breaker, Pong, Chess, Blackjack, Roulette, Craps,
//  Texas Hold'em) with shared 4-tier difficulty (Easy/Med/Hard/Expert)
//  and persistent bankroll & high scores.
// =====================================================================
#pragma once
#include "games_common.h"
#include "game_asteroids.h"
#include "game_brick_breaker.h"
#include "game_pong.h"
#include "game_chess.h"
#include "game_blackjack.h"
#include "game_roulette.h"
#include "game_craps.h"
#include "game_holdem.h"

inline void runGamesSettings() {
  loadGamesSave();
  static int sel = 0;
  for (;;) {
    int count = 4;
    clearScreen();
    drawStatusBar("GAMES SETTINGS");
    int topY = STATUS_BAR_HEIGHT + 8;
    int rowH = 22;
    const char* labels[4] = { "DIFFICULTY", "SOUND FX", "RESET BANKROLL", "RESET STATS" };
    for (int i = 0; i < count; ++i) {
      int y = topY + i * rowH;
      bool active = (i == sel);
      if (active) screenCanvas.fillRoundRect(4, y, SCREEN_WIDTH - 8, rowH - 3, 3, theme.bright);
      screenCanvas.setFont(FONT_BODY);
      screenCanvas.setTextDatum(middle_left);
      screenCanvas.setTextColor(active ? theme.selectText : theme.normal);
      screenCanvas.drawString(labels[i], 10, y + (rowH - 3) / 2);
      screenCanvas.setTextDatum(middle_right);
      if (i == 0) {
        screenCanvas.setTextColor(active ? theme.selectText : difficultyColor(currentDifficulty()));
        screenCanvas.drawString(difficultyFullName(currentDifficulty()), SCREEN_WIDTH - 12, y + (rowH - 3) / 2);
      } else if (i == 1) {
        drawTogglePill(SCREEN_WIDTH - 12, y + (rowH - 3) / 2, gamesSave.soundOn, active);
      } else if (i == 2) {
        screenCanvas.setTextColor(active ? theme.selectText : theme.good);
        screenCanvas.drawString("$" + String(gamesSave.bankroll), SCREEN_WIDTH - 12, y + (rowH - 3) / 2);
      } else {
        screenCanvas.setTextColor(active ? theme.selectText : theme.dim);
        screenCanvas.drawString("Clear", SCREEN_WIDTH - 12, y + (rowH - 3) / 2);
      }
    }
    drawHintBar(";. move  OK/,/ change  DEL back");
    presentFrame();
    M5Cardputer.update();
    KeyPress press = readNavigationKey();
    if (press.any) {
      if (press.back) { saveGamesState(); return; }
      if (press.up)   sel = (sel + count - 1) % count;
      if (press.down) sel = (sel + 1) % count;
      if (press.left || press.right || press.enter || press.space) {
        int dir = press.left ? -1 : 1;
        if (sel == 0) {
          gamesSave.difficulty = (uint8_t)((gamesSave.difficulty + DIFF_COUNT + dir) % DIFF_COUNT);
          saveGamesState();
        } else if (sel == 1) {
          gamesSave.soundOn = !gamesSave.soundOn;
          saveGamesState();
        } else if (sel == 2 && (press.enter || press.space)) {
          if (askYesNo("BANKROLL", "Reset casino bankroll to $1000?")) {
            gamesSave.bankroll = 1000;
            saveGamesState();
          }
        } else if (sel == 3 && (press.enter || press.space)) {
          if (askYesNo("STATS", "Reset all game high scores & W/L?")) {
            gamesSave.asteroidsBest = 0;
            gamesSave.brickBest = 0;
            gamesSave.pongWins = gamesSave.pongLosses = 0;
            gamesSave.chessWins = gamesSave.chessLosses = 0;
            gamesSave.holdemWins = 0;
            saveGamesState();
          }
        }
      }
    }
    waitForNextFrame();
  }
}

inline void runGamesApp() {
  loadGamesSave();
  static int selectedIndex = 0;
  static const char* const gameNames[8] = {
    "Asteroids",
    "Brick Breaker",
    "Pong",
    "Chess",
    "Blackjack",
    "Roulette",
    "Craps",
    "Texas Hold'em"
  };

  for (;;) {
    bool cycledDiff = false;
    bool openSettings = false;
    uint32_t toastUntil = 0;
    (void)toastUntil;

    int chosen = runScrollingList("GAMES", 8, selectedIndex,
      "OK play  D diff  DEL back",
      [&](int index, int rowY, int rowHeight, bool selected) {
        char tag[24];
        uint16_t tagColor = theme.info;
        switch (index) {
          case 0:
            if (gamesSave.asteroidsBest > 0) { snprintf(tag, sizeof(tag), "HI %lu", (unsigned long)gamesSave.asteroidsBest); tagColor = theme.accent; }
            else { strcpy(tag, "ARCADE"); tagColor = theme.info; }
            break;
          case 1:
            if (gamesSave.brickBest > 0) { snprintf(tag, sizeof(tag), "HI %lu", (unsigned long)gamesSave.brickBest); tagColor = theme.accent; }
            else { strcpy(tag, "ARCADE"); tagColor = theme.info; }
            break;
          case 2:
            if (gamesSave.pongWins || gamesSave.pongLosses) { snprintf(tag, sizeof(tag), "W%u-L%u", gamesSave.pongWins, gamesSave.pongLosses); tagColor = theme.bright; }
            else { strcpy(tag, "ARCADE"); tagColor = theme.info; }
            break;
          case 3:
            if (gamesSave.chessWins || gamesSave.chessLosses) { snprintf(tag, sizeof(tag), "W%u-L%u", gamesSave.chessWins, gamesSave.chessLosses); tagColor = theme.bright; }
            else { strcpy(tag, "BOARD"); tagColor = theme.accent; }
            break;
          case 4:
          case 5:
          case 6:
            snprintf(tag, sizeof(tag), "$%ld", (long)gamesSave.bankroll);
            tagColor = theme.good;
            break;
          case 7:
            snprintf(tag, sizeof(tag), "$%ld", (long)gamesSave.bankroll);
            tagColor = theme.good;
            break;
          default: tag[0] = 0; break;
        }
        // Append short difficulty marker on the top row right edge via drawListRow tag
        drawListRow(rowY, rowHeight, selected, gameNames[index], tag, theme.normal, tagColor, 58);
      },
      [&](KeyPress& press, int&, int& result) -> bool {
        char k = press.typedCharacter;
        if (k == 'd' || k == 'D') {
          gamesSave.difficulty = (uint8_t)((gamesSave.difficulty + 1) % DIFF_COUNT);
          saveGamesState();
          cycledDiff = true;
          result = -3;
          return true;
        }
        if (k == '\\') {
          openSettings = true;
          result = -3;
          return true;
        }
        return false;
      }, nullptr, true);

    if (cycledDiff) {
      // Brief toast confirming the new difficulty tier
      uint32_t until = millis() + 900;
      char msg[32];
      snprintf(msg, sizeof(msg), "Difficulty: %s", difficultyFullName(currentDifficulty()));
      while (millis() < until) {
        M5Cardputer.update();
        drawToast(msg);
        presentFrame();
        waitForNextFrame();
      }
      continue;
    }
    if (openSettings) { runGamesSettings(); continue; }
    if (chosen < 0) return;

    switch (chosen) {
      case 0: runAsteroidsGame(); break;
      case 1: runBrickBreakerGame(); break;
      case 2: runPongGame(); break;
      case 3: runChessGame(); break;
      case 4: runBlackjackGame(); break;
      case 5: runRouletteGame(); break;
      case 6: runCrapsGame(); break;
      case 7: runHoldemGame(); break;
    }
    releaseGameSpeaker();
  }
}
