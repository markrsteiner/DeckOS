// PC checks for everything the tutorial shows (DeckOS/tutorial_screen.h): all words fit in the device's own fonts and don't
// touch each other, the lit key is always the one that helps, and it's always clear how to leave.
// REQUIRES: tutorial_screen.h
#include "../tools/tutorial_fonts.h"
#define GIFT_TEST
#include "tutorial_screen.h"
#include "test_support.h"
#include <algorithm>
#include <memory>
#include <string>
#include <vector>
using In = LessonInput;
static const TutorialColors C = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10 };
struct Said { std::string words; int left, right, top, bottom; };
static std::vector<Said> said;
static int width(const char* words) { return tutorialTextWidth(words, 1); }
template <class Draw> static MockCanvas record(Draw&& draw) {
  MockCanvas canvas(240, 135); said.clear();
  draw(canvas, [&](const char* words, int x, int top, int size, bool centered, uint16_t color) {
    const int wide = tutorialTextWidth(words, size), left = centered ? x - wide / 2 : x; if (words[0]) said.push_back({ words, left, left + wide, top, top + (size == 0 ? 9 : size == 1 ? 12 : 18) });
    drawTutorialText(canvas, words, x, top, size, centered, color); });
  return canvas;
}
static bool shows(const char* words) { for (const Said& s : said) if (s.words.find(words) != std::string::npos) return true; return false; }
static void checkFits(const char* where) {
  for (size_t a = 0; a < said.size(); ++a) {
    char what[160]; snprintf(what, sizeof(what), "%s: \"%s\" is on the screen", where, said[a].words.c_str()); CHECK(said[a].left >= 2 && said[a].right <= 239 && said[a].top >= 0 && said[a].bottom <= 135, what);
    for (size_t b = a + 1; b < said.size(); ++b) { snprintf(what, sizeof(what), "%s: \"%s\" and \"%s\" don't touch", where, said[a].words.c_str(), said[b].words.c_str()); CHECK(said[a].right <= said[b].left || said[b].right <= said[a].left || said[a].bottom <= said[b].top || said[b].bottom <= said[a].top, what); }
  }
}
// A line on its own, all of it shown. Big ones have to clear the face above them, small ones the picture below.
static void checkLine(const char* words, bool big, const char* where) {
  record([&](MockCanvas&, auto text) { int lines = drawSpeech(text, width, words, 999, big ? 120 : SMALL_WORDS_X, big ? BIG_WORDS_Y : SMALL_WORDS_Y, big ? BIG_WORDS_WIDTH : SMALL_WORDS_WIDTH, big, 3); char what[200]; snprintf(what, sizeof(what), "%s fits: \"%s\" (%d lines)", where, words, lines); CHECK(big ? said.front().top >= 77 && said.back().bottom <= 135 : said.back().bottom <= PROP_Y - 2, what); });
  checkFits(where); CHECK(strlen(words) <= SpeechLine::MAX_LETTERS, "short enough to say in one go"); for (const char* p = words; *p; ++p) CHECK(*p >= ' ' && *p <= '~', "plain letters only");
}

int main() {
  for (int i = 0; i < INTRO_LINE_COUNT; ++i) for (uint32_t age : { 700u, 99999u }) { SpeechLine speech; speech.set(INTRO_LINES[i], INTRO_SLOWNESS); record([&](MockCanvas& canvas, auto text) { drawIntroduction(canvas, text, width, speech, i, INTRO_LINES[i], age, 1500, C); }); checkFits("introduction"); if (i == 0 && age > 1000) CHECK(shows("Hello. Press OK to start.") && shows("OK"), "it starts by saying what to press"); if (i && age > 2000) CHECK(shows("Hold ESC:") && shows("skip"), "and it can be skipped"); }
  for (const char* line : INTRO_LINES) checkLine(line, true, "introduction"); checkLine(INTRO_LAST_LINE, true, "introduction");
  { std::string all; for (const char* line : INTRO_LINES) all += line; CHECK(all.find("ESP32") != std::string::npos && all.find("8 MB") != std::string::npos && all.find("512 KB") != std::string::npos, "what it is comes first"); }

  for (int i = 0; i < TUTORIAL_STEP_COUNT; ++i) { const bool talk = TUTORIAL_STEPS[i].kind == StepKind::Talk; if (LESSON_TEXTS[i].say[0]) checkLine(LESSON_TEXTS[i].say, talk, "lesson"); if (LESSON_TEXTS[i].reply && LESSON_TEXTS[i].reply[0]) checkLine(LESSON_TEXTS[i].reply, true, "reply");
    for (In key : { In::Letter, In::Back, In::Left }) for (int misses : { 1, 5 }) if (!talk && TUTORIAL_STEPS[i].kind != StepKind::Play) checkLine(lessonHeckle(TUTORIAL_STEPS[i], key, misses), false, "remark"); }
  for (int n = 0; n < 2; ++n) checkLine(lessonNag(n), false, "nudge"); for (const char* joke : DRUM_JOKES) checkLine(joke, false, "joke");
  { DrumGame drums; drums.start(0); uint32_t now = 0; std::vector<std::string> digs; for (int i = 0; i < 9000; ++i) { drums.update(now += 16, i % 900 < 450 && drums.phase == DrumGame::Phase::Joke ? 900 : 0, true); if (i % 40 == 0) drums.hit(i % 3, now, i % 900 < 450 ? 900 : 0); if (std::find(digs.begin(), digs.end(), drums.line) == digs.end()) digs.push_back(drums.line); } for (const char* line : { "No. No. At least wait until I finish the joke. Come on, dude.", "Okay, stop. Hands off. Just listen to the beat." }) CHECK(std::find(digs.begin(), digs.end(), line) != digs.end(), line); for (const std::string& line : digs) checkLine(line.c_str(), false, "drums"); }
  { MathGame math; math.start(3); checkLine(math.line, false, "math"); math.submit(); checkLine(math.line, false, "math"); for (int i = 0; i < 9; ++i) { math.digit('9'); math.digit('9'); math.submit(); checkLine(math.line, false, "math"); } checkLine("So close. But still wrong.", false, "math"); checkLine("Ha, that's what the comment section said too. Wrong.", false, "math"); checkLine("Correct again. Last one.", false, "math"); checkLine(math.verdict(), true, "math"); checkLine(MathGame().verdict(), true, "math"); }
  { for (int hits : { 0, SONG_NOTE_COUNT / 4, SONG_NOTE_COUNT * 6 / 10, SONG_NOTE_COUNT * 9 / 10, SONG_NOTE_COUNT }) { RhythmGame game; game.hits = hits; checkLine(game.verdict(), true, "song"); } SingMeter ear; checkLine(ear.verdict(), true, "singing"); uint32_t now = 0; ear.start(0); for (int i = 0; i < 400; ++i) { ear.feed(9000, now += 64); if (i % 40 == 39) checkLine(ear.verdict(), true, "singing"); } }

  // Every step as it's played, following the lit key
  std::unique_ptr<LiquidGlass> glass(new LiquidGlass());
  for (int index = 0; index < TUTORIAL_STEP_COUNT; ++index) for (int volume : { 0, 50, 100 }) {
    std::unique_ptr<TutorialLesson> lesson(new TutorialLesson()); lesson->glass = glass.get(); lesson->volumePercent = volume; uint32_t now = 1000; lesson->start(now, index, 5); char where[24]; snprintf(where, sizeof(where), "step %d", TUTORIAL_STEPS[index].id); const StepKind kind = TUTORIAL_STEPS[index].kind; TutorialCourse& course = lesson->course;
    auto show = [&](bool listening = true) { LessonExtras extras; extras.listening = listening; extras.microphoneWorks = listening; MockCanvas canvas = record([&](MockCanvas& c, auto text) { drawLessonScreen(c, text, width, *lesson, now, C, extras); }); checkFits(where); return canvas; };
    if (course.step().id != TUTORIAL_STEPS[index].id) continue;   // left out without a message or any singing: see below
    for (uint32_t wait : { 100u, 1500u, 3000u, 6000u }) { if (kind == StepKind::Talk) break; now += wait; lesson->update(now); show(); if (kind != StepKind::Play && kind != StepKind::Talk && !course.rewarding) CHECK(shows(LEAVE_HINT), "how to leave is on the screen"); }
    if (kind == StepKind::Talk || kind == StepKind::Play) { show(); show(false); continue; }
    for (int guard = 0; guard < 12 && !course.rewarding && !course.finished; ++guard) {
      In key = kind == StepKind::Arrows ? (In)((int)In::Left + guard % 4) : kind == StepKind::Help ? (course.progress ? In::HelpHidden : In::HelpShown) : kind == StepKind::Keys ? course.step().key : kind == StepKind::Choose && course.cursor != course.step().target ? In::Right : In::Ok;
      if (kind != StepKind::Choose) { now += 9000; MockCanvas canvas = show(); const LessonKeySpot spot = lessonKeySpot(key == In::HelpHidden ? In::HelpShown : key); const int left = kind == StepKind::Arrows || kind == StepKind::Adjust ? 12 : 22; if (kind != StepKind::Adjust) CHECK(canvas.pixel(left + spot.column * KEY_PICTURE_STEP_X + 3, PROP_Y + 6 + spot.row * KEY_PICTURE_STEP_Y + 3) == C.accent, "the key that helps is lit"); }
      CourseEvent event = lesson->press(key, 0, now); CHECK(event == CourseEvent::Progress || event == CourseEvent::StepDone || event == CourseEvent::CourseDone, "and pressing it helps"); if (!course.finished) { now += 300; show(); }
    }
    CHECK(course.rewarding || course.finished, "following the screen finishes the step");
    if (course.rewarding) { now += 5000; show(); }
  }
  for (int id : { 83, UNAIDED_HELP }) { TutorialCourse course; course.start(0, tutorialStepIndex(id)); CHECK(lessonAnswerHidden(course, 100) && !lessonAnswerHidden(course, 8000), "the last ones are a test, until they need help"); course.input(In::Letter, 200); CHECK(!lessonAnswerHidden(course, 201), "one wrong key is enough"); }
  { TutorialLesson lesson; lesson.start(0, tutorialStepIndex(62), 1); LessonExtras extras; extras.listening = true; auto draw = [&](MockCanvas& c, auto text) { drawLessonScreen(c, text, width, lesson, 100, C, extras); }; record(draw); CHECK(shows("MIC IS ON. NOTHING IS SAVED."), "it says so while the microphone is on"); extras.listening = extras.microphoneWorks = false; record(draw); CHECK(!shows("MIC IS ON") && shows("Hit OK"), "and not when it isn't, with a way on"); }
  { SingMeter ear; uint32_t now = 0; ear.start(0); LessonExtras extras; extras.listening = true; std::vector<std::string> cheers;   // everything it can shout while they sing, and when they stop
    auto look = [&](uint32_t at) { record([&](MockCanvas& c, auto text) { drawSinging(c, text, width, ear, extras, at, C); }); checkFits("singing"); if (std::find(cheers.begin(), cheers.end(), said[0].words) == cheers.end()) cheers.push_back(said[0].words); };
    look(0); for (int i = 0; i < 400 && ear.part() < 1; ++i) { ear.feed(i % 60 < 10 ? 40 : 9000, now += 64); look(now); } CHECK(cheers.size() >= 6, "it has plenty to say"); }
  {   // finding the keys, then their own singing
    TutorialLesson lesson; lesson.start(0, tutorialStepIndex(42), 1); auto look = [&](uint32_t at) { MockCanvas canvas = record([&](MockCanvas& c, auto text) { drawLessonScreen(c, text, width, lesson, at, C); }); checkFits("finding the keys"); return canvas; };
    look(200); look(9000); CHECK(shows("Find your keys. Hit each one.") && shows("A") && shows("S") && shows("K") && shows("L") && shows("LEFT THUMB"), "it says which keys and which thumbs, on one line, clear of the keyboard");
    MockCanvas before = look(9000); lesson.letterDown('a', 9000); MockCanvas after = look(9000); CHECK(before.pixel(45, 95) != C.good && after.pixel(47, 95) == C.good, "a key they found fills in"); for (char key : { 's', 'k', 'l' }) lesson.letterDown(key, 9100); look(9200); CHECK(shows("Got 'em. Here we go."), "and it says when that's all of them"); lesson.update(10100); look(10200); CHECK(!lesson.rhythm.warmingUp() && !shows("LEFT THUMB"), "then the song");
    std::vector<int8_t> memory(SongSnippet::SAMPLES); std::vector<int16_t> sound(80000); for (size_t i = 0; i < sound.size(); ++i) sound[i] = (int16_t)(9000 * sin(i * 0.1)); lesson.snippet.borrow(memory.data()); lesson.snippet.feed(sound.data(), 80000, 1);
    std::vector<uint16_t> last; int changes = 0; for (uint32_t at = 0; at < 5300; at += 90) { MockCanvas canvas = record([&](MockCanvas& c, auto text) { drawReplay(c, text, lesson.snippet, at, at, C); }); checkFits("replay"); CHECK(shows("HELL YEAH!!!"), "it's into it"); changes += canvas.pixels != last; last = canvas.pixels; } CHECK(changes > 55, "and it never stands still"); }
  for (int seed = 1; seed < 40; ++seed) for (int question = 0; question < 3; ++question) { MathGame math; math.start(seed); math.index = question; for (int wrong : { 0, 3, 5 }) { math.wrongHere = wrong; math.digit('1'); math.digit('2'); MockCanvas canvas = record([&](MockCanvas& c, auto text) { c.fill(0); drawMathProblem(c, text, math, 0, C); }); checkFits("math"); bool clear = true; for (int x = 0; x < 240; ++x) for (int y = 124; y < 135; ++y) clear = clear && canvas.pixel(x, y) == 0; CHECK(clear, "the last line stays free"); } }

  for (const TutorialQuestion& ask : TUTORIAL_QUESTIONS) { record([&](MockCanvas& c, auto text) { drawTutorialQuestion(c, text, ask, 1000, C); }); checkFits(ask.question); CHECK(shows("YES") && shows("NO") && shows("OK") && shows("ESC"), "both answers show their key"); }
  for (int card = 0; card < NERD_CARD_COUNT; ++card) { record([&](MockCanvas& c, auto text) { drawNerdCard(c, text, card, 0, C); }); checkFits(NERD_CARDS[card].title); CHECK(shows("OK:") && (shows("ESC: skip") || card + 1 == NERD_CARD_COUNT), "its keys are on the card"); }
  { int card = 0, steps = 1; while (moveNerdCard(card, In::Ok)) ++steps; CHECK_EQUAL_INT(steps, NERD_CARD_COUNT, "OK walks through every card, then out"); card = 3; CHECK(!moveNerdCard(card, In::Back), "ESC skips the rest"); CHECK(moveNerdCard(card, In::Left) && card == 2, "left goes back"); card = 0; CHECK(moveNerdCard(card, In::Left) && moveNerdCard(card, In::Other) && card == 0, "other keys do nothing"); }

  // the words come in where they'll stay: a word never starts on one line and finishes on the next
  const char* longLine = LESSON_TEXTS[0].say; SpeechLine speech; speech.set(longLine); std::vector<Said> whole; record([&](MockCanvas&, auto text) { drawSpeech(text, width, longLine, 999, 64, 11, 172, false, 3); }); whole = said;
  for (int shown = 1; shown < speech.length(); ++shown) { record([&](MockCanvas&, auto text) { drawSpeech(text, width, longLine, shown, 64, 11, 172, false, 3); }); bool steady = said.size() <= whole.size(); for (size_t i = 0; i < said.size(); ++i) steady = steady && whole[i].words.rfind(said[i].words, 0) == 0 && said[i].top == whole[i].top; CHECK(steady, "letters only ever get added"); }
  // none of it knows what day it is, or that it was wrapped up for anybody
  std::string everything; for (const char* l : INTRO_LINES) everything += l; for (const LessonText& t : LESSON_TEXTS) { everything += t.say; if (t.reply) everything += t.reply; } for (const char* j : DRUM_JOKES) everything += j; for (const NerdCard& n : NERD_CARDS) for (const char* l : n.lines) everything += l; for (const TutorialQuestion& q : TUTORIAL_QUESTIONS) { everything += q.question; everything += q.detail; }
  for (char& ch : everything) ch = (char)tolower((unsigned char)ch); for (const char* word : { "gift", "christmas", "present", "santa", "crumb", "someone thought" }) CHECK(everything.find(word) == std::string::npos, word);
  return finishTests("tutorial_screen");
}
