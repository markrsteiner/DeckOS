#pragma once
#include "app_briefings.h"
#include "scores_sort.h"

// The publisher serves the same compact scoreboard as public HTML for every sport.
struct ScoreLeague { const char* id; const char* label; };
static constexpr ScoreLeague scoreLeagues[] = {
  {"nfl","NFL"}, {"nba","NBA"}, {"nhl","NHL"}, {"mlb","MLB"}, {"wnba","WNBA"},
  {"mls","MLS"}, {"premier-league","EPL"}, {"champions-league","UCL"}, {"europa-league","UEL"},
  {"world-cup","World Cup"}, {"ncaaf","NCAAF"}, {"ncaa-mb","MBB 25"}, {"ncaa-wb","WBB 25"},
};
static constexpr int scoreLeagueCount = sizeof(scoreLeagues) / sizeof(scoreLeagues[0]);
// For the small tag beside each game.
inline const char* scoreLeagueShortLabel(int league) {
  const char* label = scoreLeagues[league].label;
  return !strcmp(label, "MBB 25") ? "MBB" : !strcmp(label, "WBB 25") ? "WBB" : !strcmp(label, "World Cup") ? "CUP" : label;
}

struct ScoreGame {
  char team[2][16]{}, score[2][6]{}, status[28]{};
  uint8_t league = 0;
};

struct ScoreBoard {
  std::vector<ScoreGame> games;
  String date;
  bool ready = false, failed = false, capped = false;
  uint32_t checked = 0;
  uint32_t updatedEpoch = 0;   // wall-clock time of the last successful fetch (kept in the cache file)
};

// A game is live when it has a score and isn't over yet (90 s refresh while any game is live).
bool scoreBoardHasLiveGames(const ScoreBoard& board) {
  for (const ScoreGame& game : board.games)
    if (game.score[0][0] && !strstr(game.status, "Final") && !strstr(game.status, "FT")) return true;
  return false;
}

// Resolve calendar days through local noon so DST and year changes are handled by the clock.
String scoreDate(struct tm today, int offset) {
  today.tm_hour = 12; today.tm_min = today.tm_sec = 0;
  today.tm_mday += offset; today.tm_isdst = -1;
  if (mktime(&today) < 0) return "";
  char value[12];
  strftime(value, sizeof(value), "%Y-%m-%d", &today);
  return value;
}

class ScorePage {
public:
  ScorePage(ScoreBoard& output, const String& tomorrow)
      : board(output), nextLink(String("/all/") + tomorrow + "/") {}

  bool valid() const { return correctDay && sawLeague && bodyEnd; }
  bool redirectsHome = false;
  void feed(char c) {
    markup.feed(c, [&](char value) {
      if (card && box.length() < 440) box += value;
    }, [&](const String& tag) {
      if (tag == "/body") bodyEnd = true;
      if (!correctDay && tag.startsWith("a ") && feedAttribute(tag, "href") == nextLink) correctDay = true;
      if (tag.startsWith("meta ") && tag.indexOf("URL=/") >= 0) redirectsHome = true;
      if (tag.startsWith("div class=\"text-center font-bold\"")) {
        String id = feedAttribute(tag, "id");
        league = -1;
        for (int i = 0; i < scoreLeagueCount; ++i) if (id == scoreLeagues[i].id) { league = i; sawLeague = true; break; }
      } else if (league >= 0 && tag.startsWith("a class=\"text-fg no-underline\"")) {
        card = true;
        box = "";
      } else if (card && tag == "/a") {
        save();
        card = false;
      }
    });
  }

private:
  ScoreBoard& board;
  String nextLink, box;
  FeedMarkup markup;
  int league = -1;
  bool card = false, correctDay = false, sawLeague = false, bodyEnd = false;

  static void teamLine(String row, char (&team)[16], char (&score)[6]) {
    // Team records on pregame cards contain dashes. Scores are plain integers, including zero.
    int space = row.lastIndexOf(' ');
    if (space >= 0) {
      String last = row.substring(space + 1);
      bool numeric = last.length() > 0, record = last.indexOf('-') > 0;
      for (char c : last) {
        if (!isdigit((unsigned char)c)) numeric = false;
        if (!isdigit((unsigned char)c) && c != '-') record = false;
      }
      if (numeric || record) {
        if (numeric) last.toCharArray(score, sizeof(score));
        row.remove(space); row.trim();
      }
    }
    row.toCharArray(team, sizeof(team));
  }

  void save() {
    ScoreGame game;
    game.league = league;
    int cursor = 0;
    for (int row = 0; row < 3; ++row) {
      int left = box.indexOf('|', cursor);
      if (left < 0) return;
      int right = box.indexOf('|', left + 1);
      if (right < 0) return;
      cursor = right + 1;
      String line = feedCleanText(box.substring(left + 1, right));
      if (row == 0) line.toCharArray(game.status, sizeof(game.status));
      else teamLine(line, game.team[row - 1], game.score[row - 1]);
    }
    if (!game.team[0][0] || !game.team[1][0]) return;
    if (board.games.size() >= 256) board.capped = true;
    else board.games.push_back(game);
  }
};

struct ScoreRequest {
  ScoreBoard result;
  String nextDate;
  int day = 0;
  std::atomic<bool> cancelled{false}, done{false};
};

void readScorePage(ScoreRequest& job) {
  const String home = "https://plaintextsports.com/";
  String dated = home + "all/" + job.result.date + "/";
  for (int attempt = 0; attempt < 2 && !job.cancelled.load(); ++attempt) {
    bool useHome = (job.day == 0) == (attempt == 0);
    WebFetch fetch;
    if (!fetch.openPublicFeed(useHome ? home : dated, job.cancelled)) continue;
    job.result.games.clear();
    job.result.capped = false;
    ScorePage page(job.result, job.nextDate);
    uint32_t bytes = 0;
    streamPublicPage(fetch, job.cancelled, 320 * 1024, [&](char c) { page.feed(c); return !page.valid(); }, bytes);
    if (page.valid()) { job.result.ready = true; break; }
    if (!useHome && !page.redirectsHome) break;
  }
}

void fetchScoreBoard(void* context) {
  ScoreRequest& job = *static_cast<ScoreRequest*>(context);
  readScorePage(job);
  logf(LEVEL_INFO, "SCORES", "%s %s games=%u stack_free=%u", job.result.date.c_str(),
       job.result.ready ? "ready" : "unavailable", (unsigned)job.result.games.size(),
       (unsigned)uxTaskGetStackHighWaterMark(nullptr));
  job.done.store(true, std::memory_order_release);
  vTaskDelete(nullptr);
}

// Cache-first: show the last scores at once and refresh behind them. Each downloaded day is kept on the
// SD card as /deckos/scores/<date>.bin (a header, then the games as fixed-size records, about 75 bytes a game), only for
// today and yesterday. Nothing stays in RAM after the app closes.
static const char* SCORES_CACHE_FOLDER = "/deckos/scores";
static const uint32_t SCORES_CACHE_MAGIC = 0x53434F52;   // "SCOR"
static const uint16_t SCORES_CACHE_VERSION = 2, SCORES_CACHE_MAX_GAMES = 400;   // 2: adds updatedEpoch (version 1 files are fetched again)
struct ScoreCacheHeader { uint32_t magic; uint16_t version, count; uint8_t capped; char date[11]; uint32_t updatedEpoch; };

String scoreCachePath(const String& date) { return String(SCORES_CACHE_FOLDER) + "/" + date + ".bin"; }

bool loadCachedScoreBoard(const String& date, ScoreBoard& board) {
  if (!sdCardMounted || date.length() != 10) return false;
  String path = scoreCachePath(date);
  if (!SD.exists(path)) return false;
  File file = SD.open(path, FILE_READ);
  if (!file) return false;
  ScoreCacheHeader header{};
  bool valid = file.read((uint8_t*)&header, sizeof(header)) == sizeof(header) && header.magic == SCORES_CACHE_MAGIC &&
               header.version == SCORES_CACHE_VERSION && header.count <= SCORES_CACHE_MAX_GAMES &&
               !strncmp(header.date, date.c_str(), 10) && file.size() == sizeof(header) + header.count * sizeof(ScoreGame);
  std::vector<ScoreGame> games;
  if (valid) {
    games.resize(header.count);
    valid = header.count == 0 || file.read((uint8_t*)games.data(), header.count * sizeof(ScoreGame)) == header.count * sizeof(ScoreGame);
  }
  file.close();
  if (!valid) return false;
  for (ScoreGame& game : games) {   // never trust a file: end every string and keep the league in range
    for (int side = 0; side < 2; ++side) { game.team[side][sizeof(game.team[side]) - 1] = 0; game.score[side][sizeof(game.score[side]) - 1] = 0; }
    game.status[sizeof(game.status) - 1] = 0;
    if (game.league >= scoreLeagueCount) game.league = 0;
  }
  board.games = std::move(games);
  board.updatedEpoch = header.updatedEpoch;
  board.date = date; board.capped = header.capped; board.ready = true;
  return true;
}

// Saves one day, then removes cached days that are neither today nor yesterday.
void saveCachedScoreBoard(const ScoreBoard& board, const String& today, const String& yesterday) {
  if (!sdCardMounted || board.date.length() != 10 || board.games.size() > SCORES_CACHE_MAX_GAMES) return;
  SD.mkdir("/deckos");
  SD.mkdir(SCORES_CACHE_FOLDER);
  String path = scoreCachePath(board.date);
  SD.remove(path);
  File file = SD.open(path, FILE_WRITE);
  if (!file) return;
  ScoreCacheHeader header{SCORES_CACHE_MAGIC, SCORES_CACHE_VERSION, (uint16_t)board.games.size(), (uint8_t)board.capped, {}, board.updatedEpoch};
  memcpy(header.date, board.date.c_str(), 10);
  size_t expected = sizeof(header) + board.games.size() * sizeof(ScoreGame);
  size_t written = file.write((const uint8_t*)&header, sizeof(header));
  if (!board.games.empty()) written += file.write((const uint8_t*)board.games.data(), board.games.size() * sizeof(ScoreGame));
  file.close();
  if (written != expected || !cardFileHas(path, expected)) { SD.remove(path); return; }   // card full or pulled: no half file left behind
  File folder = SD.open(SCORES_CACHE_FOLDER);
  if (!folder) return;
  String stale[4]; int staleCount = 0;
  for (File entry = folder.openNextFile(); entry && staleCount < 4; entry = folder.openNextFile()) {
    String name = entry.name();
    entry.close();
    if (name != today + ".bin" && name != yesterday + ".bin") stale[staleCount++] = String(SCORES_CACHE_FOLDER) + "/" + name;
  }
  folder.close();
  for (int index = 0; index < staleCount; ++index) SD.remove(stale[index]);
}

// A small spinning arc: scores are being refreshed behind what's on screen.
void drawScoreRefreshSpinner(int centerX, int centerY) { drawRefreshSpinner(centerX, centerY); }

void drawScoreDetail(const ScoreGame& game) {
  screenCanvas.setTextDatum(top_left); screenCanvas.setFont(FONT_BODY);
  screenCanvas.setTextColor(theme.info);
  screenCanvas.drawString(scoreLeagues[game.league].label, 9, 21);
  screenCanvas.setTextDatum(top_right); screenCanvas.setTextColor(theme.accent);
  screenCanvas.drawString(game.status, 231, 21);
  for (int side = 0; side < 2; ++side) {
    int y = 41 + side * 35;
    screenCanvas.drawFastHLine(8, y - 3, 224, theme.dark);
    screenCanvas.setFont(&fonts::DejaVu18);
    screenCanvas.setTextColor(theme.normal); screenCanvas.setTextDatum(top_left);
    screenCanvas.drawString(game.team[side], 11, y + 1);
    screenCanvas.setTextDatum(top_right); screenCanvas.setTextColor(theme.bright);
    screenCanvas.drawString(game.score[side], 228, y + 1);
  }
  drawHintBar("DEL board  ;. game");
}

// ---------------------------------------------------------------- SCORES settings (the \ key; NVS "dg_scores")
struct ScoresSettings { uint8_t defaultSort = SCORE_SORT_HOME_TEAM; uint32_t hiddenLeagues = 0; char favoriteTeam[16] = ""; };
static bool scoresSettingsChanged = false;   // the running board re-reads them after the settings screen
static ScoresSettings loadScoresSettings() {
  ScoresSettings settings; Preferences store;
  if (store.begin("dg_scores", true)) {
    settings.defaultSort = store.getUChar("sort", SCORE_SORT_HOME_TEAM);
    settings.hiddenLeagues = store.getULong("hidden", 0);
    String fav = store.getString("favTeam", "");
    snprintf(settings.favoriteTeam, sizeof(settings.favoriteTeam), "%s", fav.c_str());
    store.end();
  }
  if (settings.defaultSort >= SCORE_SORT_COUNT) settings.defaultSort = SCORE_SORT_HOME_TEAM;
  return settings;
}
static void saveScoresSettings(const ScoresSettings& settings) {
  Preferences store;
  if (!store.begin("dg_scores", false)) return;
  store.putUChar("sort", settings.defaultSort); store.putULong("hidden", settings.hiddenLeagues);
  store.putString("favTeam", settings.favoriteTeam);
  store.end();
}
static bool scoreTeamMatchesFavorite(const char* team, const char* favorite) {
  if (!team || !favorite || !favorite[0]) return false;
  String a(scoreSortableTeam(team)), b(favorite);
  a.trim(); b.trim();
  return a.equalsIgnoreCase(b);
}
static String scoreFavoriteTeamLabel() {
  ScoresSettings s = loadScoresSettings();
  return s.favoriteTeam[0] ? String(s.favoriteTeam) : String("NONE");
}
static void setFavoriteTeamCode(const char* teamCode) {
  ScoresSettings settings = loadScoresSettings();
  String cleaned(teamCode ? scoreSortableTeam(teamCode) : "");
  cleaned.trim(); cleaned.toUpperCase();
  snprintf(settings.favoriteTeam, sizeof(settings.favoriteTeam), "%s", cleaned.c_str());
  saveScoresSettings(settings);
  scoresSettingsChanged = true;
}
// User-friendly picker used from Settings > GENERAL > FAVORITE TEAM and from Scores (\ key).
void runFavoriteTeamPicker(const ScoreBoard* optionalBoard = nullptr) {
  ScoresSettings settings = loadScoresSettings();
  std::vector<String> teams;
  auto addTeam = [&](const char* raw) {
    String clean(scoreSortableTeam(raw));
    clean.trim(); clean.toUpperCase();
    if (!clean.length()) return;
    for (const auto& existing : teams) if (existing == clean) return;
    teams.push_back(clean);
  };
  if (optionalBoard) {
    for (const auto& g : optionalBoard->games) { addTeam(g.team[0]); addTeam(g.team[1]); }
  } else {
    struct tm local;
    if (readLocalTime(local)) {
      ScoreBoard cached;
      if (loadCachedScoreBoard(scoreDate(local, 0), cached))
        for (const auto& g : cached.games) { addTeam(g.team[0]); addTeam(g.team[1]); }
      if (teams.empty() && loadCachedScoreBoard(scoreDate(local, -1), cached))
        for (const auto& g : cached.games) { addTeam(g.team[0]); addTeam(g.team[1]); }
    }
  }
  std::sort(teams.begin(), teams.end());
  int selected = 0, top = 0;
  int rowCount = 2 + (int)teams.size();   // 0: Type code, 1: Clear favorite, 2..: teams from games
  for (;;) {
    M5Cardputer.update(); serviceNetwork();
    KeyPress press = readNavigationKey();
    if (press.any && press.back) return;
    if (press.any && (press.up || press.down)) selected = stepListSelection(selected, rowCount, press, true);
    if (press.any && !press.autoRepeat && press.enter) {
      if (selected == 0) {
        String typed(settings.favoriteTeam);
        if (promptForText("FAVORITE TEAM", "Team code, like BOS or LAL:", typed, 12, false)) {
          setFavoriteTeamCode(typed.c_str());
          return;
        }
      } else if (selected == 1) {
        setFavoriteTeamCode("");
        return;
      } else {
        setFavoriteTeamCode(teams[selected - 2].c_str());
        return;
      }
    }
    clearScreen(); drawStatusBar("FAVORITE TEAM");
    const int rows = 6, rowHeight = 16, firstRowY = 19;
    top = min(selected, max(top, selected - rows + 1));
    for (int row = 0; row < rows && top + row < rowCount; ++row) {
      int item = top + row, y = firstRowY + row * rowHeight;
      if (item == 0) drawListRow(y, rowHeight - 1, item == selected, "Type team code...", settings.favoriteTeam[0] ? String(settings.favoriteTeam) : String(""), theme.bright, theme.accent, 68);
      else if (item == 1) drawListRow(y, rowHeight - 1, item == selected, "Clear favorite (show live)", "", theme.dim, theme.info, 0);
      else {
        const String& t = teams[item - 2];
        bool isCur = settings.favoriteTeam[0] && t.equalsIgnoreCase(settings.favoriteTeam);
        drawListRow(y, rowHeight - 1, item == selected, t.c_str(), isCur ? String("SAVED") : String(""), theme.normal, theme.good, 44);
      }
    }
    drawHintBar(teams.empty() ? "OK type code  DEL back" : ";. move  OK pick  DEL back");
    presentFrame(); waitForNextFrame();
  }
}
static const char* scoreLeagueLongName(int league) {
  static const char* const names[] = { "NFL football", "NBA basketball", "NHL hockey", "MLB baseball", "WNBA basketball", "MLS soccer",
    "Premier League", "Champions League", "Europa League", "World Cup", "College football", "Men's college hoops", "Women's college hoops" };
  return league >= 0 && league < (int)(sizeof(names) / sizeof(names[0])) ? names[league] : scoreLeagues[league].label;
}

// Row 0: favorite team. Row 1: default sort. Rows 2..: each league, shown or hidden.
void runScoresSettings() {
  ScoresSettings settings = loadScoresSettings();
  int selected = 0, top = 0;
  const int rowCount = 2 + scoreLeagueCount;
  for (;;) {
    M5Cardputer.update(); serviceNetwork();
    KeyPress press = readNavigationKey();
    if (press.any && press.back) return;
    if (press.any && (press.up || press.down)) selected = stepListSelection(selected, rowCount, press, true);
    if (press.any && !press.autoRepeat && (press.enter || press.left || press.right || press.space)) {
      if (selected == 0) {
        if (press.enter || press.space) {
          runFavoriteTeamPicker();
          settings = loadScoresSettings();
        }
      } else if (selected == 1) {
        settings.defaultSort = (settings.defaultSort + (press.left ? SCORE_SORT_COUNT - 1 : 1)) % SCORE_SORT_COUNT;
        saveScoresSettings(settings);
        scoresSettingsChanged = true;
      } else {
        settings.hiddenLeagues ^= 1u << (selected - 2);
        saveScoresSettings(settings);
        scoresSettingsChanged = true;
      }
    }
    clearScreen(); drawStatusBar("SCORES SETTINGS");
    const int rows = 6, rowHeight = 16, firstRowY = 19;
    top = min(selected, max(top, selected - rows + 1));
    for (int row = 0; row < rows && top + row < rowCount; ++row) {
      int item = top + row, y = firstRowY + row * rowHeight;
      bool hidden = item > 1 && (settings.hiddenLeagues & (1u << (item - 2)));
      String label = item == 0 ? String("FAVORITE TEAM") : item == 1 ? String("SORT BY") : String(scoreLeagueLongName(item - 2));
      String value = item == 0 ? (settings.favoriteTeam[0] ? String(settings.favoriteTeam) : String("NONE"))
                   : item == 1 ? String(scoreSortNames[settings.defaultSort])
                   : String(hidden ? "HIDDEN" : "SHOWN");
      if (item == 2) screenCanvas.drawFastHLine(4, y - 2, SCREEN_WIDTH - 8, theme.dark);
      drawListRow(y, rowHeight - 1, item == selected, label.c_str(), value, hidden ? theme.dim : theme.normal, hidden ? theme.dim : theme.accent, 96);
    }
    drawHintBarPages(";. move  OK or ,/ change", "DEL back  F in SCORES picks team");
    presentFrame(); waitForNextFrame();
  }
}

void runScoresApp() {
  ScoreBoard boards[2];
  ScoreRequest job;
  bool running = false, detail = false, leaving = false, dirty = true;
  bool wasOnline = false;
  int day = 0, league = -1, selected = 0, top = 0;
  std::vector<uint16_t> view;
  uint32_t lastDraw = 0, clockCheck = 0;
  String date[3];  // today, yesterday, tomorrow
  ScoresSettings settings = loadScoresSettings();
  uint8_t sortOrder = settings.defaultSort;   // S changes it for this visit only 
  const char* toastText = nullptr; uint32_t toastUntilMs = 0;
  auto leagueShown = [&](int leagueIndex) { return !(settings.hiddenLeagues & (1u << leagueIndex)); };
  for (;;) {
    M5Cardputer.update(); serviceNetwork();
    KeyPress press = readNavigationKey();
    char key = tolower((unsigned char)press.typedCharacter);
    if (press.back && !leaving) {
      if (detail) detail = false;
      else { leaving = true; job.cancelled = true; }
    }
    if (!clockCheck || millis() - clockCheck >= 1000) {
      struct tm local;
      if (readLocalTime(local)) {
        char now[12]; strftime(now, sizeof(now), "%Y-%m-%d", &local);
        if (date[0] != now) {
          date[0] = now; date[1] = scoreDate(local, -1); date[2] = scoreDate(local, 1);
          boards[0] = {}; boards[1] = {};
          for (int slot = 0; slot < 2; ++slot) loadCachedScoreBoard(date[slot], boards[slot]);   // checked stays 0: refresh now
          if (running) job.cancelled = true;
          dirty = true; detail = false; selected = top = 0;
        }
      }
      clockCheck = millis();
    }
    if (running && job.done.load(std::memory_order_acquire)) {
      if (!job.cancelled && job.result.date == date[job.day]) {
        ScoreBoard& target = boards[job.day];
        if (job.result.ready) { target = std::move(job.result); target.updatedEpoch = epochNowIfKnown(); saveCachedScoreBoard(target, date[0], date[1]); }
        else target.failed = true;
        target.checked = millis();
        if (day == job.day) dirty = true;
      }
      job.result = {}; running = false;
    }
    if (leaving && !running) return;
    if (!detail && (press.left || press.right)) {
      int next = press.left ? 1 : 0;
      if (day != next) { day = next; selected = top = 0; league = -1; dirty = true; }
    }
    ScoreBoard& board = boards[day];
    bool online = WiFi.status() == WL_CONNECTED;
    if (online && !wasOnline) {
      for (ScoreBoard& old : boards) if (old.failed) old.checked = 0;
    }
    wasOnline = online;
    if (scoresSettingsChanged) {   // the \ settings screen closed: new default sort and leagues
      scoresSettingsChanged = false;
      settings = loadScoresSettings(); sortOrder = settings.defaultSort;
      if (league >= 0 && !leagueShown(league)) league = -1;
      dirty = true; lastDraw = 0;
    }
    if (!detail && key == 'l' && !board.games.empty()) {
      do {
        if (++league >= scoreLeagueCount) { league = -1; break; }
      } while (!leagueShown(league) || std::none_of(board.games.begin(), board.games.end(), [&](const ScoreGame& g) { return g.league == league; }));
      selected = top = 0; dirty = true;
    }
    if (!detail && key == 'f' && !press.autoRepeat) {
      if (!view.empty()) {
        const ScoreGame& g = board.games[view[selected]];
        String msg = String("1 ") + g.team[0] + "   2 " + g.team[1] + "   3 more";
        for (;;) {
          M5Cardputer.update(); serviceNetwork();
          clearScreen(); drawStatusBar("FAVORITE TEAM");
          drawMessagePanel("PICK FAVORITE", msg, "DEL cancel", false);
          drawHintBar("1/2 team  3 more  DEL cancel");
          presentFrame(); waitForNextFrame();
          KeyPress p = readNavigationKey();
          if (p.back || p.escape) break;
          if (p.typedCharacter == '1') { setFavoriteTeamCode(g.team[0]); toastText = "Favorite saved"; toastUntilMs = millis() + 1600; break; }
          if (p.typedCharacter == '2') { setFavoriteTeamCode(g.team[1]); toastText = "Favorite saved"; toastUntilMs = millis() + 1600; break; }
          if (p.typedCharacter == '3') { runFavoriteTeamPicker(&board); toastText = "Favorite updated"; toastUntilMs = millis() + 1600; break; }
        }
        settings = loadScoresSettings(); lastDraw = 0;
      } else {
        runFavoriteTeamPicker(&board);
        settings = loadScoresSettings(); lastDraw = 0;
      }
    }
    if (!detail && key == 's' && !press.autoRepeat) {
      sortOrder = (sortOrder + 1) % SCORE_SORT_COUNT; selected = top = 0; dirty = true;
      toastText = sortOrder == settings.defaultSort ? "Back to your usual sort" : scoreSortNames[sortOrder];
      toastUntilMs = millis() + 1500;
    }
    if (!leaving && !running && date[0].length() && (!board.checked || key == 'r' ||
        (!day && !detail && !screenDimmed && !displayTimedOut &&
         millis() - board.checked >= (scoreBoardHasLiveGames(board) ? 90000UL : 15UL * 60000UL)))) {
      board.checked = millis();
      job.result = {}; job.result.date = date[day]; job.nextDate = date[day ? 0 : 2];
      job.day = day; job.cancelled = false; job.done = false;
      running = online && ESP.getFreeHeap() >= 64 * 1024 &&
                heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) >= 24 * 1024 &&
                xTaskCreatePinnedToCore(fetchScoreBoard, "scores", 8192, &job, 2, nullptr, 0) == pdPASS;
      if (!running) board.failed = true;
      dirty = true;
    }
    if (dirty) {
      view.clear();
      for (size_t i = 0; i < board.games.size(); ++i)
        if ((league < 0 && leagueShown(board.games[i].league)) || board.games[i].league == league) view.push_back(i);
      auto fields = [&](const ScoreGame& game) {
        int home = scoreHomeTeamIndex(scoreLeagues[game.league].id);
        return ScoreSortFields{ game.team[home], game.status, game.score[0][0] != 0, game.league };
      };
      std::stable_sort(view.begin(), view.end(), [&](uint16_t first, uint16_t second) {
        return scoreGameGoesFirst(fields(board.games[first]), fields(board.games[second]), (ScoreSortOrder)sortOrder);
      });
      selected = min(selected, max(0, (int)view.size() - 1));
      if (view.empty()) detail = false;
      dirty = false; lastDraw = 0;
    }
    if (press.up) selected = max(0, selected - 1);
    if (press.down) selected = min(max(0, (int)view.size() - 1), selected + 1);
    if (press.enter && !view.empty()) detail = !detail;
    bool spinnerShown = running && !detail && !view.empty();
    if (!press.any && lastDraw && millis() - lastDraw < (spinnerShown ? 80u : 500u)) { waitForNextFrame(); continue; }
    clearScreen(); drawStatusBar("SCORES");
    if (detail) drawScoreDetail(board.games[view[selected]]);
    else {
      screenCanvas.setFont(FONT_BODY); screenCanvas.setTextDatum(top_left); screenCanvas.setTextColor(theme.info);
      String when = day ? "Yesterday" : "Today";
      int tagWidth = screenCanvas.textWidth(when) + 8, dateLeft = 3 + tagWidth + 5;
      screenCanvas.fillRoundRect(3, 18, tagWidth, 14, 3, theme.info);
      screenCanvas.setTextColor(theme.selectText);
      screenCanvas.drawString(when, 7, 18);
      String shownDate = date[day].substring(5);
      const int dateRight = dateLeft + screenCanvas.textWidth(shownDate) + 6, statusRight = spinnerShown ? 222 : 235;
      screenCanvas.setFont(FONT_SMALL);
      String count = String(view.size()) + (board.capped ? "+" : "");
      String label = (league < 0 ? String("All") : String(scoreLeagues[league].label)) + " " + scoreSortShortNames[sortOrder];
      // When the scores on screen were fetched; "offline" in red when the last try failed but the
      // saved scores are still shown (never cleared).
      String updated = clockTextFromEpoch(board.updatedEpoch);
      bool offline = board.failed && board.ready;
      String status = offline ? (WiFi.status() == WL_CONNECTED ? "saved " : "offline ") + updated   // the league and count make way: the date sits to the left
                             : label + "  " + count + (board.failed ? String("  retry") : updated.length() ? "  " + updated : String(""));
      if (!offline && statusRight - screenCanvas.textWidth(status) < dateRight) status = label + "  " + (board.failed ? String("retry") : updated);   // the count makes way
      screenCanvas.setTextDatum(top_right);
      screenCanvas.setTextColor(board.failed ? theme.alert : theme.accent);
      screenCanvas.drawString(status, statusRight, 21);
      if (statusRight - screenCanvas.textWidth(status) >= dateRight) {
        screenCanvas.setFont(FONT_BODY); screenCanvas.setTextDatum(top_left); screenCanvas.setTextColor(theme.normal);
        screenCanvas.drawString(shownDate, dateLeft, 18);
      }
      if (spinnerShown) drawScoreRefreshSpinner(230, 25);
      if (view.empty()) {
        const char* message = leaving ? "CLOSING" : !date[0].length() ? "WAITING FOR CLOCK" :
                              running ? "GETTING SCORES" : "NO GAMES";
        if (board.failed && !running && !leaving && date[0].length()) drawScreenState(WiFi.status() == WL_CONNECTED ? SCREEN_FAILED : SCREEN_OFFLINE, WiFi.status() == WL_CONNECTED ? String("The scores site didn't answer") : String());
        else drawMessagePanel(message, when, "", false);
      } else {
        constexpr int rows = 5;
        top = min(selected, max(top, selected - rows + 1));
        for (int row = 0; row < rows && top + row < (int)view.size(); ++row) {
          int at = top + row, y = 35 + row * 17;
          const ScoreGame& g = board.games[view[at]];
          bool isFav = scoreTeamMatchesFavorite(g.team[0], settings.favoriteTeam) || scoreTeamMatchesFavorite(g.team[1], settings.favoriteTeam);
          if (at == selected) {
            screenCanvas.fillRect(0, y - 1, SCREEN_WIDTH, 16, theme.dark);
            screenCanvas.fillRect(0, y - 1, 2, 16, isFav ? theme.accent : theme.bright);
          } else if (isFav) {
            screenCanvas.fillRect(0, y - 1, 2, 16, theme.accent);
          }
          screenCanvas.setFont(FONT_SMALL); screenCanvas.setTextDatum(top_left);
          screenCanvas.fillRoundRect(4, y, 39, 13, 2, at == selected ? theme.bright : theme.dark);
          screenCanvas.setTextColor(at == selected ? theme.selectText : theme.info);
          screenCanvas.drawString(scoreLeagueShortLabel(g.league), 6, y + 2);
          screenCanvas.setFont(FONT_BODY); screenCanvas.setTextColor(theme.normal);
          String pair = String(g.team[0]) + "  " + g.team[1];
          String score;
          if (g.score[0][0] && g.score[1][0]) score = String(g.score[0]) + "-" + g.score[1];
          int pairWidth = score.length() ? 174 - 46 - 6 - screenCanvas.textWidth(score) : 104;
          bool compactTeams = screenCanvas.textWidth(pair) > pairWidth;
          if (compactTeams) screenCanvas.setFont(FONT_SMALL);
          if (compactTeams && screenCanvas.textWidth(pair) > pairWidth) {   // long names: the ranking goes first, then a short name leaves its room to the long one
            const char* names[2] = { g.team[0], g.team[1] };
            for (const char*& name : names) { const char* p = name; while (isdigit((unsigned char)*p)) ++p; if (p > name && *p == ' ' && p[1]) name = p + 1; }
            const int room = pairWidth - 8, first = screenCanvas.textWidth(names[0]), second = screenCanvas.textWidth(names[1]);
            const int firstRoom = first + second <= room || first <= room / 2 ? first : max(room / 2, room - second);
            auto cut = [](const char* name, int width) { String text = name; while (text.length() > 1 && screenCanvas.textWidth(text) > width) text.remove(text.length() - 1); return text; };   // no dots: letters say more here
            pair = cut(names[0], firstRoom) + "  " + cut(names[1], room - firstRoom);
          }   // both teams, never only the first
          screenCanvas.drawString(pair, 46, compactTeams ? y + 2 : y);
          screenCanvas.setFont(FONT_BODY);
          screenCanvas.setTextDatum(top_right); screenCanvas.setTextColor(theme.bright);
          if (score.length()) screenCanvas.drawString(score, 174, y);
          screenCanvas.setFont(FONT_SMALL);
          bool final = strstr(g.status, "Final") || strstr(g.status, "FT");
          screenCanvas.setTextColor(final ? theme.dim : g.score[0][0] ? theme.good : theme.accent);
          screenCanvas.drawString(briefLabel(g.status, g.score[0][0] ? 58 : 98), 236, y + 2);
        }
      }
      drawHintBarPages(",/ day  ;. row  OK game", "F fav  L league  S sort  R refresh");
    }
    if (toastText && millis() < toastUntilMs) drawToast(toastText);
    presentFrame(); lastDraw = millis(); waitForNextFrame();
  }
}
