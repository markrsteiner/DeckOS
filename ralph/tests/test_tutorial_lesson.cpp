// The whole tutorial, played from start to finish on the PC (DeckOS/tutorial_lesson.h): by somebody who does as asked, with
// and without a tilt sensor or microphone, then by a few hundred random hands with recorded seeds, power cuts included.
// REQUIRES: tutorial_lesson.h
#include "tutorial_lesson.h"
#include "test_support.h"
#include <memory>
#include <random>
#include <set>
#include <string>
#include <vector>
using In = LessonInput;

struct Player {
  std::unique_ptr<TutorialLesson> lesson { new TutorialLesson() }; std::unique_ptr<LiquidGlass> glass { new LiquidGlass() };
  TutorialPlace place; uint32_t now = 5000; float x = 0, y = 1; bool sensor = true, voice = true; int stepsSeen = 0; std::set<std::string> said;
  void start(int index = 0, bool withGlass = true, bool message = false) { lesson.reset(new TutorialLesson()); lesson->glass = withGlass ? glass.get() : nullptr; lesson->start(now, index, now, message); }
  TutorialCourse& course() { return lesson->course; }
  void note(CourseEvent event) { updateTutorialPlace(place, course(), event); }
  void press(In key, char letter = 0) { note(lesson->press(key, letter, now)); }
  void frame(uint32_t ms = 25) {
    now += ms; if (sensor) lesson->tilt.feed(-x, y, 0.4f + (now / 25 % 2) * 0.001f, now, course().step().id < 30);
    if (lesson->wantsMicrophone() && voice) note(lesson->heard(5000, now));
    note(lesson->update(now)); said.insert(lesson->words()); int n; while (lesson->takeSound(n) != LessonSound::None) {}
  }
  void sayAll() { while (lesson->leftToSay(now) && !course().finished) frame(); }
  void wait(uint32_t ms) { for (uint32_t end = now + ms; now < end;) frame(); }
};

// Does what the screen asks, the way somebody who has never seen it would. Returns the seconds it took, or 0 if it got stuck.
static int playThrough(Player& p) {
  const uint32_t from = p.now;
  while (!p.course().finished) {
    if (p.now - from > 900000) return 0;
    const int id = p.course().step().id; TutorialLesson& l = *p.lesson; p.x = 0; p.y = 1;
    if (p.course().rewarding || p.course().step().kind == StepKind::Talk) { p.frame(); continue; }
    if (l.leftToSay(p.now) && p.course().step().kind != StepKind::Play) { p.frame(); continue; }   // reads first
    switch (id) {
      case 11: for (In key : { In::Left, In::Right, In::Up, In::Down }) { p.wait(500); p.press(key); } break;
      case 12: case MESSAGE_STEP: p.wait(700); p.press(In::Ok); break;
      case 13: case 83: p.wait(700); p.press(In::Back); break;
      case 21: p.press(In::Louder); p.wait(500); p.press(In::Ok); break;
      case 32: if (p.sensor) { p.x = 0.9f; p.y = -0.4f; p.frame(); } else { p.press(In::Right); p.wait(1500); } break;
      case 42: if (l.rhythm.warmingUp()) { for (char key : { 'l', 'a', 'k', 's' }) { p.wait(400); l.letterDown(key, p.now); } p.wait(1000); break; } for (int i = 0; i < SONG_NOTE_COUNT; ++i) if (l.rhythm.marks[i] == RhythmGame::Coming && l.rhythm.songMs(p.now) >= songNoteMs(i)) l.letterDown(SONG_KEYS[SONG_NOTES[i].lane], p.now); p.frame(16); break;
      case 52: if (l.drums.phase == DrumGame::Phase::Waiting && !l.drums.count) { p.wait(300); for (char key : { 'a', 's', 'l' }) { l.letterDown(key, p.now); p.wait(200); } } else p.frame(); break;
      case ASK_TO_LISTEN: p.wait(500); p.press(In::Ok); break;
      case 62: if (p.voice) p.frame(); else { p.wait(4000); if (p.course().playing(LessonGame::Sing)) p.press(In::Ok); } break;
      case 72: { char digits[4]; snprintf(digits, sizeof(digits), "%d", l.math.question().answer); p.wait(1500); for (char* d = digits; *d; ++d) p.press(In::Digit, *d); p.press(In::Ok); break; }
      case 81: case 84: if (p.course().cursor != p.course().step().target) { p.wait(400); p.press(In::Right); } else p.press(In::Ok); break;
      case 82: case UNAIDED_HELP: p.wait(600); p.press(In::HelpShown); p.wait(900); p.press(In::HelpHidden); break;
      default: p.wait(900); p.press(In::Ok); break;
    }
  }
  return (int)((p.now - from) / 1000);
}

int main() {
  for (int way = 0; way < 5; ++way) {   // everything works; no sensor; no microphone; no memory for the water; with a message
    Player p; p.sensor = way != 1; p.voice = way != 2; p.start(0, way != 3, way == 4); int seconds = playThrough(p); char what[100];
    snprintf(what, sizeof(what), "way %d: finished in %d s", way, seconds); CHECK(seconds > 60, what); CHECK(seconds < 360, "and it doesn't drag on"); CHECK(p.place.finishedOnce && !p.place.isPartWay(), "and that's saved"); printf("  %s\n", what);
    CHECK(p.said.count("Wow, you didn't even miss one? Maybe you should be playing IRL not just on here, just sayin'.") == 1 && p.said.count("Three for three. You know ball.") == 1, "he noticed how well they played"); CHECK(p.said.count("Very quiet. Critics say it was brave.") == (way == 2), "and never praises singing he didn't hear");
  }
  for (int index = 0; index < TUTORIAL_STEP_COUNT; ++index) { Player p; p.place.stepIndex = index; p.start(unpackTutorialPlace(packTutorialPlace(p.place)).stepIndex); CHECK(playThrough(p) > 0, "from every saved place there's a way to the end"); }

  {   // saying no to the microphone
    Player p; p.start(tutorialStepIndex(ASK_TO_LISTEN)); p.wait(500); p.press(In::Back); CHECK(!strcmp(p.lesson->words(), "Aw, nuts. That's fine, I can move on."), "no is answered"); bool listened = false; for (int i = 0; i < 600; ++i) { p.frame(); listened = listened || p.lesson->wantsMicrophone(); } CHECK(!listened && p.course().step().id >= 71, "and the microphone stays off"); }
  {   // the first press fills in the words, the second moves on
    Player p; p.start(tutorialStepIndex(31)); const std::string whole = p.lesson->words(); p.wait(200); CHECK(p.lesson->talksAloud() && p.lesson->speech.lettersShown(p.lesson->lineAge(p.now)) < (int)whole.size(), "it takes its time"); p.press(In::Ok);
    CHECK(p.course().step().id == 31 && p.lesson->speech.lettersShown(p.lesson->lineAge(p.now)) == (int)whole.size() && !p.lesson->talksAloud(), "one press: all of it, and he's quiet"); p.wait(100); CHECK(p.course().step().id == 31, "with time to read it"); p.press(In::Ok); CHECK(p.course().step().id == 32, "two: on we go, however quick");
    p.start(tutorialStepIndex(41)); p.wait(200); p.press(In::Ok); const int needed = (int)p.lesson->speech.durationMs() + 1300; p.wait(needed - 600); CHECK(p.course().step().id == 41, "left alone it stays as long as it would have"); p.wait(700); CHECK(p.course().step().id == 42, "and then moves on by itself");
    p.start(tutorialStepIndex(41)); p.sayAll(); p.press(In::Ok); CHECK(p.course().step().id == 42, "once he's finished, one press is enough");
    p.start(tutorialStepIndex(12)); p.wait(100); p.press(In::Ok); CHECK(p.course().rewarding, "where OK is the answer it counts at once"); p.press(In::Ok); CHECK(p.course().rewarding && !p.lesson->talksAloud(), "his reply fills in too"); p.press(In::Ok); CHECK(p.course().step().id == 13, "then the next one");
    p.start(0); p.wait(100); p.press(In::Ok); CHECK(!p.lesson->heckling && !p.lesson->talksAloud(), "too early isn't a mistake"); p.press(In::Ok); CHECK(p.lesson->heckling, "after that it is");
    p.start(tutorialStepIndex(81)); p.wait(100); p.press(In::Ok); CHECK(!p.lesson->heckling, "nor on the wheel"); p.start(tutorialStepIndex(81)); p.press(In::Right); p.press(In::Right); p.press(In::Ok); CHECK(p.course().rewarding, "but the right app opens at once"); }
  {   // singing, and hearing it back
    std::vector<int8_t> memory(SongSnippet::SAMPLES); std::vector<int16_t> block(1024);
    for (int way = 0; way < 4; ++way) {   // all of it; stops early; sound off; no memory
      Player p; p.voice = false; p.start(tutorialStepIndex(SING_STEP)); TutorialLesson& l = *p.lesson; l.volumePercent = way == 2 ? 0 : 60; l.snippet.borrow(way == 3 ? nullptr : memory.data()); int kept = 0;
      for (int i = 0; i < 400 && p.course().playing(LessonGame::Sing); ++i) { p.now += 64; for (int k = 0; k < 1024; ++k) block[k] = (int16_t)(6000 * sin((i * 1024 + k) * 0.08)); if (l.keepsSinging(p.now)) { CHECK(l.ear.part() >= 0.3f, "nothing is kept before the good part"); l.snippet.feed(block.data(), 1024, 1); ++kept; } p.note(l.heard(6000, p.now)); if (way == 1 && l.ear.part() > 0.33f) p.press(In::Ok); }
      CHECK(p.course().rewarding && p.course().hasSnippet == (way == 0) && l.needsSnippet() == (way == 0), "it plays back when there's enough of it and it can be heard"); if (way == 0) CHECK(l.snippet.lengthMs() == 5000 && kept < 90, "five seconds");
      p.sayAll(); p.press(In::Ok); CHECK(p.course().step().id == (way == 0 ? BEFORE_REPLAY : AFTER_SINGING), "or it's never mentioned"); if (way) continue;
      while (!p.course().playing(LessonGame::Replay)) p.frame(); CHECK(l.needsSnippet(), "still there"); const uint32_t from = p.now; while (p.course().playing(LessonGame::Replay)) p.frame(); CHECK(p.now - from >= 5200 && p.now - from <= 5500, "all of it is played"); CHECK(!l.needsSnippet(), "and then it has to go");
      p.wait(6000); CHECK(p.course().step().id == AFTER_SINGING || p.course().step().id == 72, "on to the math"); }
    Player p; p.start(tutorialStepIndex(SING_STEP)); TutorialLesson& l = *p.lesson; l.course.hasSnippet = true; l.snippet.borrow(memory.data()); l.snippet.feed(block.data(), 1024, 1); p.note(l.course.input(In::Won, p.now)); p.course().update(p.now + 9000, true); p.course().update(p.now + 9001, true); CHECK(p.course().playing(LessonGame::Replay), "playing"); p.press(In::Ok); CHECK(p.course().rewarding, "OK stops it"); }
  {   // the microphone only ever belongs to the singing
    for (int i = 0; i < TUTORIAL_STEP_COUNT; ++i) { Player p; p.start(i); CHECK(p.lesson->wantsMicrophone() == (TUTORIAL_STEPS[i].id == 62), "only the singing listens"); } }
  {   // wrong keys: a dig, then the instruction comes back
    Player p; p.start(tutorialStepIndex(12)); p.wait(3000); const std::string ask = p.lesson->words(); p.press(In::Letter, 'q'); CHECK(p.lesson->heckling && ask != p.lesson->words(), "a wrong key gets a remark"); p.wait(12000); CHECK(!p.lesson->heckling && ask == p.lesson->words(), "then what to do is back on the screen"); }
  {   // left alone, he says two things and then shuts up, with the instruction on the screen
    Player p; p.start(0); const std::string ask = p.lesson->words(); std::set<uint16_t> lines; p.wait(120000); uint16_t number = p.lesson->lineNumber(); p.wait(600000); CHECK(number == p.lesson->lineNumber() && ask == p.lesson->words(), "he doesn't talk to an empty room forever"); CHECK(p.said.size() == 3, "two nudges in all"); CHECK(p.course().stepIndex == 0, "and waiting changes nothing"); }
  {   // math: nobody gets past him with wrong answers
    Player p; p.start(tutorialStepIndex(72)); for (int i = 0; i < 100; ++i) { p.press(In::Digit, '0'); p.press(In::Ok); p.wait(200); } CHECK(p.course().step().id == 72 && !p.course().rewarding && p.lesson->math.index == 0, "a hundred wrong answers don't work"); CHECK(playThrough(p) > 0 && p.said.count("Hey, mistakes were made, but you got there."), "the right ones do"); }
  {   // coming back from "Leaving already?" starts the step's game again
    Player p; p.start(tutorialStepIndex(42)); p.wait(9000); p.lesson->resumed(p.now); CHECK(p.lesson->rhythm.warmingUp() && p.lesson->rhythm.songMs(p.now) == 0 && p.course().playing(LessonGame::Rhythm), "the song starts over"); CHECK(playThrough(p) > 0, "and can be finished"); }

  // Random hands: mashing, waiting, wobbling, power cuts. Then somebody sensible takes over, and must be able to finish.
  int finished = 0; const int sessions = 250;
  for (int seed = 1; seed <= sessions; ++seed) {
    std::mt19937 dice(seed); Player p; p.sensor = dice() % 3; p.voice = dice() % 2; p.now = dice(); p.start(dice() % TUTORIAL_STEP_COUNT); bool sane = true;
    for (int i = 0; i < 1200 && !p.course().finished; ++i) {
      const int roll = dice() % 100; p.x = (int)(dice() % 300) / 100.0f - 1.5f; p.y = (int)(dice() % 300) / 100.0f - 1.5f;
      if (roll < 45) p.press((In)(1 + dice() % ((int)In::HelpHidden)), (char)(dice() % 2 ? '0' + dice() % 10 : 'a' + dice() % 26));
      else if (roll < 65) p.lesson->letterDown((char)('a' + dice() % 26), p.now);
      else if (roll < 66) { p.place = unpackTutorialPlace(packTutorialPlace(p.place)); p.start(p.place.stepIndex); }   // the power went
      else if (roll < 67) p.lesson->resumed(p.now); else p.frame(dice() % 10 ? 16 + dice() % 60 : dice() % 20000);
      sane = sane && p.course().stepIndex < TUTORIAL_STEP_COUNT && p.lesson->words() && p.lesson->speech.length() <= SpeechLine::MAX_LETTERS;
    }
    if (!sane) { printf("FAIL seed %d\n", seed); CHECK(false, "random play stays sane"); }
    if (p.course().finished || playThrough(p)) ++finished; else printf("FAIL seed %d got stuck at step %d\n", seed, p.course().step().id);
  }
  CHECK_EQUAL_INT(finished, sessions, "whatever they did, it can still be finished");
  return finishTests("tutorial_lesson");
}
