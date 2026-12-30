// Broken and hostile MP3 data (a radio station can send anything): the decoder must never read or write outside its buffers.
// Every buffer here ends right at a page that can't be touched, so reading a single byte too far stops the test.
// REQUIRES: src/minimp3/minimp3.h mp3_stream_decoder.h
#define MINIMP3_IMPLEMENTATION
#define MINIMP3_ONLY_MP3
#include "src/minimp3/minimp3.h"
#define NOMINMAX
#include <windows.h>
#include "test_support.h"
#include "mp3_stream_decoder.h"
#include <random>
#include <string>
#include <vector>

static const char* doingWhat = "";
static LONG WINAPI sayWhere(EXCEPTION_POINTERS* e) {
  printf("FAIL %s: touched memory that isn't its own (%08lx)\n", doingWhat, (unsigned long)e->ExceptionRecord->ExceptionCode);
  fflush(stdout); TerminateProcess(GetCurrentProcess(), 1); return EXCEPTION_EXECUTE_HANDLER;
}
// `size` bytes that end exactly where forbidden memory begins
struct Guarded {
  uint8_t* base; uint8_t* data; size_t size;
  explicit Guarded(size_t bytes) : size(bytes) {
    const size_t room = (bytes + 4095) / 4096 * 4096 + 4096; DWORD old;
    base = (uint8_t*)VirtualAlloc(nullptr, room, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    VirtualProtect(base + room - 4096, 4096, PAGE_NOACCESS, &old); data = base + room - 4096 - bytes;
  }
  ~Guarded() { VirtualFree(base, 0, MEM_RELEASE); }
};
static std::vector<uint8_t> readFixture(const char* name) {
  std::string path = __FILE__; path = path.substr(0, path.find_last_of("/\\") + 1) + "fixtures/" + name;
  std::vector<uint8_t> bytes; FILE* file = nullptr; if (fopen_s(&file, path.c_str(), "rb") || !file) return bytes;
  int c; while ((c = fgetc(file)) != EOF) bytes.push_back((uint8_t)c); fclose(file); return bytes;
}
static std::mt19937 dice(2612);

// Streams bytes the way the device does, with the window up against forbidden memory. Returns a fingerprint of the sound.
static uint64_t play(const std::vector<uint8_t>& bytes, long* totalSamples = nullptr) {
  Mp3StreamDecoder decoder; decoder.begin(); static Guarded pcm(MP3_MAX_SAMPLES_PER_FRAME * sizeof(int16_t));
  uint64_t print = 1469598103934665603ull; size_t at = 0; long samplesSoFar = 0; bool sane = true;
  while (at < bytes.size()) {
    static Guarded window(4096); const size_t have = bytes.size() - at < 4096 ? bytes.size() - at : 4096;
    uint8_t* start = window.data + 4096 - have; memcpy(start, bytes.data() + at, have);
    size_t used = 0; Mp3FrameInfo info = {}; const int samples = decoder.decodeFrame(start, have, used, (int16_t*)pcm.data, info);
    sane &= used <= have && samples >= 0 && samples <= 1152 && (!samples || info.channels == 1 || info.channels == 2);
    if (!sane) break;
    for (int i = 0; i < samples * info.channels; ++i) print = (print ^ (uint16_t)((int16_t*)pcm.data)[i]) * 1099511628211ull;
    samplesSoFar += samples; if (!used) break; at += used;
  }
  if (!sane) CHECK(false, "the decoder reports sizes that can't be");
  if (totalSamples) *totalSamples = samplesSoFar;
  return print;
}

int main() {
  SetUnhandledExceptionFilter(sayWhere);

  // ---- good files sound exactly as they did before the decoder was updated (fingerprints taken with the version of 2026-11-27)
  struct Known { const char* name; uint64_t print; } known[] = { { "tone_1khz_44k_stereo_128k.mp3", 16495530630939145487ull }, { "tone_1khz_22k_mono_32k.mp3", 12119494214678000667ull }, { "tone_1khz_48k_stereo_vbr.mp3", 14324627877005091587ull }, { "tone_1khz_44k_with_id3.mp3", 9007303212419691061ull } };
  doingWhat = "good files";
  for (const Known& k : known) { const uint64_t now = play(readFixture(k.name)); if (now != k.print) printf("  %s: %lluull\n", k.name, (unsigned long long)now); CHECK(now == k.print, "sounds the same as before the update"); }

  // ---- the part with the bug: compressed sound that runs into the end of the data (minimp3 issue 145)
  doingWhat = "sound data that runs out early"; int tried = 0;
  for (int round = 0; round < 60000; ++round) {
    uint8_t side[64]; for (uint8_t& b : side) b = (uint8_t)dice();
    side[0] = side[1] = 0;
    const uint8_t header[4] = { 0xFF, 0xFB, 0x90, (uint8_t)(round & 1 ? 0xC0 : 0x00) };
    bs_t sideBits; bs_init(&sideBits, side, sizeof(side)); sideBits.limit = 1 << 20;
    L3_gr_info_t gr[4]; memset(gr, 0, sizeof(gr));
    if (L3_read_side_info(&sideBits, gr, header) < 0) continue;
    const size_t bytes = 4 + dice() % 60; Guarded sound(bytes); for (size_t i = 0; i < bytes; ++i) sound.data[i] = round % 3 ? (uint8_t)dice() : round % 2 ? 0xFF : 0;
    bs_t bits; bs_init(&bits, sound.data, (int)bytes); bits.pos = dice() % 32;
    static Guarded out(sizeof(float) * (576 + 4)); static float scale[64]; for (float& s : scale) s = 1;
    L3_huffman((float*)out.data, &bits, gr, scale, bits.limit); ++tried;
  }
  printf("  %d damaged sound blocks\n", tried); CHECK(tried > 1000, "enough of them were tried");

  // ---- whole files with damage
  doingWhat = "damaged files"; long decoded = 0;
  for (const Known& k : known) {
    const std::vector<uint8_t> good = readFixture(k.name);
    for (int round = 0; round < 250; ++round) {
      std::vector<uint8_t> bad = good;
      for (int hits = 1 + dice() % 200; hits; --hits) bad[dice() % bad.size()] = (uint8_t)dice();
      if (round % 3 == 0) bad.erase(bad.begin() + dice() % (bad.size() / 2), bad.begin() + bad.size() / 2 + dice() % 400);
      if (round % 5 == 0) bad.resize(1 + dice() % bad.size());
      long samples; play(bad, &samples); decoded += samples;
    }
  }
  CHECK(decoded > 1000000, "much of the damaged music still plays");
  doingWhat = "pure noise with frame headers";
  for (int round = 0; round < 60; ++round) {
    std::vector<uint8_t> noise(20000); for (uint8_t& b : noise) b = (uint8_t)dice();
    for (size_t at = 0; at + 4 < noise.size(); at += 417) { noise[at] = 0xFF; noise[at + 1] = 0xFB; noise[at + 2] = 0x90; noise[at + 3] = (uint8_t)(round % 4 << 6); }
    play(noise);
  }
  doingWhat = "tiny scraps"; for (int length = 1; length < 1500; ++length) { std::vector<uint8_t> f = readFixture(known[length % 4].name); f.resize(length); play(f); }
  return finishTests("mp3_damaged");
}
