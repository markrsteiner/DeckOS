// =====================================================================
//  What an MP3 file's first bytes say about its length, and where to
//  jump for a seek. Pure C++ (no Arduino), so it can be tested
//  on a PC.
//    - the first frame header after any ID3v2 tag: MPEG version, layer III,
//      bitrate, sample rate, samples per frame
//    - a Xing / Info header (frame count, byte count, 100-entry seek table)
//      or a VBRI header (frame count, byte count) in that first frame
//  Duration: frames x samples-per-frame / rate when the header's byte count
//  matches the file (within 20 %); otherwise bytes x 8 / bitrate (CBR, or a
//  file glued from several, whose first header only describes the first).
// =====================================================================
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "mp3_stream_decoder.h"   // id3v2TagSize

struct Mp3FileInfo {
  bool valid = false;
  uint32_t dataStart = 0;          // first frame, after the ID3v2 tag
  uint32_t dataBytes = 0;          // dataStart .. end of file (less a 128-byte ID3v1 tag if the caller knows of one)
  uint32_t sampleRate = 0;
  uint32_t samplesPerFrame = 0;
  uint32_t bitrateKbps = 0;        // of the first frame
  uint32_t headerFrames = 0;       // from Xing/Info/VBRI, 0 if none
  uint32_t headerBytes = 0;
  bool hasSeekTable = false;
  uint8_t seekTable[100] = {};     // Xing TOC: entry i = byte position (x/256 of the data) at i % of the duration
  bool durationFromHeader = false;
  float durationSeconds = 0;
  uint32_t sampledFrames = 0, sampledBytes = 0;   // real frames walked (mp3SampleFrames), for files without a usable header
};

inline uint32_t readBigEndian32(const uint8_t* bytes) {
  return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) | ((uint32_t)bytes[2] << 8) | bytes[3];
}

// Fills the frame fields from a 4-byte header. False if it isn't a valid MPEG layer III header.
inline bool parseMp3FrameHeader(const uint8_t* header, uint32_t& sampleRate, uint32_t& samplesPerFrame, uint32_t& bitrateKbps,
                                uint32_t& frameBytes, bool& isMpeg1, bool& isMono) {
  if (header[0] != 0xFF || (header[1] & 0xE0) != 0xE0) return false;
  int versionBits = (header[1] >> 3) & 3;          // 3 = MPEG1, 2 = MPEG2, 0 = MPEG2.5, 1 = reserved
  int layerBits = (header[1] >> 1) & 3;            // 1 = layer III
  int bitrateIndex = header[2] >> 4, rateIndex = (header[2] >> 2) & 3, padding = (header[2] >> 1) & 1;
  if (versionBits == 1 || layerBits != 1 || bitrateIndex == 0 || bitrateIndex == 15 || rateIndex == 3) return false;
  static const uint16_t mpeg1Bitrates[15] = { 0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320 };
  static const uint16_t mpeg2Bitrates[15] = { 0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160 };
  static const uint32_t mpeg1Rates[3] = { 44100, 48000, 32000 };
  isMpeg1 = versionBits == 3;
  bitrateKbps = isMpeg1 ? mpeg1Bitrates[bitrateIndex] : mpeg2Bitrates[bitrateIndex];
  sampleRate = mpeg1Rates[rateIndex] >> (isMpeg1 ? 0 : versionBits == 2 ? 1 : 2);
  samplesPerFrame = isMpeg1 ? 1152 : 576;
  frameBytes = (isMpeg1 ? 144000u : 72000u) * bitrateKbps / sampleRate + padding;
  isMono = ((header[3] >> 6) & 3) == 3;
  return true;
}

// data/length: the file's first bytes (from offset dataOffset in the file, after skipping an ID3v2 tag the caller found).
// fileSize: the whole file. Looks for the first frame within the bytes given.
inline bool parseMp3FileInfo(const uint8_t* data, size_t length, uint32_t dataOffset, uint32_t fileSize, Mp3FileInfo& info) {
  info = Mp3FileInfo();
  for (size_t position = 0; position + 4 <= length; ++position) {
    uint32_t sampleRate, samplesPerFrame, bitrateKbps, frameBytes; bool isMpeg1, isMono;
    if (!parseMp3FrameHeader(data + position, sampleRate, samplesPerFrame, bitrateKbps, frameBytes, isMpeg1, isMono)) continue;
    // a real frame is followed by another one (unless the bytes run out first)
    if (position + frameBytes + 4 <= length) {
      uint32_t r2, s2, b2, f2; bool m1, mono2;
      if (!parseMp3FrameHeader(data + position + frameBytes, r2, s2, b2, f2, m1, mono2) || r2 != sampleRate) continue;
    }
    info.valid = true;
    info.dataStart = dataOffset + (uint32_t)position;
    info.dataBytes = fileSize > info.dataStart ? fileSize - info.dataStart : 0;
    info.sampleRate = sampleRate; info.samplesPerFrame = samplesPerFrame; info.bitrateKbps = bitrateKbps;
    // Xing / Info sits after the side information
    size_t xingAt = position + 4 + (isMpeg1 ? (isMono ? 17 : 32) : (isMono ? 9 : 17));
    if (xingAt + 8 <= length && (memcmp(data + xingAt, "Xing", 4) == 0 || memcmp(data + xingAt, "Info", 4) == 0)) {
      uint32_t flags = readBigEndian32(data + xingAt + 4);
      size_t field = xingAt + 8;
      if ((flags & 1) && field + 4 <= length) { info.headerFrames = readBigEndian32(data + field); field += 4; }
      if ((flags & 2) && field + 4 <= length) { info.headerBytes = readBigEndian32(data + field); field += 4; }
      if ((flags & 4) && field + 100 <= length) { memcpy(info.seekTable, data + field, 100); info.hasSeekTable = true; }
    } else if (position + 36 + 18 <= length && memcmp(data + position + 36, "VBRI", 4) == 0) {
      info.headerBytes = readBigEndian32(data + position + 36 + 10);
      info.headerFrames = readBigEndian32(data + position + 36 + 14);
    }
    bool headerMatchesFile = info.headerFrames > 0 &&
                             (info.headerBytes == 0 || (info.headerBytes > info.dataBytes * 0.8f && info.headerBytes < info.dataBytes * 1.2f));
    if (headerMatchesFile) {
      info.durationFromHeader = true;
      info.durationSeconds = (float)info.headerFrames * samplesPerFrame / sampleRate;
    } else {
      info.hasSeekTable = false;   // a table for some other length is no use
      info.durationSeconds = bitrateKbps ? (float)info.dataBytes * 8.0f / (bitrateKbps * 1000.0f) : 0;
    }
    return true;
  }
  return false;
}

// Walks the frames in a piece of the file (any offset) and adds them to the sample: a VBR file without a Xing header
// has no single bitrate, so the average real frame size (from a few places in the file) gives the length.
inline void mp3SampleFrames(const uint8_t* data, size_t length, Mp3FileInfo& info) {
  if (!info.valid || info.durationFromHeader) return;
  for (size_t position = 0; position + 4 <= length; ++position) {
    uint32_t rate, spf, kbps, frameBytes; bool isMpeg1, isMono;
    if (!parseMp3FrameHeader(data + position, rate, spf, kbps, frameBytes, isMpeg1, isMono) || rate != info.sampleRate) continue;
    // two frames in a row before trusting it (a random 0xFFE could be audio data)
    uint32_t r2, s2, k2, f2; bool m1, m2;
    if (position + frameBytes + 4 > length || !parseMp3FrameHeader(data + position + frameBytes, r2, s2, k2, f2, m1, m2) || r2 != rate) continue;
    while (position + 4 <= length && parseMp3FrameHeader(data + position, rate, spf, kbps, frameBytes, isMpeg1, isMono) &&
           rate == info.sampleRate && position + frameBytes <= length) {
      info.sampledFrames++; info.sampledBytes += frameBytes; position += frameBytes;
    }
    return;
  }
}

// After sampling: the length from the average frame size (only when there's no header that fits the file).
inline void mp3FinishDuration(Mp3FileInfo& info) {
  if (!info.valid || info.durationFromHeader || info.sampledFrames < 4 || info.sampledBytes == 0) return;
  float framesInFile = (float)info.dataBytes * info.sampledFrames / info.sampledBytes;
  info.durationSeconds = framesInFile * info.samplesPerFrame / info.sampleRate;
}

// The byte offset in the file to start reading for a seek to `seconds`.
inline uint32_t mp3SeekOffset(const Mp3FileInfo& info, float seconds) {
  if (!info.valid || info.durationSeconds <= 0 || info.dataBytes == 0) return info.dataStart;
  float fraction = seconds / info.durationSeconds;
  if (fraction <= 0) return info.dataStart;
  if (fraction >= 1) fraction = 0.999f;
  float position;
  if (info.hasSeekTable) {
    float percent = fraction * 100.0f;
    int index = (int)percent; if (index > 99) index = 99;
    float low = info.seekTable[index], high = index < 99 ? info.seekTable[index + 1] : 256.0f;
    position = (low + (high - low) * (percent - index)) / 256.0f;
  } else {
    position = fraction;
  }
  return info.dataStart + (uint32_t)(position * info.dataBytes);
}
