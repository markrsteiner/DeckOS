// =====================================================================
//  Everything the tutorial shows: the Cardputer's face and its words, the keys to press, the games, the questions and the
//  optional cards. Drawing only: tutorial_lesson.h decides what happens.
//  Drawn on the PC by ralph/tools/tutorial_preview.cpp; checked by ralph/tests/test_tutorial_screen.cpp.
//
//  `text(words, x, top, size, centered, color)` draws words in size 0 (small), 1 (body) or 2 (large).
//  `width(words)` measures them in the body size.
// =====================================================================
#pragma once
#include <stdio.h>
#include "tutorial_lesson.h"
#include "tutorial_scene.h"
#include "gift_message.h"

static constexpr const char* LEAVE_HINT = "Hold ESC to leave";

// Every yes / no question: in the tutorial, and after the first time through it.
struct TutorialQuestion { const char* question; const char* detail; };
static constexpr TutorialQuestion ASK_WIFI = { "Connect to Wi-Fi?", "I'm more fun with it, but it can wait." },
  ASK_WIFI_CHANGE = { "Change the Wi-Fi?", "One is saved already." }, ASK_PLACE = { "Where are you?", "For the weather. A ZIP code will do." },
  ASK_LEAVE = { "Leaving already?", "I'll remember where we were." }, ASK_CARRY_ON = { "Pick it back up?", "NO starts over." },
  ASK_DONE = { "Done with the tutorial?", "YES: I start at the menu from now on." };
static constexpr TutorialQuestion TUTORIAL_QUESTIONS[] = { ASK_WIFI, ASK_WIFI_CHANGE, ASK_PLACE, ASK_LEAVE, ASK_CARRY_ON, ASK_DONE };

// Where a key is on the real keyboard, and what is printed on it here.
struct LessonKeySpot { int row, column; const char* label; };
inline LessonKeySpot lessonKeySpot(LessonInput key) {
  switch (key) {
    case LessonInput::Up:     return { 2, 11, "" };
    case LessonInput::Down:   return { 3, 11, "" };
    case LessonInput::Left:   return { 3, 10, "" };
    case LessonInput::Right:  return { 3, 12, "" };
    case LessonInput::Ok:     return { 2, 13, "OK" };
    case LessonInput::Back:   return { 0, 0, "ESC" };    // DEL, at { 0, 13 }, does the same
    case LessonInput::Louder: return { 0, 12, "=" };
    case LessonInput::Softer: return { 0, 11, "-" };
    case LessonInput::HelpShown: return { 2, 0, "FN" };
    default: return { -1, -1, "" };
  }
}

template <class Canvas, class Text>
void drawLessonKeycap(Canvas& canvas, Text&& text, int left, int top, LessonInput key, bool pressed, const TutorialColors& c) {
  int push = pressed ? 2 : 0, midX = left + 17, midY = top + push + 13;
  canvas.fillRoundRect(left, top + 3, 34, 28, 5, c.dim);
  canvas.fillRoundRect(left, top + push, 34, 28, 5, c.accent);
  int dx = key == LessonInput::Right ? 1 : key == LessonInput::Left ? -1 : 0, dy = key == LessonInput::Down ? 1 : key == LessonInput::Up ? -1 : 0;
  if (dx != 0) {
    canvas.fillRect(dx > 0 ? midX - 9 : midX - 1, midY - 1, 11, 4, c.black);
    canvas.fillTriangle(midX + dx, midY - 7, midX + dx, midY + 8, midX + dx * 10, midY, c.black);
  } else if (dy) {
    canvas.fillRect(midX - 1, dy > 0 ? midY - 9 : midY, 4, 10, c.black);
    canvas.fillTriangle(midX - 7, midY + dy, midX + 8, midY + dy, midX, midY + dy * 10, c.black);
  } else {
    const char* label = lessonKeySpot(key).label;
    bool small = label[0] && label[1] && label[2];
    text(label, midX, top + push + (small ? 8 : 5), small ? 1 : 2, true, c.black);
  }
}

// 0 to 1 with a quick start and a soft stop.
inline float lessonEase(uint32_t sinceMs, uint32_t nowMs, uint32_t lengthMs) {
  uint32_t passed = nowMs - sinceMs;
  float left = passed >= lengthMs ? 0.0f : 1.0f - (float)passed / lengthMs;
  return 1.0f - left * left;
}
// Small stand-ins for the menu's icons, by place in PRACTICE_MENU.
template <class Canvas>
void drawPracticeIcon(Canvas& canvas, int which, int x, int y, int half, uint16_t line, uint16_t fill) {
  const int q = half / 2;
  if (which == 0) {          // radio
    canvas.drawLine(x - q, y - q, x + half, y - half - 2, line);
    canvas.fillRoundRect(x - half, y - q, half * 2 + 1, half + q, 2, line); canvas.fillCircle(x - q, y + q / 2, q - 1, fill); canvas.fillRect(x + q - 1, y - 1, q, 2, fill);
  } else if (which == 1) {   // a note
    canvas.fillCircle(x - q, y + q + 1, q, line); canvas.fillRect(x, y - half, 2, half + q + 1, line); canvas.fillTriangle(x + 1, y - half, x + half, y - q, x + 1, y - q + 2, line);
  } else if (which == 2) {   // a game pad
    canvas.fillRoundRect(x - half - 1, y - q, half * 2 + 3, half + 2, q, line); canvas.fillRect(x - q - 3, y, 6, 2, fill); canvas.fillRect(x - q - 1, y - 2, 2, 6, fill); canvas.fillCircle(x + q, y + 1, 2, fill);
  } else if (which == 3) {   // a clock
    canvas.fillCircle(x, y, half, line); canvas.fillCircle(x, y, half - 2, fill); canvas.fillRect(x, y - half + 4, 2, half - 4, line); canvas.fillRect(x, y, q, 2, line);
  } else {                   // a cloud
    canvas.fillCircle(x - q, y + 1, q, line); canvas.fillCircle(x + 1, y - 2, q + 1, line); canvas.fillCircle(x + q + 1, y + 2, q - 1, line); canvas.fillRect(x - q, y + 2, half + 1, q, line);
  }
}

static constexpr const char* PRACTICE_MENU[] = { "RADIO", "MUSIC", "GAMES", "CLOCK", "WEATHER" };

// `shown` letters of `words`, broken into lines as if all of it were there, so no word jumps to the next line halfway.
template <class Text, class Width>
int drawSpeech(Text&& text, Width&& width, const char* words, int shown, int x, int top, int maxWidth, bool centered, uint16_t color) {
  char line[64];
  int lines = 0, lineHeight = 15;
  for (const char* p = words; *p; ++lines) { const char* next; giftLineLength(p, maxWidth, width, next); p = next; }
  if (lines > (centered ? 3 : 4)) { lineHeight = 13; if (centered) top -= 7; }   // a long one: closer together, so it still fits
  lines = 0;
  for (const char* p = words; *p; ++lines) {
    const char* next; int length = giftLineLength(p, maxWidth, width, next);
    memcpy(line, p, length); line[length] = 0;
    int left = centered ? x - width(line) / 2 : x;   // where the whole line will be
    int visible = shown - (int)(p - words); if (visible > length) visible = length;
    if (visible > 0) { line[visible] = 0; text(line, left, top + lines * lineHeight, 1, false, color); }
    p = next;
  }
  return lines;
}

// The big face, talking: the introduction, the replies and everything it says between games.
static constexpr int BIG_FACE_Y = 45, BIG_WORDS_Y = 84, BIG_WORDS_WIDTH = 228, SMALL_WORDS_X = 64, SMALL_WORDS_Y = 11, SMALL_WORDS_WIDTH = 172, PROP_Y = 78;
template <class Canvas, class Text, class Width>
void drawTalkingFace(Canvas& canvas, Text&& text, Width&& width, const SpeechLine& speech, const char* words, uint32_t age, FaceMood mood, uint32_t nowMs, const TutorialColors& c) {
  canvas.fillRect(0, 0, 240, 135, c.background);
  const float mouth = speech.mouth(age), nod = mouth * 2;
  drawMiniCardputer(canvas, 120, BIG_FACE_Y - (int)nod, FaceSize::Big, mood, mouth, quickSine(nowMs / 7000.0f) * 0.5f, 0.1f, nowMs, c);
  drawSpeech(text, width, words, speech.lettersShown(age), 120, BIG_WORDS_Y, BIG_WORDS_WIDTH, true, c.normal);
}

// What the screen can't know from the lesson alone.
struct LessonExtras {
  bool listening = false;      // the microphone is on right now
  bool microphoneWorks = true;
};

// Sparks from behind the face when something went right.
template <class Canvas>
void drawSparks(Canvas& canvas, int x, int y, uint32_t age, const TutorialColors& c) {
  if (age > 700) return;
  const float out = lessonEase(0, age, 700);
  for (int i = 0; i < 16; ++i) {
    const float turn = i / 16.0f + 0.03f, far = 40 + (74 + i % 3 * 12) * out;
    const int sx = x + (int)(far * quickSine(turn + 0.25f)), sy = y + (int)(far * 0.55f * quickSine(turn)), size = age < 450 ? 3 : 2;
    canvas.fillRect(sx - 1, sy - 1, size, size, i % 3 == 0 ? c.accent : i % 3 == 1 ? c.good : c.info);
  }
}

// The small copy of the real menu: a turning ring, the front app big, its name below.
template <class Canvas, class Text>
void drawPracticeWheel(Canvas& canvas, Text&& text, const TutorialCourse& course, uint32_t nowMs, const TutorialColors& c) {
  const int middleX = 120, middleY = 92;
  const float turn = course.turned ? course.turned * (1.0f - lessonEase(course.lastUsefulMs, nowMs, 220)) : 0;   // the real ring turns for 220 ms too
  for (int layer = 2; layer >= 0; --layer)   // far ones first
    for (int side = layer ? -1 : 1; side <= 1; side += 2) {
      float around = (layer * side + turn) * 0.95f, depth = cosf(around);
      int which = stepMenuRing(course.cursor, 5, layer * side), half = depth > 0.9f ? 11 : depth > 0.2f ? 8 : 5;
      drawPracticeIcon(canvas, which, middleX + (int)lroundf(80 * sinf(around)), middleY + (int)lroundf(3 * depth), half, depth > 0.9f ? c.bright : depth > 0.2f ? c.dim : c.dark, c.background);
    }
  for (int side = -1; side <= 1; side += 2) {   // the brackets round the front one
    int x = middleX + side * 18, y = middleY - 12;
    canvas.fillRect(side < 0 ? x : x - 4, y, 5, 1, c.bright); canvas.fillRect(side < 0 ? x : x - 4, y + 29, 5, 1, c.bright);
    canvas.fillRect(x, y, 1, 5, c.bright); canvas.fillRect(x, y + 25, 1, 5, c.bright);
  }
  text(PRACTICE_MENU[course.cursor], middleX, middleY + 20, 0, true, c.normal);
}

// Two pretend apps to be inside of.
template <class Canvas, class Text>
void drawPracticeApp(Canvas& canvas, Text&& text, bool clock, uint32_t nowMs, const TutorialColors& c) {
  canvas.fillRoundRect(16, PROP_Y, 144, 43, 4, c.dim); canvas.fillRoundRect(18, PROP_Y + 2, 140, 39, 3, c.black);
  if (clock) { text("CLOCK", 88, PROP_Y + 5, 0, true, c.info); text((nowMs / 1000) % 2 ? "10 10" : "10:10", 88, PROP_Y + 18, 2, true, c.normal); return; }
  text("GAMES", 88, PROP_Y + 5, 0, true, c.info);
  for (int brick = 0; brick < 8; ++brick) canvas.fillRect(26 + brick * 16, PROP_Y + 17, 13, 4, brick % 2 ? c.ribbon : c.good);
  int swing = (int)((nowMs / 25) % 160); if (swing > 80) swing = 160 - swing;
  canvas.fillCircle(48 + swing, PROP_Y + 29, 2, c.paper); canvas.fillRect(37 + swing, PROP_Y + 35, 22, 3, c.accent);
}

template <class Canvas, class Text>
void drawDrumKit(Canvas& canvas, Text&& text, const DrumGame& drums, uint32_t nowMs, const TutorialColors& c) {
  static constexpr int X[3] = { 56, 120, 186 };
  static constexpr const char* NAMES[3] = { "A", "S", "L" };
  static constexpr const char* SOUNDS[3] = { "BA", "DUM", "TSS" };
  const bool listening = drums.phase == DrumGame::Phase::Waiting;
  for (int i = 0; i < 3; ++i) {
    const uint32_t since = drums.lastHitMs[i] ? nowMs - drums.lastHitMs[i] : 10000;
    const bool struck = since < 140; const int push = struck ? 2 : 0, y = PROP_Y + 18 + push;
    const uint16_t rim = struck ? c.paper : listening ? c.accent : c.dim;
    if (i < 2) {   // a drum: its side, then its skin
      const int half = i == 0 ? 24 : 27, deep = i == 0 ? 11 : 18;
      canvas.fillEllipse(X[i], y + deep, half, 7, i == 0 ? c.ribbon : c.info); canvas.fillRect(X[i] - half, y, half * 2 + 1, deep, i == 0 ? c.ribbon : c.info);
      canvas.fillEllipse(X[i], y, half, 8, rim); canvas.fillEllipse(X[i], y, half - 3, 6, struck ? c.accent : c.dark);
    } else {       // a cymbal on its stand, rocking after a hit
      const int rock = since < 500 ? (int)lroundf(4 * quickSine(since / 160.0f) * (1 - since / 500.0f)) : 0;
      canvas.fillRect(X[i] - 1, y, 3, 26, c.dim); canvas.fillTriangle(X[i], y + 18, X[i] - 11, y + 27, X[i] + 11, y + 27, c.dim);
      for (int t = 0; t < 6; ++t) canvas.drawLine(X[i] - 29 + t, y - 1 + t / 2 + rock, X[i] + 29 - t, y - 1 + t / 2 - rock, struck ? c.paper : c.accent);
      canvas.fillEllipse(X[i], y - 1, 7, 3, c.accent);
      canvas.fillRoundRect(X[i] - 8, y + 6, 17, 13, 3, rim); canvas.fillRoundRect(X[i] - 7, y + 7, 15, 11, 2, c.dark);
    }
    text(NAMES[i], X[i], i < 2 ? y - 6 : y + 6, 1, true, c.paper);
    if (struck || since < 320) text(SOUNDS[i], X[i], PROP_Y - 6, 0, true, c.accent);
  }
}

template <class Canvas, class Text>
void drawMathProblem(Canvas& canvas, Text&& text, const MathGame& math, uint32_t nowMs, const TutorialColors& c) {
  const MathQuestion& question = math.question();
  for (int i = 0; i < MathGame::QUESTIONS; ++i) canvas.fillCircle(12, PROP_Y + 1 + i * 11, 3, i < math.index ? c.good : i == math.index ? c.accent : c.dark);
  canvas.fillRoundRect(24, PROP_Y - 3, 208, 27, 5, c.dark);
  char sum[40]; snprintf(sum, sizeof(sum), "%s = %s%s", question.sum, math.typed, (nowMs / 400) % 2 || math.typed[1] ? "" : "_");
  const bool wide = strlen(question.sum) > 15;
  text(sum, wide ? 32 : 40, wide ? PROP_Y + 5 : PROP_Y + 1, wide ? 1 : 2, false, math.typed[0] ? c.paper : c.normal);
  char help[48] = "Number keys, then OK. DEL erases.";
  if (math.help() == 1) snprintf(help, sizeof(help), "Left to right. Times and divide first.");
  if (math.help() == 2) snprintf(help, sizeof(help), "Fine. It's just %s.", question.halfway);
  text(help, 120, PROP_Y + 31, 0, true, math.help() ? c.accent : c.dim);
}

// The whole screen is the glass.
template <class Canvas, class Text>
void drawLiquid(Canvas& canvas, Text&& text, const LiquidGlass& glass, bool tiltWorks, uint32_t nowMs, const TutorialColors& c) {
  canvas.fillRect(0, 0, 240, 135, c.background);
  for (int i = 0; i < glass.left(); ++i) canvas.fillCircle((int)glass.px(i), (int)glass.py(i), 7, c.dim);
  for (int i = 0; i < glass.left(); ++i) canvas.fillCircle((int)glass.px(i), (int)glass.py(i), 6, glass.speed(i) > 2.6f ? c.bright : c.info);
  for (int i = 0; i < glass.left(); i += 3) if (glass.speed(i) > 3.5f || i % 21 == 0) canvas.fillRect((int)glass.px(i) - 2, (int)glass.py(i) - 2, 2, 2, c.paper);
  if (glass.poured() > 0.2f) return;   // they've got it
  const int beat = (nowMs / 150) % 4;    // the open side is the top: this is where it goes
  for (int i = 0; i < 3; ++i) { const int x = 60 + i * 60, y = 14 - beat * 2; canvas.fillTriangle(x, y - 7, x - 7, y, x + 7, y, c.accent); }
  text(tiltWorks ? "TIP ME OVER. POUR IT ALL OUT." : "ARROWS TIP ME. POUR IT ALL OUT.", 120, 24, 0, true, c.normal);
}

// Before the song: where the four keys are, and one hit on each.
template <class Canvas, class Text, class Width>
void drawFindKeys(Canvas& canvas, Text&& text, Width&& width, const TutorialLesson& lesson, uint32_t nowMs, const TutorialColors& c) {
  static constexpr int X[4] = { 57, 99, 141, 183 }, COLUMN[4] = { 2, 3, 9, 10 }, LEFT = 57, TOP = 38, Y = 95;
  static constexpr const char* NAMES[4] = { "A", "S", "K", "L" };
  const uint16_t color[4] = { c.good, c.ribbon, c.accent, c.info };
  const RhythmGame& game = lesson.rhythm;
  const bool pulse = (nowMs / 350) % 2;
  canvas.fillRect(0, 0, 240, 135, c.background);
  if (game.allFound()) text("Got 'em. Here we go.", 120, 12, 1, true, c.normal);
  else drawSpeech(text, width, lesson.words(), lesson.speech.lettersShown(lesson.lineAge(nowMs)), 120, 12, 232, true, c.normal);
  drawKeyboardPicture(canvas, LEFT, TOP, -1, -1, false, c);
  for (int lane = 0; lane < 4; ++lane) {
    const bool found = game.found(lane);
    lightKeyInPicture(canvas, LEFT, TOP, 2, COLUMN[lane], color[lane], pulse && !found);
    const int r = found ? 16 : pulse ? 17 : 15;
    canvas.fillCircle(X[lane], Y, r, color[lane]);
    if (!found) canvas.fillCircle(X[lane], Y, r - 3, c.background);
    text(NAMES[lane], X[lane], Y - 8, 2, true, found ? c.black : color[lane]);
  }
  text("LEFT THUMB", 78, 120, 0, true, c.info); text("RIGHT THUMB", 162, 120, 0, true, c.info);
}

// Four strings running towards you. Far notes are small and slow, near ones big and fast.
template <class Canvas, class Text>
void drawRhythm(Canvas& canvas, Text&& text, const RhythmGame& game, uint32_t nowMs, const TutorialColors& c) {
  static constexpr int LANE_X[4] = { 57, 99, 141, 183 }, FAR_Y = 10, LINE_Y = 106;
  static constexpr const char* NAMES[4] = { "A", "S", "K", "L" };
  const uint16_t laneColor[4] = { c.good, c.ribbon, c.accent, c.info };
  auto near = [](float along) { return along <= 0 ? 0.0f : along * (0.32f + 0.68f * along); };   // 0 far .. 1 on the line
  auto laneAt = [&](int lane, float n) { return 120 + (int)lroundf((LANE_X[lane] - 120) * (0.3f + 0.7f * n)); };
  auto yAt = [&](float n) { return FAR_Y + (int)lroundf((LINE_Y - FAR_Y) * n); };
  const int ms = game.songMs(nowMs);
  canvas.fillRect(0, 0, 240, 135, c.background);
  canvas.fillTriangle(120 - 32, FAR_Y, 120 + 32, FAR_Y, 24, 120, c.dark); canvas.fillTriangle(120 + 32, FAR_Y, 24, 120, 216, 120, c.dark);
  for (int beat = ms / (SONG_EIGHTH_MS * 2); beat < ms / (SONG_EIGHTH_MS * 2) + 5; ++beat) {   // the frets go past on the beat
    float along = 1 - (float)(beat * SONG_EIGHTH_MS * 2 - ms) / RhythmGame::FALL_MS;
    if (along <= 0 || along > 1) continue;
    const int y = yAt(near(along)), half = 28 + (int)(68 * near(along)); canvas.fillRect(120 - half, y, half * 2, 1, c.dim);
  }
  for (int lane = 0; lane < 4; ++lane) {
    canvas.drawLine(laneAt(lane, 0), FAR_Y, LANE_X[lane], LINE_Y, c.dim);
    const uint32_t since = game.lastHitMs[lane] ? nowMs - game.lastHitMs[lane] : 10000;
    canvas.fillEllipse(LANE_X[lane], LINE_Y, 18, 9, c.dim); canvas.fillEllipse(LANE_X[lane], LINE_Y, 15, 7, since < 160 ? laneColor[lane] : c.background);
    if (since < 260) for (int k = 0; k < 7; ++k) canvas.fillRect(LANE_X[lane] - 18 + k * 6, LINE_Y - 8 - (int)(since / 7) - (k * 5) % 9, 2, 5, laneColor[lane]);   // flames
    text(NAMES[lane], LANE_X[lane], LINE_Y + 13, 1, true, laneColor[lane]);
  }
  for (int i = SONG_NOTE_COUNT - 1; i >= 0; --i) {
    if (game.marks[i] == RhythmGame::Hit || game.marks[i] == RhythmGame::Clean) continue;
    const float along = 1 - (float)(songNoteMs(i) - ms) / RhythmGame::FALL_MS;
    if (along <= 0 || along > 1.12f) continue;
    const float n = near(along); const int lane = SONG_NOTES[i].lane, x = laneAt(lane, n), y = yAt(n), wide = 5 + (int)(10 * n), tall = 2 + (int)(5 * n);
    canvas.fillEllipse(x, y + 1, wide, tall, c.black); canvas.fillEllipse(x, y, wide, tall, game.marks[i] == RhythmGame::Missed ? c.dim : laneColor[lane]);
    canvas.fillEllipse(x, y - 1, wide / 2, tall / 2, game.marks[i] == RhythmGame::Missed ? c.dark : c.paper);
  }
  const float beat = ms > 0 ? 1 - (ms % (SONG_EIGHTH_MS * 2)) / (float)(SONG_EIGHTH_MS * 2) : 0;   // its head goes with the music
  drawMiniCardputer(canvas, 32, 26 + (int)(beat * 4), FaceSize::Small, game.streak >= 4 ? FaceMood::Pleased : FaceMood::Smug, 0, 0.7f, 0.4f, nowMs, c);
  char words[16];
  if (ms < SONG_COUNT_IN_MS) { int count = ms / (SONG_EIGHTH_MS * 2) + 1; snprintf(words, sizeof(words), "%d", count > 4 ? 4 : count); text(words, 120, 40, 2, true, c.paper); }
  if (game.streak >= 3) { snprintf(words, sizeof(words), "%d", game.streak); text(words, 212, 14, 2, true, c.accent); text("IN A ROW", 212, 34, 0, true, c.info); }
}

template <class Canvas, class Text, class Width>
void drawSinging(Canvas& canvas, Text&& text, Width&& width, const SingMeter& ear, const LessonExtras& extras, uint32_t nowMs, const TutorialColors& c) {
  canvas.fillRect(0, 0, 240, 135, c.background);
  const bool deaf = !extras.microphoneWorks;
  const char* headline = deaf ? "My mic isn't working. Crap." : ear.cheer(nowMs);
  const bool small = width(headline) * 3 / 2 > 225;   // in big letters, if they fit
  text(headline, 120, small ? 9 : 6, small ? 1 : 2, true, deaf ? c.accent : c.normal);
  for (int i = 0; i < SingMeter::BARS; ++i) {   // the newest in the middle, moving out to both sides
    const int tall = 1 + ear.bar(i) * 34 / 255, left = 120 - 3 - i * 6, right = 120 - 3 + i * 6;
    const uint16_t color = i < 7 ? c.accent : i < 14 ? c.good : c.info;
    if (left >= 2) canvas.fillRect(left, 66 - tall, 5, tall * 2, color);
    if (right <= 233) canvas.fillRect(right, 66 - tall, 5, tall * 2, color);
  }
  if (deaf) { drawSpeech(text, width, "Hit OK. We'll tell everyone you were great.", 999, 120, 103, 220, true, c.info); return; }
  canvas.fillRoundRect(20, 106, 200, 9, 4, c.dark);
  const int done = (int)(200 * ear.part()); if (done > 8) canvas.fillRoundRect(20, 106, done, 9, 4, c.good);
  text(extras.listening ? "MIC IS ON. NOTHING IS SAVED. OK: STOP" : "Warming up...", 120, 122, 0, true, c.info);
}

// Their own singing comes back, and it loves every second of it.
template <class Canvas, class Text>
void drawReplay(Canvas& canvas, Text&& text, const SongSnippet& snippet, uint32_t passedMs, uint32_t nowMs, const TutorialColors& c) {
  static constexpr uint32_t BEAT_MS = 430;
  const int beat = (int)(passedMs / BEAT_MS); const float along = (passedMs % BEAT_MS) / (float)BEAT_MS, side = beat % 2 ? 1.0f : -1.0f;
  const uint16_t lights[4] = { c.ribbon, c.accent, c.good, c.info };
  canvas.fillRect(0, 0, 240, 135, c.background);
  for (int i = 0; i < 4; ++i) {   // stage lights, swinging
    const int from = 30 + i * 60, to = 120 + (i * 2 - 3) * 34 + (int)(26 * quickSine(nowMs / 1700.0f + i * 0.25f));
    canvas.fillTriangle(from, 0, to - 17, 106, to + 17, 106, c.dark);
    canvas.fillCircle(from, 2, 5, lights[(i + beat) % 4]);
  }
  for (int i = 0; i < 6; ++i) {   // notes floating up on both sides
    const int life = (int)((nowMs / 14 + i * 37) % 110), x = (i % 2 ? 196 : 26) + (i / 2) * 9 + (int)(5 * quickSine(life / 40.0f)), y = 104 - life;
    if (y < 10) continue;
    canvas.fillCircle(x, y, 3, lights[i % 4]); canvas.fillRect(x + 2, y - 9, 2, 9, lights[i % 4]); canvas.fillRect(x + 2, y - 9, 6, 3, lights[i % 4]);
  }
  drawSparks(canvas, 120, 56, passedMs % (BEAT_MS * 2), c);
  const float hop = quickSine(along * 0.5f);   // up and down once a beat, leaning left, then right
  drawMiniCardputer(canvas, 120 + (int)(side * 12 * hop), 66 - (int)(15 * hop), FaceSize::Big, FaceMood::Pleased, 0.15f + 0.85f * snippet.level(passedMs), side * 0.8f, -0.3f, nowMs, c);
  text("HELL YEAH!!!", 120, 111 - (along < 0.25f ? 3 : 0), 2, true, lights[beat % 4]);
}

inline bool lessonAnswerHidden(const TutorialCourse& course, uint32_t nowMs) { return (course.step().id == 83 || course.step().id == UNAIDED_HELP) && !course.needsHint(nowMs) && course.progress == 0; }

// The step's own picture, under the words.
template <class Canvas, class Text, class Width>
void drawLessonProp(Canvas& canvas, Text&& text, Width&& width, const TutorialLesson& lesson, uint32_t nowMs, const TutorialColors& c) {
  const TutorialCourse& course = lesson.course; const TutorialStep& step = course.step();
  const bool pulse = course.needsHint(nowMs) && (nowMs / 500) % 2;
  if (step.game == LessonGame::Drums) return drawDrumKit(canvas, text, lesson.drums, nowMs, c);
  if (step.game == LessonGame::Math) return drawMathProblem(canvas, text, lesson.math, nowMs, c);
  if (step.kind == StepKind::Choose) return drawPracticeWheel(canvas, text, course, nowMs, c);
  if (lessonAnswerHidden(course, nowMs)) {
    drawPracticeApp(canvas, text, step.id == UNAIDED_HELP, nowMs, c);
    canvas.fillRoundRect(186, PROP_Y + 9, 34, 28, 5, c.dark); canvas.fillRoundRect(186, PROP_Y + 6, 34, 28, 5, c.dim); text("?", 203, PROP_Y + 11, 2, true, c.normal);
    return;
  }
  const int left = step.kind == StepKind::Arrows || step.kind == StepKind::Adjust ? 12 : 22, top = PROP_Y + 6;
  if (step.kind == StepKind::Arrows) {
    drawKeyboardPicture(canvas, left, top, -1, -1, false, c);
    for (int i = 0; i < 4; ++i) {
      const LessonInput key = (LessonInput)((int)LessonInput::Left + i); const LessonKeySpot spot = lessonKeySpot(key); const bool pressed = course.progress >> i & 1;
      lightKeyInPicture(canvas, left, top, spot.row, spot.column, pressed ? c.good : c.accent, pulse && !pressed);
      static constexpr int DX[4] = { -1, 1, 0, 0 }, DY[4] = { 0, 0, -1, 1 };
      const int x = 190 + DX[i] * 24, y = PROP_Y + 23 + DY[i] * 12, r = pressed ? 9 : 8;
      canvas.fillTriangle(x + DX[i] * r - DY[i] * r, y + DY[i] * r - DX[i] * r, x + DX[i] * r + DY[i] * r, y + DY[i] * r + DX[i] * r, x - DX[i] * r / 2, y - DY[i] * r / 2, c.background);
      if (DX[i]) canvas.fillTriangle(x + DX[i] * r, y, x - DX[i] * 4, y - r, x - DX[i] * 4, y + r, pressed ? c.good : c.accent);
      else canvas.fillTriangle(x, y + DY[i] * r, x - r, y - DY[i] * 3, x + r, y - DY[i] * 3, pressed ? c.good : c.accent);
    }
    return;
  }
  if (step.kind == StepKind::Adjust) {
    drawKeyboardPicture(canvas, left, top, 0, 11, pulse, c); lightKeyInPicture(canvas, left, top, 0, 12, c.accent, pulse);
    for (int bar = 0; bar < 10; ++bar) canvas.fillRect(152 + bar * 8, PROP_Y + 34 - bar * 3, 6, 6 + bar * 3, bar * 10 < lesson.volumePercent ? c.good : c.dark);
    if (!lesson.volumePercent) text("OFF", 166, PROP_Y + 8, 0, true, c.accent);
    return;
  }
  const LessonInput key = step.kind == StepKind::Help ? LessonInput::HelpShown : step.key; const LessonKeySpot spot = lessonKeySpot(key);
  drawKeyboardPicture(canvas, left, top, spot.row, spot.column, pulse, c);
  drawLessonKeycap(canvas, text, 176, top, key, pulse || (step.kind == StepKind::Help && course.progress), c);
}

template <class Canvas, class Text, class Width>
void drawLessonScreen(Canvas& canvas, Text&& text, Width&& width, const TutorialLesson& lesson, uint32_t nowMs, const TutorialColors& c, const LessonExtras& extras = LessonExtras()) {
  const TutorialCourse& course = lesson.course; const TutorialStep& step = course.step();
  if (course.playing(LessonGame::Liquid) && lesson.glass) return drawLiquid(canvas, text, *lesson.glass, lesson.tilt.works(nowMs), nowMs, c);
  if (course.playing(LessonGame::Rhythm) && lesson.rhythm.warmingUp()) return drawFindKeys(canvas, text, width, lesson, nowMs, c);
  if (course.playing(LessonGame::Replay)) return drawReplay(canvas, text, lesson.snippet, nowMs - lesson.replayStartMs(), nowMs, c);
  if (course.playing(LessonGame::Rhythm)) return drawRhythm(canvas, text, lesson.rhythm, nowMs, c);
  if (course.playing(LessonGame::Sing)) return drawSinging(canvas, text, width, lesson.ear, extras, nowMs, c);
  const uint32_t age = lesson.lineAge(nowMs);
  if (course.rewarding || step.kind == StepKind::Talk) {
    drawTalkingFace(canvas, text, width, lesson.speech, lesson.words(), age, course.rewarding && !lesson.speech.mouth(age) ? FaceMood::Pleased : FaceMood::Smug, nowMs, c);
    if (course.rewarding) drawSparks(canvas, 120, BIG_FACE_Y, nowMs - course.sinceMs, c);
  } else {
    canvas.fillRect(0, 0, 240, 135, c.background);
    float lookX = 0.4f, lookY = 0.7f;   // down at the keys
    if (step.kind == StepKind::Choose) lookX = course.turned * 0.9f;
    drawMiniCardputer(canvas, 32, 34, FaceSize::Small, lesson.heckling ? FaceMood::Unimpressed : step.game != LessonGame::None ? FaceMood::Focused : FaceMood::Smug, lesson.speech.mouth(age), lookX, lookY, nowMs, c);
    drawSpeech(text, width, lesson.words(), lesson.speech.lettersShown(age), SMALL_WORDS_X, SMALL_WORDS_Y, SMALL_WORDS_WIDTH, false, lesson.heckling ? c.accent : c.normal);
    drawLessonProp(canvas, text, width, lesson, nowMs, c);
    text(LEAVE_HINT, 120, 125, 0, true, c.dim);
  }
  canvas.fillRect(8, 2, 224, 3, c.dark);
  canvas.fillRect(8, 2, 224 * (course.stepIndex + (course.rewarding ? 1 : 0)) / TUTORIAL_STEP_COUNT, 3, c.good);
}

// ---------------------------------------------------------------- what it's made of: the cards after the last lesson, easy to skip
struct NerdCard { const char* title; const char* lines[3]; };
static constexpr NerdCard NERD_CARDS[] = {
  { "My brain", { "An ESP32-S3. A computer on a", "chip: two cores, 240 million", "ticks a second." } },
  { "My memory", { "8 MB to keep things, 512 KB", "to think with. We went to the", "moon with less, so no excuses." } },
  { "My senses", { "Keys, a screen, a speaker, a", "mic, Wi-Fi, Bluetooth, and the", "invisible light in TV remotes." } },
  { "Updates by Wi-Fi", { "I can update without a cable.", "It's called OTA, for \"over the", "air\". It's in the SETTINGS." } },
  { "Other systems fit", { "You can load other people's", "systems from a web browser.", "You'll be back." } },
  { "Make your own", { "You can write my apps. A tool", "called git keeps every old", "version, so go break things." } },
  { "How I was made", { "Claude Code, Codex, Google", "Antigravity, and a man with an", "unintelligible purpose." } },
};
static constexpr int NERD_CARD_COUNT = sizeof(NERD_CARDS) / sizeof(NERD_CARDS[0]);

// OK or right: next. Left: back. ESC or DEL: skip the rest. False when it's time to go.
inline bool moveNerdCard(int& card, LessonInput key) {
  if (key == LessonInput::Ok || key == LessonInput::Right) return ++card < NERD_CARD_COUNT;
  if (key == LessonInput::Back) return false;
  if (key == LessonInput::Left && card > 0) --card;
  return true;
}

template <class Canvas, class Text>
void drawNerdCard(Canvas& canvas, Text&& text, int card, uint32_t nowMs, const TutorialColors& c) {
  const NerdCard& words = NERD_CARDS[card];
  canvas.fillRect(0, 0, 240, 135, c.background);
  for (int i = 0; i < NERD_CARD_COUNT; ++i) canvas.fillRoundRect(8 + i * 32, 4, 28, 4, 1, i <= card ? c.info : c.dark);
  drawMiniCardputer(canvas, 35, 32, FaceSize::Small, FaceMood::Smug, 0, 0.6f, 0.5f, nowMs, c);
  text(words.title, 70, 22, 2, false, c.bright);
  for (int line = 0; line < 3; ++line) text(words.lines[line], 14, 56 + line * 17, 1, false, c.normal);
  canvas.fillRect(8, 113, 224, 1, c.dim);
  text(card + 1 < NERD_CARD_COUNT ? "OK: next     ESC: skip" : "OK: done", 120, 121, 0, true, c.info);
}

// A yes / no question with its keys in plain sight.
template <class Canvas, class Text>
void drawTutorialQuestion(Canvas& canvas, Text&& text, const TutorialQuestion& ask, uint32_t nowMs, const TutorialColors& c) {
  canvas.fillRect(0, 0, 240, 135, c.background);
  text(ask.question, 120, 14, 2, true, c.normal);
  text(ask.detail, 120, 38, 0, true, c.info);
  drawMiniCardputer(canvas, 120, 84, FaceSize::Big, FaceMood::Smug, 0, quickSine(nowMs / 5000.0f), 0.1f, nowMs, c);
  drawLessonKeycap(canvas, text, 16, 62, LessonInput::Ok, false, c);
  drawLessonKeycap(canvas, text, 190, 62, LessonInput::Back, false, c);
  text("YES", 33, 98, 1, true, c.good);
  text("NO", 207, 98, 1, true, c.normal);
  text("OK: far right. ESC: top left corner.", 120, 122, 0, true, c.dim);
}

// The introduction. The first line waits for OK, so it also shows where that is.
template <class Canvas, class Text, class Width>
void drawIntroduction(Canvas& canvas, Text&& text, Width&& width, const SpeechLine& speech, int line, const char* words, uint32_t age, uint32_t nowMs, const TutorialColors& c) {
  if (line == 0) {
    canvas.fillRect(0, 0, 240, 135, c.background);
    drawMiniCardputer(canvas, 120, 38, FaceSize::Big, FaceMood::Smug, speech.mouth(age), 0.3f, 0.5f, nowMs, c);
    drawSpeech(text, width, words, speech.lettersShown(age), 120, 78, BIG_WORDS_WIDTH, true, c.normal);
    drawKeyboardPicture(canvas, 22, 96, 2, 13, (nowMs / 500) % 2, c);
    drawLessonKeycap(canvas, text, 176, 95, LessonInput::Ok, (nowMs / 500) % 2, c);
    return;
  }
  drawTalkingFace(canvas, text, width, speech, words, age, FaceMood::Smug, nowMs, c);
  if (age > 1500) { text("OK: next", 6, 4, 0, false, c.dim); text("Hold ESC:", 204, 4, 0, true, c.dim); text("skip", 204, 15, 0, true, c.dim); }   // either side of it
}

// ---------------------------------------------------------------- a personal message (gift_message.h)
// `width(words)` measures the message font. Long messages turn pages with OK; `page` counts from 0.
template <class Canvas, class Text, class Width>
void drawGiftCard(Canvas& canvas, Text&& text, Width&& width, const GiftMessage& gift, int page, const TutorialColors& c) {
  canvas.fillRect(0, 0, 240, 135, c.background);
  canvas.fillRoundRect(6, 6, 228, 104, 5, c.paper);
  canvas.fillRect(6, 10, 228, 2, c.ribbon);
  char line[64];
  auto named = [&](const char* before, const char* name, int top) {   // one line, shortened with ... if it has to be
    int start = (int)strlen(before), length = (int)strlen(name); memcpy(line, before, start);
    memcpy(line + start, name, length + 1);
    while (width(line) > GIFT_TEXT_WIDTH && length > 1) { --length; strcpy(line + start + length, "..."); }
    text(line, 13, top, 1, false, c.ribbon);
  };
  if (gift.to[0]) named("To ", gift.to, 17);
  const int perPage = giftLinesPerPage(gift), pages = giftPageCount(gift, width);
  const char* p = gift.body;
  for (int row = 0; *p && row < (page + 1) * perPage; ++row) {
    const char* next; int length = giftLineLength(p, GIFT_TEXT_WIDTH, width, next);
    if (row >= page * perPage) { memcpy(line, p, length); line[length] = 0; text(line, 13, giftFirstLineY(gift) + (row - page * perPage) * GIFT_LINE_HEIGHT, 1, false, c.black); }
    p = next;
  }
  if (gift.from[0]) named("From ", gift.from, 94);
  text(page + 1 < pages ? "OK: read on" : "OK: done", 120, 113, 0, true, c.info);
  text(LEAVE_HINT, 120, 125, 0, true, c.dim);
}
