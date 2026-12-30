// REQUIRES: forecast_layout.h
// The 5-day forecast as side-by-side columns, today on the left. Columns must fill the area exactly, with no gaps
// or overlap, and none may hang off the screen.
//
// DeckOS/forecast_layout.h (plain C++):
//   struct ForecastColumn { int x; int width; };
//   // Splits [areaX, areaX + areaWidth) into dayCount columns. Widths differ by at most 1 pixel; any spare
//   // pixels go to the leftmost columns.
//   ForecastColumn forecastColumn(int dayIndex, int dayCount, int areaX, int areaWidth);
#include "test_support.h"
#include "forecast_layout.h"

static void checkLayout(int dayCount, int areaX, int areaWidth, const char* name) {
  int expectedX = areaX, narrowest = 1 << 30, widest = 0;
  for (int day = 0; day < dayCount; ++day) {
    ForecastColumn column = forecastColumn(day, dayCount, areaX, areaWidth);
    CHECK(column.x == expectedX, name);
    expectedX = column.x + column.width;
    if (column.width < narrowest) narrowest = column.width;
    if (column.width > widest) widest = column.width;
  }
  CHECK_EQUAL_INT(expectedX, areaX + areaWidth, "columns end exactly at the area's right edge");
  CHECK(widest - narrowest <= 1, "widths differ by at most 1 px");
}

int main() {
  checkLayout(5, 0, 240, "5 days across the full screen");
  checkLayout(5, 4, 232, "5 days with a 4 px margin");
  checkLayout(7, 2, 236, "7 days");
  checkLayout(1, 10, 100, "one day");
  ForecastColumn first = forecastColumn(0, 5, 4, 232), last = forecastColumn(4, 5, 4, 232);
  CHECK(first.width >= 46 && last.x + last.width <= 236, "5 columns are at least 46 px and stay on screen");
  ForecastColumn spare = forecastColumn(0, 3, 0, 100), third = forecastColumn(2, 3, 0, 100);
  CHECK(spare.width == 34 && third.width == 33, "spare pixel goes to the leftmost column");
  return finishTests("Forecast layout");
}
