// REQUIRES: scores_sort.h
// SCORES ordering: home team A-Z by default, start time with live first and A-Z ties, league then A-Z, and which line is home.
#include "test_support.h"
#include <stdint.h>
#include "scores_sort.h"
#include <algorithm>
#include <string>
#include <vector>

struct Game { std::string away, home, status; bool hasScore; int league; };

static std::string order(std::vector<Game> games, ScoreSortOrder sortOrder) {
  std::stable_sort(games.begin(), games.end(), [&](const Game& a, const Game& b) {
    ScoreSortFields first{ a.home.c_str(), a.status.c_str(), a.hasScore, a.league }, second{ b.home.c_str(), b.status.c_str(), b.hasScore, b.league };
    return scoreGameGoesFirst(first, second, sortOrder);
  });
  std::string text;
  for (const Game& game : games) text += (text.empty() ? "" : " ") + game.home;
  return text;
}

int main() {
  CHECK_EQUAL_INT(scoreHomeTeamIndex("nfl"), 1, "NFL: the second line is home (BAL / PIT = at Pittsburgh)");
  CHECK_EQUAL_INT(scoreHomeTeamIndex("ncaa-mb"), 1, "college basketball: second line");
  CHECK_EQUAL_INT(scoreHomeTeamIndex("mls"), 1, "MLS lists like the US leagues");
  CHECK_EQUAL_INT(scoreHomeTeamIndex("premier-league"), 0, "EPL: first line is home (ARS / MUN)");
  CHECK_EQUAL_INT(scoreHomeTeamIndex("world-cup"), 0, "World Cup: first line");

  CHECK_EQUAL_TEXT(scoreSortableTeam("16 UCONN"), "UCONN", "college ranking dropped");
  CHECK_EQUAL_TEXT(scoreSortableTeam("1 VAN"), "VAN", "MLS seed dropped");
  CHECK_EQUAL_TEXT(scoreSortableTeam("76ERS"), "76ERS", "a name that starts with digits stays");
  CHECK_EQUAL_TEXT(scoreSortableTeam("PIT"), "PIT", "plain name");

  CHECK_EQUAL_INT(scoreStartMinutes("1:00 PM ET"), 13 * 60, "1 PM");
  CHECK_EQUAL_INT(scoreStartMinutes("10:00 PM ET"), 22 * 60, "10 PM");
  CHECK_EQUAL_INT(scoreStartMinutes("12:30 PM ET"), 12 * 60 + 30, "12:30 PM is after noon");
  CHECK_EQUAL_INT(scoreStartMinutes("12:05 AM ET"), 5, "12:05 AM is just after midnight");
  CHECK_EQUAL_INT(scoreStartMinutes("Final"), -1, "Final isn't a time");
  CHECK_EQUAL_INT(scoreStartMinutes("17'"), -1, "a soccer minute isn't a start time");
  CHECK_EQUAL_INT(scoreStartMinutes("Q3 5:12"), -1, "a game clock isn't a start time");
  CHECK_EQUAL_INT(scoreGameState("Half", true), GAME_LIVE, "Half with a score is live");
  CHECK_EQUAL_INT(scoreGameState("FT", true), GAME_FINISHED, "FT is finished");
  CHECK_EQUAL_INT(scoreGameState("Final/OT", true), GAME_FINISHED, "Final/OT is finished");
  CHECK_EQUAL_INT(scoreGameState("7:00 PM ET", false), GAME_UPCOMING, "a start time is upcoming");

  std::vector<Game> games = {
    { "NYJ", "ARI", "4:05 PM ET", false, 0 }, { "BAL", "PIT", "1:00 PM ET", false, 0 }, { "MIA", "GB", "1:00 PM ET", false, 0 },
    { "CIN", "CAR", "1:00 PM ET", false, 0 }, { "OTT", "CHI", "Final", true, 2 }, { "GRAMB", "13 MINN", "Half", true, 11 },
    { "DET", "BOS", "8:00 PM ET", false, 1 }, { "PHI", "BOS", "1:00 PM ET", false, 2 },
  };
  CHECK_EQUAL_TEXT(order(games, SCORE_SORT_HOME_TEAM).c_str(), "ARI BOS BOS CAR CHI GB 13 MINN PIT",
                   "home team A-Z (the ranking ignored; the two BOS games by league: NBA before NHL)");
  CHECK_EQUAL_TEXT(order(games, SCORE_SORT_START_TIME).c_str(), "13 MINN BOS CAR GB PIT ARI BOS CHI",
                   "start time: live first, then 1 PM games A-Z, 4:05, 8 PM, then finished");
  CHECK_EQUAL_TEXT(order(games, SCORE_SORT_LEAGUE).c_str(), "ARI CAR GB PIT BOS BOS CHI 13 MINN",
                   "league order, A-Z inside each league");
  return finishTests("test_scores_sort");
}
