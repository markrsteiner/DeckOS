// =====================================================================
//  MP3 decoding for DeckOS's own audio engine: minimp3 (CC0, vendored in
//  src/minimp3) wrapped for streaming. The caller keeps up to ~4 KB of input
//  in a window and calls decodeFrame(); it says how many bytes to drop.
//  minimp3's state (~6.7 KB) lives on the heap; mp3dec_decode_frame() also
//  uses ~16 KB of stack, so the decode task needs a 20 KB+ stack.
//  Plain C++ so ralph/tests can build it on the PC.
// =====================================================================
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include "src/minimp3/minimp3.h"

static const int MP3_MAX_SAMPLES_PER_FRAME = 1152 * 2;
struct Mp3FrameInfo { int sampleRate; int channels; int bitrateKbps; int frameBytes; int frameOffset = 0; };

// ID3v2 tag at the start: "ID3", version (2), flags (1), size (4 synchsafe bytes, 7 bits each), plus a 10-byte
// footer when flag bit 4 is set. 0 when there's no tag (or fewer than 10 bytes to look at).
inline size_t id3v2TagSize(const uint8_t* data, size_t length) {
  if (!data || length < 10 || data[0] != 'I' || data[1] != 'D' || data[2] != '3') return 0;
  if ((data[6] | data[7] | data[8] | data[9]) & 0x80) return 0;   // not a valid synchsafe size
  size_t bodySize = ((size_t)data[6] << 21) | ((size_t)data[7] << 14) | ((size_t)data[8] << 7) | data[9];
  return 10 + bodySize + ((data[5] & 0x10) ? 10 : 0);
}

class Mp3StreamDecoder {
public:
  ~Mp3StreamDecoder() { end(); }

  bool begin() {
    end();
    decoderState = (mp3dec_t*)malloc(sizeof(mp3dec_t));
    if (!decoderState) return false;
    reset();
    return true;
  }

  void end() { free(decoderState); decoderState = nullptr; }

  void reset() {
    if (decoderState) mp3dec_init(decoderState);
    lookForTag = true;
    pendingTagBytes = 0;
    decodedFrames = 0;
  }

  int decodeFrame(const uint8_t* data, size_t length, size_t& bytesConsumed, int16_t* pcm, Mp3FrameInfo& info) {
    bytesConsumed = 0;
    info = { 0, 0, 0, 0 };
    if (!decoderState || !data || length == 0) return 0;
    // the rest of a tag that didn't fit in the window last time
    if (pendingTagBytes) {
      size_t skip = pendingTagBytes < length ? pendingTagBytes : length;
      pendingTagBytes -= skip;
      bytesConsumed = skip;
      return 0;
    }
    if (lookForTag) {
      if (length < 10) return 0;   // can't tell yet
      lookForTag = false;
      size_t tagSize = id3v2TagSize(data, length);
      if (tagSize) {
        size_t skip = tagSize < length ? tagSize : length;
        pendingTagBytes = tagSize - skip;
        bytesConsumed = skip;
        return 0;
      }
    }
    mp3dec_frame_info_t frame = {};
    int samples = mp3dec_decode_frame(decoderState, data, (int)length, pcm, &frame);
    if (frame.frame_bytes == 0) {
      // nothing usable found. With a full window that means junk without a sync word: drop most of it but keep the
      // tail, which may hold the start of a frame. With a small window, wait for more input.
      if (length >= 2048) bytesConsumed = length - 1024;
      return 0;
    }
    bytesConsumed = (size_t)frame.frame_bytes;   // includes any junk skipped before the frame (frame_offset)
    if (samples <= 0) return 0;                   // e.g. the first frame of a VBR stream (Xing header) or a resync
    info = { frame.hz, frame.channels, frame.bitrate_kbps, frame.frame_bytes, frame.frame_offset };
    decodedFrames++;
    return samples;
  }

  uint32_t framesDecoded() const { return decodedFrames; }

private:
  mp3dec_t* decoderState = nullptr;
  bool lookForTag = true;
  size_t pendingTagBytes = 0;
  uint32_t decodedFrames = 0;
};
