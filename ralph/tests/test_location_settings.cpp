// REQUIRES: location_settings.h
// Tests pure C++ zip code / lat,lon classification for the shared Location setting.
#include "test_support.h"
#include "location_settings.h"
#include <math.h>

int main() {
  char zip[6] = "";
  double lat = 0, lon = 0;

  CHECK(classifyLocationInput("", zip, lat, lon) == LOCATION_INPUT_EMPTY, "empty string");
  CHECK(classifyLocationInput("   \t  ", zip, lat, lon) == LOCATION_INPUT_EMPTY, "whitespace only");

  CHECK(classifyLocationInput("10001", zip, lat, lon) == LOCATION_INPUT_ZIP, "5-digit US zip");
  CHECK_EQUAL_TEXT(zip, "10001", "extracted zip matches");

  CHECK(classifyLocationInput("  90210  ", zip, lat, lon) == LOCATION_INPUT_ZIP, "trimmed zip");
  CHECK_EQUAL_TEXT(zip, "90210", "trimmed zip value");

  CHECK(classifyLocationInput("1234", zip, lat, lon) == LOCATION_INPUT_INVALID, "4 digits rejected");
  CHECK(classifyLocationInput("123456", zip, lat, lon) == LOCATION_INPUT_INVALID, "6 digits rejected");
  CHECK(classifyLocationInput("Seattle", zip, lat, lon) == LOCATION_INPUT_INVALID, "city name rejected");

  CHECK(classifyLocationInput("37.7749, -122.4194", zip, lat, lon) == LOCATION_INPUT_COORDS, "lat, lon accepted");
  CHECK(fabs(lat - 37.7749) < 1e-6 && fabs(lon + 122.4194) < 1e-6, "lat/lon values accurate");

  CHECK(classifyLocationInput("51.5074 -0.1278", zip, lat, lon) == LOCATION_INPUT_COORDS, "space-separated coords accepted");
  CHECK(classifyLocationInput("95.0, 10.0", zip, lat, lon) == LOCATION_INPUT_INVALID, "latitude out of range");
  CHECK(classifyLocationInput("10.0, -185.0", zip, lat, lon) == LOCATION_INPUT_INVALID, "longitude out of range");

  return finishTests("location_settings");
}
