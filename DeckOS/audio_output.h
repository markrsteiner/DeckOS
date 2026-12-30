// =====================================================================
//  Shared audio: the API every app uses (requestAudio, audioIsPlaying, ...),
//  mic/speaker switching, and the oscilloscope sample buffer. The engine
//  behind it is DeckOS's own (deckos_audio_engine.h).
// =====================================================================
#pragma once
#include "core.h"
#include <atomic>
#include <esp_system.h>
#include <driver/gpio.h>
#include <soc/gpio_struct.h>   // GPIO.enable1: is GPIO46 an output?
#include <esp_attr.h>

// ---------------------------------------------------------------- crash recorder
// Lives in RTC memory, which survives a crash-restart (but not a power-off).
// Armed while a station is starting; if the chip restarts while armed, the
// next boot knows which station did it and shows the details.
RTC_NOINIT_ATTR uint32_t crashGuardMagic;
RTC_NOINIT_ATTR char crashGuardStation[32];
RTC_NOINIT_ATTR char crashGuardLastInfo[72];
RTC_NOINIT_ATTR uint32_t crashGuardFreeHeap;
static const uint32_t CRASH_GUARD_ARMED = 0xDEC05EED;

void armCrashGuard(const String& stationLabel) {
  strncpy(crashGuardStation, stationLabel.c_str(), sizeof(crashGuardStation) - 1);
  crashGuardStation[sizeof(crashGuardStation) - 1] = 0;
  crashGuardLastInfo[0] = 0;
  crashGuardFreeHeap = ESP.getFreeHeap();
  crashGuardMagic = CRASH_GUARD_ARMED;
}
void disarmCrashGuard() { crashGuardMagic = 0; }
bool crashGuardArmed() { return crashGuardMagic == CRASH_GUARD_ARMED; }

extern uint8_t speakerVolume;     // 0-255, saved in settings

static const int CARDPUTER_I2S_BCLK_PIN = 41;
static const int CARDPUTER_I2S_LRCK_PIN = 43;
static const int CARDPUTER_I2S_DATA_PIN = 42;

// The debug log (queueLogLine, logf, flushLogToSd) lives in deckos_log.h.

// ---------------------------------------------------------------- oscilloscope buffer
static const int SCOPE_HISTORY_SAMPLES = 512;
// The scope's sample history: 1 KB that only the audio screens need. Allocated when the audio engine or the mic
// starts, freed once neither is running (so it costs nothing the rest of the time). The copy the drawing code works on is on the
// UI task's stack while it draws (1 KB less while audio plays; the loop task has ~5 KB of stack unused, measured).
int16_t* scopeHistory = nullptr;

void ensureScopeBuffers() {
  if (scopeHistory) return;
  scopeHistory = (int16_t*)calloc(SCOPE_HISTORY_SAMPLES, sizeof(int16_t));
  if (!scopeHistory) { logf(LEVEL_WARN, "AUDIO", "no 1 KB for the oscilloscope, it stays flat"); return; }
}

// Only when nothing can still be feeding it: the engine is gone and the mic is off.
void freeScopeBuffersIfUnused(bool audioEngineGone) {
  if (!scopeHistory || !audioEngineGone || M5Cardputer.Mic.isRunning()) return;
  int16_t* oldBuffers = scopeHistory;
  scopeHistory = nullptr;
  free(oldBuffers);
}
volatile int scopeWriteIndex = 0;
volatile uint32_t scopeLastUpdateMs = 0;

// Takes mono or interleaved stereo; stores a mono mix.
void feedScope(const int16_t* samples, size_t sampleCount, bool isStereo) {
  if (!scopeHistory) return;
  int step = isStereo ? 2 : 1;
  int writeIndex = scopeWriteIndex;
  for (size_t index = 0; index + step - 1 < sampleCount; index += step) {
    int32_t mixed = isStereo ? ((int32_t)samples[index] + samples[index + 1]) / 2 : samples[index];
    scopeHistory[writeIndex] = (int16_t)mixed;
    writeIndex = (writeIndex + 1) % SCOPE_HISTORY_SAMPLES;
  }
  scopeWriteIndex = writeIndex;
  scopeLastUpdateMs = millis();
}

void clearScope() {
  if (scopeHistory) memset(scopeHistory, 0, SCOPE_HISTORY_SAMPLES * sizeof(int16_t));
  scopeWriteIndex = 0;
}

// ---------------------------------------------------------------- decoder engine
std::atomic<bool> holdAudioForAlert{false};
std::atomic<bool> audioQuietForAlert{false};

// Requests from the screen code, handled by the audio task so the decoder
// is only ever touched from one place.
enum AudioRequestType : uint8_t { AUDIO_REQUEST_NONE, AUDIO_REQUEST_STREAM, AUDIO_REQUEST_FILE, AUDIO_REQUEST_STOP, AUDIO_REQUEST_PAUSE_TOGGLE, AUDIO_REQUEST_SEEK };
std::atomic<AudioRequestType> pendingAudioRequest{AUDIO_REQUEST_NONE};
portMUX_TYPE audioRequestLock = portMUX_INITIALIZER_UNLOCKED;
// The link or SD path to open, plus room for its plain-http twin. Podcast links
// that go through tracking redirects are often over 255 characters, and the old
// fixed 256-byte buffer cut them off without a word, so the link failed. Now
// they're allocated while the engine runs and freed when it stops.
static const size_t AUDIO_SOURCE_CAPACITY = 1024;
char* pendingAudioSource = nullptr;
char* plainHttpUrl = nullptr;
volatile int pendingSeekSeconds = 0;

volatile bool audioConnectFailed = false;
volatile bool audioFinished = false;       // stream ended or file reached its end
volatile bool audioCutOff = false;         // it ended before its end: the connection or the card was lost (audioLastInfo says which)
volatile bool audioIsPaused = false;
std::atomic<bool> audioDecodedFrames{false};
std::atomic<int8_t> audioTapeDirection{0};          // -1 reverse, 0 play, +1 wind forward
std::atomic<uint32_t> audioTapePressedAt{0};
int8_t injectedTapeDirection = 0;
uint32_t injectedTapeUntilMs = 0;

void setAudioTapeDirection(int8_t direction) {
  if (audioTapeDirection.load() == direction) return;
  audioTapePressedAt = millis();
  audioTapeDirection = direction;
}

int8_t tapeDirectionFromKeys() {
  if (injectedTapeDirection && (int32_t)(injectedTapeUntilMs - millis()) > 0) return injectedTapeDirection;
  bool reverse = M5Cardputer.Keyboard.isKeyPressed('q'), forward = M5Cardputer.Keyboard.isKeyPressed('e');
  return (int8_t)forward - (int8_t)reverse;
}
volatile bool audioConnecting = false;     // true while a stream or file is being opened
volatile uint32_t audioCurrentSeconds = 0;
volatile uint32_t audioDurationSeconds = 0;
char audioStreamTitle[128] = "";
portMUX_TYPE audioStreamTitleLock = portMUX_INITIALIZER_UNLOCKED;
char audioLastInfo[96] = "";

using DecodedPcmListener = void (*)(const int16_t* samples, uint16_t frames, uint8_t channels, uint32_t rate);
std::atomic<DecodedPcmListener> decodedPcmListener{nullptr};
std::atomic<uint32_t> decodedPcmCallbacks{0};
// The engine's source task hands each block of a stream's own MP3 bytes (headers, chunking and ICY metadata already
// taken out) to this listener: the radio recorder saves them as an .mp3 file. Listeners must not block.
using StreamBytesListener = void (*)(const uint8_t* bytes, size_t length);
std::atomic<StreamBytesListener> streamBytesListener{nullptr};
std::atomic<uint32_t> streamBytesCallbacks{0};

volatile bool audioRefusedAac = false;   // the station or file turned out to be AAC, which DeckOS doesn't play
// Song info from an MP3 file's ID3 tag, for the music player.
char audioTagTitle[96] = "";
char audioTagArtist[64] = "";

// After an alert a live station is opened again; if that fails it's retried quietly, unless something else is asked for.
std::atomic<int> engineResumeRetriesLeft{0};

void requestAudio(AudioRequestType type, const char* source) {
  if (type == AUDIO_REQUEST_STREAM || type == AUDIO_REQUEST_FILE) { audioConnecting = true; audioConnectFailed = false; audioFinished = false; audioCutOff = false; }
  if (type != AUDIO_REQUEST_PAUSE_TOGGLE && type != AUDIO_REQUEST_SEEK) engineResumeRetriesLeft = 0;
  size_t sourceLength = 0;
  if (source) {
    if (!pendingAudioSource) {
      logf(LEVEL_ERROR, "AUDIO", "asked to open something before the audio engine started");
      audioConnecting = false; audioConnectFailed = true;
      return;
    }
    sourceLength = strlen(source);
    if (sourceLength >= AUDIO_SOURCE_CAPACITY) {
      logf(LEVEL_ERROR, "AUDIO", "link is %u characters, more than %u: can't open it", (unsigned)sourceLength, (unsigned)(AUDIO_SOURCE_CAPACITY - 1));
      audioConnecting = false; audioConnectFailed = true;
      return;
    }
  }
  portENTER_CRITICAL(&audioRequestLock);
  if (source) memcpy(pendingAudioSource, source, sourceLength + 1);
  pendingAudioRequest = type;
  portEXIT_CRITICAL(&audioRequestLock);
  if (sourceLength > 200) logf(LEVEL_DEBUG, "AUDIO", "long link: %u characters", (unsigned)sourceLength);
}

// ---------------------------------------------------------------- the engine
// DeckOS's own engine (deckos_audio_engine.h). It reads speakerVolume every frame.
bool newEngineStart();
void newEngineStop();
bool newEngineIsPlaying();
// "Ad intro": a station that opens with commercials starts muted for this long after its first sound, then fades
// in over 2 s. The radio sets pendingIntroMuteMs right before it asks for the stream; the engine takes it when the stream
// opens (so another app's sound never inherits it). The engine applies it in the decode task, so it keeps working while
// the radio plays in the background. audioIntroMuteMs can be changed while playing (key A on the radio screen).
std::atomic<uint32_t> pendingIntroMuteMs{0}, audioIntroMuteMs{0};
std::atomic<uint16_t> audioGainPermille{1000};   // what the decode task applied last (for the screen and the tests)
uint32_t audioIntroSecondsLeft();
uint32_t audioStreamBitrateKbps();
bool newEngineIsRunning();

bool audioEngineRunning() { return newEngineIsRunning(); }

bool startAudioEngine() { return newEngineStart(); }

void stopAudioEngine() { if (newEngineIsRunning()) newEngineStop(); }

bool audioIsPlaying() { return newEngineIsRunning() && newEngineIsPlaying(); }

// ---------------------------------------------------------------- mic
// Why recordings can come out silent: M5Unified 0.3.0's M5.begin() drives GPIO46 high
// as an OUTPUT while it detects the board (M5Unified.hpp:357-361) and only
// gives the pin back on CoreS3 / AtomS3R / StampS3 (the switch at :417). On
// the Cardputer ADV, GPIO46 is the mic's data line from the ES8311, so it stayed
// an output fighting the codec, and every recording read a flat line. Older
// M5Unified (IDF 4.4 era, e.g. ip9-voicerec) didn't do this. So: turn the pin
// back into a plain input after M5.begin() and before every mic start.
static const gpio_num_t MIC_DATA_PIN = GPIO_NUM_46;

// Returns true if the pin's output driver was still on.
bool releaseMicDataPin() {
  bool wasDrivenAsOutput = (GPIO.enable1.val >> (MIC_DATA_PIN - 32)) & 1;   // enable1 = output enables for GPIO32 and up
  gpio_set_direction(MIC_DATA_PIN, GPIO_MODE_INPUT);
  gpio_pullup_dis(MIC_DATA_PIN);
  gpio_pulldown_dis(MIC_DATA_PIN);
  return wasDrivenAsOutput;
}
// ---------------------------------------------------------------- mic setups (ADV only)
// The ADV's mic goes through an ES8311 audio chip at I2C address 0x18. Logs
// showed M5's stock setup delivering near-silence, so there are four setups
// to try from the recorder's MIC TEST screen.
extern uint8_t micSetupMode;
static const uint8_t ES8311_ADDRESS = 0x18;
static const int MIC_SETUP_COUNT = 9;
// 1-4 are the old setups, unchanged, for comparison. 5-9 "arm" the codec's
// capture path after the I2S clock starts (a 0x0D write before the clock is
// silently ignored, and M5Unified 0.3.0 never repeats it on the ADV).
const char* micSetupNames[MIC_SETUP_COUNT] = {
  "1 STOCK (M5 default)", "2 STOCK + 30dB PREAMP", "3 FULL CHIP SETUP", "4 FULL SETUP, STEREO",
  "5 ARMED, STOCK GAIN", "6 ARMED + 21dB (M5 TUNED)", "7 ARMED + 30dB + FULL", "8 ARMED, DIGITAL MIC", "9 ARMED, MIC INPUT 2" };
bool micSetupIsStereo(uint8_t mode) { return mode == 4; }

void writeCodecRegister(uint8_t reg, uint8_t value) { m5::In_I2C.writeRegister8(ES8311_ADDRESS, reg, value, 400000); }

void logCodecRegisters() {
  static const uint8_t registersToDump[] = { 0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F,
                                             0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x1B, 0x1C, 0x32, 0x37, 0x44, 0x45 };
  String line = "ES8311";
  for (uint8_t reg : registersToDump) {
    char pair[10];
    snprintf(pair, sizeof(pair), " %02X=%02X", reg, m5::In_I2C.readRegister8(ES8311_ADDRESS, reg, 400000));
    line += pair;
    if (line.length() > 80) { queueLogLine(line.c_str()); line = "ES8311"; }
  }
  if (line.length() > 6) queueLogLine(line.c_str());
}

// The ES8311 only turns its recording path on when SYSTEM (0x0D) is written
// while the I2S clock runs (M5Unified.inl:556). Mic.begin() returns with the
// clock running, so: write it 3 times at about +30/+60/+90 ms, like M5's
// StopWatch code. Then the analog stage warms up for about 1 s.
bool armCodecCapturePath() {
  bool lastWriteAcknowledged = false;
  for (int attempt = 0; attempt < 3; ++attempt) {
    delay(30);
    lastWriteAcknowledged = m5::In_I2C.writeRegister8(ES8311_ADDRESS, 0x0D, 0x01, 100000);
  }
  if (!lastWriteAcknowledged) logf(LEVEL_ERROR, "MIC", "codec didn't acknowledge the capture arming write");
  else logf(LEVEL_INFO, "MIC", "capture path armed (0x0D written with the clock running)");
  return lastWriteAcknowledged;
}

// What Espressif's own ES8311 driver sets for a mic (the old setup 3).
void writeFullMicChipSetup() {
  writeCodecRegister(0x10, 0x1F);   // analog bias / reference
  writeCodecRegister(0x11, 0x7F);
  writeCodecRegister(0x15, 0x40);   // ADC ramp
  writeCodecRegister(0x16, 0x24);   // ADC digital gain +24 dB
  writeCodecRegister(0x17, 0xC8);   // ADC volume
  writeCodecRegister(0x1B, 0x0A);   // ADC high-pass
  writeCodecRegister(0x1C, 0x6A);   // equalizer bypass, DC offset cancel
}

// Called right after Mic.begin() (which applies M5's stock setup).
void applyMicSetup(uint8_t mode) {
  if (M5.getBoard() != m5::board_t::board_M5CardputerADV) return;
  // REG14: bit 6 = digital mic, bits 5:4 = input select (01 = Mic1p/Mic1n per M5's table), bits 3:0 = PGA gain, 3 dB a step.
  switch (mode) {
    case 1: break;                                                        // M5's table as is
    case 2: writeCodecRegister(0x14, 0x1A); break;                         // Mic1 + PGA +30 dB
    case 3: case 4: writeCodecRegister(0x14, 0x1A); writeFullMicChipSetup(); break;   // 4 = same, recorded in stereo
    case 5: armCodecCapturePath(); break;                                  // the fix alone, M5's gains
    case 6:                                                                // the fix + the gains M5 tuned for its other ES8311 mic
      armCodecCapturePath();
      writeCodecRegister(0x14, 0x17);   // Mic1 + PGA +21 dB (M5Unified.inl:1325: "SNR plateaus by this level")
      writeCodecRegister(0x17, 0xCB);   // ADC volume +6 dB
      writeCodecRegister(0x1C, 0x64);   // EQ bypass, dynamic high-pass (cuts rumble under 200 Hz at 16 kHz)
      break;
    case 7: armCodecCapturePath(); writeCodecRegister(0x14, 0x1A); writeFullMicChipSetup(); break;
    case 8: armCodecCapturePath(); writeCodecRegister(0x14, 0x5A); break;  // bit 6: digital mic on, in case the board's mic is digital
    case 9: armCodecCapturePath(); writeCodecRegister(0x14, 0x2A); break;  // input select 10 = the second mic input, PGA +30 dB
    default: break;
  }
  logf(LEVEL_INFO, "MIC", "setup %s", micSetupNames[(mode + MIC_SETUP_COUNT - 1) % MIC_SETUP_COUNT]);
  logCodecRegisters();
}

void switchToMicrophone() {
  stopAudioEngine();
  if (M5Cardputer.Speaker.isRunning()) M5Cardputer.Speaker.end();
  if (M5Cardputer.Mic.isRunning()) M5Cardputer.Mic.end();
  ensureScopeBuffers();
  if (releaseMicDataPin()) logf(LEVEL_WARN, "MIC", "GPIO46 (mic data) was being driven as an output again - released it");
  bool micStarted = M5Cardputer.Mic.begin();
  auto micConfig = M5Cardputer.Mic.config();
  char line[100];
  snprintf(line, sizeof(line), "MIC begin=%d enabled=%d board=%d din=%d ws=%d bck=%d port=%d rate=%lu mag=%d",
           micStarted, (int)M5Cardputer.Mic.isEnabled(), (int)M5.getBoard(), (int)micConfig.pin_data_in, (int)micConfig.pin_ws,
           (int)micConfig.pin_bck, (int)micConfig.i2s_port, (unsigned long)micConfig.sample_rate, (int)micConfig.magnification);
  queueLogLine(line);
  delay(20);   // let M5's own chip setup finish first
  applyMicSetup(micSetupMode);
}

void releaseMicrophone() {
  if (M5Cardputer.Mic.isRunning()) M5Cardputer.Mic.end();
  freeScopeBuffersIfUnused(!audioEngineRunning());   // the audio engine feeds the scope too
}

// ---------------------------------------------------------------- drawing
// Oscilloscope with graticule, auto-gain, and a rising-edge trigger so the
// wave holds still.
// smoothVoice: a 3-sample average for the mic (its trace is much noisier than a station's decoded audio).
void drawOscilloscope(int boxX, int boxY, int boxWidth, int boxHeight, bool smoothVoice = false) {
  screenCanvas.fillRoundRect(boxX, boxY, boxWidth, boxHeight, 3, theme.background);
  screenCanvas.drawRoundRect(boxX, boxY, boxWidth, boxHeight, 3, theme.dim);
  int centerY = boxY + boxHeight / 2;
  // Subtle graticule dots + clean center zero line so the trace owns the contrast
  screenCanvas.drawFastHLine(boxX + 2, centerY, boxWidth - 4, theme.dark);
  for (int division = 1; division < 8; ++division) {
    int gridX = boxX + division * boxWidth / 8;
    for (int dotY = boxY + 4; dotY < boxY + boxHeight - 3; dotY += 4) screenCanvas.drawPixel(gridX, dotY, theme.dark);
  }
  for (int division = 1; division < 4; ++division) {
    if (division == 2) continue;
    int gridY = boxY + division * boxHeight / 4;
    for (int dotX = boxX + 4; dotX < boxX + boxWidth - 3; dotX += 4) screenCanvas.drawPixel(dotX, gridY, theme.dark);
  }

  if (!scopeHistory) { screenCanvas.drawFastHLine(boxX + 2, centerY, boxWidth - 4, theme.dim); return; }   // no buffer: flat line
  int16_t snapshot[SCOPE_HISTORY_SAMPLES];
  int startIndex = scopeWriteIndex;
  for (int index = 0; index < SCOPE_HISTORY_SAMPLES; ++index) snapshot[index] = scopeHistory[(startIndex + index) % SCOPE_HISTORY_SAMPLES];
  if (smoothVoice) {
    int previous = snapshot[0];
    for (int index = 1; index < SCOPE_HISTORY_SAMPLES - 1; ++index) {
      int current = snapshot[index];
      snapshot[index] = (int16_t)((previous + 2 * current + snapshot[index + 1]) / 4);
      previous = current;
    }
  }

  bool signalIsStale = millis() - scopeLastUpdateMs > 300;
  int visibleSamples = boxWidth - 4;
  int peak = 1;
  for (int index = 0; index < SCOPE_HISTORY_SAMPLES; ++index) { int magnitude = abs(snapshot[index]); if (magnitude > peak) peak = magnitude; }
  if (peak < 1200) peak = 1200;     // don't blow silence up into noise

  int triggerIndex = 0;
  int searchLimit = SCOPE_HISTORY_SAMPLES - visibleSamples - 1;
  for (int index = 1; index < searchLimit; ++index) {
    if (snapshot[index - 1] < 0 && snapshot[index] >= 0) { triggerIndex = index; break; }
  }

  int halfHeight = boxHeight / 2 - 3;
  int previousY = centerY;
  for (int column = 0; column < visibleSamples; ++column) {
    int sample = signalIsStale ? 0 : snapshot[triggerIndex + column];
    int plotY = centerY - (sample * halfHeight) / peak;
    if (plotY < boxY + 2) plotY = boxY + 2;
    if (plotY > boxY + boxHeight - 3) plotY = boxY + boxHeight - 3;
    int plotX = boxX + 2 + column;
    if (plotY + 1 < boxY + boxHeight - 1) screenCanvas.drawPixel(plotX, plotY + 1, SLOT_BRIGHT_SCAN);     // soft phosphor trail
    if (column > 0) screenCanvas.drawLine(plotX - 1, previousY, plotX, plotY, theme.bright);
    previousY = plotY;
  }
}

// Level from the scope history (0..1000).
int currentAudioLevel() {
  if (!scopeHistory || millis() - scopeLastUpdateMs > 300) return 0;
  int64_t sumOfSquares = 0;
  for (int index = 0; index < SCOPE_HISTORY_SAMPLES; ++index) sumOfSquares += (int32_t)scopeHistory[index] * scopeHistory[index];
  int rms = (int)sqrt((double)sumOfSquares / SCOPE_HISTORY_SAMPLES);
  int level = rms * 1000 / 12000;
  return level > 1000 ? 1000 : level;
}

// Segmented meter with decaying peak-hold marker: green, then amber, then red at the top.
void drawLevelMeter(int x, int y, int segmentCount, int segmentWidth, int height, int level) {
  static int peakLevel = 0;
  static uint32_t peakHoldMs = 0;
  uint32_t now = millis();
  if (level >= peakLevel) { peakLevel = level; peakHoldMs = now; }
  else if (now - peakHoldMs > 450 && peakLevel > 0) { peakLevel = max(level, peakLevel - 35); }
  int peakSegment = peakLevel > 40 ? min(segmentCount - 1, (peakLevel * segmentCount - 1) / 1000) : -1;
  for (int segment = 0; segment < segmentCount; ++segment) {
    bool lit = segment * 1000 / segmentCount < level;
    bool isPeak = segment == peakSegment && !lit;
    uint16_t litColor = segment >= segmentCount * 85 / 100 ? theme.alert : (segment >= segmentCount * 65 / 100 ? theme.accent : theme.good);
    screenCanvas.fillRoundRect(x + segment * (segmentWidth + 1), y, segmentWidth, height, 1, (lit || isPeak) ? litColor : theme.dark);
  }
}
