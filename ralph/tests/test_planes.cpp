// REQUIRES: planes_logic.h airports_data.h
// PLANES app: distances and bearings (reference values from an independent haversine in Python), the adsb.lol stream
// reader (a made-up reply in the shape of /v2/point, fed one character at a time), leaving and
// arriving at an airport, the nearest airports to a point (downtown Denver), radar placement and atc.txt lines.
#include "test_support.h"
#include "planes_logic.h"
#include "airports_data.h"
#include <vector>
#include <string>
#include <set>

static const double DEN_LATITUDE = 39.8617, DEN_LONGITUDE = -104.6731;

static const char* adsbFixture =
  "{\"ac\":[\n"
  "{\"hex\":\"abcdef\",\"type\":\"adsb_icao\",\"flight\":\"XYZ2688 \",\"r\":\"N000AB\",\"t\":\"B738\",\"alt_baro\":7050,\"alt_geom\":6775,"
  "\"gs\":237.0,\"track\":270.24,\"baro_rate\":1792,\"squawk\":\"5723\",\"emergency\":\"none\",\"category\":\"A3\",\"nav_qnh\":1016.0,"
  "\"lat\":39.878421,\"lon\":-104.872929,\"nic\":8,\"mlat\":[],\"tisb\":[],\"messages\":1813,\"seen\":0.2,\"rssi\":-21.4},\n"
  "{\"hex\":\"a1b2c3\",\"flight\":\"XYZ4582 \",\"t\":\"E170\",\"alt_baro\":\"ground\",\"gs\":12.5,\"track\":272.08,"
  "\"lat\":39.858357,\"lon\":-104.687736,\"mlat\":[\"lat\",\"lon\"],\"seen\":1.0},\n"
  "{\"hex\":\"c0ffee\",\"flight\":\"NO\\\"POS\",\"t\":\"C172\",\"alt_baro\":3500,"
  "\"lastPosition\":{\"lat\":40.0,\"lon\":-105.0,\"nic\":0,\"seen_pos\":120.0},\"seen\":30.0},\n"
  "{\"hex\":\"facade\",\"flight\":\"XYZ1923\",\"t\":\"A321\",\"alt_baro\":4200,\"gs\":180,\"track\":105.0,\"baro_rate\":-960,"
  "\"lat\":39.8202,\"lon\":-104.8387}\n"
  "],\"msg\":\"No error\",\"now\":1800000000123,\"total\":4,\"ctime\":1800000000000,\"ptime\":3}";

int main() {
  // --- distance and bearing
  CHECK(fabs(distanceNauticalMiles(DEN_LATITUDE, DEN_LONGITUDE, 41.9786, -87.9048) - 769.99) < 0.05, "DEN to ORD is 770.0 nm");
  CHECK(fabs(bearingDegrees(DEN_LATITUDE, DEN_LONGITUDE, 41.9786, -87.9048) - 75.07) < 0.05, "DEN to ORD bearing 75");
  CHECK(fabs(distanceNauticalMiles(DEN_LATITUDE, DEN_LONGITUDE, 51.4707, -0.4599) - 4047.84) < 0.5, "DEN to LHR is 4048 nm");
  CHECK(distanceNauticalMiles(10, 20, 10, 20) < 1e-9, "same point is 0 nm");
  CHECK(fabs(bearingDegrees(40, -100, 41, -100) - 0) < 0.01, "due north is 0");
  CHECK(fabs(bearingDegrees(40, -100, 40, -99) - 89.68) < 0.05, "due east is about 90");
  CHECK(fabs(angleBetweenDirections(350, 10) - 20) < 1e-9, "350 and 10 are 20 apart");
  CHECK(fabs(angleBetweenDirections(0, 180) - 180) < 1e-9, "opposite directions are 180 apart");
  CHECK_EQUAL_TEXT(compassWord(0), "N", "0 is N");
  CHECK_EQUAL_TEXT(compassWord(359), "N", "359 is N");
  CHECK_EQUAL_TEXT(compassWord(270.24), "W", "270 is W");
  CHECK_EQUAL_TEXT(compassWord(135), "SE", "135 is SE");
  CHECK_EQUAL_TEXT(compassWord(337.4), "NW", "337 is NW");

  // --- the stream reader, one character at a time
  std::vector<AircraftRecord> planes;
  AdsbAircraftStreamReader reader;
  for (const char* cursor = adsbFixture; *cursor; ++cursor) reader.feed(*cursor, [&](const AircraftRecord& plane) { planes.push_back(plane); });
  CHECK_EQUAL_INT(reader.aircraftSeen, 4, "four aircraft objects seen");
  CHECK_EQUAL_INT(planes.size(), 3, "three with a current position (lastPosition alone doesn't count)");
  if (planes.size() == 3) {
    const AircraftRecord& leavingWest = planes[0];
    CHECK_EQUAL_TEXT(leavingWest.hexCode, "abcdef", "hex");
    CHECK_EQUAL_TEXT(leavingWest.flightNumber, "XYZ2688", "flight trimmed");
    CHECK_EQUAL_TEXT(leavingWest.aircraftType, "B738", "type");
    CHECK_EQUAL_TEXT(leavingWest.registration, "N000AB", "registration");
    CHECK_EQUAL_INT(leavingWest.altitudeFeet, 7050, "altitude");
    CHECK_EQUAL_INT(leavingWest.groundSpeedKnots, 237, "ground speed");
    CHECK_EQUAL_INT(leavingWest.trackDegrees, 270, "track");
    CHECK_EQUAL_INT(leavingWest.verticalRateFeetPerMinute, 1792, "climb rate");
    CHECK(fabs(leavingWest.latitude - 39.878421) < 1e-6 && fabs(leavingWest.longitude + 104.872929) < 1e-6, "position");
    CHECK(!leavingWest.onGround, "in the air");
    const AircraftRecord& taxiing = planes[1];
    CHECK(taxiing.onGround && taxiing.altitudeFeet == 0, "\"ground\" altitude means on the ground");
    CHECK(fabs(taxiing.latitude - 39.858357) < 1e-6, "strings in a nested list don't touch the position");
    CHECK_EQUAL_TEXT(planes[2].flightNumber, "XYZ1923", "plane after a skipped one still read");
    CHECK_EQUAL_INT(planes[2].verticalRateFeetPerMinute, -960, "descent rate");

    // --- leaving and arriving at DEN
    CHECK_EQUAL_INT(movementRelativeToAirport(leavingWest, DEN_LATITUDE, DEN_LONGITUDE), MOVEMENT_LEAVING, "XYZ2688 climbing west, away from DEN");
    CHECK_EQUAL_INT(movementRelativeToAirport(taxiing, DEN_LATITUDE, DEN_LONGITUDE), MOVEMENT_NONE, "taxiing plane is neither");
    CHECK_EQUAL_INT(movementRelativeToAirport(planes[2], DEN_LATITUDE, DEN_LONGITUDE), MOVEMENT_ARRIVING, "XYZ1923 descending east, toward DEN");
    AircraftRecord cruising = leavingWest; cruising.altitudeFeet = 36000; cruising.verticalRateFeetPerMinute = 0;
    CHECK_EQUAL_INT(movementRelativeToAirport(cruising, DEN_LATITUDE, DEN_LONGITUDE), MOVEMENT_NONE, "cruising overhead is neither");
    AircraftRecord climbingTowardAirport = leavingWest; climbingTowardAirport.trackDegrees = 90;
    CHECK_EQUAL_INT(movementRelativeToAirport(climbingTowardAirport, DEN_LATITUDE, DEN_LONGITUDE), MOVEMENT_NONE, "climbing but heading back toward it");
    AircraftRecord farAway = leavingWest; farAway.latitude = 41.4;
    CHECK_EQUAL_INT(movementRelativeToAirport(farAway, DEN_LATITUDE, DEN_LONGITUDE), MOVEMENT_NONE, "over 40 nm away is neither");
    AircraftRecord noTrack = leavingWest; noTrack.trackDegrees = TRACK_UNKNOWN;
    CHECK_EQUAL_INT(movementRelativeToAirport(noTrack, DEN_LATITUDE, DEN_LONGITUDE), MOVEMENT_NONE, "no track, no guess");

    // --- altitude text
    char altitudeText[16];
    formatAltitude(leavingWest, altitudeText, sizeof(altitudeText)); CHECK_EQUAL_TEXT(altitudeText, "7,050 ft", "7,050 ft");
    formatAltitude(taxiing, altitudeText, sizeof(altitudeText)); CHECK_EQUAL_TEXT(altitudeText, "ground", "ground");
    AircraftRecord low = leavingWest; low.altitudeFeet = 850;
    formatAltitude(low, altitudeText, sizeof(altitudeText)); CHECK_EQUAL_TEXT(altitudeText, "850 ft", "850 ft");
    low.altitudeFeet = ALTITUDE_UNKNOWN;
    formatAltitude(low, altitudeText, sizeof(altitudeText)); CHECK_EQUAL_TEXT(altitudeText, "?", "unknown");
  }

  // --- a reply with no planes, and a reply cut off half way
  { AdsbAircraftStreamReader empty; int count = 0;
    for (const char* cursor = "{\"ac\":[],\"msg\":\"No error\"}"; *cursor; ++cursor) empty.feed(*cursor, [&](const AircraftRecord&) { ++count; });
    CHECK_EQUAL_INT(count, 0, "empty list"); }
  { AdsbAircraftStreamReader cut; int count = 0; std::string half(adsbFixture, strlen(adsbFixture) / 2);
    for (char character : half) cut.feed(character, [&](const AircraftRecord&) { ++count; });
    CHECK(count >= 1 && count <= 2, "a cut-off reply keeps the planes that were complete"); }

  // --- nearest airports (airline service only, so small local fields aren't picked)
  int nearestIndexes[3]; double nearestDistances[3];
  std::set<std::string> codes;   // PLANES saves the airport you pick by its code: a repeated one would open another airport
  for (int index = 0; index < airportCount; ++index) codes.insert(airportTable[index].icao);
  CHECK((int)codes.size() == airportCount, "every airport has a code of its own");
  int found = findNearestAirports(airportTable, airportCount, 39.7392, -104.9903, nearestIndexes, nearestDistances, 3);
  CHECK_EQUAL_INT(found, 3, "three nearest found");
  CHECK_EQUAL_TEXT(airportTable[nearestIndexes[0]].icao, "KDEN", "downtown Denver: nearest is DEN");
  CHECK(nearestDistances[0] > 14 && nearestDistances[0] < 19, "DEN is 14-19 nm from downtown Denver");
  CHECK(nearestDistances[0] <= nearestDistances[1] && nearestDistances[1] <= nearestDistances[2], "closest first");
  found = findNearestAirports(airportTable, airportCount, 51.47, -0.45, nearestIndexes, nearestDistances, 1);
  CHECK_EQUAL_TEXT(airportTable[nearestIndexes[0]].icao, "EGLL", "at Heathrow: Heathrow");
  CHECK(airportCount > 3000, "the table has the world's airline airports");

  // --- radar placement
  int x = 0, y = 0;
  CHECK(radarPosition(5, 90, 10, 50, x, y) && x == 25 && y == 0, "5 nm east on a 10 nm radar: half way right");
  CHECK(radarPosition(10, 0, 10, 50, x, y) && x == 0 && y == -50, "10 nm north: top edge");
  CHECK(radarPosition(2, 180, 10, 50, x, y) && x == 0 && y == 10, "2 nm south: below the middle");
  CHECK(!radarPosition(12, 0, 10, 50, x, y), "outside the range isn't drawn");

  // --- atc.txt lines
  char name[24], url[160];
  CHECK(parseAtcFeedLine("Local receiver|http://your-server:8000/tower\r\n", name, sizeof(name), url, sizeof(url)), "a feed line");
  CHECK_EQUAL_TEXT(name, "Local receiver", "feed name");
  CHECK_EQUAL_TEXT(url, "http://your-server:8000/tower", "feed link without the line ending");
  CHECK(!parseAtcFeedLine("# KDEN Tower|http://example.com/a", name, sizeof(name), url, sizeof(url)), "comment skipped");
  CHECK(!parseAtcFeedLine("   ", name, sizeof(name), url, sizeof(url)), "blank skipped");
  CHECK(!parseAtcFeedLine("No link|ftp://x", name, sizeof(name), url, sizeof(url)), "only web links");
  CHECK(!parseAtcFeedLine("|http://x", name, sizeof(name), url, sizeof(url)), "needs a name");
  CHECK(isPlausibleFlightNumber("XYZ2688") && !isPlausibleFlightNumber("AB") && !isPlausibleFlightNumber(""), "flight numbers worth looking up");

  // --- HTTP/1.1 chunked bodies
  { ChunkedBodyDecoder decoder; std::string out;
    const char* body = "5\r\n{\"ac\"\r\na;ext=1\r\n:[],\"x\":1}\r\n0\r\n\r\nJUNK";
    for (const char* cursor = body; *cursor; ++cursor) decoder.feed(*cursor, [&](char character) { out += character; });
    CHECK_EQUAL_TEXT(out.c_str(), "{\"ac\":[],\"x\":1}", "chunks joined, sizes and extensions dropped");
    CHECK(decoder.finished(), "0-size chunk finishes"); }
  { ChunkedBodyDecoder decoder; std::string out;
    for (const char* cursor = "1A\r\nabcdefghijklmnopqrstuvwxyz\r\n0\r\n\r\n"; *cursor; ++cursor) decoder.feed(*cursor, [&](char character) { out += character; });
    CHECK_EQUAL_INT(out.size(), 26, "hex size 1A is 26"); }

  return finishTests("test_planes");
}
