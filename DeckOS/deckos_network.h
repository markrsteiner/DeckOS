// =====================================================================
//  Wi-Fi, internet time (NTP), and saved settings
// =====================================================================
#pragma once
#include "core.h"
#include <esp_attr.h>
#include <esp_rtc_time.h>
#include <esp_netif_sntp.h>
#include <esp_system.h>
#include <sys/time.h>
#include <type_traits>

struct TimeZoneChoice { const char* label; const char* posixRule; };
const TimeZoneChoice timeZoneChoices[] = {
  { "EASTERN",  "EST5EDT,M3.2.0,M11.1.0" },
  { "CENTRAL",  "CST6CDT,M3.2.0,M11.1.0" },
  { "MOUNTAIN", "MST7MDT,M3.2.0,M11.1.0" },
  { "ARIZONA",  "MST7" },
  { "PACIFIC",  "PST8PDT,M3.2.0,M11.1.0" },
  { "UTC",      "UTC0" },
};
const int TIME_ZONE_COUNT = sizeof(timeZoneChoices) / sizeof(timeZoneChoices[0]);

String savedWifiName = "";       // the network chosen most recently = the first of knownWifiNetworks
String savedWifiPassword = "";
// Networks Wi-Fi has been set up on (home, a phone's hotspot...), most recently chosen first, at most 6. Stored in NVS as
// one string "name<US>password<LF>...". The connection tries them in this order and falls back down the list.
struct KnownNetwork { String name, password; };
static const int MAX_KNOWN_NETWORKS = 6;
std::vector<KnownNetwork> knownWifiNetworks;
void saveSettings();

void rememberWifiNetwork(const String& name, const String& password) {
  if (!name.length()) return;
  for (size_t index = 0; index < knownWifiNetworks.size(); ++index)
    if (knownWifiNetworks[index].name == name) { knownWifiNetworks.erase(knownWifiNetworks.begin() + index); break; }
  knownWifiNetworks.insert(knownWifiNetworks.begin(), { name, password });
  while ((int)knownWifiNetworks.size() > MAX_KNOWN_NETWORKS) knownWifiNetworks.pop_back();
  savedWifiName = knownWifiNetworks[0].name; savedWifiPassword = knownWifiNetworks[0].password;
}

void forgetWifiNetwork(const String& name) {
  for (size_t index = 0; index < knownWifiNetworks.size(); ++index)
    if (knownWifiNetworks[index].name == name) { knownWifiNetworks.erase(knownWifiNetworks.begin() + index); break; }
  savedWifiName = knownWifiNetworks.empty() ? String("") : knownWifiNetworks[0].name;
  savedWifiPassword = knownWifiNetworks.empty() ? String("") : knownWifiNetworks[0].password;
}

bool isKnownWifiNetwork(const String& name) {
  for (auto& known : knownWifiNetworks) if (known.name == name) return true;
  return false;
}

String knownWifiPassword(const String& name) {
  for (auto& known : knownWifiNetworks) if (known.name == name) return known.password;
  return String("");
}
uint8_t selectedTimeZoneIndex = 0;
uint8_t speakerVolume = 140;        // 0-255, M5 speaker master volume
uint8_t screenBrightness = 120;     // 0-255
uint8_t micSetupMode = 2;           // which mic setup the recorder uses (see MIC TEST in the recorder)
bool backgroundRadioEnabled = false;
static std::atomic<bool> wifiAddressReady{false};
static std::atomic<bool> internetTimeUpdated{false};
static bool hasReceivedInternetTime = false;

struct RestartClockState {
  struct timeval wallTime;
  uint64_t rtcAtSaveUs;
  uint32_t magic;
};
RTC_NOINIT_ATTR RestartClockState restartClockState;
constexpr uint32_t RESTART_CLOCK_MAGIC = 0x67434C4B;

uint64_t elapsedRestartUs(uint64_t rtcAtSaveUs, uint64_t longestAllowedUs = 60000000) {
  // The RTC counter still runs between boots. Ignore a calibration discontinuity.
  uint64_t rtcNowUs = esp_rtc_get_time_us();
  return rtcNowUs >= rtcAtSaveUs && rtcNowUs - rtcAtSaveUs < longestAllowedUs ? rtcNowUs - rtcAtSaveUs : 0;
}

RTC_NOINIT_ATTR uint32_t bedsideSleepMagic;   // set just before a bedside deep sleep (the reset reason isn't reliable over USB: it reads "USB reset")
constexpr uint32_t BEDSIDE_SLEEP_MAGIC = 0x67534C50;
// Measured on one Cardputer: a 600 s deep-sleep timer ended after 586 s of real time (the 150 kHz RC timer runs ~2.4 % fast).
// Real seconds = timer seconds x 976 / 1000; used both to size the timer and to restore the clock. The wake margin (3 min + 2 %) covers the rest.
constexpr uint32_t BEDSIDE_RTC_REAL_PER_1000 = 976;
static char restoreDiagnosis[110] = "";
static bool bootWokeFromDeepSleep = false;   // this boot is the end of a deep sleep (G0 or the wake timer), not a power-on or a restart
RTC_NOINIT_ATTR int32_t lastWakeClockErrorSeconds;   // kept for deckos:wakereport
RTC_NOINIT_ATTR uint32_t lastWakeClockErrorMagic;
RTC_NOINIT_ATTR uint32_t lastWakeSleptSeconds;
static int64_t clockAfterWakeEpoch = 0;       // what the clock said right after a deep sleep, to log how far off it was at the next internet sync
static uint32_t clockAfterWakeUptimeMs = 0;

void saveClockBeforeRestart() {
  restartClockState.magic = 0;
  struct timeval wallTime;
  if (gettimeofday(&wallTime, nullptr) != 0 || wallTime.tv_sec < FIRST_VALID_CLOCK_EPOCH) return;
  restartClockState.wallTime = wallTime;
  restartClockState.rtcAtSaveUs = esp_rtc_get_time_us();
  restartClockState.magic = RESTART_CLOCK_MAGIC;
}

void restoreClockAfterRestart() {
  bool wasSaved = restartClockState.magic == RESTART_CLOCK_MAGIC;
  snprintf(restoreDiagnosis, sizeof(restoreDiagnosis), "restore check: reset reason %d, clock saved %d, bedside flag %d, rtc %llu s", (int)esp_reset_reason(), (int)wasSaved, (int)(bedsideSleepMagic == BEDSIDE_SLEEP_MAGIC), (unsigned long long)(esp_rtc_get_time_us() / 1000000));
  restartClockState.magic = 0;
  bool wokeFromBedsideSleep = bedsideSleepMagic == BEDSIDE_SLEEP_MAGIC && esp_reset_reason() != ESP_RST_POWERON;
  bedsideSleepMagic = 0;
  bootWokeFromDeepSleep = wokeFromBedsideSleep;
  if (!wasSaved || (esp_reset_reason() != ESP_RST_SW && !wokeFromBedsideSleep)) return;
  struct timeval restored = restartClockState.wallTime;
  if (restored.tv_sec < FIRST_VALID_CLOCK_EPOCH || restored.tv_usec < 0 || restored.tv_usec >= 1000000) return;

  uint64_t totalUs = elapsedRestartUs(restartClockState.rtcAtSaveUs, wokeFromBedsideSleep ? 45ULL * 24 * 3600 * 1000000 : 60000000);
  if (wokeFromBedsideSleep) totalUs = totalUs * BEDSIDE_RTC_REAL_PER_1000 / 1000;
  totalUs += restored.tv_usec;
  restored.tv_sec += totalUs / 1000000;
  restored.tv_usec = totalUs % 1000000;
  if (settimeofday(&restored, nullptr) == 0) {
    logf(LEVEL_INFO, "CLOCK", "kept across %s (%lld s after it was saved)", wokeFromBedsideSleep ? "deep sleep" : "restart", (long long)(totalUs / 1000000));
    if (wokeFromBedsideSleep) { clockAfterWakeEpoch = restored.tv_sec; clockAfterWakeUptimeMs = millis(); lastWakeSleptSeconds = (uint32_t)(totalUs / 1000000); lastWakeClockErrorMagic = 0;
      Preferences wakeNotes; if (wakeNotes.begin("dg_bed", false)) { wakeNotes.putUInt("slept", lastWakeSleptSeconds); wakeNotes.putULong64("wakeepoch", (uint64_t)restored.tv_sec); wakeNotes.end(); } }
  }
  else logf(LEVEL_WARN, "CLOCK", "couldn't restore saved time");
}

struct RestartTimerState {
  uint64_t rtcAtSaveUs;
  uint32_t millisAtSave;
  uint32_t setSeconds, remainingMs;
  uint32_t snoozeRemainingMs[3];
  uint8_t running, pendingAlerts, snoozedAlerts;
  int lastAlarmLocalMinute;
  uint8_t pomodoroState[sizeof(PomodoroTimer)];
  uint32_t magic;
};
RTC_NOINIT_ATTR RestartTimerState restartTimerState;
constexpr uint32_t RESTART_TIMER_MAGIC = 0x6754494D;
static_assert(std::is_trivially_copyable<PomodoroTimer>::value, "Pomodoro restart state must be copyable");

void saveDeckOSBeforeRestart() {
  saveClockBeforeRestart();
  serviceBackgroundTasks();
  restartTimerState.magic = 0;
  uint32_t now = millis();
  restartTimerState.rtcAtSaveUs = esp_rtc_get_time_us();
  restartTimerState.millisAtSave = now;
  restartTimerState.setSeconds = countdownSetSeconds;
  restartTimerState.running = countdownRunning;
  restartTimerState.remainingMs = countdownRunning ? max<int32_t>(0, countdownEndsAtMs - now) : countdownRemainingMsWhenPaused;
  restartTimerState.pendingAlerts = pendingBackgroundAlerts;
  restartTimerState.snoozedAlerts = snoozedBackgroundAlerts;
  for (int index = 0; index < 3; ++index)
    restartTimerState.snoozeRemainingMs[index] = max<int32_t>(0, backgroundSnoozeDeadlines[index] - now);
  restartTimerState.lastAlarmLocalMinute = lastAlarmMinute;
  memcpy(restartTimerState.pomodoroState, &pomodoroTimer, sizeof(pomodoroTimer));
  restartTimerState.magic = RESTART_TIMER_MAGIC;
}

void restoreTimersAfterRestart() {
  bool wasSaved = restartTimerState.magic == RESTART_TIMER_MAGIC;
  restartTimerState.magic = 0;
  if (!wasSaved || (esp_reset_reason() != ESP_RST_SW && !bootWokeFromDeepSleep)) return;
  // After a deep sleep the timers keep counting too: the RTC counter ran meanwhile (a little fast, like the clock).
  uint64_t elapsedUs = elapsedRestartUs(restartTimerState.rtcAtSaveUs, bootWokeFromDeepSleep ? 45ULL * 24 * 3600 * 1000000 : 60000000);
  if (bootWokeFromDeepSleep) elapsedUs = elapsedUs * BEDSIDE_RTC_REAL_PER_1000 / 1000;
  uint32_t elapsedMs = (uint32_t)min<uint64_t>(elapsedUs / 1000, 0xFFFFFFFFULL);
  uint32_t now = millis();
  countdownSetSeconds = restartTimerState.setSeconds;
  countdownRemainingMsWhenPaused = restartTimerState.remainingMs;
  countdownRunning = restartTimerState.running;
  pendingBackgroundAlerts = restartTimerState.pendingAlerts;
  if (countdownRunning) {
    countdownEndsAtMs = now + countdownRemainingMsWhenPaused - min(elapsedMs, countdownRemainingMsWhenPaused);
    logf(LEVEL_INFO, "TIMER", "kept countdown across restart");
  }
  snoozedBackgroundAlerts = restartTimerState.snoozedAlerts;
  for (int index = 0; index < 3; ++index) {
    uint32_t remainingMs = restartTimerState.snoozeRemainingMs[index];
    backgroundSnoozeDeadlines[index] = now + remainingMs - min(elapsedMs, remainingMs);
  }
  lastAlarmMinute = restartTimerState.lastAlarmLocalMinute;
  memcpy(&pomodoroTimer, restartTimerState.pomodoroState, sizeof(pomodoroTimer));
  pomodoroTimer.rebaseAfterRestart(restartTimerState.millisAtSave, now, elapsedMs);
  if (pomodoroTimer.phase() != POMODORO_IDLE) logf(LEVEL_INFO, "POMODORO", "kept session across restart");
  serviceBackgroundTasks();
}

void initRestartState() {
  restoreClockAfterRestart();
  restoreTimersAfterRestart();
  esp_err_t result = esp_register_shutdown_handler(saveDeckOSBeforeRestart);
  if (result != ESP_OK) logf(LEVEL_WARN, "BOOT", "couldn't register restart state (%d)", result);
}

void loadSettings() {
  settingsStore.begin("dg_core", true);
  savedWifiName        = settingsStore.getString("wifiName", "");
  savedWifiPassword    = settingsStore.getString("wifiPass", "");
  {
    String list = settingsStore.getString("wifiList", "");
    knownWifiNetworks.clear();
    int lineStart = 0;
    while (lineStart < (int)list.length() && (int)knownWifiNetworks.size() < MAX_KNOWN_NETWORKS) {
      int lineEnd = list.indexOf('\n', lineStart);
      if (lineEnd < 0) lineEnd = list.length();
      String line = list.substring(lineStart, lineEnd);
      int separator = line.indexOf('\x1f');
      if (separator > 0) knownWifiNetworks.push_back({ line.substring(0, separator), line.substring(separator + 1) });
      lineStart = lineEnd + 1;
    }
    // a device that only knows the old single network keeps it
    if (knownWifiNetworks.empty() && savedWifiName.length()) knownWifiNetworks.push_back({ savedWifiName, savedWifiPassword });
  }
  selectedTimeZoneIndex = settingsStore.getUChar("timeZone", 0);
  speakerVolume        = settingsStore.getUChar("volume", 140);
  screenBrightness     = settingsStore.getUChar("bright", 120);
  screenOffSeconds = settingsStore.getUShort("screenOff", 180);
  saverSeconds = settingsStore.getUShort("saverSecs", 60);
  autoSleepMinutes = settingsStore.getUShort("autoSleep", AUTO_SLEEP_DEFAULT_MINUTES);
  pickupToWakeEnabled = settingsStore.getBool("pickupWake", true);
  timerVolume = settingsStore.getUChar("timerVol", max((int)speakerVolume, 90));
  alarmVolume = settingsStore.getUChar("alarmVol", max((int)speakerVolume, 90));
  pagerDingVolume = settingsStore.getUChar("dingVol", 170);
  calendarLeadMinutes = settingsStore.getUChar("calLead", 0);
  irPowerLevel = min<uint8_t>(settingsStore.getUChar("irPower", 1), 2);
  irHoldSpeed = min<uint8_t>(settingsStore.getUChar("irHold", 2), 2);
  pagerQuietHoursOn = settingsStore.getBool("quietOn", false);
  pagerQuietStartMinute = settingsStore.getUShort("quietFrom", 22 * 60);
  pagerQuietEndMinute = settingsStore.getUShort("quietTo", 7 * 60);
  if (pagerQuietStartMinute > 1439 || pagerQuietEndMinute > 1439) { pagerQuietStartMinute = 22 * 60; pagerQuietEndMinute = 7 * 60; }
  use24HourClock       = settingsStore.getBool("clock24", false);
  micSetupMode         = settingsStore.getUChar("micMode", 2);
  if (micSetupMode < 1 || micSetupMode > 9) micSetupMode = 2;   // keep micSetupNames[] in range (9 = MIC_SETUP_COUNT)
  scanlinesEnabled     = settingsStore.getBool("scanlines2", false);   // new keys, so the new look reaches devices that saved the old
  debugLoggingEnabled  = settingsStore.getBool("debugLog", false);
  backgroundRadioEnabled = settingsStore.getBool("radioBg", false);
  selectedPhosphorColor = settingsStore.getUChar("theme", THEME_SLATE);
  if (selectedPhosphorColor >= PHOSPHOR_COUNT) selectedPhosphorColor = THEME_SLATE;
  settingsStore.end();
  if (selectedTimeZoneIndex >= TIME_ZONE_COUNT) selectedTimeZoneIndex = 0;
}

void saveSettings() {
  settingsStore.begin("dg_core", false);
  settingsStore.putString("wifiName", savedWifiName);
  settingsStore.putString("wifiPass", savedWifiPassword);
  {
    String list;
    for (auto& known : knownWifiNetworks) { list += known.name; list += '\x1f'; list += known.password; list += '\n'; }
    settingsStore.putString("wifiList", list);
  }
  settingsStore.putUChar("timeZone", selectedTimeZoneIndex);
  settingsStore.putUChar("volume", speakerVolume);
  settingsStore.putUChar("bright", screenBrightness);
  settingsStore.putUShort("screenOff", screenOffSeconds);
  settingsStore.putUShort("saverSecs", saverSeconds);
  settingsStore.putUShort("autoSleep", autoSleepMinutes);
  settingsStore.putBool("pickupWake", pickupToWakeEnabled);
  settingsStore.putUChar("timerVol", timerVolume);
  settingsStore.putUChar("alarmVol", alarmVolume);
  settingsStore.putUChar("dingVol", pagerDingVolume);
  settingsStore.putUChar("calLead", calendarLeadMinutes);
  settingsStore.putUChar("irPower", irPowerLevel);
  settingsStore.putUChar("irHold", irHoldSpeed);
  settingsStore.putBool("quietOn", pagerQuietHoursOn);
  settingsStore.putUShort("quietFrom", pagerQuietStartMinute);
  settingsStore.putUShort("quietTo", pagerQuietEndMinute);
  settingsStore.putBool("clock24", use24HourClock);
  settingsStore.putUChar("micMode", micSetupMode);
  settingsStore.putBool("scanlines2", scanlinesEnabled);
  settingsStore.putBool("debugLog", debugLoggingEnabled);
  settingsStore.putBool("radioBg", backgroundRadioEnabled);
  settingsStore.putUChar("theme", selectedPhosphorColor);
  settingsStore.end();
}

// Optional: put a file at /deckos/wifi.txt with the network name on line 1
// and the password on line 2. It's read once at boot if no network is saved.
void importWifiFromSdCard() {
  if (!sdCardMounted || savedWifiName.length()) return;
  File wifiFile = SD.open(WIFI_FILE, FILE_READ);
  if (!wifiFile) return;
  String nameLine = wifiFile.readStringUntil('\n');
  String passwordLine = wifiFile.readStringUntil('\n');
  wifiFile.close();
  nameLine.trim(); passwordLine.trim();
  if (nameLine.length()) {
    logf(LEVEL_INFO, "WIFI", "imported a network from %s", WIFI_FILE);   // never the password
    rememberWifiNetwork(nameLine, passwordLine);
    saveSettings();
  }
}

bool startInternetTimeSync() {
  static bool initialized = false;
  esp_err_t result;
  if (initialized) {
    result = esp_netif_sntp_start();
  } else {
    esp_sntp_config_t config = ESP_NETIF_SNTP_DEFAULT_CONFIG_MULTIPLE(
        3, ESP_SNTP_SERVER_LIST("time.windows.com", "time.nist.gov", "pool.ntp.org"));
    config.wait_for_sync = false;
    config.sync_cb = [](struct timeval*) { internetTimeUpdated.store(true); };
    result = esp_netif_sntp_init(&config);
    initialized = result == ESP_OK;
  }
  if (result != ESP_OK) logf(LEVEL_WARN, "CLOCK", "couldn't start internet time sync: %s", esp_err_to_name(result));
  return result == ESP_OK;
}

void applyTimeZoneOnly() {
  setenv("TZ", timeZoneChoices[selectedTimeZoneIndex].posixRule, 1);
  tzset();
}

// Wi-Fi events go into the log: connected, got an address, and why it dropped.
// Runs on Arduino's network event task (no SD access there; logf only queues).
void logWifiEvent(arduino_event_id_t event, arduino_event_info_t info) {
  switch (event) {
    case ARDUINO_EVENT_WIFI_STA_CONNECTED:
      logf(LEVEL_INFO, "WIFI", "joined, channel %d", (int)info.wifi_sta_connected.channel);
      break;
    case ARDUINO_EVENT_WIFI_STA_GOT_IP: {
      // Honor the network's resolver. Supply a public backup only if DHCP didn't provide a second one.
      const IPAddress noAddress((uint32_t)0), publicDns(1, 1, 1, 1);
      IPAddress primaryDns = WiFi.dnsIP(0), secondaryDns = WiFi.dnsIP(1);
      if (primaryDns == noAddress) primaryDns = secondaryDns != noAddress ? secondaryDns : publicDns;
      if (secondaryDns == noAddress || secondaryDns == primaryDns)
        secondaryDns = primaryDns == publicDns ? IPAddress(8, 8, 8, 8) : publicDns;
      if (primaryDns != WiFi.dnsIP(0) || secondaryDns != WiFi.dnsIP(1)) WiFi.setDNS(primaryDns, secondaryDns);
      logf(LEVEL_INFO, "WIFI", "got an address, signal %d dBm", (int)WiFi.RSSI());
      wifiAddressReady.store(true);
      break;
    }
    case ARDUINO_EVENT_WIFI_STA_DISCONNECTED: {
      wifiAddressReady.store(false);
      uint8_t reason = info.wifi_sta_disconnected.reason;
      // 201/202 (no AP found / auth fail) while joining are the common "wrong name or password" cases
      logf(reason == WIFI_REASON_AUTH_FAIL || reason == WIFI_REASON_NO_AP_FOUND || reason == WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT ? LEVEL_ERROR : LEVEL_WARN,
           "WIFI", "disconnected: %s (%d), signal %d dBm", WiFi.disconnectReasonName((wifi_err_reason_t)reason), reason, (int)info.wifi_sta_disconnected.rssi);
      break;
    }
    case ARDUINO_EVENT_WIFI_STA_STOP:
      wifiAddressReady.store(false);
      break;
    case ARDUINO_EVENT_WIFI_STA_LOST_IP:
      wifiAddressReady.store(false);
      logf(LEVEL_WARN, "WIFI", "lost the IP address");
      break;
    default: break;
  }
}

// ---------------------------------------------------------------- joining and keeping Wi-Fi
// Mesh Wi-Fi handling: don't stick to a weak, far access point (connections time out). Three causes, three fixes:
//  1. the core's default is a "fast scan" that joins the FIRST access point it hears: now every channel is scanned and the
//     strongest access point of the network wins;
//  2. once joined it never looked again: wifiSupervisor() watches the signal, and when it stays weak it scans and moves to a
//     clearly better node of the same network;
//  3. 802.11k/v (radio measurements, BSS transition) are switched on so a mesh that steers its clients can do it.
// Up to 6 networks are remembered (a phone's hotspot too); if the first isn't there after 12 s the next is tried.
#include <esp_wifi.h>
bool audioEngineRunning();                         // audio_output.h
std::atomic<bool> wifiSupervisorPaused{false};   // set while Settings > Wi-Fi scans by hand
static int wifiAttemptIndex = 0;                  // which known network the current attempt is for
static uint32_t wifiDownSinceMs = 0;

bool wifiMeshFeaturesEnabled = true;   // 802.11k/v (deckos:wifimesh switches it for A/B tests)
bool beginWifiFor(const KnownNetwork& network, const uint8_t* bssid = nullptr, int channel = 0) {
  static bool wifiEventsLogged = false;
  if (!wifiEventsLogged) { WiFi.onEvent(logWifiEvent); wifiEventsLogged = true; }
  wifiDownSinceMs = millis();
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(WIFI_PS_MIN_MODEM);   // radio dozes between the router's check-ins; wifiSupervisor() gives it full power while audio is running
  WiFi.setAutoReconnect(true);
  WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN);
  WiFi.setSortMethod(WIFI_CONNECT_AP_BY_SIGNAL);
  // Stage the credentials and DHCP first. The Wi-Fi driver rejects settings changes during association.
  if (!WiFi.STA.connect(network.name.c_str(), network.password.c_str(), channel, bssid, false)) {
    logf(LEVEL_WARN, "WIFI", "couldn't prepare the connection");
    return false;
  }
  wifi_config_t config;
  esp_err_t result = esp_wifi_get_config(WIFI_IF_STA, &config);
  if (result == ESP_OK) {
    config.sta.rm_enabled = wifiMeshFeaturesEnabled;
    // An explicitly selected access point and router-directed roaming are mutually exclusive.
    config.sta.btm_enabled = wifiMeshFeaturesEnabled && !bssid;
    result = esp_wifi_set_config(WIFI_IF_STA, &config);
  }
  if (result != ESP_OK) logf(LEVEL_WARN, "WIFI", "couldn't apply mesh settings: %s", esp_err_to_name(result));
  result = esp_wifi_connect();
  if (result != ESP_OK) logf(LEVEL_WARN, "WIFI", "couldn't start the connection: %s", esp_err_to_name(result));
  return result == ESP_OK;
}

// Starts connecting in the background. Doesn't wait.
void startWifiConnection() {
  if (knownWifiNetworks.empty() && savedWifiName.length()) knownWifiNetworks.push_back({ savedWifiName, savedWifiPassword });
  if (knownWifiNetworks.empty()) return;
  wifiAttemptIndex = 0;
  for (size_t index = 0; index < knownWifiNetworks.size(); ++index) if (knownWifiNetworks[index].name == savedWifiName) wifiAttemptIndex = index;
  logf(LEVEL_INFO, "WIFI", "joining network %d of %d (strongest access point)", wifiAttemptIndex + 1, (int)knownWifiNetworks.size());
  beginWifiFor(knownWifiNetworks[wifiAttemptIndex]);
}

// Called about once a second from the key polling (every screen), whatever app is open.
void wifiSupervisor() {
  static uint32_t lastTickMs = 0, weakSinceMs = 0, lastScanMs = 0;
  static bool scanning = false;
  uint32_t now = millis();
  if (now - lastTickMs < 1000) return;
  lastTickMs = now;
  if (wifiSupervisorPaused.load() || knownWifiNetworks.empty() || WiFi.getMode() == WIFI_OFF) { wifiDownSinceMs = 0; return; }   // (Pager mode turns Wi-Fi off on purpose)

  if (WiFi.status() != WL_CONNECTED) {
    weakSinceMs = 0;
    if (scanning) { WiFi.scanDelete(); scanning = false; }
    if (!wifiDownSinceMs) wifiDownSinceMs = now;
    if (now - wifiDownSinceMs > 12000) {   // not joined after 12 s: the next known network (or the same one, scanned afresh)
      wifiAttemptIndex = (wifiAttemptIndex + 1) % knownWifiNetworks.size();
      logf(LEVEL_WARN, "WIFI", "not connected after 12 s (status %d): trying network %d", (int)WiFi.status(), wifiAttemptIndex + 1);
      WiFi.disconnect();
      beginWifiFor(knownWifiNetworks[wifiAttemptIndex]);
    }
    return;
  }
  wifiDownSinceMs = 0;

  // Power save: the radio sleeps between the router's check-ins (replies can arrive up to about 0.1 s late), except while the audio
  // engine runs: a stream wants every packet on time. Measured with a USB power meter (screen off): full power drew about 0.40 W,
  // power save about 0.18 W, the same as Wi-Fi switched off.
  wifi_ps_type_t powerSaveNow, powerSaveWanted = audioEngineRunning() ? WIFI_PS_NONE : WIFI_PS_MIN_MODEM;
  if (esp_wifi_get_ps(&powerSaveNow) == ESP_OK && powerSaveNow != powerSaveWanted) esp_wifi_set_ps(powerSaveWanted);

  // an async scan we started is done: is there a clearly better access point of this network?
  if (scanning) {
    int found = WiFi.scanComplete();
    if (found == WIFI_SCAN_RUNNING) return;
    scanning = false;
    const uint8_t* joinedTo = WiFi.BSSID();   // nothing when the connection was lost just now
    if (found > 0 && joinedTo) {
      String ssid = WiFi.SSID();
      uint8_t currentBssid[6]; memcpy(currentBssid, joinedTo, 6);
      int currentRssi = WiFi.RSSI(), bestRssi = -127, bestIndex = -1;
      for (int index = 0; index < found; ++index) {
        if (WiFi.SSID(index) != ssid || !memcmp(WiFi.BSSID(index), currentBssid, 6)) continue;
        if (WiFi.RSSI(index) > bestRssi) { bestRssi = WiFi.RSSI(index); bestIndex = index; }
      }
      logf(LEVEL_INFO, "WIFI", "scan for a better access point: %d found, now %d dBm, best other %d dBm", found, currentRssi, bestIndex >= 0 ? bestRssi : 0);
      if (bestIndex >= 0 && bestRssi >= currentRssi + 8) {
        uint8_t target[6]; memcpy(target, WiFi.BSSID(bestIndex), 6);
        int channel = WiFi.channel(bestIndex);
        WiFi.scanDelete();
        logf(LEVEL_INFO, "WIFI", "moving to the stronger access point (%d dBm, was %d dBm)", bestRssi, currentRssi);
        KnownNetwork current = { ssid, knownWifiPassword(ssid) };
        beginWifiFor(current, target, channel);
        weakSinceMs = 0;
        return;
      }
    }
    WiFi.scanDelete();
    return;
  }

  // connected: how is the signal? weak for 20 s in a row -> look for a better node (at most once a minute: a scan
  // takes the radio off the channel for a second or two)
  int rssi = WiFi.RSSI();
  if (rssi > -72) { weakSinceMs = 0; return; }
  if (!weakSinceMs) weakSinceMs = now;
  if (now - weakSinceMs >= 20000 && now - lastScanMs >= 60000) {
    lastScanMs = now;
    logf(LEVEL_INFO, "WIFI", "signal %d dBm for 20 s: scanning for a better access point", rssi);
    WiFi.scanNetworks(true, false, false, 110);
    scanning = true;
  }
}

// Start time sync after the address and DNS are ready, including after a reconnect.
void serviceNetwork() {
  wifiSupervisor();
  static bool awaitingTime = false;
  static uint32_t timeSyncStartedMs = 0;
  bool connected = WiFi.status() == WL_CONNECTED;
  if (connected && wifiAddressReady.exchange(false)) {
    awaitingTime = startInternetTimeSync();
    timeSyncStartedMs = millis();
  }
  if (internetTimeUpdated.exchange(false)) {
    awaitingTime = false;
    struct tm timeNow;
    if (readLocalTime(timeNow)) {
      hasReceivedInternetTime = true;
      if (restoreDiagnosis[0]) { logf(LEVEL_INFO, "CLOCK", "%s", restoreDiagnosis); restoreDiagnosis[0] = 0; }
      if (clockAfterWakeEpoch) {   // the sleep clock against the real time: positive = it ran slow
        struct timeval syncedNow; gettimeofday(&syncedNow, nullptr);
        int64_t expected = clockAfterWakeEpoch + (millis() - clockAfterWakeUptimeMs) / 1000;
        logf(LEVEL_INFO, "CLOCK", "after deep sleep the clock was off by %lld s", (long long)(syncedNow.tv_sec - expected));
        lastWakeClockErrorSeconds = (int32_t)(syncedNow.tv_sec - expected); lastWakeClockErrorMagic = 0x57414B45;
        Preferences wakeNotes; if (wakeNotes.begin("dg_bed", false)) { wakeNotes.putInt("drift", lastWakeClockErrorSeconds); wakeNotes.putUInt("slept", lastWakeSleptSeconds); wakeNotes.end(); }
        clockAfterWakeEpoch = 0;
      }
      logf(LEVEL_INFO, "CLOCK", "set from the internet: %04d-%02d-%02d %02d:%02d", timeNow.tm_year + 1900, timeNow.tm_mon + 1, timeNow.tm_mday, timeNow.tm_hour, timeNow.tm_min);
    }
  } else if (awaitingTime && connected && millis() - timeSyncStartedMs >= 15000) {
    awaitingTime = false;
    logf(LEVEL_WARN, "CLOCK", "no internet time reply after 15 s; still retrying");
  }
}

bool clockIsSet() {
  struct tm timeInfo;
  return readLocalTime(timeInfo);
}

// Waits up to timeoutMs for Wi-Fi, counting down on the screen. DEL or ESC stops it: wifiWaitStopped tells that from a failure.
static bool wifiWaitStopped = false;
bool waitForWifi(const char* appTitle, uint32_t timeoutMs, const char* joiningNetwork = nullptr) {
  auto connected = [joiningNetwork]() {
    return WiFi.status() == WL_CONNECTED && (!joiningNetwork || WiFi.SSID() == joiningNetwork);
  };
  wifiWaitStopped = false;
  if (connected()) return true;
  if (!joiningNetwork && !savedWifiName.length()) return false;
  if (!joiningNetwork && (WiFi.getMode() != WIFI_STA || (!wifiDownSinceMs && WiFi.status() != WL_IDLE_STATUS))) {
    startWifiConnection();
  }
  uint32_t startMs = millis();
  while (millis() - startMs < timeoutMs) {
    serviceBackgroundTasks();
    M5Cardputer.update();
    if (connected()) { serviceNetwork(); return true; }
    clearScreen();
    drawStatusBar(appTitle);
    drawMessagePanel("CONNECTING", String("Wi-Fi: ") + (joiningNetwork ? joiningNetwork : savedWifiName.c_str()), String((timeoutMs - min(timeoutMs, (uint32_t)(millis() - startMs)) + 999) / 1000) + " s left    ESC: stop", false);
    presentFrame();
    KeyPress press = readNavigationKey();
    if (press.any && press.back) { logf(LEVEL_INFO, "WIFI", "%s: stopped waiting for Wi-Fi", appTitle); wifiWaitStopped = true; return false; }
    delay(40);
  }
  if (!connected()) {
    logf(LEVEL_WARN, "WIFI", "%s: no Wi-Fi after %lu s (status %d)", appTitle, (unsigned long)(timeoutMs / 1000), (int)WiFi.status());
    return false;
  }
  return true;
}
