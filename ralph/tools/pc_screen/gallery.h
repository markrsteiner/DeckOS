// Runs DeckOS's real screens on the PC and lays the pictures out on one sheet. Pictures are exact: same code, same fonts, same 16 colors.
#pragma once
#include "core.h"
#include <fstream>

struct Shot { int width = SCREEN_WIDTH, height = SCREEN_HEIGHT; std::vector<uint8_t> rgb; };
inline Shot takeShot() {
  Shot shot; shot.rgb.resize(shot.width * shot.height * 3);
  const uint8_t* pixels = (const uint8_t*)screenCanvas.getBuffer();
  for (int y = 0; y < shot.height; ++y) for (int x = 0; x < shot.width; ++x) {
    uint8_t two = pixels[(y * shot.width + x) / 2]; RGB c = paletteColors[x & 1 ? two & 15 : two >> 4];
    uint8_t* out = &shot.rgb[(y * shot.width + x) * 3]; out[0] = c.r; out[1] = c.g; out[2] = c.b;
  }
  return shot;
}
struct Gallery {
  std::vector<Shot> shots;
  void add() { shots.push_back(takeShot()); }
  void save(const char* path, int across, int scale) {
    int gw = SCREEN_WIDTH + 6, gh = SCREEN_HEIGHT + 6, down = ((int)shots.size() + across - 1) / across, w = gw * across, h = gh * down;
    std::vector<uint8_t> sheet(w * h * 3, 128);
    for (size_t i = 0; i < shots.size(); ++i) for (int y = 0; y < SCREEN_HEIGHT; ++y)
      memcpy(&sheet[((i / across * gh + 3 + y) * w + (i % across) * gw + 3) * 3], &shots[i].rgb[y * SCREEN_WIDTH * 3], SCREEN_WIDTH * 3);
    std::ofstream out(path, std::ios::binary); out << "P6\n" << w * scale << " " << h * scale << "\n255\n";
    for (int y = 0; y < h * scale; ++y) for (int x = 0; x < w * scale; ++x) out.write((char*)&sheet[(y / scale * w + x / scale) * 3], 3);
    printf("%s: %d pictures\n", path, (int)shots.size()); shots.clear();
  }
};
inline void startPretendCardputer() { screenCanvas.setColorDepth(4); screenCanvas.createSprite(SCREEN_WIDTH, SCREEN_HEIGHT); screenCanvas.createPalette(); buildScanlineLookup(); applyTheme(THEME_SLATE); sdCardMounted = true; }
