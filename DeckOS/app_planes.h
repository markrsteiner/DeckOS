// =====================================================================
//  PLANES: everything about planes in one app.
//   RADAR    what's flying around you right now, on a radar with you in the middle
//   AIRPORT  planes climbing out of the airport (nearest, or one picked under P), A: arriving instead, with landing times
//   ATC      air traffic control audio from the feeds in /deckos/planes/atc.txt
//  Positions come from adsb.lol (free, open ADS-B data, no key), routes from adsbdb.com, "where am I" from ipwho.is.
//  Where you are: coordinates typed under P (PLACES), else the saved home (zip code) unless the internet says you're more
//  than 50 nm from it (travelling). Distances on screen are statute miles; the maths stays in nautical miles.
//  When the radar is empty it says which plane comes over next: every plane flown on in a straight line for 30 minutes.
//  Every download runs in a task on core 0; the screen keeps going. All memory is per visit, freed on exit.
// =====================================================================
#pragma once
#include "app_briefings.h"
#include "planes_logic.h"
#include "airports_data.h"

static const char* PLANES_FOLDER = "/deckos/planes";
static const char* PLANES_ATC_FILE = "/deckos/planes/atc.txt";
static const int PLANES_MAX_AIRCRAFT = 100;
static const int PLANES_ROUTE_CACHE_SIZE = 48;
static const int PLANES_ROUTES_PER_REFRESH = 3;
static const int PLANES_NEAREST_AIRPORTS = 4;
static const int PLANES_MAX_ATC_FEEDS = 16;
static const uint32_t PLANES_REFRESH_MS = 10000;
static const double PLANES_TRAVEL_THRESHOLD_NM = 50;
static const float planesRadarRangesMiles[] = { 2, 5, 10, 25, 50 };   // statute miles; [ ] zoom
static const int planesRadarRangeCount = sizeof(planesRadarRangesMiles) / sizeof(planesRadarRangesMiles[0]);
static const double PLANES_PREDICTION_MINUTES = 30;

// "4.2 mi" under 10 miles, "34 mi" above
static String planesMilesText(double nauticalMiles) {
  double miles = nauticalToStatuteMiles(nauticalMiles);
  char text[16];
  if (miles < 9.95) snprintf(text, sizeof(text), "%.1f mi", miles); else snprintf(text, sizeof(text), "%.0f mi", miles);
  return text;
}
static String planesMinutesText(double minutes) {
  if (minutes < 1) return "now";
  if (minutes < 60) return String((int)lround(minutes)) + " min";
  return String((int)(minutes / 60)) + " h " + String((int)lround(fmod(minutes, 60))) + " min";
}

// What PLACES saves (NVS "planes"): the radar's middle and the airport to watch.
struct PlanesPlaces {
  bool useSavedCenter = false;
  double latitude = 0, longitude = 0;
  char airportIcao[5] = "";   // empty: the nearest airline airport
};
static void loadPlanesPlaces(PlanesPlaces& places) {
  Preferences store;
  if (!store.begin("dg_planes", true)) return;
  places.useSavedCenter = store.getBool("useCenter", false);
  places.latitude = store.getDouble("lat", 0); places.longitude = store.getDouble("lon", 0);
  String icao = store.getString("airport", "");
  snprintf(places.airportIcao, sizeof(places.airportIcao), "%s", icao.c_str());
  store.end();
  if (places.latitude == 0 && places.longitude == 0) places.useSavedCenter = false;
}
static void savePlanesPlaces(const PlanesPlaces& places) {
  Preferences store;
  if (!store.begin("dg_planes", false)) return;
  store.putBool("useCenter", places.useSavedCenter);
  store.putDouble("lat", places.latitude); store.putDouble("lon", places.longitude);
  store.putString("airport", places.airportIcao);
  store.end();
}
static int airportIndexForIcao(const char* icao) {
  if (!icao || !icao[0]) return -1;
  for (int index = 0; index < airportCount; ++index) if (!strcmp(airportTable[index].icao, icao)) return index;
  return -1;
}
static String airportShortCode(const AirportRecord& airport) { return String(airport.iata[0] ? airport.iata : airport.icao); }

struct FlightRoute {
  char flightNumber[9] = "";
  char originIcao[5] = "", originIata[4] = "", originCity[20] = "";
  char destinationIcao[5] = "", destinationIata[4] = "", destinationCity[20] = "";
  bool found = false;
};

enum PlanesJobKind : uint8_t { PLANES_JOB_LOCATE, PLANES_JOB_REFRESH };

struct PlanesRefreshJob {
  PlanesJobKind jobKind = PLANES_JOB_REFRESH;
  // where to look
  double centerLatitude = 0, centerLongitude = 0, airportLatitude = 0, airportLongitude = 0, queryRadiusNm = 40;
  // PLANES_JOB_LOCATE answer
  bool locationFound = false;
  double foundLatitude = 0, foundLongitude = 0;
  char foundCity[24] = "";
  // PLANES_JOB_REFRESH answer
  std::vector<AircraftRecord> aircraft;
  bool aircraftReady = false;
  int routeCount = 0;
  FlightRoute routes[PLANES_ROUTES_PER_REFRESH];
  std::atomic<bool> cancelled{false}, done{false};
};

// A small reply (ipwho.is, adsbdb) read into a String, up to byteLimit.
static void readSmallPlanesReply(WebFetch& fetch, const std::atomic<bool>& cancelled, String& body, uint32_t byteLimit) {
  uint32_t bytes = 0;
  body.reserve(byteLimit < 1200 ? byteLimit : 1200);
  streamPublicPage(fetch, cancelled, byteLimit, [&](char character) { body += character; return true; }, bytes);
}

// The value after "key": in a small JSON reply, from `from` up to `until` (-1 = the end). Strings without their quotes.
static String planesJsonValue(const String& body, const char* key, int from = 0, int until = -1) {
  String pattern = String("\"") + key + "\"";
  int at = body.indexOf(pattern, from);
  if (at < 0 || (until >= 0 && at > until)) return "";
  at = body.indexOf(':', at + pattern.length());
  if (at < 0) return "";
  ++at;
  while (at < (int)body.length() && body[at] == ' ') ++at;
  if (at < (int)body.length() && body[at] == '"') {
    int end = body.indexOf('"', at + 1);
    return end > at ? body.substring(at + 1, end) : "";
  }
  int end = at;
  while (end < (int)body.length() && body[end] != ',' && body[end] != '}' && body[end] != '\n') ++end;
  String value = body.substring(at, end); value.trim();
  return value;
}

template <size_t Size>
static void copyPlanesText(char (&field)[Size], const String& text) {
  String shown = toScreenText(text);
  snprintf(field, Size, "%s", shown.c_str());
}

static void lookUpPlanesLocation(PlanesRefreshJob& job) {
  WebFetch fetch;
  if (!fetch.openPublicFeed("https://ipwho.is/?fields=success,latitude,longitude,city", job.cancelled)) return;
  String body;
  readSmallPlanesReply(fetch, job.cancelled, body, 1024);
  if (planesJsonValue(body, "success") != "true") return;
  double latitude = planesJsonValue(body, "latitude").toDouble(), longitude = planesJsonValue(body, "longitude").toDouble();
  if (latitude == 0 && longitude == 0) return;
  job.foundLatitude = latitude; job.foundLongitude = longitude;
  copyPlanesText(job.foundCity, planesJsonValue(body, "city"));
  job.locationFound = true;
}

// Keeps the planes that matter most when there are more than PLANES_MAX_AIRCRAFT: the ones nearest to you or the airport.
static void keepPlanesAircraft(PlanesRefreshJob& job, AircraftRecord plane) {
  plane.distanceFromCenterNm = distanceNauticalMiles(job.centerLatitude, job.centerLongitude, plane.latitude, plane.longitude);
  plane.bearingFromCenterDegrees = bearingDegrees(job.centerLatitude, job.centerLongitude, plane.latitude, plane.longitude);
  auto importance = [&](const AircraftRecord& record) {
    double fromAirport = distanceNauticalMiles(job.airportLatitude, job.airportLongitude, record.latitude, record.longitude);
    return record.distanceFromCenterNm < fromAirport ? record.distanceFromCenterNm : fromAirport;
  };
  if ((int)job.aircraft.size() < PLANES_MAX_AIRCRAFT) { job.aircraft.push_back(plane); return; }
  int leastImportant = 0; double leastImportance = -1;
  for (int index = 0; index < (int)job.aircraft.size(); ++index) {
    double value = importance(job.aircraft[index]);
    if (value > leastImportance) { leastImportance = value; leastImportant = index; }
  }
  if (importance(plane) < leastImportance) job.aircraft[leastImportant] = plane;
}

static void readPlanesAircraft(PlanesRefreshJob& job) {
  char url[96];
  snprintf(url, sizeof(url), "https://api.adsb.lol/v2/point/%.4f/%.4f/%d", job.centerLatitude, job.centerLongitude, (int)ceil(job.queryRadiusNm));
  WebFetch fetch;
  fetch.preferHttp11 = true;   // adsb.lol answers HTTP/1.0 with "426 Upgrade Required"
  if (!fetch.openPublicFeed(url, job.cancelled)) return;
  job.aircraft.reserve(32);
  AdsbAircraftStreamReader reader;
  ChunkedBodyDecoder chunks;
  bool chunked = fetch.chunkedReply;
  uint32_t bytes = 0;
  auto readCharacter = [&](char character) { reader.feed(character, [&](const AircraftRecord& plane) { keepPlanesAircraft(job, plane); }); };
  streamPublicPage(fetch, job.cancelled, 256 * 1024, [&](char character) {
    if (!chunked) { readCharacter(character); return true; }
    chunks.feed(character, readCharacter);
    return !chunks.finished();
  }, bytes);
  job.aircraftReady = reader.foundList && !job.cancelled.load();
  logf(LEVEL_INFO, "PLANES", "%d planes in %d nm (%u kept), %lu bytes", reader.aircraftSeen, (int)ceil(job.queryRadiusNm),
       (unsigned)job.aircraft.size(), (unsigned long)bytes);
}

static void readPlanesRoute(PlanesRefreshJob& job, FlightRoute& route) {
  WebFetch fetch;
  if (!fetch.openPublicFeed(String("https://api.adsbdb.com/v0/callsign/") + route.flightNumber, job.cancelled)) return;
  String body;
  readSmallPlanesReply(fetch, job.cancelled, body, 3072);
  int origin = body.indexOf("\"origin\""), destination = body.indexOf("\"destination\"");
  if (origin < 0 || destination < origin) return;   // {"response":"unknown callsign"}
  copyPlanesText(route.originIcao, planesJsonValue(body, "icao_code", origin, destination));
  copyPlanesText(route.originIata, planesJsonValue(body, "iata_code", origin, destination));
  copyPlanesText(route.originCity, planesJsonValue(body, "municipality", origin, destination));
  copyPlanesText(route.destinationIcao, planesJsonValue(body, "icao_code", destination));
  copyPlanesText(route.destinationIata, planesJsonValue(body, "iata_code", destination));
  copyPlanesText(route.destinationCity, planesJsonValue(body, "municipality", destination));
  route.found = route.originIcao[0] && route.destinationIcao[0];
}

void planesRefreshTask(void* context) {
  PlanesRefreshJob& job = *static_cast<PlanesRefreshJob*>(context);
  if (job.jobKind == PLANES_JOB_LOCATE) lookUpPlanesLocation(job);
  else {
    readPlanesAircraft(job);
    for (int index = 0; index < job.routeCount && !job.cancelled.load(); ++index) readPlanesRoute(job, job.routes[index]);
  }
  logf(LEVEL_DEBUG, "PLANES", "job done, stack_free=%u", (unsigned)uxTaskGetStackHighWaterMark(nullptr));
  job.done.store(true, std::memory_order_release);
  vTaskDelete(nullptr);
}

struct AtcFeed { char name[24]; char url[160]; };

// Reads atc.txt; writes a starter file (comments only) the first time, so you know where feeds go.
static void loadAtcFeeds(std::vector<AtcFeed>& feeds) {
  feeds.clear();
  if (!sdCardMounted) return;
  if (!SD.exists(PLANES_ATC_FILE)) {
    SD.mkdir("/deckos"); SD.mkdir(PLANES_FOLDER);
    File starter = SD.open(PLANES_ATC_FILE, FILE_WRITE);
    if (starter) {
      starter.print("# Air traffic control feeds for PLANES > ATC. One per line: Name|link to an MP3 stream\n"
                    "# LiveATC blocks devices like this one, so the dependable source is your own receiver:\n"
                    "# an RTL-SDR stick on a PC or Raspberry Pi running rtl_airband, streaming MP3 to Icecast.\n"
                    "# Example (remove the # to use it):\n"
                    "# KXYZ Tower|http://your-server:8000/tower.mp3\n");
      starter.close();
    }
    return;
  }
  File file = SD.open(PLANES_ATC_FILE, FILE_READ);
  if (!file) return;
  while (file.available() && (int)feeds.size() < PLANES_MAX_ATC_FEEDS) {
    String line = file.readStringUntil('\n');
    AtcFeed feed{};
    if (parseAtcFeedLine(line.c_str(), feed.name, sizeof(feed.name), feed.url, sizeof(feed.url))) feeds.push_back(feed);
  }
  file.close();
}

// ---------------------------------------------------------------- drawing
enum PlanesTab : uint8_t { PLANES_TAB_RADAR = 0, PLANES_TAB_LEAVING, PLANES_TAB_ATC, PLANES_TAB_COUNT };
static const char* planesTabNames[PLANES_TAB_COUNT] = { "RADAR", "AIRPORT", "ATC" };

// An arrow pointing where the plane is heading (or a dot when the heading is unknown or it's on the ground).
static void drawPlaneMarker(int x, int y, int16_t trackDegrees, bool onGround, uint16_t color, int size) {
  if (onGround || trackDegrees == TRACK_UNKNOWN) { screenCanvas.fillCircle(x, y, size > 4 ? 2 : 1, color); return; }
  double heading = trackDegrees * PLANES_DEGREES_TO_RADIANS;
  auto point = [&](double angle, double length, int& pointX, int& pointY) {
    pointX = x + (int)lround(sin(angle) * length); pointY = y - (int)lround(cos(angle) * length);
  };
  int noseX, noseY, leftX, leftY, rightX, rightY, tailX, tailY;
  point(heading, size, noseX, noseY);
  point(heading + 2.5, size * 0.8, leftX, leftY);
  point(heading - 2.5, size * 0.8, rightX, rightY);
  point(heading + 3.14159, size * 0.3, tailX, tailY);
  screenCanvas.fillTriangle(noseX, noseY, leftX, leftY, tailX, tailY, color);
  screenCanvas.fillTriangle(noseX, noseY, rightX, rightY, tailX, tailY, color);
}

// A small up or down triangle for climbing / descending.
static void drawClimbArrow(int x, int centerY, int16_t verticalRate, uint16_t color) {
  if (verticalRate >= 300) screenCanvas.fillTriangle(x, centerY + 3, x + 6, centerY + 3, x + 3, centerY - 3, color);
  else if (verticalRate <= -300) screenCanvas.fillTriangle(x, centerY - 3, x + 6, centerY - 3, x + 3, centerY + 3, color);
}

// The tab strip under the status bar: RADAR  LEAVING  ATC, the current one filled.
static void drawPlanesTabs(int currentTab, const String& rightText, bool spinner) {
  screenCanvas.setFont(FONT_SMALL); screenCanvas.setTextDatum(middle_center);
  int x = 3;
  for (int tab = 0; tab < PLANES_TAB_COUNT; ++tab) {
    int width = screenCanvas.textWidth(planesTabNames[tab]) + 10;
    if (tab == currentTab) screenCanvas.fillRoundRect(x, 18, width, 12, 3, theme.info);
    else screenCanvas.drawRoundRect(x, 18, width, 12, 3, theme.dark);
    screenCanvas.setTextColor(tab == currentTab ? theme.selectText : theme.dim);
    screenCanvas.drawString(planesTabNames[tab], x + width / 2, 24);
    x += width + 3;
  }
  screenCanvas.setTextDatum(middle_right); screenCanvas.setTextColor(theme.accent);
  screenCanvas.drawString(briefLabel(rightText, 236 - x - (spinner ? 12 : 0)), spinner ? 224 : 236, 24);
  if (spinner) drawRefreshSpinner(231, 24);
}

// ---------------------------------------------------------------- PLACES (P): where the radar sits, which airport to watch
// The airport list: type part of a name or a code (JFK, KJFK, kennedy, heathrow). Exact codes first, then nearest to the radar.
// Returns the airportTable index, -1 for "nearest" (automatic), -2 when backed out.
static int runPlanesAirportPicker(double centerLatitude, double centerLongitude, int currentIndex) {
  static const int MAX_MATCHES = 40;
  String query;
  int matches[MAX_MATCHES]; double matchDistances[MAX_MATCHES]; int matchScores[MAX_MATCHES]; int matchCount = 0;
  auto search = [&]() {
    matchCount = 0;
    for (int index = 0; index < airportCount; ++index) {
      int score = airportMatchScore(query.c_str(), airportTable[index].icao, airportTable[index].iata, airportTable[index].name);
      if (!score) continue;
      double distance = distanceNauticalMiles(centerLatitude, centerLongitude, airportTable[index].latitudeE4 / 10000.0, airportTable[index].longitudeE4 / 10000.0);
      // better = higher score, then nearer; keep the best MAX_MATCHES in order
      int position = matchCount;
      while (position > 0 && (matchScores[position - 1] < score || (matchScores[position - 1] == score && matchDistances[position - 1] > distance))) --position;
      if (position >= MAX_MATCHES) continue;
      int last = matchCount < MAX_MATCHES ? matchCount++ : MAX_MATCHES - 1;
      for (int move = last; move > position; --move) { matches[move] = matches[move - 1]; matchDistances[move] = matchDistances[move - 1]; matchScores[move] = matchScores[move - 1]; }
      matches[position] = index; matchDistances[position] = distance; matchScores[position] = score;
    }
  };
  search();
  int selectedRow = 0, topRow = 0;   // row 0 is "nearest (automatic)"
  for (int row = 0; row < matchCount; ++row) if (matches[row] == currentIndex) { selectedRow = row + 1; break; }
  groceryWaitForKeysUp();
  for (;;) {
    M5Cardputer.update(); serviceNetwork();
    KeyPress press = readNavigationKey();
    int rowCount = matchCount + 1;
    if (press.any) {
      bool arrow = press.up || press.down || press.left || press.right;
      if (press.escape) return -2;
      if (press.backspace) {
        if (!query.length()) return -2;
        query.remove(query.length() - 1); search(); selectedRow = matchCount ? 1 : 0; topRow = 0;
      } else if (press.enter) {
        return selectedRow == 0 ? -1 : matches[selectedRow - 1];
      } else if (press.up || press.down) {
        selectedRow = stepListSelection(selectedRow, rowCount, press, true);
      } else if (!arrow && press.typedCharacter >= ' ' && press.typedCharacter < 127 && query.length() < 20 && !press.ctrl && !press.fn) {
        query += press.typedCharacter; search(); selectedRow = matchCount ? 1 : 0; topRow = 0;
      }
    }
    clearScreen(); drawStatusBar("PICK AIRPORT");
    screenCanvas.setFont(FONT_BODY); screenCanvas.setTextDatum(middle_left);
    screenCanvas.drawRoundRect(3, 19, SCREEN_WIDTH - 6, 16, 3, theme.dim);
    screenCanvas.setTextColor(query.length() ? theme.bright : theme.dim);
    String shownQuery = query.length() ? query + ((millis() / 500) % 2 ? "_" : " ") : String("Type a name or code (JFK, LAX, heathrow)");
    screenCanvas.drawString(briefLabel(shownQuery, SCREEN_WIDTH - 14), 8, 27);
    const int rows = 5, rowHeight = 16, firstRowY = 39;
    topRow = min(selectedRow, max(topRow, selectedRow - rows + 1));
    for (int row = 0; row < rows && topRow + row < rowCount; ++row) {
      int item = topRow + row, y = firstRowY + row * rowHeight;
      bool selected = item == selectedRow;
      if (selected) { screenCanvas.fillRect(0, y - 1, SCREEN_WIDTH, rowHeight - 1, theme.dark); screenCanvas.fillRect(0, y - 1, 2, rowHeight - 1, theme.bright); }
      screenCanvas.setTextDatum(top_left);
      if (item == 0) {
        screenCanvas.setFont(FONT_BODY); screenCanvas.setTextColor(selected ? theme.bright : theme.normal);
        screenCanvas.drawString("Nearest airport (automatic)", 6, y);
        continue;
      }
      const AirportRecord& airport = airportTable[matches[item - 1]];
      screenCanvas.setFont(FONT_BODY); screenCanvas.setTextColor(selected ? theme.bright : theme.accent);
      screenCanvas.drawString(airportShortCode(airport), 6, y);
      screenCanvas.setTextColor(selected ? theme.bright : theme.normal);
      screenCanvas.drawString(briefLabel(airport.name, 140), 40, y);
      screenCanvas.setFont(FONT_SMALL); screenCanvas.setTextDatum(top_right); screenCanvas.setTextColor(theme.dim);
      screenCanvas.drawString(planesMilesText(matchDistances[item - 1]), 236, y + 2);
    }
    if (!matchCount && query.length()) {
      screenCanvas.setFont(FONT_SMALL); screenCanvas.setTextDatum(top_left); screenCanvas.setTextColor(theme.info);
      screenCanvas.drawString("No airline airport matches that", 6, firstRowY + rowHeight + 2);
    }
    drawHintBarPages(";. choose  OK pick", "DEL erase or back");
    presentFrame(); waitForNextFrame();
  }
}

// The PLACES screen. Returns true when something changed (already saved).
static bool runPlanesPlaces(PlanesPlaces& places, double centerLatitude, double centerLongitude, const char* autoCenterLabel) {
  bool changed = false;
  int selectedRow = 0;
  const char* toastText = nullptr; uint32_t toastUntilMs = 0;
  groceryWaitForKeysUp();
  for (;;) {
    M5Cardputer.update(); serviceNetwork();
    KeyPress press = readNavigationKey();
    if (press.any && press.back) return changed;
    if (press.any && (press.up || press.down)) selectedRow = stepListSelection(selectedRow, 2, press, true);
    if (press.any && press.enter && selectedRow == 0) {
      String text;
      if (places.useSavedCenter) { char current[40]; snprintf(current, sizeof(current), "%.4f, %.4f", places.latitude, places.longitude); text = current; }
      if (promptForText("RADAR CENTER", "lat, lon (blank: automatic)", text, 40, false)) {
        text.trim();
        double latitude, longitude;
        if (!text.length()) { if (places.useSavedCenter) { places.useSavedCenter = false; changed = true; } toastText = "Automatic: home, or where you are"; }
        else if (parseCoordinates(text.c_str(), latitude, longitude)) {
          places.useSavedCenter = true; places.latitude = latitude; places.longitude = longitude; changed = true; toastText = "Saved";
        } else toastText = "Try like: 37.7749, -122.4194";
        toastUntilMs = millis() + 2500;
        if (changed) savePlanesPlaces(places);
      }
      groceryWaitForKeysUp();
    }
    if (press.any && press.enter && selectedRow == 1) {
      double fromLatitude = places.useSavedCenter ? places.latitude : centerLatitude, fromLongitude = places.useSavedCenter ? places.longitude : centerLongitude;
      int picked = runPlanesAirportPicker(fromLatitude, fromLongitude, airportIndexForIcao(places.airportIcao));
      if (picked != -2) {
        const char* newIcao = picked >= 0 ? airportTable[picked].icao : "";
        if (strcmp(newIcao, places.airportIcao)) { snprintf(places.airportIcao, sizeof(places.airportIcao), "%s", newIcao); changed = true; savePlanesPlaces(places); }
      }
      groceryWaitForKeysUp();
    }

    clearScreen(); drawStatusBar("PLANES PLACES");
    auto drawRow = [&](int row, const char* label, const String& value, const String& note) {
      int y = 22 + row * 36;
      bool selected = row == selectedRow;
      if (selected) { screenCanvas.fillRoundRect(2, y - 2, SCREEN_WIDTH - 4, 33, 4, theme.dark); screenCanvas.fillRect(2, y - 2, 2, 33, theme.bright); }
      screenCanvas.setTextDatum(top_left); screenCanvas.setFont(FONT_SMALL); screenCanvas.setTextColor(theme.accent);
      screenCanvas.drawString(label, 8, y);
      screenCanvas.setFont(FONT_BODY); screenCanvas.setTextColor(selected ? theme.bright : theme.normal);
      screenCanvas.drawString(briefLabel(value, 224), 8, y + 10);
      screenCanvas.setFont(FONT_SMALL); screenCanvas.setTextColor(theme.dim); screenCanvas.setTextDatum(top_right);
      screenCanvas.drawString(briefLabel(note, 120), 234, y);
    };
    char coordinates[40]; snprintf(coordinates, sizeof(coordinates), "%.4f, %.4f", places.latitude, places.longitude);
    drawRow(0, "RADAR CENTER", places.useSavedCenter ? String(coordinates) : String("Automatic: ") + autoCenterLabel,
            places.useSavedCenter ? "typed in" : "OK to type yours");
    int airportIndex = airportIndexForIcao(places.airportIcao);
    drawRow(1, "AIRPORT", airportIndex >= 0 ? airportShortCode(airportTable[airportIndex]) + "  " + airportTable[airportIndex].name : String("Nearest (automatic)"),
            "OK to pick");
    screenCanvas.setFont(FONT_SMALL); screenCanvas.setTextDatum(top_left); screenCanvas.setTextColor(theme.info);
    screenCanvas.drawString("Google Maps: press and hold a spot,", 6, 96);
    screenCanvas.drawString("then tap the numbers to copy them.", 6, 107);
    if (toastText && millis() < toastUntilMs) drawToast(toastText);
    drawHintBarPages(";. choose  OK change", "DEL back");
    presentFrame(); waitForNextFrame();
  }
}

void runPlanesApp() {
  if (!savedWifiName.length()) { clearScreen(); drawStatusBar("PLANES"); drawMessagePanel("NO WI-FI", "PLANES needs Wi-Fi.", "Set it up in SETTINGS first", true); presentFrame(); waitForAnyKey(); return; }
  if (WiFi.status() != WL_CONNECTED && !waitForWifi("PLANES", 12000) && wifiWaitStopped) return;   // without Wi-Fi it still opens, saying so
  loadHomeLocation();
  if (!homeLocationSet && pendingHomeZip.length() && WiFi.status() == WL_CONNECTED) resolvePendingHomeZipIfReady();
  logf(LEVEL_INFO, "PLANES", "opened, %s", memorySnapshot().c_str());

  // where we are and the airport we watch
  PlanesPlaces places;
  loadPlanesPlaces(places);
  double centerLatitude = homeLatitude, centerLongitude = homeLongitude;
  bool locationDecided = homeLocationSet || places.useSavedCenter, travelling = false;
  char placeLabel[24] = "home";
  int nearestAirportIndexes[PLANES_NEAREST_AIRPORTS]; double nearestAirportDistances[PLANES_NEAREST_AIRPORTS];
  int nearestAirportCount = 0, nearestCursor = 0, watchedAirportIndex = 0;
  auto findAirports = [&]() {
    nearestAirportCount = findNearestAirports(airportTable, airportCount, centerLatitude, centerLongitude, nearestAirportIndexes,
                                              nearestAirportDistances, PLANES_NEAREST_AIRPORTS);
    nearestCursor = 0;
    int chosen = airportIndexForIcao(places.airportIcao);
    watchedAirportIndex = chosen >= 0 ? chosen : nearestAirportIndexes[0];
  };
  auto applyPlaces = [&]() {
    if (places.useSavedCenter) {
      centerLatitude = places.latitude; centerLongitude = places.longitude; travelling = false; locationDecided = true;
      snprintf(placeLabel, sizeof(placeLabel), "your spot");
    } else if (!travelling) {
      centerLatitude = homeLatitude; centerLongitude = homeLongitude; snprintf(placeLabel, sizeof(placeLabel), "home");
    }
    findAirports();
  };
  applyPlaces();
  auto airport = [&]() -> const AirportRecord& { return airportTable[watchedAirportIndex]; };
  auto airportCode = [&]() { return airportShortCode(airport()); };
  // the last takeoff and landing seen (for the empty lists: "last one left 6 min ago")
  struct SeenMovement { char flight[10] = ""; int16_t trackDegrees = TRACK_UNKNOWN; uint32_t atMs = 0; };
  SeenMovement lastTakeoff, lastLanding;

  // what we know
  std::vector<AircraftRecord> aircraft;
  std::vector<FlightRoute> routeCache;
  uint32_t aircraftFetchedAtMs = 0, aircraftUpdatedEpoch = 0, lastRefreshStartMs = 0;
  bool lastRefreshFailed = false, everLoaded = false;
  PlanesRefreshJob* job = nullptr;
  bool jobRunning = false;

  // the screen
  int currentTab = PLANES_TAB_RADAR, radarRangeIndex = 2, selectedRow = 0, topRow = 0;
  bool showArriving = false, detailOpen = false, leaving = false;
  String selectedHexCode;
  std::vector<AtcFeed> atcFeeds;
  loadAtcFeeds(atcFeeds);
  int playingFeed = -1;
  bool audioStarted = false, volumeNeedsSaving = false;
  uint32_t lastVolumeChangeMs = 0, lastDrawMs = 0;
  const char* toastText = nullptr; uint32_t toastUntilMs = 0;
  auto showToast = [&](const char* text) { toastText = text; toastUntilMs = millis() + 1800; };

  auto routeFor = [&](const char* flightNumber) -> const FlightRoute* {
    for (const FlightRoute& route : routeCache) if (!strcmp(route.flightNumber, flightNumber)) return &route;
    return nullptr;
  };
  // The plane's position now, moved on from the last download by its own speed and heading.
  auto movedPosition = [&](const AircraftRecord& plane, double& latitude, double& longitude) {
    latitude = plane.latitude; longitude = plane.longitude;
    if (plane.onGround || plane.trackDegrees == TRACK_UNKNOWN || plane.groundSpeedKnots <= 0 || !aircraftFetchedAtMs) return;
    double seconds = (millis() - aircraftFetchedAtMs) / 1000.0;
    if (seconds > 30) seconds = 30;   // don't fly a plane off on its own for long
    double travelledNm = plane.groundSpeedKnots * seconds / 3600.0;
    latitude += travelledNm * cos(plane.trackDegrees * PLANES_DEGREES_TO_RADIANS) / 60.0;
    longitude += travelledNm * sin(plane.trackDegrees * PLANES_DEGREES_TO_RADIANS) / (60.0 * cos(plane.latitude * PLANES_DEGREES_TO_RADIANS));
  };
  // Planes for the current tab, in display order (indexes into aircraft).
  std::vector<uint16_t> view;
  auto buildView = [&]() {
    view.clear();
    double airportLatitude = airport().latitudeE4 / 10000.0, airportLongitude = airport().longitudeE4 / 10000.0;
    for (size_t index = 0; index < aircraft.size(); ++index) {
      if (currentTab == PLANES_TAB_RADAR) {
        if (aircraft[index].distanceFromCenterNm <= statuteToNauticalMiles(planesRadarRangesMiles[radarRangeIndex])) view.push_back(index);
      } else if (currentTab == PLANES_TAB_LEAVING) {
        AirportMovement movement = movementRelativeToAirport(aircraft[index], airportLatitude, airportLongitude);
        if (movement == (showArriving ? MOVEMENT_ARRIVING : MOVEMENT_LEAVING)) view.push_back(index);
      }
    }
    std::sort(view.begin(), view.end(), [&](uint16_t first, uint16_t second) {
      if (currentTab == PLANES_TAB_RADAR) return aircraft[first].distanceFromCenterNm < aircraft[second].distanceFromCenterNm;
      if (showArriving)   // soonest to land first
        return minutesUntilLanding(distanceNauticalMiles(airportLatitude, airportLongitude, aircraft[first].latitude, aircraft[first].longitude), aircraft[first].groundSpeedKnots) <
               minutesUntilLanding(distanceNauticalMiles(airportLatitude, airportLongitude, aircraft[second].latitude, aircraft[second].longitude), aircraft[second].groundSpeedKnots);
      return distanceNauticalMiles(airportLatitude, airportLongitude, aircraft[first].latitude, aircraft[first].longitude) <
             distanceNauticalMiles(airportLatitude, airportLongitude, aircraft[second].latitude, aircraft[second].longitude);
    });
    // keep the same plane selected across refreshes
    selectedRow = min(selectedRow, max(0, (int)view.size() - 1));
    if (selectedHexCode.length())
      for (int row = 0; row < (int)view.size(); ++row) if (selectedHexCode == aircraft[view[row]].hexCode) { selectedRow = row; break; }
  };
  auto selectedPlane = [&]() -> const AircraftRecord* {
    if (currentTab == PLANES_TAB_ATC || view.empty()) return nullptr;
    return &aircraft[view[selectedRow]];
  };
  auto rememberSelection = [&]() { const AircraftRecord* plane = selectedPlane(); selectedHexCode = plane ? plane->hexCode : ""; };

  auto startJob = [&](PlanesJobKind kind) -> bool {
    if (jobRunning || WiFi.status() != WL_CONNECTED) return false;
    if (ESP.getFreeHeap() < 64 * 1024 || heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) < 24 * 1024) return false;   // ATC playing: no room for TLS
    if (!job) job = new (std::nothrow) PlanesRefreshJob();
    else { job->~PlanesRefreshJob(); new (job) PlanesRefreshJob(); }
    if (!job) return false;
    job->jobKind = kind;
    job->centerLatitude = centerLatitude; job->centerLongitude = centerLongitude;
    job->airportLatitude = airport().latitudeE4 / 10000.0; job->airportLongitude = airport().longitudeE4 / 10000.0;
    double airportDistance = distanceNauticalMiles(centerLatitude, centerLongitude, job->airportLatitude, job->airportLongitude);
    // the radar, arrivals up to 60 nm from the airport, and far enough out to see what's coming over next
    double wanted = max(max(statuteToNauticalMiles(planesRadarRangesMiles[radarRangeIndex]) * 2.5, airportDistance + 60), 70.0);
    job->queryRadiusNm = min(wanted, 120.0);
    if (kind == PLANES_JOB_REFRESH) {
      // routes for the selected plane first, then the planes on the LEAVING list
      auto wantRoute = [&](const AircraftRecord& plane) {
        if (job->routeCount >= PLANES_ROUTES_PER_REFRESH || !isPlausibleFlightNumber(plane.flightNumber) || routeFor(plane.flightNumber)) return;
        for (int index = 0; index < job->routeCount; ++index) if (!strcmp(job->routes[index].flightNumber, plane.flightNumber)) return;
        snprintf(job->routes[job->routeCount++].flightNumber, sizeof(job->routes[0].flightNumber), "%s", plane.flightNumber);
      };
      if (const AircraftRecord* plane = selectedPlane()) wantRoute(*plane);
      double airportLatitude = job->airportLatitude, airportLongitude = job->airportLongitude;
      for (const AircraftRecord& plane : aircraft)
        if (movementRelativeToAirport(plane, airportLatitude, airportLongitude) != MOVEMENT_NONE) wantRoute(plane);
    }
    jobRunning = xTaskCreatePinnedToCore(planesRefreshTask, "planes", 10240, job, 2, nullptr, 0) == pdPASS;
    if (kind == PLANES_JOB_REFRESH) lastRefreshStartMs = millis();
    return jobRunning;
  };

  auto stopAtc = [&]() {
    if (playingFeed >= 0) { requestAudio(AUDIO_REQUEST_STOP, nullptr); playingFeed = -1; }
  };
  auto playAtc = [&](int feed) {
    if (!audioStarted) {
      if (!startAudioEngine()) { showToast(audioEngineRunning() ? "Audio is still closing" : "Not enough memory for audio"); return; }
      audioStarted = true;
    }
    playingFeed = feed;
    logf(LEVEL_INFO, "PLANES", "ATC started");
    requestAudio(AUDIO_REQUEST_STREAM, atcFeeds[feed].url);
  };

  for (;;) {
    M5Cardputer.update(); serviceNetwork();
    KeyPress press = readNavigationKey();
    char key = tolower((unsigned char)press.typedCharacter);

    // a finished download
    if (jobRunning && job->done.load(std::memory_order_acquire)) {
      jobRunning = false;
      if (job->jobKind == PLANES_JOB_LOCATE) {
        locationDecided = true;
        if (job->locationFound && !places.useSavedCenter) {
          double fromHome = distanceNauticalMiles(homeLatitude, homeLongitude, job->foundLatitude, job->foundLongitude);
          if (!homeLocationSet || fromHome > PLANES_TRAVEL_THRESHOLD_NM) {
            centerLatitude = job->foundLatitude; centerLongitude = job->foundLongitude; travelling = true;
            snprintf(placeLabel, sizeof(placeLabel), "%s", job->foundCity[0] ? job->foundCity : "here");
            findAirports();
          }
          logf(LEVEL_INFO, "PLANES", "away from home: watching the nearest airport");
        }
      } else {
        if (job->aircraftReady) {
          rememberSelection();
          aircraft = std::move(job->aircraft);
          aircraftFetchedAtMs = millis(); aircraftUpdatedEpoch = epochNowIfKnown();
          lastRefreshFailed = false; everLoaded = true;
          double airportLatitude = airport().latitudeE4 / 10000.0, airportLongitude = airport().longitudeE4 / 10000.0;
          for (const AircraftRecord& each : aircraft) {
            double fromAirport = distanceNauticalMiles(airportLatitude, airportLongitude, each.latitude, each.longitude);
            AirportMovement movement = movementRelativeToAirport(each, airportLatitude, airportLongitude);
            SeenMovement* seen = movement == MOVEMENT_LEAVING && fromAirport < 8 ? &lastTakeoff : movement == MOVEMENT_ARRIVING && fromAirport < 4 ? &lastLanding : nullptr;
            if (!seen) continue;
            snprintf(seen->flight, sizeof(seen->flight), "%s", each.flightNumber[0] ? each.flightNumber : each.registration);
            seen->trackDegrees = each.trackDegrees; seen->atMs = millis();
          }
        } else lastRefreshFailed = true;
        for (int index = 0; index < job->routeCount; ++index) {
          if ((int)routeCache.size() >= PLANES_ROUTE_CACHE_SIZE) routeCache.erase(routeCache.begin());
          routeCache.push_back(job->routes[index]);   // kept even when unknown, so it isn't asked again
        }
        buildView();
      }
    }

    // keys
    if (press.back && !leaving) {
      if (detailOpen) detailOpen = false;
      else { leaving = true; if (jobRunning) job->cancelled = true; }
    }
    if (leaving && !jobRunning) break;
    if (!leaving && !detailOpen && (press.left || press.right)) {
      rememberSelection();
      currentTab = (currentTab + (press.right ? 1 : PLANES_TAB_COUNT - 1)) % PLANES_TAB_COUNT;
      selectedRow = topRow = 0; buildView();
    }
    int rowCount = currentTab == PLANES_TAB_ATC ? (int)atcFeeds.size() : (int)view.size();
    if (!leaving && (press.up || press.down) && rowCount) {
      selectedRow = (selectedRow + (press.down ? 1 : rowCount - 1)) % rowCount;
      rememberSelection();
    }
    if (!leaving && currentTab == PLANES_TAB_RADAR && !detailOpen && (key == '[' || key == ']')) {
      int nextRange = constrain(radarRangeIndex + (key == '[' ? 1 : -1), 0, planesRadarRangeCount - 1);
      if (nextRange != radarRangeIndex) { rememberSelection(); radarRangeIndex = nextRange; buildView(); }
    }
    if (!leaving && currentTab == PLANES_TAB_LEAVING && key == 'a') { showArriving = !showArriving; selectedRow = topRow = 0; selectedHexCode = ""; buildView(); }
    if (!leaving && key == 'n' && nearestAirportCount > 1 && currentTab != PLANES_TAB_ATC) {   // a quick look at the next nearest (not saved)
      nearestCursor = (nearestCursor + 1) % nearestAirportCount; watchedAirportIndex = nearestAirportIndexes[nearestCursor];
      selectedRow = topRow = 0; buildView();
      lastRefreshStartMs = 0;   // the list needs planes around the new airport
      lastTakeoff = SeenMovement(); lastLanding = SeenMovement();
    }
    if (!leaving && key == 'p' && !detailOpen) {
      char autoLabel[24]; snprintf(autoLabel, sizeof(autoLabel), "%s", travelling ? placeLabel : "home");
      if (runPlanesPlaces(places, centerLatitude, centerLongitude, autoLabel)) {
        int previousAirport = watchedAirportIndex;
        if (!places.useSavedCenter) locationDecided = false;   // automatic again: ask the internet where we are
        applyPlaces();
        aircraft.clear(); view.clear(); selectedRow = topRow = 0; selectedHexCode = ""; everLoaded = false;
        if (watchedAirportIndex != previousAirport) { lastTakeoff = SeenMovement(); lastLanding = SeenMovement(); }
        if (jobRunning) job->cancelled = true;
        lastRefreshStartMs = 0;
        logf(LEVEL_INFO, "PLANES", "places: center %s", places.useSavedCenter ? "typed in" : "automatic");
      }
      lastDrawMs = 0;
    }
    if (!leaving && key == 'r') { if (currentTab == PLANES_TAB_ATC) loadAtcFeeds(atcFeeds); else lastRefreshStartMs = 0; showToast("Refreshing"); }
    if (!leaving && press.enter && currentTab != PLANES_TAB_ATC && selectedPlane()) detailOpen = !detailOpen;
    if (!leaving && currentTab == PLANES_TAB_ATC && !atcFeeds.empty() && (press.enter || press.space)) {
      if (playingFeed == selectedRow && (audioIsPlaying() || audioConnecting)) stopAtc();
      else if (press.space && playingFeed >= 0) stopAtc();
      else playAtc(selectedRow);
    }
    if (volumeStepFromKey(press)) {
      speakerVolume = constrain(speakerVolume + 12 * volumeStepFromKey(press), 0, 255);
      volumeNeedsSaving = true; lastVolumeChangeMs = millis();
    }
    if (volumeNeedsSaving && millis() - lastVolumeChangeMs > 2000) { saveSettings(); volumeNeedsSaving = false; }

    // downloads: where we are once, then the planes every 10 s while the screen is on
    if (!leaving && !jobRunning) {
      if (!locationDecided) {
        if (!startJob(PLANES_JOB_LOCATE) && WiFi.status() == WL_CONNECTED) locationDecided = true;
      } else if (!homeLocationSet && !places.useSavedCenter && !travelling) {
        // Location not set and IP lookup didn't resolve yet; prompt on screen instead of querying 0,0
      } else if (!lastRefreshStartMs || (!screenDimmed && !displayTimedOut && millis() - lastRefreshStartMs >= PLANES_REFRESH_MS)) {
        if (!startJob(PLANES_JOB_REFRESH)) { if (!lastRefreshStartMs) lastRefreshFailed = true; lastRefreshStartMs = millis(); }
      }
    }

    bool audioActive = playingFeed >= 0;
    uint32_t frameGapMs = currentTab == PLANES_TAB_RADAR && !detailOpen ? 30 : (jobRunning || audioActive) ? 80 : 400;
    if (!press.any && lastDrawMs && millis() - lastDrawMs < frameGapMs) { waitForNextFrame(); continue; }

    clearScreen(); drawStatusBar("PLANES");
    String updated = clockTextFromEpoch(aircraftUpdatedEpoch);
    const AircraftRecord* plane = selectedPlane();

    if (!homeLocationSet && !places.useSavedCenter && !travelling && !jobRunning && currentTab != PLANES_TAB_ATC) {
      drawPlanesTabs(currentTab, "no location", false);
      drawMessagePanel("LOCATION NOT SET", "Set zip or lat, lon in", "GENERAL, or press P", false);
      drawHintBar("P places  DEL back");
      presentFrame();
      waitForNextFrame();
      lastDrawMs = millis();
      continue;
    }
    if (detailOpen && plane) {
      // ---------------- one plane, big
      double latitude, longitude; movedPosition(*plane, latitude, longitude);
      double fromYouNm = distanceNauticalMiles(centerLatitude, centerLongitude, latitude, longitude);
      double fromYouBearing = bearingDegrees(centerLatitude, centerLongitude, latitude, longitude);
      double airportLatitude = airport().latitudeE4 / 10000.0, airportLongitude = airport().longitudeE4 / 10000.0;
      double fromAirportNm = distanceNauticalMiles(airportLatitude, airportLongitude, latitude, longitude);
      const FlightRoute* route = routeFor(plane->flightNumber);
      screenCanvas.setTextDatum(top_left); screenCanvas.setFont(&fonts::DejaVu18); screenCanvas.setTextColor(theme.bright);
      screenCanvas.drawString(plane->flightNumber[0] ? plane->flightNumber : plane->registration, 6, 20);
      screenCanvas.setTextDatum(top_right); screenCanvas.setFont(FONT_BODY); screenCanvas.setTextColor(theme.accent);
      screenCanvas.drawString(plane->aircraftType[0] ? plane->aircraftType : "?", 234, 23);
      screenCanvas.setTextDatum(top_left);
      String routeLine;
      AirportMovement movement = movementRelativeToAirport(*plane, airportLatitude, airportLongitude);
      bool routeFits = route && route->found && (movement == MOVEMENT_NONE ||
                       (movement == MOVEMENT_LEAVING && !strcmp(route->originIcao, airport().icao)) ||
                       (movement == MOVEMENT_ARRIVING && !strcmp(route->destinationIcao, airport().icao)));
      if (routeFits) routeLine = String(route->originCity[0] ? route->originCity : route->originIata) + " > " + (route->destinationCity[0] ? route->destinationCity : route->destinationIata);
      else if (movement == MOVEMENT_LEAVING) routeLine = String("Just took off from ") + airportCode();
      else if (movement == MOVEMENT_ARRIVING) routeLine = String("Coming in to land at ") + airportCode();
      else if (plane->trackDegrees != TRACK_UNKNOWN) routeLine = String("Heading ") + compassWord(plane->trackDegrees) + " (" + plane->trackDegrees + ")";
      screenCanvas.setTextColor(theme.normal);
      screenCanvas.drawString(briefLabel(routeLine.length() ? routeLine : String("Route unknown"), 228), 6, 42);
      char altitudeText[16]; formatAltitude(*plane, altitudeText, sizeof(altitudeText));
      String altitudeLine = String(altitudeText);
      if (plane->verticalRateFeetPerMinute >= 300) altitudeLine += String("  climbing ") + plane->verticalRateFeetPerMinute + " ft/min";
      else if (plane->verticalRateFeetPerMinute <= -300) altitudeLine += String("  descending ") + (-plane->verticalRateFeetPerMinute) + " ft/min";
      screenCanvas.setTextColor(theme.accent); screenCanvas.drawString(briefLabel(altitudeLine, 228), 6, 59);
      screenCanvas.setFont(FONT_SMALL); screenCanvas.setTextColor(theme.normal);
      String speedLine = plane->groundSpeedKnots >= 0 ? String(plane->groundSpeedKnots) + " knots (" + (int)lround(plane->groundSpeedKnots * 1.15078) + " mph)" : String("Speed unknown");
      if (movement == MOVEMENT_ARRIVING) speedLine += String(", lands in ~") + planesMinutesText(minutesUntilLanding(fromAirportNm, plane->groundSpeedKnots));
      screenCanvas.drawString(briefLabel(speedLine, 228), 6, 77);
      String whereText = planesMilesText(fromYouNm) + " " + compassWord(fromYouBearing) + " of " + (travelling ? "here" : places.useSavedCenter ? "your spot" : "home") +
                         ", " + planesMilesText(fromAirportNm) + " from " + airportCode();
      screenCanvas.drawString(briefLabel(whereText, 228), 6, 91);
      screenCanvas.setTextColor(theme.info);
      String idLine = String(plane->registration[0] ? plane->registration : "no tail number") + "   hex " + plane->hexCode;
      screenCanvas.drawString(briefLabel(idLine, 228), 6, 105);
      if (routeFits) {
        String codes = String(route->originIata[0] ? route->originIata : route->originIcao) + " > " + (route->destinationIata[0] ? route->destinationIata : route->destinationIcao);
        screenCanvas.setTextColor(theme.dim); screenCanvas.drawString(codes + "  (route from adsbdb, may be out of date)", 6, 119);
      }
      drawHintBarPages(";. plane  DEL back", "- = volume");
    } else if (currentTab == PLANES_TAB_RADAR) {
      // ---------------- radar
      const int radarX = 60, radarY = 81, radarRadius = 49;
      float rangeNm = statuteToNauticalMiles(planesRadarRangesMiles[radarRangeIndex]);
      String status = lastRefreshFailed && everLoaded ? String(WiFi.status() == WL_CONNECTED ? "saved " : "offline ") + updated : lastRefreshFailed ? String("no data") : updated;
      drawPlanesTabs(currentTab, status, jobRunning);
      screenCanvas.fillCircle(radarX, radarY, radarRadius, theme.background);
      screenCanvas.drawCircle(radarX, radarY, radarRadius, theme.dim);
      screenCanvas.drawCircle(radarX, radarY, radarRadius / 2, theme.dark);
      screenCanvas.drawFastHLine(radarX - radarRadius, radarY, radarRadius * 2, theme.dark);
      screenCanvas.drawFastVLine(radarX, radarY - radarRadius, radarRadius * 2, theme.dark);
      double sweep = (millis() % 4000) / 4000.0 * 2 * 3.14159;
      screenCanvas.drawLine(radarX, radarY, radarX + (int)(sin(sweep) * radarRadius), radarY - (int)(cos(sweep) * radarRadius), theme.dim);
      screenCanvas.setFont(FONT_SMALL); screenCanvas.setTextDatum(middle_center); screenCanvas.setTextColor(theme.dim);
      screenCanvas.drawString("N", radarX, radarY - radarRadius + 6);
      // the airport
      int offsetX, offsetY;
      double airportLatitude = airport().latitudeE4 / 10000.0, airportLongitude = airport().longitudeE4 / 10000.0;
      if (radarPosition(distanceNauticalMiles(centerLatitude, centerLongitude, airportLatitude, airportLongitude),
                        bearingDegrees(centerLatitude, centerLongitude, airportLatitude, airportLongitude), rangeNm, radarRadius, offsetX, offsetY)) {
        screenCanvas.drawRect(radarX + offsetX - 2, radarY + offsetY - 2, 5, 5, theme.info);
        screenCanvas.setTextColor(theme.info); screenCanvas.setTextDatum(top_center);
        screenCanvas.drawString(airportCode(), radarX + offsetX, radarY + offsetY + 3);
      }
      // you: a little house
      screenCanvas.fillTriangle(radarX - 4, radarY - 1, radarX + 4, radarY - 1, radarX, radarY - 5, theme.good);
      screenCanvas.fillRect(radarX - 3, radarY - 1, 7, 5, theme.good);
      // the planes (selected one last, on top)
      int selectedX = 0, selectedY = 0; bool selectedShown = false;
      for (int row = (int)view.size() - 1; row >= 0; --row) {
        const AircraftRecord& each = aircraft[view[row]];
        double latitude, longitude; movedPosition(each, latitude, longitude);
        if (!radarPosition(distanceNauticalMiles(centerLatitude, centerLongitude, latitude, longitude),
                           bearingDegrees(centerLatitude, centerLongitude, latitude, longitude), rangeNm, radarRadius, offsetX, offsetY)) continue;
        AirportMovement movement = movementRelativeToAirport(each, airportLatitude, airportLongitude);
        uint16_t color = row == selectedRow ? theme.bright : each.onGround ? theme.dim : movement == MOVEMENT_LEAVING ? theme.good :
                         movement == MOVEMENT_ARRIVING ? theme.info : theme.normal;
        if (row == selectedRow) { selectedX = radarX + offsetX; selectedY = radarY + offsetY; selectedShown = true; continue; }
        drawPlaneMarker(radarX + offsetX, radarY + offsetY, each.trackDegrees, each.onGround, color, 4);
      }
      if (selectedShown && plane) {
        screenCanvas.drawCircle(selectedX, selectedY, 7, theme.accent);
        drawPlaneMarker(selectedX, selectedY, plane->trackDegrees, plane->onGround, theme.bright, 5);
      }
      screenCanvas.setTextDatum(bottom_left); screenCanvas.setTextColor(theme.dim);
      screenCanvas.drawString(String((int)planesRadarRangesMiles[radarRangeIndex]) + " mi", 2, 134);
      // the side panel
      const int panelX = 116;
      screenCanvas.drawFastVLine(panelX - 5, 34, 99, theme.dark);
      screenCanvas.setTextDatum(top_left);
      if (!plane) {
        // nothing inside the circle: which plane comes over next (each one flown on in a straight line for 30 minutes)
        screenCanvas.setFont(FONT_BODY); screenCanvas.setTextColor(theme.normal);
        if (!everLoaded) {
          screenCanvas.drawString(jobRunning || !locationDecided ? "Looking..." : "No data", panelX, 40);
          screenCanvas.setFont(FONT_SMALL); screenCanvas.setTextColor(theme.info);
          screenCanvas.drawString(briefLabel(lastRefreshFailed ? String(WiFi.status() == WL_CONNECTED ? "No answer yet" : "No Wi-Fi right now") : String("Near ") + placeLabel, 120), panelX, 58);
          if (lastRefreshFailed) screenCanvas.drawString("R tries again", panelX, 71);
        } else {
          const AircraftRecord* next = nullptr; PassPrediction nextPass;
          const AircraftRecord* closest = nullptr; PassPrediction closestPass; closestPass.closestNm = 1e9;   // the nearest pass in the next 30 min
          for (const AircraftRecord& each : aircraft) {
            if (each.onGround) continue;
            double latitude, longitude; movedPosition(each, latitude, longitude);
            double distance = distanceNauticalMiles(centerLatitude, centerLongitude, latitude, longitude);
            double bearing = bearingDegrees(centerLatitude, centerLongitude, latitude, longitude);
            PassPrediction pass = predictPass(distance, bearing, each.trackDegrees, each.groundSpeedKnots, rangeNm, PLANES_PREDICTION_MINUTES);
            if (pass.minutesToClosest <= PLANES_PREDICTION_MINUTES && pass.closestNm < closestPass.closestNm) { closestPass = pass; closest = &each; }
            if (each.groundSpeedKnots < 60) continue;
            if (pass.willEnter && (!next || pass.minutesToEnter < nextPass.minutesToEnter)) { next = &each; nextPass = pass; }
          }
          if (next) {
            screenCanvas.setFont(FONT_SMALL); screenCanvas.setTextColor(theme.info);
            screenCanvas.drawString("NEXT OVERHEAD", panelX, 35);
            screenCanvas.setFont(FONT_BODY); screenCanvas.setTextColor(theme.bright);
            String name = String(next->flightNumber[0] ? next->flightNumber : next->registration[0] ? next->registration : next->hexCode);
            screenCanvas.drawString(briefLabel(name, 84), panelX, 46);
            screenCanvas.setFont(FONT_SMALL); screenCanvas.setTextColor(theme.info); screenCanvas.setTextDatum(top_right);
            screenCanvas.drawString(next->aircraftType[0] ? next->aircraftType : "", 236, 48);
            screenCanvas.setTextDatum(top_left);
            screenCanvas.setFont(&fonts::DejaVu18); screenCanvas.setTextColor(theme.accent);
            String when = nextPass.minutesToEnter < 1 ? String("now") : String("in ") + planesMinutesText(nextPass.minutesToEnter);
            screenCanvas.drawString(when, panelX, 62);
            screenCanvas.setFont(FONT_SMALL); screenCanvas.setTextColor(theme.normal);
            char altitudeText[16]; formatAltitude(*next, altitudeText, sizeof(altitudeText));
            double comingFrom = fmod(next->trackDegrees + 180.0, 360.0);
            screenCanvas.drawString(briefLabel(String(altitudeText) + ", from the " + compassWord(comingFrom), 120), panelX, 84);
            String passes = nauticalToStatuteMiles(nextPass.closestNm) < 0.6 ? String("right over you")
                          : String("passes ") + planesMilesText(nextPass.closestNm) + " " + compassWord(nextPass.closestBearingDegrees) + " of you";
            screenCanvas.drawString(briefLabel(passes, 120), panelX, 97);
            screenCanvas.setTextColor(theme.dim);
            screenCanvas.drawString(briefLabel("if it holds course", 120), panelX, 112);
          } else {
            // nobody comes inside the circle: the plane that comes nearest, and when
            screenCanvas.setFont(FONT_SMALL); screenCanvas.setTextColor(theme.info);
            screenCanvas.drawString("CLOSEST PASS", panelX, 35);
            if (closest) {
              screenCanvas.setFont(FONT_BODY); screenCanvas.setTextColor(theme.bright);
              String name = String(closest->flightNumber[0] ? closest->flightNumber : closest->registration[0] ? closest->registration : closest->hexCode);
              screenCanvas.drawString(briefLabel(name, 84), panelX, 46);
              screenCanvas.setFont(FONT_SMALL); screenCanvas.setTextColor(theme.info); screenCanvas.setTextDatum(top_right);
              screenCanvas.drawString(closest->aircraftType[0] ? closest->aircraftType : "", 236, 48);
              screenCanvas.setTextDatum(top_left);
              screenCanvas.setFont(&fonts::DejaVu18); screenCanvas.setTextColor(theme.accent);
              screenCanvas.drawString(closestPass.minutesToClosest < 1 ? String("now") : String("in ") + planesMinutesText(closestPass.minutesToClosest), panelX, 62);
              screenCanvas.setFont(FONT_SMALL); screenCanvas.setTextColor(theme.normal);
              char altitudeText[16]; formatAltitude(*closest, altitudeText, sizeof(altitudeText));
              screenCanvas.drawString(briefLabel(String(altitudeText), 120), panelX, 84);
              screenCanvas.drawString(briefLabel(planesMilesText(closestPass.closestNm) + " " + compassWord(closestPass.closestBearingDegrees) + " of you", 120), panelX, 97);
            } else {
              screenCanvas.setFont(FONT_BODY); screenCanvas.setTextColor(theme.normal);
              screenCanvas.drawString("No planes up", panelX, 50);
            }
            screenCanvas.setFont(FONT_SMALL); screenCanvas.setTextColor(theme.dim);
            screenCanvas.drawString("outside your circle", panelX, 112);
          }
        }
      } else {
        double latitude, longitude; movedPosition(*plane, latitude, longitude);
        double fromYouNm = distanceNauticalMiles(centerLatitude, centerLongitude, latitude, longitude);
        double fromYouBearing = bearingDegrees(centerLatitude, centerLongitude, latitude, longitude);
        const FlightRoute* route = routeFor(plane->flightNumber);
        screenCanvas.setFont(FONT_BODY); screenCanvas.setTextColor(theme.bright);
        screenCanvas.drawString(briefLabel(plane->flightNumber[0] ? plane->flightNumber : plane->registration[0] ? plane->registration : plane->hexCode, 120), panelX, 35);
        screenCanvas.setFont(FONT_SMALL); screenCanvas.setTextColor(theme.info);
        String identity = String(plane->aircraftType[0] ? plane->aircraftType : "?") + (plane->registration[0] ? String("  ") + plane->registration : String(""));
        screenCanvas.drawString(briefLabel(identity, 120), panelX, 50);
        char altitudeText[16]; formatAltitude(*plane, altitudeText, sizeof(altitudeText));
        screenCanvas.setFont(FONT_BODY); screenCanvas.setTextColor(theme.accent);
        screenCanvas.drawString(altitudeText, panelX, 62);
        drawClimbArrow(panelX + screenCanvas.textWidth(altitudeText) + 4, 68, plane->verticalRateFeetPerMinute, theme.accent);
        screenCanvas.setFont(FONT_SMALL); screenCanvas.setTextColor(theme.normal);
        String speed = plane->groundSpeedKnots >= 0 ? String(plane->groundSpeedKnots) + " kt" : String("");
        if (plane->trackDegrees != TRACK_UNKNOWN) speed += String(speed.length() ? "  heading " : "heading ") + compassWord(plane->trackDegrees);
        screenCanvas.drawString(briefLabel(speed, 120), panelX, 78);
        screenCanvas.drawString(briefLabel(planesMilesText(fromYouNm) + " " + compassWord(fromYouBearing) + " of " + (travelling ? "here" : "you"), 120), panelX, 91);
        AirportMovement movement = movementRelativeToAirport(*plane, airportLatitude, airportLongitude);
        String routeLine;
        // adsbdb's routes go stale (airlines reuse flight numbers): when one disagrees with what the plane is doing at the
        // airport, what it's doing wins
        bool routeFits = route && route->found && (movement == MOVEMENT_NONE ||
                         (movement == MOVEMENT_LEAVING && !strcmp(route->originIcao, airport().icao)) ||
                         (movement == MOVEMENT_ARRIVING && !strcmp(route->destinationIcao, airport().icao)));
        if (routeFits) routeLine = String(route->originIata[0] ? route->originIata : route->originIcao) + " > " + (route->destinationIata[0] ? route->destinationIata : route->destinationIcao);
        else if (movement == MOVEMENT_LEAVING) routeLine = String("Just left ") + airportCode();
        else if (movement == MOVEMENT_ARRIVING) routeLine = String("Landing at ") + airportCode();
        screenCanvas.setTextColor(movement == MOVEMENT_LEAVING ? theme.good : movement == MOVEMENT_ARRIVING ? theme.info : theme.normal);
        if (routeLine.length()) screenCanvas.drawString(briefLabel(routeLine, 120), panelX, 104);
        screenCanvas.setTextColor(theme.dim);
        screenCanvas.drawString(String(selectedRow + 1) + " of " + view.size() + (view.size() == 1 ? " plane" : " planes"), panelX, 120);
      }
      drawHintBarPages(",/ view  ;. plane  OK details", "[ ] zoom  P places  N next airport");
    } else if (currentTab == PLANES_TAB_LEAVING) {
      // ---------------- leaving / arriving list
      drawPlanesTabs(currentTab, lastRefreshFailed && everLoaded ? String(WiFi.status() == WL_CONNECTED ? "saved " : "offline ") + updated : updated, jobRunning);
      screenCanvas.setFont(FONT_SMALL); screenCanvas.setTextDatum(top_left);
      screenCanvas.fillRoundRect(3, 33, 62, 13, 3, showArriving ? theme.info : theme.good);
      screenCanvas.setTextColor(theme.selectText); screenCanvas.setTextDatum(middle_center);
      screenCanvas.drawString(showArriving ? "ARRIVING" : "LEAVING", 34, 40);
      screenCanvas.setTextDatum(middle_left); screenCanvas.setTextColor(theme.normal);
      char airportLine[48]; snprintf(airportLine, sizeof(airportLine), "%s  %s", airportCode().c_str(), airport().name);
      screenCanvas.drawString(briefLabel(airportLine, 166), 70, 40);
      double airportLatitude = airport().latitudeE4 / 10000.0, airportLongitude = airport().longitudeE4 / 10000.0;
      if (view.empty()) {
        // never just "none": what's next, or when the last one went
        screenCanvas.setTextDatum(top_left);
        auto agoText = [&](const SeenMovement& seen) { return planesMinutesText((millis() - seen.atMs) / 60000.0); };
        if (!everLoaded) {
          screenCanvas.setFont(FONT_BODY); screenCanvas.setTextColor(theme.info);
          screenCanvas.drawString(jobRunning || !locationDecided ? "Looking for planes..." : "No data yet - R retries", 6, 56);
        } else if (showArriving) {
          // the next one in: the nearest plane pointed at the airport and below cruise, beyond the 60 nm window
          const AircraftRecord* next = nullptr; double nextMinutes = 1e9;
          for (const AircraftRecord& each : aircraft) {
            if (each.onGround || each.trackDegrees == TRACK_UNKNOWN || each.groundSpeedKnots < 120 || each.altitudeFeet == ALTITUDE_UNKNOWN || each.altitudeFeet > 30000) continue;
            if (each.verticalRateFeetPerMinute > 300) continue;
            double fromAirport = distanceNauticalMiles(airportLatitude, airportLongitude, each.latitude, each.longitude);
            double toward = fmod(bearingDegrees(airportLatitude, airportLongitude, each.latitude, each.longitude) + 180.0, 360.0);
            if (angleBetweenDirections(each.trackDegrees, toward) > 25) continue;
            double minutes = minutesUntilLanding(fromAirport, each.groundSpeedKnots);
            if (minutes < nextMinutes) { nextMinutes = minutes; next = &each; }
          }
          screenCanvas.setFont(FONT_SMALL); screenCanvas.setTextColor(theme.info);
          screenCanvas.drawString("NEXT ARRIVAL", 6, 52);
          screenCanvas.setFont(FONT_BODY); screenCanvas.setTextColor(theme.bright);
          if (next) {
            char altitudeText[16]; formatAltitude(*next, altitudeText, sizeof(altitudeText));
            String name = String(next->flightNumber[0] ? next->flightNumber : next->registration);
            screenCanvas.drawString(briefLabel(name + "  " + next->aircraftType + "  lands in ~" + planesMinutesText(nextMinutes), 228), 6, 64);
            screenCanvas.setFont(FONT_SMALL); screenCanvas.setTextColor(theme.normal);
            screenCanvas.drawString(briefLabel(String("From the ") + compassWord(bearingDegrees(airportLatitude, airportLongitude, next->latitude, next->longitude)) +
                                               ", " + altitudeText + ", pointed at " + airportCode(), 228), 6, 81);
          } else {
            screenCanvas.drawString(briefLabel(String("No plane heading for ") + airportCode() + " yet", 228), 6, 64);
          }
          screenCanvas.setFont(FONT_SMALL); screenCanvas.setTextColor(theme.dim);
          if (lastLanding.atMs) screenCanvas.drawString(briefLabel(String("Last one in: ") + lastLanding.flight + ", " + agoText(lastLanding) + " ago", 228), 6, 97);
          screenCanvas.drawString("A shows planes leaving", 6, 110);
        } else {
          // departures: no free timetable, so the next to go are the planes moving on the ground at the airport
          String taxiing; int taxiCount = 0;
          for (const AircraftRecord& each : aircraft) {
            if (!each.onGround || each.groundSpeedKnots < 4) continue;
            if (distanceNauticalMiles(airportLatitude, airportLongitude, each.latitude, each.longitude) > 2.5) continue;
            if (taxiCount++ < 2) taxiing += String(taxiing.length() ? ", " : "") + (each.flightNumber[0] ? each.flightNumber : each.registration);
          }
          screenCanvas.setFont(FONT_SMALL); screenCanvas.setTextColor(theme.info);
          screenCanvas.drawString("NEXT TAKEOFF", 6, 52);
          screenCanvas.setFont(FONT_BODY); screenCanvas.setTextColor(theme.bright);
          if (taxiCount) {
            screenCanvas.drawString(briefLabel(String("Taxiing: ") + taxiing, 228), 6, 64);
            screenCanvas.setFont(FONT_SMALL); screenCanvas.setTextColor(theme.normal);
            screenCanvas.drawString(briefLabel(String(taxiCount) + (taxiCount == 1 ? " plane" : " planes") + " moving on the ground at " + airportCode(), 228), 6, 81);
          } else {
            screenCanvas.drawString(briefLabel(String("Nobody rolling at ") + airportCode() + " now", 228), 6, 64);
            screenCanvas.setFont(FONT_SMALL); screenCanvas.setTextColor(theme.normal);
            screenCanvas.drawString("Planes show up here once they start to taxi", 6, 81);
          }
          screenCanvas.setFont(FONT_SMALL); screenCanvas.setTextColor(theme.dim);
          if (lastTakeoff.atMs) {
            String direction = lastTakeoff.trackDegrees != TRACK_UNKNOWN ? String(", ") + compassWord(lastTakeoff.trackDegrees) + "-bound" : String("");
            screenCanvas.drawString(briefLabel(String("Last one out: ") + lastTakeoff.flight + direction + ", " + agoText(lastTakeoff) + " ago", 228), 6, 97);
          }
          screenCanvas.drawString("A shows planes arriving", 6, 110);
        }
      } else {
        const int rows = 5, rowHeight = 17, firstRowY = 50;
        topRow = min(selectedRow, max(topRow, selectedRow - rows + 1));
        for (int row = 0; row < rows && topRow + row < (int)view.size(); ++row) {
          int index = topRow + row, y = firstRowY + row * rowHeight;
          const AircraftRecord& each = aircraft[view[index]];
          bool selected = index == selectedRow;
          if (selected) { screenCanvas.fillRect(0, y - 1, SCREEN_WIDTH, rowHeight - 1, theme.dark); screenCanvas.fillRect(0, y - 1, 2, rowHeight - 1, theme.bright); }
          screenCanvas.setTextDatum(top_left); screenCanvas.setFont(FONT_BODY); screenCanvas.setTextColor(selected ? theme.bright : theme.normal);
          screenCanvas.drawString(briefLabel(each.flightNumber[0] ? each.flightNumber : each.registration, 64), 5, y);
          screenCanvas.setFont(FONT_SMALL); screenCanvas.setTextColor(theme.info);
          screenCanvas.drawString(briefLabel(each.aircraftType, 30), 71, y + 2);
          const FlightRoute* route = routeFor(each.flightNumber);
          String where;
          if (route && route->found && !showArriving && !strcmp(route->originIcao, airport().icao)) where = String("to ") + (route->destinationIata[0] ? route->destinationIata : route->destinationIcao);
          else if (route && route->found && showArriving && !strcmp(route->destinationIcao, airport().icao)) where = String("from ") + (route->originIata[0] ? route->originIata : route->originIcao);
          else if (showArriving) where = String("from ") + compassWord(bearingDegrees(airportLatitude, airportLongitude, each.latitude, each.longitude));
          else if (each.trackDegrees != TRACK_UNKNOWN) where = String("to ") + compassWord(each.trackDegrees);
          screenCanvas.setTextColor(theme.normal); screenCanvas.drawString(briefLabel(where, 50), 107, y + 2);
          char altitudeText[16]; formatAltitude(each, altitudeText, sizeof(altitudeText));
          if (char* feet = strstr(altitudeText, " ft")) *feet = 0;   // the list has no room for "ft"
          screenCanvas.setTextDatum(top_right); screenCanvas.setTextColor(theme.accent);
          screenCanvas.drawString(altitudeText, 194, y + 2);
          if (!showArriving) drawClimbArrow(197, y + 6, each.verticalRateFeetPerMinute, theme.good);   // every arrival is coming down: no room for both
          double fromAirport = distanceNauticalMiles(airportLatitude, airportLongitude, each.latitude, each.longitude);
          String lastColumn = showArriving ? planesMinutesText(minutesUntilLanding(fromAirport, each.groundSpeedKnots)) : String((int)lround(nauticalToStatuteMiles(fromAirport))) + "mi";
          screenCanvas.setTextColor(showArriving ? theme.info : theme.dim); screenCanvas.drawString(lastColumn, 237, y + 2);
        }
      }
      drawHintBarPages(",/ view  ;. plane  OK details", "A arriving  P places  N next airport");
    } else {
      // ---------------- ATC audio
      drawPlanesTabs(currentTab, airportCode(), false);
      if (atcFeeds.empty()) {
        drawMessagePanel("NO ATC FEEDS YET", "Add Name|link lines to", "/deckos/planes/atc.txt", false);
      } else {
        const int rows = playingFeed >= 0 ? 3 : 5, rowHeight = 16, firstRowY = 34;
        topRow = min(selectedRow, max(topRow, selectedRow - rows + 1));
        for (int row = 0; row < rows && topRow + row < (int)atcFeeds.size(); ++row) {
          int index = topRow + row, y = firstRowY + row * rowHeight;
          bool selected = index == selectedRow;
          if (selected) { screenCanvas.fillRect(0, y - 1, SCREEN_WIDTH, rowHeight - 1, theme.dark); screenCanvas.fillRect(0, y - 1, 2, rowHeight - 1, theme.bright); }
          screenCanvas.setTextDatum(top_left); screenCanvas.setFont(FONT_BODY); screenCanvas.setTextColor(selected ? theme.bright : theme.normal);
          screenCanvas.drawString(briefLabel(atcFeeds[index].name, 160), 6, y);
          if (index == playingFeed) {
            const char* state = audioRefusedAac ? "AAC" : audioConnectFailed ? "NO SIGNAL" : audioIsPlaying() ? "LIVE" : "TUNING";
            uint16_t badge = audioConnectFailed || audioRefusedAac ? theme.alert : audioIsPlaying() ? theme.good : theme.accent;
            screenCanvas.setFont(FONT_SMALL); screenCanvas.setTextDatum(middle_center);
            int width = screenCanvas.textWidth(state) + 8;
            screenCanvas.fillRoundRect(234 - width, y + 1, width, 12, 3, badge);
            screenCanvas.setTextColor(theme.selectText); screenCanvas.drawString(state, 234 - width / 2, y + 7);
          }
        }
        if (playingFeed >= 0) drawOscilloscope(4, 84, 232, 48, true);
      }
      drawHintBarPages(",/ view  ;. feed  OK play or stop", "SPC stop  - = volume  R reload list");
    }
    if (toastText && millis() < toastUntilMs) drawToast(toastText);
    presentFrame(); lastDrawMs = millis(); waitForNextFrame();
  }

  // leaving: nothing keeps running
  stopAtc();
  if (audioStarted) stopAudioEngine();
  if (volumeNeedsSaving) saveSettings();
  delete job;
  logf(LEVEL_INFO, "PLANES", "closed, %s", memorySnapshot().c_str());
}
