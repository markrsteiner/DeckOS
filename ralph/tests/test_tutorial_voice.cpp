// PC checks for how the Cardputer talks (DeckOS/tutorial_voice.h): the pace of the words, a vowel for each syllable that
// always sounds the same, a tune that is in tune, and sounds that never clip, click or go on too long.
// REQUIRES: tutorial_voice.h
#include "tutorial_voice.h"
#include "test_support.h"
#include <string>
#include <vector>

static std::vector<int16_t> speak(const SpeechLine& line, int blockSize) {
  std::vector<int16_t> sound((line.durationMs() + 400) * VOICE_RATE / 1000); WahVoice voice; voice.reset();
  for (size_t at = 0; at < sound.size(); at += blockSize) voice.render(line, at * 1000.0f / VOICE_RATE, sound.data() + at, (int)(sound.size() - at < (size_t)blockSize ? sound.size() - at : blockSize));
  return sound;
}
static int loudest(const std::vector<int16_t>& s, float fromMs, float toMs) { int peak = 0; for (size_t i = (size_t)(fromMs * VOICE_RATE / 1000); i < (size_t)(toMs * VOICE_RATE / 1000) && i < s.size(); ++i) { int v = s[i] < 0 ? -s[i] : s[i]; if (v > peak) peak = v; } return peak; }

// How strong one frequency is in a piece of sound.
template <class Sample> static double strength(const Sample* s, int count, double hz) { double a = 0, b = 0; for (int i = 0; i < count; ++i) { const double w = 0.5 - 0.5 * cos(6.283185307 * i / count), t = 6.283185307 * hz * i / VOICE_RATE; a += s[i] * w * cos(t); b += s[i] * w * sin(t); } return sqrt(a * a + b * b) / count; }
// What a vowel sounds like at one moment: how loud it is in twelve bands, each compared with the average, in dB.
struct Color { double band[12]; };
static Color colorOf(const std::vector<int16_t>& sound, const SpeechLine::Syllable& s, float where) {
  static const int EDGES[13] = { 240, 380, 520, 680, 840, 1020, 1220, 1450, 1720, 2050, 2400, 2800, 3300 };
  const int count = VOICE_RATE * 40 / 1000, start = (int)((s.startMs + s.lengthMs * where) * VOICE_RATE / 1000) - count / 2; Color c; double mean = 0;
  for (int b = 0; b < 12; ++b) { double sum = 1; for (int hz = EDGES[b]; hz < EDGES[b + 1]; hz += 20) { const double one = strength(sound.data() + start, count, hz); sum += one * one; } c.band[b] = 10 * log10(sum); mean += c.band[b] / 12; }
  for (double& b : c.band) b -= mean; return c;
}
static double apart(const Color& a, const Color& b) { double sum = 0; for (int i = 0; i < 12; ++i) sum += (a.band[i] - b.band[i]) * (a.band[i] - b.band[i]); return sqrt(sum / 12); }
static int nearestVowel(const Color& c, const Color* known) { int best = 0; for (int v = 1; v < 5; ++v) if (apart(c, known[v]) < apart(c, known[best])) best = v; return best; }

int main() {
  const char* words = "Hello. Press OK to start.";
  SpeechLine line; line.set(words);
  CHECK_EQUAL_INT(line.lettersShown(0), 0, "nothing at first"); CHECK_EQUAL_INT(line.lettersShown(line.durationMs()), strlen(words), "all of it at the end"); CHECK_EQUAL_INT(line.lettersShown(0xFFFFFFF0u), strlen(words), "however long ago");
  int before = 0; bool forward = true; uint32_t afterHello = 0, press = 0; for (uint32_t t = 0; t < line.durationMs(); ++t) { int shown = line.lettersShown(t); forward = forward && shown >= before && shown <= before + 1; if (shown == 6 && !afterHello) afterHello = t; if (shown == 8 && !press) press = t; before = shown; }
  CHECK(forward, "one letter at a time, never backwards"); CHECK(press - afterHello > 350, "a breath after a full stop");
  const float perSecond = strlen(words) * 1000.0f / line.durationMs(); CHECK(perSecond > 9 && perSecond < 20, "about as fast as a person talks");
  SpeechLine slow; slow.set(words, 1.3f); CHECK(slow.durationMs() > line.durationMs() * 1.2f, "and it can take its time");

  struct Count { const char* word; int sounds; }; for (Count c : { Count{ "wah", 1 }, { "Cardputer", 3 }, { "one", 1 }, { "FN", 1 }, { "512", 1 }, { "wah wah wah", 3 }, { "", 0 }, { "...", 0 } }) { SpeechLine l; l.set(c.word); CHECK_EQUAL_INT(l.syllableCount(), c.sounds, c.word); }
  { SpeechLine ask, tell; ask.set("What do you hold?"); tell.set("What do you hold."); CHECK(ask.syllable(ask.syllableCount() - 1).bend > 0.2f && tell.syllable(tell.syllableCount() - 1).bend < 0, "questions go up, statements go down"); }
  { char huge[400]; memset(huge, 'a', 399); huge[399] = 0; SpeechLine l; l.set(huge); CHECK(l.length() == SpeechLine::MAX_LETTERS, "a line that is too long is cut, not overrun"); l.set(nullptr); CHECK(l.length() == 0 && l.mouth(10) == 0, "nothing to say is fine"); for (int i = 0; i < 398; ++i) huge[i] = i % 2 ? ' ' : 'a'; l.set(huge); CHECK(l.syllableCount() <= SpeechLine::MAX_SYLLABLES, "nor too many sounds"); }

  std::vector<int16_t> sound = speak(line, 800);
  bool heard = true; for (int i = 0; i < line.syllableCount(); ++i) heard = heard && loudest(sound, line.syllable(i).startMs, line.syllable(i).startMs + line.syllable(i).lengthMs) > 6000; CHECK(heard, "every syllable can be heard");
  const SpeechLine::Syllable& hello = line.syllable(1); CHECK(loudest(sound, hello.startMs + hello.lengthMs + 60.0f, line.syllable(2).startMs) < 1500, "and it's quiet between sentences"); CHECK(loudest(sound, 0, 1e6f) < 32000, "without clipping"); CHECK(loudest(sound, line.durationMs() + 250.0f, 1e6f) < 300, "silent afterwards");
  int jump = 0; for (size_t i = 1; i < sound.size(); ++i) { int d = sound[i] - sound[i - 1]; if (d < 0) d = -d; if (d > jump) jump = d; } CHECK(jump < 24000, "no clicks"); (void)jump;
  { std::vector<int16_t> pieces = speak(line, 160); int off = 0; for (size_t i = 0; i < sound.size(); ++i) { int d = sound[i] - pieces[i]; if (d < 0) d = -d; if (d > off) off = d; } CHECK(off < 1200, "it sounds the same in any size of piece"); }
  { bool open = false, shut = false; for (uint32_t t = 0; t < line.durationMs() + 500; t += 5) { float m = line.mouth(t); CHECK(m >= 0 && m <= 1.01f, "the mouth stays on the face"); open = open || m > 0.8f; shut = shut || m == 0; } CHECK(open && shut, "it opens and shuts"); }

  // the vowels: which letters, then what comes out of the speaker
  struct Spelled { const char* word; const char* sounds; }; for (Spelled w : { Spelled{ "Cardputer", "aue" }, { "you", "i>u" }, { "banana", "aaa" }, { "FN", "e" }, { "8", "e" }, { "name", "a" }, { "Okay", "oa>i" }, { "hotkeys", "oe>i" }, { "quick", "u>i" } }) {
    SpeechLine l; l.set(w.word); std::string got; for (int i = 0; i < l.syllableCount(); ++i) { got += "aeiou"[l.syllable(i).vowel]; if (l.syllable(i).lastVowel != l.syllable(i).vowel) { got += '>'; got += "aeiou"[l.syllable(i).lastVowel]; } } CHECK_EQUAL_TEXT(got.c_str(), w.sounds, w.word); }
  Color known[5]; const char* TEACH[5] = { "ma pa la, sat fan bad", "me pe le, set fen bed", "mi pi li, sit fin bid", "mo po lo, sot fon bod", "mu pu lu, sut fun bud" };   // learned from a few pitches, then asked in other words
  for (int v = 0; v < 5; ++v) { SpeechLine l; l.set(TEACH[v], 1.6f); const std::vector<int16_t> said = speak(l, 800); known[v] = Color{}; for (int i = 0; i < l.syllableCount(); ++i) { const Color one = colorOf(said, l.syllable(i), 0.5f); for (int b = 0; b < 12; ++b) known[v].band[b] += one.band[b] / l.syllableCount(); } }
  for (int a = 0; a < 5; ++a) for (int b = 0; b < a; ++b) { char what[60]; snprintf(what, sizeof(what), "%c and %c sound different (%.1f dB)", "AEIOU"[a], "AEIOU"[b], apart(known[a], known[b])); CHECK(apart(known[a], known[b]) > 3.5, what); }
  int told = 0, asked = 0; double quietest = 1e9, loudestOne = 0;
  for (const char* words : { "mat, grab. Class? ANT", "help, best. Then? TEN", "big, trick. Sing? MIX", "not, drop. Lots? GOT", "bug, just. Drums? FUN", "Cardputer. Banana. Hotdogs! Hello. Unplug. Piano. Problem? Wicked. Bucket." }) {
    SpeechLine l; l.set(words, 1.3f); std::vector<int16_t> said = speak(l, 800);
    for (int i = 0; i < l.syllableCount(); ++i) { const SpeechLine::Syllable& s = l.syllable(i); if (s.vowel != s.lastVowel) continue; ++asked; const int heard = nearestVowel(colorOf(said, s, 0.5f), known); if (heard == s.vowel) ++told; else printf("  \"%s\" sound %d: %c heard as %c\n", words, i, "AEIOU"[s.vowel], "AEIOU"[heard]);
      double energy = 0; const int from = (int)((s.startMs + s.lengthMs * 0.5f) * 16) - 320; for (int k = 0; k < 640; ++k) energy += (double)said[from + k] * said[from + k] / 640; energy = sqrt(energy); if (energy < quietest) quietest = energy; if (energy > loudestOne) loudestOne = energy; } }
  printf("  vowels told apart: %d of %d, loudness %d to %d\n", told, asked, (int)quietest, (int)loudestOne); CHECK(asked > 30 && told == asked, "every vowel can be told in any word, high or low"); CHECK(quietest > 4000 && loudestOne < quietest * 2.6, "and none is much louder than another");
  { SpeechLine l; l.set("you.", 1.3f); std::vector<int16_t> said = speak(l, 800); CHECK(nearestVowel(colorOf(said, l.syllable(0), 0.22f), known) == 2 && nearestVowel(colorOf(said, l.syllable(0), 0.8f), known) == 4, "\"you\" goes from ee to oo"); }

  int8_t hit[16000]; for (DrumSound drum : { DrumSound::Snare, DrumSound::Tom, DrumSound::Cymbal, DrumSound::Kick, DrumSound::Hat }) { int count = renderDrum(drum, hit, 9600), peak = 0; for (int i = 0; i < count; ++i) if (abs(hit[i]) > peak) peak = abs(hit[i]); CHECK(count > 500 && count <= 9600 && peak > 25 && abs(hit[count - 1]) < 8, "each drum sounds, and fades to nothing"); }
  CHECK(renderDrum(DrumSound::Cymbal, hit, 100) == 100, "never more than there's room for");
  for (int i = 0; i < SONG_NOTE_COUNT; ++i) { int count = renderPluck(songNoteHz(i), 0.45f, hit, 9600), peak = 0, crossings = 0; for (int k = 0; k < count; ++k) { if (abs(hit[k]) > peak) peak = abs(hit[k]); if (k && hit[k - 1] < 0 && hit[k] >= 0) ++crossings; } CHECK(peak > 50 && abs(hit[count - 1]) < 4, "each note rings and stops");
    double best = 0, at = 0; const double want = songNoteHz(i); for (double cents = -60; cents <= 60; cents += 2) { const double one = strength(hit + 800, 5600, want * pow(2, cents / 1200)); if (one > best) { best = one; at = cents; } } CHECK(fabs(at) <= 8, "and is in tune"); }
  { std::string tune; for (const SongNote& n : SONG_NOTES) tune += n.pitch == 5 ? 'C' : n.pitch == 7 ? 'D' : n.pitch == 9 ? 'E' : n.pitch == 10 ? 'F' : n.pitch == 12 ? 'G' : '?'; CHECK_EQUAL_TEXT(tune.c_str(), "EEEEEEEGCDEFFFFFEEEEEDDEDGEEEEEEEGCDEFFFFFEEEEGGFDC", "it's Jingle Bells"); }
  { int count = renderBlip(500, 1300, 0.2f, hit, 9600); CHECK(count == 3200 && abs(hit[0]) < 4 && abs(hit[count - 1]) < 4, "a blip starts and ends quietly"); }
  { SongBacking song; std::vector<int16_t> all((size_t)SONG_LENGTH_MS * VOICE_RATE / 1000); for (size_t at = 0; at < all.size(); at += 800) song.render(at * 1000.0f / VOICE_RATE, all.data() + at, (int)(all.size() - at < 800 ? all.size() - at : 800));
    CHECK(loudest(all, 0, 1e6f) < 32700, "the band doesn't clip"); bool playing = true; for (int bar = 0; bar < SONG_EIGHTHS / 8; ++bar) playing = playing && loudest(all, SONG_COUNT_IN_MS + bar * 8.0f * SONG_EIGHTH_MS, SONG_COUNT_IN_MS + bar * 8.0f * SONG_EIGHTH_MS + 150) > 8000; CHECK(playing, "there's a beat in every bar"); CHECK(loudest(all, 0, 60) > 3000 && loudest(all, 300, 430) < 200, "sticks count it in"); }
  for (float t = -3; t < 3; t += 0.01f) CHECK(fabsf(quickSine(t) - sinf(t * 6.2831853f)) < 0.07f, "the quick sine is close enough");
  return finishTests("tutorial_voice");
}
