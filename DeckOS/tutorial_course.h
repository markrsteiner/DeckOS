// =====================================================================
//  The tutorial's rules: which step comes next, what counts, and what never does. No screen, sound, storage or hardware
//  here, so ralph/tests/test_tutorial_course.cpp can try everything a beginner (or a cat) might do.
//
//  Each frame:  KeySample -> FreshPressGate.accept() -> TutorialCourse.input(), then TutorialCourse.update().
//  Drawing reads the public fields; saving stores the step's id (never its position, so steps can be added later).
// =====================================================================
#pragma once
#include "menu_navigation.h"
#include <stdint.h>

// What the learner did. The first group are keys; the rest come from the Fn key's own timer and from winning a game.
enum class LessonInput : uint8_t {
  None, Left, Right, Up, Down, Ok, Back, Louder, Softer, Letter, Digit, Other,
  HelpShown, HelpHidden, Won
};
inline bool isLessonKey(LessonInput input) { return input > LessonInput::None && input <= LessonInput::Other; }

// One look at the keyboard. keysDown counts every key held right now; key is the new press, if there is one.
struct KeySample {
  LessonInput key = LessonInput::None;
  char letter = 0;            // the letter (lower case) or digit, with LessonInput::Letter or Digit
  uint8_t keysDown = 0;
  bool isRepeat = false;      // a held key repeating
  bool screenWasOff = false;  // this press only woke the screen
};

// Lets through one press, then nothing until every key is up. So a held key, a repeat, two keys at once, or the press that
// woke the screen can never answer a question.
class FreshPressGate {
 public:
  void requireRelease() { armed = false; }
  LessonInput accept(const KeySample& sample) {
    if (sample.screenWasOff) { armed = false; return LessonInput::None; }
    if (!armed) {
      if (sample.keysDown == 0) armed = true;
      if (!armed || sample.key == LessonInput::None) return LessonInput::None;
    }
    if (sample.keysDown > 1) { armed = false; return LessonInput::None; }
    if (sample.key == LessonInput::None || sample.isRepeat) return LessonInput::None;
    if (sample.keysDown) armed = false;   // the PC's test keys are never "down", so they need no release
    return sample.key;
  }
 private:
  bool armed = false;   // whatever was held when the tutorial opened doesn't count either
};

enum class StepKind : uint8_t {
  Talk,     // it says something and moves on by itself. Any key skips
  Keys,     // press this one key
  Arrows,   // press all four arrows, in any order
  Adjust,   // louder and softer as much as you like, then OK
  Choose,   // move onto the target, then OK
  Help,     // hold Fn until the help shows, then let go
  Play      // a game (tutorial_games.h, tutorial_liquid.h). It says Won when it's over
};
enum class LessonGame : uint8_t { None, Liquid, Rhythm, Drums, Sing, Replay, Math };

static constexpr uint8_t PRACTICE_GAMES = 2, PRACTICE_CLOCK = 3;   // places in the practice menu: RADIO MUSIC GAMES CLOCK WEATHER, the real menu's order
static constexpr int ASK_TO_LISTEN = 61, SING_STEP = 62, BEFORE_REPLAY = 63, REPLAY_STEP = 64, AFTER_SINGING = 71, UNAIDED_HELP = 85, MESSAGE_STEP = 91, SPECS_STEP = 92;

struct TutorialStep {
  uint8_t id;            // lesson * 10 + step. Saved, so never reuse one for something else
  StepKind kind;
  LessonInput key;       // Keys: which one
  LessonGame game;       // Play: which one
  uint8_t count;         // Choose: how many choices
  uint8_t target;        // Choose: the right one
};

static constexpr LessonInput NO_KEY = LessonInput::None;
static constexpr TutorialStep TUTORIAL_STEPS[] = {
  { 11, StepKind::Arrows, NO_KEY,            LessonGame::None,   0, 0 },
  { 12, StepKind::Keys,   LessonInput::Ok,   LessonGame::None,   0, 0 },
  { 13, StepKind::Keys,   LessonInput::Back, LessonGame::None,   0, 0 },
  { 21, StepKind::Adjust, NO_KEY,            LessonGame::None,   0, 0 },
  { 31, StepKind::Talk,   NO_KEY,            LessonGame::None,   0, 0 },
  { 32, StepKind::Play,   NO_KEY,            LessonGame::Liquid, 0, 0 },
  { 41, StepKind::Talk,   NO_KEY,            LessonGame::None,   0, 0 },
  { 42, StepKind::Play,   NO_KEY,            LessonGame::Rhythm, 0, 0 },
  { 51, StepKind::Talk,   NO_KEY,            LessonGame::None,   0, 0 },
  { 52, StepKind::Play,   NO_KEY,            LessonGame::Drums,  0, 0 },
  { 60, StepKind::Talk,   NO_KEY,            LessonGame::None,   0, 0 },
  { ASK_TO_LISTEN, StepKind::Keys, LessonInput::Ok, LessonGame::None, 0, 0 },   // agrees to listening, or says no
  { SING_STEP, StepKind::Play, NO_KEY,       LessonGame::Sing,   0, 0 },
  { BEFORE_REPLAY, StepKind::Talk, NO_KEY,   LessonGame::None,   0, 0 },        // these two only if it caught enough of the singing
  { REPLAY_STEP, StepKind::Play, NO_KEY,     LessonGame::Replay, 0, 0 },
  { AFTER_SINGING, StepKind::Talk,   NO_KEY,            LessonGame::None,   0, 0 },
  { 72, StepKind::Play,   NO_KEY,            LessonGame::Math,   0, 0 },
  { 81, StepKind::Choose, NO_KEY,            LessonGame::None,   5, PRACTICE_GAMES },
  { 82, StepKind::Help,   NO_KEY,            LessonGame::None,   0, 0 },
  { 83, StepKind::Keys,   LessonInput::Back, LessonGame::None,   0, 0 },
  { 84, StepKind::Choose, NO_KEY,            LessonGame::None,   5, PRACTICE_CLOCK },
  { UNAIDED_HELP, StepKind::Help, NO_KEY,    LessonGame::None,   0, 0 },        // the same again, without the answer
  { 86, StepKind::Talk,   NO_KEY,            LessonGame::None,   0, 0 },
  { 87, StepKind::Talk,   NO_KEY,            LessonGame::None,   0, 0 },
  { 88, StepKind::Talk,   NO_KEY,            LessonGame::None,   0, 0 },
  { 89, StepKind::Talk,   NO_KEY,            LessonGame::None,   0, 0 },
  { 90, StepKind::Talk,   NO_KEY,            LessonGame::None,   0, 0 },
  { MESSAGE_STEP, StepKind::Keys, LessonInput::Ok, LessonGame::None, 0, 0 },    // a personal message, only if this build has one
  { SPECS_STEP, StepKind::Talk, NO_KEY,      LessonGame::None,   0, 0 },        // the cards about its insides come next (tutorial_screen.h)
};
static constexpr int TUTORIAL_STEP_COUNT = sizeof(TUTORIAL_STEPS) / sizeof(TUTORIAL_STEPS[0]);

// The step with this id, or the first later one if it was removed, or 0 for an id that makes no sense.
inline int tutorialStepIndex(int id) {
  if (id < TUTORIAL_STEPS[0].id || id > TUTORIAL_STEPS[TUTORIAL_STEP_COUNT - 1].id) return 0;
  for (int index = 0; index < TUTORIAL_STEP_COUNT; ++index) if (TUTORIAL_STEPS[index].id >= id) return index;
  return 0;
}

enum class CourseEvent : uint8_t { None, Progress, Miss, StepDone, NextStep, CourseDone };

struct TutorialCourse {
  static constexpr uint32_t SKIP_AFTER_MS = 500, HINT_MS = 8000;   // a key skips talking only after half a second

  uint8_t stepIndex = 0;
  uint8_t progress = 0;        // Arrows: one bit for each one pressed. Help: 1 = the help is up
  uint8_t cursor = 0;          // Choose: what is highlighted
  int8_t turned = 0;           // which way the last move went, for the wheel's animation
  uint8_t misses = 0;
  bool rewarding = false;      // the step is done and it is saying so
  bool finished = false;
  bool allShown = false;       // a key already filled in the rest of what it's saying: the next one moves on at once
  bool declined = false;       // said no to the microphone: the singing is left out
  bool hasMessage = false;     // gift_message.h has something to show
  bool hasSnippet = false;     // a bit of their singing is there to play back
  uint32_t sinceMs = 0;        // when this step, or its reply, began
  uint32_t lastUsefulMs = 0;   // waiting is counted from the last thing that helped

  const TutorialStep& step() const { return TUTORIAL_STEPS[stepIndex]; }
  bool playing(LessonGame game) const { return !finished && !rewarding && step().game == game; }

  void start(uint32_t nowMs, int index = 0, bool withMessage = false) {
    *this = TutorialCourse();
    hasMessage = withMessage;
    stepIndex = (uint8_t)(index >= 0 && index < TUTORIAL_STEP_COUNT ? index : 0);
    while (leftOut()) ++stepIndex;
    cursor = firstCursor();
    sinceMs = lastUsefulMs = nowMs;
  }

  // `input` must come through FreshPressGate if it is a key.
  CourseEvent input(LessonInput what, uint32_t nowMs) {
    if (finished || what == LessonInput::None) return CourseEvent::None;
    const TutorialStep& now = step();
    if (rewarding || now.kind == StepKind::Talk) return isLessonKey(what) && (allShown || nowMs - sinceMs >= SKIP_AFTER_MS) ? advance(nowMs) : CourseEvent::None;
    switch (now.kind) {
      case StepKind::Keys:
        if (what == now.key) return complete(nowMs);
        if (what == LessonInput::Back && now.id == ASK_TO_LISTEN) { declined = true; return complete(nowMs); }
        break;
      case StepKind::Arrows:
        if (what >= LessonInput::Left && what <= LessonInput::Down) {
          progress |= (uint8_t)(1 << ((int)what - (int)LessonInput::Left));
          return progress == 15 ? complete(nowMs) : useful(nowMs);
        }
        break;
      case StepKind::Adjust:
        if (what == LessonInput::Ok) return complete(nowMs);
        if (what == LessonInput::Louder || what == LessonInput::Softer) return useful(nowMs);
        break;
      case StepKind::Choose:
        if (int direction = menuRingDirection(what == LessonInput::Left, what == LessonInput::Right, what == LessonInput::Up, what == LessonInput::Down)) {
          cursor = (uint8_t)stepMenuRing(cursor, now.count, direction);
          turned = (int8_t)direction;
          return useful(nowMs);
        }
        if (what == LessonInput::Ok && cursor == now.target) return complete(nowMs);
        break;
      case StepKind::Help:
        if (what == LessonInput::HelpShown && !progress) { progress = 1; return useful(nowMs); }
        if (what == LessonInput::HelpHidden && progress) return complete(nowMs);
        break;
      case StepKind::Play:
        return what == LessonInput::Won ? complete(nowMs) : CourseEvent::None;   // its keys belong to the game
      case StepKind::Talk: break;
    }
    if (!isLessonKey(what)) return CourseEvent::None;
    if (misses < 9) ++misses;
    return CourseEvent::Miss;
  }

  // `lineOver`: it has finished talking, and there was time to read it.
  CourseEvent update(uint32_t nowMs, bool lineOver) {
    if (finished || !lineOver || !(rewarding || step().kind == StepKind::Talk)) return CourseEvent::None;
    return advance(nowMs);
  }

  bool needsHint(uint32_t nowMs) const { return !rewarding && !finished && (misses > 0 || nowMs - lastUsefulMs >= HINT_MS); }

 private:
  // Never the last step, so there is always one to go to.
  bool leftOut() const {
    const int id = step().id;
    return (id == SING_STEP && declined) || ((id == BEFORE_REPLAY || id == REPLAY_STEP) && !hasSnippet) || (id == MESSAGE_STEP && !hasMessage);
  }
  uint8_t firstCursor() const { return step().id == 84 ? PRACTICE_GAMES : 0; }   // they just came out of GAMES
  CourseEvent useful(uint32_t nowMs) { misses = 0; lastUsefulMs = nowMs; return CourseEvent::Progress; }
  CourseEvent complete(uint32_t nowMs) { rewarding = true; allShown = false; sinceMs = nowMs; return CourseEvent::StepDone; }
  CourseEvent finish() { finished = true; return CourseEvent::CourseDone; }
  CourseEvent advance(uint32_t nowMs) {
    rewarding = allShown = false;
    if (stepIndex + 1 >= TUTORIAL_STEP_COUNT) return finish();
    ++stepIndex;
    while (leftOut()) ++stepIndex;
    declined = false;
    progress = misses = 0;
    turned = 0;
    cursor = firstCursor();
    sinceMs = lastUsefulMs = nowMs;
    return CourseEvent::NextStep;
  }
};

inline uint8_t movedVolume(uint8_t from, bool louder) { int to = from + (louder ? 25 : -25); return (uint8_t)(to < 0 ? 0 : to > 255 ? 255 : to); }

// ---------------------------------------------------------------- saved progress
// One 32-bit number, so a power cut leaves the old place or the new one, never a mix: version, step id, finished, check.
struct TutorialPlace {
  int stepIndex = 0;          // where to carry on (0 = the beginning)
  bool finishedOnce = false;  // stays true through a replay
  bool isPartWay() const { return stepIndex > 0; }
};
static constexpr uint8_t TUTORIAL_SAVE_VERSION = 2;   // 1 was the first, longer course: its places mean nothing here
inline uint8_t tutorialSaveCheck(uint8_t version, uint8_t id, uint8_t finished) { return (uint8_t)(0xA7 ^ version * 31 ^ id * 7 ^ finished * 101); }
inline uint32_t packTutorialPlace(const TutorialPlace& place) {
  uint8_t id = place.isPartWay() && place.stepIndex < TUTORIAL_STEP_COUNT ? TUTORIAL_STEPS[place.stepIndex].id : 0, finished = place.finishedOnce ? 1 : 0;
  return (uint32_t)TUTORIAL_SAVE_VERSION << 24 | (uint32_t)id << 16 | (uint32_t)finished << 8 | tutorialSaveCheck(TUTORIAL_SAVE_VERSION, id, finished);
}
// Anything missing, damaged or from another version is a fresh start.
inline TutorialPlace unpackTutorialPlace(uint32_t saved) {
  TutorialPlace place;
  uint8_t version = (uint8_t)(saved >> 24), id = (uint8_t)(saved >> 16), finished = (uint8_t)(saved >> 8);
  if (version != TUTORIAL_SAVE_VERSION || finished > 1 || (uint8_t)saved != tutorialSaveCheck(version, id, finished)) return place;
  place.finishedOnce = finished == 1;
  place.stepIndex = id ? tutorialStepIndex(id) : 0;
  if (place.stepIndex > 0 && TUTORIAL_STEPS[place.stepIndex].kind == StepKind::Play) --place.stepIndex;   // explain the game again, and ask again before listening
  return place;
}
// Call with every event. True only when a step, or the whole course, was just finished: then `place` is new and worth writing.
inline bool updateTutorialPlace(TutorialPlace& place, const TutorialCourse& course, CourseEvent event) {
  if (event == CourseEvent::CourseDone) { place.stepIndex = 0; place.finishedOnce = true; return true; }
  if (event != CourseEvent::StepDone) return false;
  place.stepIndex = course.declined ? tutorialStepIndex(AFTER_SINGING) : course.stepIndex + 1;   // a no to the microphone is remembered
  return true;
}

// ---------------------------------------------------------------- starting by itself
// After first-boot setup the tutorial starts by itself, and again if the power went before they finished or left. Never more
// than three times in all, so not even a crash can keep anyone from the menu. A unit that was set up before this existed has
// nothing saved here, so it never starts by itself. `left` is saved after every change.
struct TutorialAutoStart {
  static constexpr uint8_t TRIES = 3;
  uint8_t left = 0;
  void setupFinished() { left = TRIES; }   // save this before saving that setup is done
  bool begin() {                           // true: start it now. Save `left` before starting
    if (left > TRIES) left = 0;            // damaged
    if (!left) return false;
    --left;
    return true;
  }
  void ended() { left = 0; }               // finished, or they chose to leave
};
