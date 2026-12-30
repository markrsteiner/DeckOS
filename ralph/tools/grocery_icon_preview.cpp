// Draws the GROCERY icons (DeckOS/grocery_icons.h) into a PNG on the PC, so they can be looked at without the device.
// The canvas below has the same drawing calls as the Cardputer's screen canvas, with palette colours from the SLATE theme.
//
//   build (from a Developer Command Prompt):  cl /nologo /EHsc /std:c++17 /I DeckOS ralph\tools\grocery_icon_preview.cpp
//   run:  grocery_icon_preview.exe out.png [first icon] [how many] [columns] [pixel scale] [icon size]
//         grocery_icon_preview.exe out.png 1 56 8 3 56       (icons 1..56, 8 across, each pixel drawn 3x3, icons 56 px)
//
// ralph/tests/test_grocery_icons.cpp uses the same canvas to check that every icon draws something and stays in its box.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <vector>
#include <string>
#include "grocery_icons.h"
#include "grocery_mock_canvas.h"

static uint32_t crcTable[256];
static uint32_t crcOf(const uint8_t* data, size_t length, uint32_t crc = 0xFFFFFFFFu) {
  if (!crcTable[1]) for (uint32_t n = 0; n < 256; ++n) { uint32_t c = n; for (int bit = 0; bit < 8; ++bit) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1; crcTable[n] = c; }
  for (size_t i = 0; i < length; ++i) crc = crcTable[(crc ^ data[i]) & 255] ^ (crc >> 8);
  return crc;
}
static void putBigEndian(std::vector<uint8_t>& out, uint32_t value) { for (int shift = 24; shift >= 0; shift -= 8) out.push_back((uint8_t)(value >> shift)); }
static void putChunk(std::vector<uint8_t>& out, const char* type, const std::vector<uint8_t>& body) {
  putBigEndian(out, (uint32_t)body.size());
  std::vector<uint8_t> typed(type, type + 4);
  typed.insert(typed.end(), body.begin(), body.end());
  out.insert(out.end(), typed.begin(), typed.end());
  putBigEndian(out, crcOf(typed.data(), typed.size()) ^ 0xFFFFFFFFu);
}
// An RGB PNG with "stored" (uncompressed) deflate blocks: big, but no compression library needed.
static bool writePng(const char* path, int width, int height, const std::vector<uint8_t>& rgb) {
  std::vector<uint8_t> raw;
  for (int y = 0; y < height; ++y) { raw.push_back(0); raw.insert(raw.end(), rgb.begin() + (size_t)y * width * 3, rgb.begin() + (size_t)(y + 1) * width * 3); }
  std::vector<uint8_t> z = { 0x78, 0x01 };
  size_t position = 0;
  while (position < raw.size()) {
    size_t length = raw.size() - position > 65535 ? 65535 : raw.size() - position;
    z.push_back(position + length >= raw.size() ? 1 : 0);
    z.push_back(length & 255); z.push_back(length >> 8); z.push_back(~length & 255); z.push_back((~length >> 8) & 255);
    z.insert(z.end(), raw.begin() + position, raw.begin() + position + length);
    position += length;
  }
  uint32_t a = 1, b = 0;
  for (uint8_t byte : raw) { a = (a + byte) % 65521; b = (b + a) % 65521; }
  putBigEndian(z, (b << 16) | a);
  std::vector<uint8_t> png = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A };
  std::vector<uint8_t> header;
  putBigEndian(header, width); putBigEndian(header, height);
  header.push_back(8); header.push_back(2); header.push_back(0); header.push_back(0); header.push_back(0);
  putChunk(png, "IHDR", header);
  putChunk(png, "IDAT", z);
  putChunk(png, "IEND", {});
  FILE* file = fopen(path, "wb");
  if (!file) return false;
  fwrite(png.data(), 1, png.size(), file);
  fclose(file);
  return true;
}

int main(int argc, char** argv) {
  if (argc < 2) { printf("usage: grocery_icon_preview out.png [first] [count] [columns] [scale] [icon size]\n"); return 1; }
  int first = argc > 2 ? atoi(argv[2]) : 0, count = argc > 3 ? atoi(argv[3]) : GROCERY_ICON_COUNT, columns = argc > 4 ? atoi(argv[4]) : 8;
  int scale = argc > 5 ? atoi(argv[5]) : 3, iconSize = argc > 6 ? atoi(argv[6]) : 56;
  if (first + count > GROCERY_ICON_COUNT) count = GROCERY_ICON_COUNT - first;
  const int cell = iconSize + 12;
  int rows = (count + columns - 1) / columns;
  MockCanvas sheet(columns * cell, rows * cell);
  sheet.fill(MOCK_DARK);
  for (int index = 0; index < count; ++index) {
    int column = index % columns, row = index / columns;
    sheet.drawRect(column * cell, row * cell, cell, cell, MOCK_DARK + 1);   // a faint cell border (palette entry 11)
    drawGroceryIcon(sheet, (GroceryIcon)(first + index), column * cell + cell / 2, row * cell + cell / 2, iconSize, mockIconColors());
  }
  std::vector<uint8_t> rgb;
  int outWidth = sheet.width * scale, outHeight = sheet.height * scale;
  for (int y = 0; y < outHeight; ++y)
    for (int x = 0; x < outWidth; ++x) { const uint8_t* color = mockPalette[sheet.pixel(x / scale, y / scale)]; rgb.push_back(color[0]); rgb.push_back(color[1]); rgb.push_back(color[2]); }
  if (!writePng(argv[1], outWidth, outHeight, rgb)) { printf("could not write %s\n", argv[1]); return 1; }
  printf("%s: icons %d..%d, %d x %d\n", argv[1], first, first + count - 1, outWidth, outHeight);
  return 0;
}
