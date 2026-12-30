// =====================================================================
//  SETTINGS: Wi-Fi, time zone, look, volume, SD card
// =====================================================================
#pragma once
#include "pager_rules.h"
#include "ir_frames.h"
void runShareApp();   // app_share.h
#include "core.h"
#include "location_settings.h"
#include "deckos_network.h"
#include "audio_output.h"
#include "chime.h"
#include <algorithm>

struct ScannedNetwork { String name; int32_t signal; bool needsPassword; };

void runWifiSetup() {
  struct PauseSupervisor { PauseSupervisor() { wifiSupervisorPaused = true; } ~PauseSupervisor() { wifiSupervisorPaused = false; wifiDownSinceMs = 0; } } pauseSupervisor;
  static String selectedNetwork;
  if (!selectedNetwork.length()) selectedNetwork = savedWifiName;
  for (;;) {
    clearScreen(); drawStatusBar("WI-FI"); drawMessagePanel("SCANNING", "Looking for networks...", "", false); presentFrame();
    WiFi.mode(WIFI_STA);
    if (WiFi.status() != WL_CONNECTED) WiFi.disconnect();
    int foundCount = WiFi.scanNetworks();
    std::vector<ScannedNetwork> networks;
    for (int index = 0; index < foundCount; ++index) {
      String name = WiFi.SSID(index);
      if (!name.length()) continue;
      bool duplicate = false;
      for (auto& existing : networks) if (existing.name == name) { duplicate = true; if (WiFi.RSSI(index) > existing.signal) existing.signal = WiFi.RSSI(index); }
      if (!duplicate) networks.push_back({ name, WiFi.RSSI(index), WiFi.encryptionType(index) != WIFI_AUTH_OPEN });
    }
    WiFi.scanDelete();
    std::sort(networks.begin(), networks.end(), [](const ScannedNetwork& a, const ScannedNetwork& b) { return a.signal > b.signal; });

    int selectedIndex = 0, firstVisibleIndex = 0;
    for (size_t index = 0; index < networks.size(); ++index) {
      if (networks[index].name == selectedNetwork) { selectedIndex = index; break; }
    }
    bool rescan = false;
    while (!rescan) {
      M5Cardputer.update();
      KeyPress press = readNavigationKey();
      if (press.any) {
        if (press.back) {
          if (!networks.empty()) selectedNetwork = networks[selectedIndex].name;
          if (savedWifiName.length() && WiFi.status() != WL_CONNECTED) startWifiConnection();
          return;
        }
        if (press.typedCharacter == 'r' || press.typedCharacter == 'R') {
          if (!networks.empty()) selectedNetwork = networks[selectedIndex].name;
          rescan = true;
          continue;
        }
        if (press.up && selectedIndex > 0) selectedIndex--;
        if (press.down && selectedIndex < (int)networks.size() - 1) selectedIndex++;
        if (press.typedCharacter == 'f' || press.typedCharacter == 'F') {
          String target = networks.empty() ? savedWifiName : networks[selectedIndex].name;
          if (isKnownWifiNetwork(target) && askYesNo("WI-FI", "Forget " + target + "?")) {
            bool wasConnected = target == WiFi.SSID();
            forgetWifiNetwork(target);
            saveSettings();
            if (wasConnected) {
              WiFi.disconnect(knownWifiNetworks.empty());
              startWifiConnection();
            }
          }
        }
        if (press.enter && !networks.empty()) {
          ScannedNetwork chosen = networks[selectedIndex];
          String password = knownWifiPassword(chosen.name);
          bool proceed = true;
          if (chosen.needsPassword) proceed = promptForText("WI-FI", ("Password for " + chosen.name + ":").c_str(), password, 63, false);
          if (proceed) {
            if (beginWifiFor({ chosen.name, password }) && waitForWifi("WI-FI", 15000, chosen.name.c_str())) {
              rememberWifiNetwork(chosen.name, password);   // the network you chose goes to the top of the list
              selectedNetwork = savedWifiName;
              saveSettings();
              clearScreen(); drawStatusBar("WI-FI"); drawMessagePanel("CONNECTED", savedWifiName, WiFi.localIP().toString(), false); presentFrame();
              delay(1500);
              return;
            }
            WiFi.disconnect();
            startWifiConnection();
            clearScreen(); drawStatusBar("WI-FI"); drawMessagePanel("COULDN'T CONNECT", "Check password + signal", "Press any key", true); presentFrame();
            for (;;) { M5Cardputer.update(); if (readNavigationKey().any) break; delay(20); }
          }
        }
      }
      if (selectedIndex < firstVisibleIndex) firstVisibleIndex = selectedIndex;
      if (selectedIndex >= firstVisibleIndex + 7) firstVisibleIndex = selectedIndex - 6;

      clearScreen();
      drawStatusBar("WI-FI");
      if (networks.empty()) {
        drawMessagePanel("NO NETWORKS", "Nothing found nearby", "R = SCAN AGAIN", true);
      }
      const int rowHeight = 15, listTop = STATUS_BAR_HEIGHT + 1;
      if (!networks.empty() && selectedIndex >= firstVisibleIndex) beginListRows(listTop, rowHeight, selectedIndex - firstVisibleIndex);
      String connectedNetwork = WiFi.status() == WL_CONNECTED ? WiFi.SSID() : String();
      for (int row = 0; row < 7; ++row) {
        int itemIndex = firstVisibleIndex + row;
        if (itemIndex >= (int)networks.size()) break;
        int rowY = listTop + row * rowHeight;
        bool isSelected = itemIndex == selectedIndex;
        String label = networks[itemIndex].name;
        bool isCurrent = label == connectedNetwork;
        bool isSaved = !isCurrent && isKnownWifiNetwork(label);
        drawListRow(rowY, rowHeight, isSelected, label, isCurrent ? String("ON") : isSaved ? String("SAVED") : String(""), isCurrent ? theme.good : theme.normal, isSaved ? theme.info : theme.good, 70);
        int bars = networks[itemIndex].signal > -55 ? 4 : networks[itemIndex].signal > -67 ? 3 : networks[itemIndex].signal > -78 ? 2 : 1;
        uint16_t barColor = isSelected ? theme.selectText : (bars >= 3 ? theme.good : bars == 2 ? theme.accent : theme.alert);
        for (int bar = 0; bar < 4; ++bar) screenCanvas.fillRect(SCREEN_WIDTH - 52 + bar * 4, rowY + 12 - (bar + 1) * 2, 3, (bar + 1) * 2, bar < bars ? barColor : theme.dim);
        if (networks[itemIndex].needsPassword) { uint16_t lockColor = isSelected ? theme.selectText : theme.dim; screenCanvas.drawRect(SCREEN_WIDTH - 64, rowY + 6, 7, 6, lockColor); screenCanvas.drawRect(SCREEN_WIDTH - 63, rowY + 3, 5, 4, lockColor); }
      }
      drawHintBar("OK join  R rescan  F forget  DEL back");
      presentFrame();
      waitForNextFrame();   // paces to ~25 ms a frame instead of a fixed delay after it
    }
  }
}

// SOUND TEST is a gallery of DeckOS's sounds (chime.h): left/right picks one, Enter plays it.
uint8_t soundTestChoice = 0;
void playSoundTestChoice() {
  stopAudioEngine();
  releaseMicrophone();
  bool speakerWasRunning = M5Cardputer.Speaker.isRunning();
  if (!speakerWasRunning && !M5Cardputer.Speaker.begin()) return;
  M5Cardputer.Speaker.setVolume(speakerVolume);
  delay(150);   // let the Enter key's own click die away first so ticks are clearly audible
  playChime((ChimeSound)soundTestChoice, true);
  if (!speakerWasRunning) M5Cardputer.Speaker.end();
}

void (*phoneSetupHook)() = nullptr;   // app_voice_note.h: the ntfy QR code (Settings > CONNECTIVITY > PHONE)
void (*otaUpdateHook)() = nullptr;     // app_ota.h: Wi-Fi OTA update screen
void (*favoriteTeamHook)() = nullptr;  // app_scores.h: favorite team picker
String (*favoriteTeamLabelHook)() = nullptr;
void (*replayTutorialHook)() = nullptr; // app_tutorial.h: replay interactive tutorial
enum SettingsItem { ITEM_WIFI, ITEM_TIME_ZONE, ITEM_CLOCK_FORMAT, ITEM_PHOSPHOR, ITEM_SCANLINES, ITEM_BRIGHTNESS, ITEM_VOLUME, ITEM_SOUND_TEST, ITEM_SD_CARD, ITEM_DEBUG_LOG, ITEM_RADIO_BACKGROUND, ITEM_ABOUT, ITEM_SCREEN_OFF, ITEM_SAVER, ITEM_TIMER_VOL, ITEM_ALARM_VOL, ITEM_PAGER_VOL, ITEM_PAGER_QUIET, ITEM_CALENDAR_LEAD, ITEM_IR_POWER, ITEM_IR_HOLD, ITEM_SHARE_FILES, ITEM_AUTO_SLEEP, ITEM_TUTORIAL, ITEM_STARTUP, ITEM_PICKUP_WAKE, ITEM_PHONE_NTFY, ITEM_LOCATION, ITEM_FAV_TEAM, ITEM_OTA, ITEM_REPLAY_TUTORIAL, SETTINGS_ITEM_COUNT };

// STARTUP lives with the main menu (DeckOS.ino, after the app list); it hands Settings these two.
String (*startupValueTextHook)() = nullptr;
void (*startupStepHook)(int direction) = nullptr;

String settingsValueText(int item) {
  switch (item) {
    case ITEM_WIFI:         return WiFi.status() == WL_CONNECTED ? WiFi.SSID() : (savedWifiName.length() ? savedWifiName + " (OFF)" : String("NOT SET"));
    case ITEM_TIME_ZONE:    return timeZoneChoices[selectedTimeZoneIndex].label;
    case ITEM_CLOCK_FORMAT: return use24HourClock ? "24-HOUR" : "12-HOUR";
    case ITEM_PHOSPHOR:     return phosphorColorNames[selectedPhosphorColor];
    case ITEM_SCANLINES:    return scanlinesEnabled ? "ON" : "OFF";
    case ITEM_BRIGHTNESS:   return String(screenBrightness * 100 / 255) + "%";
    case ITEM_VOLUME:       return String(speakerVolume * 100 / 255) + "%";
    case ITEM_SOUND_TEST:   return CHIME_RECIPES[soundTestChoice].name;
    case ITEM_SD_CARD:      return sdCardMounted ? sdSizeText((uint64_t)sdCardSizeMegabytes << 20) : String("NONE (OK=RETRY)");
    case ITEM_DEBUG_LOG:    return debugLoggingEnabled ? "ON (CHATTY)" : "OFF";
    case ITEM_RADIO_BACKGROUND: return backgroundRadioEnabled ? "ON" : "OFF";
    case ITEM_SCREEN_OFF:
    case ITEM_SAVER: {
      unsigned seconds = item == ITEM_SAVER ? saverSeconds : screenOffSeconds;
      return seconds ? String(seconds) + " SEC" : "OFF";
    }
    case ITEM_TIMER_VOL: return String(timerVolume * 100 / 255) + "%";
    case ITEM_ALARM_VOL: return String(alarmVolume * 100 / 255) + "%";
    case ITEM_PAGER_VOL: return String(pagerDingVolume * 100 / 255) + "%";
    case ITEM_PAGER_QUIET: {
      char quiet_text[24];
      snprintf(quiet_text, sizeof(quiet_text), "%d:%02d-%d:%02d", pagerQuietStartMinute / 60, pagerQuietStartMinute % 60, pagerQuietEndMinute / 60, pagerQuietEndMinute % 60);
      return pagerQuietHoursOn ? String(quiet_text) : String("OFF");
    }
    case ITEM_SHARE_FILES: return "OK = START";
    case ITEM_AUTO_SLEEP:  return autoSleepMinutes ? String(autoSleepMinutes) + " MIN" : String("OFF");
    case ITEM_IR_POWER:     return irPowerText(irPowerLevel);
    case ITEM_IR_HOLD:      return irHoldSpeedText(irHoldSpeed);
    case ITEM_CALENDAR_LEAD: return calendarLeadMinutes ? String(calendarLeadMinutes) + " MIN" : String("OFF");
    case ITEM_ABOUT:        return "DeckOS 1.0";
    case ITEM_TUTORIAL:     return tutorialModeEnabled ? "ON" : "OFF";
    case ITEM_PICKUP_WAKE:  return pickupToWakeEnabled ? "ON" : "OFF";
    case ITEM_PHONE_NTFY:   return "OK = QR CODE";
    case ITEM_STARTUP:      return startupValueTextHook ? startupValueTextHook() : String("LAST APP");
    case ITEM_LOCATION:     return homeLocationSummary();
    case ITEM_FAV_TEAM:     return favoriteTeamLabelHook ? favoriteTeamLabelHook() : String("NONE");
    case ITEM_OTA:          return "OK = START";
    case ITEM_REPLAY_TUTORIAL: return "OK = OPEN";
  }
  return "";
}

const char* settingsLabels[SETTINGS_ITEM_COUNT] = { "WI-FI", "TIME ZONE", "CLOCK", "COLOR", "SCANLINES", "BRIGHTNESS", "SYSTEM VOL", "SOUND TEST", "SD CARD", "DEBUG LOG", "BACKGROUND PLAY", "ABOUT", "SCREEN OFF", "BATTERY SAVER", "TIMER VOL", "ALARM VOL", "PAGER RINGER", "QUIET HOURS", "CALENDAR ALERT", "IR POWER", "IR HOLD", "SHARE FILES", "AUTO SLEEP", "TUTORIAL MODE", "STARTUP", "PICK UP WAKE", "PHONE (NTFY)", "LOCATION", "FAVORITE TEAM", "WI-FI UPDATE", "REPLAY TUTORIAL" };

// Settings opens on groups; each group, and each app's own settings (the \ key), edits the same values.
static const uint8_t SETTINGS_GENERAL[]       = { ITEM_LOCATION, ITEM_TIME_ZONE, ITEM_CLOCK_FORMAT, ITEM_FAV_TEAM, ITEM_TUTORIAL, ITEM_STARTUP };
static const uint8_t SETTINGS_DISPLAY[]       = { ITEM_PHOSPHOR, ITEM_SCANLINES, ITEM_BRIGHTNESS };
static const uint8_t SETTINGS_POWER[]         = { ITEM_SCREEN_OFF, ITEM_SAVER, ITEM_AUTO_SLEEP, ITEM_PICKUP_WAKE };
static const uint8_t SETTINGS_SOUND[]         = { ITEM_VOLUME, ITEM_TIMER_VOL, ITEM_ALARM_VOL, ITEM_SOUND_TEST };
static const uint8_t SETTINGS_CONNECTIVITY[]  = { ITEM_WIFI, ITEM_SHARE_FILES, ITEM_PHONE_NTFY };
static const uint8_t SETTINGS_NOTIFICATIONS[] = { ITEM_PAGER_VOL, ITEM_PAGER_QUIET, ITEM_CALENDAR_LEAD };
static const uint8_t SETTINGS_IR_REMOTE[]     = { ITEM_IR_POWER, ITEM_IR_HOLD };
static const uint8_t SETTINGS_PLAYBACK[]      = { ITEM_RADIO_BACKGROUND };
static const uint8_t SETTINGS_SYSTEM[]        = { ITEM_OTA, ITEM_REPLAY_TUTORIAL, ITEM_SD_CARD, ITEM_DEBUG_LOG, ITEM_ABOUT };
struct SettingsGroup { const char* name; const uint8_t* items; uint8_t count; const char* about; };
#define SETTINGS_GROUP(name, items, about) { name, items, (uint8_t)sizeof(items), about }
static const SettingsGroup settingsGroups[] = {
  SETTINGS_GROUP("GENERAL", SETTINGS_GENERAL, "place, time"), SETTINGS_GROUP("DISPLAY", SETTINGS_DISPLAY, "color, brightness"),
  SETTINGS_GROUP("POWER", SETTINGS_POWER, "screen off, sleep"), SETTINGS_GROUP("SOUND", SETTINGS_SOUND, "volumes"),
  SETTINGS_GROUP("CONNECTIVITY", SETTINGS_CONNECTIVITY, "Wi-Fi, files"), SETTINGS_GROUP("NOTIFICATIONS", SETTINGS_NOTIFICATIONS, "alerts"),
  SETTINGS_GROUP("IR REMOTE", SETTINGS_IR_REMOTE, "strength"), SETTINGS_GROUP("PLAYBACK", SETTINGS_PLAYBACK, "in background"),
  SETTINGS_GROUP("SYSTEM", SETTINGS_SYSTEM, "update, SD, about") };
static const int SETTINGS_GROUP_COUNT = sizeof(settingsGroups) / sizeof(settingsGroups[0]);

void saveMenuFlag(const char* key, bool value) {   // Tutorial Mode lives in the main menu's store
  Preferences store;
  if (store.begin("dg_menu", false)) { store.putBool(key, value); store.end(); }
}

// Changes one setting. Returns true when it should be saved with saveSettings() on the way out.
bool changeSettingsItem(int item, int direction, bool enterPressed) {
  switch (item) {
    case ITEM_WIFI: if (enterPressed) runWifiSetup(); return false;
    case ITEM_TIME_ZONE:
      selectedTimeZoneIndex = (selectedTimeZoneIndex + TIME_ZONE_COUNT + direction) % TIME_ZONE_COUNT;
      applyTimeZoneOnly();
      return true;
    case ITEM_CLOCK_FORMAT: use24HourClock = !use24HourClock; return true;
    case ITEM_PHOSPHOR: applyTheme((selectedPhosphorColor + PHOSPHOR_COUNT + direction) % PHOSPHOR_COUNT); return true;
    case ITEM_SCANLINES: scanlinesEnabled = !scanlinesEnabled; return true;
    case ITEM_BRIGHTNESS: {
      int value = screenBrightness + direction * 25; screenBrightness = constrain(value, 10, 255);
      M5Cardputer.Display.setBrightness(screenBrightness); return true;
    }
    case ITEM_VOLUME: {
      int value = speakerVolume + direction * 25; speakerVolume = constrain(value, 0, 255);
      return true;
    }
    case ITEM_SOUND_TEST:
      if (enterPressed) playSoundTestChoice();
      else soundTestChoice = (soundTestChoice + CHIME_COUNT + direction) % CHIME_COUNT;
      return false;
    case ITEM_DEBUG_LOG:
      debugLoggingEnabled = !debugLoggingEnabled;
      logf(LEVEL_INFO, "LOG", "debug lines %s", debugLoggingEnabled ? "on" : "off");
      return true;
    case ITEM_SD_CARD:
      if (enterPressed) { clearScreen(); drawStatusBar("SETTINGS"); drawMessagePanel("SD CARD", "Checking card...", "", false); presentFrame(); mountSdCard(); }
      return false;
    case ITEM_RADIO_BACKGROUND: backgroundRadioEnabled = !backgroundRadioEnabled; return true;
    case ITEM_SCREEN_OFF:
    case ITEM_SAVER: {
      if (!enterPressed) return false;
      String input;
      if (promptForText("IDLE TIME", "Seconds, 0-65535 (0: off)", input, 5, false) &&
          input.length() && strspn(input.c_str(), "0123456789") == input.length() && input.toInt() <= 65535) {
        (item == ITEM_SAVER ? saverSeconds : screenOffSeconds) = input.toInt();
        saveSettings();
      }
      return false;
    }
    case ITEM_TIMER_VOL:
    case ITEM_ALARM_VOL:
    case ITEM_PAGER_VOL: {
      uint8_t& level = item == ITEM_TIMER_VOL ? timerVolume : item == ITEM_ALARM_VOL ? alarmVolume : pagerDingVolume;
      level = constrain((int)level + direction * 25, 0, 255);
      return true;
    }
    case ITEM_PAGER_QUIET: {
      if (!enterPressed) { pagerQuietHoursOn = !pagerQuietHoursOn; return true; }   // left/right: on or off
      String input;
      int start_minute = 0, end_minute = 0;
      if (promptForText("QUIET HOURS", "From-to, 24 h: 22:00-7:00", input, 12, false) && parseQuietHoursText(input.c_str(), &start_minute, &end_minute)) {
        pagerQuietStartMinute = start_minute; pagerQuietEndMinute = end_minute; pagerQuietHoursOn = true; return true;
      }
      return false;
    }
    case ITEM_CALENDAR_LEAD: {
      int current = 0;
      for (size_t choice = 0; choice < sizeof(CALENDAR_LEAD_CHOICES); ++choice) if (CALENDAR_LEAD_CHOICES[choice] == calendarLeadMinutes) current = choice;
      current = (current + (int)sizeof(CALENDAR_LEAD_CHOICES) + direction) % (int)sizeof(CALENDAR_LEAD_CHOICES);
      calendarLeadMinutes = CALENDAR_LEAD_CHOICES[current];
      calendarNextPollMs = 0;   // read the calendar soon after turning it on
      return true;
    }
    case ITEM_IR_POWER: irPowerLevel = (irPowerLevel + IR_POWER_COUNT + direction) % IR_POWER_COUNT; return true;
    case ITEM_IR_HOLD: irHoldSpeed = (irHoldSpeed + IR_HOLD_SPEED_COUNT + direction) % IR_HOLD_SPEED_COUNT; return true;
    case ITEM_SHARE_FILES: if (enterPressed) runShareApp(); return false;
    case ITEM_AUTO_SLEEP: autoSleepMinutes = stepAutoSleepChoice(autoSleepMinutes, direction); return true;
    case ITEM_TUTORIAL: tutorialModeEnabled = !tutorialModeEnabled; saveMenuFlag("tutorial", tutorialModeEnabled); return false;
    case ITEM_STARTUP: if (startupStepHook) startupStepHook(direction); return false;
    case ITEM_PICKUP_WAKE: pickupToWakeEnabled = !pickupToWakeEnabled; return true;
    case ITEM_PHONE_NTFY: if (enterPressed && phoneSetupHook) phoneSetupHook(); return false;
    case ITEM_LOCATION: if (enterPressed) runLocationEditor(); return false;
    case ITEM_FAV_TEAM: if (enterPressed && favoriteTeamHook) favoriteTeamHook(); return false;
    case ITEM_OTA: if (enterPressed && otaUpdateHook) otaUpdateHook(); return false;
    case ITEM_REPLAY_TUTORIAL: if (enterPressed && replayTutorialHook) replayTutorialHook(); return false;
    case ITEM_ABOUT:
      if (enterPressed) {
        for (;;) {
          M5Cardputer.update();
          clearScreen();
          drawStatusBar("ABOUT");
          int cardX = 8, cardY = 22, cardW = SCREEN_WIDTH - 16, cardH = CONTENT_BOTTOM - 26;
          screenCanvas.fillRoundRect(cardX, cardY, cardW, cardH, 5, theme.dark);
          screenCanvas.drawRoundRect(cardX, cardY, cardW, cardH, 5, theme.bright);
          screenCanvas.fillRoundRect(cardX + 8, cardY + 1, cardW - 16, 2, 1, theme.accent);
          screenCanvas.setFont(&fonts::FreeMonoBold9pt7b);
          screenCanvas.setTextDatum(top_left);
          screenCanvas.setTextColor(theme.bright);
          screenCanvas.drawString("DeckOS 1.0", cardX + 10, cardY + 8);
          screenCanvas.drawFastHLine(cardX + 10, cardY + 25, cardW - 20, theme.dim);
          auto infoRow = [&](int y, const char* k, const String& v) {
            screenCanvas.setFont(FONT_SMALL); screenCanvas.setTextDatum(top_left); screenCanvas.setTextColor(theme.info);
            screenCanvas.drawString(k, cardX + 10, y);
            screenCanvas.setTextDatum(top_right); screenCanvas.setTextColor(theme.normal);
            screenCanvas.drawString(v, cardX + cardW - 10, y);
          };
          m5::board_t b = M5.getBoard();
          infoRow(cardY + 32, "BOARD", b == m5::board_t::board_M5CardputerADV ? "Cardputer ADV" : "Cardputer");
          infoRow(cardY + 46, "FREE RAM", String(ESP.getFreeHeap() / 1024) + " KB");
          infoRow(cardY + 60, "SD CARD", sdCardMounted ? sdSizeText((uint64_t)sdCardSizeMegabytes << 20) : String("None"));
          infoRow(cardY + 74, "WI-FI IP", WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString() : "Offline");
          drawHintBar("DEL back");
          presentFrame();
          if (readNavigationKey().any) break;
          waitForNextFrame();
        }
      }
      return false;
  }
  return false;
}

bool isSettingsToggleItem(int item) {
  return item == ITEM_SCANLINES || item == ITEM_DEBUG_LOG || item == ITEM_RADIO_BACKGROUND ||
         item == ITEM_TUTORIAL || item == ITEM_PICKUP_WAKE;
}

bool settingsToggleItemValue(int item) {
  switch (item) {
    case ITEM_SCANLINES: return scanlinesEnabled;
    case ITEM_DEBUG_LOG: return debugLoggingEnabled;
    case ITEM_RADIO_BACKGROUND: return backgroundRadioEnabled;
    case ITEM_TUTORIAL: return tutorialModeEnabled;
    default: return pickupToWakeEnabled;
  }
}

// OK opens these; left and right do nothing there, so the row shows no < >
bool isSettingsOpenItem(int item) {
  static const uint8_t opens[] = { ITEM_WIFI, ITEM_SD_CARD, ITEM_ABOUT, ITEM_SHARE_FILES, ITEM_PHONE_NTFY, ITEM_OTA, ITEM_REPLAY_TUTORIAL, ITEM_LOCATION, ITEM_FAV_TEAM, ITEM_SCREEN_OFF, ITEM_SAVER };
  return memchr(opens, item, sizeof(opens)) != nullptr;
}

int settingsSliderItemLevel(int item) {
  if (item == ITEM_BRIGHTNESS) return screenBrightness;
  if (item == ITEM_VOLUME) return speakerVolume;
  if (item == ITEM_TIMER_VOL) return timerVolume;
  if (item == ITEM_ALARM_VOL) return alarmVolume;
  if (item == ITEM_PAGER_VOL) return pagerDingVolume;
  return -1;
}

void drawSettingsGroupIcon(int group, int x, int centerY, uint16_t color, uint16_t accent) {
  switch (group) {
    case 0: // GENERAL
      screenCanvas.drawCircle(x + 4, centerY, 4, color);
      screenCanvas.fillCircle(x + 4, centerY, 1, accent);
      break;
    case 1: // DISPLAY
      screenCanvas.drawRoundRect(x, centerY - 3, 8, 6, 1, color);
      screenCanvas.fillRect(x + 2, centerY - 1, 4, 2, accent);
      break;
    case 2: // POWER
      screenCanvas.fillTriangle(x + 5, centerY - 4, x + 1, centerY + 1, x + 4, centerY + 1, accent);
      screenCanvas.fillTriangle(x + 3, centerY + 4, x + 7, centerY - 1, x + 4, centerY - 1, accent);
      break;
    case 3: // SOUND
      screenCanvas.fillRect(x + 1, centerY - 1, 2, 3, color);
      screenCanvas.fillTriangle(x + 3, centerY - 1, x + 3, centerY + 1, x + 5, centerY - 3, color);
      screenCanvas.fillTriangle(x + 3, centerY + 1, x + 5, centerY - 3, x + 5, centerY + 3, color);
      screenCanvas.drawFastVLine(x + 7, centerY - 2, 5, accent);
      break;
    case 4: // CONNECTIVITY
      for (int bar = 0; bar < 3; ++bar) {
        int h = 2 + bar * 2;
        screenCanvas.fillRect(x + bar * 3, centerY + 3 - h, 2, h, bar == 2 ? accent : color);
      }
      break;
    case 5: // NOTIFICATIONS
      screenCanvas.fillRoundRect(x + 2, centerY - 3, 4, 5, 2, color);
      screenCanvas.drawFastHLine(x + 1, centerY + 2, 6, accent);
      screenCanvas.drawPixel(x + 4, centerY + 3, accent);
      break;
    case 6: // IR REMOTE
      screenCanvas.drawRoundRect(x + 2, centerY - 2, 4, 6, 1, color);
      screenCanvas.drawFastHLine(x + 2, centerY - 4, 4, accent);
      break;
    case 7: // PLAYBACK
      screenCanvas.fillTriangle(x + 2, centerY - 3, x + 2, centerY + 3, x + 7, centerY, accent);
      break;
    default: // SYSTEM
      screenCanvas.drawRect(x + 1, centerY - 3, 6, 6, color);
      screenCanvas.fillRect(x + 3, centerY - 1, 2, 2, accent);
      break;
  }
}

// A list of settings (a group, or one app's own): up/down pick, left/right or OK change, DEL back.
// rememberedIndex (optional): where the list was last left, so coming back lands on the same row .
void runSettingsList(const char* title, const uint8_t* items, int itemCount, int* rememberedIndex) {
  int selectedIndex = rememberedIndex ? constrain(*rememberedIndex, 0, max(0, itemCount - 1)) : 0, firstVisibleIndex = max(0, selectedIndex - 6);
  struct RememberRow { int* target; int& row; ~RememberRow() { if (target) *target = row; } } rememberRow{ rememberedIndex, selectedIndex };
  bool changed = false;
  for (;;) {
    M5Cardputer.update();
    serviceNetwork();
    KeyPress press = readNavigationKey();
    int item = items[selectedIndex];
    if (press.any) {
      if (press.back) break;
      selectedIndex = stepListSelection(selectedIndex, itemCount, press, true);
      int direction = press.right || press.enter ? 1 : (press.left ? -1 : 0);
      if (direction && changeSettingsItem(item, direction, press.enter)) changed = true;
      item = items[selectedIndex];
    }
    if (selectedIndex < firstVisibleIndex) firstVisibleIndex = selectedIndex;
    if (selectedIndex >= firstVisibleIndex + 7) firstVisibleIndex = selectedIndex - 6;

    clearScreen();
    drawStatusBar(title);
    const int rowHeight = 16, listTop = STATUS_BAR_HEIGHT + 1;
    beginListRows(listTop, rowHeight, selectedIndex - firstVisibleIndex);
    for (int row = 0; row < 7 && firstVisibleIndex + row < itemCount; ++row) {
      int rowItem = items[firstVisibleIndex + row];
      int rowY = listTop + row * rowHeight;
      int midY = rowY + rowHeight / 2;
      bool isSelected = firstVisibleIndex + row == selectedIndex;
      if (isSettingsToggleItem(rowItem)) {
        screenCanvas.setFont(FONT_BODY);
        screenCanvas.setTextDatum(middle_left);
        screenCanvas.setTextColor(isSelected ? theme.selectText : theme.normal);
        screenCanvas.drawString(settingsLabels[rowItem], 7, midY);
        drawTogglePill(SCREEN_WIDTH - 11, midY, settingsToggleItemValue(rowItem), isSelected);
      } else if (settingsSliderItemLevel(rowItem) >= 0) {
        int slider = settingsSliderItemLevel(rowItem);
        screenCanvas.setFont(FONT_BODY);
        screenCanvas.setTextDatum(middle_left);
        screenCanvas.setTextColor(isSelected ? theme.selectText : theme.normal);
        screenCanvas.drawString(settingsLabels[rowItem], 7, midY);
        char pct[6]; snprintf(pct, sizeof(pct), "%d%%", slider * 100 / 255);
        screenCanvas.setFont(FONT_SMALL);
        screenCanvas.setTextDatum(middle_right);
        screenCanvas.setTextColor(isSelected ? theme.selectText : theme.accent);
        screenCanvas.drawString(pct, SCREEN_WIDTH - 11, midY);
        drawSliderBar(SCREEN_WIDTH - 96, midY - 3, 54, 7, slider / 255.0f, rowItem == ITEM_BRIGHTNESS ? theme.accent : theme.bright, isSelected);
      } else {
        screenCanvas.setFont(FONT_BODY);
        String value = settingsValueText(rowItem);
        if (isSelected && !isSettingsOpenItem(rowItem)) value = "< " + value + " >";
        int labelWidth = screenCanvas.textWidth(settingsLabels[rowItem]);
        int valueWidth = constrain((int)screenCanvas.textWidth(value) + 4, 40, SCREEN_WIDTH - 26 - labelWidth);
        drawListRow(rowY, rowHeight, isSelected, settingsLabels[rowItem], value, theme.normal, theme.accent, valueWidth);
      }
      screenCanvas.setFont(FONT_BODY);
    }
    drawScrollbar(listTop, min(itemCount, 7) * rowHeight, firstVisibleIndex, 7, itemCount);
    drawHintBar(item == ITEM_SCREEN_OFF || item == ITEM_SAVER ? "OK type seconds  0 off" :
                item == ITEM_PAGER_QUIET ? "OK type the hours  ,/ on or off" :
                item == ITEM_CALENDAR_LEAD ? "Rings before an event  ,/ change" :
                item == ITEM_WIFI ? "OK choose a network  DEL back" :
                item == ITEM_LOCATION ? "OK enter zip or lat, lon" :
                item == ITEM_FAV_TEAM ? "OK pick team for TODAY screen" :
                item == ITEM_OTA ? "OK start Wi-Fi update server" :
                item == ITEM_TUTORIAL ? "Show/hide WHAT IS THIS? app" :
                item == ITEM_REPLAY_TUTORIAL ? "OK run WHAT IS THIS? again" :
                item == ITEM_AUTO_SLEEP ? "Sleeps if untouched. Hold G0: now" :
                item == ITEM_PICKUP_WAKE ? "Screen off: lift it to turn it on" :
                item == ITEM_PHONE_NTFY ? "Optional: set up ntfy.sh QR" : ";. move  ,/ change  DEL back");
    presentFrame();
    waitForNextFrame();   // paces to ~25 ms a frame instead of a fixed delay after it
  }
  if (changed) saveSettings();
}

void runSettingsApp() {
  static int selectedGroup = 0;
  for (;;) {
    M5Cardputer.update();
    serviceNetwork();
    KeyPress press = readNavigationKey();
    if (press.any) {
      if (press.back) break;
      selectedGroup = stepListSelection(selectedGroup, SETTINGS_GROUP_COUNT, press, true);
      if (press.enter || press.right) {
        const SettingsGroup& group = settingsGroups[selectedGroup];
        static int lastRowInGroup[SETTINGS_GROUP_COUNT] = {};
        runSettingsList(group.name, group.items, group.count, &lastRowInGroup[selectedGroup]);
      }
    }
    clearScreen();
    drawStatusBar("SETTINGS");
    const int rowHeight = 13, listTop = STATUS_BAR_HEIGHT + 1;   // nine groups on one screen
    beginListRows(listTop, rowHeight, selectedGroup);
    for (int row = 0; row < SETTINGS_GROUP_COUNT; ++row) {
      const SettingsGroup& group = settingsGroups[row];
      int rowY = listTop + row * rowHeight;
      int midY = rowY + rowHeight / 2;
      bool sel = row == selectedGroup;
      drawSettingsGroupIcon(row, 6, midY, sel ? theme.selectText : theme.info, sel ? theme.selectText : theme.accent);
      screenCanvas.setFont(FONT_BODY);
      screenCanvas.setTextDatum(middle_left);
      screenCanvas.setTextColor(sel ? theme.selectText : theme.normal);
      screenCanvas.drawString(group.name, 19, midY);
      screenCanvas.setFont(FONT_SMALL);
      screenCanvas.setTextDatum(middle_right);
      screenCanvas.setTextColor(sel ? theme.selectText : theme.dim);
      screenCanvas.drawString(String(group.about) + " >", SCREEN_WIDTH - 9, midY);
    }
    drawHintBar(";. move  OK open  DEL back");
    presentFrame();
    waitForNextFrame();
  }
}
