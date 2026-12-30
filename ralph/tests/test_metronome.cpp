// REQUIRES: metronome.h
// Metronome timing. The click itself is played on the device; this is the math behind it.
//
// DeckOS/metronome.h (plain C++):
//   static const int METRONOME_SLOWEST_BPM = 30, METRONOME_FASTEST_BPM = 600;
//   int clampTempo(int beatsPerMinute);                       // into 30..600
//   uint32_t beatIntervalMicroseconds(int beatsPerMinute);    // 60,000,000 / clamped tempo
//   // Beat 0 of every bar is the accented (higher) click. beatsPerBar 0 or 1 = no accents at all.
//   bool beatIsAccent(uint32_t beatIndex, int beatsPerBar);
//   // Tap tempo: tap times in ms, oldest first. Uses the average of the last (up to) 4 intervals.
//   // Fewer than 2 taps -> 0. A gap over 2 s starts over: only taps after the last long gap count.
//   int tempoFromTaps(const uint32_t* tapTimesMs, int tapCount);
#include "test_support.h"
#include "metronome.h"

int main() {
  CHECK_EQUAL_INT(clampTempo(120), 120, "in range");
  CHECK_EQUAL_INT(clampTempo(10), 30, "too slow");
  CHECK_EQUAL_INT(clampTempo(999), 600, "too fast");
  CHECK_EQUAL_INT(beatIntervalMicroseconds(120), 500000, "120 bpm = 0.5 s");
  CHECK_EQUAL_INT(beatIntervalMicroseconds(60), 1000000, "60 bpm = 1 s");
  CHECK_EQUAL_INT(beatIntervalMicroseconds(5), 2000000, "clamped to 30 bpm");
  CHECK_EQUAL_INT(beatIntervalMicroseconds(90), 666666, "90 bpm, whole microseconds");

  CHECK(beatIsAccent(0, 4) && !beatIsAccent(1, 4) && !beatIsAccent(3, 4) && beatIsAccent(4, 4) && beatIsAccent(8, 4), "4/4 accents");
  CHECK(beatIsAccent(0, 3) && !beatIsAccent(2, 3) && beatIsAccent(3, 3) && beatIsAccent(6, 3), "3/4 accents");
  CHECK(!beatIsAccent(0, 1) && !beatIsAccent(0, 0) && !beatIsAccent(5, 0), "no accents for 0 or 1 beats a bar");

  uint32_t steady[] = { 1000, 1500, 2000, 2500, 3000 };
  CHECK_EQUAL_INT(tempoFromTaps(steady, 5), 120, "steady taps at 0.5 s");
  uint32_t two[] = { 0, 1000 };
  CHECK_EQUAL_INT(tempoFromTaps(two, 2), 60, "two taps");
  uint32_t one[] = { 500 };
  CHECK_EQUAL_INT(tempoFromTaps(one, 1), 0, "one tap is not enough");
  uint32_t many[] = { 0, 2000, 2400, 2800, 3200, 3600, 4000 };   // first interval 2 s is not "over 2 s", but only the last 4 count
  CHECK_EQUAL_INT(tempoFromTaps(many, 7), 150, "last four intervals only (0.4 s)");
  uint32_t restart[] = { 0, 500, 1000, 5000, 5600, 6200 };        // a 4 s gap: start over from 5000
  CHECK_EQUAL_INT(tempoFromTaps(restart, 6), 100, "a long gap starts over");
  uint32_t frantic[] = { 0, 50, 100, 150 };
  CHECK_EQUAL_INT(tempoFromTaps(frantic, 4), 600, "clamped to 600");

  return finishTests("Metronome");
}
