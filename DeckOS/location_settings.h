// =====================================================================
//  SHARED LOCATION SETTING — one place for Weather, Planes, and Clock.
//
//  Accepts either:
//    - a 5-digit US zip code (converted once to lat/lon when online)
//    - latitude, longitude coordinates (e.g. "37.7749, -122.4194")
//
//  Pure parsing helpers live outside #ifdef ARDUINO so ralph/tests can
//  test them directly on the PC.
// =====================================================================
#pragma once
#include <ctype.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum LocationInputKind : uint8_t {
  LOCATION_INPUT_INVALID = 0,
  LOCATION_INPUT_EMPTY,
  LOCATION_INPUT_ZIP,
  LOCATION_INPUT_COORDS
};

inline bool isUsZipCodeText(const char* text) {
  if (!text) return false;
  while (*text == ' ' || *text == '\t') ++text;
  int digits = 0;
  while (isdigit((unsigned char)text[digits])) ++digits;
  if (digits != 5) return false;
  const char* tail = text + 5;
  while (*tail == ' ' || *tail == '\t') ++tail;
  return *tail == 0;
}

inline bool parseLocationCoords(const char* text, double& latitudeOut, double& longitudeOut) {
  if (!text) return false;
  char* end = nullptr;
  double lat = strtod(text, &end);
  if (end == text) return false;
  while (*end == ' ' || *end == '\t' || *end == ',') ++end;
  if (!*end) return false;
  char* end2 = nullptr;
  double lon = strtod(end, &end2);
  if (end2 == end) return false;
  while (*end2 == ' ' || *end2 == '\t') ++end2;
  if (*end2 != 0) return false;
  if (!isfinite(lat) || !isfinite(lon) || lat < -90.0 || lat > 90.0 || lon < -180.0 || lon > 180.0) return false;
  latitudeOut = lat;
  longitudeOut = lon;
  return true;
}

inline LocationInputKind classifyLocationInput(const char* raw, char zipOut[6], double& latOut, double& lonOut) {
  zipOut[0] = 0;
  latOut = 0.0;
  lonOut = 0.0;
  if (!raw) return LOCATION_INPUT_EMPTY;
  while (*raw == ' ' || *raw == '\t' || *raw == '\r' || *raw == '\n') ++raw;
  if (!*raw) return LOCATION_INPUT_EMPTY;
  if (isUsZipCodeText(raw)) {
    for (int i = 0; i < 5; ++i) zipOut[i] = raw[i];
    zipOut[5] = 0;
    return LOCATION_INPUT_ZIP;
  }
  if (parseLocationCoords(raw, latOut, lonOut)) return LOCATION_INPUT_COORDS;
  return LOCATION_INPUT_INVALID;
}

#ifdef ARDUINO
#include "core.h"
#include "deckos_network.h"
#include <HTTPClient.h>
#include <WiFiClient.h>

// Shared home location state (zero hardcoded personal coordinates!)
bool homeLocationSet = false;
bool homeLocationLoaded = false;
float homeLatitude = 0.0f;
float homeLongitude = 0.0f;
String homeLocationLabel = "";
String pendingHomeZip = "";
bool firstBootSetupDone = false;

static void loadHomeLocation() {
  if (homeLocationLoaded) return;
  homeLocationLoaded = true;
  settingsStore.begin("dg_core", true);
  homeLocationSet = settingsStore.getBool("locSet", false);
  if (homeLocationSet) {
    homeLatitude = settingsStore.getFloat("homeLat", 0.0f);
    homeLongitude = settingsStore.getFloat("homeLon", 0.0f);
    homeLocationLabel = settingsStore.getString("locLabel", "");
  } else {
    homeLatitude = 0.0f;
    homeLongitude = 0.0f;
    homeLocationLabel = "";
  }
  pendingHomeZip = settingsStore.getString("pendZip", "");
  firstBootSetupDone = settingsStore.getBool("setupDone", false);
  settingsStore.end();
}

static void saveHomeLocation(float latitude, float longitude, const String& label = "") {
  homeLocationLoaded = true;
  homeLocationSet = true;
  homeLatitude = latitude;
  homeLongitude = longitude;
  pendingHomeZip = "";
  if (label.length()) {
    homeLocationLabel = label;
  } else {
    char coords[32];
    snprintf(coords, sizeof(coords), "%.2f, %.2f", latitude, longitude);
    homeLocationLabel = coords;
  }
  settingsStore.begin("dg_core", false);
  settingsStore.putBool("locSet", true);
  settingsStore.putFloat("homeLat", homeLatitude);
  settingsStore.putFloat("homeLon", homeLongitude);
  settingsStore.putString("locLabel", homeLocationLabel);
  settingsStore.putString("pendZip", "");
  settingsStore.end();
}

static void savePendingHomeZip(const String& zip) {
  homeLocationLoaded = true;
  pendingHomeZip = zip;
  settingsStore.begin("dg_core", false);
  settingsStore.putString("pendZip", pendingHomeZip);
  settingsStore.end();
}

static void clearHomeLocation() {
  homeLocationLoaded = true;
  homeLocationSet = false;
  homeLatitude = 0.0f;
  homeLongitude = 0.0f;
  homeLocationLabel = "";
  pendingHomeZip = "";
  settingsStore.begin("dg_core", false);
  settingsStore.putBool("locSet", false);
  settingsStore.remove("homeLat");
  settingsStore.remove("homeLon");
  settingsStore.putString("locLabel", "");
  settingsStore.putString("pendZip", "");
  settingsStore.end();
}

static void markFirstBootSetupDone() {
  firstBootSetupDone = true;
  settingsStore.begin("dg_core", false);
  settingsStore.putBool("setupDone", true);
  settingsStore.end();
}

static String homeLocationSummary() {
  loadHomeLocation();
  if (homeLocationSet) {
    if (homeLocationLabel.length()) return homeLocationLabel;
    char coords[24];
    snprintf(coords, sizeof(coords), "%.2f,%.2f", homeLatitude, homeLongitude);
    return String(coords);
  }
  if (pendingHomeZip.length()) return pendingHomeZip + " (pending)";
  return "NOT SET";
}

// Tiny JSON string helper for zippopotam.us reply
static String locationJsonField(const String& json, const char* key) {
  String quoted = String("\"") + key + "\"";
  int pos = json.indexOf(quoted);
  if (pos < 0) return "";
  pos = json.indexOf(':', pos + quoted.length());
  if (pos < 0) return "";
  ++pos;
  while (pos < (int)json.length() && (json[pos] == ' ' || json[pos] == '\n')) ++pos;
  if (pos >= (int)json.length() || json[pos] != '"') return "";
  int end = json.indexOf('"', pos + 1);
  return end > pos ? json.substring(pos + 1, end) : "";
}

static bool resolveZipToCoords(const String& zip, float& latOut, float& lonOut, String& labelOut, String& errorOut) {
  if (WiFi.status() != WL_CONNECTED) { errorOut = "No Wi-Fi"; return false; }
  WiFiClient client;
  HTTPClient http;
  http.setTimeout(8000);
  http.setConnectTimeout(6000);
  http.useHTTP10(true);
  if (!http.begin(client, "http://api.zippopotam.us/us/" + zip)) { errorOut = "Bad address"; return false; }
  http.setUserAgent("DeckOS/1.0");
  int status = http.GET();
  if (status != 200) {
    errorOut = status == 404 ? "Zip code not found" : "Lookup failed";
    http.end();
    return false;
  }
  String body = http.getString();
  http.end();
  String latStr = locationJsonField(body, "latitude");
  String lonStr = locationJsonField(body, "longitude");
  if (!latStr.length() || !lonStr.length()) { errorOut = "Zip code not found"; return false; }
  latOut = latStr.toFloat();
  lonOut = lonStr.toFloat();
  String city = locationJsonField(body, "place name");
  String state = locationJsonField(body, "state abbreviation");
  labelOut = city.length() ? (state.length() ? city + ", " + state : city) : zip;
  return true;
}

// Convert a zip entered while offline once Wi-Fi becomes available.
static bool resolvePendingHomeZipIfReady() {
  loadHomeLocation();
  if (!pendingHomeZip.length() || WiFi.status() != WL_CONNECTED) return false;
  float lat = 0, lon = 0;
  String label, err;
  if (!resolveZipToCoords(pendingHomeZip, lat, lon, label, err)) return false;
  saveHomeLocation(lat, lon, label);
  logf(LEVEL_INFO, "LOC", "found the saved ZIP code");
  return true;
}

// Interactive editor used by First-Boot Setup, Settings > GENERAL > LOCATION, and Weather.
// Returns true if location was updated.
static bool runLocationEditor() {
  loadHomeLocation();
  String input;
  if (homeLocationSet) {
    char buf[36];
    snprintf(buf, sizeof(buf), "%.4f, %.4f", homeLatitude, homeLongitude);
    input = buf;
  } else if (pendingHomeZip.length()) {
    input = pendingHomeZip;
  }
  if (!promptForText("LOCATION", "Zip or lat, lon (blank clears)", input, 40, false)) return false;
  input.trim();
  char zip[6] = "";
  double lat = 0, lon = 0;
  LocationInputKind kind = classifyLocationInput(input.c_str(), zip, lat, lon);
  if (kind == LOCATION_INPUT_EMPTY) {
    clearHomeLocation();
    clearScreen(); drawStatusBar("LOCATION"); drawMessagePanel("CLEARED", "Location removed.", "Set anytime in Settings.", false); presentFrame(); delay(1100);
    return true;
  }
  if (kind == LOCATION_INPUT_COORDS) {
    char label[32];
    snprintf(label, sizeof(label), "%.2f, %.2f", lat, lon);
    saveHomeLocation((float)lat, (float)lon, label);
    clearScreen(); drawStatusBar("LOCATION"); drawMessagePanel("SAVED", label, "Coordinates stored.", false); presentFrame(); delay(1100);
    return true;
  }
  if (kind == LOCATION_INPUT_ZIP) {
    if (WiFi.status() == WL_CONNECTED) {
      clearScreen(); drawStatusBar("LOCATION"); drawMessagePanel("LOOKING UP", String("Converting zip ") + zip, "to coordinates...", false); presentFrame();
      float rLat = 0, rLon = 0;
      String rLabel, err;
      if (resolveZipToCoords(zip, rLat, rLon, rLabel, err)) {
        saveHomeLocation(rLat, rLon, rLabel);
        clearScreen(); drawStatusBar("LOCATION"); drawMessagePanel("SAVED", rLabel, "Coordinates stored.", false); presentFrame(); delay(1200);
        return true;
      }
      clearScreen(); drawStatusBar("LOCATION"); drawMessagePanel("LOOKUP FAILED", err, "Try lat, lon or retry online", true); presentFrame(); delay(1800);
      return false;
    }
    savePendingHomeZip(zip);
    clearScreen(); drawStatusBar("LOCATION"); drawMessagePanel("ZIP SAVED", String(zip) + " saved.", "Converts when online.", false); presentFrame(); delay(1400);
    return true;
  }
  clearScreen(); drawStatusBar("LOCATION"); drawMessagePanel("INVALID INPUT", "Use 5-digit zip (e.g. 10001)", "or lat, lon (e.g. 40.7,-74.0)", true); presentFrame(); delay(1800);
  return false;
}
#endif
