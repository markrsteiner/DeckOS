// REQUIRES: src/minimp3/minimp3.h mp3_stream_decoder.h
// minimp3 wrapped for streaming, tested on real MP3 files made with ffmpeg (ralph/tests/fixtures: a 1 kHz tone at
// half volume, 2 s; 44.1 kHz stereo 128k CBR, 22.05 kHz mono 32k, 48 kHz stereo VBR, and 1 s 44.1 kHz with an ID3v2 tag).
//
// DeckOS/mp3_stream_decoder.h (plain C++, includes "src/minimp3/minimp3.h"; the implementation is compiled once in
// DeckOS/src/minimp3/minimp3.cpp, and this test compiles it by defining MINIMP3_IMPLEMENTATION first):
//   static const int MP3_MAX_SAMPLES_PER_FRAME = 1152 * 2;   // int16 room needed in pcm (stereo)
//   struct Mp3FrameInfo { int sampleRate; int channels; int bitrateKbps; int frameBytes; };
//   // Size of an ID3v2 tag at the start of data (10-byte header + body + optional footer), 0 if there isn't one.
//   size_t id3v2TagSize(const uint8_t* data, size_t length);
//   class Mp3StreamDecoder {
//   public:
//     bool begin();     // allocates minimp3's state on the heap (~6.7 KB); false if no memory
//     void end();
//     void reset();     // a new stream: forget the bit reservoir, look for an ID3 tag again
//     // Decodes the next frame from contiguous input. Returns samples PER CHANNEL written to pcm (> 0), or 0 when it
//     // produced nothing. bytesConsumed = how many input bytes to drop (0 = "need more input"; > 0 with no samples =
//     // junk, an ID3 tag or a frame without output was skipped). Callers keep up to ~4 KB of input in a window.
//     int decodeFrame(const uint8_t* data, size_t length, size_t& bytesConsumed, int16_t* pcm, Mp3FrameInfo& info);
//     uint32_t framesDecoded() const;
//   };
#define MINIMP3_IMPLEMENTATION
#define MINIMP3_ONLY_MP3
#include "src/minimp3/minimp3.h"
#include "test_support.h"
#include "mp3_stream_decoder.h"
#include <math.h>
#include <string>
#include <vector>
#include <random>

static std::vector<uint8_t> readFixture(const char* name) {
  std::string path = __FILE__;
  path = path.substr(0, path.find_last_of("/\\") + 1) + "fixtures/" + name;
  std::vector<uint8_t> bytes;
  FILE* file = fopen(path.c_str(), "rb");
  if (!file) { printf("FAIL can't open %s\n", path.c_str()); return bytes; }
  uint8_t block[4096]; size_t got;
  while ((got = fread(block, 1, sizeof(block), file)) > 0) bytes.insert(bytes.end(), block, block + got);
  fclose(file);
  return bytes;
}

struct DecodeResult { long samplesPerChannel = 0; int sampleRate = 0, channels = 0; double toneAmplitude = 0, totalRms = 0; uint32_t frames = 0; size_t firstConsumed = 0; };

// Streams the bytes through a 4 KB window refilled in pieces of `refill` bytes, like the device's decode task.
static DecodeResult decodeStream(const std::vector<uint8_t>& bytes, size_t refill) {
  DecodeResult result;
  Mp3StreamDecoder decoder;
  if (!decoder.begin()) { printf("FAIL begin\n"); return result; }
  std::vector<uint8_t> window; size_t position = 0;
  static int16_t pcm[MP3_MAX_SAMPLES_PER_FRAME];
  double coefficient = 0, previous = 0, beforePrevious = 0, sumSquares = 0; long toneSamples = 0;
  bool firstCall = true;
  int guard = 0;
  while (guard++ < 200000) {
    while (window.size() < 4096 && position < bytes.size()) {
      size_t take = refill < bytes.size() - position ? refill : bytes.size() - position;
      window.insert(window.end(), bytes.begin() + position, bytes.begin() + position + take); position += take;
    }
    if (window.empty()) break;
    size_t consumed = 0; Mp3FrameInfo info = {};
    int samples = decoder.decodeFrame(window.data(), window.size(), consumed, pcm, info);
    if (firstCall) { result.firstConsumed = consumed; firstCall = false; }
    if (samples > 0) {
      if (!result.sampleRate) { result.sampleRate = info.sampleRate; result.channels = info.channels; coefficient = 2 * cos(2 * 3.14159265358979 * 1000.0 / info.sampleRate); }
      for (int index = 0; index < samples; ++index) {
        double sample = pcm[index * info.channels];
        if (result.samplesPerChannel + index > info.sampleRate / 10) {   // skip the encoder's start-up
          double current = sample + coefficient * previous - beforePrevious; beforePrevious = previous; previous = current;
          sumSquares += sample * sample; toneSamples++;
        }
      }
      result.samplesPerChannel += samples;
    }
    if (consumed == 0) {
      if (position >= bytes.size()) break;          // need more input but there is none
      continue;
    }
    window.erase(window.begin(), window.begin() + (consumed < window.size() ? consumed : window.size()));
  }
  if (toneSamples) {
    double power = previous * previous + beforePrevious * beforePrevious - coefficient * previous * beforePrevious;
    result.toneAmplitude = 2 * sqrt(power > 0 ? power : 0) / toneSamples;
    result.totalRms = sqrt(sumSquares / toneSamples);
  }
  result.frames = decoder.framesDecoded();
  decoder.end();
  return result;
}

static void checkTone(const char* name, int rate, int channels, double seconds) {
  std::vector<uint8_t> bytes = readFixture(name);
  CHECK(!bytes.empty(), name);
  for (size_t refill : { (size_t)4096, (size_t)517, (size_t)1 }) {
    DecodeResult result = decodeStream(bytes, refill);
    CHECK_EQUAL_INT(result.sampleRate, rate, name);
    CHECK_EQUAL_INT(result.channels, channels, name);
    long expected = (long)(rate * seconds);
    printf("  %s refill %zu: %d Hz, %d ch, %ld samples (expected ~%ld), tone %.0f, rms %.0f, frames %u\n", name, refill, result.sampleRate,
           result.channels, result.samplesPerChannel, expected, result.toneAmplitude, result.totalRms, result.frames);
    CHECK(labs(result.samplesPerChannel - expected) < 3000, "duration within ~2 frames");
    // ffmpeg's sine source is 1/8 of full scale and the fixtures use volume=0.5, so the peak is ~2048 (measured: 1931 mono;
    // 1367-1460 stereo, where ffmpeg's mono-to-stereo upmix lowers each channel ~3 dB). And nearly all the energy is at
    // 1 kHz (rms = amplitude / sqrt 2).
    CHECK(result.toneAmplitude > 2048 * 0.6 && result.toneAmplitude < 2048 * 1.3, "1 kHz tone at the right level");
    CHECK(result.totalRms > 0 && result.toneAmplitude / sqrt(2.0) / result.totalRms > 0.9, "the decoded sound is the 1 kHz tone");
  }
}

int main() {
  checkTone("tone_1khz_44k_stereo_128k.mp3", 44100, 2, 2.0);
  checkTone("tone_1khz_22k_mono_32k.mp3", 22050, 1, 2.0);
  checkTone("tone_1khz_48k_stereo_vbr.mp3", 48000, 2, 2.0);

  // ID3v2 tag at the start
  std::vector<uint8_t> tagged = readFixture("tone_1khz_44k_with_id3.mp3");
  size_t tagSize = id3v2TagSize(tagged.data(), tagged.size());
  CHECK(tagSize > 10 && tagSize < tagged.size() / 2, "ID3v2 tag size found");
  CHECK(tagged[tagSize] == 0xFF && (tagged[tagSize + 1] & 0xE0) == 0xE0, "audio starts right after the tag");
  CHECK_EQUAL_INT(id3v2TagSize(tagged.data() + tagSize, 100), 0, "no tag where there isn't one");
  DecodeResult taggedResult = decodeStream(tagged, 4096);
  printf("  tagged: tag %zu bytes of %zu, %ld samples, first consumed %zu\n", tagSize, tagged.size(), taggedResult.samplesPerChannel, taggedResult.firstConsumed);
  CHECK_EQUAL_INT(taggedResult.sampleRate, 44100, "tagged file decodes");
  CHECK(labs(taggedResult.samplesPerChannel - 46082) < 3000, "tagged file: about 1.045 s (ffprobe)");
  CHECK_EQUAL_INT(taggedResult.firstConsumed, tagSize, "the first call skips exactly the tag");

  // junk before the stream (a station that starts mid-frame, or HTML garbage)
  std::vector<uint8_t> clean = readFixture("tone_1khz_44k_stereo_128k.mp3");
  std::vector<uint8_t> withJunk;
  std::mt19937 random(42);
  for (int index = 0; index < 3000; ++index) withJunk.push_back((uint8_t)(random() & 0xFF));
  withJunk.insert(withJunk.end(), clean.begin() + 417, clean.end());   // also start mid-frame
  DecodeResult junkResult = decodeStream(withJunk, 700);
  CHECK_EQUAL_INT(junkResult.sampleRate, 44100, "finds the stream after 3000 junk bytes");
  CHECK(junkResult.samplesPerChannel > 44100 * 2 * 0.9, "decodes at least 90% after the junk");

  // cut off in the middle of a frame: no crash, everything before it decodes
  std::vector<uint8_t> truncated(clean.begin(), clean.begin() + clean.size() / 2 + 123);
  DecodeResult truncatedResult = decodeStream(truncated, 4096);
  CHECK(truncatedResult.samplesPerChannel > 44100 * 0.8, "a truncated file decodes up to the cut");

  // reset() between two streams
  Mp3StreamDecoder decoder;
  CHECK(decoder.begin(), "begin");
  decoder.reset();
  decoder.end();
  return finishTests("MP3 decoder");
}
