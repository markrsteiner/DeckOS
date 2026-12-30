// PC checks for the GROCERY icons (DeckOS/grocery_icons.h), drawn on a stand-in canvas (ralph/tools/grocery_mock_canvas.h):
// every picture draws something, stays inside its box at several sizes, and no two items share a picture by accident.
// To look at them: ralph/tools/grocery_icon_preview.cpp writes a PNG sheet.
// REQUIRES: grocery_icons.h
#include "../tools/grocery_mock_canvas.h"
#include "test_support.h"
#include <set>
#include <string>

static uint64_t pictureHash(const MockCanvas& canvas) {
  uint64_t hash = 1469598103934665603ULL;
  for (uint16_t pixel : canvas.pixels) { hash ^= pixel; hash *= 1099511628211ULL; }
  return hash;
}

int main() {
  const GroceryIconColors colors = mockIconColors();
  std::set<uint64_t> seenPictures;
  for (int icon = 0; icon < GROCERY_ICON_COUNT; ++icon) {
    for (int size : { 32, 48, 64, 80 }) {
      const int canvasSize = size * 2, middle = size;
      MockCanvas canvas(canvasSize, canvasSize);
      drawGroceryIcon(canvas, (GroceryIcon)icon, middle, middle, size, colors);
      int drawn = 0, outside = 0;
      // The picture's box is the grid's -24..+24 units; anything past 28 units from the centre would be cut off by a neighbour.
      const int limit = (int)(size * 28 / 48.0f);
      for (int y = 0; y < canvasSize; ++y)
        for (int x = 0; x < canvasSize; ++x) {
          if (canvas.pixel(x, y) == MOCK_DARK) continue;
          ++drawn;
          if (abs(x - middle) > limit || abs(y - middle) > limit) ++outside;
        }
      char description[96];
      snprintf(description, sizeof(description), "icon %d at %d px draws something (%d pixels)", icon, size, drawn);
      CHECK(drawn >= size * size / 12, description);
      snprintf(description, sizeof(description), "icon %d at %d px stays in its box (%d pixels outside)", icon, size, outside);
      CHECK(outside == 0, description);
      if (size == 64) {
        bool isNew = seenPictures.insert(pictureHash(canvas)).second;
        snprintf(description, sizeof(description), "icon %d has its own picture", icon);
        CHECK(isNew, description);
      }
    }
  }
  CHECK_EQUAL_INT((long long)seenPictures.size(), GROCERY_ICON_COUNT, "every icon id is a different picture");
  return finishTests("grocery_icons");
}
