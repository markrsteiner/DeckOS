// =====================================================================
//  The tutorial as one thing: the course, whichever game is on, and what the Cardputer is saying. Keys, tilt and loudness
//  go in; the words to show, their timing and the sounds to play come out. No hardware here, so
//  ralph/tests/test_tutorial_lesson.cpp can play all of it from start to finish.
// =====================================================================
#pragma once
#include "tutorial_course.h"
#include "tutorial_ear.h"
#include "tutorial_games.h"
#include "tutorial_liquid.h"
#include "tutorial_voice.h"

struct LessonText {
  uint8_t id;          // same ids as TUTORIAL_STEPS
  const char* say;     // what to do. "" in a game that brings its own words
  const char* reply;   // once it's done. nullptr: lessonReply() works it out
};
static constexpr LessonText LESSON_TEXTS[] = {
  { 11, "These four are your arrows. Do you know how arrow keys work?", "All four. Gotta be honest, I was slightly worried." },
  { 12, "This button is OK. It means yes, open, go. Do you follow?", "Nice. Honestly, I think you're basically prepared to use a computer now." },
  { 13, "This is ESC. Gets you out of anything. Tap it.", "See, and now you're out. DEL will do the same thing." },
  { 21, "How loud can I be right now? Use = and -, then hit OK when we're good.", nullptr },
  { 31, "Remember the beer iPhone app? No? Just me? Okay. Well, tilt me to drain the water out.", "" },
  { 32, "", "Absolutely remarkable work, pal." },
  { 41, "Music time. Place your thumbs over A, S, K and L. It's like Guitar Hero, for your thumbs.", "" },
  { 42, "Find your keys. Hit each one.", nullptr },
  { 51, "Okay, I'm a comedian. I'm gonna tell my joke, and you hit A, S, L for ba-dum-tss.", "" },
  { 52, "", "There it is! We're a real team." },
  { 60, "I have a microphone, too. Don't worry, I'm not saving any of this.", "" },
  { 61, "Hit OK to sing, or press DEL if you're a fraidy-cat.", nullptr },
  { SING_STEP, "", nullptr },
  { BEFORE_REPLAY, "Hang on. Everybody needs to hear this.", "" },
  { REPLAY_STEP, "", "Hell yeah. And now it's erased. That one stays between us." },
  { 71, "Time for some math. Why not? You can do it, right?", "" },
  { 72, "", nullptr },
  { 81, "This wheel is my main menu. Find GAMES and pick it with OK.", "You're in." },
  { 82, "Okay, this one matters. Hold FN in any app and it'll show you the hotkeys.", "See? If you forget everything else, remember the FN key." },
  { 83, "Good. Now back out.", "Nice." },
  { 84, "Take us to the CLOCK, driver.", "Wow, look at that. The clock even tells time." },
  { 85, "Pop quiz. Say you forgot every hotkey for this app. What button do you hold down?", "FN, exactly. Look at you. You're gonna be fine." },
  { 86, "So yeah, I beep, I blink, I slosh around.", "" },
  { 87, "Oh, and there's a magnet in my back. Stick me on the fridge. I dare you.", "" },
  { 88, "Somebody you know bullied AI into making this, and you can too.", "" },
  { 89, "I can do pretty much anything if you're brave enough.", "" },
  { 90, "It can be big, small, smart, or really dumb. Honestly, just do something cool.", "" },
  { 91, "", "Enough about you." },
  { SPECS_STEP, "Last thing. My specs. It's the boring stuff, so skip it if you want.", "" },
};
static constexpr int LESSON_TEXT_COUNT = sizeof(LESSON_TEXTS) / sizeof(LESSON_TEXTS[0]);
constexpr bool lessonTextsMatchSteps() {
  if (LESSON_TEXT_COUNT != TUTORIAL_STEP_COUNT) return false;
  for (int i = 0; i < TUTORIAL_STEP_COUNT; ++i) if (LESSON_TEXTS[i].id != TUTORIAL_STEPS[i].id) return false;
  return true;
}
static_assert(lessonTextsMatchSteps(), "every tutorial step needs its words, in the same order");

// Who it is, before anything is asked of anybody. The first one waits for OK.
static constexpr const char* INTRO_LINES[] = {
  "Hello. Press OK to start.",
  "Hey, what's up? I'm a Cardputer. That's right! I've got a whole computer in here.",
  "My brain is an ESP32, the same chip they use in stuff like smart doorbells.",
  "I've got 8 MB of storage and 512 KB of RAM. Plenty to work with, if you ask me.",
  "Listen to what else I can do.",
  "Go look up what people do with Cardputers like me. You can do all kinds of crazy things.",
};
static constexpr int INTRO_LINE_COUNT = sizeof(INTRO_LINES) / sizeof(INTRO_LINES[0]), INTRO_BEEP_LINE = 4;
static constexpr const char* INTRO_LAST_LINE = "Anyway, let me show you how I work.";
static constexpr float INTRO_SLOWNESS = 1.3f;
static constexpr uint32_t INTRO_READ_MS = 1500;

// The nudges. Each one still says what to do.
inline const char* lessonHeckle(const TutorialStep& step, LessonInput pressed, int misses) {
  if (pressed == LessonInput::Back && step.key != LessonInput::Back) return "Trying to leave? Hold ESC.";
  switch (step.kind) {
    case StepKind::Arrows: return misses < 3 ? "That's not an arrow. An arrow. Look for the arrow." : "Bottom right corner. The arrows.";
    case StepKind::Choose: return step.target == PRACTICE_GAMES ? "Not that one. Find the one that says GAMES, then OK." : "Not that one. Find the one that says CLOCK, then OK.";
    case StepKind::Help: return "Nope. Far left, third row down. It says FN. Hold it.";
    case StepKind::Adjust: return "= is louder, - is quieter. OK when you're happy.";
    default: break;
  }
  if (step.key == LessonInput::Back) return "Not that one. ESC, top left corner.";
  return misses < 3 ? "Not that one. The glowing one." : "Look with your eyes, man. I can't press it for you.";
}
inline const char* lessonNag(int count) { return count == 0 ? "No rush. It's only my battery draining." : "Still here, by the way. You done, or what?"; }

enum class LessonSound : uint8_t { None, Good, Step, Miss, Snare, Tom, Cymbal, Note, Dud, Ring, Right, Wrong };

class TutorialLesson {
 public:
  static constexpr uint32_t READ_MS = 1300, NAG_MS = 25000;

  TutorialCourse course;
  RhythmGame rhythm;
  DrumGame drums;
  MathGame math;
  SingMeter ear;
  SongSnippet snippet;            // the app lends it memory for the singing. Without it nothing is played back
  GlassTilt tilt;
  LiquidGlass* glass = nullptr;   // big, so the app lends the memory. Without it the water game is skipped
  SpeechLine speech;
  int volumePercent = 0;
  bool heckling = false;          // what it's saying is a dig, not the lesson

  void start(uint32_t nowMs, int stepIndex, uint32_t randomSeed, bool hasMessage = false) {
    seed = randomSeed ? randomSeed : 1;
    tilt.start(nowMs);
    course.start(nowMs, stepIndex, hasMessage);
    enterStep(nowMs);
  }
  const char* words() const { return line; }
  uint32_t lineAge(uint32_t nowMs) const { return shownAtOnce || filledIn ? 60000u : nowMs - lineMs; }
  uint32_t leftToSay(uint32_t nowMs) const { return lineAge(nowMs) >= speech.durationMs() ? 0 : speech.durationMs() - lineAge(nowMs); }
  bool lineOver(uint32_t nowMs, uint32_t readMs = READ_MS) const { return shownAtOnce || nowMs - lineMs >= speech.durationMs() + readMs; }   // filled in early: still as long to read
  uint32_t lineStartedMs() const { return lineMs; }
  uint16_t lineNumber() const { return lineCount; }   // goes up when it starts to talk
  bool talksAloud() const { return !shownAtOnce && !filledIn; }
  // The next sound to play, and which note for LessonSound::Note. None when there are no more.
  LessonSound takeSound(int& note) {
    if (!soundCount) return LessonSound::None;
    LessonSound sound = sounds[0]; note = notes[0];
    for (int i = 1; i < soundCount; ++i) { sounds[i - 1] = sounds[i]; notes[i - 1] = notes[i]; }
    --soundCount;
    return sound;
  }

  // A key that came through FreshPressGate, or the help showing and hiding.
  CourseEvent press(LessonInput key, char letter, uint32_t nowMs) {
    if (key == LessonInput::None || course.finished) return CourseEvent::None;
    if (leftToSay(nowMs) && fillsIn(key)) { filledIn = true; course.allShown = course.rewarding || course.step().kind == StepKind::Talk; return CourseEvent::None; }
    if (course.playing(LessonGame::Math)) { mathKey(key, letter, nowMs); return course.rewarding ? after(CourseEvent::StepDone, key, nowMs) : CourseEvent::None; }
    if (course.playing(LessonGame::Liquid)) {
      if (glass) {
        if (key == LessonInput::Left) glass->tip(-1.3f, -0.5f, nowMs);
        if (key == LessonInput::Right) glass->tip(1.3f, -0.5f, nowMs);
        if (key == LessonInput::Up) glass->tip(0, -1.3f, nowMs);
        if (key == LessonInput::Down) glass->tip(0, 1.3f, nowMs);
      }
      return CourseEvent::None;
    }
    if ((course.playing(LessonGame::Sing) || course.playing(LessonGame::Replay)) && key == LessonInput::Ok) return win(nowMs);   // that's enough, or no microphone
    return after(course.input(key, nowMs), key, nowMs);
  }
  // A letter key went down in the music games. These come straight from the keyboard, because a fast roll overlaps.
  void letterDown(char letter, uint32_t nowMs) {
    if (course.playing(LessonGame::Rhythm)) {
      int lane = laneOf(SONG_KEYS, letter), note;
      if (lane >= 0 && rhythm.warmingUp()) { rhythm.find(lane, nowMs); play(LessonSound::Note, RhythmGame::noteForLane(lane)); }
      else if (lane >= 0) { if (rhythm.hit(lane, nowMs, note) == RhythmGame::Result::Nothing) play(LessonSound::Dud); else play(LessonSound::Note, note); }
    } else if (course.playing(LessonGame::Drums)) {
      int piece = laneOf(DRUM_KEYS, letter);
      if (piece >= 0 && !drums.listening()) { play(drumSound(piece)); drums.hit(piece, nowMs, leftToSay(nowMs)); followDrums(nowMs); }
    }
  }
  bool wantsLetters() const { return course.playing(LessonGame::Rhythm) || course.playing(LessonGame::Drums); }
  bool wantsMicrophone() const { return course.playing(LessonGame::Sing); }
  CourseEvent heard(int level, uint32_t nowMs) { return wantsMicrophone() && ear.feed(level, nowMs) ? win(nowMs) : CourseEvent::None; }
  void microphoneStarted(uint32_t nowMs) { ear.start(nowMs); }
  // Whether what the microphone hears right now belongs in the snippet, and whether the snippet is still needed at all.
  bool keepsSinging(uint32_t nowMs) const { return wantsMicrophone() && ear.atTheGoodPart() && ear.singingNow(nowMs) && !snippet.full(); }
  bool needsSnippet() const {
    const int id = course.step().id;
    return !course.finished && (id == SING_STEP ? !course.rewarding || course.hasSnippet : course.hasSnippet && (id == BEFORE_REPLAY || course.playing(LessonGame::Replay)));
  }
  uint32_t replayStartMs() const { return replaySinceMs; }

  // Once a frame, after the keys.
  CourseEvent update(uint32_t nowMs) {
    if (course.finished) return CourseEvent::None;
    if (course.playing(LessonGame::Liquid)) {
      if (!glass) return win(nowMs);
      float x, y; tilt.pull(x, y);
      if (!tilt.works(nowMs)) { x = 0; y = 1; }
      const int before = (int)(glass->poured() * 4);
      const bool done = glass->update(x, y, nowMs);
      if ((int)(glass->poured() * 4) > before) play(LessonSound::Ring);   // glug
      if (done) return win(nowMs);
    } else if (course.playing(LessonGame::Rhythm)) {
      if (rhythm.update(nowMs)) return win(nowMs);
    } else if (course.playing(LessonGame::Replay)) {
      if (nowMs - replaySinceMs >= snippet.lengthMs() + 300) return win(nowMs);
    } else if (course.playing(LessonGame::Drums)) {
      bool won = drums.update(nowMs, leftToSay(nowMs), lineOver(nowMs));
      int demo = drums.takeDemoHit(); if (demo >= 0) play(drumSound(demo));
      followDrums(nowMs);
      if (won && nowMs - drums.lastHitMs[2] > 500) return win(nowMs);   // let the cymbal ring
    }
    CourseEvent event = course.update(nowMs, lineOver(nowMs));
    if (event != CourseEvent::None) return after(event, LessonInput::None, nowMs);
    nag(nowMs);
    return CourseEvent::None;
  }
  // Coming back from another screen: nothing that went on meanwhile counts.
  void resumed(uint32_t nowMs) { course.lastUsefulMs = nowMs; enterStep(nowMs); }

 private:
  // While it's still talking, the first press only shows the rest of the words, and the next one moves on. Where OK is itself
  // the answer it counts right away.
  bool fillsIn(LessonInput key) const {
    const TutorialStep& step = course.step();
    if (course.rewarding || step.kind == StepKind::Talk) return isLessonKey(key);
    if (key != LessonInput::Ok || step.key == LessonInput::Ok || step.kind == StepKind::Adjust) return false;
    if (step.kind == StepKind::Choose) return course.cursor != step.target;
    if (step.game == LessonGame::Math) return !math.typed[0];
    return step.game != LessonGame::Sing && step.game != LessonGame::Replay && step.game != LessonGame::Liquid;
  }
  static LessonSound drumSound(int piece) { return piece == 0 ? LessonSound::Snare : piece == 1 ? LessonSound::Tom : LessonSound::Cymbal; }
  void play(LessonSound sound, int note = 0) { if (soundCount < 4) { sounds[soundCount] = sound; notes[soundCount++] = (uint8_t)note; } }
  void say(const char* words, uint32_t nowMs, bool atOnce = false) {
    line = words; lineMs = nowMs; shownAtOnce = atOnce; filledIn = false; ++lineCount;
    speech.set(words);
  }
  const char* instruction() const { return LESSON_TEXTS[course.stepIndex].say; }
  void enterStep(uint32_t nowMs) {
    heckling = false; nags = 0;
    if (course.finished) return;
    say(course.rewarding ? reply() : instruction(), nowMs);
    if (course.rewarding) return;
    switch (course.step().game) {
      case LessonGame::Liquid: if (glass) glass->start(nowMs); break;
      case LessonGame::Rhythm: rhythm.start(nowMs); break;
      case LessonGame::Drums: drums.start(nowMs); drumLine = 0; followDrums(nowMs); break;
      case LessonGame::Sing: ear.start(nowMs); break;
      case LessonGame::Replay: replaySinceMs = nowMs; break;
      case LessonGame::Math: math.start(seed ^ nowMs); say(math.line, nowMs); break;
      default: break;
    }
  }
  const char* reply() const {
    const LessonText& text = LESSON_TEXTS[course.stepIndex];
    if (text.reply) return text.reply;
    if (text.id == 21) return volumePercent == 0 ? "Oh, we're going totally silent? Fine. Hope you like reading." : volumePercent >= 70 ? "Oh, we're going loud? OOHHHH HELL YEAHHHHH!!!" : "Ah, that's a classic spot. I'd hate for you to miss this voice.";
    if (text.id == ASK_TO_LISTEN) return course.declined ? "Aw, nuts. That's fine, I can move on." : "The mic's yours.";
    if (text.id == 42) return rhythm.verdict();
    if (text.id == SING_STEP) return ear.verdict();
    return math.verdict();
  }
  CourseEvent win(uint32_t nowMs) { return after(course.input(LessonInput::Won, nowMs), LessonInput::Won, nowMs); }
  CourseEvent after(CourseEvent event, LessonInput key, uint32_t nowMs) {
    switch (event) {
      case CourseEvent::StepDone:
        if (course.step().id == SING_STEP) course.hasSnippet = snippet.ready() && volumePercent > 0;
        heckling = false; say(reply(), nowMs); play(LessonSound::Good); break;
      case CourseEvent::NextStep: enterStep(nowMs); break;
      case CourseEvent::Progress:
        if (course.step().kind == StepKind::Help) { heckling = false; say("That's the one. When you're done, let go.", nowMs, true); }
        else if (heckling) { heckling = false; say(instruction(), nowMs, true); }
        play(LessonSound::Step); break;
      case CourseEvent::Miss: heckling = true; say(lessonHeckle(course.step(), key, course.misses), nowMs); play(LessonSound::Miss); break;
      default: break;
    }
    return event;
  }
  void mathKey(LessonInput key, char letter, uint32_t nowMs) {
    if (key == LessonInput::Digit) { math.digit(letter); play(LessonSound::Step); }
    else if (key == LessonInput::Back) { math.erase(); play(LessonSound::Step); }
    else if (key == LessonInput::Ok) {
      MathGame::Result result = math.submit();
      if (result == MathGame::Result::Won) { course.input(LessonInput::Won, nowMs); return; }
      heckling = result != MathGame::Result::Right;
      play(heckling ? LessonSound::Wrong : LessonSound::Right);
      say(math.line, nowMs);
    }
  }
  void followDrums(uint32_t nowMs) {
    if (drums.lineNumber == drumLine) return;
    drumLine = drums.lineNumber;
    heckling = drums.phase == DrumGame::Phase::Verdict;
    if (heckling) play(LessonSound::Wrong);
    say(drums.line, nowMs);
  }
  void nag(uint32_t nowMs) {   // twice at most, then it leaves them in peace
    const StepKind kind = course.step().kind;
    if (kind == StepKind::Play || kind == StepKind::Talk || course.rewarding || course.step().id == MESSAGE_STEP) return;
    if (nagging && lineOver(nowMs)) { nagging = false; say(instruction(), nowMs, true); }
    else if (heckling && lineOver(nowMs, 6000)) { heckling = false; say(instruction(), nowMs, true); }
    else if (!nagging && nags < 2 && nowMs - course.lastUsefulMs >= NAG_MS * (uint32_t)(nags + 1) && lineOver(nowMs)) { nagging = true; say(lessonNag(nags++), nowMs); }
  }

  const char* line = "";
  uint32_t lineMs = 0, seed = 1, replaySinceMs = 0;
  uint16_t lineCount = 0, drumLine = 0;
  bool shownAtOnce = false, filledIn = false, nagging = false;
  int nags = 0, soundCount = 0;
  LessonSound sounds[4] = {};
  uint8_t notes[4] = {};
};
