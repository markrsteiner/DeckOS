// A tiny stand-in for the Cardputer's screen canvas, with the drawing calls grocery_icons.h uses, for the PC preview tool
// (grocery_icon_preview.cpp) and the icon checks (ralph/tests/test_grocery_icons.cpp). Palette index = colour, like the 4-bit canvas.
#pragma once
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <vector>
#include "grocery_icons.h"

// SLATE theme colours (DeckOS/core.h applyTheme), by palette index.
enum MockColor : uint16_t { MOCK_WHITE = 0, MOCK_GREY, MOCK_DARK, MOCK_DARK_EDGE, MOCK_RED, MOCK_ORANGE, MOCK_GREEN, MOCK_BLUE, MOCK_SKY, MOCK_INK, MOCK_BLACK, MOCK_COUNT };
static const uint8_t mockPalette[MOCK_COUNT][3] = {
  { 232, 236, 244 }, { 112, 124, 146 }, { 34, 42, 60 }, { 48, 58, 80 }, { 255, 96, 96 }, { 255, 168, 112 }, { 96, 224, 144 }, { 110, 222, 200 }, { 110, 190, 255 }, { 20, 50, 150 }, { 0, 0, 0 },
};
static GroceryIconColors mockIconColors() {
  GroceryIconColors colors;
  colors.white = MOCK_WHITE; colors.grey = MOCK_GREY; colors.dark = MOCK_DARK; colors.red = MOCK_RED; colors.orange = MOCK_ORANGE;
  colors.green = MOCK_GREEN; colors.blue = MOCK_BLUE; colors.sky = MOCK_SKY; colors.ink = MOCK_INK; colors.black = MOCK_BLACK;
  return colors;
}

class MockCanvas {
 public:
  int width, height;
  std::vector<uint16_t> pixels;
  MockCanvas(int canvasWidth, int canvasHeight) : width(canvasWidth), height(canvasHeight), pixels((size_t)canvasWidth * canvasHeight, MOCK_DARK) {}
  void fill(uint16_t color) { for (uint16_t& pixel : pixels) pixel = color; }
  uint16_t pixel(int x, int y) const { return pixels[(size_t)y * width + x]; }
  void drawPixel(int x, int y, uint16_t color) { if (x >= 0 && y >= 0 && x < width && y < height) pixels[(size_t)y * width + x] = color; }

  void fillRect(int x, int y, int w, int h, uint16_t color) { for (int row = y; row < y + h; ++row) for (int column = x; column < x + w; ++column) drawPixel(column, row, color); }
  void drawRect(int x, int y, int w, int h, uint16_t color) {
    for (int column = x; column < x + w; ++column) { drawPixel(column, y, color); drawPixel(column, y + h - 1, color); }
    for (int row = y; row < y + h; ++row) { drawPixel(x, row, color); drawPixel(x + w - 1, row, color); }
  }
  static bool insideRound(int px, int py, int x, int y, int w, int h, int r) {
    if (px < x || py < y || px >= x + w || py >= y + h) return false;
    int cx = px < x + r ? x + r : px >= x + w - r ? x + w - r - 1 : px, cy = py < y + r ? y + r : py >= y + h - r ? y + h - r - 1 : py;
    int dx = px - cx, dy = py - cy;
    return dx * dx + dy * dy <= r * r + r;
  }
  void fillRoundRect(int x, int y, int w, int h, int r, uint16_t color) { for (int row = y; row < y + h; ++row) for (int column = x; column < x + w; ++column) if (insideRound(column, row, x, y, w, h, r)) drawPixel(column, row, color); }
  void drawRoundRect(int x, int y, int w, int h, int r, uint16_t color) {
    for (int row = y; row < y + h; ++row) for (int column = x; column < x + w; ++column)
      if (insideRound(column, row, x, y, w, h, r) && !insideRound(column, row, x + 1, y + 1, w - 2, h - 2, r > 0 ? r - 1 : 0)) drawPixel(column, row, color);
  }
  void fillCircle(int cx, int cy, int r, uint16_t color) { for (int dy = -r; dy <= r; ++dy) for (int dx = -r; dx <= r; ++dx) if (dx * dx + dy * dy <= r * r + r) drawPixel(cx + dx, cy + dy, color); }
  void drawCircle(int cx, int cy, int r, uint16_t color) { for (int dy = -r - 1; dy <= r + 1; ++dy) for (int dx = -r - 1; dx <= r + 1; ++dx) { int d = dx * dx + dy * dy; if (d <= r * r + r && d > (r - 1) * (r - 1) + (r - 1)) drawPixel(cx + dx, cy + dy, color); } }
  void fillEllipse(int cx, int cy, int rx, int ry, uint16_t color) {
    for (int dy = -ry; dy <= ry; ++dy) for (int dx = -rx; dx <= rx; ++dx)
      if ((double)dx * dx / ((double)rx * rx + rx) + (double)dy * dy / ((double)ry * ry + ry) <= 1.0) drawPixel(cx + dx, cy + dy, color);
  }
  void drawEllipse(int cx, int cy, int rx, int ry, uint16_t color) {
    for (int step = 0; step < 720; ++step) { double angle = step * 3.14159265 / 360; drawPixel(cx + (int)lround(cos(angle) * rx), cy + (int)lround(sin(angle) * ry), color); }
  }
  void drawLine(int x0, int y0, int x1, int y1, uint16_t color) {
    int dx = abs(x1 - x0), dy = -abs(y1 - y0), stepX = x0 < x1 ? 1 : -1, stepY = y0 < y1 ? 1 : -1, error = dx + dy;
    for (;;) {
      drawPixel(x0, y0, color);
      if (x0 == x1 && y0 == y1) break;
      int doubled = 2 * error;
      if (doubled >= dy) { error += dy; x0 += stepX; }
      if (doubled <= dx) { error += dx; y0 += stepY; }
    }
  }
  void fillTriangle(int x0, int y0, int x1, int y1, int x2, int y2, uint16_t color) {
    int minX = std::min(x0, std::min(x1, x2)), maxX = std::max(x0, std::max(x1, x2)), minY = std::min(y0, std::min(y1, y2)), maxY = std::max(y0, std::max(y1, y2));
    auto edge = [](int ax, int ay, int bx, int by, int px, int py) { return (bx - ax) * (py - ay) - (by - ay) * (px - ax); };
    for (int y = minY; y <= maxY; ++y) for (int x = minX; x <= maxX; ++x) {
      int e0 = edge(x0, y0, x1, y1, x, y), e1 = edge(x1, y1, x2, y2, x, y), e2 = edge(x2, y2, x0, y0, x, y);
      if ((e0 >= 0 && e1 >= 0 && e2 >= 0) || (e0 <= 0 && e1 <= 0 && e2 <= 0)) drawPixel(x, y, color);
    }
    drawLine(x0, y0, x1, y1, color); drawLine(x1, y1, x2, y2, color); drawLine(x2, y2, x0, y0, color);
  }
};
