// =====================================================================
//  POWER MONITOR: where does the battery go while the device sits switched on?
//
//  Off by default (logging costs a little battery itself): "deckos:power on" or the unplug test below turns it on, and it turns itself off
//  at the end of the test or at the next reboot. When on, it changes nothing about how DeckOS runs. It records, every 2 minutes, the things that decide
//  idle battery life, to /deckos/power-log.csv on the SD card (so it keeps recording while unplugged, and a later USB session
//  or Settings > SHARE FILES can read it back):
//    battery mV and percent (averaged over several readings), charging, display state (ON / DIM / OFF), the screen or app open,
//    CPU speed, how busy each CPU core was (FreeRTOS run-time stats), how many times a second the main loop turned, Wi-Fi
//    (connected, signal, power-save mode), free heap and the chip's temperature.
//  While the unit is on USB the battery voltage is not a drain measurement (the charger holds it up), but the CPU load, loop
//  rate, Wi-Fi mode and temperature still are, so those can be checked at the desk.
//
//               deckos:power tour [secs]      TEMPORARY: opens each app in turn and logs what it does while it sits (see below)
//               deckos:power test [mins]      TEMPORARY: steps through Wi-Fi / CPU states for an unplugged run (see below)
//  Serial (PC): deckos:power                  one-line report (CPU load = since the last call); the report itself writes nothing
//               deckos:power log              write a row to the CSV now
//               deckos:power cpu 80|160|240   TEMPORARY test switches, gone at the next reboot
//               deckos:power wifips none|min|max
//  The row layout is checked on the PC (ralph/tests/test_power_log.cpp, power_log_format.h).
// =====================================================================
#pragma once
#include "core.h"
#include "deckos_network.h"
#include "power_log_format.h"
#include <esp_wifi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

static const char* POWER_LOG_FILE = "/deckos/power-log.csv";
static const char* POWER_LOG_OLD_FILE = "/deckos/power-log-old.csv";
static uint32_t powerLogEveryMs = 2UL * 60 * 1000;   // deckos:power every <seconds> changes it until the next reboot
static const size_t POWER_LOG_MAX_BYTES = 300UL * 1024;   // past this the file is renamed to power-log-old.csv and a new one starts

struct PowerCpuMeter {
  uint32_t previousIdleMicros[2] = { 0, 0 };
  uint32_t previousTotalMicros = 0;
  static const int REMEMBERED_TASKS = 32;
  TaskHandle_t previousTaskHandle[REMEMBERED_TASKS] = {};
  uint32_t previousTaskMicros[REMEMBERED_TASKS] = {};
  int previousTaskCount = 0;
  bool hasPrevious = false;
};
static PowerCpuMeter powerLogCpuMeter, powerSerialCpuMeter;
static uint32_t powerLoopTurnsAtLastRow = 0;   // screenLoopTurns when the last CSV row was written
static uint32_t powerLastRowMs = 0;            // millis() when it was written

// How busy each core was since the meter was last read (100 minus the share of time its idle task ran), and which task other than
// the idle ones used the most time. False if it can't tell.
static bool powerMeasureCpuBusy(PowerCpuMeter& meter, int& busyCore0, int& busyCore1, char* topTaskName, size_t topTaskCapacity, int& topTaskPercent) {
  topTaskName[0] = 0; topTaskPercent = 0;
  UBaseType_t taskCount = uxTaskGetNumberOfTasks();
  TaskStatus_t* statuses = (TaskStatus_t*)malloc(taskCount * sizeof(TaskStatus_t));
  if (!statuses) return false;
  uint32_t totalMicros = 0;
  UBaseType_t filled = uxTaskGetSystemState(statuses, taskCount, &totalMicros);
  uint32_t idleMicros[2] = { 0, 0 };
  bool foundIdle[2] = { false, false };
  for (UBaseType_t index = 0; index < filled; ++index) {
    if (!strcmp(statuses[index].pcTaskName, "IDLE0")) { idleMicros[0] = statuses[index].ulRunTimeCounter; foundIdle[0] = true; }
    if (!strcmp(statuses[index].pcTaskName, "IDLE1")) { idleMicros[1] = statuses[index].ulRunTimeCounter; foundIdle[1] = true; }
  }
  if (!foundIdle[0] || !foundIdle[1]) { free(statuses); return false; }
  bool haveWindow = meter.hasPrevious && (uint32_t)(totalMicros - meter.previousTotalMicros) > 0;
  uint32_t windowMicros = totalMicros - meter.previousTotalMicros;
  uint32_t idleWindow[2] = { idleMicros[0] - meter.previousIdleMicros[0], idleMicros[1] - meter.previousIdleMicros[1] };
  uint32_t topTaskMicros = 0;
  const char* topName = "";
  if (haveWindow) {
    for (UBaseType_t index = 0; index < filled; ++index) {
      if (!strncmp(statuses[index].pcTaskName, "IDLE", 4)) continue;
      for (int old = 0; old < meter.previousTaskCount; ++old) {
        if (meter.previousTaskHandle[old] != statuses[index].xHandle) continue;
        uint32_t used = statuses[index].ulRunTimeCounter - meter.previousTaskMicros[old];
        if (used > topTaskMicros) { topTaskMicros = used; topName = statuses[index].pcTaskName; }
        break;
      }
    }
    snprintf(topTaskName, topTaskCapacity, "%s", topName);
    topTaskPercent = powerBusyPercent(windowMicros - (topTaskMicros < windowMicros ? topTaskMicros : windowMicros), windowMicros);
  }
  meter.previousTaskCount = filled < (UBaseType_t)PowerCpuMeter::REMEMBERED_TASKS ? (int)filled : PowerCpuMeter::REMEMBERED_TASKS;
  for (int index = 0; index < meter.previousTaskCount; ++index) { meter.previousTaskHandle[index] = statuses[index].xHandle; meter.previousTaskMicros[index] = statuses[index].ulRunTimeCounter; }
  free(statuses);
  meter.previousTotalMicros = totalMicros;
  meter.previousIdleMicros[0] = idleMicros[0]; meter.previousIdleMicros[1] = idleMicros[1];
  meter.hasPrevious = true;
  if (!haveWindow) { busyCore0 = busyCore1 = -1; return true; }   // first reading: nothing to compare with yet
  busyCore0 = powerBusyPercent(idleWindow[0], windowMicros);
  busyCore1 = powerBusyPercent(idleWindow[1], windowMicros);
  return true;
}

// Several readings a few ms apart, so one Wi-Fi burst can't skew the voltage.
static int powerBatteryMillivolts() {
  long total = 0;
  const int readings = 8;
  for (int reading = 0; reading < readings; ++reading) { total += M5Cardputer.Power.getBatteryVoltage(); delay(2); }
  return (int)(total / readings);
}

static const char* powerWifiPowerSaveName() {
  wifi_ps_type_t mode;
  if (WiFi.getMode() == WIFI_OFF || esp_wifi_get_ps(&mode) != ESP_OK) return "n/a";
  return mode == WIFI_PS_NONE ? "none" : mode == WIFI_PS_MIN_MODEM ? "min" : "max";
}

static PowerLogRow powerTakeRow(PowerCpuMeter& cpuMeter, uint32_t loopCalls, uint32_t windowMs) {
  PowerLogRow row;
  row.uptimeSeconds = millis() / 1000;
  struct tm localTime;
  if (readLocalTime(localTime)) snprintf(row.clockText, sizeof(row.clockText), "%04d-%02d-%02d %02d:%02d", localTime.tm_year + 1900, localTime.tm_mon + 1, localTime.tm_mday, localTime.tm_hour, localTime.tm_min);
  row.batteryMillivolts = powerBatteryMillivolts();
  row.batteryPercent = M5Cardputer.Power.getBatteryLevel();
  row.charging = M5Cardputer.Power.isCharging() ? 1 : 0;
  snprintf(row.display, sizeof(row.display), "%s", displayTimedOut ? "OFF" : screenDimmed ? "DIM" : "ON");
  snprintf(row.screen, sizeof(row.screen), "%s", currentScreenTitle[0] ? currentScreenTitle : "MENU");
  row.cpuMegahertz = getCpuFrequencyMhz();
  if (!powerMeasureCpuBusy(cpuMeter, row.busyCore0, row.busyCore1, row.topTask, sizeof(row.topTask), row.topTaskPercent)) row.busyCore0 = row.busyCore1 = -1;
  row.loopsPerSecond = windowMs ? (int)((uint64_t)loopCalls * 1000 / windowMs) : 0;
  row.wifiConnected = WiFi.status() == WL_CONNECTED ? 1 : 0;
  row.wifiSignalDbm = row.wifiConnected ? WiFi.RSSI() : 0;
  snprintf(row.wifiPowerSave, sizeof(row.wifiPowerSave), "%s", powerWifiPowerSaveName());
  row.freeHeapKilobytes = ESP.getFreeHeap() / 1024;
  row.lowestHeapKilobytes = ESP.getMinFreeHeap() / 1024;
  row.chipTemperatureTenths = (int)(temperatureRead() * 10.0f);
  return row;
}

static void powerWriteRow(const PowerLogRow& row, const char* event) {
  char line[200];
  powerFormatRow(row, event, line, sizeof(line));
  logf(LEVEL_INFO, "POWER", "%s", line);
  if (!sdCardMounted) return;
  size_t existingBytes = 0;
  bool exists = SD.exists(POWER_LOG_FILE);
  if (exists) { File existing = SD.open(POWER_LOG_FILE, FILE_READ); if (existing) { existingBytes = existing.size(); existing.close(); } }
  if (exists && existingBytes > POWER_LOG_MAX_BYTES) {
    SD.remove(POWER_LOG_OLD_FILE);
    SD.rename(POWER_LOG_FILE, POWER_LOG_OLD_FILE);
    exists = false;
  }
  File file = SD.open(POWER_LOG_FILE, FILE_APPEND);
  if (!file) return;
  if (!exists) file.println(powerLogHeader());
  file.println(line);
  file.close();
}

static void powerWriteRowNow(const char* event) {
  uint32_t now = millis();
  PowerLogRow row = powerTakeRow(powerLogCpuMeter, screenLoopTurns - powerLoopTurnsAtLastRow, powerLastRowMs ? now - powerLastRowMs : 0);
  powerWriteRow(row, event);
  powerLoopTurnsAtLastRow = screenLoopTurns;
  powerLastRowMs = now;
}

// Called from serviceBackgroundTasks(): every frame of every screen, also while the display is asleep. The loop rate comes from
// screenLoopTurns (one per presentFrame()).
static void servicePowerTest();
static void servicePowerTour();
static const char* powerCurrentTestName();
static bool powerLoggingOn = false;   // OFF unless a test or "deckos:power on" asked for it: logging costs a little battery itself

static void powerStartLogging() {
  if (powerLoggingOn) return;
  powerLoggingOn = true;
  powerLastRowMs = millis();
  powerLoopTurnsAtLastRow = screenLoopTurns;
  powerWriteRowNow("start");
}
static void powerStopLogging() {
  if (!powerLoggingOn) return;
  powerWriteRowNow("stop");
  powerLoggingOn = false;
}

static void servicePowerMonitor() {
  servicePowerTest();
  servicePowerTour();
  if (!powerLoggingOn) return;
  uint32_t now = millis();
  if (now - powerLastRowMs < powerLogEveryMs) return;
  PowerLogRow row = powerTakeRow(powerLogCpuMeter, screenLoopTurns - powerLoopTurnsAtLastRow, now - powerLastRowMs);
  powerWriteRow(row, powerCurrentTestName());
  powerLoopTurnsAtLastRow = screenLoopTurns;
  powerLastRowMs = now;
}

// While a test or tour runs the screen goes dim after 10 s and off after 20 s (instead of 60 / 180), so the display-off state is reached
// quickly. RAM only: the saved Settings are untouched, and the normal timers come back when the last test or tour ends.
static bool powerShortTimersActive = false;
static uint16_t powerSavedScreenOffSeconds = 0, powerSavedSaverSeconds = 0;
static void powerUseShortScreenTimers(bool wanted) {
  if (wanted && !powerShortTimersActive) {
    powerSavedScreenOffSeconds = screenOffSeconds; powerSavedSaverSeconds = saverSeconds;
    screenOffSeconds = 20; saverSeconds = 10;
    powerShortTimersActive = true;
  } else if (!wanted && powerShortTimersActive) {
    screenOffSeconds = powerSavedScreenOffSeconds; saverSeconds = powerSavedSaverSeconds;
    powerShortTimersActive = false;
  }
}

// ---------------------------------------------------------------- the unplug test
// deckos:power test [minutes per step]  (default 10): steps through the states below on a timer so the battery itself shows which
// one matters. A baseline run sits between every change, so a slow drift in the battery doesn't look like an effect. Leave the
// display to turn itself off, unplug, and leave it. Each row's last column carries the step name. Ends by itself (or: power test stop)
// and puts everything back; a reboot also ends it.
struct PowerTestStep { const char* name; int cpuMegahertz; wifi_ps_type_t powerSave; bool wifiOn; };
static const PowerTestStep POWER_TEST_STEPS[] = {
  { "base",    240, WIFI_PS_NONE,      true  },   // how DeckOS runs today
  { "psmin",   240, WIFI_PS_MIN_MODEM, true  },   // Wi-Fi modem sleep
  { "base",    240, WIFI_PS_NONE,      true  },
  { "cpu80",    80, WIFI_PS_NONE,      true  },   // slower CPU
  { "base",    240, WIFI_PS_NONE,      true  },
  { "wifioff", 240, WIFI_PS_NONE,      false },   // radio off completely
  { "base",    240, WIFI_PS_NONE,      true  },
  { "wifi40",   40, WIFI_PS_NONE,      false },   // radio off and the CPU at 40 MHz (Wi-Fi can't run below 80)
  { "base",    240, WIFI_PS_NONE,      true  },
};
static const int POWER_TEST_STEP_COUNT = sizeof(POWER_TEST_STEPS) / sizeof(POWER_TEST_STEPS[0]);
static int powerTestStep = -1;                  // -1 = no test running
static uint32_t powerTestStepStartedMs = 0, powerTestStepMs = 10UL * 60 * 1000;

static void powerWriteRowNow(const char* event);

static void powerApplyTestStep(int stepIndex) {
  const PowerTestStep& step = POWER_TEST_STEPS[stepIndex];
  setCpuFrequencyMhz(step.cpuMegahertz);
  if (!step.wifiOn && WiFi.getMode() != WIFI_OFF) { WiFi.disconnect(true, false); WiFi.mode(WIFI_OFF); }
  if (step.wifiOn && WiFi.getMode() == WIFI_OFF) startWifiConnection();
  if (step.wifiOn && WiFi.status() == WL_CONNECTED) esp_wifi_set_ps(step.powerSave);
  powerTestStepStartedMs = millis();
  logf(LEVEL_INFO, "POWER", "test step %d of %d: %s", stepIndex + 1, POWER_TEST_STEP_COUNT, step.name);
  powerWriteRowNow(step.name);   // a row at the exact moment of the change
}

static void powerEndTest() {
  powerTestStep = -1;
  setCpuFrequencyMhz(240);
  if (WiFi.getMode() == WIFI_OFF) startWifiConnection();
  powerWriteRowNow("test-end");
  powerStopLogging();
  powerUseShortScreenTimers(false);
  logf(LEVEL_INFO, "POWER", "test finished, settings back to normal and logging off");
}

// Once a second from servicePowerMonitor(): moves to the next step, and re-applies the power-save mode after a reconnect (joining Wi-Fi resets it).
static void servicePowerTest() {
  if (powerTestStep < 0) return;
  static uint32_t lastCheckMs = 0;
  uint32_t now = millis();
  if (now - lastCheckMs < 1000) return;
  lastCheckMs = now;
  if (now - powerTestStepStartedMs >= powerTestStepMs) {
    if (powerTestStep + 1 >= POWER_TEST_STEP_COUNT) { powerEndTest(); return; }
    powerApplyTestStep(++powerTestStep);
    return;
  }
  const PowerTestStep& step = POWER_TEST_STEPS[powerTestStep];
  wifi_ps_type_t mode;
  if (step.wifiOn && WiFi.status() == WL_CONNECTED && esp_wifi_get_ps(&mode) == ESP_OK && mode != step.powerSave) esp_wifi_set_ps(step.powerSave);
}

static const char* powerCurrentTestName();   // defined after the tour (it names the tour app too)

static void powerBeginTest(int minutesPerStep) {
  powerTestStepMs = (uint32_t)(minutesPerStep >= 1 && minutesPerStep <= 60 ? minutesPerStep : 10) * 60UL * 1000;
  powerTestStep = 0;
  powerLogEveryMs = 2UL * 60 * 1000;
  powerUseShortScreenTimers(true);
  powerStartLogging();
  powerApplyTestStep(0);
}

// ---------------------------------------------------------------- the app tour
// deckos:power tour [seconds per app]  (default 90, 10-600): opens each app in turn through its menu shortcut (injected keys), lets
// it sit, and logs a row every 20 s tagged tour:<shortcut letter>. So the log shows what each app costs while it just sits there, and
// (on battery) what the battery did meanwhile. During the tour the screen goes dim after 10 s and off after 20 s instead of 60 / 180
// (RAM only, put back at the end). Ends by itself, or "power tour stop"; a reboot also ends it. Logging is off again afterwards.
static const char POWER_TOUR_APPS[] = "RPMWCTNSAOBDHXKILF";   // every app except G (Pager restarts the device) and V (Recorder)
static int powerTourIndex = -1;                                 // -1 = no tour running
static uint32_t powerTourSlotMs = 90UL * 1000, powerTourSlotStartedMs = 0;
static uint32_t powerTourSavedLogEveryMs = 0;
static int powerChainTestMinutes = 0;                           // > 0: when the tour ends, go straight on into the Wi-Fi / CPU test
static char powerTourEvent[8] = "";

static void powerQueueTourKeys(char appLetter) {
  KeyPress back; back.any = true; back.fn = true; back.typedCharacter = '`'; back.escape = true;
  queueInjectedKey(back); queueInjectedKey(back);   // out of whatever is open (a second one for an app's inner screen)
  if (appLetter) { KeyPress open; open.any = true; open.typedCharacter = appLetter; queueInjectedKey(open); }
}

static void powerOpenTourApp(int index) {
  if (powerTourEvent[0]) powerWriteRowNow(powerTourEvent);   // closes the previous app's last window with its own tag
  powerQueueTourKeys(POWER_TOUR_APPS[index]);
  snprintf(powerTourEvent, sizeof(powerTourEvent), "tour:%c", POWER_TOUR_APPS[index]);
  powerTourSlotStartedMs = millis();
  logf(LEVEL_INFO, "POWER", "tour: app %d of %d (%c)", index + 1, (int)strlen(POWER_TOUR_APPS), POWER_TOUR_APPS[index]);
}

static void powerEndTour() {
  if (powerTourEvent[0]) powerWriteRowNow(powerTourEvent);
  powerQueueTourKeys(0);
  powerTourIndex = -1;
  powerTourEvent[0] = 0;
  powerLogEveryMs = powerTourSavedLogEveryMs;
  if (powerChainTestMinutes > 0) {
    int minutes = powerChainTestMinutes;
    powerChainTestMinutes = 0;
    logf(LEVEL_INFO, "POWER", "tour finished, the Wi-Fi / CPU test follows");
    powerBeginTest(minutes);
    return;
  }
  powerStopLogging();
  powerUseShortScreenTimers(false);
  logf(LEVEL_INFO, "POWER", "tour finished: screen timers back, logging off");
}

static void powerStartTour(uint32_t slotSeconds) {
  powerTourSlotMs = slotSeconds * 1000UL;
  powerTourSavedLogEveryMs = powerLogEveryMs;
  powerUseShortScreenTimers(true);
  powerLogEveryMs = 20UL * 1000;
  powerTourEvent[0] = 0;
  powerStartLogging();
  powerTourIndex = 0;
  powerOpenTourApp(0);
}

static void servicePowerTour() {
  if (powerTourIndex < 0) return;
  static uint32_t lastCheckMs = 0;
  uint32_t now = millis();
  if (now - lastCheckMs < 1000) return;
  lastCheckMs = now;
  if (now - powerTourSlotStartedMs < powerTourSlotMs) return;
  if (powerTourIndex + 1 >= (int)strlen(POWER_TOUR_APPS)) { powerEndTour(); return; }
  powerOpenTourApp(++powerTourIndex);
}

static const char* powerCurrentTestName() { return powerTestStep >= 0 ? POWER_TEST_STEPS[powerTestStep].name : powerTourEvent; }

// ---------------------------------------------------------------- serial
static void handlePowerCommand(const char* arguments) {
  static uint32_t lastReportMs = 0;
  static uint32_t loopTurnsAtLastReport = 0;
  char word[16] = "";
  int value = 0;
  sscanf(arguments, "%15s %d", word, &value);
  if (!strcmp(word, "cpu")) {
    if (value != 80 && value != 160 && value != 240) { reportSerialResult(currentSerialTestName(), false, "use power cpu 80|160|240"); return; }
    setCpuFrequencyMhz(value);
    reportSerialResult(currentSerialTestName(), true, "cpu %d MHz (until the next reboot)", (int)getCpuFrequencyMhz());
    return;
  }
  if (!strcmp(word, "wifi")) {   // power wifi on|off: the radio itself (for a USB power meter); off until you say on or reboot
    char stateName[8] = "";
    sscanf(arguments, "%*s %7s", stateName);
    if (!strcmp(stateName, "off")) { WiFi.disconnect(true, false); WiFi.mode(WIFI_OFF); }
    else if (!strcmp(stateName, "on")) { if (WiFi.getMode() == WIFI_OFF) startWifiConnection(); }
    else { reportSerialResult(currentSerialTestName(), false, "use power wifi on|off"); return; }
    reportSerialResult(currentSerialTestName(), true, "wifi %s", WiFi.getMode() == WIFI_OFF ? "off" : "on");
    return;
  }
  if (!strcmp(word, "quick")) {   // power quick on|off: the screen dims after 10 s and goes dark after 20 s, to reach idle fast
    char stateName[8] = "";
    sscanf(arguments, "%*s %7s", stateName);
    if (strcmp(stateName, "on") && strcmp(stateName, "off")) { reportSerialResult(currentSerialTestName(), false, "use power quick on|off"); return; }
    powerUseShortScreenTimers(!strcmp(stateName, "on"));
    reportSerialResult(currentSerialTestName(), true, "short screen timers %s", powerShortTimersActive ? "on" : "off");
    return;
  }
  if (!strcmp(word, "wifips")) {
    char modeName[8] = "";
    sscanf(arguments, "%*s %7s", modeName);
    wifi_ps_type_t mode = !strcmp(modeName, "none") ? WIFI_PS_NONE : !strcmp(modeName, "max") ? WIFI_PS_MAX_MODEM : WIFI_PS_MIN_MODEM;
    if (strcmp(modeName, "none") && strcmp(modeName, "min") && strcmp(modeName, "max")) { reportSerialResult(currentSerialTestName(), false, "use power wifips none|min|max"); return; }
    esp_err_t result = esp_wifi_set_ps(mode);
    reportSerialResult(currentSerialTestName(), result == ESP_OK, "wifi power save %s (until the next reboot)", powerWifiPowerSaveName());
    return;
  }
  if (!strcmp(word, "tour")) {
    char argument[8] = "";
    sscanf(arguments, "%*s %7s", argument);
    if (!strcmp(argument, "stop")) { powerChainTestMinutes = 0; if (powerTourIndex >= 0) powerEndTour(); reportSerialResult(currentSerialTestName(), true, "tour stopped"); return; }
    if (powerTourIndex >= 0 || powerTestStep >= 0) { reportSerialResult(currentSerialTestName(), false, "a tour or test is already running (power tour stop / power test stop)"); return; }
    int seconds = atoi(argument), chainMinutes = 0;
    char chainWord[8] = "";
    if (sscanf(arguments, "%*s %*s %7s %d", chainWord, &chainMinutes) == 2 && !strcmp(chainWord, "test")) powerChainTestMinutes = chainMinutes > 0 ? chainMinutes : 10;
    if (seconds < 10 || seconds > 600) seconds = 90;
    powerStartTour((uint32_t)seconds);
    reportSerialResult(currentSerialTestName(), true, "tour started: %d apps, %d s each, about %d min%s", (int)strlen(POWER_TOUR_APPS), seconds, (int)(strlen(POWER_TOUR_APPS) * seconds / 60), powerChainTestMinutes ? ", then the Wi-Fi / CPU test" : "");
    return;
  }
  if (!strcmp(word, "dump")) {   // the CSV, line by line (read it with the PC attached and listening)
    File file = SD.open(POWER_LOG_FILE, FILE_READ);
    if (!file) { reportSerialResult(currentSerialTestName(), false, "no power log on the SD card"); return; }
    int lines = 0;
    while (file.available()) {
      String line = file.readStringUntil('\n'); line.trim();
      if (!line.length()) continue;
      Serial.print("POWERROW "); Serial.println(line);
      ++lines;
      delay(12);   // the USB serial buffer is small
    }
    file.close();
    reportSerialResult(currentSerialTestName(), true, "%d lines", lines);
    return;
  }
  if (!strcmp(word, "delete")) {   // wipes the log files (cleanup after the investigation)
    bool removed = SD.remove(POWER_LOG_FILE);
    SD.remove(POWER_LOG_OLD_FILE);
    reportSerialResult(currentSerialTestName(), true, removed ? "power log deleted" : "no power log to delete");
    return;
  }
  if (!strcmp(word, "on")) { powerStartLogging(); reportSerialResult(currentSerialTestName(), true, "logging on, a row every %lu s (off again with power off or a reboot)", (unsigned long)(powerLogEveryMs / 1000)); return; }
  if (!strcmp(word, "off")) { powerStopLogging(); reportSerialResult(currentSerialTestName(), true, "logging off"); return; }
  if (!strcmp(word, "every")) {
    if (value < 10 || value > 3600) { reportSerialResult(currentSerialTestName(), false, "use power every <10-3600 seconds>"); return; }
    powerLogEveryMs = (uint32_t)value * 1000;
    reportSerialResult(currentSerialTestName(), true, "a row every %d s (until the next reboot)", value);
    return;
  }
  if (!strcmp(word, "test")) {
    char argument[8] = "";
    sscanf(arguments, "%*s %7s", argument);
    if (!strcmp(argument, "stop")) { if (powerTestStep >= 0) powerEndTest(); reportSerialResult(currentSerialTestName(), true, "test stopped"); return; }
    powerBeginTest(atoi(argument));
    reportSerialResult(currentSerialTestName(), true, "test started: %d steps of %lu min (%lu min in all). Let the display turn off, unplug, leave it.", POWER_TEST_STEP_COUNT, (unsigned long)(powerTestStepMs / 60000), (unsigned long)(powerTestStepMs / 60000 * POWER_TEST_STEP_COUNT));
    return;
  }
  if (!strcmp(word, "log")) {
    powerWriteRowNow("manual");
    reportSerialResult(currentSerialTestName(), true, "row written to %s", POWER_LOG_FILE);
    return;
  }
  uint32_t now = millis();
  uint32_t windowMs = lastReportMs ? now - lastReportMs : now;
  PowerLogRow row = powerTakeRow(powerSerialCpuMeter, screenLoopTurns - loopTurnsAtLastReport, windowMs);
  loopTurnsAtLastReport = screenLoopTurns;
  lastReportMs = now;
  // Short on purpose: the USB serial buffer cuts long lines. The full row goes to the SD log.
  reportSerialResult(currentSerialTestName(), true, "temp=%d.%dC batt=%dmV %d%% disp=%s cpu=%d busy=%d/%d fps=%d wifi=%d %ddBm ps=%s heap=%luK top=%s:%d win=%lus",
                     row.chipTemperatureTenths / 10, abs(row.chipTemperatureTenths % 10), row.batteryMillivolts, row.batteryPercent, row.display,
                     row.cpuMegahertz, row.busyCore0, row.busyCore1, row.loopsPerSecond, row.wifiConnected, row.wifiSignalDbm, row.wifiPowerSave,
                     (unsigned long)row.freeHeapKilobytes, row.topTask[0] ? row.topTask : "-", row.topTaskPercent, (unsigned long)(windowMs / 1000));
}

static void registerPowerCommands() { registerSerialCommand("power", handlePowerCommand); }
