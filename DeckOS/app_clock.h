// =====================================================================
//  CLOCK: retro terminal clock with five tabs (TIME / CALENDAR / STATUS / SKY / TODAY); it opens on the last one used
// =====================================================================
#pragma once
#include "core.h"
#include "deckos_network.h"
#include "sun_moon.h"

const char* weekdayNames[7]  = { "SUNDAY", "MONDAY", "TUESDAY", "WEDNESDAY", "THURSDAY", "FRIDAY", "SATURDAY" };
const char* monthNames[12]   = { "JANUARY", "FEBRUARY", "MARCH", "APRIL", "MAY", "JUNE", "JULY", "AUGUST", "SEPTEMBER", "OCTOBER", "NOVEMBER", "DECEMBER" };
const int CLOCK_TAB_COUNT = 5;
const char* clockTabNames[CLOCK_TAB_COUNT] = { "TIME", "CALENDAR", "STATUS", "SKY", "TODAY" };
void drawTodayTab();        // app_today.h (it reads Weather, Scores and Days Until, which come later)
void freeTodaySummary();

void drawClockTabs(int activeTab) {
  drawTabRow(clockTabNames, CLOCK_TAB_COUNT, activeTab);
}

// The time: by day black numbers on white in a smooth font; at night a black screen with red numbers
// (easy on the eyes in the dark). The date stays underneath. Day = 7:00 to 19:00.
int clockFaceOverride = -1;   // deckos:clockface day|night|auto (tests only): 0 day, 1 night, -1 by the hour
bool clockShowsNight(const struct tm& timeInfo) {
  if (clockFaceOverride >= 0) return clockFaceOverride == 1;
  return timeInfo.tm_hour < 7 || timeInfo.tm_hour >= 19;
}

void drawTimeTab() {
  struct tm timeInfo;
  bool haveTime = readLocalTime(timeInfo);
  bool night = haveTime && clockShowsNight(timeInfo);
  int contentTop = STATUS_BAR_HEIGHT + 14;
  // the face's colours: SLOT_INK is borrowed for the numbers (near-black by day, red at night); at night the bars go
  // black too (SLOT_BACKGROUND). applyTheme gives both back (by day here, and when the clock closes).
  if (night) setSlot(SLOT_BACKGROUND, RGB{0, 0, 0}); else applyTheme(selectedPhosphorColor);
  setSlot(SLOT_INK, night ? RGB{235, 32, 24} : RGB{12, 14, 20});
  uint16_t face = night ? SLOT_BLACK : SLOT_PAPER, ink = SLOT_INK;
  screenCanvas.fillRect(0, contentTop, SCREEN_WIDTH, CONTENT_BOTTOM - contentTop + 1, face);

  char timeText[8] = "--:--";
  if (haveTime) snprintf(timeText, sizeof(timeText), use24HourClock ? "%02d:%02d" : "%d:%02d", displayHour(timeInfo.tm_hour), timeInfo.tm_min);
  // the biggest smooth font that fits (never scaled up: scaling blurs)
  const lgfx::IFont* timeFonts[] = { &fonts::DejaVu72, &fonts::DejaVu56, &fonts::DejaVu40 };
  int ampmRoom = haveTime && !use24HourClock ? 26 : 0;
  for (const lgfx::IFont* font : timeFonts) {
    screenCanvas.setFont(font);
    if (screenCanvas.textWidth(timeText) <= SCREEN_WIDTH - 12 - ampmRoom) break;
  }
  int timeWidth = screenCanvas.textWidth(timeText);
  int timeLeft = (SCREEN_WIDTH - timeWidth - ampmRoom) / 2;
  int timeBaseline = contentTop + 58;
  screenCanvas.setTextColor(ink);
  screenCanvas.setTextDatum(baseline_left);
  screenCanvas.drawString(timeText, timeLeft, timeBaseline);
  if (ampmRoom) {
    screenCanvas.setFont(FONT_BODY);
    screenCanvas.setTextDatum(baseline_left);
    screenCanvas.drawString(timeInfo.tm_hour < 12 ? "AM" : "PM", timeLeft + timeWidth + 4, timeBaseline);
  }

  // sleek rounded seconds track with subtle 15/30/45s ticks
  int barX = 20, barY = contentTop + 69, barWidth = SCREEN_WIDTH - 40;
  screenCanvas.fillRoundRect(barX, barY - 1, barWidth, 3, 1, night ? SLOT_DARK : SLOT_DIM);
  for (int q = 1; q < 4; ++q) {
    screenCanvas.drawFastVLine(barX + barWidth * q / 4, barY - 2, 5, night ? SLOT_DIM : SLOT_DARK);
  }
  if (haveTime) {
    int secW = max(3, barWidth * (timeInfo.tm_sec * 1000 + (int)(millis() % 1000)) / 60000);
    screenCanvas.fillRoundRect(barX, barY - 1, secW, 3, 1, ink);
  }

  // the date, then a quiet line under it
  screenCanvas.setTextDatum(top_center);
  if (haveTime) {
    char dateText[40];
    snprintf(dateText, sizeof(dateText), "%s, %s %d", weekdayNames[timeInfo.tm_wday], monthNames[timeInfo.tm_mon], timeInfo.tm_mday);
    screenCanvas.setFont(&fonts::DejaVu18);
    if (screenCanvas.textWidth(dateText) > SCREEN_WIDTH - 8) screenCanvas.setFont(FONT_BODY);
    screenCanvas.setTextColor(ink);
    screenCanvas.drawString(dateText, SCREEN_WIDTH / 2, barY + 7);
    char extraText[48];
    snprintf(extraText, sizeof(extraText), "%d  -  day %d of the year  -  %s", timeInfo.tm_year + 1900, timeInfo.tm_yday + 1,
             timeZoneChoices[selectedTimeZoneIndex].label);
    screenCanvas.setFont(FONT_SMALL);
    screenCanvas.setTextColor(SLOT_DIM);
    screenCanvas.drawString(extraText, SCREEN_WIDTH / 2, min(barY + 27, CONTENT_BOTTOM - 10));
  } else {
    screenCanvas.setFont(FONT_BODY);
    screenCanvas.setTextColor((millis() / 600) % 2 ? SLOT_ALERT : SLOT_DIM);
    screenCanvas.drawString("NO TIME SIGNAL", SCREEN_WIDTH / 2, contentTop + 70);
    screenCanvas.setFont(FONT_SMALL);
    screenCanvas.setTextColor(SLOT_DIM);
    const char* message = "Set up Wi-Fi in SETTINGS for the time";
    if (WiFi.status() == WL_CONNECTED) message = "Waiting for internet time";
    else if (savedWifiName.length()) message = "Waiting for Wi-Fi";
    screenCanvas.drawString(message, SCREEN_WIDTH / 2, contentTop + 86);
  }
}

// The month: clear 12 px numbers (weekends tinted, past days dimmed, today filled), and a side panel with the day in a
// big smooth font (no 7-segment), the weekday and the month.
void drawCalendarTab() {
  struct tm timeInfo;
  int contentTop = STATUS_BAR_HEIGHT + 14;
  if (!readLocalTime(timeInfo)) {
    drawMessagePanel("NO DATE YET", "Calendar needs the time", "from Wi-Fi first", true);
    return;
  }
  int firstWeekday = (timeInfo.tm_wday - (timeInfo.tm_mday - 1) % 7 + 7) % 7;
  static const int daysInMonth[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
  int year = timeInfo.tm_year + 1900;
  int monthLength = daysInMonth[timeInfo.tm_mon];
  if (timeInfo.tm_mon == 1 && ((year % 4 == 0 && year % 100 != 0) || year % 400 == 0)) monthLength = 29;
  int rowsNeeded = (firstWeekday + monthLength + 6) / 7;

  const int cellWidth = 24, gridX = 3, letterY = contentTop + 2;
  const int gridTop = letterY + 12, gridWidth = 7 * cellWidth;
  int cellHeight = min(15, (CONTENT_BOTTOM - gridTop) / rowsNeeded);
  int gridHeight = rowsNeeded * cellHeight;
  screenCanvas.setFont(FONT_SMALL);
  screenCanvas.setTextDatum(top_center);
  const char* weekdayLetters = "SMTWTFS";
  for (int column = 0; column < 7; ++column) {
    char letter[2] = { weekdayLetters[column], 0 };
    screenCanvas.setTextColor(column == 0 || column == 6 ? theme.accent : theme.info);
    screenCanvas.drawString(letter, gridX + column * cellWidth + cellWidth / 2, letterY);
  }
  for (int column = 0; column <= 7; ++column)
    screenCanvas.drawFastVLine(gridX + column * cellWidth, gridTop, gridHeight + 1, theme.dark);
  for (int row = 0; row <= rowsNeeded; ++row)
    screenCanvas.drawFastHLine(gridX, gridTop + row * cellHeight, gridWidth + 1, theme.dark);
  screenCanvas.setFont(FONT_BODY);
  screenCanvas.setTextDatum(middle_center);
  for (int day = 1; day <= monthLength; ++day) {
    int slot = firstWeekday + day - 1;
    int column = slot % 7, row = slot / 7;
    int cellX = gridX + column * cellWidth, cellY = gridTop + row * cellHeight;
    char dayText[3]; snprintf(dayText, sizeof(dayText), "%d", day);
    if (day == timeInfo.tm_mday) {
      screenCanvas.fillRoundRect(cellX + 1, cellY + 1, cellWidth - 1, cellHeight - 1, 3, theme.accent);
      screenCanvas.setTextColor(SLOT_BLACK);
    } else {
      bool weekend = column == 0 || column == 6;
      screenCanvas.setTextColor(day < timeInfo.tm_mday ? theme.dim : weekend ? theme.accent : theme.normal);
    }
    screenCanvas.drawString(dayText, cellX + cellWidth / 2, cellY + cellHeight / 2);
  }

  // side panel: elevated date card with accent top header band
  int panelX = gridX + 7 * cellWidth + 5, panelWidth = SCREEN_WIDTH - panelX - 3;
  int panelTop = contentTop + 2, panelH = CONTENT_BOTTOM - contentTop - 4;
  int panelCenterX = panelX + panelWidth / 2;
  screenCanvas.fillRoundRect(panelX, panelTop, panelWidth, panelH, 5, theme.dark);
  screenCanvas.drawRoundRect(panelX, panelTop, panelWidth, panelH, 5, theme.dim);
  screenCanvas.fillRoundRect(panelX + 1, panelTop + 1, panelWidth - 2, 17, 4, theme.accent);
  screenCanvas.fillRect(panelX + 1, panelTop + 12, panelWidth - 2, 6, theme.accent);
  screenCanvas.setFont(FONT_BODY);
  screenCanvas.setTextDatum(middle_center);
  screenCanvas.setTextColor(SLOT_BLACK);
  screenCanvas.drawString(String(weekdayNames[timeInfo.tm_wday]).substring(0, 3), panelCenterX, panelTop + 10);
  screenCanvas.setFont(&fonts::DejaVu40);
  screenCanvas.setTextDatum(middle_center);
  screenCanvas.setTextColor(theme.bright);
  char bigDay[3]; snprintf(bigDay, sizeof(bigDay), "%d", timeInfo.tm_mday);
  screenCanvas.drawString(bigDay, panelCenterX, panelTop + panelH / 2 + 2);
  screenCanvas.setFont(FONT_BODY);
  screenCanvas.setTextDatum(bottom_center);
  screenCanvas.setTextColor(theme.normal);
  char monthShort[4]; snprintf(monthShort, sizeof(monthShort), "%.3s", monthNames[timeInfo.tm_mon]);
  screenCanvas.drawString(monthShort, panelCenterX, CONTENT_BOTTOM - 16);
  screenCanvas.setFont(FONT_SMALL);
  screenCanvas.setTextColor(theme.info);
  screenCanvas.drawString(String(year), panelCenterX, CONTENT_BOTTOM - 6);
}

void drawGauge(int x, int y, int width, const char* label, int percent, const String& valueText) {
  percent = constrain(percent, 0, 100);
  uint16_t fillColor = percent < 20 ? theme.alert : percent < 45 ? theme.accent : theme.good;
  screenCanvas.fillRoundRect(x, y, width, 24, 4, theme.dark);
  screenCanvas.drawRoundRect(x, y, width, 24, 4, theme.dim);
  screenCanvas.setFont(FONT_SMALL);
  screenCanvas.setTextDatum(top_left);
  screenCanvas.setTextColor(theme.info);
  screenCanvas.drawString(label, x + 5, y + 3);
  screenCanvas.setTextDatum(top_right);
  screenCanvas.setTextColor(theme.normal);
  screenCanvas.drawString(valueText, x + width - 5, y + 3);
  int barX = x + 5, barY = y + 15, barW = width - 10;
  screenCanvas.fillRoundRect(barX, barY, barW, 5, 2, theme.background);
  int fillW = (barW - 2) * percent / 100;
  if (fillW > 0) screenCanvas.fillRoundRect(barX + 1, barY + 1, max(2, fillW), 3, 1, fillColor);
}

void drawStatusTab() {
  int contentTop = STATUS_BAR_HEIGHT + 15;
  int cardW = (SCREEN_WIDTH - 18) / 2;
  int leftX = 6, rightX = 12 + cardW;

  static int batteryPercent = 0, batteryMillivolts = 0;
  static uint32_t batteryReadMs = 0;
  if (!batteryReadMs || millis() - batteryReadMs > 2000) {
    batteryReadMs = millis();
    batteryPercent = M5Cardputer.Power.getBatteryLevel();
    batteryMillivolts = M5Cardputer.Power.getBatteryVoltage();
  }
  drawGauge(leftX, contentTop, cardW, "BATTERY", batteryPercent, String(batteryPercent) + "%");

  bool wifiUp = WiFi.status() == WL_CONNECTED;
  int signalPercent = wifiUp ? constrain(2 * (WiFi.RSSI() + 100), 0, 100) : 0;
  drawGauge(rightX, contentTop, cardW, "SIGNAL", signalPercent, wifiUp ? String(WiFi.RSSI()) + "dBm" : String("OFF"));

  uint32_t freeMemory = ESP.getFreeHeap(), totalMemory = ESP.getHeapSize();
  drawGauge(leftX, contentTop + 27, cardW, "MEM FREE", totalMemory ? (int)(100ULL * freeMemory / totalMemory) : 0, String(freeMemory / 1024) + "KB");

  if (sdCardMounted) {
    static uint64_t totalBytes = 0, usedBytes = 0;
    static uint32_t cardSpaceReadMs = 0;
    if (!cardSpaceReadMs || millis() - cardSpaceReadMs > 10000) { cardSpaceReadMs = millis(); totalBytes = SD.totalBytes(); usedBytes = SD.usedBytes(); }
    int freePercent = totalBytes ? (int)(100 - 100 * usedBytes / totalBytes) : 0;
    drawGauge(rightX, contentTop + 27, cardW, "SD FREE", freePercent, sdSizeText(totalBytes - usedBytes));
  } else {
    drawGauge(rightX, contentTop + 27, cardW, "SD CARD", 0, "NONE");
  }

  uint32_t uptimeSeconds = millis() / 1000;
  char uptimeText[24];
  snprintf(uptimeText, sizeof(uptimeText), "%lu:%02lu:%02lu", (unsigned long)(uptimeSeconds / 3600), (unsigned long)((uptimeSeconds / 60) % 60), (unsigned long)(uptimeSeconds % 60));

  int infoCardY = contentTop + 54;
  int infoCardH = CONTENT_BOTTOM - infoCardY - 1;
  screenCanvas.fillRoundRect(leftX, infoCardY, SCREEN_WIDTH - 12, max(36, infoCardH), 4, theme.dark);
  screenCanvas.drawRoundRect(leftX, infoCardY, SCREEN_WIDTH - 12, max(36, infoCardH), 4, theme.dim);
  int step = max(9, (infoCardH - 4) / 4);
  int lineY = infoCardY + 3;
  char voltageText[24], timeLeftText[24];
  batteryLeftText(batteryEstimate, M5Cardputer.Power.isCharging(), timeLeftText, sizeof(timeLeftText));
  snprintf(voltageText, sizeof(voltageText), "%d.%02dV %s", batteryMillivolts / 1000, (batteryMillivolts % 1000) / 10, timeLeftText);
  auto infoRow = [&](const char* k, const String& v) {
    screenCanvas.setFont(FONT_SMALL); screenCanvas.setTextDatum(top_left); screenCanvas.setTextColor(theme.info);
    screenCanvas.drawString(k, leftX + 6, lineY);
    screenCanvas.setTextDatum(top_right); screenCanvas.setTextColor(theme.normal);
    screenCanvas.drawString(fitTextToWidth(v, 152), SCREEN_WIDTH - 12, lineY);
    lineY += step;
  };
  infoRow("NET", wifiUp ? WiFi.SSID() : String("NOT CONNECTED"));
  infoRow("IP", wifiUp ? WiFi.localIP().toString() : String("-"));
  infoRow("UP", uptimeText);
  infoRow("PWR", voltageText);
}

// ---------------------------------------------------------------- SKY tab: sunrise, sunset, daylight arc, moon
#include "location_settings.h"
bool lookUpHomeLocation();   // app_weather.h: converts pending zip -> coordinates if set

void formatMinutesOfDay(int minutes, char* text, size_t capacity) {
  int hour = minutes / 60 % 24, minute = minutes % 60;
  if (use24HourClock) snprintf(text, capacity, "%02d:%02d", hour, minute);
  else snprintf(text, capacity, "%d:%02d%s", displayHour(hour), minute, hour < 12 ? "a" : "p");
}

void formatHoursAndMinutes(int minutes, char* text, size_t capacity) {
  if (minutes >= 60) snprintf(text, capacity, "%dh%02dm", minutes / 60, minutes % 60);
  else snprintf(text, capacity, "%dm", minutes);
}

// The moon as a disk: dark side dim, lit side one scanline at a time (the terminator is an ellipse).
void drawMoonDisk(int centerX, int centerY, int radius, const MoonState& moon) {
  screenCanvas.fillCircle(centerX, centerY, radius, theme.dark);
  if (moon.lit_fraction > 0.012) {
    double left_edge, right_edge;
    moonLitSpan(moon.lit_fraction, moon.waxing, &left_edge, &right_edge);
    for (int offset = -radius; offset <= radius; ++offset) {
      double half_width = sqrt((double)radius * radius - (double)offset * offset);
      int from_x = centerX + (int)floor(left_edge * half_width + 0.5), to_x = centerX + (int)floor(right_edge * half_width + 0.5);
      if (to_x >= from_x) screenCanvas.drawFastHLine(from_x, centerY + offset, to_x - from_x + 1, theme.normal);
    }
    // a few maria on the lit side (only where they fall on lit pixels' side of the disk)
    static const int8_t seas[3][3] = { { -6, -7, 5 }, { 4, -2, 4 }, { -3, 8, 3 } };
    for (const auto& sea : seas) {
      int sea_x = centerX + sea[0] * radius / 24, sea_y = centerY + sea[1] * radius / 24;
      double relative_x = (double)(sea_x - centerX) / radius;
      bool lit_here = relative_x >= left_edge * 0.85 && relative_x <= right_edge * 0.85;
      if (lit_here) screenCanvas.fillCircle(sea_x, sea_y, sea[2] * radius / 28, theme.dim);
    }
  }
  screenCanvas.drawCircle(centerX, centerY, radius, theme.dim);
}

int skyPreviewMinutes = -1;   // deckos:skytime (tests only): pretend it is this many minutes after midnight
struct SkyCache { int year = 0, month = 0, day = 0; float latitude = 0, longitude = 0; SunTimes today, yesterday; } skyCache;

void drawSkyTab() {
  loadHomeLocation();
  if (!homeLocationSet && pendingHomeZip.length() && WiFi.status() == WL_CONNECTED) resolvePendingHomeZipIfReady();
  struct tm local;
  int top = STATUS_BAR_HEIGHT + 14;
  if (!readLocalTime(local)) {
    screenCanvas.setFont(FONT_BODY); screenCanvas.setTextDatum(middle_center); screenCanvas.setTextColor(theme.dim);
    screenCanvas.drawString("NO TIME SIGNAL", SCREEN_WIDTH / 2, top + 40);
    return;
  }
  time_t now = time(nullptr);
  struct tm utc; gmtime_r(&now, &utc);
  struct tm utc_as_local = utc; utc_as_local.tm_isdst = local.tm_isdst;
  int offset_minutes = (int)((now - mktime(&utc_as_local)) / 60);   // local time minus UTC, east is positive

  int year = local.tm_year + 1900, month = local.tm_mon + 1, day = local.tm_mday;
  if (homeLocationSet && (skyCache.year != year || skyCache.month != month || skyCache.day != day || skyCache.latitude != homeLatitude || skyCache.longitude != homeLongitude)) {
    skyCache.year = year; skyCache.month = month; skyCache.day = day; skyCache.latitude = homeLatitude; skyCache.longitude = homeLongitude;
    skyCache.today = sunTimesForDate(year, month, day, homeLatitude, homeLongitude, SUN_ZENITH_CIVIL_TWILIGHT);
    skyCache.yesterday = sunTimesForDate(year, month, day - 1, homeLatitude, homeLongitude, SUN_ZENITH_CIVIL_TWILIGHT);
  }
  const SunTimes& sun = skyCache.today;
  double now_minutes = skyPreviewMinutes >= 0 ? skyPreviewMinutes : local.tm_hour * 60 + local.tm_min + local.tm_sec / 60.0;

  // ---- left: the sun's path over the day (or a prompt when location isn't set)
  const int arc_center_x = 62, horizon_y = 78, arc_radius = 49;
  const float arc_height_scale = 0.85f;
  screenCanvas.drawFastVLine(126, top + 2, 88, theme.dark);
  if (!homeLocationSet) {
    screenCanvas.setFont(FONT_SMALL);
    screenCanvas.setTextDatum(middle_center);
    screenCanvas.setTextColor(theme.accent);
    screenCanvas.drawString("LOCATION NOT SET", arc_center_x, top + 24);
    screenCanvas.setTextColor(theme.info);
    screenCanvas.drawString("Set zip or coords", arc_center_x, top + 40);
    screenCanvas.drawString("in Settings >", arc_center_x, top + 52);
    screenCanvas.drawString("GENERAL > LOCATION", arc_center_x, top + 64);
  } else {
  int sunrise_minutes = 0, sunset_minutes = 0;
  double progress = -1;
  if (sun.has_sunrise_and_sunset) {
    sunrise_minutes = localMinutesOfDay(sun.sunrise_utc_minutes, offset_minutes);
    sunset_minutes = localMinutesOfDay(sun.sunset_utc_minutes, offset_minutes);
    progress = daylightProgress(sunrise_minutes, sunset_minutes, now_minutes);
  } else if (sun.sun_stays_up) {
    progress = (now_minutes) / 1440.0;
  }
  bool sun_is_up = progress >= 0 && progress <= 1;
  for (int degrees = 0; degrees <= 180; degrees += 6) {
    float angle = degrees * 3.14159265f / 180.0f;
    int dot_x = arc_center_x - (int)(cosf(angle) * arc_radius), dot_y = horizon_y - (int)(sinf(angle) * arc_radius * arc_height_scale);
    bool already_passed = sun_is_up && degrees <= progress * 180.0;
    screenCanvas.fillRect(dot_x - (already_passed ? 1 : 0), dot_y - (already_passed ? 1 : 0), already_passed ? 3 : 2, already_passed ? 3 : 2, already_passed ? theme.accent : theme.dim);
  }
  screenCanvas.drawFastHLine(4, horizon_y, 116, theme.normal);
  screenCanvas.fillRect(4, horizon_y + 1, 116, 2, theme.dark);
  if (sun_is_up) {
    float angle = (float)progress * 3.14159265f;
    int sun_x = arc_center_x - (int)(cosf(angle) * arc_radius), sun_y = horizon_y - (int)(sinf(angle) * arc_radius * arc_height_scale);
    int ray_reach = 8 + (int)((millis() / 350) % 2);
    for (int ray = 0; ray < 8; ++ray) {
      float ray_angle = ray * 3.14159265f / 4.0f;
      screenCanvas.drawLine(sun_x + (int)(cosf(ray_angle) * 6), sun_y + (int)(sinf(ray_angle) * 6), sun_x + (int)(cosf(ray_angle) * ray_reach), sun_y + (int)(sinf(ray_angle) * ray_reach), theme.accent);
    }
    screenCanvas.fillCircle(sun_x, sun_y, 4, theme.accent);
    screenCanvas.drawCircle(sun_x, sun_y, 5, theme.bright);
  }
  screenCanvas.setFont(FONT_SMALL);
  screenCanvas.setTextDatum(middle_center);
  screenCanvas.setTextColor(theme.info);
  char middle_text[40] = "";
  const char* middle_label = nullptr;   // on its own line: together they run into the arc
  if (!sun.has_sunrise_and_sunset) snprintf(middle_text, sizeof(middle_text), "%s", sun.sun_stays_up ? "MIDNIGHT SUN" : "POLAR NIGHT");
  else if (sun_is_up) { char left_text[12]; formatHoursAndMinutes((int)(sunset_minutes - now_minutes + (sunset_minutes < now_minutes ? 1440 : 0)), left_text, sizeof(left_text)); snprintf(middle_text, sizeof(middle_text), "%s", left_text); middle_label = "DUSK IN"; }
  else { char left_text[12]; int until_sunrise = (int)(sunrise_minutes - now_minutes); if (until_sunrise < 0) until_sunrise += 1440; formatHoursAndMinutes(until_sunrise, left_text, sizeof(left_text)); snprintf(middle_text, sizeof(middle_text), "%s", left_text); middle_label = "DAWN IN"; }
  if (middle_label) screenCanvas.drawString(middle_label, arc_center_x, horizon_y - 22);
  screenCanvas.drawString(middle_text, arc_center_x, horizon_y - (middle_label ? 11 : 17));

  if (sun.has_sunrise_and_sunset) {
    char rise_text[12], set_text[12];
    formatMinutesOfDay(sunrise_minutes, rise_text, sizeof(rise_text));
    formatMinutesOfDay(sunset_minutes, set_text, sizeof(set_text));
    screenCanvas.setFont(FONT_BODY);
    screenCanvas.setTextColor(theme.accent);
    screenCanvas.setTextDatum(top_left);   screenCanvas.drawString(rise_text, 6, horizon_y + 5);
    screenCanvas.setTextDatum(top_right);  screenCanvas.drawString(set_text, 120, horizon_y + 5);
    screenCanvas.setFont(FONT_SMALL);
    screenCanvas.setTextColor(theme.dim);
    screenCanvas.setTextDatum(top_left);   screenCanvas.drawString("DAWN", 6, horizon_y + 18);
    screenCanvas.setTextDatum(top_right);  screenCanvas.drawString("DUSK", 120, horizon_y + 18);
  }
  char day_line[48];
  int day_minutes = (int)(sun.day_length_minutes + 0.5);
  char length_text[12]; snprintf(length_text, sizeof(length_text), "%dh%02dm", day_minutes / 60, day_minutes % 60);
  int change_seconds = (int)floor((sun.day_length_minutes - skyCache.yesterday.day_length_minutes) * 60 + 0.5);
  int change_size = change_seconds < 0 ? -change_seconds : change_seconds;
  char change_text[16];
  if (change_size >= 60) snprintf(change_text, sizeof(change_text), "%c%dm%02ds", change_seconds < 0 ? '-' : '+', change_size / 60, change_size % 60);
  else snprintf(change_text, sizeof(change_text), "%c%ds", change_seconds < 0 ? '-' : '+', change_size);
  snprintf(day_line, sizeof(day_line), "DAY %s  %s", length_text, change_text);
  screenCanvas.setTextColor(theme.normal);
  screenCanvas.setFont(FONT_SMALL);
  screenCanvas.setTextDatum(top_center);
  screenCanvas.drawString(fitTextToWidth(day_line, 118), arc_center_x, CONTENT_BOTTOM - 9);
  }   // end if (homeLocationSet)

  // ---- right: the moon
  struct tm utc_clock = utc;
  double julian_day = julianDayAtMidnightUtc(utc_clock.tm_year + 1900, utc_clock.tm_mon + 1, utc_clock.tm_mday) + (utc_clock.tm_hour * 3600 + utc_clock.tm_min * 60 + utc_clock.tm_sec) / 86400.0;
  MoonState moon = moonAtJulianDay(julian_day);
  const int moon_x = 184, moon_y = top + 29, moon_radius = 22;
  // stars: a fixed little sky that twinkles
  for (int star = 0; star < 9; ++star) {
    int star_x = 134 + (star * 37 + 11) % 100, star_y = top + 3 + (star * 53 + 7) % 62;
    int dx = star_x - moon_x, dy = star_y - moon_y;
    if (dx * dx + dy * dy < (moon_radius + 5) * (moon_radius + 5)) continue;
    bool bright_now = ((millis() / 500) + star * 3) % 7 == 0;
    screenCanvas.drawPixel(star_x, star_y, bright_now ? theme.bright : theme.dim);
    if (bright_now) { screenCanvas.drawPixel(star_x - 1, star_y, theme.dim); screenCanvas.drawPixel(star_x + 1, star_y, theme.dim); }
  }
  drawMoonDisk(moon_x, moon_y, moon_radius, moon);
  screenCanvas.setFont(FONT_SMALL);
  screenCanvas.setTextDatum(top_center);
  screenCanvas.setTextColor(theme.accent);
  screenCanvas.drawString(fitTextToWidth(moonPhaseText(moon.phase_name), 112), moon_x, moon_y + moon_radius + 5);
  char lit_text[24]; snprintf(lit_text, sizeof(lit_text), "%d%% LIT", (int)floor(moon.lit_fraction * 100 + 0.5));
  screenCanvas.setFont(FONT_BODY);
  screenCanvas.setTextColor(theme.normal);
  screenCanvas.drawString(lit_text, moon_x, moon_y + moon_radius + 16);
  screenCanvas.setFont(FONT_SMALL);
  double days_to_next = moonDaysUntil(moon, moon.waxing ? 180 : 0);
  int whole_days = (int)floor(days_to_next + 0.5);
  char next_text[32];
  if (whole_days <= 0) snprintf(next_text, sizeof(next_text), "%s TODAY", moon.waxing ? "FULL" : "NEW");
  else snprintf(next_text, sizeof(next_text), "%s IN %d DAY%s", moon.waxing ? "FULL" : "NEW", whole_days, whole_days == 1 ? "" : "S");
  screenCanvas.setTextColor(theme.dim);
  screenCanvas.drawString(fitTextToWidth(next_text, 110), moon_x, CONTENT_BOTTOM - 9);
}

void runClockApp() {
  settingsStore.begin("dg_core", true);
  int activeTab = constrain((int)settingsStore.getUChar("clockTab", 0), 0, CLOCK_TAB_COUNT - 1);   // the last tab used
  settingsStore.end();
  int openedOnTab = activeTab;
  auto rememberTab = [&]() {
    freeTodaySummary();
    if (activeTab == openedOnTab) return;
    settingsStore.begin("dg_core", false); settingsStore.putUChar("clockTab", (uint8_t)activeTab); settingsStore.end();
  };
  for (;;) {
    M5Cardputer.update();
    serviceNetwork();
    KeyPress press = readNavigationKey();
    if (press.any) {
      if (press.left)  activeTab = (activeTab + CLOCK_TAB_COUNT - 1) % CLOCK_TAB_COUNT;
      if (press.right || press.tab) activeTab = (activeTab + 1) % CLOCK_TAB_COUNT;
      if (press.typedCharacter >= '1' && press.typedCharacter <= '0' + CLOCK_TAB_COUNT) activeTab = press.typedCharacter - '1';
      if (press.back) { rememberTab(); applyTheme(selectedPhosphorColor); return; }   // the time tab borrowed SLOT_INK
    }
    clearScreen();
    if (activeTab != 1 && activeTab != 3 && activeTab != 4) drawBackgroundGrid(STATUS_BAR_HEIGHT + 13, CONTENT_BOTTOM);
    drawStatusBar("CLOCK");
    drawClockTabs(activeTab);
    if (activeTab == 0) drawTimeTab();
    else { applyTheme(selectedPhosphorColor); if (activeTab == 1) drawCalendarTab(); }
    if (activeTab == 2) drawStatusTab();
    if (activeTab == 3) drawSkyTab();
    if (activeTab == 4) drawTodayTab();
    drawHintBar(",/ or 1-5 switch tab   DEL back");
    presentFrame();
    waitForNextFrame();   // paces to ~25 ms a frame instead of a fixed delay after it
  }
}
