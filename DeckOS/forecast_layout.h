// =====================================================================
//  The 5-day forecast as side-by-side columns, today on the left. Splits an
//  area exactly: no gaps, no overlap, nothing off screen; widths differ by at
//  most 1 px and spare pixels go to the leftmost columns. Plain C++.
// =====================================================================
#pragma once

struct ForecastColumn { int x; int width; };

inline ForecastColumn forecastColumn(int dayIndex, int dayCount, int areaX, int areaWidth) {
  if (dayCount <= 0) return { areaX, 0 };
  int baseWidth = areaWidth / dayCount, sparePixels = areaWidth % dayCount;
  int x = areaX + dayIndex * baseWidth + (dayIndex < sparePixels ? dayIndex : sparePixels);
  return { x, baseWidth + (dayIndex < sparePixels ? 1 : 0) };
}
