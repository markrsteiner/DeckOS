// REQUIRES: planes_logic.h airports_data.h
// PLANES round 2: arrivals from a snapshot, "next plane overhead"
// predictions, typed coordinates, and the airport search.
#include "test_support.h"
#include "planes_logic.h"
#include "airports_data.h"
#include <math.h>

static const double DEN_LATITUDE = 39.8617, DEN_LONGITUDE = -104.6731;

// A plane placed by its distance and bearing from DEN (as adsb.lol's dst / dir give it).
static AircraftRecord planeFromAirport(const char* flight, double distanceNm, double directionFromAirport, int altitude, int speed, int track, int verticalRate) {
  AircraftRecord plane{};
  snprintf(plane.flightNumber, sizeof(plane.flightNumber), "%s", flight);
  double radians = directionFromAirport * PLANES_DEGREES_TO_RADIANS;
  plane.latitude = DEN_LATITUDE + distanceNm * cos(radians) / 60.0;
  plane.longitude = DEN_LONGITUDE + distanceNm * sin(radians) / (60.0 * cos(DEN_LATITUDE * PLANES_DEGREES_TO_RADIANS));
  plane.hasPosition = true; plane.altitudeFeet = altitude; plane.groundSpeedKnots = speed; plane.trackDegrees = track;
  plane.verticalRateFeetPerMinute = verticalRate;
  return plane;
}

static void expectMovement(const AircraftRecord& plane, AirportMovement expected, const char* label) {
  CHECK_EQUAL_INT(movementRelativeToAirport(plane, DEN_LATITUDE, DEN_LONGITUDE), expected, label);
}

int main() {
  // ---- arrivals (made-up flights: dst nm, dir from DEN, altitude, speed, track, vertical rate)
  expectMovement(planeFromAirport("XYZ6119", 8.371, 94.2, 3525, 167, 273, -1152), MOVEMENT_ARRIVING, "XYZ6119 3,525 ft descending 8 nm E, pointed at DEN");
  expectMovement(planeFromAirport("XYZ4529", 21.815, 110.4, 8475, 249, 303, -1513), MOVEMENT_ARRIVING, "XYZ4529 descending 22 nm ESE");
  expectMovement(planeFromAirport("XYZ3002", 26.099, 321.5, 9925, 347, 138, 0), MOVEMENT_ARRIVING, "XYZ3002 LEVEL at 9,925 ft 26 nm NW, pointed in (the old rule missed it)");
  expectMovement(planeFromAirport("XYZ5678", 26.027, 50.8, 9025, 290, 172, -1536), MOVEMENT_ARRIVING, "XYZ5678 descending 26 nm NE, angling in (58 degrees)");
  expectMovement(planeFromAirport("XYZ4377", 38.104, 116.0, 11250, 262, 265, -576), MOVEMENT_ARRIVING, "XYZ4377 38 nm out at 11,250 ft descending");
  // ---- not arrivals
  expectMovement(planeFromAirport("XYZ3552", 7.2, 133.6, 30000, 320, 298, 0), MOVEMENT_NONE, "XYZ3552 cruising at 30,000 ft over DEN");
  expectMovement(planeFromAirport("N00001", 22.169, 44.9, 2800, 77, 249, 0), MOVEMENT_NONE, "a Cessna 172 at 77 kt 22 nm out isn't airline traffic");
  expectMovement(planeFromAirport("N00002", 15.603, 121.7, 1925, 65, 234, 0), MOVEMENT_NONE, "a Cessna 182 at 65 kt isn't counted");
  expectMovement(planeFromAirport("XYZ5413", 46.527, 1.2, 23000, 295, 292, -1083), MOVEMENT_NONE, "XYZ5413 at 23,000 ft crossing north, not toward DEN");
  expectMovement(planeFromAirport("HIGH", 20, 90, 17000, 300, 270, 0), MOVEMENT_NONE, "level at 17,000 ft 20 nm out is passing over");
  expectMovement(planeFromAirport("CLIMB", 20, 90, 9000, 300, 270, 1500), MOVEMENT_NONE, "climbing toward the airport isn't arriving");
  expectMovement(planeFromAirport("FAR", 65, 90, 9000, 300, 270, -1000), MOVEMENT_NONE, "over 60 nm is too far to call");
  // ---- leaving still works
  expectMovement(planeFromAirport("DEPART", 9, 270, 7000, 240, 270, 1800), MOVEMENT_LEAVING, "climbing out west");
  expectMovement(planeFromAirport("SLOWGA", 9, 270, 3000, 90, 270, 600), MOVEMENT_NONE, "a slow climbing Cessna 9 nm out isn't a departure");
  expectMovement(planeFromAirport("FINAL", 3, 90, 1100, 135, 280, -700), MOVEMENT_ARRIVING, "on final 3 nm out at 135 kt");

  // ---- landing time
  CHECK(fabs(minutesUntilLanding(30, 300) - 9.0) < 1e-9, "30 nm at 300 kt: 6 min + 3 for the approach");
  CHECK(fabs(minutesUntilLanding(7, 0) - 6.0) < 1e-9, "unknown speed: 140 kt assumed");

  // ---- miles
  CHECK(fabs(nauticalToStatuteMiles(10) - 11.5078) < 1e-4, "10 nm is 11.5 miles");
  CHECK(fabs(statuteToNauticalMiles(nauticalToStatuteMiles(7.3)) - 7.3) < 1e-9, "round trip");

  // ---- next overhead
  { // 30 nm due west of you, flying east at 360 kt (6 nm/min), straight at you: enters a 10 nm circle in (30-10)/6 = 3.33 min
    PassPrediction pass = predictPass(30, 270, 90, 360, 10, 30);
    CHECK(pass.willEnter && !pass.insideNow, "a plane flying straight at you will enter");
    CHECK(fabs(pass.minutesToEnter - 20.0 / 6.0) < 1e-6, "enters in 3.33 min");
    CHECK(pass.closestNm < 1e-6, "and passes right overhead");
    CHECK(fabs(pass.minutesToClosest - 5.0) < 1e-6, "overhead in 5 min"); }
  { // 30 nm west, flying east, but offset 4 nm to the north: passes 4 nm N of you
    double distance = sqrt(30.0 * 30 + 4 * 4), bearing = 360 - atan2(30.0, 4.0) / PLANES_DEGREES_TO_RADIANS;
    PassPrediction pass = predictPass(distance, bearing, 90, 360, 10, 30);
    CHECK(pass.willEnter, "offset 4 nm still enters a 10 nm circle");
    CHECK(fabs(pass.closestNm - 4.0) < 1e-6, "closest 4 nm");
    CHECK(fabs(pass.closestBearingDegrees - 0) < 1e-6 || fabs(pass.closestBearingDegrees - 360) < 1e-6, "on your north side"); }
  { PassPrediction pass = predictPass(30, 270, 270, 360, 10, 30);
    CHECK(!pass.willEnter && fabs(pass.closestNm - 30) < 1e-6, "flying away never enters; its closest is now"); }
  { PassPrediction pass = predictPass(30, 270, 0, 360, 10, 30);
    CHECK(!pass.willEnter && fabs(pass.closestNm - 30) < 1e-6, "flying north past at 30 nm never comes within 10"); }
  { PassPrediction pass = predictPass(200, 270, 90, 360, 10, 30);
    CHECK(!pass.willEnter, "enters only after the 30 minute horizon: not counted"); }
  { PassPrediction pass = predictPass(5, 0, 90, 360, 10, 30);
    CHECK(pass.insideNow && !pass.willEnter, "already inside"); }
  { PassPrediction pass = predictPass(20, 0, TRACK_UNKNOWN, 0, 10, 30);
    CHECK(!pass.willEnter && fabs(pass.closestNm - 20) < 1e-9, "no heading: no guess"); }

  // ---- typed coordinates
  double latitude = 0, longitude = 0;
  CHECK(parseCoordinates("37.7749, -122.4194", latitude, longitude) && fabs(latitude - 37.7749) < 1e-9 && fabs(longitude + 122.4194) < 1e-9, "comma and space");
  CHECK(parseCoordinates("37.7749 -122.4194", latitude, longitude), "space only");
  CHECK(parseCoordinates("  37.7749,-122.4194  ", latitude, longitude) && fabs(longitude + 122.4194) < 1e-9, "spaces around, no space after comma");
  CHECK(!parseCoordinates("37.7749", latitude, longitude), "one number isn't enough");
  CHECK(!parseCoordinates("95, 10", latitude, longitude), "latitude over 90");
  CHECK(!parseCoordinates("40, -200", latitude, longitude), "longitude over 180");
  CHECK(!parseCoordinates("anywhere", latitude, longitude), "words");
  CHECK(!parseCoordinates("40.1, -105.1 x", latitude, longitude), "junk after");
  CHECK(!parseCoordinates("", latitude, longitude), "empty");

  // ---- airport search
  CHECK_EQUAL_INT(airportMatchScore("den", "KDEN", "DEN", "Denver Intl"), 2, "DEN matches the code exactly");
  CHECK_EQUAL_INT(airportMatchScore("kden", "KDEN", "DEN", "Denver Intl"), 2, "KDEN too");
  CHECK_EQUAL_INT(airportMatchScore("denv", "KDEN", "DEN", "Denver Intl"), 1, "part of the name");
  CHECK_EQUAL_INT(airportMatchScore("o'hare", "KORD", "ORD", "Chicago O'Hare Intl"), 1, "apostrophes");
  CHECK_EQUAL_INT(airportMatchScore("boston", "KDEN", "DEN", "Denver Intl"), 0, "no match");
  CHECK_EQUAL_INT(airportMatchScore("", "KDEN", "DEN", "Denver Intl"), 1, "empty search lists everything");
  int found = 0, foundDenver = -1;
  for (int index = 0; index < airportCount; ++index)
    if (airportMatchScore("denver", airportTable[index].icao, airportTable[index].iata, airportTable[index].name)) { ++found; if (!strcmp(airportTable[index].icao, "KDEN")) foundDenver = index; }
  CHECK(found >= 1 && foundDenver >= 0, "\"denver\" finds KDEN in the table");
  int heathrow = 0;
  for (int index = 0; index < airportCount; ++index) if (airportMatchScore("LHR", airportTable[index].icao, airportTable[index].iata, airportTable[index].name) == 2) ++heathrow;
  CHECK_EQUAL_INT(heathrow, 1, "LHR is exactly one airport");

  return finishTests("test_planes_next");
}
