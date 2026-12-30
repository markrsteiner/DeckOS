// =====================================================================
//  The tutorial's pictures: the little Cardputer that does the talking, and its keyboard. Drawing only, no hardware, so the PC can test them
//  (ralph/tests/test_tutorial_scene.cpp) and draw them (ralph/tools/tutorial_preview.cpp).
// =====================================================================
#pragma once
#include <math.h>
#include <stdint.h>

struct TutorialColors { uint16_t background, dark, dim, normal, bright, accent, info, good, ribbon, black, paper; };

// The character is a little Cardputer: its screen is its face, with two eyes and a mouth that is a sound level, and its keys
// flicker while it talks.
enum class FaceMood : uint8_t { Smug, Pleased, Unimpressed, Focused };
static constexpr int FACE_MOOD_COUNT = 4;
enum class FaceSize : uint8_t { Small, Big };   // 54 x 38 and 104 x 70 pixels

// `mouth` 0 (shut) to 1. lookX and lookY, -1 to 1, are where it is looking.
template <class Canvas>
void drawMiniCardputer(Canvas& canvas, int centerX, int centerY, FaceSize size, FaceMood mood, float mouth, float lookX, float lookY, uint32_t timeMs, const TutorialColors& c) {
  struct Shape { int width, height, corner, screenLeft, screenTop, screenWidth, screenHeight, keysLeft, keysTop, keyStepX, keyStepY, keyWidth, keyHeight, eyeApart, eyeWidth, eyeHeight, eyeY, pupil, mouthY, bar, tall; };
  static constexpr Shape SMALL = { 54, 38, 4, 8, 3, 38, 20, 6, 25, 3, 3, 2, 2, 9, 5, 4, 7, 1, 15, 2, 3 };
  static constexpr Shape BIG = { 104, 70, 7, 16, 5, 72, 36, 10, 45, 6, 5, 5, 4, 17, 10, 8, 14, 3, 28, 4, 5 };
  const Shape& s = size == FaceSize::Big ? BIG : SMALL;
  const int left = centerX - s.width / 2, top = centerY - s.height / 2;
  // the case, with a darker lower edge
  canvas.fillRoundRect(left, top + 2, s.width, s.height, s.corner, c.dim);
  canvas.fillRoundRect(left, top, s.width, s.height, s.corner, c.paper);
  // speaker holes on one side of the screen, an orange stripe on the other
  for (int hole = 0; hole < 3; ++hole) canvas.fillRect(left + s.screenLeft / 2 - s.pupil / 2, top + s.screenTop + 3 + hole * (s.keyStepY + 1), s.pupil, s.pupil, c.dim);
  canvas.fillRect(left + s.screenLeft + s.screenWidth + (s.width - s.screenLeft - s.screenWidth) / 2 - 1, top + s.screenTop + 3, s.keyWidth, s.screenHeight - 6, c.accent);
  // its keys, a few of them lit while it talks
  for (int row = 0; row < 4; ++row)
    for (int column = 0; column < 14; ++column) {
      const uint32_t roll = (timeMs / 90 * 2654435761u ^ (uint32_t)(row * 14 + column + 1) * 40503u) >> 7;
      const bool lit = (mouth > 0.02f && roll % 11 == 0) || (row == 2 && column == 13);   // OK is always orange
      canvas.fillRect(left + s.keysLeft + column * s.keyStepX, top + s.keysTop + row * s.keyStepY, s.keyWidth, s.keyHeight, lit ? c.accent : c.dim);
    }
  // the screen
  const int faceLeft = left + s.screenLeft, faceTop = top + s.screenTop, middle = faceLeft + s.screenWidth / 2;
  canvas.fillRoundRect(faceLeft, faceTop, s.screenWidth, s.screenHeight, 3, c.black);
  const bool blink = timeMs % 4300 < 110 || (timeMs % 9100 > 260 && timeMs % 9100 < 360);
  const int eyeY = faceTop + s.eyeY;
  for (int side = -1; side <= 1; side += 2) {
    const int x = middle + side * s.eyeApart;
    if (blink) { canvas.fillRect(x - s.eyeWidth, eyeY, s.eyeWidth * 2 + 1, 2, c.bright); continue; }
    canvas.fillRoundRect(x - s.eyeWidth, eyeY - s.eyeHeight, s.eyeWidth * 2 + 1, s.eyeHeight * 2 + 1, s.pupil + 1, c.bright);
    const int pupilX = x + (int)lroundf(lookX * s.eyeWidth * 0.5f), pupilY = eyeY + 1 + (int)lroundf(lookY * s.eyeHeight * 0.35f);
    canvas.fillRect(pupilX - s.pupil, pupilY - s.pupil, s.pupil * 2 + 1, s.pupil * 2 + 1, c.black);
    if (size == FaceSize::Big) canvas.fillRect(pupilX - 1, pupilY - 2, 2, 2, c.paper);
    // the lids are most of its personality: one low and one lifted, both up, or both half shut. In eighths of an eye
    int inner = 0, outer = 0;   // how far down the lid is, at the nose and at the edge
    switch (mood) {
      case FaceMood::Smug:        inner = side < 0 ? 6 : 1; outer = side < 0 ? 5 : 0; break;
      case FaceMood::Pleased:     break;
      case FaceMood::Unimpressed: inner = 7; outer = 7; break;
      case FaceMood::Focused:     inner = 6; outer = 0; break;
    }
    const int lidTop = eyeY - s.eyeHeight, noseX = x - side * s.eyeWidth, edgeX = x + side * s.eyeWidth;
    auto down = [&](int part) { return lidTop - 1 + part * (s.eyeHeight + 1) / 8; };
    if (inner || outer) { canvas.fillTriangle(noseX, lidTop - 1, edgeX, lidTop - 1, noseX, down(inner), c.black); canvas.fillTriangle(edgeX, lidTop - 1, noseX, down(inner), edgeX, down(outer), c.black); }
    if (mood == FaceMood::Pleased) canvas.fillRect(x - s.eyeWidth, eyeY + s.eyeHeight - s.pupil, s.eyeWidth * 2 + 1, s.pupil + 1, c.black);   // the cheeks push up
  }
  const int mouthY = faceTop + s.mouthY;
  if (mouth > 0.02f) {
    for (int i = -4; i <= 4; ++i) {
      const float shape = 1 - fabsf((float)i) / 5.5f, wobble = 0.65f + 0.35f * sinf(timeMs * 0.021f + i * 1.9f);
      const int tall = (int)lroundf(s.tall * mouth * shape * wobble);
      canvas.fillRect(middle + i * s.bar - (s.bar - 1) / 2, mouthY - tall, s.bar - 1, tall * 2 + 1, c.accent);
    }
  } else {   // shut, with one corner up
    const int reach = s.bar * 4, lift = mood == FaceMood::Unimpressed ? 0 : s.tall - 1;
    for (int thick = 0; thick < (size == FaceSize::Big ? 2 : 1); ++thick) {
      canvas.drawLine(middle - reach, mouthY - (mood == FaceMood::Pleased ? lift : 0) + thick, middle - reach / 3, mouthY + thick, c.accent);
      canvas.drawLine(middle - reach / 3, mouthY + thick, middle + reach / 3, mouthY + thick, c.accent);
      canvas.drawLine(middle + reach / 3, mouthY + thick, middle + reach, mouthY - lift + thick, c.accent);
    }
  }
}

// The Cardputer's own 4 x 14 keys, with one lit. Rows and columns count from 0.
static constexpr int KEY_PICTURE_COLUMNS = 14, KEY_PICTURE_ROWS = 4, KEY_PICTURE_STEP_X = 9, KEY_PICTURE_STEP_Y = 8;
template <class Canvas>
void lightKeyInPicture(Canvas& canvas, int left, int top, int row, int column, uint16_t color, bool pulse) {
  if (row < 0 || column < 0) return;   // nothing lit
  int x = left + column * KEY_PICTURE_STEP_X, y = top + row * KEY_PICTURE_STEP_Y, grow = pulse ? 2 : 1;
  canvas.fillRect(x - grow, y - grow, 8 + grow * 2, 7 + grow * 2, color);
}
template <class Canvas>
void drawKeyboardPicture(Canvas& canvas, int left, int top, int litRow, int litColumn, bool pulse, const TutorialColors& c) {
  canvas.fillRoundRect(left - 3, top - 3, KEY_PICTURE_COLUMNS * KEY_PICTURE_STEP_X + 5, KEY_PICTURE_ROWS * KEY_PICTURE_STEP_Y + 5, 3, c.dark);
  for (int row = 0; row < KEY_PICTURE_ROWS; ++row)
    for (int column = 0; column < KEY_PICTURE_COLUMNS; ++column)
      canvas.fillRect(left + column * KEY_PICTURE_STEP_X, top + row * KEY_PICTURE_STEP_Y, 8, 7, c.dim);
  lightKeyInPicture(canvas, left, top, litRow, litColumn, c.accent, pulse);
}
