// PC checks for the tutorial's face and keyboard picture (DeckOS/tutorial_scene.h).
// REQUIRES: tutorial_scene.h
#include "../tools/tutorial_fonts.h"
#include "tutorial_scene.h"
#include "test_support.h"
#include <vector>
static const TutorialColors C = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10 };
static MockCanvas face(FaceMood mood, float mouth, uint32_t now, FaceSize size = FaceSize::Big, float lookX = 0) { MockCanvas canvas(240, 135); canvas.fill(0); drawMiniCardputer(canvas, 120, 60, size, mood, mouth, lookX, 0, now, C); return canvas; }
static int count(const MockCanvas& canvas, uint16_t color) { int n = 0; for (uint16_t p : canvas.pixels) n += p == color; return n; }

int main() {
  const uint32_t AWAKE = 1500;
  std::vector<MockCanvas> moods; for (int m = 0; m < FACE_MOOD_COUNT; ++m) moods.push_back(face((FaceMood)m, 0, AWAKE));
  for (int a = 0; a < FACE_MOOD_COUNT; ++a) for (int b = a + 1; b < FACE_MOOD_COUNT; ++b) { int differs = 0; for (size_t i = 0; i < moods[a].pixels.size(); ++i) differs += moods[a].pixels[i] != moods[b].pixels[i]; CHECK(differs > 20, "each mood looks different"); }
  CHECK(count(moods[2], 4) < count(moods[0], 4), "unimpressed: heavier lids"); CHECK(count(face(FaceMood::Smug, 1, AWAKE), 5) > count(face(FaceMood::Smug, 0.3f, AWAKE), 5), "the mouth opens with the voice");
  { MockCanvas canvas = moods[0]; int left = 0, right = 0; for (int y = 0; y < 135; ++y) for (int x = 0; x < 240; ++x) if (canvas.pixel(x, y) == 4) (x < 120 ? left : right)++; CHECK(right > left + 20, "one eyebrow up: that's his whole attitude"); }
  auto pupil = [](const MockCanvas& canvas) { int sum = 0, n = 0; for (int y = 0; y < 135; ++y) for (int x = 0; x < 240; ++x) if (y < 52 && canvas.pixel(x, y) == 10 && x > 85 && x < 155 && y > 32) { sum += x; ++n; } return n ? sum / n : 0; };
  CHECK(pupil(face(FaceMood::Smug, 0, AWAKE, FaceSize::Big, 1)) > pupil(face(FaceMood::Smug, 0, AWAKE, FaceSize::Big, -1)) + 8, "he looks where he should");
  bool blinked = false; for (uint32_t t = 0; t < 12000; t += 20) { MockCanvas canvas = face(FaceMood::Smug, 0, t, FaceSize::Small); blinked = blinked || count(canvas, 4) < 50; for (int y = 0; y < 135; ++y) for (int x = 0; x < 240; ++x) if (canvas.pixel(x, y) != 0 && (x < 93 || x > 147 || y < 41 || y > 81)) { CHECK(false, "the small face stays in its place"); y = 135; break; } }
  CHECK(blinked, "he blinks");
  MockCanvas keys(240, 135); keys.fill(0); drawKeyboardPicture(keys, 22, 84, 2, 13, false, C); CHECK(keys.pixel(22 + 13 * KEY_PICTURE_STEP_X + 3, 84 + 2 * KEY_PICTURE_STEP_Y + 3) == 5, "the right key is lit"); CHECK(count(keys, 5) < 120, "and only that one");
  MockCanvas none(240, 135); none.fill(0); drawKeyboardPicture(none, 22, 84, -1, -1, false, C); CHECK(count(none, 5) == 0, "or none");
  return finishTests("tutorial_scene");
}
