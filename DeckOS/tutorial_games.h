// =====================================================================
//  The tutorial's games: the rhythm game, the drum kit, singing and the math. Rules and words only, no screen or sound, so
//  ralph/tests/test_tutorial_games.cpp can play them. Each can always be finished, by anybody, with the sound off.
// =====================================================================
#pragma once
#include <math.h>
#include <stdint.h>
#include "tutorial_voice.h"

static constexpr char SONG_KEYS[5] = "askl", DRUM_KEYS[4] = "asl";   // two under each thumb; the drums use three of them
inline int laneOf(const char* keys, char letter) { for (int i = 0; keys[i]; ++i) if (keys[i] == letter) return i; return -1; }

// ---------------------------------------------------------------- the rhythm game
// First they find the keys: the song waits until each one was hit once. Then notes fall for FALL_MS and are due on the
// line. Missing costs nothing but pride: the song ends either way.
class RhythmGame {
 public:
  static constexpr int FALL_MS = 1700, WINDOW_MS = 150, CLEAN_MS = 65;
  enum Mark : uint8_t { Coming, Hit, Clean, Missed };
  enum class Result : uint8_t { Nothing, Hit, Clean };

  static constexpr uint32_t GET_SET_MS = 900;   // from the last key they found to the count-in

  void start(uint32_t nowMs) { *this = RhythmGame(); startedMs = nowMs; }
  bool warmingUp() const { return warming; }
  bool found(int lane) const { return keysFound >> lane & 1; }
  bool allFound() const { return keysFound == 15; }
  void find(int lane, uint32_t nowMs) {
    const bool before = allFound();
    keysFound |= (uint8_t)(1 << lane);
    lastHitMs[lane] = nowMs ? nowMs : 1;
    if (allFound() && !before) foundMs = nowMs;
  }
  static int noteForLane(int lane) { static constexpr uint8_t NOTES[4] = { 8, 9, 10, 7 }; return NOTES[lane]; }   // low to high, left to right
  void begin(uint32_t nowMs) { warming = false; startedMs = nowMs; }   // the count-in
  uint32_t startMs() const { return startedMs; }
  int songMs(uint32_t nowMs) const { return warming ? 0 : (int)(nowMs - startedMs); }
  // A key in this lane. `note` receives which note it was, so its sound can play.
  Result hit(int lane, uint32_t nowMs, int& note) {
    const int ms = songMs(nowMs);
    int best = -1, bestAway = WINDOW_MS + 1;
    for (int i = 0; i < SONG_NOTE_COUNT; ++i) {
      int away = ms - songNoteMs(i); if (away < 0) away = -away;
      if (marks[i] == Coming && SONG_NOTES[i].lane == lane && away < bestAway) { best = i; bestAway = away; }
    }
    note = best;
    if (best < 0) { streak = 0; return Result::Nothing; }
    marks[best] = bestAway <= CLEAN_MS ? Clean : Hit;
    ++hits; if (++streak > bestStreak) bestStreak = streak;
    lastHitMs[lane] = nowMs ? nowMs : 1;
    return marks[best] == Clean ? Result::Clean : Result::Hit;
  }
  // True once the song is over.
  bool update(uint32_t nowMs) {
    if (warming) { if (allFound() && nowMs - foundMs >= GET_SET_MS) begin(nowMs); return false; }
    const int ms = songMs(nowMs);
    for (int i = 0; i < SONG_NOTE_COUNT; ++i) if (marks[i] == Coming && ms > songNoteMs(i) + WINDOW_MS) { marks[i] = Missed; streak = 0; }
    return ms >= SONG_LENGTH_MS;
  }
  int percent() const { return hits * 100 / SONG_NOTE_COUNT; }
  const char* verdict() const {
    int score = percent();
    return score == 100 ? "Wow, you didn't even miss one? Maybe you should be playing IRL not just on here, just sayin'." :
           score >= 80 ? "That was decent. Don't let it go to your head." :
           score >= 50 ? "Not bad. I've heard worse." :
           score >= 15 ? "You hit some of those. On purpose, I'd imagine." : "Wow. I didn't realize how hard that might be for some individuals.";
  }
  Mark marks[SONG_NOTE_COUNT] = {};
  uint32_t lastHitMs[4] = {};
  int hits = 0, streak = 0, bestStreak = 0;

 private:
  uint32_t startedMs = 0, foundMs = 0;
  uint8_t keysFound = 0;
  bool warming = true;
};

// ---------------------------------------------------------------- the drum kit
// It tells a joke; they play ba-dum-tss. Order and timing have to be right or there's another joke. After every second miss
// in a row they sit and listen to the beat. Only after the last joke does the timing get easier, so nobody is stuck here forever.
static constexpr const char* DRUM_JOKES[] = {
  "Somebody stole my ESC key. Now there's no escape.",
  "My battery got arrested. They're holding it without charge.",
  "I ate a clock once. It was very time consuming.",
  "My space bar quit. Said it needed some space.",
  "I dated a calculator. I could always count on it.",
  "The speaker dumped me. Too much feedback.",
  "Why was the computer cold? It left its Windows open.",
  "I had a great Wi-Fi joke. No connection.",
  "I tried a diet. Lasted about a byte.",
  "I fought a clock. It struck first.",
  "I was going to tell you a memory joke. I forgot it.",
  "I know a joke about my screen. It's a little short.",
  "I've got a joke about paper. It's tearable.",
  "I tried to catch some fog. I mist.",
  "What do you call a fake noodle? An impasta.",
  "I used to hate facial hair. Then it grew on me.",
};
static constexpr int DRUM_JOKE_COUNT = sizeof(DRUM_JOKES) / sizeof(DRUM_JOKES[0]);

class DrumGame {
 public:
  enum class Phase : uint8_t { Demo, Joke, Waiting, Verdict };
  static constexpr uint32_t DEMO_MS[4] = { 250, 402, 698, 1700 }, IGNORED_MS = 5000, GIVE_UP_MS = 1600;   // the beat, once it has finished talking
  static constexpr int MISSES_TO_LISTEN = 2, LISTEN_ROUNDS = 3;

  void start(uint32_t nowMs) { *this = DrumGame(); sinceMs = nowMs; say("Here, it goes like this."); }

  bool listening() const { return phase == Phase::Demo && handsOff; }   // hands off: their hits do nothing, not even a sound
  // A drum was hit. This decides whether it counted.
  void hit(int piece, uint32_t nowMs, uint32_t leftToSayMs) {
    if (listening()) return;
    lastHitMs[piece] = nowMs ? nowMs : 1;
    if (phase == Phase::Joke) {
      if (leftToSayMs > 250) { --jokesTold; judge("No. No. At least wait until I finish the joke. Come on, dude.", nowMs); return; }   // and he tells that one again
      wait(nowMs);   // right on the last word is fine
    }
    if (phase != Phase::Waiting) return;
    ignored = 0;
    if (piece != count) { missed("Wrong. It goes A, then S, then L. Play the line, man.", nowMs); return; }
    when[count++] = nowMs;
    if (count < 3) return;
    const int first = (int)(when[1] - when[0]), second = (int)(when[2] - when[1]), slack = misses >= DRUM_JOKE_COUNT + 6 ? 1400 : misses >= DRUM_JOKE_COUNT ? 300 : 0;
    if (first < 56 || second < 80) missed("Too fast. It's blending together.", nowMs);
    else if (first > 420 + slack) missed("Too slow. Pick it up. Again.", nowMs);
    else if (second > 800 + slack) missed("You let it hang. Again.", nowMs);
    else if (!slack && second * 10 < first * 8) missed("Close. Ba-dum is quick. Then the tss. Again.", nowMs);
    else { won = true; judge(nullptr, nowMs); }
  }
  // `lineOver`: it finished talking a moment ago. Returns true when they've got it.
  bool update(uint32_t nowMs, uint32_t leftToSayMs, bool lineOver) {
    const uint32_t passed = nowMs - sinceMs;
    switch (phase) {
      case Phase::Demo:
        if (leftToSayMs && !demoHits) { sinceMs = nowMs; break; }
        while (demoHits < 3 && passed >= DEMO_MS[demoHits]) { lastHitMs[demoHits] = nowMs ? nowMs : 1; toPlay = demoHits++; return false; }
        if (passed >= DEMO_MS[3]) { demoHits = 0; sinceMs = nowMs; if (--rounds <= 0) { handsOff = false; nextJoke(nowMs); } }
        break;
      case Phase::Joke: if (leftToSayMs == 0) wait(nowMs); break;
      case Phase::Waiting:
        if (count && nowMs - when[count - 1] > GIVE_UP_MS) missed("That was half of the ba-dum-tss.", nowMs);
        else if (!count && ignored < 2 && passed > IGNORED_MS) { ++ignored; judge("Really? Nothing? That was my best one.", nowMs); }
        break;   // the third time nobody plays, it waits quietly
      case Phase::Verdict:
        if (won) return true;
        if (lineOver) { if (missesInARow >= MISSES_TO_LISTEN) listen(nowMs); else nextJoke(nowMs); }
        break;
    }
    return false;
  }
  // The demonstration's own hits, one at a time, or -1.
  int takeDemoHit() { int piece = toPlay; toPlay = -1; return piece; }

  Phase phase = Phase::Demo;
  const char* line = "";
  uint16_t lineNumber = 0;        // goes up whenever there is something new to say
  uint32_t lastHitMs[3] = {};
  int count = 0, misses = 0, jokesTold = 0;
  bool won = false;

 private:
  void say(const char* words) { line = words; ++lineNumber; }
  void wait(uint32_t nowMs) { phase = Phase::Waiting; sinceMs = nowMs; count = 0; }
  void nextJoke(uint32_t nowMs) { phase = Phase::Joke; sinceMs = nowMs; count = 0; say(DRUM_JOKES[jokesTold++ % DRUM_JOKE_COUNT]); }
  void judge(const char* words, uint32_t nowMs) { phase = Phase::Verdict; sinceMs = nowMs; if (words) { ++misses; say(words); } }
  void missed(const char* words, uint32_t nowMs) { ++missesInARow; judge(words, nowMs); }   // they played it, but wrong
  void listen(uint32_t nowMs) { phase = Phase::Demo; sinceMs = nowMs; missesInARow = demoHits = 0; rounds = LISTEN_ROUNDS; handsOff = true; say("Okay, stop. Hands off. Just listen to the beat."); }
  uint32_t when[3] = {}, sinceMs = 0;
  int demoHits = 0, toPlay = -1, ignored = 0, missesInARow = 0, rounds = 1;
  bool handsOff = false;
};

// ---------------------------------------------------------------- the math
// The kind people argue about online: all of it is order of operations. `bait` is the answer you get by going wrong, and
// `halfway` is the same sum with the hard part done, for somebody who needs it.
struct MathQuestion { const char* sum; uint8_t answer, bait; const char* halfway; };
static constexpr int MATH_LEVELS = 3, MATH_CHOICES = 4;   // one from each level, so it gets worse
static constexpr MathQuestion MATH_QUESTIONS[MATH_LEVELS][MATH_CHOICES] = {
  { { "2 + 2 x 2", 6, 8, "2 + 4" }, { "8 - 2 x 3", 2, 18, "8 - 6" }, { "10 - 2 + 3", 11, 5, "8 + 3" }, { "5 + 5 x 2", 15, 20, "5 + 10" } },
  { { "3 + 3 x 3 - 3", 9, 15, "3 + 9 - 3" }, { "1 + 1 x 0 + 1", 2, 1, "1 + 0 + 1" }, { "2 + 3 x (4 - 1)", 11, 15, "2 + 9" }, { "12 - 4 / 2 + 1", 11, 5, "12 - 2 + 1" } },
  { { "6 / 2(1 + 2)", 9, 1, "3 x 3" }, { "8 / 2(2 + 2)", 16, 1, "4 x 4" }, { "60 / 5(7 - 5)", 24, 6, "12 x 2" }, { "7 + 7 / 7 + 7 x 7 - 7", 50, 56, "7 + 1 + 49 - 7" } },
};

class MathGame {
 public:
  static constexpr int QUESTIONS = MATH_LEVELS;

  void start(uint32_t seed) {
    *this = MathGame();
    for (int level = 0; level < MATH_LEVELS; ++level) { seed = seed * 1103515245u + 12345u; chosen[level] = (uint8_t)((seed >> 16) % MATH_CHOICES); }
    say("First one. Type in the answer, then OK.");
  }
  const MathQuestion& question() const { const int level = index < QUESTIONS ? index : QUESTIONS - 1; return MATH_QUESTIONS[level][chosen[level]]; }
  void digit(char d) { if (typedCount < 2) { typed[typedCount++] = d; typed[typedCount] = 0; } }
  void erase() { if (typedCount) typed[--typedCount] = 0; }
  enum class Result : uint8_t { Empty, Wrong, Right, Won };
  Result submit() {
    if (!typedCount) { say("You must type a number. That's how math works."); return Result::Empty; }
    int value = 0; for (int i = 0; i < typedCount; ++i) value = value * 10 + typed[i] - '0';
    typed[0] = 0; typedCount = 0;
    if (value == question().answer) {
      wrongHere = 0;
      if (++index == QUESTIONS) return Result::Won;
      say(index == 1 ? "Good. Here's another." : "Correct again. Last one.");
      return Result::Right;
    }
    static constexpr const char* ROASTS[] = {
      "Nope. I once met a kindergartener who got that one.", "Wrong. Need paper or something? Seriously...", "That's at least a number, I'll give you that.",
      "Still no. I can wait. I've got some battery to spare.", "Were you even reading the question?", "Somewhere, a math teacher just cried.",
    };
    ++wrongHere; ++wrongInAll;
    const int away = value - question().answer;
    say(value == question().bait ? "Ha, that's what the comment section said too. Wrong." : wrongHere == 1 && (away == 1 || away == -1) ? "So close. But still wrong." : ROASTS[(wrongInAll - 1) % 6]);
    return Result::Wrong;
  }
  // What helps: the rule after two misses, half of the work after four. Nobody is stuck here forever.
  int help() const { return wrongHere >= 4 ? 2 : wrongHere >= 2 ? 1 : 0; }
  const char* verdict() const { return wrongInAll ? "Hey, mistakes were made, but you got there." : "Three for three. You know ball."; }

  int index = 0, wrongHere = 0, wrongInAll = 0;
  char typed[3] = {};
  const char* line = "";
  uint16_t lineNumber = 0;
 private:
  void say(const char* words) { line = words; ++lineNumber; }
  uint8_t chosen[MATH_LEVELS] = {};
  int typedCount = 0;
};
