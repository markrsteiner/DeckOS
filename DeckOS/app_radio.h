// =====================================================================
//  RADIO: internet streams of radio stations, oscilloscope view
// =====================================================================
#pragma once
#include "core.h"
#include "deckos_network.h"
#include "audio_output.h"
#include "station_flags.h"
#include "packed_stations.h"
#include "radio_recording.h"
#include "ad_intro.h"

// "105.9" -> "105.9 FM", "1010" -> "1010 AM", "126.5" -> "126.5 AIR" (air traffic),
// "0.0" or blank -> "" (internet-only stream).
String stationBandText(const String& frequency) {
  float value = frequency.toFloat();
  if (value <= 0.0f) return "";
  if (value >= 520.0f) return frequency + " AM";
  if (value >= 108.0f && value < 140.0f) return frequency + " AIR";
  return frequency + " FM";
}

struct RadioStation {
  String callSign;     // "WXDX"
  String frequency;    // "105.9"
  String genre;        // "Alternative"
  String streamUrl;
  String displayName() const { String band = stationBandText(frequency); return band.length() ? callSign + " " + band : callSign; }
};

// The list. Each look at a station unpacks a copy of it, so it stays good even when the list is put away.
class RadioStationList {
 public:
  bool begin(size_t fileBytes) { return packed.begin(fileBytes); }
  bool add(const RadioStation& station) { return packed.add(station.callSign.c_str(), station.frequency.c_str(), station.genre.c_str(), station.streamUrl.c_str()); }
  void finish() { packed.finish(); }
  void clear() { packed.clear(); }
  size_t size() const { return packed.size(); }
  bool empty() const { return packed.empty(); }
  RadioStation operator[](size_t index) const {
    return { packed.field(index, PackedStations::CallSign), packed.field(index, PackedStations::Frequency), packed.field(index, PackedStations::Genre),
             String(packed.linkStart(index)) + packed.field(index, PackedStations::Link) };
  }
 private:
  PackedStations packed;
};
RadioStationList radioStations;

// Built-in list, used when there's no SD card, and written to the SD card
// as /deckos/radio/stations.txt the first time so it can be edited.
// Format per line:  CALLSIGN|FREQUENCY|GENRE|STREAM URL     (# starts a comment)
const char* STATIONS_VERSION_MARKER = "# DeckOS stations v6";
const char* DEFAULT_STATIONS_TEXT =
  "# DeckOS stations v6  (MP3 only, no iHeart)\n"
  "# One per line:  CALLSIGN|FREQUENCY|GENRE|STREAM URL     Lines starting with # are skipped.\n"
  "# This radio plays MP3 streams only. AAC streams show AAC ONLY and stop.\n"
  "#  - Use http:// when the station offers it. https:// costs ~40 KB of memory.\n"
  "#  - StreamTheWorld stations: http://playerservices.streamtheworld.com/api/livestream-redirect/CALLFM.mp3\n"
  "# Frequency: 0.0 = internet-only, 520+ = AM, 108-140 = air traffic.\n"
  "# Delete this file to get the built-in list back.\n"
  "WRCT|88.3|College Freeform|http://stream.wrct.org:8000/wrct-hi.mp3\n"
  "WVNP|89.9|WV Public Radio|http://live.str3am.com:7820/wvpublic.mp3\n"
  "WESA|90.5|NPR News|http://ais-sa3.cdnstream1.com/2556_128.mp3\n"
  "WYEP|91.3|Adult Alternative|http://ais-sa3.cdnstream1.com/2557_128.mp3\n"
  "KDKA|93.7|Sports (The Fan)|https://live.amperwave.net/direct/audacy-kdkafmmp3-imc\n"
  "WPIT|96.5|Christian Teaching|http://playerservices.streamtheworld.com/api/livestream-redirect/WPITAM.mp3\n"
  "WSHH|99.7|Soft Hits (Wish)|http://playerservices.streamtheworld.com/api/livestream-redirect/WSHHFM.mp3\n"
  "KDKA|100.1|News Talk (AM 1020)|https://live.amperwave.net/direct/audacy-kdkaammp3-imc\n"
  "WBZZ|100.7|Top 40 (Star)|https://live.amperwave.net/direct/audacy-wbzzfmmp3-imc\n"
  "WZUM|101.1|Jazz|http://pubmusic.streamguys1.com/wzum-mp3\n"
  "WORD|101.5|Christian Talk|http://playerservices.streamtheworld.com/api/livestream-redirect/WORDFM.mp3\n"
  "WDSY|107.9|Country|https://live.amperwave.net/direct/audacy-wdsyfmmp3-imc\n"
  "#\n"
  "# --- PITTSBURGH above, everything else below ---\n"
  "#\n"
  "BBC|0.0|World News|http://stream.live.vc.bbcmedia.co.uk/bbc_world_service\n"
  "NPR|0.0|US News 24/7|http://npr-ice.streamguys1.com/live.mp3\n"
  "WAMU|88.5|DC News (NPR)|http://wamu-1.streamguys.com\n"
  "WNYC|93.9|NY Public Radio|https://fm939.wnyc.org/wnycfm\n"
  "WNYC|820|NY News Talk|https://am820.wnyc.org/wnycam\n"
  "WFAN|660|NY Sports|http://live.amperwave.net/direct/audacy-wfanammp3-imc\n"
  "WIP|94.1|Philly Sports|https://live.amperwave.net/direct/audacy-wipfmmp3-imc\n"
  "#\n"
  "# --- BIG CITY 24/7 NEWS ---\n"
  "WINS|1010|NYC All News|http://live.amperwave.net/direct/audacy-winsammp3-imc\n"
  "WBBM|780|Chicago All News|http://live.amperwave.net/direct/audacy-wbbmammp3-imc\n"
  "KNX|97.1|LA All News|http://live.amperwave.net/direct/audacy-knxfmmp3-imc\n"
  "KCBS|740|SF All News|http://live.amperwave.net/direct/audacy-kcbsammp3-imc\n"
  "KYW|1060|Philly All News|http://live.amperwave.net/direct/audacy-kywammp3-imc\n"
  "WWJ|950|Detroit All News|http://live.amperwave.net/direct/audacy-wwjammp3-imc\n"
  "KRLD|1080|Dallas All News|http://live.amperwave.net/direct/audacy-krldammp3-imc\n"
  "WCCO|830|Minneapolis News|http://live.amperwave.net/direct/audacy-wccoammp3-imc\n"
  "KMOX|1120|St Louis News Talk|http://live.amperwave.net/direct/audacy-kmoxammp3-imc\n"
  "#\n"
  "# --- MAJOR MARKET SPORTS ---\n"
  "WSCR|670|Chicago Sports|http://live.amperwave.net/direct/audacy-wscrammp3-imc\n"
  "WEEI|93.7|Boston Sports|http://live.amperwave.net/direct/audacy-weeifmmp3-imc\n"
  "WXYT|97.1|Detroit Sports|http://live.amperwave.net/direct/audacy-wxytfmmp3-imc\n"
  "WJFK|106.7|DC Sports|http://live.amperwave.net/direct/audacy-wjfkfmmp3-imc\n"
  "KRLD|105.3|Dallas Sports|http://live.amperwave.net/direct/audacy-krldfmmp3-imc\n"
  "WZGC|92.9|Atlanta Sports|http://live.amperwave.net/direct/audacy-wzgcfmmp3-imc\n"
  "KILT|610|Houston Sports|http://live.amperwave.net/direct/audacy-kiltammp3-imc\n"
  "KGMZ|95.7|SF Sports|http://live.amperwave.net/direct/audacy-kgmzfmmp3-imc\n"
  "WKRK|92.3|Cleveland Sports|http://live.amperwave.net/direct/audacy-wkrkfmmp3-imc\n"
  "WQAM|560|Miami Sports|http://live.amperwave.net/direct/audacy-wqamammp3-imc\n"
  "#\n"
  "# --- CONSERVATIVE & POLITICAL TALK ---\n"
  "WABC|770|NYC Talk Radio|http://playerservices.streamtheworld.com/api/livestream-redirect/WABCAM.mp3\n"
  "WLS|890|Chicago Talk|http://playerservices.streamtheworld.com/api/livestream-redirect/WLSAM.mp3\n"
  "WMAL|105.9|DC Talk Radio|http://playerservices.streamtheworld.com/api/livestream-redirect/WMALFM.mp3\n"
  "KABC|790|LA Talk Radio|http://playerservices.streamtheworld.com/api/livestream-redirect/KABCAM.mp3\n"
  "WPHT|1210|Philly Talk|http://live.amperwave.net/direct/audacy-wphtammp3-imc\n"
  "WBT|1110|Charlotte Talk|http://playerservices.streamtheworld.com/api/livestream-redirect/WBTAM.mp3\n"
  "#\n"
  "# --- WALL STREET & PRESTIGE ---\n"
  "# WBBR has no MP3 feed on StreamTheWorld (AAC only):\n"
  "#WBBR|1130|Bloomberg Business|http://playerservices.streamtheworld.com/api/livestream-redirect/WBBRAMAAC.aac\n"
  "BBC4|0.0|BBC Radio 4|http://stream.live.vc.bbcmedia.co.uk/bbc_radio_fourfm\n"
  "WQXR|105.9|NYC Classical|http://stream.wqxr.org/wqxr\n"
  "# KUSCMP128 isn't a StreamTheWorld station name (checked). Needs a real link:\n"
  "#KUSC|91.5|LA Classical|\n"
  "WCRB|99.5|Boston Classical|http://wgbh-live.streamguys1.com/classical-hi\n"
  "#\n"
  "# --- WORLD & MAJOR PUBLIC RADIO ---\n"
  "RFI|0.0|Radio France Intl|http://live02.rfi.fr/rfimonde-64.mp3\n"
  "RFIAF|0.0|RFI Afrique|http://live02.rfi.fr/rfiafrique-64.mp3\n"
  "FRINFO|0.0|France Info 24/7|https://direct.franceinfo.fr/live/franceinfo-midfi.mp3\n"
  "WBEZ|91.5|Chicago Public|http://stream.wbez.org/wbez128.mp3\n"
  "KQED|88.5|SF Public Radio|http://streams.kqed.org/kqedradio\n"
  "WGBH|89.7|Boston Public|http://wgbh-live.streamguys1.com/gbh-hi\n"
  "#\n"
  "# --- SCANNERS, ATC, SPACE & HACKER ---\n"
  "SF1033|0.0|Ambient + SF Scanner|http://ice1.somafm.com/sf1033-128-mp3\n"
  "NASA|0.0|Ambient + NASA Audio|http://ice1.somafm.com/missioncontrol-128-mp3\n"
  "KDFW1|126.5|DFW Tower East|http://d.liveatc.net/kdfw1\n"
  "KDFW2|124.1|DFW Tower West|http://d.liveatc.net/kdfw2\n"
  "KAFW|126.9|Alliance Heli/Twr|http://d.liveatc.net/kafw1\n"
  "DEFCON|0.0|DEF CON Hacker|http://ice1.somafm.com/defcon-128-mp3\n"
  "#\n"
  "# --- LATE-NIGHT & WILDCARDS ---\n"
  "BLENDER|0.0|Beat Blender|http://ice1.somafm.com/beatblender-128-mp3\n"
  "DOOMED|0.0|Dark Industrial|http://ice1.somafm.com/doomed-128-mp3\n"
  "SONIC|0.0|Avant-Garde Jazz|http://ice1.somafm.com/sonicuniverse-192-mp3\n"
  "U80S|0.0|Underground 80s|http://ice1.somafm.com/u80s-128-mp3\n"
  "THETRIP|0.0|Progressive House|http://ice1.somafm.com/thetrip-128-mp3\n"
  "POPTRON|0.0|Indie Electropop|http://ice1.somafm.com/poptron-128-mp3\n"
  "KPTZ|91.9|PNW Indie Radio|https://kptz.streamguys1.com/live-mp3\n"
  "WBOI|89.1|Midwest NPR/Music|https://wboi.streamguys1.com/wboifm.mp3\n"
  "#\n"
  "# AAC only (no MP3 feed found), so they can't play here:\n"
  "#WQED|89.3|Classical|http://ice-1.streamhoster.com/lv_wqed--893\n"
  "#WLTJ|92.9|Hot AC|http://ais-sa1.streamon.fm/7216_48k.aac\n"
  "#WFGI|95.5|Country|http://ice25.securenetsystems.net/WFGI\n"
  "#WRRK|96.9|Adult Hits (Bob FM)|http://wrrk.streamon.fm:8000/WRRK-48k.aac\n"
  "#WPKV|98.3|Christian (K-Love)|\n"
  "#\n"
  "# Codec not confirmed. Try it: remove the #. If it says AAC ONLY, put the # back:\n"
  "#WCGF|104.3|Variety|https://streaming.live365.com/a45160_2\n"
  "#\n"
  "# Dropped: iHeart stations (WWSW, WKST, WDVE, WPGB, WXDX, WEGW). Mostly ads, AAC only.\n"
  "# No stream link found yet:\n"
  "#WVPM|90.9|WV Public Radio|\n"
  "#WNJR|91.7|College|\n"
  "#WESD|92.1|Public Radio|\n"
  "#WPGP|92.5|Talk|\n"
  "#WKHB|94.1|Talk|\n"
  "#WOGG|94.9|Country (Froggy)|\n"
  "#WKWK|97.3|Adult Contemporary|\n"
  "#WOVK|98.7|Country|\n"
  "#WJAS|99.1|Talk|\n"
  "#WOMP|100.5|Classic Hits|\n"
  "#WVAQ|101.9|Top 40|\n"
  "#WKVE|103.1|Rock|\n"
  "#WNKV|103.5|Christian Contemporary|\n"
  "#WLSW|103.9|Adult Contemporary|\n"
  "#\n"
  "# --- TALK RADIO, MORE CITIES (checked to serve MP3, 2026-11-28) ---\n"
  "WNYM|970|NYC Talk|http://playerservices.streamtheworld.com/api/livestream-redirect/WNYMAM.mp3\n"
  "WLS|94.7|Chicago Talk FM|http://playerservices.streamtheworld.com/api/livestream-redirect/WLSFM.mp3\n"
  "WBAP|820|Dallas Talk|http://playerservices.streamtheworld.com/api/livestream-redirect/WBAPAM.mp3\n"
  "KLIF|570|Dallas Talk|http://playerservices.streamtheworld.com/api/livestream-redirect/KLIFAM.mp3\n"
  "KSKY|660|Dallas Talk|http://playerservices.streamtheworld.com/api/livestream-redirect/KSKYAM.mp3\n"
  "WFTL|850|Miami Talk|http://playerservices.streamtheworld.com/api/livestream-redirect/WFTLAM.mp3\n"
  "WCNN|680|Atlanta Talk|http://playerservices.streamtheworld.com/api/livestream-redirect/WCNNAM.mp3\n"
  "KKNT|960|Phoenix Talk|http://playerservices.streamtheworld.com/api/livestream-redirect/KKNTAM.mp3\n"
  "KSFO|560|SF Talk|http://playerservices.streamtheworld.com/api/livestream-redirect/KSFOAM.mp3\n"
  "KVI|570|Seattle Talk|http://playerservices.streamtheworld.com/api/livestream-redirect/KVIAM.mp3\n"
  "WDTK|1400|Detroit Talk|http://playerservices.streamtheworld.com/api/livestream-redirect/WDTKAM.mp3\n"
  "KSTP|1500|Minneapolis Talk|http://playerservices.streamtheworld.com/api/livestream-redirect/KSTPAM.mp3\n"
  "KNUS|710|Denver Talk|http://playerservices.streamtheworld.com/api/livestream-redirect/KNUSAM.mp3\n"
  "WBAL|1090|Baltimore News Talk|http://playerservices.streamtheworld.com/api/livestream-redirect/WBALAM.mp3\n"
  "WCBM|680|Baltimore Talk|http://playerservices.streamtheworld.com/api/livestream-redirect/WCBMAM.mp3\n"
  "KCMO|710|Kansas City Talk|http://playerservices.streamtheworld.com/api/livestream-redirect/KCMOAM.mp3\n"
  "WIBC|93.1|Indianapolis News Talk|http://playerservices.streamtheworld.com/api/livestream-redirect/WIBCFM.mp3\n"
  "WWTN|99.7|Nashville Talk|http://playerservices.streamtheworld.com/api/livestream-redirect/WWTNFM.mp3\n"
  "WTOP|103.5|DC News|http://playerservices.streamtheworld.com/api/livestream-redirect/WTOPFM.mp3\n"
  "WPTF|680|Raleigh Talk|http://playerservices.streamtheworld.com/api/livestream-redirect/WPTFAM.mp3\n"
  "KNX|1070|LA News|http://live.amperwave.net/direct/audacy-knxammp3-imc\n"
  "#\n"
  "# --- PUBLIC RADIO & INDIE (plain http MP3) ---\n"
  "KEXP|90.3|Seattle Indie Rock|http://kexp.streamguys1.com/kexp128.mp3\n"
  "WFMU|91.1|NJ Freeform|http://stream0.wfmu.org/freeform-128k\n"
  "WWOZ|90.7|New Orleans Music|http://wwoz-sc.streamguys1.com/wwoz-hi.mp3\n"
  "WBEZ|91.5|Chicago Public Radio|http://stream.wbez.org/wbez128.mp3\n"
  "WXPN|88.5|Philly Indie + Talk|http://wxpn.xpn.org/xpnmp3hi\n"
  "Radio Paradise|0.0|Eclectic Rock|http://stream.radioparadise.com/mp3-128\n"
  "#\n"
  "# --- COMEDY ---\n"
  "Comedy 104|0.0|Comedy (Radiostorm)|http://ais-sa5.cdnstream1.com/b42761_64mp3\n"
  "181.FM|0.0|Comedy Club|http://listen.181fm.com/181-comedy_128k.mp3\n"
  ".977|0.0|Comedy Channel|http://29318.live.streamtheworld.com/977_COMEDY_SC\n"
  "#WAOB|106.7|Religious|\n";

void parseStationsText(const String& allText) {
  if (!radioStations.begin(allText.length())) { logf(LEVEL_ERROR, "RADIO", "no memory for the station list"); return; }
  int lineStart = 0;
  while (lineStart < (int)allText.length()) {
    int lineEnd = allText.indexOf('\n', lineStart);
    if (lineEnd < 0) lineEnd = allText.length();
    String line = allText.substring(lineStart, lineEnd);
    lineStart = lineEnd + 1;
    line.trim();
    if (!line.length() || line[0] == '#') continue;
    int firstBar = line.indexOf('|');
    int secondBar = firstBar < 0 ? -1 : line.indexOf('|', firstBar + 1);
    int thirdBar = secondBar < 0 ? -1 : line.indexOf('|', secondBar + 1);
    if (thirdBar < 0) { logf(LEVEL_WARN, "RADIO", "skipped a station line (needs 3 |)"); continue; }
    RadioStation station;
    station.callSign  = line.substring(0, firstBar);            station.callSign.trim();
    station.frequency = line.substring(firstBar + 1, secondBar); station.frequency.trim();
    station.genre     = line.substring(secondBar + 1, thirdBar); station.genre.trim();
    station.streamUrl = line.substring(thirdBar + 1);            station.streamUrl.trim();
    if (station.streamUrl.length() < 8) { logf(LEVEL_DEBUG, "RADIO", "skipped %s: no stream link", station.callSign.c_str()); continue; }
    if (!radioStations.add(station)) break;
  }
  radioStations.finish();
}

String stationListSource = "";

void writeDefaultStationsFile() {
  if (saveCardFile(STATIONS_FILE, DEFAULT_STATIONS_TEXT, strlen(DEFAULT_STATIONS_TEXT))) logf(LEVEL_INFO, "RADIO", "wrote the built-in list to %s", STATIONS_FILE);
  else logf(LEVEL_ERROR, "RADIO", "can't write %s", STATIONS_FILE);
}

void loadRadioStations() {
  if (sdCardStillPresent()) {
    recoverSdReplacement(STATIONS_FILE, String(STATIONS_FILE) + ".deckos-old");
    if (!SD.exists(STATIONS_FILE)) writeDefaultStationsFile();
    File stationFile = SD.open(STATIONS_FILE, FILE_READ);
    if (stationFile) {
      String fileText = stationFile.readString();
      stationFile.close();
      // An older built-in list: keep it as stations-old.txt and write the new one.
      if (fileText.indexOf(STATIONS_VERSION_MARKER) < 0 && (fileText.indexOf("# DeckOS radio stations.") >= 0 || fileText.indexOf("# DeckOS stations v") >= 0)) {
        String backupPath = String(RADIO_FOLDER) + "/stations-old.txt";
        SD.remove(backupPath);
        SD.rename(STATIONS_FILE, backupPath);
        writeDefaultStationsFile();
        fileText = DEFAULT_STATIONS_TEXT;
      }
      parseStationsText(fileText);
      if (!radioStations.empty()) { stationListSource = "SD CARD"; logf(LEVEL_INFO, "RADIO", "%u stations from the SD card", (unsigned)radioStations.size()); return; }
      logf(LEVEL_WARN, "RADIO", "%s has no usable stations (%u bytes), using the built-in list", STATIONS_FILE, (unsigned)fileText.length());
    } else {
      logf(LEVEL_ERROR, "RADIO", "can't read %s", STATIONS_FILE);
    }
  }
  parseStationsText(String(DEFAULT_STATIONS_TEXT));
  stationListSource = "BUILT-IN";
  logf(LEVEL_INFO, "RADIO", "%u built-in stations", (unsigned)radioStations.size());
}

// ---------------------------------------------------------------- crash list
// Stations that restarted the Cardputer are remembered (by "CALL FREQ") so
// the list can flag them and ask before trying again.
String crashedStations = "";     // "|KEXP 90.3|WXPN 88.5|"
String lastCrashReport = "";     // filled at boot if the last restart was a station crash

void loadCrashedStations() {
  settingsStore.begin("dg_core", true);
  crashedStations = settingsStore.getString("crashed", "");
  settingsStore.end();
}
void saveCrashedStations() {
  settingsStore.begin("dg_core", false);
  settingsStore.putString("crashed", crashedStations);
  settingsStore.end();
}
String stationKey(const RadioStation& station) { return station.callSign + " " + station.frequency; }
bool stationHasCrashed(const RadioStation& station) { return crashedStations.indexOf("|" + stationKey(station) + "|") >= 0; }
void forgetStationCrash(const String& key) {
  int position = crashedStations.indexOf("|" + key + "|");
  if (position < 0) return;
  crashedStations.remove(position, key.length() + 1);
  if (crashedStations == "|") crashedStations = "";
  saveCrashedStations();
}

const char* resetReasonText(esp_reset_reason_t reason) {
  switch (reason) {
    case ESP_RST_PANIC:    return "crash (panic)";
    case ESP_RST_INT_WDT:  return "froze (interrupt watchdog)";
    case ESP_RST_TASK_WDT: return "froze (task watchdog)";
    case ESP_RST_WDT:      return "froze (watchdog)";
    case ESP_RST_BROWNOUT: return "power dip (brownout)";
    default:               return "restart";
  }
}

// Called once at boot.
void checkForStationCrash() {
  loadCrashedStations();
  if (!crashGuardArmed()) return;
  disarmCrashGuard();
  esp_reset_reason_t reason = esp_reset_reason();
  if (reason != ESP_RST_PANIC && reason != ESP_RST_INT_WDT && reason != ESP_RST_TASK_WDT && reason != ESP_RST_WDT && reason != ESP_RST_BROWNOUT) return;
  String key = crashGuardStation;
  if (!key.length()) return;
  if (crashedStations.indexOf("|" + key + "|") < 0) { crashedStations += (crashedStations.length() ? "" : "|") + key + "|"; saveCrashedStations(); }
  logf(LEVEL_ERROR, "RADIO", "station %s restarted the Cardputer: %s, %luK free, last decoder message: %s", key.c_str(), resetReasonText(reason),
       (unsigned long)(crashGuardFreeHeap / 1024), crashGuardLastInfo[0] ? crashGuardLastInfo : "none");
  lastCrashReport = key + ": " + resetReasonText(reason) + ", " + String(crashGuardFreeHeap / 1024) + "K free. Last msg: " + String(crashGuardLastInfo[0] ? crashGuardLastInfo : "none");
}

// ---------------------------------------------------------------- engine helpers
int radioPlayingStation = -1;      // which list entry the engine was last asked to play
bool radioInBackground = false;
uint32_t stationSoundStartMs = 0;  // when the current station first made sound
uint32_t stationRequestedAtMs = 0;           // for "LIVE after N ms" in the log
bool stationLiveLogged = false, stationSilenceLogged = false;
String lastTunedStation;

// Sleep timer (T cycles off/15/30/60/90 min), presets on 1-9 (P then a digit saves the playing station), a short message on the Now Playing screen.
uint32_t radioSleepDeadlineMs = 0;   // 0 = off
char radioToastText[34] = "";
uint32_t radioToastUntilMs = 0;
static const int RADIO_SLEEP_CHOICES_MINUTES[] = { 0, 15, 30, 60, 90 };

bool radioSleepTimerExpired() { return radioSleepDeadlineMs && (int32_t)(millis() - radioSleepDeadlineMs) >= 0; }
int radioSleepMinutesLeft() { return radioSleepDeadlineMs ? (int)(((int32_t)(radioSleepDeadlineMs - millis()) + 59999) / 60000) : 0; }
void radioToast(const char* text) { snprintf(radioToastText, sizeof(radioToastText), "%s", text); radioToastUntilMs = millis() + 2500; }

void cycleRadioSleepTimer() {
  int currentMinutes = radioSleepMinutesLeft(), nextMinutes = 0;
  for (int choice : RADIO_SLEEP_CHOICES_MINUTES) if (choice > currentMinutes) { nextMinutes = choice; break; }
  radioSleepDeadlineMs = nextMinutes ? millis() + nextMinutes * 60000UL : 0;
  if (nextMinutes) { char text[34]; snprintf(text, sizeof(text), "SLEEP %d MIN", nextMinutes); radioToast(text); }
  else radioToast("SLEEP OFF");
}

void saveRadioPreset(int digit, const String& stationKeyText) {
  Preferences preferences;
  if (!preferences.begin("dg_radio", false)) return;
  preferences.putString(("pre" + String(digit)).c_str(), stationKeyText);
  preferences.end();
}
String loadRadioPreset(int digit) {
  Preferences preferences;
  if (!preferences.begin("dg_radio", true)) return "";
  String stationKeyText = preferences.getString(("pre" + String(digit)).c_str(), "");
  preferences.end();
  return stationKeyText;
}

void rememberTunedStation(const String& key) {
  if (key == lastTunedStation) return;
  lastTunedStation = key;
  Preferences preferences;
  if (!preferences.begin("dg_radio", false)) return;
  preferences.putString("lastStation", key);
  preferences.end();
}

// Stations that open with commercials: seconds muted at the start, per station. /deckos/radio/ad-intro.txt.
constexpr const char* RADIO_AD_INTRO_FILE = "/deckos/radio/ad-intro.txt";
constexpr const char* RADIO_AD_INTRO_TEMP_FILE = "/deckos/radio/ad-intro.tmp";
constexpr const char* RADIO_AD_INTRO_BACKUP_FILE = "/deckos/radio/ad-intro.bak";
static const int AD_INTRO_CHOICES[] = { 0, 15, 30, 45, 60 };
AdIntroList radioAdIntros;

bool loadRadioAdIntros() {
  if (!sdCardStillPresent()) return true;
  if (!recoverSdReplacement(RADIO_AD_INTRO_FILE, RADIO_AD_INTRO_BACKUP_FILE)) return false;
  if (!SD.exists(RADIO_AD_INTRO_FILE)) { radioAdIntros.loadFromText(nullptr); return true; }
  File file = SD.open(RADIO_AD_INTRO_FILE, FILE_READ);
  if (!file || file.size() > 8192) return false;
  String text = file.readString();
  radioAdIntros.loadFromText(text.c_str());
  return true;
}

bool saveRadioAdIntros() {
  std::string text = radioAdIntros.saveToText();
  CardSave save(RADIO_AD_INTRO_FILE, RADIO_AD_INTRO_TEMP_FILE, RADIO_AD_INTRO_BACKUP_FILE);
  save.write((const uint8_t*)text.c_str(), text.size());
  return save.finish();
}

void playStation(int stationIndex) {
  radioPlayingStation = stationIndex;
  stationSoundStartMs = 0;
  String key = stationKey(radioStations[stationIndex]);
  armCrashGuard(key);
  rememberTunedStation(key);
  stationRequestedAtMs = millis(); stationLiveLogged = false; stationSilenceLogged = false;
  logf(LEVEL_INFO, "RADIO", "=== %s %s", radioStations[stationIndex].displayName().c_str(),
       radioStations[stationIndex].streamUrl.startsWith("https") ? "(https: needs ~40 KB more memory)" : "");
  pendingIntroMuteMs = (uint32_t)radioAdIntros.secondsFor(key.c_str()) * 1000;
  snprintf(pendingRewindStationKey, sizeof(pendingRewindStationKey), "%s", key.c_str());   // this station gets a rewind
  requestAudio(AUDIO_REQUEST_STREAM, radioStations[stationIndex].streamUrl.c_str());
}

bool tryPlayStation(int stationIndex) {
  const RadioStation& station = radioStations[stationIndex];
  if (stationHasCrashed(station) && !askYesNo("RADIO", station.displayName() + " restarted the Cardputer. Try?", false)) return false;
  playStation(stationIndex);
  return true;
}

// One line when the station first makes sound, one if it's still silent after 10 s.
void logStationProgress() {
  if (radioPlayingStation < 0 || stationLiveLogged) return;
  if (millis() - scopeLastUpdateMs < 500) {
    stationLiveLogged = true;
    logf(LEVEL_INFO, "RADIO", "LIVE after %lu ms", (unsigned long)(millis() - stationRequestedAtMs));
    queueMemoryLine();
  } else if (!stationSilenceLogged && millis() - stationRequestedAtMs > 10000) {
    stationSilenceLogged = true;
    logf(LEVEL_ERROR, "RADIO", "no sound 10 s after start: %s (last decoder message: %s)",
         audioRefusedAac ? "AAC refused" : audioConnectFailed ? "connect failed" : audioIsPlaying() ? "connected but silent" : "not playing",
         audioLastInfo[0] ? audioLastInfo : "none");
    queueMemoryLine();
  }
}

// Once a station has played cleanly for 10 seconds, it's trusted again.
void serviceCrashGuard() {
  logStationProgress();
  if (radioPlayingStation < 0 || !crashGuardArmed()) return;
  bool hasSound = millis() - scopeLastUpdateMs < 500;
  if (!hasSound) { stationSoundStartMs = 0; return; }
  if (!stationSoundStartMs) stationSoundStartMs = millis();
  if (millis() - stationSoundStartMs > 10000) {
    disarmCrashGuard();
    forgetStationCrash(stationKey(radioStations[radioPlayingStation]));
  }
}

void stopBackgroundRadio() {
  if (!radioInBackground) return;
  radioInBackground = false;
  backgroundRadioLabel[0] = 0;
  radioPlayingStation = -1;
  stopAudioEngine();
  radioStations.clear();
}

// A station that played and then dropped out comes back by itself: tries after 2, 5, 11, 23 s and then every 30 s, for 10
// minutes (waiting while Wi-Fi is away). One that never made a sound isn't retried: it says what's wrong instead.
struct RadioComeback { int heardStation = -1; uint32_t lostAtMs = 0, nextTryMs = 0; uint8_t tries = 0; } radioComeback;
const uint32_t RADIO_COMEBACK_MS = 10 * 60 * 1000;

bool radioIsComingBack() {
  return radioComeback.lostAtMs && radioPlayingStation >= 0 && radioComeback.heardStation == radioPlayingStation && millis() - radioComeback.lostAtMs < RADIO_COMEBACK_MS;
}

void serviceRadioComeback() {
  if (radioPlayingStation < 0) { radioComeback = RadioComeback(); return; }
  uint32_t now = millis();
  if (audioIsPlaying() && scopeLastUpdateMs && now - scopeLastUpdateMs < 500) { radioComeback = RadioComeback(); radioComeback.heardStation = radioPlayingStation; return; }
  if (radioComeback.heardStation != radioPlayingStation || audioRefusedAac || !(audioFinished || audioConnectFailed)) return;
  if (!radioComeback.lostAtMs) { radioComeback.lostAtMs = now ? now : 1; radioComeback.nextTryMs = now + 2000; }
  if (!radioIsComingBack() || WiFi.status() != WL_CONNECTED || (int32_t)(now - radioComeback.nextTryMs) < 0) return;
  radioComeback.nextTryMs = now + min<uint32_t>(30000, 3000UL << min<int>(radioComeback.tries++, 4));
  logf(LEVEL_INFO, "RADIO", "station dropped out, try %d", radioComeback.tries);
  playStation(radioPlayingStation);
}

void serviceBackgroundRadio() {
  if (!radioInBackground) return;
  if (radioSleepTimerExpired()) { radioSleepDeadlineMs = 0; logf(LEVEL_INFO, "RADIO", "sleep timer: stopping"); stopBackgroundRadio(); return; }
  serviceRadioComeback();
  if ((audioFinished || audioConnectFailed) && !radioIsComingBack()) stopBackgroundRadio();
  else serviceCrashGuard();
}

// ---------------------------------------------------------------- screens
static const int RADIO_ROW_HEIGHT = 15;
static const int RADIO_VISIBLE_ROWS = 7;

constexpr const char* RADIO_FLAGS_FILE = "/deckos/radio/flagged.txt";
constexpr const char* RADIO_FLAGS_TEMP_FILE = "/deckos/radio/flagged.tmp";
constexpr const char* RADIO_FLAGS_BACKUP_FILE = "/deckos/radio/flagged.bak";

bool loadRadioFlags(StationFlagList& stationFlags) {
  if (!sdCardStillPresent()) return true;
  if (!recoverSdReplacement(RADIO_FLAGS_FILE, RADIO_FLAGS_BACKUP_FILE)) return false;
  if (!SD.exists(RADIO_FLAGS_FILE)) { stationFlags.loadFromText(nullptr); return true; }
  File file = SD.open(RADIO_FLAGS_FILE, FILE_READ);
  if (!file || file.size() > 16384) return false;
  size_t expectedSize = file.size();
  String text = file.readString();
  if (text.length() != expectedSize) return false;
  stationFlags.loadFromText(text.c_str());
  return true;
}

bool saveRadioFlags(const StationFlagList& stationFlags) {
  std::string text = stationFlags.saveToText();
  if (text.size() > 16384) return false;
  CardSave save(RADIO_FLAGS_FILE, RADIO_FLAGS_TEMP_FILE, RADIO_FLAGS_BACKUP_FILE);
  save.write((const uint8_t*)text.c_str(), text.size());
  return save.finish();
}

// The station list. In the main list the FLAGGED folder is the first row (easier to reach than the bottom of the list, below
// every station); inside the folder there are only the flagged stations.
struct RadioListView {
  std::vector<int> stationIndices;   // in station-list order
  bool showingFlagged = false;
  int flaggedCount = 0;
  int selectedRow = 0, firstVisibleRow = 0;

  int folderRows() const { return showingFlagged ? 0 : 1; }
  int rows() const { return stationIndices.size() + folderRows(); }
  int stationAt(int row) const {
    int position = row - folderRows();
    return position >= 0 && position < (int)stationIndices.size() ? stationIndices[position] : -1;
  }
  int rowOf(int station) const {
    auto found = std::find(stationIndices.begin(), stationIndices.end(), station);
    return found == stationIndices.end() ? -1 : (int)(found - stationIndices.begin()) + folderRows();
  }
  // the next / previous station after `station` in list order (works even when `station` was just flagged out of this list)
  int neighbourOf(int station, bool forward) const {
    if (stationIndices.empty()) return -1;
    if (forward) { for (int candidate : stationIndices) if (candidate > station) return candidate; return stationIndices.front(); }
    for (int position = (int)stationIndices.size() - 1; position >= 0; --position) if (stationIndices[position] < station) return stationIndices[position];
    return stationIndices.back();
  }
  void rebuild(const StationFlagList& flags) {
    stationIndices.clear();
    flaggedCount = 0;
    for (size_t index = 0; index < radioStations.size(); ++index) {
      bool flagged = flags.isFlagged(stationKey(radioStations[index]).c_str());
      if (flagged) flaggedCount++;
      if (flagged == showingFlagged) stationIndices.push_back(index);
    }
    selectedRow = constrain(selectedRow, 0, max(0, rows() - 1));
    firstVisibleRow = constrain(firstVisibleRow, 0, max(0, rows() - RADIO_VISIBLE_ROWS));
  }
};

void drawStationList(const RadioListView& view) {
  static TextScroll selectedStationScroll, selectedGenreScroll;
  clearScreen();
  if (view.showingFlagged) drawStatusBar("FLAGGED");
  else drawStatusBar("RADIO");
  const int listTop = STATUS_BAR_HEIGHT + 1;
  if (!view.rows()) drawMessagePanel("EMPTY FOLDER", "No flagged stations", "", false);
  else beginListRows(listTop, RADIO_ROW_HEIGHT, view.selectedRow - view.firstVisibleRow);
  for (int row = 0; row < RADIO_VISIBLE_ROWS && view.firstVisibleRow + row < view.rows(); ++row) {
    int rowIndex = view.firstVisibleRow + row;
    int stationIndex = view.stationAt(rowIndex);
    int rowY = listTop + row * RADIO_ROW_HEIGHT;
    bool isSelected = rowIndex == view.selectedRow;
    if (stationIndex < 0) {
      drawListRow(rowY, RADIO_ROW_HEIGHT, isSelected, "FLAGGED (" + String(view.flaggedCount) + ")  >", "", theme.accent, theme.dim, 0);   // folder row
      continue;
    }
    const RadioStation& station = radioStations[stationIndex];
    screenCanvas.setFont(FONT_BODY);
    screenCanvas.setTextDatum(middle_left);
    String bandText = stationBandText(station.frequency);
    if (!bandText.length()) bandText = "WEB";
    constexpr int stationNameWidth = SCREEN_WIDTH - 124;
    int callWidth = screenCanvas.textWidth(station.callSign);
    bool nameFits = callWidth + 5 + screenCanvas.textWidth(bandText) <= stationNameWidth;
    screenCanvas.setTextColor(isSelected ? theme.selectText : theme.normal);
    if (isSelected && !nameFits) {
      String fullName = station.callSign + "  " + bandText;
      drawScrollingText(fullName.c_str(), 16, rowY, stationNameWidth, RADIO_ROW_HEIGHT, selectedStationScroll);
    } else if (nameFits) {
      if (isSelected) selectedStationScroll = {};
      screenCanvas.drawString(station.callSign, 16, rowY + RADIO_ROW_HEIGHT / 2);
      screenCanvas.setTextColor(isSelected ? theme.selectText : theme.accent);
      screenCanvas.drawString(bandText, 16 + callWidth + 5, rowY + RADIO_ROW_HEIGHT / 2);
    } else {
      screenCanvas.drawString(fitTextToWidth(station.callSign, stationNameWidth), 16, rowY + RADIO_ROW_HEIGHT / 2);
    }
    screenCanvas.setFont(FONT_SMALL);
    screenCanvas.setTextDatum(middle_right);
    bool crashed = stationHasCrashed(station);
    screenCanvas.setTextColor(isSelected ? theme.selectText : (crashed ? theme.alert : theme.info));
    if (isSelected && !crashed && screenCanvas.textWidth(station.genre) > 92) {
      drawScrollingText(station.genre.c_str(), SCREEN_WIDTH - 103, rowY, 92, RADIO_ROW_HEIGHT, selectedGenreScroll);
    } else {
      if (isSelected) selectedGenreScroll = {};
      screenCanvas.drawString(crashed ? String("RESTARTED IT") : fitTextToWidth(station.genre, 92), SCREEN_WIDTH - 11, rowY + RADIO_ROW_HEIGHT / 2);
    }
    if (stationIndex == radioPlayingStation && audioIsPlaying()) {
      uint16_t markerColor = isSelected ? theme.selectText : theme.good;
      screenCanvas.fillTriangle(5, rowY + 3, 5, rowY + 11, 11, rowY + 7, markerColor);
    }
  }
  if (view.rows() > RADIO_VISIBLE_ROWS) {
    int trackTop = listTop, trackHeight = RADIO_VISIBLE_ROWS * RADIO_ROW_HEIGHT;
    int thumbHeight = max(6, trackHeight * RADIO_VISIBLE_ROWS / view.rows());
    int thumbTop = trackTop + (trackHeight - thumbHeight) * view.firstVisibleRow / (view.rows() - RADIO_VISIBLE_ROWS);
    screenCanvas.drawFastVLine(SCREEN_WIDTH - 3, trackTop, trackHeight, theme.dark);
    screenCanvas.fillRect(SCREEN_WIDTH - 4, thumbTop, 3, thumbHeight, theme.dim);
  }
  drawHintBarPages(";. move  ,/ page  OK open", view.showingFlagged ? "A-Z jump  F unflag  TAB live  DEL back" : "A-Z jump  F flag  TAB live  DEL exit");
  presentFrame();
}

void drawNowPlaying(int stationIndex, bool flagged, const RadioRecording& recording) {
  static TextScroll stationScroll, bandScroll, genreScroll, titleScroll;
  clearScreen();
  drawStatusBar("RADIO");
  const RadioStation& station = radioStations[stationIndex];

  // state badge
  bool thisStation = radioPlayingStation == stationIndex;
  bool hasSound = millis() - scopeLastUpdateMs < 500;
  const char* stateText;
  uint16_t badgeColor;
  if (thisStation && audioRefusedAac)          { stateText = "AAC ONLY"; badgeColor = theme.alert; }
  else if (thisStation && radioIsComingBack()) { stateText = "RETRYING"; badgeColor = theme.accent; }
  else if (thisStation && audioConnectFailed)  { stateText = "NO SIGNAL"; badgeColor = theme.alert; }
  else if (thisStation && audioConnecting)     { stateText = "TUNING"; badgeColor = theme.accent; }
  else if (thisStation && audioIsPlaying() && audioIntroSecondsLeft()) { stateText = "ADS"; badgeColor = theme.accent; }
  else if (thisStation && audioIsPlaying() && radioRewind.shifted && radioRewind.active && radioRewind.behindSeconds.load() > 3) {
    // rewound (B): how far behind live, until L
    static char behindText[12];
    uint32_t behind = radioRewind.behindSeconds.load();
    snprintf(behindText, sizeof(behindText), "-%lu:%02lu", (unsigned long)(behind / 60), (unsigned long)(behind % 60));
    stateText = behindText; badgeColor = theme.accent;
  }
  else if (thisStation && audioIsPlaying())    { stateText = hasSound ? "LIVE" : "BUFFERING"; badgeColor = hasSound ? theme.good : theme.accent; }
  else if (thisStation && audioFinished)       { stateText = "ENDED"; badgeColor = theme.alert; }
  else                                          { stateText = "STOPPED"; badgeColor = theme.dim; }
  screenCanvas.setFont(FONT_SMALL);
  screenCanvas.setTextDatum(middle_right);
  bool isLive = thisStation && audioIsPlaying() && hasSound && !audioIntroSecondsLeft() &&
                !(radioRewind.shifted && radioRewind.active && radioRewind.behindSeconds.load() > 3);
  int badgeWidth = (int)screenCanvas.textWidth(stateText) + (isLive ? 17 : 10);
  int badgeX = SCREEN_WIDTH - badgeWidth - 4;
  screenCanvas.fillRoundRect(badgeX, 20, badgeWidth, 13, 3, badgeColor);
  if (isLive) {
    bool pulse = (millis() / 450) % 2;
    screenCanvas.fillCircle(badgeX + 6, 26, 2, pulse ? SLOT_BLACK : theme.dark);
  }
  screenCanvas.setTextColor(SLOT_BLACK);
  screenCanvas.drawString(stateText, SCREEN_WIDTH - 9, 27);

  screenCanvas.setFont(&fonts::Orbitron_Light_24);
  screenCanvas.setTextColor(theme.bright);
  drawScrollingText(station.callSign.c_str(), 6, 18, SCREEN_WIDTH - badgeWidth - 14, 25, stationScroll);

  // Station frequency and genre share the line below the name.
  screenCanvas.setFont(FONT_BODY);
  screenCanvas.setTextColor(theme.accent);
  String bandText = stationBandText(station.frequency);
  drawScrollingText(bandText.length() ? bandText.c_str() : "WEB STREAM", 6, 43, 98, 14, bandScroll);
  screenCanvas.setTextColor(theme.info);
  drawScrollingText(station.genre.c_str(), 109, 43, SCREEN_WIDTH - 115, 14, genreScroll);
  // Keep one complete title even if a new one arrives while the frame is drawn.
  char titleText[sizeof(audioStreamTitle)];
  portENTER_CRITICAL(&audioStreamTitleLock);
  memcpy(titleText, audioStreamTitle, sizeof(titleText));
  portEXIT_CRITICAL(&audioStreamTitleLock);
  uint16_t titleColor = theme.normal;
  if (thisStation && (audioConnectFailed || (!titleText[0] && !hasSound))) {
    const char* reasonText = strlen(audioLastInfo) ? audioLastInfo : (audioConnectFailed ? "Couldn't connect to this stream" : "");
    strncpy(titleText, reasonText, sizeof(titleText) - 1); titleText[sizeof(titleText) - 1] = 0;
    titleColor = audioConnectFailed ? theme.alert : theme.dim;
  }
  if (thisStation && radioIsComingBack()) {
    strcpy(titleText, WiFi.status() == WL_CONNECTED ? "Lost the station, trying again" : "Lost Wi-Fi, waiting for it");
    titleColor = theme.accent;
  }
  if (thisStation && audioRefusedAac) { strcpy(titleText, "AAC stream. DeckOS plays MP3 only."); titleColor = theme.alert; }
  uint32_t introSecondsLeft = thisStation ? audioIntroSecondsLeft() : 0;
  if (introSecondsLeft) {
    snprintf(titleText, sizeof(titleText), "Commercials playing... %lu s", (unsigned long)introSecondsLeft);
    titleColor = theme.accent;
  }
  if (titleText[0]) {
    screenCanvas.setTextColor(titleColor);
    drawScrollingText(titleText, 6, 57, SCREEN_WIDTH - 12, 15, titleScroll);
  }

  int meterY = CONTENT_BOTTOM - 10;
  int scopeTop = 73;
  int scopeHeight = max(34, meterY - scopeTop - 4);
  drawOscilloscope(4, scopeTop, SCREEN_WIDTH - 8, scopeHeight);
  if (introSecondsLeft) {
    // countdown ring over the right end of the scope: the arc shrinks as the muted time runs out
    uint32_t totalSeconds = (audioIntroMuteMs.load() + 999) / 1000;
    int centerX = SCREEN_WIDTH - 24, centerY = scopeTop + scopeHeight / 2;
    screenCanvas.fillCircle(centerX, centerY, 16, theme.background);
    screenCanvas.drawCircle(centerX, centerY, 15, theme.dim);
    float fraction = totalSeconds ? (float)introSecondsLeft / totalSeconds : 0;
    screenCanvas.fillArc(centerX, centerY, 15, 12, -90.0f, -90.0f + 360.0f * fraction, theme.accent);
    screenCanvas.setFont(FONT_SMALL);
    screenCanvas.setTextDatum(middle_center);
    screenCanvas.setTextColor(theme.bright);
    screenCanvas.drawString(String(introSecondsLeft), centerX, centerY);
  }
  if (recording.active()) {
    // an .mp3 recording runs at the station's bitrate, a .wav at 16 kHz mono
    uint32_t kbps = audioStreamBitrateKbps();
    uint32_t seconds = recording.mp3Bytes ? (kbps ? recording.outputBytes / (kbps * 125) : 0) : recording.outputBytes / (2 * RADIO_CAPTURE_RATE);
    char detail[30];
    snprintf(detail, sizeof(detail), "REC %lu:%02lu  %luK", (unsigned long)(seconds / 60), (unsigned long)(seconds % 60),
             (unsigned long)(recording.outputBytes / 1024));
    screenCanvas.setFont(FONT_SMALL);
    screenCanvas.setTextDatum(middle_left);
    screenCanvas.setTextColor(theme.alert);
    int pillW = (int)screenCanvas.textWidth(detail) + 12;
    screenCanvas.fillRoundRect(6, scopeTop + 2, pillW, 12, 3, theme.background);
    screenCanvas.drawRoundRect(6, scopeTop + 2, pillW, 12, 3, theme.alert);
    screenCanvas.drawString(detail, 12, scopeTop + 8);
  }

  // volume slider + peak-hold level meter + free heap / toast / sleep timer
  screenCanvas.setFont(FONT_SMALL);
  screenCanvas.setTextDatum(middle_left);
  screenCanvas.setTextColor(theme.info);
  screenCanvas.drawString("VOL", 4, meterY + 4);
  drawSliderBar(26, meterY, 80, 8, speakerVolume / 255.0f, theme.accent, false);
  screenCanvas.drawString("LVL", 112, meterY + 4);
  drawLevelMeter(132, meterY, 12, 4, 8, currentAudioLevel());
  uint32_t freeKilobytes = ESP.getFreeHeap() / 1024;
  uint32_t biggestBlockKilobytes = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) / 1024;
  screenCanvas.setTextDatum(middle_right);
  // A sleep timer or a short message takes the place of the stream's speed (the memory figure while Settings > DEBUG LOG is on)
  char sideText[40] = "";
  bool toastShowing = radioToastUntilMs && (int32_t)(millis() - radioToastUntilMs) < 0;
  if (toastShowing) snprintf(sideText, sizeof(sideText), "%s", radioToastText);
  else if (radioSleepDeadlineMs) snprintf(sideText, sizeof(sideText), "SLEEP %d MIN", radioSleepMinutesLeft());
  if (sideText[0]) {
    screenCanvas.fillRect(156, meterY - 1, SCREEN_WIDTH - 156, 10, theme.background);
    screenCanvas.setTextColor(toastShowing ? theme.bright : theme.accent);
    screenCanvas.drawString(sideText, SCREEN_WIDTH - 4, meterY + 4);
  } else {
    uint32_t kbps = thisStation && audioIsPlaying() ? audioStreamBitrateKbps() : 0;
    String figure = debugLoggingEnabled ? String(freeKilobytes) + "/" + String(biggestBlockKilobytes) + "K" : kbps ? String(kbps) + "k" : String("");
    screenCanvas.setTextColor(debugLoggingEnabled && biggestBlockKilobytes < 24 ? theme.alert : theme.dim);
    screenCanvas.drawString(figure, SCREEN_WIDTH - 4, meterY + 4);
  }
  const char* recordHint = recording.active() ? (flagged ? "R save  F unflag  T sleep  DEL list" : "R save  F flag  T sleep  DEL list")
                                             : (flagged ? "R rec F unflag A ads T sleep P+1-9" : "R rec F flag A ads T sleep P+1-9");
  bool rewound = radioRewind.shifted && radioRewind.behindSeconds.load() > 3;
  drawHintBarPages(rewound ? ",/ station  B back  L live" : ",/ station  -= vol  B back 10s", recordHint);
  presentFrame();
}

void showRadioMessage(const char* title, const String& lineOne, const String& lineTwo) {
  for (;;) {
    M5Cardputer.update();
    clearScreen();
    drawStatusBar("RADIO");
    drawMessagePanel(title, lineOne, lineTwo, true);
    presentFrame();
    KeyPress press = readNavigationKey();
    if (press.any && (press.back || press.enter)) return;
    waitForNextFrame();   // paces to ~25 ms a frame instead of a fixed delay after it
  }
}

void runRadioApp() {
  static String lastSelectedStation;
  bool wasInBackground = radioInBackground;
  if (!wasInBackground) loadRadioStations();
  radioInBackground = false;
  backgroundRadioLabel[0] = 0;
  if (radioStations.empty()) { showRadioMessage("NO STATIONS", "stations.txt has no usable lines", "Press DEL to go back"); return; }
  StationFlagList flags;
  if (!loadRadioFlags(flags)) showRadioMessage("FLAGGED STATIONS", "Couldn't read flagged.txt", "Enter to continue");
  if (!loadRadioAdIntros()) showRadioMessage("AD INTROS", "Couldn't read ad-intro.txt", "Enter to continue");
  if (!wasInBackground && WiFi.status() != WL_CONNECTED) {
    if (!savedWifiName.length()) { showRadioMessage("NO WI-FI", "Radio needs Wi-Fi.", "Set it up in SETTINGS first"); return; }
    if (!waitForWifi("RADIO", 12000)) { if (!wifiWaitStopped) showRadioMessage("NO WI-FI", "Couldn't join " + savedWifiName, "SETTINGS > CONNECTIVITY"); return; }
  }
  if (!startAudioEngine()) {
    showRadioMessage("AUDIO ERROR", audioEngineRunning() ? "Previous audio is closing" : "Not enough memory to start", "Try again in a moment.");
    return;
  }
  if (!wasInBackground) radioPlayingStation = -1;
  if (!lastTunedStation.length()) {
    Preferences preferences;
    if (preferences.begin("dg_radio", true)) {
      lastTunedStation = preferences.getString("lastStation", "");
      preferences.end();
    }
  }

  RadioListView view;
  view.rebuild(flags);
  for (size_t index = 0; index < radioStations.size(); ++index) {
    int row = view.rowOf(index);
    if (row >= 0 && stationKey(radioStations[index]) == lastSelectedStation) { view.selectedRow = row; break; }
  }
  int playingViewStation = wasInBackground ? radioPlayingStation : -1;
  for (int index : view.stationIndices) {
    if (wasInBackground) break;
    if (stationKey(radioStations[index]) != lastTunedStation) continue;
    view.selectedRow = view.rowOf(index);
    if (!stationHasCrashed(radioStations[index])) {
      playStation(index);
      playingViewStation = index;
    }
    break;
  }
  bool volumeNeedsSaving = false;
  uint32_t lastVolumeChangeMs = 0;
  char typeAheadText[10] = ""; int typeAheadLength = 0; uint32_t typeAheadLastMs = 0;
  uint32_t presetArmedUntilMs = 0;   // P pressed: the next digit saves the playing station
  RadioRecording recording;
  uint32_t lastRecordKeyMs = UINT32_MAX;
  auto finishRecording = [&](bool outputHealthy = true) {
    if (!finishRadioRecording(recording, outputHealthy))
      showRadioMessage("RECORDING ERROR", "Check the SD card", "Enter to continue");
  };
  uint32_t lastFlagKeyMs = UINT32_MAX;
  auto toggleFlag = [&](int stationIndex) {
    if (lastFlagKeyMs == keyHeldSinceMs) return;
    lastFlagKeyMs = keyHeldSinceMs;
    if (!requireSdCard("RADIO")) return;
    String key = stationKey(radioStations[stationIndex]);
    if (!loadRadioFlags(flags)) {
      showRadioMessage("FLAGGED STATIONS", "Couldn't read flagged.txt", "Enter to continue");
      return;
    }
    bool nowFlagged = flags.toggle(key.c_str());
    if (!saveRadioFlags(flags)) {
      flags.setFlagged(key.c_str(), !nowFlagged);
      showRadioMessage("FLAG FAILED", "Couldn't save flagged.txt", "Enter to continue");
    }
    view.rebuild(flags);
  };

  for (;;) {
    if (recording.active()) {
      bool wroteAll = drainRadioRecording(recording, 4096);
      bool cardNearlyFull = recording.outputBytes >= recording.byteLimit;
      if (!wroteAll || cardNearlyFull || audioFinished || audioConnectFailed) {
        finishRecording(wroteAll);
        if (cardNearlyFull) showRadioMessage("RECORDING SAVED", "SD card is nearly full", "Enter to continue");
      }
    }
    M5Cardputer.update();
    serviceNetwork();
    KeyPress press = readNavigationKey();

    if (playingViewStation < 0) {
      if (press.any) {
        if (press.back) {
          if (!view.showingFlagged) break;
          view.showingFlagged = false;
          view.rebuild(flags);
          view.selectedRow = view.firstVisibleRow = 0;   // back on the folder row
        }
        view.selectedRow = stepListSelection(view.selectedRow, view.rows(), press, true);
        if (press.left) view.selectedRow = max(0, view.selectedRow - RADIO_VISIBLE_ROWS);
        if (press.right && view.rows()) view.selectedRow = min(view.rows() - 1, view.selectedRow + RADIO_VISIBLE_ROWS);
        char character = toupper((unsigned char)press.typedCharacter);
        int selectedStation = view.stationAt(view.selectedRow);
        if (character == 'F' && selectedStation >= 0) toggleFlag(selectedStation);
        else if (character != 'F' && isalnum((unsigned char)character)) {   // not '.': that's the down key
          // type-ahead: "W", "WF", "WFM" narrows to WFMU; digits match the frequency ("91" finds 91.1). A pause starts a new word.
          if (millis() - typeAheadLastMs > 1300 || typeAheadLength >= (int)sizeof(typeAheadText) - 1) typeAheadLength = 0;
          typeAheadLastMs = millis();
          typeAheadText[typeAheadLength++] = character; typeAheadText[typeAheadLength] = 0;
          int rowCount = view.rows();
          bool foundMatch = false;
          for (int attempt = 0; attempt < 2 && !foundMatch; ++attempt) {
            if (attempt == 1) {   // nothing starts with the whole word: treat the key as the first letter of a new word (and cycle)
              if (typeAheadLength <= 1) break;
              typeAheadText[0] = character; typeAheadText[1] = 0; typeAheadLength = 1;
            }
            for (int step = (typeAheadLength > 1 && attempt == 0) ? 0 : 1; step <= rowCount; ++step) {
              int row = (view.selectedRow + step) % rowCount;
              int station = view.stationAt(row);
              if (station < 0) continue;
              String callSignUpper = radioStations[station].callSign; callSignUpper.toUpperCase();
              if (callSignUpper.startsWith(typeAheadText) || radioStations[station].frequency.startsWith(typeAheadText)) { view.selectedRow = row; foundMatch = true; break; }
            }
          }
        }
        selectedStation = view.stationAt(view.selectedRow);
        if (press.enter) {
          if (selectedStation >= 0 && tryPlayStation(selectedStation)) playingViewStation = selectedStation;
          else if (selectedStation < 0 && !view.showingFlagged) {
            view.showingFlagged = true;
            view.selectedRow = view.firstVisibleRow = 0;
            view.rebuild(flags);
          }
        }
        if (press.tab && radioPlayingStation >= 0) playingViewStation = radioPlayingStation;
      }
      if (view.selectedRow < view.firstVisibleRow) view.firstVisibleRow = view.selectedRow;
      if (view.selectedRow >= view.firstVisibleRow + RADIO_VISIBLE_ROWS) view.firstVisibleRow = view.selectedRow - RADIO_VISIBLE_ROWS + 1;
      drawStationList(view);
    } else {
      if (press.any) {
        if ((press.left || press.right) && !view.stationIndices.empty()) {
          finishRecording();
          // next / previous in list order from where we are (flagging the playing station used to send this back to the top)
          int nextStation = view.neighbourOf(playingViewStation, press.right);
          if (tryPlayStation(nextStation)) playingViewStation = nextStation;
        }
        if (volumeStepFromKey(press)) {
          int newVolume = speakerVolume + 12 * volumeStepFromKey(press);
          speakerVolume = constrain(newVolume, 0, 255);
          volumeNeedsSaving = true; lastVolumeChangeMs = millis();
        }
        if (press.space || press.enter) {
          finishRecording();
          if (radioPlayingStation == playingViewStation && (audioIsPlaying() || radioIsComingBack())) { requestAudio(AUDIO_REQUEST_STOP, nullptr); radioPlayingStation = -1; disarmCrashGuard(); }
          else tryPlayStation(playingViewStation);
        }
        char character = toupper((unsigned char)press.typedCharacter);
        if (character == 'F') toggleFlag(playingViewStation);
        if (character == 'T') cycleRadioSleepTimer();
        if (character == 'P') { presetArmedUntilMs = millis() + 4000; radioToast("SAVE AS 1-9?"); }
        if (character >= '1' && character <= '9') {
          int digit = character - '0';
          if (presetArmedUntilMs && (int32_t)(millis() - presetArmedUntilMs) < 0) {
            saveRadioPreset(digit, stationKey(radioStations[playingViewStation]));
            char text[34]; snprintf(text, sizeof(text), "SAVED AS %d", digit); radioToast(text);
          } else {
            String presetKey = loadRadioPreset(digit);
            int presetStation = -1;
            for (size_t index = 0; index < radioStations.size() && presetKey.length(); ++index)
              if (stationKey(radioStations[index]) == presetKey) { presetStation = (int)index; break; }
            if (presetStation < 0) { char text[34]; snprintf(text, sizeof(text), "PRESET %d EMPTY", digit); radioToast(text); }
            else { finishRecording(); if (tryPlayStation(presetStation)) playingViewStation = presetStation; }
          }
          presetArmedUntilMs = 0;
        }
        // the rewind (radio_rewind.h): B back 10 s at a time (up to 60), L back to live
        if (character == 'B' && radioPlayingStation == playingViewStation) {
          if (rewindIsReady()) rewindRequestBack(10);   // (nothing buffered yet: B does nothing)
        }
        if (character == 'L' && radioRewind.shifted && radioRewind.behindSeconds.load() > 3) rewindRequestLive();
        if (character == 'A' && requireSdCard("RADIO")) {
          // A cycles this station's ad intro: off, 15, 30, 45, 60 s. Applies at once if it's playing.
          String key = stationKey(radioStations[playingViewStation]);
          int current = radioAdIntros.secondsFor(key.c_str()), next = 0;
          for (size_t index = 0; index < sizeof(AD_INTRO_CHOICES) / sizeof(AD_INTRO_CHOICES[0]); ++index)
            if (AD_INTRO_CHOICES[index] > current) { next = AD_INTRO_CHOICES[index]; break; }
          radioAdIntros.setSeconds(key.c_str(), next);
          if (!saveRadioAdIntros()) showRadioMessage("AD INTRO", "Couldn't save ad-intro.txt", "Enter to continue");
          if (radioPlayingStation == playingViewStation) audioIntroMuteMs = (uint32_t)next * 1000;
          logf(LEVEL_INFO, "RADIO", "ad intro for %s: %d s", key.c_str(), next);
        }
        if (character == 'R' && keyHeldSinceMs != lastRecordKeyMs) {
          lastRecordKeyMs = keyHeldSinceMs;
          if (recording.active()) finishRecording();
          else if (!audioIsPlaying() || millis() - scopeLastUpdateMs >= 500) {
            showRadioMessage("RECORDING", "Wait for the station to play", "Enter to continue");
          } else if (requireSdCard("RADIO")) {
            const char* error = beginRadioRecording(recording, radioStations[playingViewStation].displayName());
            if (error) showRadioMessage("CAN'T RECORD", error, "Enter to continue");
          }
        }
        if (press.back) {
          finishRecording();
          int row = view.rowOf(playingViewStation);
          if (row >= 0) view.selectedRow = row;
          playingViewStation = -1;
        }
      }
      if (playingViewStation >= 0)
        drawNowPlaying(playingViewStation, flags.isFlagged(stationKey(radioStations[playingViewStation]).c_str()), recording);
    }
    if (radioSleepTimerExpired()) {
      radioSleepDeadlineMs = 0;
      finishRecording();
      requestAudio(AUDIO_REQUEST_STOP, nullptr); radioPlayingStation = -1; disarmCrashGuard();
      radioToast("SLEEP: STOPPED");
      logf(LEVEL_INFO, "RADIO", "sleep timer: stopped the station");
    }
    serviceCrashGuard();
    serviceRadioComeback();
    if (volumeNeedsSaving && millis() - lastVolumeChangeMs > 2000) { saveSettings(); volumeNeedsSaving = false; }
    waitForNextFrame();   // paces to ~25 ms a frame instead of a fixed delay after it
  }
  int selectedStation = view.stationAt(view.selectedRow);
  finishRecording();
  if (selectedStation >= 0) lastSelectedStation = stationKey(radioStations[selectedStation]);
  flushLogToSd();
  if (volumeNeedsSaving) saveSettings();
  if (backgroundRadioEnabled && radioPlayingStation >= 0 && (radioIsComingBack() || (audioIsPlaying() && !audioConnectFailed && !audioFinished))) {
    radioInBackground = true;
    snprintf(backgroundRadioLabel, sizeof(backgroundRadioLabel), "R %.5s", radioStations[radioPlayingStation].callSign.c_str());
    logf(LEVEL_INFO, "RADIO", "playing in the background");
    return;
  }
  disarmCrashGuard();
  stopAudioEngine();
  radioStations.clear();
}
