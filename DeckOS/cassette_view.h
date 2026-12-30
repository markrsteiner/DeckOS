// =====================================================================
//  Cassette drawing for the podcast and recorder players: two hubs with
//  rotating spokes, tape packs that grow and shrink with progress, the tape
//  path past the head. Primitives only, no sprite.
// =====================================================================
#pragma once
#include "core.h"
#include "audio_output.h"
#include "tape_playback.h"
#include "cassette_reels.h"

constexpr int CASSETTE_LEFT = 4, CASSETTE_TOP = 45, CASSETTE_WIDTH = 140, CASSETTE_HEIGHT = 74;
constexpr int CASSETTE_SIDE_LEFT = CASSETTE_LEFT + CASSETTE_WIDTH + 4;   // scope and times go right of the shell

struct CassetteDeck {
  CassetteReels reels;
  uint32_t last_frame_ms = 0;

  // tape: -1 rewind, 0 normal, +1 wind. rolling is false when paused, loading or done.
  // played_fraction < 0 means the length is unknown (a stream): the packs sit at half.
  void update(float played_fraction, bool rolling, int8_t tape) {
    uint32_t now = millis();
    float elapsed_seconds = last_frame_ms ? (now - last_frame_ms) / 1000.0f : 0.0f;
    last_frame_ms = now;
    if (elapsed_seconds > 0.25f) elapsed_seconds = 0.25f;   // after a stall, don't jump
    float speed_multiplier = 0.0f;
    if (rolling) {
      uint32_t held_ms = now - audioTapePressedAt.load();
      speed_multiplier = tape > 0 ? (float)forwardTapeSpeedAt(held_ms) / TAPE_ONE * 3.0f :
                         tape < 0 ? -(float)reverseTapeSpeedAt(held_ms) / TAPE_ONE * 3.0f : 1.0f;
    }
    reels.advance(elapsed_seconds, played_fraction < 0 ? 0.5f : played_fraction, speed_multiplier);
  }

  // white sprocket hub: a ring with six teeth pointing in, turning with the reel
  void drawHub(int center_x, int center_y, float angle) {
    screenCanvas.fillCircle(center_x, center_y, 7, theme.bright);
    screenCanvas.fillCircle(center_x, center_y, 5, theme.dark);
    for (int tooth = 0; tooth < 6; ++tooth) {
      float a = angle + tooth * 1.0471976f, dx = cosf(a), dy = sinf(a);
      int outer_x = center_x + (int)lroundf(dx * 5), outer_y = center_y + (int)lroundf(dy * 5);
      int inner_x = center_x + (int)lroundf(dx * 3), inner_y = center_y + (int)lroundf(dy * 3);
      screenCanvas.drawLine(outer_x, outer_y, inner_x, inner_y, theme.bright);
      screenCanvas.drawLine(outer_x + (dy > 0 ? 1 : 0), outer_y + (dx > 0 ? 0 : 1), inner_x, inner_y, theme.bright);
    }
  }

  // wound tape: a solid pack with two faint wind rings
  void drawPack(int center_x, int center_y, float pack_radius) {
    int radius = (int)(pack_radius + 0.5f);
    screenCanvas.fillCircle(center_x, center_y, radius, theme.dim);
    if (radius > 11) screenCanvas.drawCircle(center_x, center_y, radius - 3, theme.dark);
    if (radius > 15) screenCanvas.drawCircle(center_x, center_y, radius - 7, theme.dark);
  }

  void draw(float played_fraction) {
    float f = played_fraction < 0 ? 0.5f : played_fraction;
    const int x = CASSETTE_LEFT, y = CASSETTE_TOP, w = CASSETTE_WIDTH, h = CASSETTE_HEIGHT;
    // shell
    screenCanvas.fillRoundRect(x, y, w, h, 6, theme.dark);
    screenCanvas.drawRoundRect(x, y, w, h, 6, theme.dim);
    // label sticker with a side tag and two retro stripes
    const int label_left = x + 7, label_top = y + 4, label_width = w - 14, label_height = 47;
    screenCanvas.fillRoundRect(label_left, label_top, label_width, label_height, 3, theme.normal);
    screenCanvas.fillRect(label_left, label_top + 33, label_width, 3, theme.accent);
    screenCanvas.fillRect(label_left, label_top + 37, label_width, 3, theme.info);
    screenCanvas.fillRoundRect(label_left + 3, label_top + 2, 11, 11, 2, theme.dark);
    screenCanvas.setFont(FONT_SMALL);
    screenCanvas.setTextDatum(middle_center);
    screenCanvas.setTextColor(theme.normal);
    screenCanvas.drawString("A", label_left + 9, label_top + 8);
    screenCanvas.setTextDatum(middle_left);
    screenCanvas.setTextColor(theme.dark);
    screenCanvas.drawString("DeckOS", label_left + 18, label_top + 8);
    screenCanvas.setTextDatum(middle_right);
    screenCanvas.drawString("C-90", label_left + label_width - 4, label_top + 8);
    // window cut into the label: the tape packs show through it
    const int window_left = label_left + 14, window_top = label_top + 14, window_width = label_width - 28, window_height = 17;
    const int center_y = window_top + window_height / 2, left_x = window_left + 20, right_x = window_left + window_width - 20;
    screenCanvas.fillRoundRect(window_left - 2, window_top - 2, window_width + 4, window_height + 4, 4, theme.dark);
    screenCanvas.fillRoundRect(window_left, window_top, window_width, window_height, 3, theme.background);
    screenCanvas.setClipRect(window_left, window_top, window_width, window_height);
    drawPack(left_x, center_y, reels.supplyRadius(f));
    drawPack(right_x, center_y, reels.takeupRadius(f));
    screenCanvas.clearClipRect();
    drawHub(left_x, center_y, reels.supply_reel_angle);
    drawHub(right_x, center_y, reels.takeup_reel_angle);
    // head area: trapezoid with guide holes, the tape running past the pressure pad
    const int head_top = y + h - 19, bottom = y + h - 1;
    screenCanvas.fillTriangle(x + 26, bottom, x + 34, head_top, x + 34, bottom, theme.dark);
    screenCanvas.drawLine(x + 26, bottom, x + 34, head_top, theme.dim);
    screenCanvas.drawLine(x + 34, head_top, x + w - 35, head_top, theme.dim);
    screenCanvas.drawLine(x + w - 35, head_top, x + w - 27, bottom, theme.dim);
    screenCanvas.fillRect(x + 40, head_top + 5, 5, 5, theme.background);
    screenCanvas.fillRect(x + w - 45, head_top + 5, 5, 5, theme.background);
    screenCanvas.fillRect(x + w / 2 - 5, head_top + 4, 10, 4, theme.bright);       // pressure pad
    screenCanvas.drawFastHLine(x + 30, bottom - 5, w - 60, theme.dim);             // tape
    // screws
    screenCanvas.fillCircle(x + 4, y + h - 5, 1, theme.dim);
    screenCanvas.fillCircle(x + w - 5, y + h - 5, 1, theme.dim);
    screenCanvas.fillCircle(x + w / 2, y + 2, 1, theme.dim);
  }
};
