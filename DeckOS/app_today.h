// =====================================================================
//  CLOCK > TODAY — one look at the day. The time and date, the weather
//  Weather saved last, then up to four rows picked in this order: the next calendar event, the alarm, a running timer or
//  Pomodoro, your favorite team's game (or a live game from Scores), the next Days Until date, sunrise or sunset.
//  Nothing here downloads: it reads what the other apps saved, once a minute (not every frame).
// =====================================================================
#pragma once
#include "app_clock.h"
#include "app_weather.h"
#include "app_scores.h"
#include "app_countdowns.h"

struct TodayRow { char label[8]; char value[48]; bool soon; };
struct TodaySummary {
  uint32_t builtAtMs = 0;
  bool weatherKnown = false;
  int temperature = 0, high = 0, low = 0, rainChance = 0;
  char weatherText[24] = "";
  TodayRow rows[6];
  int rowCount = 0;
};
static TodaySummary* todaySummary = nullptr;   // allocated while Clock is open (freeTodaySummary on exit)

void freeTodaySummary() { delete todaySummary; todaySummary = nullptr; }

static void addTodayRow(TodaySummary& summary, const char* label, const String& value, bool soon = false) {
  if (summary.rowCount >= 6 || !value.length()) return;
  TodayRow& row = summary.rows[summary.rowCount++];
  snprintf(row.label, sizeof(row.label), "%s", label);
  snprintf(row.value, sizeof(row.value), "%s", value.c_str());
  row.soon = soon;
}

static String todayClockText(int hour, int minute) {
  char text[10];
  if (use24HourClock) snprintf(text, sizeof(text), "%d:%02d", hour, minute);
  else snprintf(text, sizeof(text), "%d:%02d%c", displayHour(hour), minute, hour < 12 ? 'a' : 'p');
  return text;
}

static String todayDurationText(int minutes) {
  if (minutes < 60) return String(minutes) + "m";
  return String(minutes / 60) + "h " + String(minutes % 60) + "m";
}

static void buildTodaySummary(TodaySummary& summary, const struct tm& local) {
  summary = TodaySummary();
  summary.builtAtMs = millis();
  int nowMinutes = local.tm_hour * 60 + local.tm_min;

  // weather (the copy Weather keeps in NVS)
  WeatherReport* report = new (std::nothrow) WeatherReport();
  if (report && loadWeatherCopy(*report)) {
    summary.weatherKnown = true;
    summary.temperature = (int)lroundf(report->temperature);
    if (report->dayCount > 0) { summary.high = (int)lroundf(report->dayHigh[0]); summary.low = (int)lroundf(report->dayLow[0]); summary.rainChance = report->dayRainChance[0]; }
    snprintf(summary.weatherText, sizeof(summary.weatherText), "%s", weatherDescription(report->conditionCode));
  }
  delete report;

  // 1. the next calendar event (next 48 hours, from the reminders list)
  time_t now = time(nullptr);
  for (int index = 0; index < upcomingReminderCount; ++index) {
    const CalendarReminder& event = upcomingReminders[index];
    if (!event.all_day && event.start_epoch < (int64_t)now) continue;
    time_t start = (time_t)event.start_epoch; struct tm when; localtime_r(&start, &when);
    bool today = when.tm_yday == local.tm_yday && when.tm_year == local.tm_year;
    String value = event.all_day ? String(today ? "Today: " : "Tomorrow: ") + event.title
                                 : String(today ? "" : "Tmrw ") + todayClockText(when.tm_hour, when.tm_min) + "  " + event.title;
    int minutesAway = event.all_day ? 9999 : (int)((event.start_epoch - (int64_t)now) / 60);
    addTodayRow(summary, "NEXT", toScreenText(value), minutesAway <= 60);
    break;
  }

  // 2. the alarm
  if (alarmSetting.enabled) {
    int minutesAway = minutesUntilAlarm(alarmSetting, local.tm_wday, local.tm_hour, local.tm_min);
    addTodayRow(summary, "ALARM", todayClockText(alarmSetting.hour, alarmSetting.minute) + "  in " + todayDurationText(minutesAway), minutesAway <= 60);
  } else addTodayRow(summary, "ALARM", "off");

  // 3. a running timer or Pomodoro
  if (countdownRunning) {
    uint32_t seconds = countdownRemainingMs() / 1000;
    char text[24]; snprintf(text, sizeof(text), "%lu:%02lu left", (unsigned long)(seconds / 60), (unsigned long)(seconds % 60));
    addTodayRow(summary, "TIMER", text, true);
  }
  if (pomodoroTimer.phase() != POMODORO_IDLE) {
    uint32_t minutes = (pomodoroTimer.remainingMs(millis()) + 59999) / 60000;
    const char* phase = pomodoroTimer.phase() == POMODORO_WORK ? "Working" : "Break";
    addTodayRow(summary, "FOCUS", String(phase) + ", " + minutes + " min left" + (pomodoroTimer.isPaused() ? " (paused)" : ""), true);
  }

  // 4. favorite team game (or first live game if no favorite is set), today first, then yesterday
  ScoresSettings scoreCfg = loadScoresSettings();
  bool favSet = scoreCfg.favoriteTeam[0] != 0;
  for (int dayOffset = 0; dayOffset >= -1 && summary.rowCount < 6; --dayOffset) {
    ScoreBoard board;
    if (!loadCachedScoreBoard(scoreDate(local, dayOffset), board)) continue;
    bool found = false;
    for (const ScoreGame& game : board.games) {
      bool live = game.score[0][0] && !strstr(game.status, "Final") && !strstr(game.status, "FT");
      bool pick = favSet
          ? (scoreTeamMatchesFavorite(game.team[0], scoreCfg.favoriteTeam) || scoreTeamMatchesFavorite(game.team[1], scoreCfg.favoriteTeam))
          : (dayOffset == 0 && live);
      if (!pick) continue;
      String value = String(scoreLeagues[game.league].label) + "  " + game.team[0] + (game.score[0][0] ? String(" ") + game.score[0] : String("")) +
                     "  " + game.team[1] + (game.score[1][0] ? String(" ") + game.score[1] : String("")) + "  " + game.status;
      addTodayRow(summary, "GAME", value, live);
      found = true;
      break;
    }
    if (found) break;
  }

  // 5. the next Days Until date
  if (sdCardMounted) {
    std::vector<CountdownEntry> entries; std::vector<String> otherLines;
    if (readCountdownList(entries, otherLines) && !entries.empty()) {
      CalendarDate today = { local.tm_year + 1900, local.tm_mon + 1, local.tm_mday };
      int best = -1, bestDays = 100000;
      for (int index = 0; index < (int)entries.size(); ++index) {
        int days = daysUntil(entries[index], today);
        if (days >= 0 && days < bestDays) { bestDays = days; best = index; }
      }
      if (best >= 0) addTodayRow(summary, "DAYS", toScreenText(String(entries[best].name)) + (bestDays == 0 ? String(" is today") : bestDays == 1 ? String(" tomorrow") : String(" in ") + bestDays + " days"), bestDays == 0);
    }
  }

  // 6. sunrise or sunset, whichever is next (only when location is set)
  loadHomeLocation();
  SunTimes sun = homeLocationSet ? sunTimesForDate(local.tm_year + 1900, local.tm_mon + 1, local.tm_mday, homeLatitude, homeLongitude, SUN_ZENITH_HORIZON) : SunTimes{};
  if (homeLocationSet && sun.has_sunrise_and_sunset) {
    struct tm utc; gmtime_r(&now, &utc);
    struct tm utcAsLocal = utc; utcAsLocal.tm_isdst = local.tm_isdst;
    int offsetMinutes = (int)((now - mktime(&utcAsLocal)) / 60);
    int sunrise = localMinutesOfDay(sun.sunrise_utc_minutes, offsetMinutes), sunset = localMinutesOfDay(sun.sunset_utc_minutes, offsetMinutes);
    if (nowMinutes < sunrise) addTodayRow(summary, "SUN", String("rises ") + todayClockText(sunrise / 60, sunrise % 60));
    else if (nowMinutes < sunset) addTodayRow(summary, "SUN", String("sets ") + todayClockText(sunset / 60, sunset % 60) + ",  " + todayDurationText(sunset - nowMinutes) + " left");
    else addTodayRow(summary, "SUN", String("set at ") + todayClockText(sunset / 60, sunset % 60));
  }
}

// A small ring for the degree sign (the fonts are plain ASCII).
static void drawDegreeSign(int x, int y, uint16_t color) { screenCanvas.drawCircle(x, y, 2, color); }

void drawTodayTab() {
  struct tm local;
  int top = STATUS_BAR_HEIGHT + 14;
  if (!readLocalTime(local)) { drawMessagePanel("WAITING FOR CLOCK", "The time comes from Wi-Fi", "", false); return; }
  if (!todaySummary) todaySummary = new (std::nothrow) TodaySummary();
  if (!todaySummary) return;
  if (!todaySummary->builtAtMs || millis() - todaySummary->builtAtMs >= 60000 || (countdownRunning && millis() - todaySummary->builtAtMs >= 1000))
    buildTodaySummary(*todaySummary, local);
  const TodaySummary& summary = *todaySummary;

  // ---- the time and date
  char timeText[8], suffix[3] = "";
  if (use24HourClock) snprintf(timeText, sizeof(timeText), "%d:%02d", local.tm_hour, local.tm_min);
  else { snprintf(timeText, sizeof(timeText), "%d:%02d", displayHour(local.tm_hour), local.tm_min); snprintf(suffix, sizeof(suffix), "%s", local.tm_hour < 12 ? "AM" : "PM"); }
  screenCanvas.setTextDatum(top_left);
  screenCanvas.setFont(&fonts::DejaVu24); screenCanvas.setTextColor(theme.bright);
  screenCanvas.drawString(timeText, 5, top + 2);
  int timeWidth = screenCanvas.textWidth(timeText);
  screenCanvas.setFont(FONT_SMALL); screenCanvas.setTextColor(theme.accent);
  if (suffix[0]) screenCanvas.drawString(suffix, 8 + timeWidth, top + 4);
  static const char* shortMonths[12] = { "JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC" };
  char dateText[28]; snprintf(dateText, sizeof(dateText), "%s %s %d", weekdayNames[local.tm_wday], shortMonths[local.tm_mon], local.tm_mday);
  screenCanvas.setTextColor(theme.info);
  screenCanvas.drawString(fitTextToWidth(dateText, 120), 6, top + 28);

  // ---- the weather, right
  const int weatherX = 132;
  screenCanvas.drawFastVLine(weatherX - 6, top + 3, 34, theme.dark);
  if (summary.weatherKnown) {
    screenCanvas.setFont(&fonts::DejaVu18); screenCanvas.setTextColor(theme.normal);
    String temperature = String(summary.temperature);
    screenCanvas.drawString(temperature, weatherX, top + 2);
    int temperatureWidth = screenCanvas.textWidth(temperature);
    drawDegreeSign(weatherX + temperatureWidth + 3, top + 6, theme.normal);
    screenCanvas.setFont(FONT_SMALL); screenCanvas.setTextColor(theme.accent);
    if (summary.high || summary.low) {
      char highLow[20]; snprintf(highLow, sizeof(highLow), "H %d  L %d", summary.high, summary.low);
      screenCanvas.drawString(highLow, weatherX + temperatureWidth + 10, top + 4);
    }
    screenCanvas.setTextColor(theme.info);
    bool rainLine = summary.rainChance >= 20;
    screenCanvas.drawString(fitTextToWidth(summary.weatherText, SCREEN_WIDTH - weatherX - 3), weatherX, top + (rainLine ? 19 : 24));
    if (rainLine) screenCanvas.drawString(String("Rain ") + summary.rainChance + "%", weatherX, top + 29);
  } else {
    screenCanvas.setFont(FONT_SMALL); screenCanvas.setTextColor(theme.dim);
    screenCanvas.drawString("Open WEATHER", weatherX, top + 8);
    screenCanvas.drawString("once to see it", weatherX, top + 20);
  }

  // ---- rounded summary card with colored dot indicators
  const int cardTop = top + 40, rowHeight = 14, labelWidth = 42;
  int shown = summary.rowCount < 4 ? summary.rowCount : 4;
  int cardH = max(20, shown * rowHeight + 4);
  screenCanvas.fillRoundRect(4, cardTop, SCREEN_WIDTH - 8, cardH, 4, theme.dark);
  screenCanvas.drawRoundRect(4, cardTop, SCREEN_WIDTH - 8, cardH, 4, theme.dim);
  for (int index = 0; index < shown; ++index) {
    const TodayRow& row = summary.rows[index];
    int y = cardTop + 3 + index * rowHeight;
    screenCanvas.fillCircle(10, y + 6, 2, row.soon ? theme.accent : theme.dim);
    screenCanvas.setFont(FONT_SMALL);
    screenCanvas.setTextColor(row.soon ? theme.accent : theme.info);
    screenCanvas.drawString(row.label, 16, y + 1);
    screenCanvas.setTextColor(row.soon ? theme.bright : theme.normal);
    screenCanvas.drawString(fitTextToWidth(row.value, SCREEN_WIDTH - 22 - labelWidth), 16 + labelWidth, y + 1);
  }
}
