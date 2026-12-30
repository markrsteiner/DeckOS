// =====================================================================
//  SCORES ordering : by default the board is sorted A-Z by HOME team; Scores' settings can make START
//  TIME or LEAGUE the default, and S switches for this visit only. Start time: games on now first, then upcoming by their
//  start time, then finished ones; games at the same time go A-Z by home team (so do games in one league).
//  plaintextsports lists the away team first for US leagues ("BAL / PIT" = Baltimore at Pittsburgh) and the home team
//  first for European soccer and the World Cup ("ARS / MUN" = Arsenal at home). Pure C++ for the PC tests.
// =====================================================================
#pragma once
#include <stdint.h>
#include <string.h>
#include <ctype.h>
#include <stdlib.h>

enum ScoreSortOrder : uint8_t { SCORE_SORT_HOME_TEAM = 0, SCORE_SORT_START_TIME, SCORE_SORT_LEAGUE, SCORE_SORT_COUNT };
static const char* const scoreSortNames[SCORE_SORT_COUNT] = { "Home A-Z", "Start time", "League" };
static const char* const scoreSortShortNames[SCORE_SORT_COUNT] = { "A-Z", "Time", "League" };

// Which of the two team lines is the home team: 1 (the second) for US leagues, 0 for soccer leagues listed home first.
inline int scoreHomeTeamIndex(const char* leagueId) {
  static const char* const homeFirst[] = { "premier-league", "champions-league", "europa-league", "world-cup" };
  for (const char* id : homeFirst) if (leagueId && !strcmp(leagueId, id)) return 0;
  return 1;
}

// The team name to sort by: college rankings ("16 UCONN") and MLS seeds ("1 VAN") dropped.
inline const char* scoreSortableTeam(const char* team) {
  if (!team) return "";
  const char* cursor = team;
  while (isdigit((unsigned char)*cursor)) ++cursor;
  if (cursor != team && *cursor == ' ') { while (*cursor == ' ') ++cursor; return cursor; }
  return team;
}

inline int compareTeamNames(const char* first, const char* second) {
  for (;; ++first, ++second) {
    int a = toupper((unsigned char)*first), b = toupper((unsigned char)*second);
    if (a != b || !a) return a - b;
  }
}

// "1:00 PM ET" / "10:30 AM" -> minutes after midnight; -1 when the status isn't a start time.
inline int scoreStartMinutes(const char* status) {
  if (!status) return -1;
  int hour = 0, minute = 0;
  const char* cursor = status;
  if (!isdigit((unsigned char)*cursor)) return -1;
  while (isdigit((unsigned char)*cursor)) hour = hour * 10 + (*cursor++ - '0');
  if (*cursor != ':') return -1;
  ++cursor;
  if (!isdigit((unsigned char)cursor[0]) || !isdigit((unsigned char)cursor[1])) return -1;
  minute = (cursor[0] - '0') * 10 + (cursor[1] - '0');
  cursor += 2;
  while (*cursor == ' ') ++cursor;
  bool pm = (cursor[0] == 'P' || cursor[0] == 'p') && (cursor[1] == 'M' || cursor[1] == 'm');
  bool am = (cursor[0] == 'A' || cursor[0] == 'a') && (cursor[1] == 'M' || cursor[1] == 'm');
  if (!pm && !am) return -1;
  if (hour < 1 || hour > 12 || minute > 59) return -1;
  if (hour == 12) hour = 0;
  return (hour + (pm ? 12 : 0)) * 60 + minute;
}

enum ScoreGameState : uint8_t { GAME_LIVE = 0, GAME_UPCOMING = 1, GAME_FINISHED = 2 };
inline ScoreGameState scoreGameState(const char* status, bool hasScore) {
  if (status && (strstr(status, "Final") || strstr(status, "FT") || strstr(status, "Postponed") || strstr(status, "Canceled"))) return GAME_FINISHED;
  if (scoreStartMinutes(status) >= 0) return GAME_UPCOMING;
  return hasScore ? GAME_LIVE : GAME_UPCOMING;
}

// What the comparison needs from a game.
struct ScoreSortFields {
  const char* homeTeam;
  const char* status;
  bool hasScore;
  int leagueIndex;
};

// true when `first` goes above `second`.
inline bool scoreGameGoesFirst(const ScoreSortFields& first, const ScoreSortFields& second, ScoreSortOrder order) {
  if (order == SCORE_SORT_START_TIME) {
    ScoreGameState firstState = scoreGameState(first.status, first.hasScore), secondState = scoreGameState(second.status, second.hasScore);
    if (firstState != secondState) return firstState < secondState;
    if (firstState == GAME_UPCOMING) {
      int firstStart = scoreStartMinutes(first.status), secondStart = scoreStartMinutes(second.status);
      if (firstStart < 0) firstStart = 24 * 60;   // "TBD" and the like go after the timed games
      if (secondStart < 0) secondStart = 24 * 60;
      if (firstStart != secondStart) return firstStart < secondStart;
    }
  } else if (order == SCORE_SORT_LEAGUE) {
    if (first.leagueIndex != second.leagueIndex) return first.leagueIndex < second.leagueIndex;
  }
  int byTeam = compareTeamNames(scoreSortableTeam(first.homeTeam), scoreSortableTeam(second.homeTeam));
  if (byTeam != 0) return byTeam < 0;
  return first.leagueIndex < second.leagueIndex;
}
