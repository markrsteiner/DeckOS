// REQUIRES: menu_city.h
// MENU CITY: buildings ride the road, keep out of the camera lane, stay under the ceiling, never change once made,
// and there are 3 to 11 on screen at any time.
#include "test_support.h"
#include "menu_city.h"

static int buildingsOnScreen(uint32_t nowMs) {
  MenuTravel travel = menuTravelAt(nowMs, 10000);
  int shown = 0;
  MenuBuilding row[MENU_MAX_BUILDINGS_PER_ROW];
  for (int back = 0; back < 9; ++back) {
    int count = menuBuildingsInRow(travel.rowsPassed - back, row);
    for (int index = 0; index < count; ++index) {
      float backDepth = menuDepth(travel, back, row[index].backRow);
      if (backDepth > 0 && backDepth <= 1.2f) ++shown;
    }
  }
  return shown < MENU_MOST_BUILDINGS_SHOWN ? shown : MENU_MOST_BUILDINGS_SHOWN;   // the drawing keeps the nearest 11
}

int main() {
  bool laneClear = true, underCeiling = true, ordered = true, repeatable = true, insideRow = true;
  int histogram[3] = {0, 0, 0};
  for (uint32_t row = 0; row < 20000; ++row) {
    MenuBuilding first[2], second[2];
    int count = menuBuildingsInRow(row, first);
    histogram[count]++;
    if (menuBuildingsInRow(row, second) != count) repeatable = false;
    for (int index = 0; index < count; ++index) {
      const MenuBuilding& building = first[index];
      if (building.leftColumn < MENU_CAMERA_LANE && building.rightColumn > -MENU_CAMERA_LANE) laneClear = false;
      if (building.height >= MENU_CEILING_HEIGHT || building.height <= 0) underCeiling = false;
      if (building.leftColumn >= building.rightColumn) ordered = false;
      if (building.frontRow < 0 || building.backRow >= 1 || building.backRow <= building.frontRow) insideRow = false;
      if (building.leftColumn != second[index].leftColumn || building.height != second[index].height) repeatable = false;
    }
    if (count == 2 && (first[0].leftColumn > 0) == (first[1].leftColumn > 0)) ordered = false;   // opposite sides
  }
  CHECK(laneClear, "nothing in the camera's lane");
  CHECK(underCeiling, "every building is under the ceiling");
  CHECK(ordered, "left < right, and two in a row stand on opposite sides");
  CHECK(insideRow, "a building stays inside its own road row (so rows never overlap)");
  CHECK(repeatable, "a row always gets the same buildings");
  CHECK(histogram[0] > 2000 && histogram[1] > 6000 && histogram[2] > 2000, "rows have 0, 1 or 2 buildings");
  printf("rows with 0/1/2: %d/%d/%d\n", histogram[0], histogram[1], histogram[2]);

  int fewest = 99, most = 0;
  for (uint32_t now = 1000000; now < 1000000 + 3600000; now += 1000) {
    int shown = buildingsOnScreen(now);
    if (shown < fewest) fewest = shown;
    if (shown > most) most = shown;
  }
  CHECK(fewest >= 3 && most <= 11, "3 to 11 on screen over an hour");
  printf("on screen: %d..%d\n", fewest, most);

  // a building moves exactly with the road: its front edge keeps the same distance (in rows) from a crossbar
  MenuTravel early = menuTravelAt(1234000, 10000), later = menuTravelAt(1237000, 10000);
  float buildingEarly = menuDepth(early, 2, 0.25f), crossbarEarly = menuDepth(early, 2, 0);
  float buildingLater = menuDepth(later, 2, 0.25f), crossbarLater = menuDepth(later, 2, 0);
  CHECK(buildingLater > buildingEarly, "buildings come toward the camera");
  float gapEarly = buildingEarly - crossbarEarly, gapLater = buildingLater - crossbarLater;
  CHECK(gapEarly - gapLater < 1e-5f && gapLater - gapEarly < 1e-5f, "and keep their place on the road");
  MenuTravel afterDays = menuTravelAt(4000000000u, 10000);
  CHECK(afterDays.rowsPassed == 400000 && afterDays.fraction == 0, "exact after 46 days");
  return finishTests("test_menu_city");
}
