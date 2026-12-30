// The device's own fonts (from the M5GFX library build.bat installs), drawn on the PC's stand-in canvas.
#pragma once
#include <algorithm>
#include <stdint.h>
#include "grocery_mock_canvas.h"
#define PROGMEM
struct GFXglyph { uint32_t bitmapOffset; uint8_t width, height, xAdvance; int8_t xOffset, yOffset; };
struct EncodeRange { uint16_t start, end, base; };
struct GFXfont { uint8_t* bitmap; GFXglyph* glyph; uint16_t first, last; uint8_t yAdvance; uint16_t range_num; EncodeRange* range; };
#include "../../sketchbook/libraries/M5GFX/src/lgfx/Fonts/Custom/DejaVu9.h"
#include "../../sketchbook/libraries/M5GFX/src/lgfx/Fonts/Custom/DejaVu12.h"
#include "../../sketchbook/libraries/M5GFX/src/lgfx/Fonts/Custom/DejaVu18.h"

inline const GFXfont& tutorialFont(int size) { return size == 0 ? DejaVu9 : size == 1 ? DejaVu12 : DejaVu18; }
inline int tutorialTextWidth(const char* words, int size) { int width = 0; for (; *words; ++words) width += tutorialFont(size).glyph[*words - tutorialFont(size).first].xAdvance; return width; }
inline void drawTutorialText(MockCanvas& canvas, const char* words, int x, int top, int size, bool centered, uint16_t color) {
  const GFXfont& font = tutorialFont(size);
  int ascent = 0;
  for (int g = 0; g <= '~' - font.first; ++g) ascent = std::max(ascent, -(int)font.glyph[g].yOffset);
  if (centered) x -= tutorialTextWidth(words, size) / 2;
  for (const char* p = words; *p; ++p) {
    const GFXglyph& g = font.glyph[*p - font.first];
    for (int bit = 0; bit < g.width * g.height; ++bit)
      if (font.bitmap[g.bitmapOffset + bit / 8] & (0x80 >> (bit % 8))) canvas.drawPixel(x + g.xOffset + bit % g.width, top + ascent + g.yOffset + bit / g.width, color);
    x += g.xAdvance;
  }
}
