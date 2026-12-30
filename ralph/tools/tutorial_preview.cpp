// Plays the tutorial on the PC and draws what it shows into a PNG, with the device's own fonts and theme colors. It can also
// write what the Cardputer sounds like.
//   build (Developer Command Prompt): cl /nologo /O2 /EHsc /std:c++17 /I DeckOS ralph\tools\tutorial_preview.cpp
//   run:  tutorial_preview.exe pictures out.png [theme 0-4] [pixel scale]
//         tutorial_preview.exe voice out.wav "What it says."
//         tutorial_preview.exe song out.wav          the backing, with every note hit
//         tutorial_preview.exe rimshot out.wav
#include <algorithm>
#include <functional>
#include <stdio.h>
#include <string.h>
#include "tutorial_fonts.h"
#define GIFT_TEST   // never a real message in a picture
#define main groceryPreviewMain   // reuse its PNG writer
#include "grocery_icon_preview.cpp"
#undef main
#include "tutorial_screen.h"

// GREEN, AMBER, BLUE, WHITE, SLATE, from core.h applyTheme(), in TutorialColors order
static const uint8_t THEMES[5][11][3] = {
  { {0,0,0}, {8,48,24}, {40,150,80}, {190,255,210}, {60,255,130}, {255,190,40}, {90,215,255}, {80,255,120}, {255,70,60}, {0,0,0}, {248,249,252} },
  { {0,0,0}, {60,36,8}, {160,110,40}, {255,225,170}, {255,190,60}, {255,255,120}, {100,220,255}, {80,255,120}, {255,70,60}, {0,0,0}, {248,249,252} },
  { {0,0,0}, {10,36,64}, {60,120,170}, {200,235,255}, {100,210,255}, {255,190,60}, {160,255,200}, {80,255,120}, {255,70,60}, {0,0,0}, {248,249,252} },
  { {0,0,0}, {40,40,40}, {130,130,125}, {220,220,210}, {240,240,230}, {255,190,60}, {100,210,255}, {80,255,120}, {255,70,60}, {0,0,0}, {248,249,252} },
  { {12,16,26}, {28,36,54}, {104,118,144}, {238,242,248}, {98,192,255}, {255,172,100}, {96,224,204}, {82,228,144}, {255,92,92}, {0,0,0}, {248,249,252} } };
static const TutorialColors COLORS = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10 };

static bool writeWav(const char* path, const std::vector<int16_t>& sound) {
  FILE* file = fopen(path, "wb"); if (!file) return false;
  uint32_t bytes = (uint32_t)sound.size() * 2, whole = bytes + 36, sixteen = 16, rate = VOICE_RATE, perSecond = rate * 2; uint16_t pcm = 1, one = 1, two = 2, bits = 16;
  fwrite("RIFF", 1, 4, file); fwrite(&whole, 4, 1, file); fwrite("WAVEfmt ", 1, 8, file); fwrite(&sixteen, 4, 1, file); fwrite(&pcm, 2, 1, file); fwrite(&one, 2, 1, file);
  fwrite(&rate, 4, 1, file); fwrite(&perSecond, 4, 1, file); fwrite(&two, 2, 1, file); fwrite(&bits, 2, 1, file); fwrite("data", 1, 4, file); fwrite(&bytes, 4, 1, file);
  fwrite(sound.data(), 2, sound.size(), file); fclose(file); return true;
}
static void mix(std::vector<int16_t>& into, float atMs, const std::vector<int8_t>& hit, int count) {
  size_t from = (size_t)(atMs * VOICE_RATE / 1000);
  for (int i = 0; i < count && from + i < into.size(); ++i) { int v = into[from + i] + hit[i] * 110; into[from + i] = (int16_t)std::max(-32767, std::min(32767, v)); }
}

int main(int argc, char** argv) {
  if (argc < 3) { printf("say what to make: pictures, voice, song or rimshot, and a file name\n"); return 1; }
  std::vector<int8_t> hit(16000);
  if (!strcmp(argv[1], "voice")) {
    SpeechLine line; line.set(argc > 3 ? argv[3] : INTRO_LINES[1], INTRO_SLOWNESS);
    std::vector<int16_t> sound((line.durationMs() + 300) * VOICE_RATE / 1000); WahVoice voice; voice.reset();
    for (size_t at = 0; at < sound.size(); at += 512) voice.render(line, at * 1000.0f / VOICE_RATE, sound.data() + at, (int)std::min<size_t>(512, sound.size() - at));
    return writeWav(argv[2], sound) ? 0 : 1;
  }
  if (!strcmp(argv[1], "song")) {
    std::vector<int16_t> sound((size_t)SONG_LENGTH_MS * VOICE_RATE / 1000); SongBacking song;
    for (size_t at = 0; at < sound.size(); at += 512) song.render(at * 1000.0f / VOICE_RATE, sound.data() + at, (int)std::min<size_t>(512, sound.size() - at));
    for (int i = 0; i < SONG_NOTE_COUNT; ++i) mix(sound, (float)songNoteMs(i), hit, renderPluck(songNoteHz(i), 0.45f, hit.data(), (int)hit.size()));
    return writeWav(argv[2], sound) ? 0 : 1;
  }
  if (!strcmp(argv[1], "rimshot")) {
    std::vector<int16_t> sound(VOICE_RATE * 2);
    mix(sound, 200, hit, renderDrum(DrumSound::Snare, hit.data(), 16000)); mix(sound, 352, hit, renderDrum(DrumSound::Tom, hit.data(), 16000)); mix(sound, 648, hit, renderDrum(DrumSound::Cymbal, hit.data(), 16000));
    return writeWav(argv[2], sound) ? 0 : 1;
  }

  const int theme = argc > 3 ? atoi(argv[3]) : 4, scale = argc > 4 ? atoi(argv[4]) : 1, across = 4;
  std::vector<std::vector<uint16_t>> shots;
  auto width = [](const char* words) { return tutorialTextWidth(words, 1); };
  auto shot = [&](const std::function<void(MockCanvas&)>& draw) { MockCanvas canvas(240, 135); draw(canvas); shots.push_back(canvas.pixels); };
  auto words = [](MockCanvas& canvas) { return [&canvas](const char* w, int x, int top, int size, bool centered, uint16_t color) { drawTutorialText(canvas, w, x, top, size, centered, color); }; };
  for (int line : { 0, 1, 3, INTRO_LINE_COUNT - 1 }) shot([&](MockCanvas& canvas) { SpeechLine speech; speech.set(INTRO_LINES[line], INTRO_SLOWNESS); drawIntroduction(canvas, words(canvas), width, speech, line, INTRO_LINES[line], line == 1 ? 2600u : 9000u, 1000, COLORS); });
  shot([&](MockCanvas& canvas) { drawTutorialQuestion(canvas, words(canvas), ASK_WIFI, 1000, COLORS); });

  TutorialLesson lesson; LiquidGlass glass; lesson.glass = &glass;
  uint32_t now = 1000; lesson.volumePercent = 60; lesson.start(now, 0, 7);
  auto show = [&] { shot([&](MockCanvas& canvas) { LessonExtras extras; extras.listening = true; drawLessonScreen(canvas, words(canvas), width, lesson, now, COLORS, extras); }); };
  float pullX = 0, pullY = 1;
  auto run = [&](uint32_t ms) { for (uint32_t end = now + ms; now < end; now += 16) { lesson.tilt.feed(-pullX, pullY, 0.3f + (now / 16 % 2) * 0.001f, now, false); lesson.update(now); } };
  auto press = [&](LessonInput key, char letter = 0) { lesson.press(key, letter, now); };
  auto jump = [&](int id) { TutorialLesson fresh; lesson = fresh; lesson.glass = &glass; lesson.volumePercent = 60; lesson.start(now, tutorialStepIndex(id), 7); };
  run(1500); show(); press(LessonInput::Left); press(LessonInput::Up); run(4000); show(); press(LessonInput::Ok); run(3500); show(); press(LessonInput::Right); press(LessonInput::Down); run(300); show();
  jump(13); run(5000); show(); jump(21); run(6000); show();
  jump(32); run(1200); show(); pullX = 0.8f; pullY = -0.3f; run(450); show(); run(900); show(); run(1100); show(); pullX = 0; pullY = 1; run(500); show();
  jump(42); run(2600); show(); lesson.letterDown('a', now); lesson.letterDown('k', now); run(400); show(); lesson.letterDown('s', now); lesson.letterDown('l', now); run(1900); show();
  for (int i = 0; i < 14; ++i) { while (lesson.rhythm.songMs(now) < songNoteMs(i)) run(16); if (i != 5) lesson.letterDown(SONG_KEYS[SONG_NOTES[i].lane], now); if (i == 3 || i == 13) { run(64); show(); } }
  jump(52); run(1150); show(); run(5500); show(); lesson.letterDown('a', now); run(180); lesson.letterDown('s', now); run(30); show(); run(300); lesson.letterDown('l', now); run(900); show();
  jump(52); while (lesson.drums.phase != DrumGame::Phase::Waiting) run(16); lesson.letterDown('l', now); run(3000); show();
  jump(61); run(8000); show(); jump(62); for (int i = 0; i < 110; ++i) { run(64); lesson.heard(i % 40 < 8 && i > 30 ? 100 : 2500 + 9000 * (i * 7919 % 13) / 13, now); } show();
  jump(72); run(3000); show(); press(LessonInput::Digit, '1'); press(LessonInput::Ok); run(3500); show(); press(LessonInput::Digit, '1'); press(LessonInput::Digit, '9'); press(LessonInput::Ok); run(3500); press(LessonInput::Digit, '3'); show();
  jump(81); run(6000); press(LessonInput::Right); run(60); show(); jump(82); run(6000); show(); jump(83); run(3000); show(); jump(85); run(5000); show(); jump(86); run(8000); show(); jump(87); run(7000); show(); jump(88); run(7000); show(); jump(89); run(7000); show(); jump(90); run(7000); show(); jump(SPECS_STEP); run(7000); show();
  { std::vector<int8_t> memory(SongSnippet::SAMPLES); std::vector<int16_t> sound(80000); for (size_t i = 0; i < sound.size(); ++i) sound[i] = (int16_t)(9000 * sinf(i * 0.1f) * sinf(i * 0.0004f)); SongSnippet snippet; snippet.borrow(memory.data()); snippet.feed(sound.data(), 80000, 1);
    for (uint32_t at : { 1500u, 1950u, 2500u, 3300u }) shot([&](MockCanvas& canvas) { drawReplay(canvas, words(canvas), snippet, at, at, COLORS); }); }
  for (int card : { 0, 6 }) shot([&](MockCanvas& canvas) { drawNerdCard(canvas, words(canvas), card, 1000, COLORS); });
  shot([&](MockCanvas& canvas) { GiftMessage gift; gift.set("Sam", "Alex", "You always fix everyone's things. Here is one that works already."); drawGiftCard(canvas, words(canvas), width, gift, 0, COLORS); });

  const int down = ((int)shots.size() + across - 1) / across, gw = 244, gh = 139;
  std::vector<uint8_t> out((size_t)across * gw * scale * down * gh * scale * 3, 90);
  for (size_t cell = 0; cell < shots.size(); ++cell)
    for (int y = 0; y < 135 * scale; ++y) for (int x = 0; x < 240 * scale; ++x)
      memcpy(&out[((cell / across * gh * scale + y) * across * gw * scale + cell % across * gw * scale + x) * 3], THEMES[theme][shots[cell][(size_t)(y / scale) * 240 + x / scale]], 3);
  printf("%d pictures\n", (int)shots.size());
  return writePng(argv[2], across * gw * scale, down * gh * scale, out) ? 0 : 1;
}
