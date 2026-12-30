// PCM WAV layout shared by voice memos and radio recordings.
#pragma once
#include <stdint.h>

struct WavHeader {
  char riffTag[4] = { 'R', 'I', 'F', 'F' };
  uint32_t riffSize = 36;
  char waveTag[4] = { 'W', 'A', 'V', 'E' };
  char formatTag[4] = { 'f', 'm', 't', ' ' };
  uint32_t formatSize = 16;
  uint16_t audioFormat = 1;
  uint16_t channelCount = 1;
  uint32_t sampleRate = 16000;
  uint32_t byteRate = 32000;
  uint16_t blockAlign = 2;
  uint16_t bitsPerSample = 16;
  char dataTag[4] = { 'd', 'a', 't', 'a' };
  uint32_t dataSize = 0;
} __attribute__((packed));
static_assert(sizeof(WavHeader) == 44, "A PCM WAV header is 44 bytes");
