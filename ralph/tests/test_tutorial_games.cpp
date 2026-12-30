// PC checks for the tutorial's games (DeckOS/tutorial_games.h): the song, ba-dum-tss and the math.
// REQUIRES: tutorial_games.h
#include "tutorial_games.h"
#include "test_support.h"
#include <random>
#include <set>
#include <string>
#include <vector>

// Plays one attempt at the drums from a fresh joke. The gaps are in ms. Returns what he says, or "" for yes.
static std::string attempt(DrumGame& drums, uint32_t& now, int first, int second, const int order[3], int early = 0) {
  while (drums.phase != DrumGame::Phase::Joke) drums.update(now += 16, 0, true);
  if (early) { drums.hit(0, now += 16, 2000); return drums.won ? "" : drums.line; }
  drums.update(now += 16, 0, false);   // he has finished talking
  now += 400; drums.hit(order[0], now, 0); now += first; drums.hit(order[1], now, 0); now += second; drums.hit(order[2], now, 0);
  return drums.won ? "" : drums.line;
}

// Works a sum out by the rules: brackets, then times and divide from left to right, then plus and minus. 2(3) means times.
static int product(const char*& p); static int total(const char*& p);
static void skip(const char*& p) { while (*p == ' ') ++p; }
static int value(const char*& p) { skip(p); int v = 0; if (*p == '(') { ++p; v = total(p); skip(p); ++p; } else while (*p >= '0' && *p <= '9') v = v * 10 + *p++ - '0'; skip(p); return v; }
static int product(const char*& p) { int v = value(p); for (;;) { if (*p == 'x') { ++p; v *= value(p); } else if (*p == '/') { ++p; v /= value(p); } else if (*p == '(') v *= value(p); else return v; } }
static int total(const char*& p) { int v = product(p); for (;;) { if (*p == '+') { ++p; v += product(p); } else if (*p == '-') { ++p; v -= product(p); } else return v; } }
static int workOut(const char* sum) { return total(sum); }

int main() {
  // ---- the song
  int lanes[4] = {}; for (int i = 0; i < SONG_NOTE_COUNT; ++i) { ++lanes[SONG_NOTES[i].lane]; if (i) CHECK(songNoteMs(i) - songNoteMs(i - 1) >= SONG_EIGHTH_MS, "notes come one at a time, in order"); CHECK(songNoteMs(i) < SONG_LENGTH_MS - 500, "before the end"); }
  CHECK(lanes[0] >= 4 && lanes[1] >= 4 && lanes[2] >= 4 && lanes[3] >= 4, "all four keys get something to do"); CHECK(SONG_LENGTH_MS >= 30000 && SONG_LENGTH_MS <= 35000 && songNoteMs(0) >= RhythmGame::FALL_MS, "half a minute, and the first note is seen coming");
  { RhythmGame game; game.start(500); game.begin(500); int note;
    for (int i = 0; i < SONG_NOTE_COUNT; ++i) { uint32_t now = 500 + songNoteMs(i); game.update(now); CHECK(game.hit(SONG_NOTES[i].lane, now, note) == RhythmGame::Result::Clean && note == i, "right on the line"); }
    CHECK(game.percent() == 100 && game.bestStreak == SONG_NOTE_COUNT, "a perfect run is 100"); CHECK(!game.update(500 + SONG_LENGTH_MS - 1) && game.update(500 + SONG_LENGTH_MS), "and it ends with the music"); }
  { RhythmGame game; game.start(0); game.begin(0); int note; const uint32_t due = songNoteMs(0);
    CHECK(game.hit(3, due, note) == RhythmGame::Result::Nothing && note == -1, "the wrong key hits nothing"); CHECK(game.hit(0, due - 200, note) == RhythmGame::Result::Nothing, "too early hits nothing");
    CHECK(game.hit(0, due + 140, note) == RhythmGame::Result::Hit, "a bit late is fine"); CHECK(game.hit(0, due + 141, note) == RhythmGame::Result::Nothing, "once each"); }
  { RhythmGame game; game.start(0); game.begin(0); CHECK(game.update(SONG_LENGTH_MS) && game.percent() == 0 && game.verdict()[0], "doing nothing still gets to the end"); }

  { RhythmGame game; game.start(0); uint32_t now = 0; for (int lane : { 0, 0, 2, 3, 2 }) game.find(lane, now += 500); CHECK(!game.update(now += 60000) && game.warmingUp() && game.songMs(now) == 0 && !game.found(1) && game.found(3), "the song waits for the last key, however long");
    game.find(1, now); CHECK(!game.update(now + 800) && game.warmingUp() && game.allFound(), "a moment to get ready"); game.find(0, now + 850); CHECK(!game.update(now + 900) && !game.warmingUp() && game.startMs() == now + 900 && !game.hits, "then the count-in, whatever else they hit");
    for (int lane = 0; lane < 4; ++lane) CHECK(SONG_NOTES[RhythmGame::noteForLane(lane)].lane == lane && (!lane || SONG_NOTES[RhythmGame::noteForLane(lane)].pitch > SONG_NOTES[RhythmGame::noteForLane(lane - 1)].pitch), "each key has its own note while they find it"); }

  // ---- ba-dum-tss
  const int right[3] = { 0, 1, 2 }, wrong[3] = { 0, 2, 1 }, twice[3] = { 0, 0, 2 };
  { DrumGame drums; uint32_t now = 100; drums.start(now); int shown = 0; for (int i = 0; i < 250 && drums.phase == DrumGame::Phase::Demo; ++i) { drums.update(now += 16, 0, true); int piece = drums.takeDemoHit(); if (piece >= 0) { CHECK_EQUAL_INT(piece, shown, "he shows how it goes first, in order"); ++shown; } }
    CHECK_EQUAL_INT(shown, 3, "all three drums"); CHECK(drums.phase == DrumGame::Phase::Joke, "then a joke"); CHECK(attempt(drums, now, 190, 370, right).empty(), "played like he showed it, that's it"); CHECK(drums.update(now + 16, 0, true), "and they're through"); }
  struct Try { int first, second; bool good; };
  for (Try t : { Try{ 90, 180, true }, { 152, 296, true }, { 60, 90, true }, { 200, 400, true }, { 400, 700, true }, { 250, 210, true }, { 40, 300, false }, { 200, 60, false }, { 700, 300, false }, { 200, 1100, false }, { 400, 150, false } }) {
    DrumGame drums; uint32_t now = 0; drums.start(now); std::string says = attempt(drums, now, t.first, t.second, right); char what[80]; snprintf(what, sizeof(what), "ba %d dum %d tss is %s", t.first, t.second, t.good ? "right" : "wrong");
    CHECK(says.empty() == t.good, what); if (!t.good) { while (drums.phase == DrumGame::Phase::Verdict) drums.update(now += 16, 0, true); CHECK(drums.jokesTold == 2, "so there's another joke"); }
  }
  { DrumGame drums; uint32_t now = 0; drums.start(now); CHECK(attempt(drums, now, 200, 400, wrong) == "Wrong. It goes A, then S, then L. Play the line, man.", "the order matters"); CHECK(!attempt(drums, now, 200, 400, twice).empty(), "so does each drum");
    CHECK(attempt(drums, now, 200, 400, right).empty(), "and right is still right"); CHECK_EQUAL_INT(drums.jokesTold, 3, "two misses, then the third joke"); }
  { DrumGame drums; uint32_t now = 0; drums.start(now); while (drums.phase != DrumGame::Phase::Joke) drums.update(now += 16, 0, true); const std::string joke = drums.line;
    for (int i = 0; i < 4; ++i) { CHECK(attempt(drums, now, 0, 0, right, 1) == "No. No. At least wait until I finish the joke. Come on, dude.", "he doesn't like being interrupted"); while (drums.phase != DrumGame::Phase::Joke) { CHECK(!drums.listening(), "that isn't a problem with the beat"); drums.update(now += 16, 0, true); } CHECK(joke == drums.line, "so he tells that one again"); } }
  { DrumGame drums; uint32_t now = 0; drums.start(now); attempt(drums, now, 700, 300, right); drums.update(now += 16, 0, true); CHECK(drums.phase == DrumGame::Phase::Joke, "one miss is just another joke"); attempt(drums, now, 200, 1100, right); drums.update(now += 16, 0, true); CHECK(drums.listening(), "two in a row: sit and listen"); drums.takeDemoHit();
    for (int i = 0; i < 100; ++i) { drums.update(now += 16, 900, false); CHECK(drums.takeDemoHit() == -1, "not while he's still talking"); }
    std::vector<uint32_t> at; std::string order; while (drums.phase == DrumGame::Phase::Demo) { drums.hit(0, now, 0); drums.hit(2, now, 0); drums.update(now += 4, 0, true); const int piece = drums.takeDemoHit(); if (piece >= 0) { at.push_back(now); order += (char)('0' + piece); } }
    CHECK_EQUAL_TEXT(order.c_str(), "012012012", "three times, and their own hits do nothing"); for (size_t i = 0; i + 2 < at.size(); i += 3) CHECK(abs((int)(at[i + 1] - at[i]) - 152) <= 8 && abs((int)(at[i + 2] - at[i + 1]) - 296) <= 8, "a fifth quicker than it used to be"); CHECK(drums.phase == DrumGame::Phase::Joke && !drums.listening(), "then another joke");
    CHECK(attempt(drums, now, 152, 296, right).empty(), "played back the way he showed it, that's it"); }
  { DrumGame drums; uint32_t now = 0; drums.start(now); std::set<std::string> heard; int before = -1;   // left alone, he stops by himself
    for (int i = 0; i < 20000; ++i) { drums.update(now += 16, 0, true); if (drums.phase == DrumGame::Phase::Joke) heard.insert(drums.line); if (i == 15000) before = drums.jokesTold; }
    CHECK(before == 3 && drums.jokesTold == 3 && drums.phase == DrumGame::Phase::Waiting, "after two ignored jokes he waits quietly"); drums.hit(0, now, 0); drums.hit(1, now + 200, 0); drums.hit(2, now + 600, 0); CHECK(drums.won, "and they can still play"); }
  { DrumGame drums; uint32_t now = 0; drums.start(now); int tries = 0; while (!attempt(drums, now, 650, 1000, right).empty() && ++tries < 60); CHECK(tries >= DRUM_JOKE_COUNT && tries <= DRUM_JOKE_COUNT + 2, "all the jokes first, then it gets easier, so slow hands get there"); CHECK(DRUM_JOKE_COUNT >= 15, "fifteen terrible jokes at least"); }
  { DrumGame drums; uint32_t now = 0; drums.start(now); for (int i = 0; i < 40; ++i) attempt(drums, now, 200, 300, wrong); CHECK(!drums.won, "but never without the right order"); std::set<std::string> all(DRUM_JOKES, DRUM_JOKES + DRUM_JOKE_COUNT); CHECK_EQUAL_INT(all.size(), DRUM_JOKE_COUNT, "no joke is in there twice"); }

  // ---- the math
  for (const auto& level : MATH_QUESTIONS) for (const MathQuestion& q : level) {
    CHECK_EQUAL_INT(workOut(q.sum), q.answer, q.sum); CHECK_EQUAL_INT(workOut(q.halfway), q.answer, q.halfway); CHECK(q.bait != q.answer && q.answer < 100, "the bait is wrong, and the answer fits");
  }
  std::set<std::string> seen;
  for (uint32_t seed = 1; seed < 300; ++seed) {
    MathGame math; math.start(seed); bool right = true;
    for (int i = 0; i < MathGame::QUESTIONS; ++i) { seen.insert(math.question().sum); const int answer = math.question().answer; if (answer > 9) math.digit((char)('0' + answer / 10)); math.digit((char)('0' + answer % 10)); right = right && math.submit() == (i == 2 ? MathGame::Result::Won : MathGame::Result::Right); }
    if (!right || seed == 1) CHECK(right, "right is right");
  }
  CHECK_EQUAL_INT(seen.size(), MATH_LEVELS * MATH_CHOICES, "every question gets its turn");
  { MathGame math; math.start(5); CHECK(math.submit() == MathGame::Result::Empty && math.wrongInAll == 0, "OK by itself isn't a wrong answer"); std::set<std::string> digs;
    for (int i = 0; i < 40; ++i) { math.digit('9'); math.digit('9'); math.digit('9'); CHECK(!strcmp(math.typed, "99"), "two digits at most"); CHECK(math.submit() == MathGame::Result::Wrong && math.index == 0, "wrong never gets past him"); digs.insert(math.line); CHECK(math.help() == (i >= 3 ? 2 : i >= 1 ? 1 : 0), "help comes after two misses, more after four"); }
    CHECK(digs.size() >= 6, "he has more than one way to say it"); math.digit('4'); math.digit('2'); math.erase(); CHECK(!strcmp(math.typed, "4"), "DEL takes one off"); math.erase(); math.erase(); CHECK(!math.typed[0], "and stops at nothing");
    MathGame close; close.start(5); int near = close.question().answer + 1; CHECK(near != close.question().bait, "not the bait"); if (near > 9) close.digit('1'); close.digit((char)('0' + near % 10)); close.submit(); CHECK(!strcmp(close.line, "So close. But still wrong."), "one off gets its own dig"); }
  { MathGame math; math.start(1); while (math.index < 2) { const int a = math.question().answer; if (a > 9) math.digit((char)('0' + a / 10)); math.digit((char)('0' + a % 10)); math.submit(); } const int b = math.question().bait; if (b > 9) math.digit((char)('0' + b / 10)); math.digit((char)('0' + b % 10)); math.submit(); CHECK(!strcmp(math.line, "Ha, that's what the comment section said too. Wrong."), "the famous wrong answer gets its own line"); }
  CHECK(laneOf(SONG_KEYS, 'k') == 2 && laneOf(DRUM_KEYS, 'l') == 2 && laneOf(DRUM_KEYS, 'k') == -1, "each game knows its keys");
  return finishTests("tutorial_games");
}
