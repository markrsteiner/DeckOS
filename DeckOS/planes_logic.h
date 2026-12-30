// =====================================================================
//  PLANES app logic (pure C++, no Arduino), so the PC tests can check it:
//  great-circle distance and bearing, a streaming reader for adsb.lol's
//  aircraft list (one character at a time, no whole-reply buffer), which
//  planes are leaving or landing at an airport, the nearest airports, and
//  where a plane sits on the radar.
// =====================================================================
#pragma once
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

static const double PLANES_EARTH_RADIUS_NM = 3440.065;
static const double PLANES_DEGREES_TO_RADIANS = 3.14159265358979323846 / 180.0;
static const int32_t ALTITUDE_UNKNOWN = -100000;
static const int16_t TRACK_UNKNOWN = -1;

// Distance between two points in nautical miles (haversine).
inline double distanceNauticalMiles(double latitudeA, double longitudeA, double latitudeB, double longitudeB) {
  double latA = latitudeA * PLANES_DEGREES_TO_RADIANS, latB = latitudeB * PLANES_DEGREES_TO_RADIANS;
  double latitudeChange = latB - latA, longitudeChange = (longitudeB - longitudeA) * PLANES_DEGREES_TO_RADIANS;
  double haversine = sin(latitudeChange / 2) * sin(latitudeChange / 2) + cos(latA) * cos(latB) * sin(longitudeChange / 2) * sin(longitudeChange / 2);
  return 2 * PLANES_EARTH_RADIUS_NM * atan2(sqrt(haversine), sqrt(1 - haversine));
}

// Initial compass bearing from A to B, 0..360 degrees (0 = north, 90 = east).
inline double bearingDegrees(double latitudeA, double longitudeA, double latitudeB, double longitudeB) {
  double latA = latitudeA * PLANES_DEGREES_TO_RADIANS, latB = latitudeB * PLANES_DEGREES_TO_RADIANS;
  double longitudeChange = (longitudeB - longitudeA) * PLANES_DEGREES_TO_RADIANS;
  double y = sin(longitudeChange) * cos(latB);
  double x = cos(latA) * sin(latB) - sin(latA) * cos(latB) * cos(longitudeChange);
  double bearing = atan2(y, x) / PLANES_DEGREES_TO_RADIANS;
  return bearing < 0 ? bearing + 360 : bearing;
}

// Smallest angle between two compass directions, 0..180.
inline double angleBetweenDirections(double directionA, double directionB) {
  double difference = fmod(fabs(directionA - directionB), 360.0);
  return difference > 180 ? 360 - difference : difference;
}

// "N", "NE", ... for a compass direction.
inline const char* compassWord(double degrees) {
  static const char* const words[8] = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" };
  int sector = (int)floor(fmod(degrees + 22.5 + 360.0, 360.0) / 45.0);
  return words[sector & 7];
}

struct AircraftRecord {
  char hexCode[8] = "";         // ICAO 24-bit address, the stable id between refreshes
  char flightNumber[9] = "";    // callsign as broadcast, spaces trimmed ("XYZ2688")
  char aircraftType[5] = "";    // ICAO type ("B738")
  char registration[10] = "";   // tail number ("N000AB")
  int32_t altitudeFeet = ALTITUDE_UNKNOWN;
  int16_t groundSpeedKnots = -1;
  int16_t trackDegrees = TRACK_UNKNOWN;
  int16_t verticalRateFeetPerMinute = 0;
  double latitude = 0, longitude = 0;
  bool hasPosition = false, onGround = false;
  float distanceFromCenterNm = 0, bearingFromCenterDegrees = 0;   // filled in by the app for the radar
};

// Copies a value into a fixed field, trimming spaces and ending the string.
template <size_t Size>
inline void copyTrimmedField(char (&field)[Size], const char* value) {
  while (*value == ' ') ++value;
  size_t length = strlen(value);
  while (length && value[length - 1] == ' ') --length;
  if (length >= Size) length = Size - 1;
  memcpy(field, value, length);
  field[length] = 0;
}

// Reads adsb.lol's /v2/point reply one character at a time:
//   {"ac":[{"hex":"abcdef","flight":"XYZ2688 ","t":"B738","alt_baro":7050,"gs":237.0,"track":270.2,"baro_rate":1792,
//           "lat":39.88,"lon":-104.87,"mlat":[],...}, ...], "msg":"No error", ...}
// Every object one level inside the "ac" list is a plane; nested lists and objects inside it are skipped. A plane is
// handed to onAircraft when its object closes. Fixed buffers only.
class AdsbAircraftStreamReader {
public:
  template <typename OnAircraft>
  void feed(char character, OnAircraft onAircraft) {
    if (insideString) {
      if (escapeNext) { escapeNext = false; appendToToken(character); return; }
      if (character == '\\') { escapeNext = true; return; }
      if (character == '"') { insideString = false; finishStringToken(); return; }
      appendToToken(character);
      return;
    }
    switch (character) {
      case '"':
        insideString = true; tokenLength = 0; token[0] = 0;
        break;
      case '{': case '[':
        finishScalarToken();
        if (depth < MAX_DEPTH) openedWith[depth] = character;
        ++depth;
        expectingKey = character == '{';   // an object starts with a key, a list with a value
        if (character == '[' && depth == 2 && strcmp(lastKeyAtDepthOne, "ac") == 0) insideAircraftList = foundList = true;
        if (character == '{' && depth == 3 && insideAircraftList) { current = AircraftRecord(); readingAircraft = true; expectingKey = true; }
        break;
      case '}': case ']':
        finishScalarToken();
        if (depth == 3 && readingAircraft && character == '}') {
          readingAircraft = false;
          if (current.hasPosition) onAircraft(current);
          ++aircraftSeen;
        }
        if (depth == 2 && character == ']') insideAircraftList = false;
        if (depth > 0) --depth;
        expectingKey = depth > 0 && depth <= MAX_DEPTH && openedWith[depth - 1] == '{';
        break;
      case ':':
        expectingKey = false; tokenLength = 0; token[0] = 0; scalarStarted = false;
        break;
      case ',':
        finishScalarToken();
        expectingKey = depth > 0 && depth <= MAX_DEPTH && openedWith[depth - 1] == '{';
        break;
      default:
        if (character == ' ' || character == '\n' || character == '\r' || character == '\t') { finishScalarToken(); break; }
        if (!expectingKey) { if (!scalarStarted) { scalarStarted = true; tokenLength = 0; } appendToToken(character); }
        break;
    }
  }
  int aircraftSeen = 0;
  bool foundList = false;   // an answer with a list of planes, even an empty one (not a Wi-Fi sign-in page)

private:
  static const int MAX_DEPTH = 8;
  static const int TOKEN_SIZE = 24;
  char token[TOKEN_SIZE] = "";
  int tokenLength = 0;
  char currentKey[16] = "";
  char lastKeyAtDepthOne[8] = "";
  char openedWith[MAX_DEPTH] = {};
  int depth = 0;
  bool insideString = false, escapeNext = false, expectingKey = false, scalarStarted = false;
  bool insideAircraftList = false, readingAircraft = false;
  AircraftRecord current;

  void appendToToken(char character) {
    if (tokenLength < TOKEN_SIZE - 1) { token[tokenLength++] = character; token[tokenLength] = 0; }
  }
  void finishStringToken() {
    if (expectingKey) {   // only keys of the reply itself and of a plane count; nested objects ("lastPosition") don't
      if (depth == 3) copyTrimmedField(currentKey, token);
      if (depth == 1) copyTrimmedField(lastKeyAtDepthOne, token);
      return;
    }
    applyValue(true);
  }
  void finishScalarToken() {
    if (!scalarStarted) return;
    scalarStarted = false;
    applyValue(false);
    tokenLength = 0; token[0] = 0;
  }
  void applyValue(bool wasString) {
    if (!readingAircraft || depth != 3) return;
    if (!strcmp(currentKey, "hex")) copyTrimmedField(current.hexCode, token);
    else if (!strcmp(currentKey, "flight")) copyTrimmedField(current.flightNumber, token);
    else if (!strcmp(currentKey, "t")) copyTrimmedField(current.aircraftType, token);
    else if (!strcmp(currentKey, "r")) copyTrimmedField(current.registration, token);
    else if (!strcmp(currentKey, "alt_baro")) {
      if (wasString && !strcmp(token, "ground")) { current.onGround = true; current.altitudeFeet = 0; }
      else if (!wasString) current.altitudeFeet = (int32_t)atol(token);
    }
    else if (!strcmp(currentKey, "gs") && !wasString) current.groundSpeedKnots = (int16_t)atof(token);
    else if (!strcmp(currentKey, "track") && !wasString) current.trackDegrees = (int16_t)fmod(atof(token) + 360.0, 360.0);
    else if (!strcmp(currentKey, "baro_rate") && !wasString) current.verticalRateFeetPerMinute = (int16_t)atoi(token);
    else if (!strcmp(currentKey, "geom_rate") && !wasString && current.verticalRateFeetPerMinute == 0) current.verticalRateFeetPerMinute = (int16_t)atoi(token);
    else if (!strcmp(currentKey, "lat") && !wasString) { current.latitude = atof(token); markPosition(); }
    else if (!strcmp(currentKey, "lon") && !wasString) { current.longitude = atof(token); markPosition(); }
  }
  void markPosition() { current.hasPosition = current.latitude != 0 && current.longitude != 0; }
};

// What a plane is doing relative to an airport.
enum AirportMovement : uint8_t { MOVEMENT_NONE = 0, MOVEMENT_LEAVING, MOVEMENT_ARRIVING };

// Leaving: in the air within 40 nm of the airport, below 18,000 ft, heading away from it (track within 60 degrees of
// the airport-to-plane bearing), and either climbing (300+ ft/min) or still low and close (under 6,000 ft, 12 nm).
// Arriving (generous descent window; the old rule needed a 300 ft/min descent inside 40 nm, and airliners
// fly level at 10,000 ft for stretches of the approach): within 60 nm, below 18,000 ft, not climbing, pointed at the airport
// (within 60 degrees of the plane-to-airport bearing, 75 inside 15 nm where approaches curve), and either descending or low
// for its distance (under 3,000 ft + 450 ft per nm: level at 9,900 ft 26 nm out is on its way in; 17,000 ft 20 nm out passes over).
// Beyond 6 nm both need 120+ knots, so the little Cessnas flying around aren't counted as airline traffic.
inline AirportMovement movementRelativeToAirport(const AircraftRecord& plane, double airportLatitude, double airportLongitude) {
  if (!plane.hasPosition || plane.onGround || plane.altitudeFeet == ALTITUDE_UNKNOWN || plane.trackDegrees == TRACK_UNKNOWN) return MOVEMENT_NONE;
  double distance = distanceNauticalMiles(airportLatitude, airportLongitude, plane.latitude, plane.longitude);
  if (distance > 60 || distance < 0.3) return MOVEMENT_NONE;
  if (distance > 6 && plane.groundSpeedKnots >= 0 && plane.groundSpeedKnots < 120) return MOVEMENT_NONE;
  double awayFromAirport = bearingDegrees(airportLatitude, airportLongitude, plane.latitude, plane.longitude);
  double towardAirport = fmod(awayFromAirport + 180.0, 360.0);
  bool lowAndClose = plane.altitudeFeet < 6000 && distance < 12;
  if (distance <= 40 && plane.altitudeFeet < 18000 && angleBetweenDirections(plane.trackDegrees, awayFromAirport) <= 60 &&
      (plane.verticalRateFeetPerMinute >= 300 || (lowAndClose && plane.verticalRateFeetPerMinute > -300)))
    return MOVEMENT_LEAVING;
  double pointedLimit = distance < 15 ? 75 : 60;
  bool lowForDistance = plane.altitudeFeet < 3000 + 450 * distance;
  if (plane.altitudeFeet < 18000 && plane.verticalRateFeetPerMinute < 300 && angleBetweenDirections(plane.trackDegrees, towardAirport) <= pointedLimit &&
      (plane.verticalRateFeetPerMinute <= -300 || lowForDistance))
    return MOVEMENT_ARRIVING;
  return MOVEMENT_NONE;
}

// Rough minutes until an arriving plane lands: the straight distance at its ground speed, plus 3 minutes for the turns
// and slowing down on the approach.
inline double minutesUntilLanding(double distanceNm, int groundSpeedKnots) {
  if (groundSpeedKnots < 60) groundSpeedKnots = 140;
  return distanceNm / groundSpeedKnots * 60.0 + 3.0;
}

static const double STATUTE_MILES_PER_NAUTICAL_MILE = 1.15078;
inline double nauticalToStatuteMiles(double nauticalMiles) { return nauticalMiles * STATUTE_MILES_PER_NAUTICAL_MILE; }
inline double statuteToNauticalMiles(double statuteMiles) { return statuteMiles / STATUTE_MILES_PER_NAUTICAL_MILE; }

// Will this plane fly over the radar circle? A straight line at its current heading and speed (planes turn, so it's a guess).
struct PassPrediction {
  bool insideNow = false;       // already inside the circle
  bool willEnter = false;       // reaches the circle within the horizon
  double minutesToEnter = 0;    // when it crosses into the circle
  double closestNm = 0;         // the nearest it comes to the middle (you)
  double closestBearingDegrees = 0;   // which side of you that nearest point is
  double minutesToClosest = 0;
};
inline PassPrediction predictPass(double distanceNm, double bearingFromCenterDegrees, int trackDegrees, int groundSpeedKnots,
                                  double radiusNm, double horizonMinutes) {
  PassPrediction prediction;
  double bearing = bearingFromCenterDegrees * PLANES_DEGREES_TO_RADIANS;
  double eastNm = distanceNm * sin(bearing), northNm = distanceNm * cos(bearing);
  prediction.insideNow = distanceNm <= radiusNm;
  if (trackDegrees == TRACK_UNKNOWN || groundSpeedKnots <= 0) {
    prediction.closestNm = distanceNm; prediction.closestBearingDegrees = bearingFromCenterDegrees;
    return prediction;
  }
  double track = trackDegrees * PLANES_DEGREES_TO_RADIANS;
  double speedNmPerMinute = groundSpeedKnots / 60.0;
  double eastSpeed = speedNmPerMinute * sin(track), northSpeed = speedNmPerMinute * cos(track);
  double speedSquared = eastSpeed * eastSpeed + northSpeed * northSpeed;
  double closestMinutes = -(eastNm * eastSpeed + northNm * northSpeed) / speedSquared;
  if (closestMinutes < 0) closestMinutes = 0;   // already moving away: the nearest point is now
  double closestEast = eastNm + eastSpeed * closestMinutes, closestNorth = northNm + northSpeed * closestMinutes;
  prediction.minutesToClosest = closestMinutes;
  prediction.closestNm = sqrt(closestEast * closestEast + closestNorth * closestNorth);
  double closestBearing = atan2(closestEast, closestNorth) / PLANES_DEGREES_TO_RADIANS;
  prediction.closestBearingDegrees = closestBearing < 0 ? closestBearing + 360 : closestBearing;
  if (prediction.insideNow || prediction.closestNm > radiusNm) return prediction;
  // first time |position + velocity * t| = radius
  double b = 2 * (eastNm * eastSpeed + northNm * northSpeed);
  double c = eastNm * eastNm + northNm * northNm - radiusNm * radiusNm;
  double discriminant = b * b - 4 * speedSquared * c;
  if (discriminant < 0) return prediction;
  double enterMinutes = (-b - sqrt(discriminant)) / (2 * speedSquared);
  if (enterMinutes < 0 || enterMinutes > horizonMinutes) return prediction;
  prediction.willEnter = true;
  prediction.minutesToEnter = enterMinutes;
  return prediction;
}

// "37.7749, -122.4194" or "37.7749 -122.4194" (a comma or spaces between). False unless both are numbers in range.
inline bool parseCoordinates(const char* text, double& latitude, double& longitude) {
  if (!text) return false;
  char* end = nullptr;
  double first = strtod(text, &end);
  if (end == text) return false;
  const char* cursor = end;
  while (*cursor == ' ' || *cursor == ',' || *cursor == '\t') ++cursor;
  if (cursor == end) return false;
  char* secondEnd = nullptr;
  double second = strtod(cursor, &secondEnd);
  if (secondEnd == cursor) return false;
  while (*secondEnd == ' ') ++secondEnd;
  if (*secondEnd) return false;
  if (first < -90 || first > 90 || second < -180 || second > 180) return false;
  if (first == 0 && second == 0) return false;
  latitude = first; longitude = second;
  return true;
}

// Does `query` (any case) appear in the code or the name? An exact code match ranks first (2), any other match 1, none 0.
inline int airportMatchScore(const char* query, const char* icao, const char* iata, const char* name) {
  if (!query || !query[0]) return 1;
  auto lower = [](char character) { return (character >= 'A' && character <= 'Z') ? (char)(character - 'A' + 'a') : character; };
  auto equalsIgnoringCase = [&](const char* first, const char* second) {
    for (; *first && *second; ++first, ++second) if (lower(*first) != lower(*second)) return false;
    return *first == 0 && *second == 0;
  };
  auto containsIgnoringCase = [&](const char* text, const char* part) {
    if (!text) return false;
    for (const char* start = text; *start; ++start) {
      const char* a = start; const char* b = part;
      while (*a && *b && lower(*a) == lower(*b)) { ++a; ++b; }
      if (!*b) return true;
    }
    return false;
  };
  if (equalsIgnoringCase(query, icao) || (iata && iata[0] && equalsIgnoringCase(query, iata))) return 2;
  return containsIgnoringCase(icao, query) || containsIgnoringCase(iata, query) || containsIgnoringCase(name, query) ? 1 : 0;
}

// The nearest `wanted` entries of any airport table with latitudeE4 / longitudeE4 fields, closest first.
// Returns how many were found (fewer than wanted only if the table is smaller).
template <typename Airport>
inline int findNearestAirports(const Airport* table, int tableCount, double latitude, double longitude, int* nearestIndexes,
                               double* nearestDistancesNm, int wanted) {
  int found = 0;
  for (int index = 0; index < tableCount; ++index) {
    double distance = distanceNauticalMiles(latitude, longitude, table[index].latitudeE4 / 10000.0, table[index].longitudeE4 / 10000.0);
    if (found == wanted && distance >= nearestDistancesNm[found - 1]) continue;
    int position = found < wanted ? found++ : wanted - 1;
    while (position > 0 && nearestDistancesNm[position - 1] > distance) {
      nearestIndexes[position] = nearestIndexes[position - 1];
      nearestDistancesNm[position] = nearestDistancesNm[position - 1];
      --position;
    }
    nearestIndexes[position] = index;
    nearestDistancesNm[position] = distance;
  }
  return found;
}

// Where a plane goes on a round radar of `radiusPixels` showing `rangeNm` from the middle. False when it's outside.
inline bool radarPosition(double distanceNm, double bearingFromCenter, double rangeNm, int radiusPixels, int& offsetX, int& offsetY) {
  if (rangeNm <= 0 || distanceNm > rangeNm) return false;
  double scaled = distanceNm / rangeNm * radiusPixels;
  offsetX = (int)lround(sin(bearingFromCenter * PLANES_DEGREES_TO_RADIANS) * scaled);
  offsetY = (int)lround(-cos(bearingFromCenter * PLANES_DEGREES_TO_RADIANS) * scaled);
  return true;
}

// "7,050 ft", "36,000 ft", "ground", "?" .
inline void formatAltitude(const AircraftRecord& plane, char* output, size_t outputSize) {
  if (plane.onGround) { snprintf(output, outputSize, "ground"); return; }
  if (plane.altitudeFeet == ALTITUDE_UNKNOWN) { snprintf(output, outputSize, "?"); return; }
  int32_t feet = plane.altitudeFeet < 0 ? 0 : plane.altitudeFeet;
  if (feet >= 1000) snprintf(output, outputSize, "%ld,%03ld ft", (long)(feet / 1000), (long)(feet % 1000));
  else snprintf(output, outputSize, "%ld ft", (long)feet);
}

// A callsign worth looking up a route for: 3 to 8 characters.
inline bool isPlausibleFlightNumber(const char* flight) {
  size_t length = strlen(flight);
  return length >= 3 && length <= 8;
}

// Unwraps an HTTP/1.1 "Transfer-Encoding: chunked" body one character at a time: "<hex size>[;ext]\r\n<data>\r\n" ...
// "0\r\n\r\n". Data characters go to onData; everything else is dropped. finished() after the 0-size chunk.
class ChunkedBodyDecoder {
public:
  template <typename OnData>
  void feed(char character, OnData onData) {
    switch (state) {
      case READING_SIZE:
        if (character == '\n') { state = remaining ? READING_DATA : FINISHED; break; }
        if (character == ';') { state = SKIPPING_EXTENSION; break; }
        if (character >= '0' && character <= '9') remaining = remaining * 16 + (character - '0');
        else if (character >= 'a' && character <= 'f') remaining = remaining * 16 + (character - 'a' + 10);
        else if (character >= 'A' && character <= 'F') remaining = remaining * 16 + (character - 'A' + 10);
        break;
      case SKIPPING_EXTENSION:
        if (character == '\n') state = remaining ? READING_DATA : FINISHED;
        break;
      case READING_DATA:
        onData(character);
        if (--remaining == 0) state = SKIPPING_DATA_END;
        break;
      case SKIPPING_DATA_END:
        if (character == '\n') { state = READING_SIZE; remaining = 0; }
        break;
      case FINISHED:
        break;
    }
  }
  bool finished() const { return state == FINISHED; }

private:
  enum DecoderState : uint8_t { READING_SIZE, SKIPPING_EXTENSION, READING_DATA, SKIPPING_DATA_END, FINISHED };
  DecoderState state = READING_SIZE;
  uint32_t remaining = 0;
};

// One line of /deckos/planes/atc.txt: "Name|http://..."; # comments and blank lines skipped. Returns false otherwise.
inline bool parseAtcFeedLine(const char* line, char* name, size_t nameSize, char* url, size_t urlSize) {
  while (*line == ' ' || *line == '\t') ++line;
  if (!*line || *line == '#') return false;
  const char* bar = strchr(line, '|');
  if (!bar || bar == line) return false;
  const char* link = bar + 1;
  while (*link == ' ') ++link;
  if (strncmp(link, "http://", 7) != 0 && strncmp(link, "https://", 8) != 0) return false;
  size_t nameLength = (size_t)(bar - line);
  while (nameLength && line[nameLength - 1] == ' ') --nameLength;
  if (nameLength >= nameSize) nameLength = nameSize - 1;
  memcpy(name, line, nameLength); name[nameLength] = 0;
  size_t linkLength = strlen(link);
  while (linkLength && (link[linkLength - 1] == ' ' || link[linkLength - 1] == '\r' || link[linkLength - 1] == '\n')) --linkLength;
  if (linkLength >= urlSize) return false;
  memcpy(url, link, linkLength); url[linkLength] = 0;
  return true;
}
