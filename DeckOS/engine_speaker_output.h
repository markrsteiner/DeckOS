// =====================================================================
//  The engine's sound output: DeckOS's own std I2S channel on the
//  speaker pins (I2S_NUM_1, BCLK 41 / WS 43 / DOUT 42), with small DMA
//  buffers (4 x 256 frames = 4 KB).
//  The codec is woken the way M5's own code does it (M5's Speaker
//  begin/end powers up the ES8311; ADV DAC 0x32 = 0xCB, +6 dB).
//  Underruns are counted by the I2S driver's "send queue overflowed" event
//  (the DMA had no new audio); auto-clear sends silence instead of repeats.
// =====================================================================
#pragma once
#include "core.h"
#include <driver/i2s_std.h>
#include <atomic>

static const int SPEAKER_DMA_BUFFERS = 4;
static const int SPEAKER_DMA_FRAMES = 256;     // per buffer: 4 x 256 frames = ~23 ms at 44.1 kHz
static const int SPEAKER_BCLK_PIN = 41, SPEAKER_WS_PIN = 43, SPEAKER_DATA_PIN = 42;

struct SpeakerOutput {
  i2s_chan_handle_t channel = nullptr;
  uint32_t sampleRate = 0;
  std::atomic<uint32_t> underruns{0};
  uint8_t volume = 200;                         // 0-255, applied to the samples
};
SpeakerOutput speakerOutput;

static bool IRAM_ATTR onSpeakerQueueOverflow(i2s_chan_handle_t channel, i2s_event_data_t* event, void* context) {
  speakerOutput.underruns.fetch_add(1, std::memory_order_relaxed);
  return false;
}

// Powers up the codec and opens the channel at sampleRate (stereo, 16-bit). Returns false (and logs why) on failure.
bool beginSpeakerOutput(uint32_t sampleRate) {
  if (speakerOutput.channel) return true;
  if (M5Cardputer.Mic.isRunning()) M5Cardputer.Mic.end();   // the mic shares BCLK/WS
  // M5's Speaker runs its own background task that owns I2S_NUM_1; Speaker.end() only asks it to stop. Grabbing the port
  // before it's gone crashed the device (its late i2s_channel_disable() hit a channel that was already ours). So: make
  // sure it has stopped, and wake the codec ourselves with M5's own ADV table (M5Unified.inl:1081-1089), no M5 Speaker.
  if (M5Cardputer.Speaker.isRunning()) {
    M5Cardputer.Speaker.end();
    uint32_t waitStartMs = millis();
    while (M5Cardputer.Speaker.isRunning() && millis() - waitStartMs < 500) delay(2);
    delay(30);
  }
  if (M5.getBoard() == m5::board_t::board_M5CardputerADV) {
    static const uint8_t codecSpeakerSetup[][2] = {
      { 0x00, 0x80 },   // CSM power on
      { 0x01, 0xB5 },   // clock manager: MCLK from BCLK, DAC clocks on
      { 0x02, 0x18 },   // pre-multiply x8
      { 0x0D, 0x01 },   // power up the analog circuitry
      { 0x12, 0x00 },   // DAC powered up
      { 0x13, 0x10 },   // output to the headphone/speaker driver
      { 0x32, 0xCB },   // DAC volume +6 dB (M5 uses 0xBF = 0 dB; DeckOS has always used +6 dB)
      { 0x37, 0x08 },   // bypass the DAC equalizer
    };
    // Radio, streamed episodes and downloaded episodes all open this same DAC path.
    for (const auto& setting : codecSpeakerSetup) {
      if (m5::In_I2C.writeRegister8(0x18, setting[0], setting[1], 400000)) continue;
      delay(2);
      if (!m5::In_I2C.writeRegister8(0x18, setting[0], setting[1], 400000)) {
        logf(LEVEL_ERROR, "ENGINE", "ES8311 setup failed at register %02x", setting[0]);
        return false;
      }
    }
  }

  i2s_chan_config_t channelConfig = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_1, I2S_ROLE_MASTER);
  channelConfig.dma_desc_num = SPEAKER_DMA_BUFFERS;
  channelConfig.dma_frame_num = SPEAKER_DMA_FRAMES;
  channelConfig.auto_clear_after_cb = true;                 // nothing new to send -> silence, not the last buffer again
  esp_err_t status = i2s_new_channel(&channelConfig, &speakerOutput.channel, nullptr);
  i2s_std_config_t standardConfig = {
    .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(sampleRate),
    .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
    .gpio_cfg = { .mclk = I2S_GPIO_UNUSED, .bclk = (gpio_num_t)SPEAKER_BCLK_PIN, .ws = (gpio_num_t)SPEAKER_WS_PIN,
                  .dout = (gpio_num_t)SPEAKER_DATA_PIN, .din = I2S_GPIO_UNUSED, .invert_flags = { false, false, false } },
  };
  if (status == ESP_OK) status = i2s_channel_init_std_mode(speakerOutput.channel, &standardConfig);
  i2s_event_callbacks_t callbacks = {};
  callbacks.on_send_q_ovf = onSpeakerQueueOverflow;
  if (status == ESP_OK) status = i2s_channel_register_event_callback(speakerOutput.channel, &callbacks, nullptr);
  if (status == ESP_OK) status = i2s_channel_enable(speakerOutput.channel);
  if (status != ESP_OK) {
    logf(LEVEL_ERROR, "ENGINE", "speaker output didn't start: %s", esp_err_to_name(status));
    if (speakerOutput.channel) { i2s_del_channel(speakerOutput.channel); speakerOutput.channel = nullptr; }
    return false;
  }
  speakerOutput.sampleRate = sampleRate;
  speakerOutput.underruns.store(0);
  return true;
}

// A new stream at another rate: reclock without closing the channel.
bool setSpeakerSampleRate(uint32_t sampleRate) {
  if (!speakerOutput.channel) return false;
  if (sampleRate == speakerOutput.sampleRate) return true;
  i2s_std_clk_config_t clockConfig = I2S_STD_CLK_DEFAULT_CONFIG(sampleRate);
  i2s_channel_disable(speakerOutput.channel);
  esp_err_t status = i2s_channel_reconfig_std_clock(speakerOutput.channel, &clockConfig);
  i2s_channel_enable(speakerOutput.channel);
  if (status != ESP_OK) { logf(LEVEL_ERROR, "ENGINE", "couldn't switch the speaker to %lu Hz: %s", (unsigned long)sampleRate, esp_err_to_name(status)); return false; }
  speakerOutput.sampleRate = sampleRate;
  return true;
}

// Writes decoded samples: mono (channels 1) or interleaved stereo. Both go out as stereo with the same signal on each side
// (one speaker), at the set volume. Blocks until the DMA takes it (at most timeoutMs). Returns frames written.
size_t writeSpeakerOutput(const int16_t* samples, size_t frames, int channels, uint32_t timeoutMs) {
  if (!speakerOutput.channel || frames == 0) return 0;
  static const size_t BLOCK_FRAMES = 128;
  int16_t block[BLOCK_FRAMES * 2];                          // 512 bytes on the caller's (decode task's) stack
  int32_t volume = speakerOutput.volume;
  size_t written = 0;
  while (written < frames) {
    size_t count = frames - written < BLOCK_FRAMES ? frames - written : BLOCK_FRAMES;
    for (size_t frame = 0; frame < count; ++frame) {
      int32_t value = channels == 2 ? ((int32_t)samples[(written + frame) * 2] + samples[(written + frame) * 2 + 1]) / 2 : samples[written + frame];
      value = value * volume / 255;
      block[frame * 2] = block[frame * 2 + 1] = (int16_t)value;
    }
    size_t bytesWritten = 0;
    esp_err_t result = i2s_channel_write(speakerOutput.channel, block, count * 4, &bytesWritten, timeoutMs);
    written += bytesWritten / 4;
    if (result != ESP_OK || bytesWritten < count * 4) break;
  }
  return written;
}

void endSpeakerOutput() {
  if (!speakerOutput.channel) return;
  i2s_channel_disable(speakerOutput.channel);
  i2s_del_channel(speakerOutput.channel);
  speakerOutput.channel = nullptr;
  speakerOutput.sampleRate = 0;
}
