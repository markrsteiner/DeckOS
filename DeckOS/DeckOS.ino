// =====================================================================
//  DeckOS for M5Stack Cardputer and Cardputer ADV
//  Internet radio with oscilloscope, podcasts, music, weather, retro clock,
//  stopwatch/timer, markdown notes, voice recorder, and an iPhone
//  notification pager. Everything saves under /deckos on the SD card.
//
//  Build: run build.bat. It installs the exact tools and libraries (ESP32 boards 3.3.7,
//  M5Cardputer, M5Unified, M5GFX) and picks the board and the default_8MB partition
//  scheme, which has the two slots that Wi-Fi updates need. See README.md.
// =====================================================================
#include "core.h"
#include "deckos_network.h"
#include "audio_output.h"
#include "deckos_audio_engine.h"   // DeckOS's own audio engine
#include "app_radio.h"
#include "app_clock.h"
#include "app_notes.h"
#include "app_recorder.h"
#include "app_settings.h"
#include "app_timers.h"
#include "app_weather.h"
#include "app_podcasts.h"
#include "app_music.h"
#include "background_alerts.h"
#include "app_alarm.h"
#include "app_pomodoro.h"
#include "app_metronome.h"
#include "app_countdowns.h"
#include "app_calendar.h"
#include "app_share.h"
#include "app_pager.h"
#include "app_briefings.h"
#include "app_scores.h"
#include "app_remote.h"
#include "app_grocery.h"
#include "app_planes.h"
#include "app_sleep_sounds.h"
#include "app_games.h"
#include "app_tutorial.h"
#include "app_ota.h"
#include "location_settings.h"
#include "menu_city.h"
#include "app_tempo_trainer.h"   // METRONOME > TRAINER (Tab)
#include "app_voice_note.h"   // hold OPT anywhere: voice note to the phone
#include "app_today.h"     // CLOCK > TODAY reads what Weather, Scores, Calendar and Days Until saved
#include "deep_sleep.h"   // G0 hold and idle deep sleep
#include "crash_report.h"
#ifdef DECKOS_TEST_BUILD   // "build.bat test" only, see serial_commands.h
#include "engine_selftests.h"   // on-device audio self-tests for the PC (run_tests.py --device)
#endif

enum AppIndex { APP_RADIO = 0, APP_PODCASTS, APP_MUSIC, APP_WEATHER, APP_CLOCK, APP_TIMERS, APP_NOTES, APP_RECORDER, APP_PAGER, APP_SETTINGS, APP_ALARM, APP_POMODORO, APP_METRONOME, APP_COUNTDOWNS, APP_HEADLINES, APP_SCORES, APP_REMOTE, APP_GROCERY, APP_PLANES, APP_SLEEP_SOUNDS, APP_GAMES, APP_TUTORIAL, APP_COUNT };
enum BootResult : uint8_t { BOOT_BAD, BOOT_GOOD, BOOT_LATER };   // the boot screen: a missing Wi-Fi setup is nothing wrong, so it is gray, not red
const char* appNames[APP_COUNT]    = { "RADIO", "PODCASTS", "MUSIC", "WEATHER", "CLOCK", "TIMERS", "NOTES", "RECORDER", "PAGER", "SETTINGS", "ALARM", "POMODORO", "METRONOME", "DAYS UNTIL", "HEADLINES", "SCORES", "IR REMOTE", "GROCERY", "PLANES", "SLEEP SOUNDS", "GAMES", "WHAT IS THIS?" };
const char* appSubtitles[APP_COUNT] = { "Stations near and far", "Shows, saved to SD", "MP3s on the SD card", "Now, hourly, 5 days", "Time and date",
                                        "Stopwatch and timer", "Markdown on SD", "Voice memos", "iPhone notifications", "Wi-Fi, color, sound", "Daily alarm", "Work and breaks", "Tempo and accents", "Countdowns on SD", "World news briefing", "Yesterday and today", "TVs and appliances", "Buy, skip, or add", "Radar, departures, ATC", "Rain, ocean, fan, noise", "8 arcade, board, casino", "Start here" };
#ifdef DECKOS_TEST_BUILD
#include "ui_test_commands.h"   // deckos:keys / expect / screen: the PC drives the screens
#endif

// Pick unique keys so the shortcuts still work when the menu grows.
static constexpr char appShortcuts[] = "RPMWCTNVGSAOBDHKIFJZYQ";
static_assert(sizeof(appShortcuts) == APP_COUNT + 1, "Every app needs a menu shortcut");

// ---------------------------------------------------------------- icons
// Simple line-art icons, drawn at any size. "size" is the icon's width in pixels.
// When isFocused is true (front carousel slot), secondary accents add crisp multi-tone depth.
void drawAppIcon(int app, int centerX, int centerY, int size, uint16_t lineColor, uint16_t fillColor, bool isFocused = false) {
  float unit = size / 48.0f;
  auto u = [&](float value) { return (int)(value * unit); };
  uint16_t accentColor = isFocused ? theme.accent : lineColor;
  uint16_t infoColor   = isFocused ? theme.info   : lineColor;
  uint16_t goodColor   = isFocused ? theme.good   : lineColor;
  uint16_t alertColor  = isFocused ? theme.alert  : lineColor;
  switch (app) {
    case APP_RADIO: {
      int left = centerX - u(22), top = centerY - u(12), width = u(44), height = u(28);
      screenCanvas.drawLine(left + u(8), top, left + u(30), top - u(14), lineColor);          // antenna
      screenCanvas.fillCircle(left + u(30), top - u(14), max(1, u(2)), accentColor);
      screenCanvas.fillRoundRect(left, top, width, height, u(4), fillColor);
      screenCanvas.drawRoundRect(left, top, width, height, u(4), lineColor);
      screenCanvas.drawCircle(left + u(13), top + u(14), u(8), lineColor);                    // speaker
      screenCanvas.drawCircle(left + u(13), top + u(14), u(4), infoColor);
      screenCanvas.fillCircle(left + u(13), top + u(14), max(1, u(1)), infoColor);
      for (int line = 0; line < 3; ++line) screenCanvas.drawFastHLine(left + u(26), top + u(7) + line * u(5), u(13), isFocused ? theme.dim : lineColor);  // dial
      screenCanvas.drawFastVLine(left + u(32), top + u(5), u(14), accentColor);
      if (isFocused) screenCanvas.fillCircle(left + u(32), top + u(5), 1, accentColor);
      break;
    }
    case APP_COUNTDOWNS: {
      int left = centerX - u(19), top = centerY - u(17), width = u(38), height = u(34);
      screenCanvas.fillRoundRect(left, top, width, height, u(4), fillColor);
      if (isFocused) screenCanvas.fillRoundRect(left + 1, top + 1, width - 2, u(9), u(3), accentColor);
      screenCanvas.drawRoundRect(left, top, width, height, u(4), lineColor);
      screenCanvas.drawFastHLine(left + 1, top + u(10), width - 2, lineColor);
      screenCanvas.drawFastVLine(centerX - u(9), top - u(3), u(6), lineColor);
      screenCanvas.drawFastVLine(centerX + u(9), top - u(3), u(6), lineColor);
      for (int row = 0; row < 2; ++row)
        for (int col = -1; col <= 1; ++col)
          screenCanvas.fillCircle(centerX + u(col * 9), centerY + u(row * 9 + 1), max(1, u(2)), (row == 1 && col == 0) ? accentColor : infoColor);
      break;
    }
    case APP_ALARM: {
      // Twin-bell alarm clock (distinct from Clock)
      int radius = u(16), faceY = centerY + u(3);
      screenCanvas.fillCircle(centerX - u(14), faceY - u(14), max(2, u(6)), accentColor);
      screenCanvas.fillCircle(centerX + u(14), faceY - u(14), max(2, u(6)), accentColor);
      screenCanvas.drawCircle(centerX - u(14), faceY - u(14), max(2, u(6)), lineColor);
      screenCanvas.drawCircle(centerX + u(14), faceY - u(14), max(2, u(6)), lineColor);
      screenCanvas.drawLine(centerX - u(10), faceY + u(14), centerX - u(14), faceY + u(19), lineColor);
      screenCanvas.drawLine(centerX + u(10), faceY + u(14), centerX + u(14), faceY + u(19), lineColor);
      screenCanvas.drawFastHLine(centerX - u(5), faceY - radius - u(3), u(10), lineColor);
      screenCanvas.drawFastVLine(centerX, faceY - radius - u(3), u(3), lineColor);
      screenCanvas.fillCircle(centerX, faceY, radius, fillColor);
      screenCanvas.drawCircle(centerX, faceY, radius, lineColor);
      screenCanvas.drawCircle(centerX, faceY, radius - 1, lineColor);
      drawThickLine(centerX, faceY, centerX - u(6), faceY - u(7), size > 40 ? 2 : 1, accentColor);
      drawThickLine(centerX, faceY, centerX + u(8), faceY - u(3), size > 40 ? 2 : 1, lineColor);
      screenCanvas.fillCircle(centerX, faceY, max(1, u(2)), accentColor);
      break;
    }
    case APP_CLOCK: {
      int radius = u(20);
      screenCanvas.fillCircle(centerX, centerY, radius, fillColor);
      screenCanvas.drawCircle(centerX, centerY, radius, lineColor);
      screenCanvas.drawCircle(centerX, centerY, radius - 1, lineColor);
      for (int tick = 0; tick < 12; ++tick) {
        float angle = tick * PI / 6;
        int inner = radius - (tick % 3 == 0 ? u(6) : u(3));
        screenCanvas.drawLine(centerX + cos(angle) * inner, centerY + sin(angle) * inner, centerX + cos(angle) * (radius - 2), centerY + sin(angle) * (radius - 2), tick % 3 == 0 ? infoColor : lineColor);
      }
      struct tm now; float hourAngle = -PI / 2 + PI / 3, minuteAngle = -PI / 2 + PI * 1.2f;
      if (readLocalTime(now)) {
        minuteAngle = -PI / 2 + now.tm_min * PI / 30;
        hourAngle = -PI / 2 + ((now.tm_hour % 12) + now.tm_min / 60.0f) * PI / 6;
      }
      drawThickLine(centerX, centerY, centerX + cos(hourAngle) * u(10), centerY + sin(hourAngle) * u(10), size > 40 ? 3 : 1, accentColor);
      drawThickLine(centerX, centerY, centerX + cos(minuteAngle) * u(15), centerY + sin(minuteAngle) * u(15), 1, lineColor);
      screenCanvas.fillCircle(centerX, centerY, max(1, u(2)), accentColor);
      break;
    }
    case APP_NOTES: {
      int left = centerX - u(15), top = centerY - u(20), width = u(30), height = u(40), fold = u(9);
      screenCanvas.fillRect(left, top, width, height, fillColor);
      screenCanvas.drawLine(left, top, left + width - fold, top, lineColor);
      screenCanvas.drawLine(left + width - fold, top, left + width, top + fold, lineColor);
      screenCanvas.drawLine(left + width, top + fold, left + width, top + height, lineColor);
      screenCanvas.drawLine(left + width, top + height, left, top + height, lineColor);
      screenCanvas.drawLine(left, top + height, left, top, lineColor);
      screenCanvas.drawLine(left + width - fold, top, left + width - fold, top + fold, lineColor);
      screenCanvas.drawLine(left + width - fold, top + fold, left + width, top + fold, lineColor);
      screenCanvas.drawFastHLine(left + u(5), top + u(8), u(10), accentColor);
      for (int line = 0; line < 4; ++line) screenCanvas.drawFastHLine(left + u(5), top + u(16) + line * u(6), width - u(10), isFocused ? infoColor : lineColor);
      drawThickLine(left + width + u(2), top + u(22), left + width - u(12), top + height + u(6), size > 40 ? 3 : 1, accentColor);
      break;
    }
    case APP_RECORDER: {
      int capsuleWidth = u(16), capsuleHeight = u(26);
      screenCanvas.fillRoundRect(centerX - capsuleWidth / 2, centerY - u(22), capsuleWidth, capsuleHeight, capsuleWidth / 2, fillColor);
      screenCanvas.drawRoundRect(centerX - capsuleWidth / 2, centerY - u(22), capsuleWidth, capsuleHeight, capsuleWidth / 2, lineColor);
      for (int line = 0; line < 3; ++line) screenCanvas.drawFastHLine(centerX - u(4), centerY - u(16) + line * u(5), u(8), infoColor);
      screenCanvas.drawArc(centerX, centerY - u(6), u(14), u(12), 0, 180, lineColor);
      screenCanvas.drawFastVLine(centerX, centerY + u(8), u(8), lineColor);
      screenCanvas.drawFastHLine(centerX - u(9), centerY + u(16), u(18), lineColor);
      screenCanvas.fillCircle(centerX + u(18), centerY - u(18), max(1, u(4)), alertColor);
      break;
    }
    case APP_PODCASTS: {
      screenCanvas.fillCircle(centerX, centerY - u(4), u(7), fillColor);
      screenCanvas.drawCircle(centerX, centerY - u(4), u(7), lineColor);
      screenCanvas.fillCircle(centerX, centerY - u(4), max(1, u(3)), accentColor);
      drawThickLine(centerX, centerY + u(3), centerX, centerY + u(16), size > 40 ? 3 : 1, lineColor);
      screenCanvas.drawFastHLine(centerX - u(8), centerY + u(17), u(16), lineColor);
      for (int wave = 1; wave <= 2; ++wave) {
        uint16_t waveColor = wave == 1 ? infoColor : lineColor;
        screenCanvas.drawArc(centerX, centerY - u(4), u(10 + wave * 5), u(9 + wave * 5), 130, 230, waveColor);
        screenCanvas.drawArc(centerX, centerY - u(4), u(10 + wave * 5), u(9 + wave * 5), 310, 410, waveColor);
      }
      break;
    }
    case APP_MUSIC: {
      int leftStemX = centerX - u(10), rightStemX = centerX + u(12);
      screenCanvas.fillEllipse(leftStemX - u(5), centerY + u(12), u(7), u(5), isFocused ? accentColor : fillColor);
      screenCanvas.drawEllipse(leftStemX - u(5), centerY + u(12), u(7), u(5), lineColor);
      screenCanvas.fillEllipse(rightStemX - u(5), centerY + u(8), u(7), u(5), isFocused ? accentColor : fillColor);
      screenCanvas.drawEllipse(rightStemX - u(5), centerY + u(8), u(7), u(5), lineColor);
      drawThickLine(leftStemX + u(1), centerY + u(12), leftStemX + u(1), centerY - u(14), size > 40 ? 3 : 1, lineColor);
      drawThickLine(rightStemX + u(1), centerY + u(8), rightStemX + u(1), centerY - u(18), size > 40 ? 3 : 1, lineColor);
      drawThickLine(leftStemX + u(1), centerY - u(14), rightStemX + u(1), centerY - u(18), size > 40 ? 5 : 2, infoColor);
      break;
    }
    case APP_WEATHER: {
      int sunX = centerX + u(8), sunY = centerY - u(8);
      for (int ray = 0; ray < 8; ++ray) {
        float angle = ray * PI / 4;
        screenCanvas.drawLine(sunX + cos(angle) * u(10), sunY + sin(angle) * u(10), sunX + cos(angle) * u(15), sunY + sin(angle) * u(15), accentColor);
      }
      screenCanvas.fillCircle(sunX, sunY, u(8), isFocused ? accentColor : fillColor);
      screenCanvas.drawCircle(sunX, sunY, u(8), accentColor);
      int cloudX = centerX - u(4), cloudY = centerY + u(7);
      screenCanvas.fillCircle(cloudX - u(10), cloudY, u(7), lineColor);
      screenCanvas.fillCircle(cloudX + u(1), cloudY - u(5), u(10), lineColor);
      screenCanvas.fillCircle(cloudX + u(12), cloudY + u(1), u(6), lineColor);
      screenCanvas.fillRect(cloudX - u(10), cloudY, u(22), u(7), lineColor);
      screenCanvas.fillCircle(cloudX - u(10), cloudY, u(7) - 1, fillColor);
      screenCanvas.fillCircle(cloudX + u(1), cloudY - u(5), u(10) - 1, fillColor);
      screenCanvas.fillCircle(cloudX + u(12), cloudY + u(1), u(6) - 1, fillColor);
      screenCanvas.fillRect(cloudX - u(10), cloudY, u(22), u(7) - 1, fillColor);
      break;
    }
    case APP_METRONOME: {
      screenCanvas.fillTriangle(centerX - u(18), centerY + u(19), centerX + u(18), centerY + u(19), centerX, centerY - u(19), fillColor);
      screenCanvas.drawTriangle(centerX - u(18), centerY + u(19), centerX + u(18), centerY + u(19), centerX, centerY - u(19), lineColor);
      screenCanvas.drawLine(centerX, centerY + u(12), centerX + u(13), centerY - u(14), accentColor);
      screenCanvas.fillCircle(centerX + u(8), centerY - u(4), max(1, u(3)), accentColor);
      break;
    }
    case APP_POMODORO: {
      // Focus-ring tomato timer (distinct from Stopwatch)
      int radius = u(17);
      screenCanvas.fillCircle(centerX, centerY + u(2), radius, fillColor);
      if (isFocused) screenCanvas.fillArc(centerX, centerY + u(2), radius - u(4), radius, -90, 180, alertColor);
      screenCanvas.drawCircle(centerX, centerY + u(2), radius, lineColor);
      screenCanvas.fillTriangle(centerX - u(7), centerY - u(15), centerX + u(7), centerY - u(15), centerX, centerY - u(9), goodColor);
      screenCanvas.drawFastVLine(centerX, centerY - u(20), u(6), goodColor);
      screenCanvas.fillCircle(centerX, centerY + u(2), max(1, u(2)), accentColor);
      screenCanvas.drawLine(centerX, centerY + u(2), centerX, centerY - u(7), accentColor);
      break;
    }
    case APP_TIMERS: {
      int radius = u(17);
      screenCanvas.fillRect(centerX - u(3), centerY - radius - u(7), u(7), u(5), lineColor);
      drawThickLine(centerX + u(13), centerY - u(13), centerX + u(17), centerY - u(17), size > 40 ? 3 : 1, accentColor);
      screenCanvas.fillCircle(centerX, centerY + u(2), radius, fillColor);
      screenCanvas.drawCircle(centerX, centerY + u(2), radius, lineColor);
      screenCanvas.drawCircle(centerX, centerY + u(2), radius - 1, lineColor);
      for (int tick = 0; tick < 4; ++tick) {
        float angle = tick * PI / 2;
        screenCanvas.drawLine(centerX + cos(angle) * (radius - u(5)), centerY + u(2) + sin(angle) * (radius - u(5)), centerX + cos(angle) * (radius - 2), centerY + u(2) + sin(angle) * (radius - 2), infoColor);
      }
      float handAngle = -PI / 2 + (millis() % 4000) * 2 * PI / 4000.0f;
      drawThickLine(centerX, centerY + u(2), centerX + cos(handAngle) * u(12), centerY + u(2) + sin(handAngle) * u(12), size > 40 ? 2 : 1, alertColor);
      screenCanvas.fillCircle(centerX, centerY + u(2), max(1, u(2)), lineColor);
      break;
    }
    case APP_PAGER: {
      int left = centerX - u(16), top = centerY - u(11), width = u(32), height = u(24);
      screenCanvas.fillRoundRect(left, top, width, height, u(4), fillColor);
      screenCanvas.drawRoundRect(left, top, width, height, u(4), lineColor);
      screenCanvas.fillRect(left + u(4), top + u(4), width - u(8), u(9), isFocused ? theme.background : fillColor);
      screenCanvas.drawRect(left + u(4), top + u(4), width - u(8), u(9), infoColor);
      screenCanvas.drawFastHLine(left + u(7), top + u(8), u(12), goodColor);
      for (int button = 0; button < 3; ++button) screenCanvas.fillRect(left + u(6) + button * u(8), top + u(17), u(4), u(3), button == 0 ? accentColor : lineColor);
      bool buzz = (millis() / 300) % 2;
      for (int side = -1; side <= 1; side += 2) {
        int arcX = centerX + side * u(21);
        screenCanvas.drawFastVLine(arcX, centerY - u(6), u(10), buzz ? accentColor : fillColor);
        screenCanvas.drawFastVLine(arcX + side * u(4), centerY - u(9), u(16), buzz ? fillColor : accentColor);
      }
      break;
    }
    case APP_SETTINGS: {
      int outer = u(19), inner = u(14);
      for (int tooth = 0; tooth < 8; ++tooth) {
        float angle = tooth * PI / 4;
        drawThickLine(centerX + cos(angle) * inner, centerY + sin(angle) * inner, centerX + cos(angle) * outer, centerY + sin(angle) * outer, size > 40 ? 5 : 3, lineColor);
      }
      screenCanvas.fillCircle(centerX, centerY, inner, fillColor);
      screenCanvas.drawCircle(centerX, centerY, inner, lineColor);
      screenCanvas.drawCircle(centerX, centerY, u(6), accentColor);
      break;
    }
    case APP_HEADLINES: {
      int x = centerX - u(17), y = centerY - u(18);
      screenCanvas.fillRoundRect(x, y, u(35), u(36), u(3), fillColor);
      screenCanvas.drawRoundRect(x, y, u(35), u(36), u(3), lineColor);
      screenCanvas.fillRect(x + u(5), y + u(5), u(24), u(4), accentColor);
      screenCanvas.drawRect(x + u(5), y + u(14), u(10), u(12), infoColor);
      for (int row = 0; row < 3; ++row) screenCanvas.drawFastHLine(x + u(19), y + u(15 + row * 5), u(10), lineColor);
      screenCanvas.drawFastHLine(x + u(5), y + u(30), u(24), isFocused ? theme.dim : lineColor);
      break;
    }
    case APP_TUTORIAL: {
      // Friendly mini Cardputer with a "?" spark
      int tx = centerX - u(20), ty = centerY - u(14), tw = u(40), th = u(28);
      screenCanvas.fillRoundRect(tx, ty, tw, th, u(4), fillColor);
      screenCanvas.drawRoundRect(tx, ty, tw, th, u(4), lineColor);
      screenCanvas.fillRoundRect(tx + u(4), ty + u(4), tw - u(8), u(13), u(2), isFocused ? theme.background : fillColor);
      screenCanvas.drawRoundRect(tx + u(4), ty + u(4), tw - u(8), u(13), u(2), infoColor);
      screenCanvas.setFont(FONT_SMALL);
      screenCanvas.setTextDatum(middle_center);
      screenCanvas.setTextColor(accentColor);
      screenCanvas.drawString("?", centerX, ty + u(11));
      for (int c = 0; c < 6; ++c)
        screenCanvas.fillRect(tx + u(5) + c * u(5), ty + u(20), max(1, u(3)), max(1, u(2)), lineColor);
      break;
    }
    case APP_REMOTE: {
      int rx = centerX - u(9), ry = centerY - u(9), rw = u(18), rh = u(29);
      screenCanvas.fillRoundRect(rx, ry, rw, rh, u(4), fillColor);
      screenCanvas.drawRoundRect(rx, ry, rw, rh, u(4), lineColor);
      screenCanvas.fillCircle(centerX - u(3), ry + u(6), max(1, u(2)), alertColor);
      screenCanvas.drawFastHLine(centerX - u(4), ry + u(16), u(9), infoColor);
      screenCanvas.drawFastVLine(centerX, ry + u(12), u(9), infoColor);
      screenCanvas.drawArc(centerX, ry - u(1), u(6), u(5), 210, 330, accentColor);
      screenCanvas.drawArc(centerX, ry - u(1), u(11), u(10), 215, 325, infoColor);
      break;
    }
    case APP_SLEEP_SOUNDS: {
      screenCanvas.fillCircle(centerX - u(4), centerY + u(2), u(17), isFocused ? accentColor : lineColor);
      screenCanvas.fillCircle(centerX + u(5), centerY - u(5), u(15), fillColor);
      screenCanvas.drawLine(centerX + u(10), centerY - u(18), centerX + u(18), centerY - u(18), infoColor);
      screenCanvas.drawLine(centerX + u(18), centerY - u(18), centerX + u(10), centerY - u(10), infoColor);
      screenCanvas.drawLine(centerX + u(10), centerY - u(10), centerX + u(18), centerY - u(10), infoColor);
      screenCanvas.drawLine(centerX + u(15), centerY - u(4), centerX + u(20), centerY - u(4), infoColor);
      screenCanvas.drawLine(centerX + u(20), centerY - u(4), centerX + u(15), centerY + u(1), infoColor);
      screenCanvas.drawLine(centerX + u(15), centerY + u(1), centerX + u(20), centerY + u(1), infoColor);
      break;
    }
    case APP_PLANES: {
      screenCanvas.drawCircle(centerX, centerY, u(21), isFocused ? theme.dim : fillColor);
      if (isFocused) screenCanvas.drawCircle(centerX, centerY, u(11), theme.dim);
      screenCanvas.fillRoundRect(centerX - u(3), centerY - u(20), u(6), u(38), u(3), lineColor);
      screenCanvas.fillTriangle(centerX - u(2), centerY - u(5), centerX - u(20), centerY + u(6), centerX - u(2), centerY + u(3), infoColor);
      screenCanvas.fillTriangle(centerX + u(2), centerY - u(5), centerX + u(20), centerY + u(6), centerX + u(2), centerY + u(3), infoColor);
      screenCanvas.fillTriangle(centerX - u(2), centerY + u(12), centerX - u(9), centerY + u(18), centerX - u(2), centerY + u(17), accentColor);
      screenCanvas.fillTriangle(centerX + u(2), centerY + u(12), centerX + u(9), centerY + u(18), centerX + u(2), centerY + u(17), accentColor);
      break;
    }
    case APP_GROCERY: {
      screenCanvas.drawArc(centerX, centerY - u(2), u(17), u(15), 180, 360, lineColor);
      screenCanvas.fillRoundRect(centerX - u(22), centerY - u(3), u(44), u(6), u(2), isFocused ? accentColor : lineColor);
      screenCanvas.fillTriangle(centerX - u(19), centerY + u(3), centerX + u(19), centerY + u(3), centerX - u(14), centerY + u(21), fillColor);
      screenCanvas.fillTriangle(centerX + u(19), centerY + u(3), centerX + u(14), centerY + u(21), centerX - u(14), centerY + u(21), fillColor);
      screenCanvas.drawLine(centerX - u(19), centerY + u(3), centerX - u(14), centerY + u(21), lineColor);
      screenCanvas.drawLine(centerX + u(19), centerY + u(3), centerX + u(14), centerY + u(21), lineColor);
      screenCanvas.drawFastHLine(centerX - u(14), centerY + u(21), u(28), lineColor);
      drawThickLine(centerX - u(7), centerY + u(10), centerX - u(2), centerY + u(16), size > 40 ? 2 : 1, goodColor);
      drawThickLine(centerX - u(2), centerY + u(16), centerX + u(8), centerY + u(7), size > 40 ? 2 : 1, goodColor);
      break;
    }
    case APP_SCORES: {
      int x = centerX - u(21), y = centerY - u(14);
      screenCanvas.fillRoundRect(x, y, u(42), u(28), u(3), fillColor);
      screenCanvas.drawRoundRect(x, y, u(42), u(28), u(3), lineColor);
      screenCanvas.drawFastVLine(centerX, y + u(5), u(18), accentColor);
      for (int side = 0; side < 2; ++side) {
        int digit = x + u(6 + side * 21);
        screenCanvas.drawRect(digit, y + u(7), u(8), u(14), side ? infoColor : goodColor);
        if (side) screenCanvas.drawFastHLine(digit, y + u(13), u(8), infoColor);
      }
      break;
    }
    case APP_GAMES: {
      // Multi-tone retro controller/gamepad icon
      int gx = centerX - u(22), gy = centerY - u(12), gw = u(44), gh = u(24);
      screenCanvas.fillRoundRect(gx, gy, gw, gh, u(10), fillColor);
      screenCanvas.drawRoundRect(gx, gy, gw, gh, u(10), lineColor);
      // D-pad on left
      int dx = centerX - u(11), dy = centerY;
      screenCanvas.fillRect(dx - u(5), dy - u(2), u(11), u(4), infoColor);
      screenCanvas.fillRect(dx - u(2), dy - u(5), u(4), u(11), infoColor);
      // Action buttons on right
      screenCanvas.fillCircle(centerX + u(9), centerY - u(3), max(1, u(2)), accentColor);
      screenCanvas.fillCircle(centerX + u(14), centerY + u(2), max(1, u(2)), goodColor);
      // Center start/select pips
      screenCanvas.fillRect(centerX - u(2), centerY + u(2), max(2, u(4)), max(1, u(2)), isFocused ? theme.dim : lineColor);
      break;
    }
  }
}

// ---------------------------------------------------------------- main menu (carousel)
// The background is one scene through one camera (menu_city.h has the projection): a ceiling grid above, the road below,
// and a city of buildings standing on the road's grid. Everything moves with the same `travelled`; the road and ceiling
// differ only in tile size (the ceiling's tiles are two rows long, so it reads calmer).
struct MenuGridLayer {
  uint32_t driftPeriodMs;
  float centerX;
  int horizonY, depthHeight;   // depthHeight: how far a point at z = 1 is from the horizon (ceiling: above it)
  float columnSpread;          // pixels per column at z = 1
  int rowsPerTile;             // 1 = a crossbar every row (the road), 2 = every other row (the ceiling)
  uint8_t slot;
  float opacity;
  bool ceiling;
};

static const uint32_t MENU_MS_PER_ROW = 10000;

struct MenuProjection {
  const MenuGridLayer& layer;
  float sway;
  int x(float depth, float column) const { return (int)roundf(layer.centerX + sway * depth * (2.0f - depth) + column * layer.columnSpread * depth * depth); }
  // height in eye heights; only the floor uses it (the ceiling is a plane of its own)
  int y(float depth, float height = 0) const {
    return (int)roundf(layer.horizonY + (layer.ceiling ? -1.0f : 1.0f - height) * layer.depthHeight * depth * depth);
  }
};

void drawMenuGridLayer(const MenuGridLayer& layer, uint32_t now);

void drawMenuGridLayer(const MenuGridLayer& layer, uint32_t now) {
  constexpr int columnsEachSide = 3;
  float driftPhase = (now % layer.driftPeriodMs) * (2.0f * PI / layer.driftPeriodMs);
  float fade = layer.opacity * (0.80f + 0.20f * cosf(driftPhase));
  RGB background = paletteColors[SLOT_BACKGROUND], dim = paletteColors[SLOT_DIM];
  setSlot(layer.slot, { (uint8_t)roundf(background.r + (dim.r - background.r) * fade),
                        (uint8_t)roundf(background.g + (dim.g - background.g) * fade),
                        (uint8_t)roundf(background.b + (dim.b - background.b) * fade) });
  MenuProjection view{ layer, 8.0f * sinf(driftPhase) };

  for (int column = -columnsEachSide; column <= columnsEachSide; ++column) {
    for (int step = 1; step <= 4; ++step) {
      float start = (step - 1) * 0.25f, end = step * 0.25f;
      screenCanvas.drawLine(view.x(start, column), view.y(start), view.x(end, column), view.y(end), layer.slot);
    }
  }
  MenuTravel travel = menuTravelAt(now, MENU_MS_PER_ROW);
  float phase = (travel.rowsPassed % layer.rowsPerTile) + travel.fraction;   // rows since this layer's last crossbar
  for (int bar = 0; ; ++bar) {
    float depth = (phase + bar * layer.rowsPerTile) / MENU_ROWS_VISIBLE;
    if (depth > 1.05f) break;
    float halfWidth = columnsEachSide * min(1.0f, depth * 4.0f);
    int left = view.x(depth, -halfWidth), right = view.x(depth, halfWidth);
    screenCanvas.drawFastHLine(left, view.y(depth), right - left + 1, layer.slot);
  }
}

static void fillMenuQuad(const int (&corners)[4][2], uint8_t slot) {
  screenCanvas.fillTriangle(corners[0][0], corners[0][1], corners[1][0], corners[1][1], corners[2][0], corners[2][1], slot);
  screenCanvas.fillTriangle(corners[0][0], corners[0][1], corners[2][0], corners[2][1], corners[3][0], corners[3][1], slot);
}
static void outlineMenuQuad(const int (&corners)[4][2], uint8_t slot) {
  for (int corner = 0; corner < 4; ++corner) {
    int next = (corner + 1) % 4;
    screenCanvas.drawLine(corners[corner][0], corners[corner][1], corners[next][0], corners[next][1], slot);
  }
}

// The city on the road: boxes standing on the road's grid, riding it toward the camera. Only the faces
// the camera can see are drawn - the front, the side facing the middle, and the roof when it's below eye level - each
// filled with the background so it hides the grid and the buildings behind it. Farthest first.
void drawMenuCity(const MenuGridLayer& road, uint32_t now);   // declared here so Arduino doesn't hoist it above the struct
void drawMenuCity(const MenuGridLayer& road, uint32_t now) {
  float driftPhase = (now % road.driftPeriodMs) * (2.0f * PI / road.driftPeriodMs);
  MenuProjection view{ road, 8.0f * sinf(driftPhase) };
  MenuTravel travel = menuTravelAt(now, MENU_MS_PER_ROW);
  struct Placed { float front, back; MenuBuilding building; };
  Placed placed[9 * MENU_MAX_BUILDINGS_PER_ROW];
  int placedCount = 0;
  MenuBuilding row[MENU_MAX_BUILDINGS_PER_ROW];
  for (int rowsBack = 0; rowsBack < 9; ++rowsBack) {   // rows back from the newest one at the horizon
    int count = menuBuildingsInRow(travel.rowsPassed - rowsBack, row);
    for (int index = 0; index < count; ++index) {
      float back = menuDepth(travel, rowsBack, row[index].backRow);
      if (back <= 0 || back > 1.2f) continue;   // not over the horizon yet, or gone past the camera
      placed[placedCount++] = { menuDepth(travel, rowsBack, row[index].frontRow), back, row[index] };
    }
  }
  // nearest first, keep the nearest 11, then draw them farthest first
  for (int i = 1; i < placedCount; ++i)
    for (int j = i; j > 0 && placed[j].front > placed[j - 1].front; --j) std::swap(placed[j], placed[j - 1]);
  if (placedCount > MENU_MOST_BUILDINGS_SHOWN) placedCount = MENU_MOST_BUILDINGS_SHOWN;
  for (int index = placedCount - 1; index >= 0; --index) {
    const Placed& item = placed[index];
    const MenuBuilding& building = item.building;
    float near = item.front, far = item.back, left = building.leftColumn, right = building.rightColumn, height = building.height;
    int faceCount = 0;
    int faces[3][4][2];
    auto addFace = [&](int x0, int y0, int x1, int y1, int x2, int y2, int x3, int y3) {
      int (&face)[4][2] = faces[faceCount++];
      face[0][0] = x0; face[0][1] = y0; face[1][0] = x1; face[1][1] = y1; face[2][0] = x2; face[2][1] = y2; face[3][0] = x3; face[3][1] = y3;
    };
    float sideColumn = left > 0 ? left : right;   // the side facing the middle (buildings never straddle it)
    addFace(view.x(far, sideColumn), view.y(far), view.x(near, sideColumn), view.y(near),
            view.x(near, sideColumn), view.y(near, height), view.x(far, sideColumn), view.y(far, height));
    if (height < 1.0f)   // below eye level: the roof shows
      addFace(view.x(near, left), view.y(near, height), view.x(near, right), view.y(near, height),
              view.x(far, right), view.y(far, height), view.x(far, left), view.y(far, height));
    addFace(view.x(near, left), view.y(near), view.x(near, right), view.y(near),
            view.x(near, right), view.y(near, height), view.x(near, left), view.y(near, height));
    for (int face = 0; face < faceCount; ++face) fillMenuQuad(faces[face], SLOT_BACKGROUND);
    for (int face = 0; face < faceCount; ++face) outlineMenuQuad(faces[face], road.slot);
  }
}

void drawMenuBackground() {
  uint32_t now = millis();
  screenCanvas.setClipRect(0, STATUS_BAR_HEIGHT, SCREEN_WIDTH, CONTENT_BOTTOM - STATUS_BAR_HEIGHT);
  // The menu can borrow the paper and ink slots. App entry restores the theme.
  // One vanishing point (120, 52) for both. The ceiling's 44 px against the road's 79 put it 1.56 eye heights up.
  static constexpr MenuGridLayer ceilingGrid = { 40000, 120.0f, 52, 44, 44.0f, 2, SLOT_PAPER, 0.115f, true };
  static constexpr MenuGridLayer roadGrid = { 40000, 120.0f, 52, 79, 58.0f, 1, SLOT_INK, 0.17f, false };
  drawMenuGridLayer(ceilingGrid, now);
  drawMenuGridLayer(roadGrid, now);
  drawMenuCity(roadGrid, now);
  screenCanvas.clearClipRect();
}

// TAB on the main menu: every app on one screen, each with its shortcut letter (the ring shows only the front app's
// letter, so with 20 apps most shortcuts were never seen). The choice stays until TAB or ` goes back to the ring.
bool menuShowsAllApps = false;

// The ring and the grid show the apps by purpose - daily, media, information,
// time, productivity, control, system. AppIndex, the letters and the 1-0 number keys are unchanged.
static constexpr uint8_t menuOrder[APP_COUNT] = {
  APP_TUTORIAL,                                                        // first-run tour (hidden when Tutorial Mode is off)
  APP_CLOCK, APP_WEATHER, APP_PAGER,                                   // daily
  APP_RADIO, APP_MUSIC, APP_PODCASTS, APP_SLEEP_SOUNDS, APP_GAMES,     // media & games
  APP_SCORES, APP_HEADLINES, APP_PLANES,                               // information
  APP_ALARM, APP_TIMERS, APP_POMODORO, APP_COUNTDOWNS, APP_METRONOME,  // time
  APP_NOTES, APP_RECORDER, APP_GROCERY,                                // productivity
  APP_REMOTE,                                                          // control
  APP_SETTINGS };                                                      // system
constexpr bool menuOrderHasEveryAppOnce() {
  for (int app = 0; app < APP_COUNT; ++app) {
    int seen = 0;
    for (int position = 0; position < APP_COUNT; ++position) seen += menuOrder[position] == app;
    if (seen != 1) return false;
  }
  return true;
}
static_assert(menuOrderHasEveryAppOnce(), "menuOrder must list every app exactly once");
// The tutorial's practice menu (PRACTICE_MENU in tutorial_screen.h) is a short version of this one: same order, going round.
constexpr bool practiceMenuKeepsTheOrder() {
  constexpr uint8_t practice[] = { APP_RADIO, APP_MUSIC, APP_GAMES, APP_CLOCK, APP_WEATHER };
  int wraps = 0, last = -1, first = -1;
  for (uint8_t app : practice)
    for (int position = 0; position < APP_COUNT; ++position)
      if (menuOrder[position] == app) { if (first < 0) first = position; if (position < last) ++wraps; last = position; }
  return wraps == 0 || (wraps == 1 && last < first);
}
static_assert(practiceMenuKeepsTheOrder(), "the tutorial's practice menu no longer matches the real order");
int visibleMenuCount() { return tutorialModeEnabled ? APP_COUNT : APP_COUNT - 1; }
int visibleAppAt(int visiblePos) {
  int count = visibleMenuCount();
  int target = ((visiblePos % count) + count) % count;
  int seen = 0;
  for (int i = 0; i < APP_COUNT; ++i) {
    int app = menuOrder[i];
    if (!tutorialModeEnabled && app == APP_TUTORIAL) continue;
    if (seen == target) return app;
    ++seen;
  }
  return APP_CLOCK;
}
int menuPositionOf(int app) {
  int seen = 0;
  for (int i = 0; i < APP_COUNT; ++i) {
    int candidate = menuOrder[i];
    if (!tutorialModeEnabled && candidate == APP_TUTORIAL) continue;
    if (candidate == app) return seen;
    ++seen;
  }
  return 0;
}
int appAtMenuPosition(int position) { return visibleAppAt(position); }
constexpr int APP_GRID_COLUMNS = 3, APP_GRID_ROWS = (APP_COUNT + APP_GRID_COLUMNS - 1) / APP_GRID_COLUMNS;
constexpr int APP_GRID_ROW_HEIGHT = 14, APP_GRID_TOP = STATUS_BAR_HEIGHT + 3;
static_assert(APP_GRID_TOP + APP_GRID_ROWS * APP_GRID_ROW_HEIGHT <= CONTENT_BOTTOM, "The app grid needs another column");

void drawAppGrid(int selectedApp) {
  clearScreen();
  drawStatusBar("ALL APPS");
  constexpr int cellWidth = SCREEN_WIDTH / APP_GRID_COLUMNS;   // 80 px
  screenCanvas.setFont(FONT_SMALL);
  int count = visibleMenuCount();
  for (int position = 0; position < count; ++position) {
    int app = visibleAppAt(position);
    int left = (position % APP_GRID_COLUMNS) * cellWidth;
    int top = APP_GRID_TOP + (position / APP_GRID_COLUMNS) * APP_GRID_ROW_HEIGHT, middle = top + APP_GRID_ROW_HEIGHT / 2;
    bool isSelected = app == selectedApp;
    if (isSelected) screenCanvas.fillRoundRect(left + 1, top, cellWidth - 2, APP_GRID_ROW_HEIGHT - 1, 3, theme.bright);
    screenCanvas.fillRoundRect(left + 2, middle - 5, 8, 10, 2, isSelected ? theme.selectText : theme.dark);
    char shortcutLetter[2] = { appShortcuts[app], 0 };
    screenCanvas.setTextDatum(middle_center);
    screenCanvas.setTextColor(isSelected ? theme.bright : theme.accent);
    screenCanvas.drawString(shortcutLetter, left + 6, middle);
    const char* gridLabel = app == APP_SLEEP_SOUNDS ? "SLEEP" : app == APP_METRONOME ? "METRO" : app == APP_TUTORIAL ? "TUTORIAL" : appNames[app];
    screenCanvas.setTextDatum(middle_left);
    screenCanvas.setTextColor(isSelected ? theme.selectText : theme.normal);
    screenCanvas.drawString(fitTextToWidth(gridLabel, cellWidth - 14), left + 13, middle);
  }
  drawHintBar(",/ move  OK or A-Z open  TAB ring");
  presentFrame();
}

// Arrow keys on the grid: left/right step through the apps in menu order, up/down move a row and stop at the edges.
int moveOnAppGrid(int selectedApp, const KeyPress& press) {
  return appAtMenuPosition(stepMenuGrid(menuPositionOf(selectedApp), visibleMenuCount(), APP_GRID_COLUMNS, press.left, press.right, press.up, press.down));
}

void drawMainMenu(int selectedApp, float slideOffset) {
  if (menuShowsAllApps) { drawAppGrid(selectedApp); return; }
  clearScreen();
  drawMenuBackground();
  drawStatusBar("DECKOS");

  // A tilted 3D carousel. The apps ride a ring seen from ~30 degrees above (so the ellipse is half as tall as it is
  // wide): the front one big and bright, the sides smaller and dimmer, the back small and faint. Drawn back to front so the
  // near icons cover the far ones. slideOffset (eased by the caller) turns the ring between two apps.
  constexpr int RING_SLOTS = 8;                       // apps on the visible ring (45 degrees apart)
  constexpr float RING_CENTER_X = SCREEN_WIDTH / 2.0f, RING_CENTER_Y = 42.0f;
  constexpr float RING_RADIUS_X = 92.0f, RING_RADIUS_Y = 14.0f;   // 30 degree tilt: sin(30) ~ 0.5, flattened a bit more
  constexpr int SMALLEST_ICON = 14, LARGEST_ICON = 50;
  struct RingItem { int app; float x, y, depth; };
  RingItem items[RING_SLOTS];
  int itemCount = 0;
  for (int offset = -RING_SLOTS / 2; offset < RING_SLOTS / 2; ++offset) {
    float angle = (offset + slideOffset) * (2.0f * PI / RING_SLOTS);
    float depth = cosf(angle);                          // 1 = front, -1 = back
    items[itemCount++] = { appAtMenuPosition(menuPositionOf(selectedApp) + offset), RING_CENTER_X + RING_RADIUS_X * sinf(angle),
                           RING_CENTER_Y + RING_RADIUS_Y * depth, depth };
  }
  // back to front
  for (int first = 0; first < itemCount; ++first)
    for (int second = first + 1; second < itemCount; ++second)
      if (items[second].depth < items[first].depth) { RingItem swap = items[first]; items[first] = items[second]; items[second] = swap; }
  screenCanvas.setClipRect(0, STATUS_BAR_HEIGHT, SCREEN_WIDTH, 87 - STATUS_BAR_HEIGHT);
  for (int index = 0; index < itemCount; ++index) {
    const RingItem& item = items[index];
    float nearness = (item.depth + 1.0f) * 0.5f;        // 0 = back, 1 = front
    int iconSize = SMALLEST_ICON + (int)roundf((LARGEST_ICON - SMALLEST_ICON) * nearness * nearness);
    bool isFront = item.depth > 0.9f;
    uint16_t lineColor = isFront ? theme.bright : item.depth > 0.1f ? theme.dim : theme.dark;
    uint16_t fillColor = isFront ? theme.dark : theme.background;
    drawAppIcon(item.app, (int)roundf(item.x), (int)roundf(item.y), iconSize, lineColor, fillColor, isFront);
  }
  screenCanvas.clearClipRect();

  // Minimal corner reticle brackets around the front slot (leaving the endless city open behind it).
  constexpr int frontY = (int)(RING_CENTER_Y + RING_RADIUS_Y);
  constexpr int frameLeft = SCREEN_WIDTH / 2 - 33, frameRight = SCREEN_WIDTH / 2 + 32;
  constexpr int frameTop = frontY - 31, frameBottom = frontY + 29, arm = 7;
  for (int x : {frameLeft, frameRight}) {
    int horizontalStart = x == frameLeft ? x : x - arm + 1;
    screenCanvas.drawFastHLine(horizontalStart, frameTop, arm, theme.bright);
    screenCanvas.drawFastHLine(horizontalStart, frameBottom, arm, theme.bright);
    screenCanvas.drawFastVLine(x, frameTop, arm, theme.bright);
    screenCanvas.drawFastVLine(x, frameBottom - arm + 1, arm, theme.bright);
  }
  screenCanvas.drawPixel(frameLeft + 2, frameTop + 2, theme.accent);
  screenCanvas.drawPixel(frameRight - 2, frameTop + 2, theme.accent);

  // Title + crisp rounded shortcut keycap badge (instead of raw [C])
  const char* appName = appNames[selectedApp];
  char shortcutStr[2] = { appShortcuts[selectedApp], 0 };
  screenCanvas.setFont(&fonts::FreeMonoBold9pt7b);
  int nameW = (int)screenCanvas.textWidth(appName);
  screenCanvas.setFont(FONT_SMALL);
  int badgeW = (int)screenCanvas.textWidth(shortcutStr) + 8;
  int titleStartX = (SCREEN_WIDTH - (nameW + 6 + badgeW)) / 2;
  screenCanvas.setFont(&fonts::FreeMonoBold9pt7b);
  screenCanvas.setTextDatum(top_left);
  screenCanvas.setTextColor(theme.normal);
  screenCanvas.drawString(appName, titleStartX, 88);
  int badgeX = titleStartX + nameW + 6, badgeY = 89;
  screenCanvas.fillRoundRect(badgeX, badgeY, badgeW, 12, 3, theme.dark);
  screenCanvas.drawRoundRect(badgeX, badgeY, badgeW, 12, 3, theme.accent);
  screenCanvas.setFont(FONT_SMALL);
  screenCanvas.setTextDatum(middle_center);
  screenCanvas.setTextColor(theme.accent);
  screenCanvas.drawString(shortcutStr, badgeX + badgeW / 2, badgeY + 7);
  screenCanvas.setFont(FONT_BODY);
  screenCanvas.setTextDatum(top_center);
  screenCanvas.setTextColor(theme.info);
  screenCanvas.drawString(appSubtitles[selectedApp], SCREEN_WIDTH / 2, 106);

  // App position strip along the open bottom edge
  int dotCount = visibleMenuCount();
  int activePos = menuPositionOf(selectedApp);
  int dotY = 128;
  int totalDotsW = (dotCount - 1) * 5 + 8;
  int dotX = (SCREEN_WIDTH - totalDotsW) / 2;
  for (int pos = 0; pos < dotCount; ++pos) {
    if (pos == activePos) {
      screenCanvas.fillRoundRect(dotX, dotY - 1, 7, 3, 1, theme.bright);
      dotX += 10;
    } else {
      screenCanvas.fillCircle(dotX + 1, dotY, 1, theme.dim);
      dotX += 5;
    }
  }

  drawHintBar(",/ turn  OK or A-Z open  TAB all");
  presentFrame();
}

int mainMenuShortcut(char character) {
  if (character >= '0' && character <= '9') {
    int pos = character == '0' ? 9 : character - '1';
    return pos < visibleMenuCount() ? visibleAppAt(pos) : -1;
  }
  if (character >= 'a' && character <= 'z') character -= 'a' - 'A';
  const char* shortcut = character ? strchr(appShortcuts, character) : nullptr;
  int app = shortcut ? (int)(shortcut - appShortcuts) : -1;
  if (app == APP_TUTORIAL && !tutorialModeEnabled) return -1;
  return app;
}

float currentMenuSlideOffset(float startOffset, uint32_t startedAtMs, uint32_t nowMs) {
  constexpr uint32_t slideDurationMs = 220;   // long enough to read as the ring turning (eases out)
  float remaining = 1.0f - min(1.0f, (nowMs - startedAtMs) / (float)slideDurationMs);
  return startOffset * remaining * remaining * remaining;
}

void launchAppWithoutTransition(int app);

// ---------------------------------------------------------------- screen changes
// Opening an app: a dark panel grows out from the middle of the menu (ease-out, about 110 ms), then the app draws.
void playOpenTransition() {
  static const uint32_t OPEN_TRANSITION_MS = 110;
  uint32_t startMs = millis();
  for (;;) {
    serviceBackgroundTasks();
    float progress = (millis() - startMs) / (float)OPEN_TRANSITION_MS;
    if (progress > 1) progress = 1;
    float eased = 1 - (1 - progress) * (1 - progress) * (1 - progress);   // ease-out cubic
    int width = 40 + (int)((SCREEN_WIDTH - 40) * eased), height = 24 + (int)((SCREEN_HEIGHT - 24) * eased);
    int left = (SCREEN_WIDTH - width) / 2, top = (SCREEN_HEIGHT - height) / 2;
    screenCanvas.fillRect(left, top, width, height, theme.background);
    screenCanvas.drawRect(left, top, width, height, theme.bright);
    sendCanvasNow();   // straight to the screen: this is an in-between frame, no hooks
    if (progress >= 1) break;
    delay(8);
  }
}

// Back on the menu: it settles in from a small offset (ease-out, about 110 ms).
void playCloseTransition(int menuApp) {
  static const uint32_t CLOSE_TRANSITION_MS = 110;
  uint32_t startMs = millis();
  for (;;) {
    float progress = (millis() - startMs) / (float)CLOSE_TRANSITION_MS;
    if (progress > 1) progress = 1;
    float eased = 1 - (1 - progress) * (1 - progress) * (1 - progress);
    drawMainMenu(menuApp, 0.3f * (1 - eased));
    if (progress >= 1) break;
    delay(8);
  }
}

void serviceBackgroundAudio() {   // radio and podcasts that keep playing after their screen closed
  serviceBackgroundRadio();
  serviceBackgroundPodcast();
  serviceCalendarReminders();
}

void launchApp(int app) {
  playOpenTransition();
  launchAppWithoutTransition(app);
  playCloseTransition(app);
}

void launchAppWithoutTransition(int app) {
  applyTheme(selectedPhosphorColor);   // restore the paper and ink palette slots after the menu
  if (app == APP_RADIO && podcastBackground) stopBackgroundPodcast();   // one sound at a time
  if (app == APP_PODCASTS && radioInBackground) stopBackgroundRadio();
  if ((radioInBackground || podcastBackground) && app != APP_RADIO && app != APP_PODCASTS) {
    bool canKeepPlaying = app == APP_CLOCK || app == APP_TIMERS || app == APP_ALARM || app == APP_POMODORO;
    if ((app == APP_NOTES || app == APP_WEATHER) && heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) >= 64 * 1024)
      canKeepPlaying = true;
    if (!canKeepPlaying) { stopBackgroundRadio(); stopBackgroundPodcast(); }
  }
  currentAppIndex = app;
  noteAppOpened(app);   // Tutorial Mode: this app's controls for 3 s, the first time after a restart
  switch (app) {
    case APP_RADIO:    runRadioApp(); break;
    case APP_PODCASTS: runPodcastsApp(); break;
    case APP_MUSIC:    runMusicApp(); break;
    case APP_WEATHER:  runWeatherApp(); break;
    case APP_TIMERS:   runTimersApp(); break;
    case APP_PAGER:    runPagerApp(); break;
    case APP_CLOCK:    runClockApp(); break;
    case APP_NOTES:    runNotesApp(); break;
    case APP_RECORDER: runRecorderApp(); break;
    case APP_SETTINGS: runSettingsApp(); break;
    case APP_ALARM:    runAlarmApp(); break;
    case APP_POMODORO: runPomodoroApp(); break;
    case APP_METRONOME: runMetronomeApp(); break;
    case APP_COUNTDOWNS: runCountdownsApp(); break;
    case APP_HEADLINES: runBriefApp(); break;
    case APP_SCORES: runScoresApp(); break;
    case APP_REMOTE: runRemoteApp(); break;
    case APP_GROCERY: runGroceryApp(); break;
    case APP_PLANES: runPlanesApp(); break;
    case APP_SLEEP_SOUNDS: runSleepSoundsApp(); break;
    case APP_GAMES: runGamesApp(); break;
    case APP_TUTORIAL: runTutorialApp(); break;
  }
  currentAppIndex = -1;   // back on the main menu
  noteAppOpened(-1);
}

// ---------------------------------------------------------------- boot screen
void bootLine(int& lineY, const String& label, const String& result, BootResult how, int step) {
  screenCanvas.fillCircle(12, lineY + 6, 2, how == BOOT_GOOD ? theme.good : how == BOOT_BAD ? theme.alert : theme.dim);
  screenCanvas.setFont(FONT_BODY);
  screenCanvas.setTextDatum(top_left);
  screenCanvas.setTextColor(theme.info);
  screenCanvas.drawString(label, 20, lineY);
  screenCanvas.setTextDatum(top_right);
  screenCanvas.setTextColor(how == BOOT_GOOD ? theme.normal : how == BOOT_BAD ? theme.alert : theme.dim);
  screenCanvas.drawString(result, SCREEN_WIDTH - 10, lineY);
  lineY += 14;
  drawProgressBar(10, SCREEN_HEIGHT - 9, SCREEN_WIDTH - 20, 5, step / 5.0f, theme.bright);
  presentFrame();
  delay(140);
}

// ---------------------------------------------------------------- boot log
const char* resetReasonInPlainEnglish(esp_reset_reason_t reason) {
  switch (reason) {
    case ESP_RST_POWERON:   return "power on";
    case ESP_RST_EXT:       return "reset pin";
    case ESP_RST_SW:        return "software restart";
    case ESP_RST_PANIC:     return "crash (panic)";
    case ESP_RST_INT_WDT:   return "froze (interrupt watchdog)";
    case ESP_RST_TASK_WDT:  return "froze (task watchdog)";
    case ESP_RST_WDT:       return "froze (other watchdog)";
    case ESP_RST_DEEPSLEEP: return "woke from deep sleep";
    case ESP_RST_BROWNOUT:  return "power dip (brownout)";
    case ESP_RST_SDIO:      return "SDIO reset";
    case ESP_RST_USB:       return "USB reset";
    case ESP_RST_JTAG:      return "JTAG reset";
    default:                return "unknown reason";
  }
}

// First lines of every boot's log: which build, why it restarted, how much memory.
void logBootBanner() {
  logf(LEVEL_INFO, "BOOT", "===== DeckOS 1.0, built %s %s", __DATE__, __TIME__);
  esp_reset_reason_t reason = esp_reset_reason();
  bool crashed = reason == ESP_RST_PANIC || reason == ESP_RST_INT_WDT || reason == ESP_RST_TASK_WDT || reason == ESP_RST_WDT;
  logf(crashed ? LEVEL_ERROR : reason == ESP_RST_BROWNOUT ? LEVEL_WARN : LEVEL_INFO, "BOOT", "last reset: %s (%d)%s",
       resetReasonInPlainEnglish(reason), (int)reason, bootedIntoPagerMode() ? ", pager mode" : "");
  logf(LEVEL_INFO, "BOOT", "chip %s rev %d, CPU %lu MHz, flash %lu KB, %s", ESP.getChipModel(), (int)ESP.getChipRevision(),
       (unsigned long)getCpuFrequencyMhz(), (unsigned long)(ESP.getFlashChipSize() / 1024), memorySnapshot().c_str());
}

// After readCrashDump(): put the saved crash (if any) into the log as ERROR lines.
void logCrashDumpSummary() {
  if (crashDumpLines.empty()) { logf(LEVEL_INFO, "BOOT", "no crash dump saved"); return; }
  logf(LEVEL_ERROR, "BOOT", "crash dump from the last run (decode with addr2line, see README.md):");
  for (auto& line : crashDumpLines) logf(LEVEL_ERROR, "CRASH", "%s", line.c_str());
}

void runBootSequence() {
  clearScreen();
  screenCanvas.fillRect(0, 0, SCREEN_WIDTH, 42, theme.dark);
  screenCanvas.setFont(&fonts::Orbitron_Light_24);
  screenCanvas.setTextDatum(top_left);
  screenCanvas.setTextColor(theme.bright);
  screenCanvas.drawString("DECKOS", 10, 4);
  screenCanvas.fillRoundRect(SCREEN_WIDTH - 46, 11, 36, 15, 4, theme.background);
  screenCanvas.drawRoundRect(SCREEN_WIDTH - 46, 11, 36, 15, 4, theme.accent);
  screenCanvas.setFont(FONT_SMALL);
  screenCanvas.setTextDatum(middle_center);
  screenCanvas.setTextColor(theme.accent);
  screenCanvas.drawString("v1.0", SCREEN_WIDTH - 28, 19);
  screenCanvas.setFont(FONT_SMALL);
  screenCanvas.setTextDatum(top_left);
  screenCanvas.setTextColor(theme.dim);
  screenCanvas.drawString("CARDPUTER EDITION", 11, 31);
  screenCanvas.drawFastHLine(0, 42, SCREEN_WIDTH, theme.dim);
  screenCanvas.drawFastHLine(0, 42, 74, theme.bright);
  drawProgressBar(10, SCREEN_HEIGHT - 9, SCREEN_WIDTH - 20, 5, 0.05f, theme.bright);
  presentFrame();
  delay(220);
  int lineY = 50;
  m5::board_t board = M5.getBoard();
  String boardName = board == m5::board_t::board_M5CardputerADV ? String("CARDPUTER ADV") : board == m5::board_t::board_M5Cardputer ? String("CARDPUTER") : "UNKNOWN #" + String((int)board);
  bootLine(lineY, "BOARD", boardName, board == m5::board_t::board_M5CardputerADV || board == m5::board_t::board_M5Cardputer ? BOOT_GOOD : BOOT_BAD, 1);
  bootLine(lineY, "MEMORY", String(ESP.getFreeHeap() / 1024) + " KB FREE", BOOT_GOOD, 2);
  bool cardOk = mountSdCard();
  bootLine(lineY, "SD CARD", cardOk ? sdSizeText(SD.cardSize()) : String("NOT FOUND"), cardOk ? BOOT_GOOD : BOOT_BAD, 3);
  importWifiFromSdCard();
  bootLine(lineY, "WI-FI", savedWifiName.length() ? "JOINING " + savedWifiName : String("NOT SET UP YET"), savedWifiName.length() ? BOOT_GOOD : BOOT_LATER, 4);
  startWifiConnection();
  bootLine(lineY, "AUDIO", "READY", BOOT_GOOD, 5);
  logf(LEVEL_INFO, "BOOT", "board %s, SD %s, Wi-Fi %s", boardName.c_str(), cardOk ? "ok" : "not found",
       savedWifiName.length() ? "joining saved network" : "not set up");
  if (lastCrashReport.length() || !crashDumpLines.empty()) {
    String headline = lastCrashReport.length() ? lastCrashReport : String("Crash (not during a station start)");
    saveCrashDumpToSd(headline);
    // Everything to show, as one block of text that gets wrapped.
    std::vector<String> paragraphs;
    paragraphs.push_back(headline);
    for (auto& line : crashDumpLines) paragraphs.push_back(line);
    for (;;) {
      M5Cardputer.update();
      clearScreen();
      drawStatusBar("LAST RESTART");
      screenCanvas.setFont(FONT_BODY);
      screenCanvas.setTextDatum(top_left);
      screenCanvas.setTextColor(theme.alert);
      screenCanvas.drawString("IT CRASHED. A PHOTO OF THIS HELPS.", 4, 18);
      screenCanvas.setFont(FONT_SMALL);
      int lineTop = 33;
      for (size_t paragraph = 0; paragraph < paragraphs.size(); ++paragraph) {
        screenCanvas.setTextColor(paragraph == 0 ? theme.normal : theme.accent);
        String remaining = paragraphs[paragraph];
        while (remaining.length() && lineTop < CONTENT_BOTTOM - 8) {
          int cut = remaining.length();
          while (cut > 1 && screenCanvas.textWidth(remaining.substring(0, cut)) > SCREEN_WIDTH - 8) {
            int space = remaining.lastIndexOf(' ', cut - 1);
            cut = space > 0 ? space : cut - 1;
          }
          screenCanvas.drawString(remaining.substring(0, cut), 4, lineTop);
          remaining = remaining.substring(cut); remaining.trim();
          lineTop += 10;
        }
      }
      drawHintBar(sdCardMounted ? "Any key  /deckos/crash-log.txt" : "Any key to continue");
      presentFrame();
      if (readNavigationKey().any) break;
      delay(30);
    }
  }
  uint32_t waitStartMs = millis();
  while (millis() - waitStartMs < 900) { M5Cardputer.update(); if (readNavigationKey().any) break; delay(15); }
}

int selectedApp = APP_TUTORIAL;

// A fresh install goes straight to the tutorial. Wi-Fi and location wait until after it (askForWifiAndPlace).
void prepareFirstBoot() {
  loadHomeLocation();
  if (firstBootSetupDone) return;
  TutorialAutoStart start;
  start.setupFinished();
  saveTutorialAutoStart(start);   // first, so a power cut between the two only repeats this
  markFirstBootSetupDone();
}

// Two questions, both skippable and both in SETTINGS as well: at the end of the tutorial, or when they leave the first one early.
static bool askedForWifiAndPlace = false;
void askForWifiAndPlace() {
  askedForWifiAndPlace = true;
  TutorialShortcutGuard shortcutsOff;
  keysAlwaysShown = true;   // on the Wi-Fi and location screens
  if (askInTutorial(savedWifiName.length() ? ASK_WIFI_CHANGE : ASK_WIFI)) runWifiSetup();
  if (askInTutorial(ASK_PLACE)) runLocationEditor();
  keysAlwaysShown = false;
}

// The lessons are over. Tutorial Mode opens the tutorial at every power-on, so this is where it can be switched off.
void finishTutorial() {
  askForWifiAndPlace();
  if (!tutorialModeEnabled) return;
  TutorialShortcutGuard shortcutsOff;
  if (askInTutorial(ASK_DONE)) { tutorialModeEnabled = false; saveMenuFlag("tutorial", false); }
}

// With Tutorial Mode on, switching the Cardputer on opens the tutorial. So does a fresh install, however it was started.
// Not after a crash, a restart or a sleep: something that goes wrong in here must not come round again.
void startTutorialByItself() {
  if (!tutorialModeEnabled) return;
  TutorialAutoStart start = loadTutorialAutoStart();
  const bool firstTime = start.begin();
  if (firstTime ? !saveTutorialAutoStart(start) : esp_reset_reason() != ESP_RST_POWERON) return;   // can't count, so don't risk doing it forever
  selectedApp = APP_TUTORIAL;
  launchAppWithoutTransition(APP_TUTORIAL);
  if (firstTime) {
    start.ended();
    saveTutorialAutoStart(start);
    if (!askedForWifiAndPlace) askForWifiAndPlace();   // they left early
  }
  if (loadTutorialPlace().finishedOnce) selectedApp = APP_CLOCK;   // finished: the menu moves on from "Start here"
}

// ---------------------------------------------------------------- setup / loop

// Main menu startup: the menu starts on the last app used (highlighted, not opened) and in the last view (ring or
// grid). startupChoice is for Settings > STARTUP: 0 the last app, 1 Clock, 2 startupFixedApp. Own Preferences namespace
// "menu"; written only when something changed.
uint8_t startupChoice = 0, startupFixedApp = APP_CLOCK;
// Settings > STARTUP: LAST APP, CLOCK, or one app (left/right steps through them in menu order).
String startupValueText() {
  if (startupChoice == 1) return "CLOCK";
  if (startupChoice == 2 && startupFixedApp < APP_COUNT) return appNames[startupFixedApp];
  return "LAST APP";
}
void stepStartupChoice(int direction) {
  int count = visibleMenuCount();
  int current = startupChoice == 0 ? 0 : startupChoice == 1 ? 1 : 2 + menuPositionOf(startupFixedApp);
  int next = (current + direction + count + 2) % (count + 2);
  startupChoice = next < 2 ? next : 2;
  if (next >= 2) startupFixedApp = appAtMenuPosition(next - 2);
  Preferences store;
  if (store.begin("dg_menu", false)) { store.putUChar("start", startupChoice); store.putUChar("startapp", startupFixedApp); store.end(); }
}

// The \ key: the settings that belong to the app on screen. The same items as in Settings, so
// both edit the same values.
bool openAppSettings(bool onlyCheck, int app);
bool appHasOwnSettings(int app) { return openAppSettings(true, app); }
bool openAppSettingsNow() { return openAppSettings(false, currentAppIndex); }
bool openAppSettings(bool onlyCheck, int app) {
  static bool inside = false;
  static const uint8_t pagerItems[] = { ITEM_PAGER_VOL, ITEM_PAGER_QUIET };
  static const uint8_t clockItems[] = { ITEM_TIME_ZONE, ITEM_CLOCK_FORMAT, ITEM_CALENDAR_LEAD };
  static const uint8_t remoteItems[] = { ITEM_IR_POWER, ITEM_IR_HOLD };
  static const uint8_t alarmItems[] = { ITEM_ALARM_VOL };
  static const uint8_t timerItems[] = { ITEM_TIMER_VOL };
  static const uint8_t playbackItems[] = { ITEM_VOLUME, ITEM_RADIO_BACKGROUND };
  if (app < 0 || (!onlyCheck && inside)) return false;
  const uint8_t* items = nullptr; int count = 0;
  switch (app) {
    case APP_PAGER: items = pagerItems; count = sizeof(pagerItems); break;
    case APP_CLOCK: items = clockItems; count = sizeof(clockItems); break;
    case APP_REMOTE: items = remoteItems; count = sizeof(remoteItems); break;
    case APP_ALARM: items = alarmItems; count = sizeof(alarmItems); break;
    case APP_TIMERS: case APP_POMODORO: items = timerItems; count = sizeof(timerItems); break;
    case APP_RADIO: case APP_PODCASTS: case APP_MUSIC: items = playbackItems; count = sizeof(playbackItems); break;
    case APP_SCORES:   // its own screen: favorite team, default sort, and leagues
      if (onlyCheck) return true;
      inside = true; runScoresSettings(); inside = false;
      return true;
    case APP_GAMES:
      if (onlyCheck) return true;
      inside = true; runGamesSettings(); inside = false;
      return true;
    default: return false;
  }
  if (onlyCheck) return true;
  char title[32];
  snprintf(title, sizeof(title), "%s SETTINGS", appNames[app]);
  inside = true;
  static int lastRowForApp[APP_COUNT] = {};
  runSettingsList(title, items, count, &lastRowForApp[app]);
  inside = false;
  return true;
}

void loadMenuState() {
  Preferences store;
  int lastApp = APP_TUTORIAL;
  if (store.begin("dg_menu", true)) {
    lastApp = store.getUChar("last", APP_TUTORIAL);
    menuShowsAllApps = store.getBool("grid", false);
    startupChoice = store.getUChar("start", 0);
    startupFixedApp = store.getUChar("startapp", APP_TUTORIAL);
    tutorialModeEnabled = store.getBool("tutorial", true);
    store.end();
  }
  int startApp = startupChoice == 1 ? APP_CLOCK : startupChoice == 2 ? startupFixedApp : lastApp;
  selectedApp = startApp >= 0 && startApp < APP_COUNT ? startApp : (tutorialModeEnabled ? APP_TUTORIAL : APP_CLOCK);
  if (!tutorialModeEnabled && selectedApp == APP_TUTORIAL) selectedApp = APP_CLOCK;
}
void saveMenuState() {
  static int savedApp = -1, savedGrid = -1;
  if (savedApp == selectedApp && savedGrid == (int)menuShowsAllApps) return;
  Preferences store;
  if (!store.begin("dg_menu", false)) return;
  if (savedApp != selectedApp) store.putUChar("last", (uint8_t)selectedApp);
  if (savedGrid != (int)menuShowsAllApps) store.putBool("grid", menuShowsAllApps);
  store.end();
  savedApp = selectedApp; savedGrid = menuShowsAllApps;
}

void setup() {
  auto config = M5.config();
  M5Cardputer.begin(config, true);
  bool micPinWasStuck = releaseMicDataPin();   // see audio_output.h: M5Unified leaves GPIO46 (mic data) as an output on the ADV
  // Newer M5GFX versions already start the Cardputer in landscape; older ones
  // need rotation 1. Only rotate if the screen came up tall.
  if (M5Cardputer.Display.width() < M5Cardputer.Display.height()) M5Cardputer.Display.setRotation(1);
  Serial.begin(115200);
  // Not 0: with 0, arduino-esp32 3.3.7's HWCDC::write counts its retries down from 0, wraps to 4 billion, and waits for the host forever once the
  // USB buffer is full (a PC that opened the port and closed it again). That froze the whole main loop for as long as nobody read: found when
  // the SHARE web page stopped answering. 5 ms gives up after about 30 ms and then drops lines until the PC reads again.
  Serial.setTxTimeoutMs(5);
  installSystemLogCapture();  // ESP-IDF's own WARN/ERROR lines go into the DeckOS log too
  watchTaskStack(xTaskGetCurrentTaskHandle(), "loop task", CONFIG_ARDUINO_LOOP_STACK_SIZE);
  logBootBanner();
#ifdef DECKOS_TEST_BUILD
  registerEngineSelfTests();
  registerUiTestCommands();
#endif
  rewindDeleteLeftovers();                              // the radio rewind's files never outlive a boot
  idleHousekeepingHook = []() { serviceNewEngineStop(); rewindHousekeepingWhileStopped(); serviceNetwork(); serviceDeepSleep(); };
  logf(micPinWasStuck ? LEVEL_WARN : LEVEL_INFO, "MIC", "GPIO46 (mic data) after M5.begin(): %s",
       micPinWasStuck ? "was an OUTPUT (M5Unified 0.3.0 bug), released to input" : "already an input");

  loadSettings();
  loadAlarmSettings();
  loadMenuState();
  loadHomeLocation();
  tutorialAppIndex = APP_TUTORIAL;
  startupValueTextHook = startupValueText;
  startupStepHook = stepStartupChoice;
  appSettingsKeyHook = openAppSettingsNow;
  voiceNoteHotkeyHook = runVoiceNote;
  phoneSetupHook = showPhoneSetup;
  otaUpdateHook = runOtaApp;
  favoriteTeamHook = []() { runFavoriteTeamPicker(); };
  favoriteTeamLabelHook = scoreFavoriteTeamLabel;
  replayTutorialHook = runTutorialApp;
  lessonsOverHook = finishTutorial;
  appHasSettingsHook = appHasOwnSettings;
  M5Cardputer.Display.setBrightness(screenBrightness);

  // 16-color palette canvas: 16 KB instead of 32 KB, leaving room for the radio decoder.
  screenCanvas.setColorDepth(4);
  if (!screenCanvas.createSprite(SCREEN_WIDTH, SCREEN_HEIGHT) || !screenCanvas.createPalette()) {
    M5Cardputer.Display.fillScreen(TFT_BLACK);
    M5Cardputer.Display.setTextColor(TFT_RED);
    M5Cardputer.Display.drawString("Out of memory for screen", 10, 60);
    for (;;) delay(1000);
  }
  applyTheme(selectedPhosphorColor);
  buildScanlineLookup();
  applyTimeZoneOnly();
  initRestartState();
  logWakeFromSleep();
  loadPomodoroSettings();
  backgroundAlertHook = showPendingBackgroundAlert;
  backgroundRadioHook = serviceBackgroundAudio;
  // Only a deliberate restart goes into pager mode. If pager mode itself
  // crashed, come back up normally instead of crashing in a loop.
  if (bootedIntoPagerMode() && esp_reset_reason() != ESP_RST_SW) pagerBootMagic = 0;
  if (bootedIntoPagerMode()) runPagerModeForever();   // never returns; leaving it restarts
  if (bootedIntoKeyboardMode() && esp_reset_reason() != ESP_RST_SW) keyboardBootMagic = 0;   // a crash in keyboard mode comes back up normally
  if (bootedIntoKeyboardMode()) runKeyboardModeForever();   // never returns; leaving it restarts
  checkForStationCrash();
  readCrashDump();
  logCrashDumpSummary();
  runBootSequence();
  prepareFirstBoot();
  resetDisplayIdle();
  idleDimmingEnabled = true;
  armDeepSleep();   // from here on, G0 held for 2 s (or AUTO SLEEP time with the keys untouched) puts the unit into deep sleep
  flushLogToSd();   // boot lines go to SD/serial now, not at the menu's first key poll
  startTutorialByItself();
}

void loop() {
  static float slideStartOffset = 0.0f;
  static uint32_t slideStartedAtMs = 0;

  M5Cardputer.update();
  serviceNetwork();
  KeyPress press = readNavigationKey();
  uint32_t nowMs = millis();
  float slideOffset = currentMenuSlideOffset(slideStartOffset, slideStartedAtMs, nowMs);
  if (slideOffset == 0.0f) slideStartOffset = 0.0f;

  if (press.any && (press.tab || (press.back && menuShowsAllApps))) {
    menuShowsAllApps = press.tab ? !menuShowsAllApps : false;
    saveMenuState();
    slideStartOffset = slideOffset = 0.0f;
  } else if (press.any && menuShowsAllApps) {
    selectedApp = moveOnAppGrid(selectedApp, press);
    int jumpTo = press.ctrl || press.alt || press.opt || press.fn ? -1 : mainMenuShortcut(press.typedCharacter);
    if (jumpTo >= 0) selectedApp = jumpTo;
    if (jumpTo >= 0 || press.enter) { saveMenuState(); launchApp(selectedApp); }
  } else if (press.any) {
    int direction = menuRingDirection(press.left, press.right, press.up, press.down);
    if (direction) {
      selectedApp = appAtMenuPosition(stepMenuRing(menuPositionOf(selectedApp), visibleMenuCount(), direction));
      slideOffset += direction;
      slideStartOffset = slideOffset;
      slideStartedAtMs = nowMs;
    }

    int jumpTo = press.ctrl || press.alt || press.opt || press.fn ? -1 : mainMenuShortcut(press.typedCharacter);
    if (jumpTo >= 0) selectedApp = jumpTo;
    if (jumpTo >= 0 || press.enter) {
      slideStartOffset = slideOffset = 0.0f;
      saveMenuState();
      launchApp(selectedApp);
    }
  }
  if (!tutorialModeEnabled && selectedApp == APP_TUTORIAL) selectedApp = APP_CLOCK;
  drawMainMenu(selectedApp, slideOffset);
  waitForNextFrame();
}
