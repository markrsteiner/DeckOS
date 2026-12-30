// =====================================================================
//  WEATHER: current conditions with an animated scene, the next 12 hours,
//  and 5 days. Free services, no account or key:
//    zip code -> coords: api.zippopotam.us (one-time conversion)
//    forecast:           api.open-meteo.com
//  Uses the shared Location setting (zip or lat/lon) from Settings > GENERAL.
// =====================================================================
#pragma once
#include "core.h"
#include "deckos_network.h"
#include "forecast_layout.h"
#include "location_settings.h"
#include <HTTPClient.h>
#include <atomic>
#include <WiFiClient.h>

struct WeatherReport {
  bool valid = false;
  String zipCode, placeName;                // e.g. "New York, NY" or "40.71, -74.01"
  float latitude = 0, longitude = 0;
  uint32_t fetchedAtMs = 0;                // 0: came from the saved copy, not fetched since this boot
  uint32_t updatedEpoch = 0;                // wall-clock time of that fetch (shown as "10:42p")
  // now
  float temperature = 0, feelsLike = 0, windMph = 0;
  int humidity = 0, conditionCode = 0;
  bool isDaytime = true;
  // next 12 hours
  int hourCount = 0;
  int hourOfDay[12];
  float hourTemperature[12];
  int hourCode[12], hourRainChance[12];
  // 5 days
  int dayCount = 0;
  int dayWeekday[5];
  float dayHigh[5], dayLow[5];
  int dayCode[5], dayRainChance[5];
};

WeatherReport weatherReport;
String weatherLastError = "";

// ---------------------------------------------------------------- tiny JSON helpers
// The replies are small and always shaped the same, so a full JSON library
// isn't needed: find a key, read the value after it.
int findJsonKey(const String& json, const char* key, int from = 0) {
  String quoted = String("\"") + key + "\"";
  int position = json.indexOf(quoted, from);
  if (position < 0) return -1;
  position = json.indexOf(':', position + quoted.length());
  if (position < 0) return -1;
  position++;
  while (position < (int)json.length() && (json[position] == ' ' || json[position] == '\n')) position++;
  return position;
}

String readJsonString(const String& json, const char* key, int from = 0) {
  int position = findJsonKey(json, key, from);
  if (position < 0) return "";
  if (json[position] == '"') {
    int end = json.indexOf('"', position + 1);
    return end > position ? json.substring(position + 1, end) : "";
  }
  int end = position;
  while (end < (int)json.length() && json[end] != ',' && json[end] != '}' && json[end] != ']') end++;
  return json.substring(position, end);
}

float readJsonNumber(const String& json, const char* key, int from = 0) { return readJsonString(json, key, from).toFloat(); }

// Reads up to maxCount entries of an array like [1.5,2,null,...]. Returns the count.
int readJsonNumberArray(const String& json, const char* key, int from, float* values, int maxCount) {
  int position = findJsonKey(json, key, from);
  if (position < 0 || json[position] != '[') return 0;
  int count = 0;
  position++;
  while (count < maxCount && position < (int)json.length() && json[position] != ']') {
    int end = position;
    while (end < (int)json.length() && json[end] != ',' && json[end] != ']') end++;
    String item = json.substring(position, end); item.trim();
    values[count++] = (item == "null") ? 0 : item.toFloat();
    position = (json[end] == ',') ? end + 1 : end;
  }
  return count;
}

// "2026-11-27T16:00" / "2026-11-27" pieces
int readJsonStringArray(const String& json, const char* key, int from, String* values, int maxCount) {
  int position = findJsonKey(json, key, from);
  if (position < 0 || json[position] != '[') return 0;
  int count = 0;
  position++;
  while (count < maxCount) {
    int open = json.indexOf('"', position);
    int close = open >= 0 ? json.indexOf('"', open + 1) : -1;
    int arrayEnd = json.indexOf(']', position);
    if (open < 0 || close < 0 || (arrayEnd >= 0 && open > arrayEnd)) break;
    values[count++] = json.substring(open + 1, close);
    position = close + 1;
  }
  return count;
}

int weekdayFromDate(int year, int month, int day) {   // 0 = Sunday
  static const int monthOffsets[12] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
  if (month < 3) year -= 1;
  return (year + year / 4 - year / 100 + year / 400 + monthOffsets[month - 1] + day) % 7;
}

bool fetchPlainHttp(const String& url, String& body, String& error) {
  WiFiClient client;
  HTTPClient http;
  http.setTimeout(8000);
  http.setConnectTimeout(6000);
  http.useHTTP10(true);
  if (!http.begin(client, url)) { error = "Bad address"; return false; }
  http.setUserAgent("DeckOS-Cardputer/2.0");
  int status = http.GET();
  if (status != 200) {
    logf(LEVEL_ERROR, "WEATHER", "HTTP %d (%s)", status, status < 0 ? HTTPClient::errorToString(status).c_str() : "server reply");
    error = status == 404 ? "Zip code not found" : status < 0 ? "No answer from the weather service" : "Weather service said " + String(status);
    http.end();
    return false;
  }
  body = http.getString();
  http.end();
  return body.length() > 0;
}

// ---------------------------------------------------------------- fetching in the background 
// The fetch runs on core 0 so keys and the screen never wait for the network. Everything it touches is in the
// request; the main loop copies the result in, saves it, and logs. A request outlives the app if it has to: it's
// picked up the next time Weather opens.
struct WeatherRequest {
  bool useCoords = false;
  float reqLatitude = 0, reqLongitude = 0;
  String reqLabel;
  String zipCode, error;
  WeatherReport report;
  float latitude = 0, longitude = 0;
  String placeLabel;
  bool fetched = false;
  uint32_t startedMs = 0;
  std::atomic<bool> done{false};
};
WeatherRequest* weatherRequest = nullptr;
bool weatherSaveAsHomeOnDone = false;
bool weatherLastTryFailed = false;

bool lookUpHomeLocation() {
  return resolvePendingHomeZipIfReady();
}

bool fetchWeatherReport(WeatherRequest& request) {
  String& error = request.error;
  String latStr, lonStr, placeName;
  if (request.useCoords) {
    char b1[16], b2[16];
    snprintf(b1, sizeof(b1), "%.4f", request.reqLatitude);
    snprintf(b2, sizeof(b2), "%.4f", request.reqLongitude);
    latStr = b1; lonStr = b2;
    request.latitude = request.reqLatitude;
    request.longitude = request.reqLongitude;
    placeName = request.reqLabel.length() ? request.reqLabel : (latStr + ", " + lonStr);
  } else {
    String placeJson;
    if (!fetchPlainHttp("http://api.zippopotam.us/us/" + request.zipCode, placeJson, error)) return false;
    latStr = readJsonString(placeJson, "latitude");
    lonStr = readJsonString(placeJson, "longitude");
    if (!latStr.length() || !lonStr.length()) { error = "Zip code not found"; return false; }
    request.latitude = latStr.toFloat(); request.longitude = lonStr.toFloat();
    placeName = readJsonString(placeJson, "place name") + ", " + readJsonString(placeJson, "state abbreviation");
  }
  request.placeLabel = placeName;

  String url = "http://api.open-meteo.com/v1/forecast?latitude=" + latStr + "&longitude=" + lonStr +
               "&current=temperature_2m,apparent_temperature,relative_humidity_2m,weather_code,wind_speed_10m,is_day"
               "&hourly=temperature_2m,weather_code,precipitation_probability"
               "&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max"
               "&temperature_unit=fahrenheit&wind_speed_unit=mph&timezone=auto&forecast_days=5&forecast_hours=12";
  String json;
  if (!fetchPlainHttp(url, json, error)) return false;

  WeatherReport& report = request.report;
  report.zipCode = request.zipCode;
  report.latitude = request.latitude;
  report.longitude = request.longitude;
  report.placeName = placeName;
  int currentAt = json.indexOf("\"current\":"), hourlyAt = json.indexOf("\"hourly\":"), dailyAt = json.indexOf("\"daily\":");
  json.trim();
  if (currentAt < 0 || hourlyAt < 0 || dailyAt < 0 || !json.endsWith("}")) {   // cut off: half of it would show up as zeros
    error = "Odd reply from the weather service";
    return false;
  }
  report.temperature   = readJsonNumber(json, "temperature_2m", currentAt);
  report.feelsLike     = readJsonNumber(json, "apparent_temperature", currentAt);
  report.humidity      = (int)readJsonNumber(json, "relative_humidity_2m", currentAt);
  report.conditionCode = (int)readJsonNumber(json, "weather_code", currentAt);
  report.windMph       = readJsonNumber(json, "wind_speed_10m", currentAt);
  report.isDaytime     = readJsonNumber(json, "is_day", currentAt) > 0.5f;

  float numbers[12];
  {
    String times[12];
    int count = readJsonStringArray(json, "time", hourlyAt, times, 12);
    report.hourCount = count;
    for (int i = 0; i < count; ++i) report.hourOfDay[i] = times[i].length() >= 13 ? times[i].substring(11, 13).toInt() : 0;
    readJsonNumberArray(json, "temperature_2m", hourlyAt, report.hourTemperature, 12);
    int filled = readJsonNumberArray(json, "weather_code", hourlyAt, numbers, 12);
    for (int i = 0; i < 12; ++i) report.hourCode[i] = i < filled ? (int)numbers[i] : 0;
    filled = readJsonNumberArray(json, "precipitation_probability", hourlyAt, numbers, 12);
    for (int i = 0; i < 12; ++i) report.hourRainChance[i] = i < filled ? (int)numbers[i] : 0;
  }
  {
    String dates[5];
    int count = readJsonStringArray(json, "time", dailyAt, dates, 5);
    report.dayCount = count;
    for (int i = 0; i < count; ++i) {
      int year = dates[i].substring(0, 4).toInt(), month = dates[i].substring(5, 7).toInt(), day = dates[i].substring(8, 10).toInt();
      report.dayWeekday[i] = (year > 2000 && month >= 1 && month <= 12) ? weekdayFromDate(year, month, day) : 0;
    }
    readJsonNumberArray(json, "temperature_2m_max", dailyAt, report.dayHigh, 5);
    readJsonNumberArray(json, "temperature_2m_min", dailyAt, report.dayLow, 5);
    int filled = readJsonNumberArray(json, "weather_code", dailyAt, numbers, 5);
    for (int i = 0; i < 5; ++i) report.dayCode[i] = i < filled ? (int)numbers[i] : 0;
    filled = readJsonNumberArray(json, "precipitation_probability_max", dailyAt, numbers, 5);
    for (int i = 0; i < 5; ++i) report.dayRainChance[i] = i < filled ? (int)numbers[i] : 0;
  }
  report.valid = true;
  return true;
}


void weatherFetchTask(void* parameter) {
  WeatherRequest* request = (WeatherRequest*)parameter;
  request->fetched = fetchWeatherReport(*request);
  request->done.store(true, std::memory_order_release);
  vTaskDelete(nullptr);
}

// ---------------------------------------------------------------- the saved copy (NVS, shown the moment Weather opens)
struct WeatherSavedCopy {
  uint16_t version;
  char zipCode[6], placeName[40];
  uint32_t updatedEpoch;
  float temperature, feelsLike, windMph;
  int16_t humidity, conditionCode;
  uint8_t isDaytime, hourCount, dayCount;
  int8_t hourOfDay[12], hourRainChance[12], dayWeekday[5], dayRainChance[5];
  int16_t hourCode[12], dayCode[5];
  float hourTemperature[12], dayHigh[5], dayLow[5];
};
static const uint16_t WEATHER_SAVED_COPY_VERSION = 1;

void saveWeatherCopy(const WeatherReport& report) {
  WeatherSavedCopy copy = {};
  copy.version = WEATHER_SAVED_COPY_VERSION;
  snprintf(copy.zipCode, sizeof(copy.zipCode), "%s", report.zipCode.c_str());
  snprintf(copy.placeName, sizeof(copy.placeName), "%s", report.placeName.c_str());
  copy.updatedEpoch = report.updatedEpoch;
  copy.temperature = report.temperature; copy.feelsLike = report.feelsLike; copy.windMph = report.windMph;
  copy.humidity = report.humidity; copy.conditionCode = report.conditionCode; copy.isDaytime = report.isDaytime;
  copy.hourCount = report.hourCount; copy.dayCount = report.dayCount;
  for (int i = 0; i < 12; ++i) {
    copy.hourOfDay[i] = report.hourOfDay[i]; copy.hourRainChance[i] = report.hourRainChance[i];
    copy.hourCode[i] = report.hourCode[i]; copy.hourTemperature[i] = report.hourTemperature[i];
  }
  for (int i = 0; i < 5; ++i) {
    copy.dayWeekday[i] = report.dayWeekday[i]; copy.dayRainChance[i] = report.dayRainChance[i];
    copy.dayCode[i] = report.dayCode[i]; copy.dayHigh[i] = report.dayHigh[i]; copy.dayLow[i] = report.dayLow[i];
  }
  Preferences store;
  if (store.begin("dg_weath", false)) { store.putBytes("copy", &copy, sizeof(copy)); store.end(); }
}

bool loadWeatherCopy(WeatherReport& report) {
  WeatherSavedCopy copy = {};
  Preferences store;
  if (!store.begin("dg_weath", true)) return false;
  size_t length = store.getBytes("copy", &copy, sizeof(copy));
  store.end();
  if (length != sizeof(copy) || copy.version != WEATHER_SAVED_COPY_VERSION) return false;
  copy.zipCode[sizeof(copy.zipCode) - 1] = 0; copy.placeName[sizeof(copy.placeName) - 1] = 0;
  report = WeatherReport();
  report.zipCode = copy.zipCode; report.placeName = copy.placeName; report.updatedEpoch = copy.updatedEpoch;
  report.temperature = copy.temperature; report.feelsLike = copy.feelsLike; report.windMph = copy.windMph;
  report.humidity = copy.humidity; report.conditionCode = copy.conditionCode; report.isDaytime = copy.isDaytime;
  report.hourCount = min<int>(copy.hourCount, 12); report.dayCount = min<int>(copy.dayCount, 5);
  for (int i = 0; i < 12; ++i) {
    report.hourOfDay[i] = copy.hourOfDay[i]; report.hourRainChance[i] = copy.hourRainChance[i];
    report.hourCode[i] = copy.hourCode[i]; report.hourTemperature[i] = copy.hourTemperature[i];
  }
  for (int i = 0; i < 5; ++i) {
    report.dayWeekday[i] = copy.dayWeekday[i]; report.dayRainChance[i] = copy.dayRainChance[i];
    report.dayCode[i] = copy.dayCode[i]; report.dayHigh[i] = copy.dayHigh[i]; report.dayLow[i] = copy.dayLow[i];
  }
  report.valid = true;
  report.fetchedAtMs = 0;   // shown at once, refreshed in the background
  return true;
}

bool startWeatherFetchCoords(float latitude, float longitude, const String& label, bool saveHome = false) {
  if (weatherRequest) return true;
  if (WiFi.status() != WL_CONNECTED) {
    weatherLastError = savedWifiName.length() ? "No Wi-Fi right now" : "Set up Wi-Fi in SETTINGS first";
    weatherLastTryFailed = true;
    return false;
  }
  WeatherRequest* request = new (std::nothrow) WeatherRequest();
  if (!request) { weatherLastError = "Not enough memory"; weatherLastTryFailed = true; return false; }
  request->useCoords = true;
  request->reqLatitude = latitude;
  request->reqLongitude = longitude;
  request->reqLabel = label;
  request->startedMs = millis();
  weatherSaveAsHomeOnDone = saveHome;
  logf(LEVEL_INFO, "WEATHER", "fetching for a map position");
  if (ESP.getFreeHeap() < 40 * 1024 || xTaskCreatePinnedToCore(weatherFetchTask, "weather", 8192, request, 2, nullptr, 0) != pdPASS) {
    delete request;
    weatherLastError = "Not enough memory"; weatherLastTryFailed = true;
    return false;
  }
  weatherRequest = request;
  return true;
}

bool startWeatherFetch(const String& zipCode, bool saveHome = false) {
  if (weatherRequest) return true;
  if (WiFi.status() != WL_CONNECTED) {
    weatherLastError = savedWifiName.length() ? "No Wi-Fi right now" : "Set up Wi-Fi in SETTINGS first";
    weatherLastTryFailed = true;
    return false;
  }
  WeatherRequest* request = new (std::nothrow) WeatherRequest();
  if (!request) { weatherLastError = "Not enough memory"; weatherLastTryFailed = true; return false; }
  request->useCoords = false;
  request->zipCode = zipCode;
  request->startedMs = millis();
  weatherSaveAsHomeOnDone = saveHome;
  logf(LEVEL_INFO, "WEATHER", "fetching for a ZIP code");
  if (ESP.getFreeHeap() < 40 * 1024 || xTaskCreatePinnedToCore(weatherFetchTask, "weather", 8192, request, 2, nullptr, 0) != pdPASS) {
    delete request;
    weatherLastError = "Not enough memory"; weatherLastTryFailed = true;
    return false;
  }
  weatherRequest = request;
  return true;
}

bool collectWeatherFetch() {
  if (!weatherRequest || !weatherRequest->done.load(std::memory_order_acquire)) return false;
  WeatherRequest* request = weatherRequest;
  weatherRequest = nullptr;
  if (request->fetched) {
    logf(LEVEL_INFO, "WEATHER", "updated in %lu ms", (unsigned long)(millis() - request->startedMs));
    request->report.fetchedAtMs = millis();
    request->report.updatedEpoch = epochNowIfKnown();
    weatherReport = request->report;
    weatherLastError = ""; weatherLastTryFailed = false;
    if (weatherSaveAsHomeOnDone) {
      saveHomeLocation(request->latitude, request->longitude, request->placeLabel);
      weatherSaveAsHomeOnDone = false;
    }
    saveWeatherCopy(weatherReport);
  } else {
    weatherLastError = request->error.length() ? request->error : String("No answer from the weather service");
    weatherLastTryFailed = true;
    weatherSaveAsHomeOnDone = false;
    logf(LEVEL_ERROR, "WEATHER", "failed: %s", weatherLastError.c_str());
  }
  delete request;
  return true;
}

// ---------------------------------------------------------------- conditions
enum WeatherKind { SKY_CLEAR, SKY_PARTLY, SKY_CLOUDY, SKY_FOG, SKY_DRIZZLE, SKY_RAIN, SKY_SNOW, SKY_STORM };

WeatherKind weatherKindForCode(int code) {
  if (code == 0) return SKY_CLEAR;
  if (code <= 2) return SKY_PARTLY;
  if (code == 3) return SKY_CLOUDY;
  if (code == 45 || code == 48) return SKY_FOG;
  if (code >= 51 && code <= 57) return SKY_DRIZZLE;
  if ((code >= 61 && code <= 67) || (code >= 80 && code <= 82)) return SKY_RAIN;
  if ((code >= 71 && code <= 77) || code == 85 || code == 86) return SKY_SNOW;
  if (code >= 95) return SKY_STORM;
  return SKY_CLOUDY;
}

const char* weatherDescription(int code) {
  switch (code) {
    case 0: return "Clear";            case 1: return "Mostly clear";     case 2: return "Partly cloudy";
    case 3: return "Overcast";         case 45: return "Fog";             case 48: return "Freezing fog";
    case 51: return "Light drizzle";   case 53: return "Drizzle";         case 55: return "Heavy drizzle";
    case 56: case 57: return "Freezing drizzle";
    case 61: return "Light rain";      case 63: return "Rain";            case 65: return "Heavy rain";
    case 66: case 67: return "Freezing rain";
    case 71: return "Light snow";      case 73: return "Snow";            case 75: return "Heavy snow";
    case 77: return "Snow grains";
    case 80: return "Light showers";   case 81: return "Showers";         case 82: return "Downpours";
    case 85: return "Snow showers";    case 86: return "Heavy snow showers";
    case 95: return "Thunderstorms";   case 96: case 99: return "Storms + hail";
    default: return "Cloudy";
  }
}

const char* shortWeekdayNames[7] = { "SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT" };

// ---------------------------------------------------------------- drawing pieces
void drawCloudShape(int centerX, int centerY, int size, uint16_t fillColor, uint16_t edgeColor) {
  // three puffs on a flat base
  int r1 = size * 3 / 10, r2 = size * 4 / 10, r3 = size / 4;
  screenCanvas.fillCircle(centerX - size / 4, centerY, r1, edgeColor);
  screenCanvas.fillCircle(centerX + size / 12, centerY - size / 8, r2, edgeColor);
  screenCanvas.fillCircle(centerX + size * 3 / 8, centerY + size / 20, r3, edgeColor);
  screenCanvas.fillRect(centerX - size / 4, centerY, size * 5 / 8, r1 + 1, edgeColor);
  screenCanvas.fillCircle(centerX - size / 4, centerY, r1 - 1, fillColor);
  screenCanvas.fillCircle(centerX + size / 12, centerY - size / 8, r2 - 1, fillColor);
  screenCanvas.fillCircle(centerX + size * 3 / 8, centerY + size / 20, r3 - 1, fillColor);
  screenCanvas.fillRect(centerX - size / 4, centerY, size * 5 / 8, r1, fillColor);
}

void drawSun(int centerX, int centerY, int radius, uint32_t timeMs, bool animate) {
  float spin = animate ? timeMs / 2400.0f : 0;
  bool compact = radius <= 4;
  int inner = radius + (compact ? 1 : 3);
  int outer = radius + (compact ? 3 : 8);
  for (int ray = 0; ray < 8; ++ray) {
    float angle = spin + ray * PI / 4;
    float pulse = animate ? 2 * sin(timeMs / 300.0f + ray) : 0;
    int rOut = outer + (int)pulse;
    drawThickLine(centerX + cos(angle) * inner, centerY + sin(angle) * inner, centerX + cos(angle) * rOut, centerY + sin(angle) * rOut, radius > 10 ? 2 : 1, theme.accent);
  }
  if (!compact && radius >= 8) screenCanvas.drawCircle(centerX, centerY, radius + 2, SLOT_ACCENT_SCAN);
  screenCanvas.fillCircle(centerX, centerY, radius, theme.accent);
}

void drawMoon(int centerX, int centerY, int radius) {
  screenCanvas.fillCircle(centerX, centerY, radius, SLOT_PAPER);
  screenCanvas.fillCircle(centerX + radius / 2, centerY - radius / 3, radius, theme.background);
}

// A little picture for a forecast row/column (no motion).
void drawWeatherIcon(int code, bool daytime, int centerX, int centerY, int size) {
  WeatherKind kind = weatherKindForCode(code);
  if (kind == SKY_CLEAR) { if (daytime) drawSun(centerX, centerY, size / 4, 0, false); else drawMoon(centerX, centerY, size / 3); return; }
  if (kind == SKY_PARTLY) {
    if (daytime) drawSun(centerX + size / 5, centerY - size / 5, size / 6, 0, false); else drawMoon(centerX + size / 5, centerY - size / 5, size / 4);
    drawCloudShape(centerX - size / 10, centerY + size / 10, size * 3 / 4, SLOT_PAPER, theme.dim);
    return;
  }
  if (kind == SKY_FOG) {
    for (int line = 0; line < 3; ++line) screenCanvas.drawFastHLine(centerX - size / 2 + (line % 2) * 3, centerY - size / 4 + line * size / 4, size - 3, theme.dim);
    return;
  }
  drawCloudShape(centerX, centerY - size / 10, size, kind == SKY_STORM ? theme.dim : SLOT_PAPER, theme.dim);
  int baseY = centerY + size / 4;
  if (kind == SKY_RAIN || kind == SKY_DRIZZLE)
    for (int drop = 0; drop < 3; ++drop) screenCanvas.drawLine(centerX - size / 3 + drop * size / 3, baseY, centerX - size / 3 + drop * size / 3 - 2, baseY + size / 5, theme.info);
  if (kind == SKY_SNOW)
    for (int flake = 0; flake < 3; ++flake) screenCanvas.fillCircle(centerX - size / 3 + flake * size / 3, baseY + 2, 1, SLOT_PAPER);
  if (kind == SKY_STORM) {
    int boltX = centerX;
    screenCanvas.fillTriangle(boltX, baseY - 2, boltX - 4, baseY + 5, boltX + 1, baseY + 5, theme.accent);
    screenCanvas.fillTriangle(boltX + 1, baseY + 3, boltX - 2, baseY + 11, boltX + 4, baseY + 3, theme.accent);
  }
}

void drawWeatherRain(int x, int y, int width, int height, int code, uint32_t now) {
  bool fine = code >= 51 && code <= 57;
  bool light = code == 61 || code == 66 || code == 80;
  bool heavy = code == 65 || code == 67 || code == 82 || code >= 95;
  int ground = height - 8;
  int drops = fine ? 12 : light ? 14 : heavy ? 38 : 25;

  screenCanvas.fillRect(x, y + ground + 1, width, height - ground - 1, theme.dark);
  for (int i = 0; i < drops; ++i) {
    uint32_t seed = (i + 1) * 0x9E3779B9u;
    bool foreground = (seed & 3) != 0;
    int speed = (fine ? 30 : light ? 42 : heavy ? 92 : 65) + (seed >> 22) % 25;
    if (!foreground) speed = speed * 2 / 3;
    int length = fine ? 2 : light ? 3 + ((seed >> 17) & 1) : 5 + ((seed >> 17) & 3);
    if (!foreground) length = max(2, length / 2);
    int startY = 24 + (seed >> 13) % 11;
    int travel = ground - startY;
    uint32_t pixels = (now / 1000) * speed + (now % 1000) * speed / 1000;
    int phase = (pixels + (seed >> 3) % 257) % (travel + 14);
    int dropX = 10 + (int)((seed >> 6) % (width - 14)) - min(phase, travel) / (heavy ? 5 : 9);
    if (phase < travel) {
      int head = startY + phase;
      int tail = max(startY, head - length);
      uint16_t color = foreground && phase >= 3 && phase + 2 < travel ? SLOT_BRIGHT_SCAN : theme.dim;
      screenCanvas.drawLine(x + dropX + (heavy && length > 5 ? 2 : 1), y + tail, x + dropX, y + head, color);
    } else if (!fine && foreground && i % (light ? 3 : 2) == 0 && phase - travel < 9) {
      int radius = 1 + (phase - travel) / 2;
      screenCanvas.drawEllipse(x + dropX, y + ground + 2 + i % 3, radius, 1, phase - travel < 4 ? SLOT_BRIGHT_SCAN : theme.dim);
    }
  }

  // Round puffs share a low base. The distant layer moves against the near layer.
  int drift = (int)(now / 230 % 32);
  if (drift > 16) drift = 32 - drift;
  int rearX = x + width * 2 / 3 - drift / 2;
  screenCanvas.fillEllipse(rearX, y + 19, 28, 9, theme.dark);
  screenCanvas.fillCircle(rearX + 7, y + 14, 10, theme.dark);
  int cloudX = x + width / 2 - 9 + drift / 2;
  for (int inset = 0; inset < 2; ++inset) {
    uint16_t color = inset ? theme.dark : theme.dim;
    screenCanvas.fillRoundRect(cloudX - 36 + inset, y + 16 + inset, 72 - 2 * inset, 16 - 2 * inset, 8, color);
    screenCanvas.fillCircle(cloudX - 20, y + 19, 11 - inset, color);
    screenCanvas.fillCircle(cloudX - 5, y + 14, 13 - inset, color);
    screenCanvas.fillCircle(cloudX + 17, y + 18, 12 - inset, color);
  }
  screenCanvas.drawFastHLine(x + 9, y + ground + 1, width - 18, theme.dark);
}

// The animated scene for "now": sky drawn into the box x,y,w,h.
void drawWeatherScene(int boxX, int boxY, int boxWidth, int boxHeight, int code, bool daytime) {
  uint32_t timeMs = millis();
  WeatherKind kind = weatherKindForCode(code);
  screenCanvas.setClipRect(boxX, boxY, boxWidth, boxHeight);
  screenCanvas.fillRect(boxX, boxY, boxWidth, boxHeight, theme.background);

  // night: twinkling stars
  if (!daytime && kind != SKY_FOG) {
    for (int star = 0; star < 14; ++star) {
      int starX = boxX + (star * 37 + 11) % boxWidth, starY = boxY + (star * 23 + 5) % (boxHeight * 2 / 3);
      bool lit = ((timeMs / 350) + star * 7) % 9 != 0;
      if (lit) screenCanvas.drawPixel(starX, starY, star % 3 ? theme.normal : SLOT_PAPER);
    }
  }
  int skyCenterX = boxX + boxWidth / 2, skyCenterY = boxY + boxHeight / 2 - 4;

  if (kind == SKY_CLEAR || kind == SKY_PARTLY) {
    if (daytime) drawSun(kind == SKY_PARTLY ? skyCenterX + 12 : skyCenterX, kind == SKY_PARTLY ? skyCenterY - 10 : skyCenterY, kind == SKY_PARTLY ? 11 : 15, timeMs, true);
    else drawMoon(kind == SKY_PARTLY ? skyCenterX + 12 : skyCenterX, kind == SKY_PARTLY ? skyCenterY - 10 : skyCenterY, 14);
  }
  // clouds drift left to right and wrap around
  bool raining = kind == SKY_RAIN || kind == SKY_DRIZZLE || kind == SKY_STORM;
  int cloudCount = kind == SKY_CLEAR ? 0 : kind == SKY_PARTLY ? 1 : 3;
  if (kind == SKY_FOG || raining) cloudCount = 0;
  for (int cloud = 0; cloud < cloudCount; ++cloud) {
    int speed = 9 + cloud * 5;    // pixels per second
    int span = boxWidth + 60;
    int cloudX = boxX - 30 + (int)((timeMs / 1000.0f * speed + cloud * 70) ) % span;
    int cloudY = boxY + 22 + cloud * 13 - (kind == SKY_PARTLY ? -10 : 0);
    uint16_t fill = (kind == SKY_STORM) ? theme.dark : (cloud == 1 ? theme.normal : SLOT_PAPER);
    drawCloudShape(cloudX, cloudY, 44 - cloud * 6, fill, theme.dim);
  }
  if (raining) drawWeatherRain(boxX, boxY, boxWidth, boxHeight, code, timeMs);
  // snow: flakes drift down and sway
  if (kind == SKY_SNOW) {
    for (int flake = 0; flake < 22; ++flake) {
      int fallSpan = boxHeight - 30;
      float fallen = timeMs / 1000.0f * (12 + flake % 4 * 4) + flake * 9;
      int flakeY = boxY + 32 + (int)fallen % fallSpan;
      int flakeX = boxX + (flake * 41) % boxWidth + (int)(4 * sin(fallen / 6.0f + flake));
      if (flake % 3 == 0) screenCanvas.fillCircle(flakeX, flakeY, 1, SLOT_PAPER); else screenCanvas.drawPixel(flakeX, flakeY, SLOT_PAPER);
    }
  }
  // thunder: every few seconds the sky flashes and a bolt shows
  if (kind == SKY_STORM) {
    uint32_t phase = timeMs % 4200;
    if (phase < 140 || (phase > 240 && phase < 320)) {
      int boltX = boxX + boxWidth / 2 + ((timeMs / 4200) % 3 - 1) * 18, boltTop = boxY + 34;
      screenCanvas.drawRect(boxX, boxY, boxWidth, boxHeight, theme.accent);
      drawThickLine(boltX, boltTop, boltX - 6, boltTop + 14, 2, theme.accent);
      drawThickLine(boltX - 6, boltTop + 14, boltX + 2, boltTop + 14, 2, theme.accent);
      drawThickLine(boltX + 2, boltTop + 14, boltX - 5, boltTop + 32, 2, theme.accent);
    }
  }
  // fog: bands sliding past each other
  if (kind == SKY_FOG) {
    for (int band = 0; band < 6; ++band) {
      int bandY = boxY + 14 + band * 11;
      int shift = (int)(timeMs / 1000.0f * (band % 2 ? 8 : -6)) % 40;
      for (int dash = -1; dash < boxWidth / 40 + 2; ++dash)
        screenCanvas.drawFastHLine(boxX + dash * 40 + shift, bandY, 28, band % 2 ? theme.dim : theme.normal);
    }
  }
  // subtle layered horizon hills along the bottom of the scene
  screenCanvas.fillEllipse(boxX + boxWidth / 4, boxY + boxHeight + 6, boxWidth * 2 / 5, 16, theme.dark);
  screenCanvas.fillEllipse(boxX + boxWidth * 3 / 4, boxY + boxHeight + 8, boxWidth * 2 / 5, 14, theme.dark);
  screenCanvas.drawFastHLine(boxX, boxY + boxHeight - 1, boxWidth, theme.dim);
  screenCanvas.clearClipRect();
}

// ---------------------------------------------------------------- tabs
int8_t weatherSceneOverride = -1;   // Serial preview only. The saved forecast is not edited.

void drawWeatherNowTab() {
  const WeatherReport& report = weatherReport;
  int contentTop = STATUS_BAR_HEIGHT + 13;
  int code = weatherSceneOverride >= 0 ? weatherSceneOverride : report.conditionCode;
  int sceneH = CONTENT_BOTTOM - contentTop - 2;
  drawWeatherScene(3, contentTop + 2, 104, sceneH - 2, code, report.isDaytime);
  screenCanvas.drawRoundRect(2, contentTop + 1, 106, sceneH, 4, theme.dim);

  int rightX = 116;
  screenCanvas.setFont(&fonts::FreeSansBold18pt7b);
  screenCanvas.setTextSize(1);
  screenCanvas.setTextDatum(top_left);
  screenCanvas.setTextColor(theme.bright);
  String temperatureText = String((int)lround(report.temperature));
  screenCanvas.drawString(temperatureText, rightX, contentTop + 3);
  int degreeX = rightX + screenCanvas.textWidth(temperatureText) + 3;
  screenCanvas.drawCircle(degreeX + 3, contentTop + 8, 3, theme.bright);
  screenCanvas.setFont(FONT_BODY);
  screenCanvas.setTextColor(theme.accent);
  screenCanvas.drawString("F", degreeX + 9, contentTop + 5);

  screenCanvas.setTextColor(theme.normal);
  screenCanvas.drawString(fitTextToWidth(weatherDescription(code), SCREEN_WIDTH - rightX - 4), rightX, contentTop + 33);
  screenCanvas.drawFastHLine(rightX, contentTop + 47, SCREEN_WIDTH - rightX - 6, theme.dark);
  screenCanvas.setFont(FONT_SMALL);
  int lineY = contentTop + 50;
  int valueX = rightX + screenCanvas.textWidth("HUMIDITY") + 6;
  auto infoLine = [&](const String& label, const String& value, uint16_t valColor) {
    screenCanvas.setTextColor(theme.info);  screenCanvas.drawString(label, rightX, lineY);
    screenCanvas.setTextColor(valColor);    screenCanvas.drawString(value, valueX, lineY);
    lineY += 10;
  };
  infoLine("FEELS", String((int)lround(report.feelsLike)) + " F", theme.accent);
  if (report.dayCount) infoLine("HI / LO", String((int)lround(report.dayHigh[0])) + " / " + String((int)lround(report.dayLow[0])), theme.normal);
  infoLine("WIND", String((int)lround(report.windMph)) + " mph", theme.normal);
  infoLine("HUMIDITY", String(report.humidity) + "%", theme.normal);
  if (report.dayCount) infoLine("RAIN", String(report.dayRainChance[0]) + "% today", report.dayRainChance[0] >= 40 ? theme.bright : theme.dim);
}

// The next 12 hours as a crisp line graph with non-overlapping compact icons and rounded rain bars.
void drawWeatherHoursTab() {
  const WeatherReport& report = weatherReport;
  int contentTop = STATUS_BAR_HEIGHT + 13;
  int count = min(report.hourCount, 12);
  if (!count) return;
  int columnWidth = SCREEN_WIDTH / count;
  float lowest = 999, highest = -999;
  int minIdx = 0, maxIdx = 0;
  for (int i = 0; i < count; ++i) {
    if (report.hourTemperature[i] < lowest) { lowest = report.hourTemperature[i]; minIdx = i; }
    if (report.hourTemperature[i] > highest) { highest = report.hourTemperature[i]; maxIdx = i; }
  }
  if (highest - lowest < 4) { highest += 2; lowest -= 2; }
  int graphTop = contentTop + 14, graphBottom = contentTop + 48;
  for (int x = 4; x < SCREEN_WIDTH - 4; x += 4) {
    screenCanvas.drawPixel(x, graphTop, theme.dark);
    screenCanvas.drawPixel(x, graphBottom, theme.dark);
  }
  int previousX = -1, previousY = -1;
  for (int i = 0; i < count; ++i) {
    int centerX = i * columnWidth + columnWidth / 2;
    int pointY = graphBottom - (int)((report.hourTemperature[i] - lowest) * (graphBottom - graphTop) / (highest - lowest));
    if (previousX >= 0) drawThickLine(previousX, previousY, centerX, pointY, 2, theme.accent);
    previousX = centerX; previousY = pointY;
  }
  int iconY = graphBottom + 14;
  int rainBaseY = CONTENT_BOTTOM - 12;
  int barMax = max(14, rainBaseY - (iconY + 9));
  screenCanvas.setFont(FONT_SMALL);
  for (int i = 0; i < count; ++i) {
    int centerX = i * columnWidth + columnWidth / 2;
    int pointY = graphBottom - (int)((report.hourTemperature[i] - lowest) * (graphBottom - graphTop) / (highest - lowest));
    bool extreme = (i == maxIdx || i == minIdx);
    screenCanvas.fillCircle(centerX, pointY, extreme ? 3 : 2, i == maxIdx ? theme.accent : i == minIdx ? theme.info : theme.bright);
    if (i == maxIdx || i == minIdx || i == 0 || i % 3 == 0) {
      screenCanvas.setTextDatum(bottom_center);
      screenCanvas.setTextColor(i == maxIdx ? theme.accent : i == minIdx ? theme.info : theme.normal);
      screenCanvas.drawString(String((int)lround(report.hourTemperature[i])), centerX, pointY - 4);
    }
    int hour = report.hourOfDay[i];
    bool daytime = hour >= 7 && hour < 19;
    drawWeatherIcon(report.hourCode[i], daytime, centerX, iconY, 12);
    int barHeight = report.hourRainChance[i] * barMax / 100;
    screenCanvas.drawFastHLine(centerX - 5, rainBaseY, 11, theme.dark);
    if (barHeight > 0) screenCanvas.fillRoundRect(centerX - 4, rainBaseY - barHeight, 9, barHeight, 2, theme.info);
    if (i % 3 == 0) {
      screenCanvas.setTextColor(theme.dim);
      char hourText[6];
      if (use24HourClock) snprintf(hourText, sizeof(hourText), "%02d", hour);
      else snprintf(hourText, sizeof(hourText), "%d%c", hour % 12 == 0 ? 12 : hour % 12, hour < 12 ? 'a' : 'p');
      screenCanvas.setTextDatum(i == 0 ? bottom_left : bottom_center);
      screenCanvas.drawString(i == 0 ? "NOW" : hourText, i == 0 ? 2 : centerX, CONTENT_BOTTOM);
    }
  }
}

// 5 days as vertical range capsules on one shared scale with subtle background tracks.
void drawWeatherDaysTab() {
  const WeatherReport& report = weatherReport;
  int dayCount = constrain(report.dayCount, 0, 5);
  if (!dayCount) {
    drawMessagePanel("NO DAILY FORECAST", "Try refreshing this ZIP", "", false);
    return;
  }
  float coldest = 999, warmest = -999;
  for (int day = 0; day < dayCount; ++day) { coldest = min(coldest, report.dayLow[day]); warmest = max(warmest, report.dayHigh[day]); }
  if (warmest - coldest < 6) { warmest += 3; coldest -= 3; }
  const int nameY = 36, iconY = 50, scaleTop = 65, scaleBottom = CONTENT_BOTTOM - 7;
  for (int day = 0; day < dayCount; ++day) {
    ForecastColumn column = forecastColumn(day, 5, 2, SCREEN_WIDTH - 4);
    int centerX = column.x + column.width / 2;
    if (day) screenCanvas.drawFastVLine(column.x, 32, CONTENT_BOTTOM - 34, theme.dark);
    screenCanvas.setFont(FONT_SMALL);
    screenCanvas.setTextDatum(middle_center);
    screenCanvas.setTextColor(day == 0 ? theme.accent : theme.normal);
    screenCanvas.drawString(day == 0 ? "TODAY" : shortWeekdayNames[report.dayWeekday[day]], centerX, nameY);
    drawWeatherIcon(report.dayCode[day], true, centerX, iconY, 12);
    screenCanvas.fillRoundRect(centerX - 4, scaleTop, 9, scaleBottom - scaleTop + 1, 4, theme.dark);
    auto yFor = [&](float temperature) {
      return scaleBottom - (int)((temperature - coldest) * (scaleBottom - scaleTop) / (warmest - coldest));
    };
    int barTop = yFor(report.dayHigh[day]), barBottom = yFor(report.dayLow[day]);
    if (barBottom - barTop < 6) barBottom = barTop + 6;
    int barH = barBottom - barTop + 1;
    screenCanvas.fillRoundRect(centerX - 4, barTop, 9, barH, 4, day == 0 ? theme.accent : theme.bright);
    if (barH >= 10) screenCanvas.fillRoundRect(centerX - 4, barBottom - 5, 9, 6, 3, day == 0 ? theme.bright : theme.info);
    screenCanvas.setTextColor(theme.normal);
    screenCanvas.setTextDatum(middle_right);
    screenCanvas.drawString(String(lroundf(report.dayHigh[day])), centerX - 7, barTop + 3);
    screenCanvas.setTextColor(theme.info);
    screenCanvas.setTextDatum(middle_left);
    screenCanvas.drawString(String(lroundf(report.dayLow[day])), centerX + 7, barBottom - 3);
  }
}

// ---------------------------------------------------------------- app
void runWeatherApp() {
  loadHomeLocation();
  static int activeTab = 0;
  const char* tabNames[3] = { "NOW", "12 HOURS", "5 DAYS" };
  if (!weatherReport.valid) loadWeatherCopy(weatherReport);
  collectWeatherFetch();
  uint32_t savedMessageUntilMs = 0, errorToastUntilMs = 0, lastAttemptMs = 0;
  bool wasOnline = WiFi.status() == WL_CONNECTED;
  bool viewingHome = true;
  auto refreshHome = [&]() {
    lastAttemptMs = millis();
    if (homeLocationSet) {
      viewingHome = true;
      if (!startWeatherFetchCoords(homeLatitude, homeLongitude, homeLocationLabel, false)) errorToastUntilMs = millis() + 2500;
    } else if (pendingHomeZip.length()) {
      viewingHome = true;
      if (!startWeatherFetch(pendingHomeZip, true)) errorToastUntilMs = millis() + 2500;
    }
  };
  for (;;) {
    M5Cardputer.update();
    serviceNetwork();
    if (collectWeatherFetch() && weatherLastTryFailed) errorToastUntilMs = millis() + 2500;
    bool online = WiFi.status() == WL_CONNECTED;
    bool hasTarget = homeLocationSet || pendingHomeZip.length() || (weatherReport.valid && (weatherReport.latitude != 0 || weatherReport.longitude != 0 || weatherReport.zipCode.length()));
    bool stale = !weatherReport.valid || !weatherReport.fetchedAtMs || millis() - weatherReport.fetchedAtMs > 15UL * 60 * 1000;
    bool mayTryAgain = !lastAttemptMs || millis() - lastAttemptMs > 60000UL || (online && !wasOnline);
    wasOnline = online;
    if (weatherSceneOverride < 0 && hasTarget && stale && !weatherRequest && online && mayTryAgain) {
      if (viewingHome && (homeLocationSet || pendingHomeZip.length())) refreshHome();
      else if (weatherReport.valid && (weatherReport.latitude != 0 || weatherReport.longitude != 0)) {
        lastAttemptMs = millis();
        if (!startWeatherFetchCoords(weatherReport.latitude, weatherReport.longitude, weatherReport.placeName, false)) errorToastUntilMs = millis() + 2500;
      } else if (weatherReport.valid && weatherReport.zipCode.length()) {
        lastAttemptMs = millis();
        if (!startWeatherFetch(weatherReport.zipCode, false)) errorToastUntilMs = millis() + 2500;
      }
    }
    KeyPress press = readNavigationKey();
    if (press.any) {
      if (press.back) { weatherSceneOverride = -1; return; }
      if (press.left)  activeTab = (activeTab + 2) % 3;
      if (press.right || press.tab) activeTab = (activeTab + 1) % 3;
      char key = press.typedCharacter;
      if (key == 'l' || key == 'L' || (!homeLocationSet && !weatherReport.valid && press.enter)) {
        if (runLocationEditor()) { weatherReport.valid = false; lastAttemptMs = 0; viewingHome = true; if (online) refreshHome(); }
      }
      if (key == 'z' || key == 'Z' || isdigit((unsigned char)key)) {
        String loc = isdigit((unsigned char)key) ? String(key) : String("");
        if (promptForText("CHECK PLACE", "Zip code or lat, lon:", loc, 36, false)) {
          loc.trim();
          char zip[6] = ""; double lat = 0, lon = 0;
          LocationInputKind kind = classifyLocationInput(loc.c_str(), zip, lat, lon);
          if (kind == LOCATION_INPUT_ZIP) { viewingHome = false; lastAttemptMs = millis(); if (!startWeatherFetch(zip, false)) errorToastUntilMs = millis() + 2500; }
          else if (kind == LOCATION_INPUT_COORDS) { viewingHome = false; lastAttemptMs = millis(); if (!startWeatherFetchCoords((float)lat, (float)lon, "", false)) errorToastUntilMs = millis() + 2500; }
          else { weatherLastError = "Use 5-digit zip or lat, lon"; errorToastUntilMs = millis() + 2500; }
        }
      }
      if (key == 'h' || key == 'H') refreshHome();
      if ((key == 'r' || key == 'R' || (press.enter && (homeLocationSet || weatherReport.valid)))) {
        if (homeLocationSet || pendingHomeZip.length()) refreshHome();
      }
      if ((key == 's' || key == 'S') && weatherReport.valid && (weatherReport.latitude != 0 || weatherReport.longitude != 0)) {
        saveHomeLocation(weatherReport.latitude, weatherReport.longitude, weatherReport.placeName);
        viewingHome = true;
        savedMessageUntilMs = millis() + 2000;
      }
    }
    clearScreen();
    String title = weatherReport.valid ? weatherReport.placeName : String("WEATHER");
    drawStatusBar(title.c_str());
    drawTabRow(tabNames, 3, activeTab);
    if (weatherSceneOverride >= 0 && !weatherReport.valid) {
      int top = STATUS_BAR_HEIGHT + 14;
      drawWeatherScene(10, top, 106, CONTENT_BOTTOM - top - 2, weatherSceneOverride, true);
      screenCanvas.setFont(FONT_BODY);
      screenCanvas.setTextDatum(top_left);
      screenCanvas.setTextColor(theme.normal);
      screenCanvas.drawString(weatherDescription(weatherSceneOverride), 126, top + 17);
    } else if (!weatherReport.valid) {
      if (!homeLocationSet && !pendingHomeZip.length() && !weatherRequest) {
        drawMessagePanel("LOCATION NOT SET", "Enter a zip code or lat, lon", "Press OK or L to set", false);
      } else if (weatherRequest) {
        drawScreenState(SCREEN_LOADING, weatherRequest->zipCode.length() ? "Weather for " + weatherRequest->zipCode : String("Loading weather"));
      } else if (!online) {
        drawScreenState(SCREEN_OFFLINE, weatherLastError);
      } else {
        drawScreenState(SCREEN_FAILED, weatherLastError.length() ? weatherLastError : String("Weather isn't loaded yet"));
      }
    } else {
      if (activeTab == 0) drawWeatherNowTab(); else if (activeTab == 1) drawWeatherHoursTab(); else drawWeatherDaysTab();
      if (activeTab != 2) drawFreshness(SCREEN_WIDTH - 3, STATUS_BAR_HEIGHT + 14, weatherRequest != nullptr, weatherLastTryFailed, weatherReport.updatedEpoch, activeTab == 0);
      else if (weatherRequest != nullptr) drawRefreshSpinner(SCREEN_WIDTH - 6, STATUS_BAR_HEIGHT + 18);
    }
    if (millis() < savedMessageUntilMs) {
      drawToast("Saved as home location");
    } else if (millis() < errorToastUntilMs && weatherLastError.length() && weatherReport.valid) {
      drawToast(weatherLastError.c_str());
    }
    drawHintBarPages("L location  Z check  R refresh", "S save home  TAB switch  DEL back");
    presentFrame();
    waitForNextFrame();
  }
}
