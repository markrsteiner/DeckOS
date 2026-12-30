// PC checks for the tutorial's rules (DeckOS/tutorial_course.h): fresh presses only, one step at a time, a way through and a
// way back in, and saved progress that survives anything.
// REQUIRES: tutorial_course.h
#include "tutorial_course.h"
#include "test_support.h"
#include <random>
using In = LessonInput;

static KeySample down(In key, int held = 1, bool repeat = false) { KeySample s; s.key = key; s.keysDown = (uint8_t)held; s.isRepeat = repeat; return s; }
static TutorialCourse at(int id, bool message = false) { TutorialCourse c; c.start(0, tutorialStepIndex(id), message); return c; }

int main() {
  {   // one press, then nothing until every key is up
    FreshPressGate gate;
    CHECK(gate.accept(down(In::Ok)) == In::None, "a key held since before doesn't count");
    CHECK(gate.accept(KeySample()) == In::None && gate.accept(down(In::Ok)) == In::Ok, "the first fresh press does");
    CHECK(gate.accept(down(In::Ok, 1, true)) == In::None && gate.accept(down(In::Right)) == In::None, "a held key, a repeat or a second key doesn't");
    gate.accept(KeySample()); CHECK(gate.accept(down(In::Right, 2)) == In::None, "two at once answer nothing");
    gate.accept(KeySample()); KeySample wake = down(In::Ok); wake.screenWasOff = true;
    CHECK(gate.accept(wake) == In::None && gate.accept(down(In::Ok)) == In::None, "the press that woke the screen isn't an answer");
  }
  for (int i = 1; i < TUTORIAL_STEP_COUNT; ++i) CHECK(TUTORIAL_STEPS[i].id > TUTORIAL_STEPS[i - 1].id, "step ids go up, so a removed one can be found again");
  CHECK(TUTORIAL_STEP_COUNT <= 29, "it stays short");   // 29 with hearing their singing back, which the owner asked for

  {   // the four arrows, any order, and only arrows
    TutorialCourse c = at(11);
    CHECK(c.input(In::Up, 1) == CourseEvent::Progress && c.input(In::Up, 2) == CourseEvent::Progress && c.progress == 4, "the same arrow twice counts once");
    CHECK(c.input(In::Ok, 3) == CourseEvent::Miss && c.misses == 1 && c.progress == 4, "a wrong key takes nothing away");
    c.input(In::Left, 4); c.input(In::Right, 5); CHECK(!c.rewarding, "three aren't four");
    CHECK(c.input(In::Down, 6) == CourseEvent::StepDone && c.rewarding, "the fourth finishes it");
    CHECK(c.input(In::Ok, 100) == CourseEvent::None, "a quick second press doesn't skip the reply");
    CHECK(c.update(200, false) == CourseEvent::None && c.update(300, true) == CourseEvent::NextStep && c.step().id == 12, "it moves on when it has finished talking");
  }
  { TutorialCourse c = at(12); CHECK(c.input(In::Letter, 1) == CourseEvent::Miss && c.input(In::Ok, 2) == CourseEvent::StepDone, "OK is OK");
    CHECK(c.input(In::Ok, 600) == CourseEvent::NextStep, "a key skips the reply after half a second"); }
  { TutorialCourse c = at(13); CHECK(c.input(In::Back, 1) == CourseEvent::StepDone, "ESC or DEL gets out"); }
  {   // volume: as long as they like
    TutorialCourse c = at(21); for (int i = 0; i < 30; ++i) CHECK(c.input(i % 2 ? In::Louder : In::Softer, i) == CourseEvent::Progress, "turning it never ends the step");
    CHECK(c.input(In::Ok, 50) == CourseEvent::StepDone, "OK does");
    CHECK(movedVolume(0, false) == 0 && movedVolume(250, true) == 255 && movedVolume(100, true) == 125, "the volume stays in range");
  }
  {   // talking: any key skips, sensors don't, and it moves on by itself
    TutorialCourse c = at(31); CHECK(c.input(In::Ok, 100) == CourseEvent::None && c.input(In::Won, 900) == CourseEvent::None && c.input(In::Left, 900) == CourseEvent::NextStep, "a key skips talking");
    c = at(31); CHECK(c.update(9000, false) == CourseEvent::None && c.update(9001, true) == CourseEvent::NextStep, "otherwise it goes on when he's done");
  }
  { TutorialCourse c = at(31); c.allShown = true; CHECK(c.input(In::Ok, 100) == CourseEvent::NextStep && !c.allShown, "once the words are filled in, the next key moves on at once"); }
  for (int id : { 32, 42, 52, 62, 72 }) {   // games keep their keys, and only winning ends them
    TutorialCourse c = at(id); bool quiet = true;
    for (int key = 1; key <= (int)In::HelpHidden; ++key) quiet = quiet && c.input((In)key, 1000 + key) == CourseEvent::None;
    CHECK(quiet && c.misses == 0 && c.update(99999, true) == CourseEvent::None, "a game's keys aren't mistakes here"); CHECK(c.input(In::Won, 2000) == CourseEvent::StepDone, "winning ends it");
  }
  {   // no means no: the microphone step is left out
    TutorialCourse c = at(ASK_TO_LISTEN); TutorialPlace place;
    CourseEvent event = c.input(In::Back, 1); CHECK(event == CourseEvent::StepDone && c.declined, "saying no is an answer");
    updateTutorialPlace(place, c, event); CHECK(TUTORIAL_STEPS[place.stepIndex].id == 71, "and it's remembered");
    c.update(5000, true); CHECK(c.step().id == 71 && !c.declined, "straight on to the math");
    c = at(ASK_TO_LISTEN); c.input(In::Ok, 1); c.update(5000, true); CHECK(c.playing(LessonGame::Sing), "only a yes leads to the microphone");
    for (bool caught : { false, true }) { c = at(SING_STEP); c.hasSnippet = caught; c.input(In::Won, 1); c.update(9000, true); CHECK(c.step().id == (caught ? BEFORE_REPLAY : AFTER_SINGING), "played back only if there's something to play"); }
    c.update(9001, true); CHECK(c.playing(LessonGame::Replay) && c.input(In::Won, 9002) == CourseEvent::StepDone, "and it ends like a game"); CHECK(at(BEFORE_REPLAY).step().id == AFTER_SINGING && at(REPLAY_STEP).step().id == AFTER_SINGING, "after a power cut the singing is gone, so on to the math");
  }
  {   // the wheel
    TutorialCourse c = at(81); CHECK(c.input(In::Ok, 1) == CourseEvent::Miss, "the wrong app doesn't open");
    c.input(In::Right, 2); c.input(In::Right, 3); CHECK(c.cursor == PRACTICE_GAMES && !c.rewarding && c.input(In::Ok, 4) == CourseEvent::StepDone, "GAMES opens with OK");
    c = at(81); c.input(In::Left, 1); CHECK(c.cursor == 4, "it goes round, like the real one"); c = at(84); CHECK(c.cursor == PRACTICE_GAMES, "back where they left it");
  }
  for (int id : { 82, UNAIDED_HELP }) {
    TutorialCourse c = at(id); CHECK(c.input(In::HelpHidden, 1) == CourseEvent::None && c.input(In::HelpShown, 2) == CourseEvent::Progress && !c.rewarding, "holding Fn shows it");
    CHECK(c.input(In::HelpHidden, 3) == CourseEvent::StepDone, "letting go is the answer");
    c = at(id); CHECK(!c.needsHint(100) && c.needsHint(8000), "eight quiet seconds bring a hint"); c.input(In::Letter, 10); CHECK(c.needsHint(11), "so does a wrong key");
  }
  {   // the message only exists if there is one
    TutorialCourse c = at(90); c.update(9000, true); CHECK(c.step().id == SPECS_STEP, "no message: straight to the specs");
    c = at(90, true); c.update(9000, true); CHECK(c.step().id == MESSAGE_STEP, "with one, it's shown"); CHECK(at(MESSAGE_STEP).step().id == SPECS_STEP, "not even an old saved place shows an empty one");
  }
  for (bool key : { false, true }) {
    TutorialCourse c = at(SPECS_STEP); CHECK((key ? c.input(In::Ok, 900) : c.update(9000, true)) == CourseEvent::CourseDone && c.finished, "nothing to choose at the end"); CHECK(c.input(In::Ok, 9960) == CourseEvent::None, "and that's the end");
  }

  // saved places
  for (int i = 0; i < TUTORIAL_STEP_COUNT; ++i) for (bool finished : { false, true }) {
    TutorialPlace place; place.stepIndex = i; place.finishedOnce = finished; TutorialPlace back = unpackTutorialPlace(packTutorialPlace(place));
    const int expected = i && TUTORIAL_STEPS[i].kind == StepKind::Play ? i - 1 : i;
    CHECK(back.stepIndex == expected && back.finishedOnce == finished, "every place comes back, a game from its explanation");
    CHECK(TUTORIAL_STEPS[back.stepIndex].game == LessonGame::None, "the microphone never starts without asking again");
  }
  TutorialPlace part; part.stepIndex = 5; uint32_t good = packTutorialPlace(part); int wrong = 0;
  for (int bit = 0; bit < 32; ++bit) { TutorialPlace p = unpackTutorialPlace(good ^ 1u << bit); if (p.isPartWay() || p.finishedOnce) ++wrong; }
  CHECK_EQUAL_INT(wrong, 0, "a damaged save is a fresh start"); CHECK(!unpackTutorialPlace(0).isPartWay() && !unpackTutorialPlace(0xFFFFFFFFu).isPartWay(), "so is an empty one");
  const uint32_t old = 1u << 24 | 34u << 16 | (uint8_t)(0xA7 ^ 31 ^ (uint8_t)(34 * 7)); CHECK(!unpackTutorialPlace(old).isPartWay(), "a place in the first, longer course means nothing here");
  { TutorialPlace place; TutorialCourse c = at(12); CHECK(!updateTutorialPlace(place, c, CourseEvent::Progress) && !updateTutorialPlace(place, c, CourseEvent::None) && !updateTutorialPlace(place, c, CourseEvent::NextStep), "only a finished step is written");
    place.stepIndex = 9; CHECK(updateTutorialPlace(place, c, CourseEvent::CourseDone) && !place.isPartWay() && place.finishedOnce, "the end starts over next time"); }

  TutorialAutoStart start; CHECK(!start.begin(), "a unit set up long ago isn't interrupted"); start.setupFinished();
  int tries = 0; while (start.begin()) ++tries; CHECK_EQUAL_INT(tries, 3, "never more than three times by itself");
  start.setupFinished(); start.ended(); CHECK(!start.begin(), "finishing or leaving ends that"); start.left = 200; CHECK(!start.begin(), "damage doesn't start it");
  return finishTests("tutorial_course");
}
