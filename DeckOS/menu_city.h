// =====================================================================
//  MENU CITY : the main menu's background is one scene seen through one camera.
//
//  World:  column c  sideways (0 = straight ahead; the camera drives down the middle),
//          row u     along the road (whole numbers are the road's crossbars),
//          height h  in eye heights (1.0 = eye level: a point at h = 1 always sits on the horizon).
//  Screen: z = (travelled - u) / MENU_ROWS_VISIBLE      0 at the horizon, 1 at the bottom of the screen
//          x = centerX + sway(z) + c * columnSpread * z^2
//          y = horizonY + floorDrop * z^2 * (1 - h)
//  Every line going away from the camera therefore points at the one vanishing point (centerX, horizonY), and the
//  road's crossbars, the buildings and the ceiling all move with the same `travelled`. The ceiling is the plane
//  h = MENU_CEILING_HEIGHT, so no building is taller than that.
//
//  Buildings come from a fixed pseudo-random rule per road row, so the same row always has the same buildings: they
//  arrive at the horizon, pass, and new ones keep coming forever. 0, 1 or 2 per row (4 in every 4 rows, so 4 to 12 are
//  in view and the drawing keeps the nearest 11), never in the camera's lane.
//  Pure C++ for the PC tests.
// =====================================================================
#pragma once
#include <stdint.h>
#include <math.h>

static const int MENU_ROWS_VISIBLE = 6;               // road crossbars between the horizon and the bottom
static const float MENU_CEILING_HEIGHT = 1.557f;      // 1 + 44/79: the ceiling grid's drop over the floor's
static const float MENU_CAMERA_LANE = 1.0f;           // columns either side of the middle kept clear (narrower = a corridor of walls)
static const int MENU_MAX_BUILDINGS_PER_ROW = 2;
static const int MENU_ROWS_PER_BLOCK = 4;             // every 4 rows share exactly 4 buildings, 0-2 a row: spacing varies
static const int MENU_MOST_BUILDINGS_SHOWN = 11;      // past that, the farthest (a few pixels at the horizon) wait

struct MenuBuilding {
  float leftColumn, rightColumn;   // leftColumn < rightColumn; never both inside the camera lane
  float frontRow, backRow;         // within the row: 0 <= frontRow < backRow < 1 (the front is the near side)
  float height;                    // eye heights, below the ceiling
};

inline uint32_t menuCityHash(uint32_t row, uint32_t salt) {
  uint32_t x = row * 0x9E3779B1u + salt * 0x85EBCA77u + 0x27D4EB2Fu;
  x ^= x >> 15; x *= 0x2C1B3C6Du; x ^= x >> 12; x *= 0x297A2D39u; x ^= x >> 15;
  return x;
}
inline float menuCityRandom(uint32_t row, uint32_t salt) { return (menuCityHash(row, salt) & 0xFFFF) / 65536.0f; }

// The buildings standing in road row `row` (the strip between crossbar `row` and the next one away). Returns how many.
inline int menuBuildingCountInRow(uint32_t row) {
  uint32_t block = row / MENU_ROWS_PER_BLOCK;
  int counts[MENU_ROWS_PER_BLOCK] = {0};
  for (int dealt = 0; dealt < MENU_ROWS_PER_BLOCK; ++dealt) {
    int slot = menuCityHash(block, 100 + dealt) % MENU_ROWS_PER_BLOCK;
    while (counts[slot] >= MENU_MAX_BUILDINGS_PER_ROW) slot = (slot + 1) % MENU_ROWS_PER_BLOCK;
    counts[slot]++;
  }
  return counts[row % MENU_ROWS_PER_BLOCK];
}

inline int menuBuildingsInRow(uint32_t row, MenuBuilding* out) {
  int count = menuBuildingCountInRow(row);
  int firstSide = menuCityRandom(row, 1) < 0.5f ? 1 : -1;
  for (int index = 0; index < count; ++index) {
    int side = index == 0 ? firstSide : -firstSide;   // two in one row stand on opposite sides
    float inner = MENU_CAMERA_LANE + powf(menuCityRandom(row, 10 + index), 1.1f) * 3.0f;   // spread evenly out to 4 columns
    float width = 0.4f + menuCityRandom(row, 20 + index) * 0.9f;
    MenuBuilding& building = out[index];
    building.leftColumn = side > 0 ? inner : -inner - width;
    building.rightColumn = side > 0 ? inner + width : -inner;
    building.frontRow = menuCityRandom(row, 30 + index) * 0.25f;
    building.backRow = building.frontRow + 0.35f + menuCityRandom(row, 40 + index) * 0.38f;   // ends before the next row
    building.height = 0.35f + menuCityRandom(row, 50 + index) * 1.1f;   // 0.35 .. 1.45, under the ceiling
  }
  return count;
}

// Where the camera is along the road, as whole rows passed plus the fraction of the current one. Kept apart so the
// sums stay exact after days of uptime.
struct MenuTravel { uint32_t rowsPassed; float fraction; };
inline MenuTravel menuTravelAt(uint32_t nowMs, uint32_t msPerRow) {
  return { nowMs / msPerRow, (nowMs % msPerRow) / (float)msPerRow };
}

// z for a point `rowOffset` into world row (rowsPassed - rowsBack): the same formula puts crossbar `rowsBack` at
// (rowsBack + fraction) / MENU_ROWS_VISIBLE, which is how the road draws it.
inline float menuDepth(const MenuTravel& travel, int rowsBack, float rowOffset) {
  return (rowsBack + travel.fraction - rowOffset) / MENU_ROWS_VISIBLE;
}
