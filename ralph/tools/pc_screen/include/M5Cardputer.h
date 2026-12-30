// The pretend Cardputer itself: the real drawing library, a screen that keeps every shown frame, and keys pressed by a script.
#pragma once
#include <Arduino.h>
#include "lgfx/v1/platforms/common.hpp"
#include "lgfx/v1/LGFXBase.hpp"
#include "lgfx/v1/LGFX_Sprite.hpp"
namespace fonts { using namespace lgfx::v1::fonts; }
using namespace lgfx::v1::textdatum;
struct PcDisplay { int brightness = 100; bool asleep = false; void setBrightness(int b) { brightness = b; } void sleep() { asleep = true; } void wakeup() { asleep = false; } int width() { return 240; } int height() { return 135; } void setRotation(int) {} void fillScreen(int) {} void setTextColor(int) {} void drawString(const char*, int, int) {} };
class M5Canvas : public lgfx::v1::LGFX_Sprite {
  using Base = lgfx::v1::LGFX_Sprite;
public:
  std::function<void()> shown;
  M5Canvas(PcDisplay* = nullptr) {}
  std::string words, shownWords;   // every text drawn in this frame, and in the last one shown
  using Base::textWidth; using Base::print; using Base::println;
  template <class... A> size_t drawString(const char* t, A... a) { words += t; words += ' '; return Base::drawString(t, a...); }
  template <class... A> size_t drawString(const String& t, A... a) { return drawString(t.c_str(), a...); }
  template <class... A> int32_t textWidth(const String& t, A... a) { return Base::textWidth(t.c_str(), a...); }
  size_t print(const String& t) { return Base::print(t.c_str()); } size_t println(const String& t) { return Base::println(t.c_str()); }
  template <class C> void fillScreen(const C& c) { words.clear(); Base::fillScreen(c); }
  void pushSprite(int, int) { shownWords.swap(words); words.clear(); if (shown) shown(); }
};
struct Keyboard_Class {
  struct KeysState { bool tab = false, fn = false, shift = false, ctrl = false, opt = false, alt = false, del = false, enter = false, space = false; uint8_t modifiers = 0; std::vector<char> word; std::vector<uint8_t> hid_keys; };
  KeysState now; bool changed = false;
  bool any() { return now.tab || now.fn || now.shift || now.ctrl || now.opt || now.alt || now.del || now.enter || now.space || !now.word.empty(); }
  bool isChange() { bool c = changed; changed = false; return c; } bool isPressed() { return any(); } bool isKeyPressed(char c) { return std::find(now.word.begin(), now.word.end(), c) != now.word.end(); } KeysState& keysState() { return now; }
};
struct PcBattery { int level = 87; bool charging = false; int getBatteryLevel() { return level; } bool isCharging() { return charging; } int getBatteryVoltage() { return 4000; } };
struct PcImu { bool there = false; float x = 0, y = 0.7f, z = 0.7f; bool isEnabled() { return there; } bool update() { return there; } int getType() { return there; } bool getAccel(float* ox, float* oy, float* oz) { *ox = x; *oy = y; *oz = z; return there; } };
// The speaker is silent but takes as long as the real one; the microphone hears pc::hears (silence unless a script says otherwise).
namespace pc { inline std::function<int16_t(uint64_t sample)> hears; }
struct PcSpeaker {
  bool on = false; int volume = 64; uint64_t busyUntil[8] = {}, firstUntil[8] = {}; int queued(int c) { return (busyUntil[c] > pc::nowUs) + (firstUntil[c] > pc::nowUs && firstUntil[c] < busyUntil[c]); }   // like the real one: one piece playing, one waiting
  bool begin() { return on = true; } void end() { stop(); on = false; } bool isRunning() { return on; } bool isEnabled() { return true; } void setVolume(int v) { volume = v; } int getVolume() { return volume; } void setChannelVolume(int, int) {} void setAllChannelVolume(int) {}
  void stop() { for (auto& b : busyUntil) b = 0; } void stop(int c) { busyUntil[c & 7] = 0; } int isPlaying(int c) { return queued(c & 7); } bool isPlaying() { for (int c = 0; c < 8; ++c) if (queued(c)) return true; return false; }
  bool tone(float, uint32_t ms = 100, int c = 0, bool = true) { busyUntil[c < 0 ? 0 : c & 7] = pc::nowUs + ms * 1000ull; return on; }
  template <class T> bool playRaw(const T*, size_t n, uint32_t rate, bool stereo = false, uint32_t = 1, int c = 0, bool stopFirst = false) { if (!on) return false; c = c < 0 ? 0 : c & 7; if (stopFirst) busyUntil[c] = firstUntil[c] = 0; while (queued(c) > 1) delay(1);
    uint64_t& b = busyUntil[c]; firstUntil[c] = b; if (b < pc::nowUs) b = pc::nowUs; b += (uint64_t)(n / (stereo ? 2 : 1)) * 1000000ull / rate; return on; }
};
struct PcMic {
  bool on = false; uint64_t sample = 0, busyUntil = 0, firstUntil = 0; struct Config { int pin_data_in = 46, pin_ws = 43, pin_bck = 41, i2s_port = 0; uint32_t sample_rate = 16000; int magnification = 16; } settings;
  bool begin() { return on = true; } void end() { on = false; } bool isEnabled() { return true; } bool isRunning() { return on; } Config config() { return settings; } void config(const Config& c) { settings = c; }
  int isRecording() { return (busyUntil > pc::nowUs) + (firstUntil > pc::nowUs && firstUntil < busyUntil); }
  bool record(int16_t* out, size_t n, uint32_t rate = 16000, bool stereo = false) { if (!on) return false; while (isRecording() > 1) delay(1); firstUntil = busyUntil; for (size_t i = 0; i < n; ++i) { out[i] = pc::hears ? pc::hears(sample) : 0; if (!stereo || (i & 1)) ++sample; } busyUntil = max(busyUntil, pc::nowUs) + (uint64_t)(n / (stereo ? 2 : 1)) * 1000000ull / rate; return true; }
};
namespace m5 { enum board_t { board_unknown, board_M5Cardputer, board_M5CardputerADV }; struct PcWire { bool writeRegister8(int, int, int, int) { return true; } int readRegister8(int, int, int) { return 0; } }; inline PcWire In_I2C; }
struct PcConfig {}; struct PcCardputer { PcDisplay Display; Keyboard_Class Keyboard; PcBattery Power; PcSpeaker Speaker; PcMic Mic; void begin(PcConfig = {}, bool = true) {} std::function<void()> onUpdate; void update() { if (onUpdate) onUpdate(); } }; inline PcCardputer M5Cardputer;
struct PcM5 { PcImu Imu; PcConfig config() { return {}; } m5::board_t getBoard() { return m5::board_M5CardputerADV; } PcBattery& Power = M5Cardputer.Power; }; inline PcM5 M5;
