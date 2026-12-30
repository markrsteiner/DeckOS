// =====================================================================
//  DeckOS core: theme, screen canvas, keyboard input, status bar, SD card
// =====================================================================
#pragma once
#include <M5Cardputer.h>
#include <SPI.h>
#include <SD.h>
#include "battery_estimate.h"
#include <WiFi.h>
#include <Preferences.h>
#include "list_navigation.h"
#include "screen_text.h"
#include <time.h>
#include <vector>
#include "deckos_log.h"   // logf() / queueLogLine() for every app
#include "serial_commands.h"   // the PC's test port: deckos:ping etc. over USB
#include "alarm_schedule.h"
#include "pomodoro.h"
#include "pickup_detector.h"
#include <atomic>
#include "sleep_plan.h"
#include <functional>

// ---------------------------------------------------------------- screen
static const int SCREEN_WIDTH  = 240;
static const int SCREEN_HEIGHT = 135;
static const int STATUS_BAR_HEIGHT = 16;
static const int HINT_BAR_HEIGHT = 13;
// No permanent hint bar - the controls show while Fn is held (controls sheet below), so content
// runs to the bottom. HINT_BAR_HEIGHT is still the height of the fallback bar.
static const int CONTENT_BOTTOM = SCREEN_HEIGHT - 2;   // last usable content row

// Text sizes. BODY is a bit taller than the old 8-pixel font; SMALL for tight spots.
#define FONT_BODY  (&fonts::DejaVu12)
#define FONT_SMALL (&fonts::DejaVu9)

// The screen's fonts only have plain ASCII: whatever is drawn or measured goes through screen_text.h first
struct DeckScreen : M5Canvas {
  using M5Canvas::M5Canvas;
  template <class... More> size_t drawString(const char* text, int32_t x, int32_t y, More... more) {
    if (isPlainAscii(text)) return M5Canvas::drawString(text, x, y, more...);
    char plain[256]; plainScreenText(text, plain, sizeof(plain));
    return M5Canvas::drawString(plain, x, y, more...);
  }
  template <class... More> size_t drawString(const String& text, int32_t x, int32_t y, More... more) { return drawString(text.c_str(), x, y, more...); }
  template <class... More> int32_t textWidth(const char* text, More... more) {
    if (isPlainAscii(text)) return M5Canvas::textWidth(text, more...);
    char plain[256]; plainScreenText(text, plain, sizeof(plain));
    return M5Canvas::textWidth(plain, more...);
  }
  template <class... More> int32_t textWidth(const String& text, More... more) { return textWidth(text.c_str(), more...); }
};
DeckScreen screenCanvas(&M5Cardputer.Display);
Preferences settingsStore;

// ---------------------------------------------------------------- theme
// The default look is SLATE (a dark slate palette with real contrast); the four
// CRT phosphor colors stay as choices under Settings > COLOR.
struct ThemeColors {
  uint16_t bright;      // headings, lines, selection bar fill
  uint16_t normal;      // body text (kept light so it reads well)
  uint16_t dim;         // secondary text, grid lines
  uint16_t dark;        // panel fills
  uint16_t background;  // near-black
  uint16_t alert;       // warnings, recording dot
  uint16_t accent;      // warm highlight: frequencies, times, values
  uint16_t info;        // cool highlight: genres, sub-labels
  uint16_t good;        // OK / live states
  uint16_t selectText;  // text drawn on top of the selection bar
};

// The screen canvas is a 16-color palette image (4 bits per pixel) to save
// memory for the radio decoder. Theme fields hold palette slot numbers.
enum PaletteSlot : uint8_t {
  SLOT_BACKGROUND = 0, SLOT_BRIGHT, SLOT_NORMAL, SLOT_DIM, SLOT_DARK, SLOT_ALERT, SLOT_ACCENT, SLOT_INFO, SLOT_GOOD, SLOT_BLACK,
  SLOT_BRIGHT_SCAN, SLOT_NORMAL_SCAN, SLOT_ACCENT_SCAN, SLOT_INFO_SCAN,   // darker copies used by the scanline effect
  SLOT_PAPER, SLOT_INK                                                     // notes: white paper, navy headings
};

enum PhosphorColor : uint8_t { PHOSPHOR_GREEN = 0, PHOSPHOR_AMBER, PHOSPHOR_BLUE, PHOSPHOR_WHITE, THEME_SLATE, PHOSPHOR_COUNT };
const char* phosphorColorNames[PHOSPHOR_COUNT] = { "GREEN", "AMBER", "BLUE", "WHITE", "SLATE" };

ThemeColors theme = { SLOT_BRIGHT, SLOT_NORMAL, SLOT_DIM, SLOT_DARK, SLOT_BACKGROUND, SLOT_ALERT, SLOT_ACCENT, SLOT_INFO, SLOT_GOOD, SLOT_BLACK };
uint8_t selectedPhosphorColor = THEME_SLATE;
bool scanlinesEnabled = false;   // part of the CRT look; Settings > SCANLINES
bool scanlinesPaused = false;    // the notes editor turns them off

struct RGB { uint8_t r, g, b; };
RGB paletteColors[16];   // what each slot is set to (deckos:shot sends it with a screenshot)
bool sendWholePicture = true;   // the next frame goes to the display even if it equals the last one
void setSlot(uint8_t slot, RGB color) { sendWholePicture = true; paletteColors[slot & 15] = color; screenCanvas.setPaletteColor(slot, color.r, color.g, color.b); }
RGB scanlineShade(RGB color) { return { (uint8_t)(color.r * 3 / 4), (uint8_t)(color.g * 3 / 4), (uint8_t)(color.b * 3 / 4) }; }

void applyTheme(uint8_t phosphor) {
  selectedPhosphorColor = phosphor % PHOSPHOR_COUNT;
  RGB bright, normal, dim, dark, accent, info;
  RGB background = {0, 0, 0}, alert = {255, 70, 60}, good = {80, 255, 120};
  switch (selectedPhosphorColor) {
    case THEME_SLATE:
      // deep midnight-slate canvas, elevated card surface, crisp near-white text, sky-blue accent, warm coral-amber, mint-teal
      background = {12, 16, 26}; bright = {98, 192, 255}; normal = {238, 242, 248}; dim = {104, 118, 144}; dark = {28, 36, 54};
      accent = {255, 172, 100}; info = {96, 224, 204}; alert = {255, 92, 92}; good = {82, 228, 144};
      break;
    case PHOSPHOR_AMBER: bright = {255, 190, 60};  normal = {255, 225, 170}; dim = {160, 110, 40}; dark = {60, 36, 8};  accent = {255, 255, 120}; info = {100, 220, 255}; break;
    case PHOSPHOR_BLUE:  bright = {100, 210, 255}; normal = {200, 235, 255}; dim = {60, 120, 170}; dark = {10, 36, 64}; accent = {255, 190, 60};  info = {160, 255, 200}; break;
    case PHOSPHOR_WHITE: bright = {240, 240, 230}; normal = {220, 220, 210}; dim = {130, 130, 125}; dark = {40, 40, 40}; accent = {255, 190, 60};  info = {100, 210, 255}; break;
    default:             bright = {60, 255, 130};  normal = {190, 255, 210}; dim = {40, 150, 80};  dark = {8, 48, 24};  accent = {255, 190, 40};  info = {90, 215, 255};  break;
  }
  setSlot(SLOT_BACKGROUND, background);
  setSlot(SLOT_BRIGHT, bright);   setSlot(SLOT_NORMAL, normal); setSlot(SLOT_DIM, dim); setSlot(SLOT_DARK, dark);
  setSlot(SLOT_ALERT, alert); setSlot(SLOT_ACCENT, accent); setSlot(SLOT_INFO, info); setSlot(SLOT_GOOD, good);
  setSlot(SLOT_BLACK, {0, 0, 0});
  setSlot(SLOT_BRIGHT_SCAN, scanlineShade(bright)); setSlot(SLOT_NORMAL_SCAN, scanlineShade(normal));
  setSlot(SLOT_ACCENT_SCAN, scanlineShade(accent)); setSlot(SLOT_INFO_SCAN, scanlineShade(info));
  setSlot(SLOT_PAPER, {248, 249, 252}); setSlot(SLOT_INK, {18, 44, 136});
}

// Scanline effect: every third row is drawn a little darker, like an old CRT.
// Each pixel is a 4-bit palette slot; swap bright slots for their darker copies.
uint8_t scanlineSlotLookup[16];
uint8_t scanlineByteLookup[256];

void buildScanlineLookup() {
  for (int slot = 0; slot < 16; ++slot) scanlineSlotLookup[slot] = slot;
  scanlineSlotLookup[SLOT_BRIGHT] = SLOT_BRIGHT_SCAN;
  scanlineSlotLookup[SLOT_NORMAL] = SLOT_NORMAL_SCAN;
  scanlineSlotLookup[SLOT_ACCENT] = SLOT_ACCENT_SCAN;
  scanlineSlotLookup[SLOT_INFO]   = SLOT_INFO_SCAN;
  for (int value = 0; value < 256; ++value) scanlineByteLookup[value] = (scanlineSlotLookup[value >> 4] << 4) | scanlineSlotLookup[value & 0x0F];
}

void applyScanlines() {
  if (!scanlinesEnabled || scanlinesPaused) return;
  uint8_t* pixelBuffer = (uint8_t*)screenCanvas.getBuffer();
  if (!pixelBuffer) return;
  const int bytesPerRow = SCREEN_WIDTH / 2;
  for (int row = 1; row < SCREEN_HEIGHT; row += 3) {
    uint8_t* rowStart = pixelBuffer + row * bytesPerRow;
    for (int column = 0; column < bytesPerRow; ++column) rowStart[column] = scanlineByteLookup[rowStart[column]];
  }
}

// A pending alert takes over the display and keyboard from the current app.
bool (*backgroundAlertHook)() = nullptr;
void (*backgroundRadioHook)() = nullptr;
void (*idleHousekeepingHook)() = nullptr;   // the radio rewind's clean-up while the engine is stopped
char backgroundRadioLabel[8] = "";
bool backgroundAlertDeferred = false;

enum BackgroundAlert : uint8_t { BACKGROUND_TIMER = 1, BACKGROUND_ALARM = 2, BACKGROUND_POMODORO = 4, BACKGROUND_CALENDAR = 8 };
char calendarAlertText[80] = "";   // what the CALENDAR alert says
uint8_t pendingBackgroundAlerts = 0;
uint8_t snoozedBackgroundAlerts = 0;
uint32_t backgroundSnoozeDeadlines[4] = {};
uint32_t backgroundAlertClosedAtMs = 0;
extern uint8_t screenBrightness;
bool idleDimmingEnabled = false;
bool screenDimmed = false;
bool displayTimedOut = false;
uint16_t screenOffSeconds = 180, saverSeconds = 60;
uint8_t timerVolume = 140, alarmVolume = 140, pagerDingVolume = 170;
uint8_t calendarLeadMinutes = 0;   // ding this many minutes before a calendar event (0 = calendar reminders off)
static const uint8_t CALENDAR_LEAD_CHOICES[] = { 0, 5, 10, 15, 30, 60 };
uint8_t irPowerLevel = 1;   // IR remote LED strength: 0 low, 1 medium, 2 high (see ir_frames.h)
uint8_t irHoldSpeed = 2;    // how fast a held remote key repeats: 0 slow, 1 medium, 2 fast
uint32_t calendarNextPollMs = 0;
bool pagerQuietHoursOn = false;                  // no ding for ordinary notifications between these times (calls still ring)
uint16_t pagerQuietStartMinute = 22 * 60, pagerQuietEndMinute = 7 * 60;   // minutes after midnight
uint32_t lastDisplayInputMs = 0;
uint16_t autoSleepMinutes = AUTO_SLEEP_DEFAULT_MINUTES;   // minutes of untouched keys before deep sleep; 0 = never by itself (Settings > AUTO SLEEP)
std::function<void()> saveWorkBeforeSleep;   // an app holding unsaved work (the Notes editor) sets this while it is open; deep sleep calls it first
// A long job nobody is watching (a podcast download, file sharing) holds off the automatic sleep while this object lives.
static int longTasksRunning = 0;
struct LongTaskGuard { LongTaskGuard() { ++longTasksRunning; } ~LongTaskGuard() { --longTasksRunning; } };

void resetDisplayIdle() {
  lastDisplayInputMs = millis();
  if (displayTimedOut) { M5Cardputer.Display.wakeup(); sendWholePicture = true; }
  if (screenDimmed || displayTimedOut) M5Cardputer.Display.setBrightness(screenBrightness);
  displayTimedOut = false;
  screenDimmed = false;
}
bool countdownRunning = false;
uint32_t countdownSetSeconds = 5 * 60;
uint32_t countdownEndsAtMs = 0;
uint32_t countdownRemainingMsWhenPaused = 5 * 60 * 1000UL;
AlarmSetting alarmSetting;
int lastAlarmMinute = -1;
PomodoroTimer pomodoroTimer;

void serviceBackgroundTasks();

bool listSelectionDrawnThisFrame = false;   // beginListRows() drew the sliding bar; rows then skip their own

static char currentScreenTitle[48] = "";   // own the title beyond drawStatusBar()
uint32_t framesPresented = 0;

// End of a screen loop: wait only for what's left of a ~25 ms frame (40 fps), instead of a fixed delay(20) on top of
// however long the frame took. Always yields at least 1 ms so other tasks (audio, Wi-Fi) get time.
void waitForNextFrame() {
  static const uint32_t FRAME_MS = 16;   // up to ~60 fps where the frame allows (push is ~13 ms)
  static uint32_t lastFrameStartMs = 0;
  uint32_t now = millis();
  uint32_t used = now - lastFrameStartMs;
  uint32_t interval = displayTimedOut ? 64 : screenDimmed ? 40 : FRAME_MS;
  delay(used < interval ? interval - used : 1);
  lastFrameStartMs = millis();
}

// Frame timing, measured where every screen ends up: the gap between frames and the time the push to the display
// takes. Every 5 s: "D UI <screen>: N fps, slowest frame X ms, push Y ms" (DEBUG, so Settings > DEBUG LOG).
void measureFrame(uint32_t pushStartUs, uint32_t pushEndUs) {
  static uint32_t lastFrameEndUs = 0, windowStartMs = 0, framesInWindow = 0, slowestFrameUs = 0, slowestPushUs = 0;
  static char windowScreen[sizeof(currentScreenTitle)] = "";
  uint32_t frameUs = lastFrameEndUs ? pushEndUs - lastFrameEndUs : 0;
  lastFrameEndUs = pushEndUs;
  const char* screen = currentScreenTitle[0] ? currentScreenTitle : "MENU";
  uint32_t now = millis();
  if (strcmp(screen, windowScreen) != 0) {
    snprintf(windowScreen, sizeof(windowScreen), "%s", screen);
    windowStartMs = now;
    framesInWindow = slowestFrameUs = slowestPushUs = 0;
    return;
  }
  framesInWindow++;
  if (frameUs > slowestFrameUs && frameUs < 2000000) slowestFrameUs = frameUs;   // ignore gaps where nothing was drawing
  if (pushEndUs - pushStartUs > slowestPushUs) slowestPushUs = pushEndUs - pushStartUs;
  if (now - windowStartMs >= 5000) {
    logf(LEVEL_DEBUG, "UI", "%s: %lu fps, slowest frame %lu ms, push %lu ms", screen, (unsigned long)(framesInWindow * 1000 / (now - windowStartMs)),
         (unsigned long)(slowestFrameUs / 1000), (unsigned long)(slowestPushUs / 1000));
    windowStartMs = now; framesInWindow = 0; slowestFrameUs = slowestPushUs = 0;
  }
}

void finishControlsForFrame();   // controls sheet, Tutorial Mode (defined with the hint bar)
// Sending a picture takes about 13 ms, and most of the time nothing on it moved. A fingerprint of the canvas tells
// whether it differs from the one on the display. Once a second it is sent anyway, so nothing wrong can stay there.
bool pictureNeedsSending() {
  static uint32_t lastFingerprint = 0, lastSentMs = 0;
  const uint32_t* pixels = (const uint32_t*)screenCanvas.getBuffer();
  uint32_t fingerprint = 0;
  for (int index = 0; index < SCREEN_WIDTH * SCREEN_HEIGHT / 8; ++index) {   // 8 pixels of 4 bits each
    uint32_t part = pixels[index] * 0xcc9e2d51u;
    fingerprint ^= ((part << 15) | (part >> 17)) * 0x1b873593u;
    fingerprint = ((fingerprint << 13) | (fingerprint >> 19)) * 5 + 0xe6546b64u;
  }
  if (!sendWholePicture && fingerprint == lastFingerprint && millis() - lastSentMs < 1000) return false;
  sendWholePicture = false;
  lastFingerprint = fingerprint;
  lastSentMs = millis();
  return true;
}

// Straight to the display, past presentFrame(): an alert, a help card, an in-between frame. What the app draws next
// is sent too, even if the app itself hasn't changed.
void sendCanvasNow() { screenCanvas.pushSprite(0, 0); sendWholePicture = true; }

void presentFrame() {
  listSelectionDrawnThisFrame = false;
  serviceBackgroundTasks();
  if (backgroundAlertHook && backgroundAlertHook()) return;
  uint32_t idleMs = millis() - lastDisplayInputMs;
  if (idleDimmingEnabled && screenOffSeconds && idleMs >= screenOffSeconds * 1000UL) {
    if (!displayTimedOut) {
      M5Cardputer.Display.sleep();
      displayTimedOut = true;
      logf(LEVEL_INFO, "POWER", "Display asleep after %u s", screenOffSeconds);
    }
    return;
  }
  if (idleDimmingEnabled && !screenDimmed && saverSeconds && idleMs >= saverSeconds * 1000UL) {
    screenDimmed = true;
    M5Cardputer.Display.setBrightness(max(1, screenBrightness / 4));
    logf(LEVEL_INFO, "POWER", "Battery saver after %u s", saverSeconds);
  }
  finishControlsForFrame();
  applyScanlines();
  uint32_t pushStartUs = micros();
  if (pictureNeedsSending()) screenCanvas.pushSprite(0, 0);
  ++framesPresented;
  measureFrame(pushStartUs, micros());
}

// Thick line without anti-aliasing (palette canvases can't blend).
void drawThickLine(int x0, int y0, int x1, int y1, int thickness, uint16_t color) {
  int half = thickness / 2;
  for (int offsetX = -half; offsetX <= half; ++offsetX)
    for (int offsetY = -half; offsetY <= half; ++offsetY)
      screenCanvas.drawLine(x0 + offsetX, y0 + offsetY, x1 + offsetX, y1 + offsetY, color);
}

// ---------------------------------------------------------------- keyboard
// One key press turned into simple flags. Navigation works with the bare
// arrow-labelled keys ( ; . , / ) in menus, and with Fn+arrow in text editors.
struct KeyPress {
  bool any = false;
  bool up = false, down = false, left = false, right = false;
  bool enter = false, back = false, escape = false;
  bool backspace = false, forwardDelete = false, tab = false, space = false;
  bool ctrl = false, fn = false, opt = false, alt = false;
  char typedCharacter = 0;   // printable character, 0 if none
  bool autoRepeat = false;   // true for the repeats of a held key (not the first press); Keyboard.isChange() can't tell, it only reports a change once
};

static uint32_t keyHeldSinceMs = 0;
static uint32_t lastKeyRepeatMs = 0;
static bool swallowHeldKey = false;   // the key that silenced an alarm doesn't repeat into the app

KeyPress buildKeyPress() {
  KeyPress press;
  Keyboard_Class::KeysState state = M5Cardputer.Keyboard.keysState();
  press.any = true;
  press.ctrl = state.ctrl; press.fn = state.fn; press.opt = state.opt; press.alt = state.alt;
  press.enter = state.enter;
  press.tab = state.tab;
  // M5Cardputer 1.1.1 reports the Backspace key as `del` and has no Fn layer:
  // Fn only sets state.fn, and the key's plain character still arrives in word.
  // So Fn+Backspace is forward delete, Fn+` is Escape, and Fn+; . , / are the arrows.
  press.backspace = state.del && !state.fn;
  press.forwardDelete = state.del && state.fn;
  if (!state.word.empty()) {
    press.typedCharacter = state.word[0];
    press.space = (press.typedCharacter == ' ');
    if (state.fn) {
      switch (press.typedCharacter) {
        case '`': press.escape = true; break;
        case ';': press.up = true; break;
        case '.': press.down = true; break;
        case ',': press.left = true; break;
        case '/': press.right = true; break;
        default: break;
      }
    }
  }
  return press;
}

// Physical keyboard read with key-repeat, no remapping.
KeyPress readKeyboardKey() {
  KeyPress none;
  bool changed = M5Cardputer.Keyboard.isChange();
  bool pressed = M5Cardputer.Keyboard.isPressed();
  uint32_t now = millis();
  if (swallowHeldKey) {
    if (!pressed) swallowHeldKey = false;
    return none;
  }
  if (changed) {
    if (pressed) { keyHeldSinceMs = now; lastKeyRepeatMs = now; return buildKeyPress(); }
    return none;
  }
  if (pressed && now - keyHeldSinceMs > 420 && now - lastKeyRepeatMs > 70) {
    lastKeyRepeatMs = now;
    KeyPress repeated = buildKeyPress();
    // Only repeat movement, deletion and plain characters, never Enter or Escape.
    repeated.enter = false; repeated.escape = false;
    repeated.autoRepeat = true;
    return repeated;
  }
  return none;
}

// Key presses queued by the PC's test commands (deckos:keys, ui_test_commands.h). They come out of readEditorKeyRaw() like
// real presses, 250 ms apart so each screen draws in between.
static const int INJECTED_KEY_SLOTS = 8;   // the scripts queue at most 3 at a time (RAM budget: 17 bytes each)
static const uint32_t INJECTED_KEY_SPACING_MS = 250;
KeyPress injectedKeys[INJECTED_KEY_SLOTS];
int injectedKeyCount = 0, injectedKeyNext = 0;
uint32_t lastInjectedKeyMs = 0;
int currentAppIndex = -1;   // the app on screen (DeckOS.ino's AppIndex), -1 = the main menu; for deckos:expect app

bool queueInjectedKey(const KeyPress& press) {
  if (injectedKeyNext >= injectedKeyCount) injectedKeyNext = injectedKeyCount = 0;
  if (injectedKeyCount >= INJECTED_KEY_SLOTS) return false;
  injectedKeys[injectedKeyCount++] = press;
  return true;
}

KeyPress takeInjectedKey() {
  if (injectedKeyNext >= injectedKeyCount || millis() - lastInjectedKeyMs < INJECTED_KEY_SPACING_MS) return {};
  lastInjectedKeyMs = millis();
  keyHeldSinceMs = lastInjectedKeyMs;   // a fresh press for the apps' "same key still held" checks
  return injectedKeys[injectedKeyNext++];
}

void serviceControlsSheet();
bool keyDismissesTutorial(const KeyPress& key);

// Hold OPT alone (about 1/3 s) on any screen: record a voice note and send it to the phone (app_voice_note.h sets the hook).
// The hold that started it doesn't fire again until OPT is let go. Not while the key that woke the screen is still down.
bool (*voiceNoteHotkeyHook)() = nullptr;
bool serviceVoiceNoteHotkey() {
  static uint32_t optAloneSinceMs = 0;
  static bool firedThisHold = false;
  bool optAlone = false;
  if (M5Cardputer.Keyboard.isPressed()) {
    Keyboard_Class::KeysState state = M5Cardputer.Keyboard.keysState();
    optAlone = state.opt && state.word.empty() && !state.fn && !state.ctrl && !state.alt && !state.enter && !state.del && !state.tab;
  }
  if (!optAlone) { optAloneSinceMs = 0; firedThisHold = false; return false; }
  if (firedThisHold || swallowHeldKey || displayTimedOut || !voiceNoteHotkeyHook) return false;
  uint32_t now = millis();
  if (!optAloneSinceMs) optAloneSinceMs = now ? now : 1;
  if (now - optAloneSinceMs < 350) return false;
  firedThisHold = true;
  applyTheme(selectedPhosphorColor);   // the menu borrows the paper color for its grid; the QR code needs real white
  voiceNoteHotkeyHook();
  lastDisplayInputMs = millis();
  return true;
}

KeyPress readEditorKeyRaw() {
  serviceBackgroundTasks();
  if (backgroundRadioHook) backgroundRadioHook();
  if (idleHousekeepingHook) idleHousekeepingHook();
  serviceLog();   // every screen polls keys, so the log is written from here
  serviceSerialCommands();   // and the PC's self-test commands are answered here
  if (backgroundAlertHook && backgroundAlertHook()) return {};
  KeyPress injected = takeInjectedKey();
  if (injected.any) { lastDisplayInputMs = millis(); resetDisplayIdle(); return injected; }
  bool pressed = M5Cardputer.Keyboard.isPressed();
  if ((screenDimmed || displayTimedOut) && pressed) {
    resetDisplayIdle();
    swallowHeldKey = true;
  }
  serviceControlsSheet();
  if (serviceVoiceNoteHotkey()) return {};
  KeyPress key = readKeyboardKey();
  if (key.any || pressed) lastDisplayInputMs = millis();
  // Fn alone is the "show the controls" key : it never reaches an app, so "any key" screens ignore it.
  if (key.any && key.fn && !key.typedCharacter && !key.enter && !key.backspace && !key.forwardDelete && !key.tab &&
      !key.ctrl && !key.opt && !key.alt) return {};
  keyDismissesTutorial(key);   // the key still goes to the app
  return key;
}

// Screens you type on: ESC leaves them like any other screen, with or without FN. ALT+ESC types the ` that shares its key
// (code in notes, some Wi-Fi passwords).
KeyPress readTypingKey() {
  KeyPress press = readEditorKeyRaw();
  if (press.typedCharacter == '`' && !press.alt && !press.autoRepeat) press.escape = true;
  if (press.typedCharacter == '`' && !press.alt) press.typedCharacter = 0;
  return press;
}

KeyPress remapForMenus(KeyPress press) {
  if (!press.any) return press;
  switch (press.typedCharacter) {
    case ';': press.up = true; break;
    case '.': press.down = true; break;
    case ',': press.left = true; break;
    case '/': press.right = true; break;
    case '`': press.back = true; break;
    default: break;
  }
  if (press.backspace || press.escape) press.back = true;
  return press;
}

// The \ key opens the current app's own settings . Only screens that read keys through
// readNavigationKey() see it, so text boxes and the note editor still type a backslash. DeckOS.ino sets the hook.
bool (*appSettingsKeyHook)() = nullptr;
KeyPress readNavigationKey() {
  KeyPress press = remapForMenus(readEditorKeyRaw());
  if (press.typedCharacter == '\\' && !press.ctrl && !press.fn && !press.opt && !press.alt && !press.autoRepeat &&
      appSettingsKeyHook && appSettingsKeyHook()) return {};
  return press;
}

// Up/down in a list (list_navigation.h): most lists wrap on a fresh press, never on a held key.
int stepListSelection(int selected, int count, const KeyPress& press, bool wrapAround) {
  return stepListIndex(selected, count, press.up, press.down, press.autoRepeat, wrapAround);
}

// Volume: volume is - and = (also _ and +) everywhere; the arrows only navigate.
// -1, +1, or 0 when the key isn't a volume key.
int volumeStepFromKey(const KeyPress& press) {
  if (!press.any || press.ctrl || press.fn) return 0;
  switch (press.typedCharacter) {
    case '=': case '+': return 1;
    case '-': case '_': return -1;
    default: return 0;
  }
}

// ---------------------------------------------------------------- SD card
static const int SD_SPI_SCK_PIN  = 40;
static const int SD_SPI_MISO_PIN = 39;
static const int SD_SPI_MOSI_PIN = 14;
static const int SD_SPI_CS_PIN   = 12;

const char* NOTES_FOLDER      = "/deckos/notes";
const char* RECORDINGS_FOLDER = "/deckos/recordings";
const char* RADIO_FOLDER      = "/deckos/radio";
const char* STATIONS_FILE     = "/deckos/radio/stations.txt";
const char* WIFI_FILE         = "/deckos/wifi.txt";
const char* PODCASTS_FOLDER   = "/deckos/podcasts";
const char* MUSIC_FOLDER      = "/deckos/music";

bool sdCardMounted = false;
uint32_t sdCardFrequency = 0;
uint32_t sdCardSizeMegabytes = 0;   // read once at mount: asking the card every frame (Settings) made the list stutter
String lastSdError = "";

bool ensureFolderExists(const char* folderPath) {
  if (SD.exists(folderPath)) return true;
  // SD.mkdir only makes one level, so walk the path.
  String path = folderPath;
  for (int index = 1; index <= (int)path.length(); ++index) {
    if (index == (int)path.length() || path[index] == '/') {
      String partial = path.substring(0, index);
      if (!SD.exists(partial)) {
        if (!SD.mkdir(partial)) { lastSdError = "Can't create " + partial; return false; }
      }
    }
  }
  return true;
}

bool mountSdCard(uint32_t frequency = 25000000) {
  // whatever the result, the boot log can go out now (see logHeldForSdCard)
  struct ReleaseLogWhenDone { ~ReleaseLogWhenDone() { logHeldForSdCard = false; } } releaseLogWhenDone;
  SD.end();
  sdCardFrequency = 0;
  SPI.end();
  SPI.begin(SD_SPI_SCK_PIN, SD_SPI_MISO_PIN, SD_SPI_MOSI_PIN, SD_SPI_CS_PIN);
  if (!SD.begin(SD_SPI_CS_PIN, SPI, frequency)) {
    sdCardMounted = false;
    logf(LEVEL_WARN, "SD", "no card (SD.begin failed)");
    lastSdError = "No SD card found";
    return false;
  }
  if (SD.cardType() == CARD_NONE) {
    sdCardMounted = false;
    lastSdError = "No SD card found";
    return false;
  }
  // The very first DeckOS kept its files in /deckos-gift. That folder gets its new name once, with everything in it.
  if (!SD.exists("/deckos") && SD.exists("/deckos-gift"))
    logf(LEVEL_INFO, "SD", SD.rename("/deckos-gift", "/deckos") ? "the old folder is now /deckos" : "the old folder /deckos-gift couldn't be renamed");
  sdCardMounted = ensureFolderExists(NOTES_FOLDER) && ensureFolderExists(RECORDINGS_FOLDER) && ensureFolderExists(RADIO_FOLDER)
               && ensureFolderExists(PODCASTS_FOLDER) && ensureFolderExists(MUSIC_FOLDER);
  if (sdCardMounted) { lastSdError = ""; sdCardFrequency = frequency; sdCardSizeMegabytes = (uint32_t)(SD.cardSize() / (1024 * 1024)); }
  else logf(LEVEL_ERROR, "SD", "card found but folders couldn't be made under /deckos");
  return sdCardMounted;
}

// Quick health check before file work, so a pulled card is caught.
bool sdCardStillPresent() {
  if (!sdCardMounted) return false;
  if (SD.cardType() == CARD_NONE || !SD.exists("/deckos")) {
    sdCardMounted = false;
    lastSdError = "SD card was removed";
    return false;
  }
  return true;
}

// Before saving something that was typed: a card that was out for a moment and is back in gets picked up again.
bool sdCardReadyToSave() { return sdCardStillPresent() || mountSdCard(); }

#include "card_save.h"

// ---------------------------------------------------------------- drawing helpers
// Draw text cut short with "..." so it fits a pixel width.
// Cuts text to fit maxWidth pixels, ending in "...". Runs for every list row
// every frame, so it measures in a stack buffer (binary search, no heap) and
// makes just one String at the end. The old version made a new String for
// every character it removed.
String fitTextToWidth(const String& text, int maxWidth) {
  if (screenCanvas.textWidth(text) <= maxWidth) return text;
  char measured[164];
  int textLength = min((int)text.length(), (int)sizeof(measured) - 4);
  auto widthWhenCutAt = [&](int keptCharacters) {
    while (keptCharacters > 0 && ((uint8_t)text[keptCharacters] & 0xc0) == 0x80) --keptCharacters;
    memcpy(measured, text.c_str(), keptCharacters);
    memcpy(measured + keptCharacters, "...", 4);
    return screenCanvas.textWidth(measured);
  };
  int fewestKept = 1, mostKept = textLength - 1, bestKept = 1;   // keep at least one character, like before
  while (fewestKept <= mostKept) {
    int middle = (fewestKept + mostKept) / 2;
    if (widthWhenCutAt(middle) <= maxWidth) { bestKept = middle; fewestKept = middle + 1; } else mostKept = middle - 1;
  }
  widthWhenCutAt(bestKept);
  return String(measured);
}

struct TextScroll {
  uint32_t textHash = 0;
  uint32_t startedAtMs = 0;
  uint32_t lastDrawAtMs = 0;
};

void drawScrollingText(const char* text, int left, int top, int width, int height, TextScroll& scroll) {
  int textWidth = screenCanvas.textWidth(text);
  int centerY = top + height / 2;
  screenCanvas.setTextDatum(middle_left);
  if (textWidth <= width) {
    scroll.textHash = 0;
    screenCanvas.drawString(text, left, centerY);
    return;
  }

  uint32_t textHash = 2166136261UL;
  for (const char* character = text; *character; ++character) textHash = (textHash ^ (uint8_t)*character) * 16777619UL;
  uint32_t now = millis();
  if (textHash != scroll.textHash || now - scroll.lastDrawAtMs > 250) {
    scroll.textHash = textHash;
    scroll.startedAtMs = now;
  }
  scroll.lastDrawAtMs = now;
  uint32_t elapsed = now - scroll.startedAtMs;
  int travel = textWidth + 30;
  int offset = elapsed < 200 ? 0 : ((elapsed - 200) / 25) % travel;
  int32_t previousX, previousY, previousWidth, previousHeight;
  screenCanvas.getClipRect(&previousX, &previousY, &previousWidth, &previousHeight);
  screenCanvas.setClipRect(left, top, width, height);
  screenCanvas.drawString(text, left - offset, centerY);
  screenCanvas.drawString(text, left - offset + travel, centerY);
  screenCanvas.setClipRect(previousX, previousY, previousWidth, previousHeight);
}

void drawWifiIcon(int x, int y) {
  bool connected = WiFi.status() == WL_CONNECTED;
  int signalBars = 0;
  if (connected) {
    long rssi = WiFi.RSSI();
    signalBars = rssi > -55 ? 4 : rssi > -67 ? 3 : rssi > -78 ? 2 : 1;
  }
  for (int bar = 0; bar < 4; ++bar) {
    int barHeight = 2 + bar * 2;
    uint16_t color = (bar < signalBars) ? theme.bright : theme.dim;
    screenCanvas.fillRect(x + bar * 3, y + 9 - barHeight, 2, barHeight, color);
  }
  if (!connected) screenCanvas.fillCircle(x + 1, y + 2, 1, theme.alert);
}

BatteryEstimator batteryEstimate;   // watched from the status bar's 2 s battery readings

// The battery at the right of the status bar: a body wide enough for "100" in the body font, the terminal on its left.
static const int BATTERY_BODY_WIDTH = 33, BATTERY_BODY_HEIGHT = 13, BATTERY_NUB_WIDTH = 2;
static const int BATTERY_TOTAL_WIDTH = BATTERY_BODY_WIDTH + BATTERY_NUB_WIDTH;

void drawBatteryPercent() {
  static int level = -1;
  static bool charging = false;
  static uint32_t lastReadMs = 0;
  uint32_t now = millis();
  if (!lastReadMs || now - lastReadMs >= 2000) {
    lastReadMs = now;
    level = M5Cardputer.Power.getBatteryLevel();
    charging = M5Cardputer.Power.isCharging();
    batteryEstimatorSample(batteryEstimate, now / 1000, level, charging);
  }
  // Battery icon: the number inside the battery, terminal on the right: [85]-. White
  // normally, orange below 40, red below 15, green with a lightning bolt while charging; no blinking, no % sign; [--]- when
  // there's no reading. A faint fill behind the digits still shows the level at a glance.
  char text[6];
  if (level >= 0) snprintf(text, sizeof(text), "%d", min(level, 100));
  else strcpy(text, "--");
  uint16_t levelColor = level < 0 ? theme.dim : charging ? theme.good : level < 15 ? theme.alert : level < 40 ? theme.accent : theme.normal;
  int bodyRight = SCREEN_WIDTH - 2 - BATTERY_NUB_WIDTH, bodyLeft = bodyRight - BATTERY_BODY_WIDTH + 1;
  int bodyTop = (STATUS_BAR_HEIGHT - 1 - BATTERY_BODY_HEIGHT) / 2, middleY = bodyTop + BATTERY_BODY_HEIGHT / 2;
  uint16_t outline = level < 0 ? theme.dim : charging ? theme.good : level < 15 ? theme.alert : theme.normal;
  screenCanvas.fillRect(bodyLeft + 1, bodyTop + 1, BATTERY_BODY_WIDTH - 2, BATTERY_BODY_HEIGHT - 2, theme.background);
  if (level > 0) {
    int fillWidth = max(1, (BATTERY_BODY_WIDTH - 4) * min(level, 100) / 100);
    screenCanvas.fillRect(bodyLeft + 2, bodyTop + 2, fillWidth, BATTERY_BODY_HEIGHT - 4, theme.dark);
  }
  screenCanvas.drawRoundRect(bodyLeft, bodyTop, BATTERY_BODY_WIDTH, BATTERY_BODY_HEIGHT, 2, outline);
  screenCanvas.fillRect(bodyRight + 1, bodyTop + 4, BATTERY_NUB_WIDTH, BATTERY_BODY_HEIGHT - 8, outline);
  int digitsCenterX = bodyLeft + BATTERY_BODY_WIDTH / 2;
  if (charging && level >= 0) {
    // lightning bolt at the left inside edge (7 px tall), digits move right to make room
    int boltX = bodyLeft + 3;
    screenCanvas.fillTriangle(boltX + 3, middleY - 4, boltX, middleY + 1, boltX + 3, middleY, theme.good);
    screenCanvas.fillTriangle(boltX + 1, middleY + 4, boltX + 4, middleY - 1, boltX + 1, middleY, theme.good);
    digitsCenterX += 3;
  }
  screenCanvas.setFont(charging && level >= 100 ? FONT_SMALL : FONT_BODY);   // "100" and the bolt don't both fit in the big font
  screenCanvas.setTextDatum(middle_center);
  screenCanvas.setTextColor(levelColor);
  screenCanvas.drawString(text, digitsCenterX, middleY);
}

bool use24HourClock = false;

// An unset system clock starts near the Unix epoch.
constexpr time_t FIRST_VALID_CLOCK_EPOCH = 1704067200;   // 2024-01-01 UTC
bool readLocalTime(struct tm& timeInfo) {
  time_t now = time(nullptr);
  return now >= FIRST_VALID_CLOCK_EPOCH && localtime_r(&now, &timeInfo);
}

// Pick up to wake (pickup_detector.h): while the screen is off or dimmed, read the motion sensor every 100 ms and turn the
// screen on when the unit is picked up. Not while sleep sounds play (turning over in bed shouldn't light the room).
bool serialTestMute = false;   // deckos:mute on (tests only): metronome and trainer clicks stay silent; no setting changes
bool pickupToWakeEnabled = true;                // Settings > POWER > PICK UP WAKE (NVS "pickupWake")
std::atomic<bool> sleepSoundsPlaying{false};    // app_sleep_sounds.h sets it; deep_sleep.h won't idle-sleep while it's true
uint32_t pickupWakeCount = 0;
void servicePickupToWake(uint32_t now) {
  static PickupDetector detector;
  static uint32_t lastReadMs = 0;
  static bool watching = false;
  bool shouldWatch = pickupToWakeEnabled && (displayTimedOut || screenDimmed) && !sleepSoundsPlaying.load() && M5.Imu.isEnabled();
  if (!shouldWatch) { if (watching) detector.reset(); watching = false; return; }
  watching = true;
  if (now - lastReadMs < 100) return;
  lastReadMs = now;
  M5.Imu.update();
  float x = 0, y = 0, z = 0;
  if (!M5.Imu.getAccel(&x, &y, &z)) return;
  if (detector.feed(x, y, z)) {
    ++pickupWakeCount;
    logf(LEVEL_INFO, "POWER", "Picked up: screen on");
    resetDisplayIdle();
  }
}

// One caller task drives the timers from UI frames, keys and blocking app loops.
// Only latch events here. Drawing, speaker, logging and storage are handled separately.
void serviceBackgroundTasks() {
  uint32_t now = millis();
  servicePickupToWake(now);
  for (int index = 0; snoozedBackgroundAlerts && index < 4; ++index) {
    uint8_t alert = 1 << index;
    if ((snoozedBackgroundAlerts & alert) && (int32_t)(backgroundSnoozeDeadlines[index] - now) <= 0) {
      snoozedBackgroundAlerts &= ~alert;
      pendingBackgroundAlerts |= alert;
    }
  }
  if (countdownRunning && (int32_t)(countdownEndsAtMs - now) <= 0) {
    countdownRunning = false;
    countdownRemainingMsWhenPaused = 0;
    pendingBackgroundAlerts |= BACKGROUND_TIMER;
  }
  if (pomodoroTimer.update(now)) pendingBackgroundAlerts |= BACKGROUND_POMODORO;

  if (!alarmSetting.enabled) return;
  static uint32_t previousAlarmCheckMs = 0;
  if (now - previousAlarmCheckMs < 250) return;
  previousAlarmCheckMs = now;
  struct tm localTime;
  if (!readLocalTime(localTime) || !alarmMatches(alarmSetting, localTime.tm_wday, localTime.tm_hour, localTime.tm_min)) return;
  int localMinute = (localTime.tm_year * 366 + localTime.tm_yday) * 1440 + localTime.tm_hour * 60 + localTime.tm_min;
  if (localMinute == lastAlarmMinute) return;
  lastAlarmMinute = localMinute;
  pendingBackgroundAlerts |= BACKGROUND_ALARM;
}

// "512 MB", "29 GB"
String sdSizeText(uint64_t bytes) {
  const uint32_t megabytes = (uint32_t)(bytes >> 20);
  return megabytes < 1024 ? String(megabytes) + " MB" : String((megabytes + 512) / 1024) + " GB";
}

int displayHour(int hour24) {
  if (use24HourClock) return hour24;
  int hour12 = hour24 % 12;
  return hour12 == 0 ? 12 : hour12;
}

String currentClockText(bool withSeconds) {
  struct tm timeInfo;
  if (!readLocalTime(timeInfo)) return withSeconds ? "--:--:--" : "--:--";
  char text[12];
  if (withSeconds) snprintf(text, sizeof(text), "%d:%02d:%02d", displayHour(timeInfo.tm_hour), timeInfo.tm_min, timeInfo.tm_sec);
  else snprintf(text, sizeof(text), "%d:%02d", displayHour(timeInfo.tm_hour), timeInfo.tm_min);
  return String(text);
}

void drawStatusBar(const char* title) {
  if (strncmp(currentScreenTitle, title, sizeof(currentScreenTitle) - 1) != 0)
    snprintf(currentScreenTitle, sizeof(currentScreenTitle), "%s", title);
  // Header: elevated dark bar, subtle bottom rule with bright title accent, rounded accent pill before the title.
  screenCanvas.fillRect(0, 0, SCREEN_WIDTH, STATUS_BAR_HEIGHT, theme.dark);
  screenCanvas.drawFastHLine(0, STATUS_BAR_HEIGHT - 1, SCREEN_WIDTH, theme.dim);
  screenCanvas.fillRoundRect(2, 3, 3, STATUS_BAR_HEIGHT - 6, 1, theme.accent);
  screenCanvas.setFont(FONT_BODY);
  screenCanvas.setTextSize(1);
  screenCanvas.setTextColor(theme.bright);
  int highlightW = min(48, max(22, (int)screenCanvas.textWidth(title) + 8));
  screenCanvas.drawFastHLine(0, STATUS_BAR_HEIGHT - 1, highlightW, theme.bright);
  // right to left: 2 px margin, the battery, 4 px, the Wi-Fi bars (12 px, drawn from clockRight + 4), 4 px
  constexpr int clockRight = SCREEN_WIDTH - 2 - BATTERY_TOTAL_WIDTH - 4 - 12 - 4;
  String clockText = currentClockText(false);
  int titleWidth = clockRight - screenCanvas.textWidth(clockText) - 14;
  bool showPomodoro = pomodoroTimer.phase() != POMODORO_IDLE;
  bool showBackgroundRadio = backgroundRadioLabel[0] && (!showPomodoro || (millis() / 3000) % 2);
  showPomodoro = showPomodoro && !showBackgroundRadio;
  int badgeRight = titleWidth + 8;
  if (showBackgroundRadio) {
    screenCanvas.setFont(FONT_SMALL);
    int pillW = (int)screenCanvas.textWidth(backgroundRadioLabel) + 6;
    titleWidth -= pillW + 4;
    int pillX = badgeRight - pillW;
    screenCanvas.fillRoundRect(pillX, 3, pillW, 10, 2, theme.background);
    screenCanvas.drawRoundRect(pillX, 3, pillW, 10, 2, theme.good);
    screenCanvas.setTextDatum(middle_center);
    screenCanvas.setTextColor(theme.good);
    screenCanvas.drawString(backgroundRadioLabel, pillX + pillW / 2, STATUS_BAR_HEIGHT / 2);
    screenCanvas.setFont(FONT_BODY);
  }
  char pomodoroMinutes[12];
  if (showPomodoro) {
    uint32_t minutesLeft = (pomodoroTimer.remainingMs(millis()) + 59999) / 60000;
    snprintf(pomodoroMinutes, sizeof(pomodoroMinutes), "%lum", (unsigned long)minutesLeft);
    screenCanvas.setFont(FONT_SMALL);
    int minutesWidth = (int)screenCanvas.textWidth(pomodoroMinutes);
    int pillW = minutesWidth + 12;
    titleWidth -= pillW + 4;
    uint16_t color = pomodoroTimer.isPaused() ? theme.dim : theme.good;
    int pillX = badgeRight - pillW;
    screenCanvas.fillRoundRect(pillX, 3, pillW, 10, 2, theme.background);
    screenCanvas.drawRoundRect(pillX, 3, pillW, 10, 2, color);
    screenCanvas.fillCircle(pillX + 4, STATUS_BAR_HEIGHT / 2, 2, color);
    screenCanvas.setTextDatum(middle_right);
    screenCanvas.setTextColor(color);
    screenCanvas.drawString(pomodoroMinutes, pillX + pillW - 3, STATUS_BAR_HEIGHT / 2);
    screenCanvas.setFont(FONT_BODY);
  }
  static TextScroll titleScroll;
  screenCanvas.setTextColor(theme.bright);
  drawScrollingText(title, 8, 0, max(16, titleWidth), STATUS_BAR_HEIGHT - 1, titleScroll);
  screenCanvas.setTextDatum(middle_right);
  screenCanvas.setTextColor(theme.accent);
  screenCanvas.drawString(clockText, clockRight, STATUS_BAR_HEIGHT / 2);
  drawWifiIcon(clockRight + 4, 3);
  drawBatteryPercent();
  screenCanvas.setFont(FONT_BODY);
}

// One row of a list. Selected rows get a solid bar with dark text, which
// reads much better on this little screen than an outline.
// ---------------------------------------------------------------- UI kit: big numbers, progress
// Big readouts (timers, alarm, pomodoro, days until, recorder time). Uses the largest REAL font that fits both
// maxWidth and maxHeight, never a scaled-down one (scaling blurs the pixels). The 7-segment Font7 only has digits
// and ": . -", so other text skips it. ghostSegments draws dim 8s behind 7-segment digits, like a real LCD.
void drawBigNumber(const char* text, int anchorX, int anchorY, int maxWidth, int maxHeight, uint16_t color,
                   textdatum_t datum = middle_center, bool ghostSegments = false) {
  bool sevenSegmentOk = true;
  for (const char* character = text; *character; ++character)
    if (!strchr("0123456789:.- ", *character)) { sevenSegmentOk = false; break; }
  // (no Orbitron 32: its 4.6 KB of glyphs would be one more big data symbol; Orbitron 24 is already linked for the boot screen)
  const lgfx::IFont* candidates[] = { &fonts::Font7, &fonts::Orbitron_Light_24, &fonts::Font4, FONT_BODY };
  screenCanvas.setTextSize(1);
  const lgfx::IFont* chosen = FONT_BODY;
  for (const lgfx::IFont* font : candidates) {
    if (font == &fonts::Font7 && !sevenSegmentOk) continue;
    screenCanvas.setFont(font);
    if (screenCanvas.textWidth(text) <= maxWidth && screenCanvas.fontHeight() <= maxHeight) { chosen = font; break; }
  }
  screenCanvas.setFont(chosen);
  screenCanvas.setTextDatum(datum);
  if (ghostSegments && chosen == &fonts::Font7) {
    char ghost[24];
    strncpy(ghost, text, sizeof(ghost) - 1); ghost[sizeof(ghost) - 1] = 0;
    for (char* character = ghost; *character; ++character) if (isdigit((unsigned char)*character)) *character = '8';
    screenCanvas.setTextColor(theme.dark);
    screenCanvas.drawString(ghost, anchorX, anchorY);
  }
  screenCanvas.setTextColor(color);
  screenCanvas.drawString(text, anchorX, anchorY);
}

// A ring that fills clockwise from 12 o'clock (fraction 0..1), on a dim track.
void drawProgressRing(int centerX, int centerY, int outerRadius, int thickness, float fraction, uint16_t color) {
  if (fraction < 0) fraction = 0; if (fraction > 1) fraction = 1;
  screenCanvas.fillArc(centerX, centerY, outerRadius - thickness, outerRadius, 0, 360, theme.dark);
  if (fraction > 0.001f) screenCanvas.fillArc(centerX, centerY, outerRadius - thickness, outerRadius, 270, 270 + 360 * fraction, color);
}

// A rounded track (dark fill, dim outline) with a 1 px gap inside, filled left to right (fraction 0..1).
void drawProgressBar(int x, int y, int width, int height, float fraction, uint16_t color) {
  if (fraction < 0) fraction = 0; if (fraction > 1) fraction = 1;
  int trackRadius = min(3, height / 2);
  screenCanvas.fillRoundRect(x, y, width, height, trackRadius, theme.dark);
  screenCanvas.drawRoundRect(x, y, width, height, trackRadius, theme.dim);
  int innerWidth = (int)((width - 4) * fraction + 0.5f);
  if (innerWidth > 0) screenCanvas.fillRoundRect(x + 2, y + 2, innerWidth, height - 4, min(2, (height - 4) / 2), color);
}

// Sleek rounded slider bar with subtle thumb circle (volume, brightness, settings).
void drawSliderBar(int x, int y, int width, int height, float fraction, uint16_t fillColor, bool selected = false) {
  if (fraction < 0) fraction = 0; if (fraction > 1) fraction = 1;
  int radius = height / 2;
  uint16_t trackColor = selected ? theme.background : theme.dark;
  uint16_t borderColor = selected ? theme.selectText : theme.dim;
  screenCanvas.fillRoundRect(x, y, width, height, radius, trackColor);
  screenCanvas.drawRoundRect(x, y, width, height, radius, borderColor);
  int innerW = width - 4;
  int fillW = (int)(innerW * fraction + 0.5f);
  if (fillW > 0) screenCanvas.fillRoundRect(x + 2, y + 2, max(2, fillW), max(1, height - 4), max(1, (height - 4) / 2), selected ? theme.normal : fillColor);   // the picked row is bright and its track black: white shows on both
  int knobX = x + 2 + constrain(fillW, 2, max(2, innerW - 2));
  screenCanvas.fillCircle(knobX, y + height / 2, max(2, height / 2), theme.normal);
}

// Sleek rounded pill toggle switch (ON / OFF settings).
void drawTogglePill(int rightX, int centerY, bool isOn, bool selected = false) {
  static const int PILL_W = 22, PILL_H = 10;
  int left = rightX - PILL_W, top = centerY - PILL_H / 2;
  uint16_t bg = isOn ? (selected ? theme.selectText : theme.good) : (selected ? theme.background : theme.dark);
  uint16_t border = selected ? theme.selectText : (isOn ? theme.good : theme.dim);
  screenCanvas.fillRoundRect(left, top, PILL_W, PILL_H, PILL_H / 2, bg);
  screenCanvas.drawRoundRect(left, top, PILL_W, PILL_H, PILL_H / 2, border);
  int knobX = isOn ? (left + PILL_W - 5) : (left + 5);
  uint16_t knobColor = isOn ? (selected ? theme.good : SLOT_BLACK) : theme.normal;
  screenCanvas.fillCircle(knobX, centerY, 3, knobColor);
}

// Proportional-width modern pill/underline tab strip shared across Clock (5 tabs), Weather (3 tabs), and Timers (2 tabs).
void drawTabRow(const char* const* tabNames, int tabCount, int activeTab) {
  screenCanvas.setFont(FONT_SMALL);
  screenCanvas.setTextDatum(middle_center);
  int namesWidth = 0;
  for (int tab = 0; tab < tabCount; ++tab) namesWidth += (int)screenCanvas.textWidth(tabNames[tab]);
  int padding = (SCREEN_WIDTH - namesWidth) / tabCount;
  int tabTop = STATUS_BAR_HEIGHT;
  int tabHeight = 13;
  screenCanvas.fillRect(0, tabTop, SCREEN_WIDTH, tabHeight, theme.background);
  screenCanvas.drawFastHLine(0, tabTop + tabHeight - 1, SCREEN_WIDTH, theme.dark);
  int tabX = (SCREEN_WIDTH - namesWidth - padding * tabCount) / 2;
  for (int tab = 0; tab < tabCount; tabX += (int)screenCanvas.textWidth(tabNames[tab]) + padding, ++tab) {
    int tabWidth = (int)screenCanvas.textWidth(tabNames[tab]) + padding;
    if (tab == activeTab) {
      screenCanvas.fillRoundRect(tabX + 2, tabTop + 1, tabWidth - 4, tabHeight - 3, 3, theme.dark);
      screenCanvas.fillRect(tabX + 6, tabTop + tabHeight - 2, max(8, tabWidth - 12), 2, theme.bright);
      screenCanvas.setTextColor(theme.accent);
    } else {
      screenCanvas.setTextColor(theme.dim);
    }
    screenCanvas.drawString(tabNames[tab], tabX + tabWidth / 2, tabTop + tabHeight / 2 - 1);
  }
}

// Slim rounded scrollbar for any list.
void drawScrollbar(int listTop, int listHeight, int firstVisible, int visibleRows, int totalRows) {
  if (totalRows <= visibleRows || visibleRows <= 0) return;
  int thumbHeight = max(6, listHeight * visibleRows / totalRows);
  int thumbTop = listTop + (listHeight - thumbHeight) * firstVisible / max(1, totalRows - visibleRows);
  screenCanvas.fillRect(SCREEN_WIDTH - 3, listTop, 1, listHeight, theme.dark);
  screenCanvas.fillRoundRect(SCREEN_WIDTH - 4, thumbTop, 3, thumbHeight, 1, theme.dim);
}

// ---------------------------------------------------------------- UI kit: lists
// Call before drawing a list's rows: draws the selection bar, sliding (ease-out, about 120 ms) from where it was
// to the selected row instead of jumping. It snaps when a list first appears or jumps more than 4 rows.
void beginListRows(int listTop, int rowHeight, int selectedRowOnScreen) {
  static float selectionY = -1000;
  static uint32_t lastFrameMs = 0;
  int targetY = listTop + selectedRowOnScreen * rowHeight;
  uint32_t now = millis();
  bool snap = now - lastFrameMs > 250 || fabsf(selectionY - targetY) > rowHeight * 4;
  if (snap) selectionY = targetY;
  else {
    selectionY += (targetY - selectionY) * 0.45f;   // a frame is ~20-25 ms: about 5 frames to arrive
    if (fabsf(targetY - selectionY) < 0.5f) selectionY = targetY;
  }
  lastFrameMs = now;
  screenCanvas.fillRoundRect(2, (int)(selectionY + 0.5f), SCREEN_WIDTH - 8, rowHeight - 1, 3, theme.bright);
  listSelectionDrawnThisFrame = true;
}

void drawListRow(int rowY, int rowHeight, bool isSelected, const String& leftText, const String& rightText, uint16_t leftColor, uint16_t rightColor, int rightWidth) {
  if (isSelected && !listSelectionDrawnThisFrame) screenCanvas.fillRoundRect(2, rowY, SCREEN_WIDTH - 8, rowHeight - 1, 3, theme.bright);
  screenCanvas.setFont(FONT_BODY);
  screenCanvas.setTextDatum(middle_left);
  screenCanvas.setTextColor(isSelected ? theme.selectText : leftColor);
  int leftAreaWidth = SCREEN_WIDTH - 20 - (rightText.length() ? rightWidth : 0);
  if (isSelected) {
    static TextScroll selectedRowScroll;
    drawScrollingText(leftText.c_str(), 7, rowY, leftAreaWidth, rowHeight, selectedRowScroll);
  } else {
    screenCanvas.drawString(fitTextToWidth(leftText, leftAreaWidth), 7, rowY + rowHeight / 2);
  }
  if (rightText.length()) {
    screenCanvas.setTextDatum(middle_right);
    screenCanvas.setTextColor(isSelected ? theme.selectText : rightColor);
    screenCanvas.drawString(fitTextToWidth(rightText, rightWidth), SCREEN_WIDTH - 11, rowY + rowHeight / 2);
  }
}

// Thin hint line at the bottom of the screen: "ENT:PLAY  ,/:STATION ..."
void paintHintBar(const char* hintText);

// When a screen has more keys than one bar holds: two pages that switch every 3 s (never a smaller font).
// Each page has to fit the bar on its own (236 px of DejaVu9).
void paintHintBarPages(const char* firstPage, const char* secondPage) {
  bool showSecond = (millis() / 3000) % 2 == 1;
  paintHintBar(showSecond ? secondPage : firstPage);
  int dotY = SCREEN_HEIGHT - HINT_BAR_HEIGHT / 2;
  // which page: two stacked dots, the one for this page lit
  screenCanvas.fillRect(SCREEN_WIDTH - 4, dotY - 3, 2, 2, showSecond ? theme.dark : theme.normal);
  screenCanvas.fillRect(SCREEN_WIDTH - 4, dotY + 1, 2, 2, showSecond ? theme.normal : theme.dark);
}

// The back key (`) and the arrow pairs (,/ and ;.) are drawn as small glyphs in their key caps, like the arrows printed on
// the Cardputer's keys; a bare backtick read as an empty cap. Returns the glyph's width, or -1 for keys drawn as text.
int hintKeyGlyphWidth(const char* key) {
  if (!strcmp(key, "`")) return 9;
  if (!strcmp(key, ",/")) return 10;
  if (!strcmp(key, ";.")) return 5;
  return -1;
}

void drawHintKeyGlyph(const char* key, int left, int centerY, uint16_t color) {
  if (!strcmp(key, "`")) {            // U-turn "go back" arrow, head at the top pointing left (Enter's key cap shows a
                                      // return arrow with its head at the bottom, so this must not look like that)
    screenCanvas.fillTriangle(left, centerY - 1, left + 3, centerY - 4 + 1, left + 3, centerY + 1, color);
    screenCanvas.drawFastHLine(left + 3, centerY - 1, 4, color);
    screenCanvas.drawPixel(left + 7, centerY, color);
    screenCanvas.drawFastVLine(left + 8, centerY + 1, 2, color);
    screenCanvas.drawPixel(left + 7, centerY + 3, color);
    screenCanvas.drawFastHLine(left + 2, centerY + 4, 5, color);
  } else if (!strcmp(key, ",/")) {    // left and right
    screenCanvas.fillTriangle(left, centerY, left + 3, centerY - 3, left + 3, centerY + 3, color);
    screenCanvas.fillTriangle(left + 9, centerY, left + 6, centerY - 3, left + 6, centerY + 3, color);
  } else if (!strcmp(key, ";.")) {    // up over down, inside the cap's 8 inner rows
    screenCanvas.fillTriangle(left + 2, centerY - 3, left, centerY - 1, left + 4, centerY - 1, color);
    screenCanvas.fillTriangle(left + 2, centerY + 3, left, centerY + 1, left + 4, centerY + 1, color);
  }
}

// Where a key's name ends and its word begins. "[ ]" is one key cap with a space in it.
char* endOfHintKey(char* part) { return strchr(strncmp(part, "[ ]", 3) ? part : part + 3, ' '); }

int hintKeyWidth(const char* key) {
  int glyphWidth = hintKeyGlyphWidth(key);
  return glyphWidth >= 0 ? glyphWidth : screenCanvas.textWidth(key);
}

// Hints are "KEY word  KEY word" (parts split by 2+ spaces). Each key is drawn as a small filled key cap, then its
// word. If the caps' padding would make it wider than the bar, it's drawn as plain text instead (never off screen).
void paintHintBar(const char* hintText) {
  int barTop = SCREEN_HEIGHT - HINT_BAR_HEIGHT;
  int centerY = barTop + HINT_BAR_HEIGHT / 2;
  screenCanvas.fillRect(0, barTop, SCREEN_WIDTH, HINT_BAR_HEIGHT, theme.background);
  screenCanvas.drawFastHLine(0, barTop - 1, SCREEN_WIDTH, theme.dim);
  screenCanvas.setFont(FONT_SMALL);
  screenCanvas.setTextSize(1);

  // split into up to 8 "key + word" parts, on a stack buffer
  static const int MAX_PARTS = 8, CAP_PADDING = 2, KEY_TO_WORD = 3, PART_GAP = 8;
  char hintCopy[96];
  strncpy(hintCopy, hintText ? hintText : "", sizeof(hintCopy) - 1); hintCopy[sizeof(hintCopy) - 1] = 0;
  const char* keys[MAX_PARTS]; const char* words[MAX_PARTS]; int partCount = 0;
  char* cursor = hintCopy;
  while (*cursor && partCount < MAX_PARTS) {
    while (*cursor == ' ') cursor++;
    if (!*cursor) break;
    char* partStart = cursor;
    char* partEnd = strstr(cursor, "  ");
    if (partEnd) { *partEnd = 0; cursor = partEnd + 2; } else cursor += strlen(cursor);
    char* space = endOfHintKey(partStart);
    if (space) { *space = 0; words[partCount] = space + 1; } else words[partCount] = "";
    keys[partCount++] = partStart;
  }
  int totalWidth = 0;
  for (int part = 0; part < partCount; ++part)
    totalWidth += hintKeyWidth(keys[part]) + 2 * CAP_PADDING + (words[part][0] ? KEY_TO_WORD + screenCanvas.textWidth(words[part]) : 0)
                + (part ? PART_GAP : 0);
  if (partCount == 0 || totalWidth > SCREEN_WIDTH - 4) {   // doesn't fit with caps: plain, like before
    screenCanvas.setTextDatum(middle_center);
    screenCanvas.setTextColor(theme.info);
    screenCanvas.drawString(fitTextToWidth(hintText, SCREEN_WIDTH - 4), SCREEN_WIDTH / 2, centerY);
    return;
  }
  int x = (SCREEN_WIDTH - totalWidth) / 2;
  screenCanvas.setTextDatum(middle_left);
  for (int part = 0; part < partCount; ++part) {
    if (part) x += PART_GAP;
    int capWidth = hintKeyWidth(keys[part]) + 2 * CAP_PADDING;
    // Light text on a dark keycap with an outline (dark text on mid-grey was hard to read)
    screenCanvas.fillRoundRect(x, barTop + 2, capWidth, HINT_BAR_HEIGHT - 3, 2, theme.dark);
    screenCanvas.drawRoundRect(x, barTop + 2, capWidth, HINT_BAR_HEIGHT - 3, 2, theme.dim);
    screenCanvas.setTextColor(theme.normal);
    if (hintKeyGlyphWidth(keys[part]) >= 0) drawHintKeyGlyph(keys[part], x + CAP_PADDING, centerY, theme.normal);
    else screenCanvas.drawString(keys[part], x + CAP_PADDING, centerY);
    x += capWidth;
    if (words[part][0]) {
      x += KEY_TO_WORD;
      screenCanvas.setTextColor(theme.info);
      screenCanvas.drawString(words[part], x, centerY);
      x += screenCanvas.textWidth(words[part]);
    }
  }
}

// ---------------------------------------------------------------- controls sheet, Tutorial Mode, toasts
// Floating controls sheet. Screens still call drawHintBar()/drawHintBarPages() every frame, but
// that only records the screen's controls. Holding Fn alone for 400 ms shows them on a floating card sized to its contents
// (two columns when they fit), the app's own keys first and the global ones under a rule; releasing Fn puts the screen back.
// Tutorial Mode (on unless switched off) shows the same card, titled TUTORIAL MODE, for 3 s the first time each app opens
// after a restart; any key closes it and still does its job. The card saves only the rows it covers (and puts them back),
// so it works on screens that don't redraw by themselves; with too little memory for that, the old bar shows instead.
static char screenHints[2][96] = { "", "" };   // the controls the screen offered in its last frame (page 2 may be empty)
static bool screenHintsRecordedThisFrame = false;
bool tutorialModeEnabled = true;               // Settings > TUTORIAL MODE (saved in the "menu" store)
static uint32_t tutorialShownForApps = 0;      // one bit per AppIndex, this boot only
static bool tutorialPending = false;
static uint32_t tutorialUntilMs = 0;
enum ControlsSheet : uint8_t { SHEET_NONE, SHEET_CONTROLS, SHEET_TUTORIAL, SHEET_BAR };
static ControlsSheet sheetShown = SHEET_NONE;
static uint8_t* sheetSavedRows = nullptr;
static int sheetSavedTop = 0, sheetSavedCount = 0;
static uint32_t fnAloneSinceMs = 0;
static const int CANVAS_ROW_BYTES = SCREEN_WIDTH / 2;   // the 4-bit canvas packs two pixels per byte

void drawHintBar(const char* hintText) {
  snprintf(screenHints[0], sizeof(screenHints[0]), "%s", hintText ? hintText : "");
  screenHints[1][0] = 0;
  screenHintsRecordedThisFrame = true;
}

void drawHintBarPages(const char* firstPage, const char* secondPage) {
  snprintf(screenHints[0], sizeof(screenHints[0]), "%s", firstPage ? firstPage : "");
  snprintf(screenHints[1], sizeof(screenHints[1]), "%s", secondPage ? secondPage : "");
  screenHintsRecordedThisFrame = true;
}

// A short message at the bottom of the screen ("IR sent", "Saved as home"): the screen draws it for as long as it should
// show (about 2 s), on top of whatever is there.
void drawToast(const char* text) {
  if (!text || !text[0]) return;
  screenCanvas.setFont(FONT_SMALL);
  screenCanvas.setTextSize(1);
  String shown = fitTextToWidth(text, SCREEN_WIDTH - 20);
  int width = screenCanvas.textWidth(shown) + 12, height = 13;
  int left = (SCREEN_WIDTH - width) / 2, top = SCREEN_HEIGHT - height - 1;
  screenCanvas.fillRoundRect(left, top, width, height, 4, theme.dark);
  screenCanvas.drawRoundRect(left, top, width, height, 4, theme.accent);
  screenCanvas.setTextDatum(middle_center);
  screenCanvas.setTextColor(theme.normal);
  screenCanvas.drawString(shown, SCREEN_WIDTH / 2, top + height / 2);
}

struct SheetPart { const char* key; const char* word; bool plain; };
struct SheetLayout { int left, top, width, height, columns, rows, columnWidth, partCount; };
static const int SHEET_MAX_PARTS = 16, SHEET_TITLE_HEIGHT = 13, SHEET_ROW_HEIGHT = 12, SHEET_GLOBAL_HEIGHT = 12;
bool (*appHasSettingsHook)(int app) = nullptr;   // DeckOS.ino: does this app answer the \ key?
const char* sheetGlobalText() {
  return appHasSettingsHook && appHasSettingsHook(currentAppIndex) ? "ESC back    \\ settings    hold FN: keys" : "ESC back    hold FN: keys";
}

// Splits both recorded pages into key + word parts (in place, in `buffer`). Keys with lowercase letters ("Hold Q/E tape",
// "Any key: list") are plain lines, not key caps. "DEL back" / "ESC back" are left to the global line.
int collectSheetParts(char (&buffer)[2][96], SheetPart* parts) {
  int count = 0;
  for (int page = 0; page < 2; ++page) {
    memcpy(buffer[page], screenHints[page], sizeof(buffer[page]));
    char* cursor = buffer[page];
    while (*cursor && count < SHEET_MAX_PARTS) {
      while (*cursor == ' ') cursor++;
      if (!*cursor) break;
      char* start = cursor;
      char* end = strstr(cursor, "  ");
      if (end) { *end = 0; cursor = end + 2; } else cursor += strlen(cursor);
      SheetPart part{ start, "", false };
      for (const char* c = start; *c && *c != ' '; ++c) if (*c >= 'a' && *c <= 'z') part.plain = true;
      if (!part.plain) { char* space = endOfHintKey(start); if (space) { *space = 0; part.word = space + 1; } }
      if (!part.plain && (!strcmp(part.key, "DEL") || !strcmp(part.key, "ESC")) && !strcmp(part.word, "back")) continue;
      parts[count++] = part;
    }
  }
  return count;
}

int sheetPartWidth(const SheetPart& part) {
  if (part.plain) return (int)screenCanvas.textWidth(part.key);
  return hintKeyWidth(part.key) + 4 + (part.word[0] ? 3 + (int)screenCanvas.textWidth(part.word) : 0);
}

SheetLayout layoutSheet(const SheetPart* parts, int count) {
  screenCanvas.setFont(FONT_SMALL);
  screenCanvas.setTextSize(1);
  int widest = 0;
  for (int index = 0; index < count; ++index) widest = max(widest, sheetPartWidth(parts[index]));
  SheetLayout layout{};
  layout.partCount = count;
  layout.columnWidth = widest;
  layout.columns = (count > 3 && 2 * widest + 14 + 12 <= SCREEN_WIDTH - 4) ? 2 : 1;
  layout.rows = (count + layout.columns - 1) / layout.columns;
  int maxRows = (SCREEN_HEIGHT - STATUS_BAR_HEIGHT - SHEET_TITLE_HEIGHT - SHEET_GLOBAL_HEIGHT - 8) / SHEET_ROW_HEIGHT;
  if (layout.rows > maxRows) { layout.rows = maxRows; layout.partCount = min(count, maxRows * layout.columns); }
  layout.width = max((int)screenCanvas.textWidth(sheetGlobalText()), layout.columns * layout.columnWidth + (layout.columns - 1) * 14) + 12;
  layout.width = min(layout.width, SCREEN_WIDTH - 4);
  if (layout.columns == 2) layout.columnWidth = (layout.width - 12 - 14) / 2;   // spread over the card's whole width
  layout.height = SHEET_TITLE_HEIGHT + 3 + layout.rows * SHEET_ROW_HEIGHT + 3 + SHEET_GLOBAL_HEIGHT + 2;
  layout.left = (SCREEN_WIDTH - layout.width) / 2;
  int contentTop = STATUS_BAR_HEIGHT + 1;
  layout.top = contentTop + max(0, (SCREEN_HEIGHT - contentTop - layout.height) / 2);
  return layout;
}

// One key cap (dark, outlined, glyph or text) at x, centered on centerY; returns its width.
int drawHintCap(const char* key, int x, int centerY) {
  int capWidth = hintKeyWidth(key) + 4;
  screenCanvas.fillRoundRect(x, centerY - 5, capWidth, 11, 2, theme.background);
  screenCanvas.drawRoundRect(x, centerY - 5, capWidth, 11, 2, theme.dim);
  screenCanvas.setTextColor(theme.normal);
  screenCanvas.setTextDatum(middle_left);
  if (hintKeyGlyphWidth(key) >= 0) drawHintKeyGlyph(key, x + 2, centerY, theme.normal);
  else screenCanvas.drawString(key, x + 2, centerY);
  return capWidth;
}

void drawSheet(ControlsSheet kind, const SheetPart* parts, const SheetLayout& layout) {
  screenCanvas.setFont(FONT_SMALL);
  screenCanvas.setTextSize(1);
  screenCanvas.fillRoundRect(layout.left + 2, layout.top + 2, layout.width, layout.height, 4, SLOT_BLACK);
  screenCanvas.fillRoundRect(layout.left, layout.top, layout.width, layout.height, 4, theme.dark);
  screenCanvas.fillRoundRect(layout.left, layout.top, layout.width, SHEET_TITLE_HEIGHT + 4, 4, kind == SHEET_TUTORIAL ? theme.accent : theme.bright);
  screenCanvas.fillRect(layout.left + 1, layout.top + SHEET_TITLE_HEIGHT, layout.width - 2, 4, theme.dark);
  screenCanvas.drawRoundRect(layout.left, layout.top, layout.width, layout.height, 4, kind == SHEET_TUTORIAL ? theme.accent : theme.bright);
  screenCanvas.setTextDatum(middle_center);
  screenCanvas.setTextColor(theme.selectText);
  screenCanvas.drawString(kind == SHEET_TUTORIAL ? "TUTORIAL MODE" : "CONTROLS", SCREEN_WIDTH / 2, layout.top + SHEET_TITLE_HEIGHT / 2 + 1);
  int rowsTop = layout.top + SHEET_TITLE_HEIGHT + 3;
  for (int index = 0; index < layout.partCount; ++index) {
    int column = index / layout.rows, row = index % layout.rows;   // fill down the first column, then the second
    int x = layout.left + 6 + column * (layout.columnWidth + 14), centerY = rowsTop + row * SHEET_ROW_HEIGHT + SHEET_ROW_HEIGHT / 2;
    const SheetPart& part = parts[index];
    screenCanvas.setTextDatum(middle_left);
    if (part.plain) { screenCanvas.setTextColor(theme.info); screenCanvas.drawString(part.key, x, centerY); continue; }
    x += drawHintCap(part.key, x, centerY);
    if (part.word[0]) { screenCanvas.setTextColor(theme.info); screenCanvas.drawString(part.word, x + 3, centerY); }
  }
  int ruleY = rowsTop + layout.rows * SHEET_ROW_HEIGHT + 1;
  screenCanvas.drawFastHLine(layout.left + 4, ruleY, layout.width - 8, theme.dim);
  screenCanvas.setTextDatum(middle_center);
  screenCanvas.setTextColor(theme.normal);
  screenCanvas.drawString(sheetGlobalText(), SCREEN_WIDTH / 2, ruleY + 2 + SHEET_GLOBAL_HEIGHT / 2);
}

void releaseSheetRows() { free(sheetSavedRows); sheetSavedRows = nullptr; sheetSavedCount = 0; }

// Copies rows [top, top + count) of the canvas so they can be put back; never below the https heap floor.
bool captureSheetRows(int top, int count) {
  top = max(0, top); count = min(count, SCREEN_HEIGHT - top);
  size_t bytes = (size_t)count * CANVAS_ROW_BYTES;
  uint8_t* canvasBytes = (uint8_t*)screenCanvas.getBuffer();
  if (!canvasBytes || count <= 0) return false;
  if (!sheetSavedRows || sheetSavedCount < count) {
    releaseSheetRows();
    if (heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) < bytes + 26 * 1024) return false;
    sheetSavedRows = (uint8_t*)malloc(bytes);
    if (!sheetSavedRows) return false;
  }
  memcpy(sheetSavedRows, canvasBytes + top * CANVAS_ROW_BYTES, bytes);
  sheetSavedTop = top; sheetSavedCount = count;
  return true;
}

void restoreSheetRows() {
  uint8_t* canvasBytes = (uint8_t*)screenCanvas.getBuffer();
  if (sheetSavedRows && canvasBytes) memcpy(canvasBytes + sheetSavedTop * CANVAS_ROW_BYTES, sheetSavedRows, (size_t)sheetSavedCount * CANVAS_ROW_BYTES);
}

// True while the screen draws itself anew many times a second (the tutorial, a playing station). Its next frame wipes a card
// away by itself, so the card can show even when there's no memory to save what is under it.
static uint32_t lastFrameDrawnMs = 0;
static uint8_t steadyFrames = 0;
bool screenKeepsRedrawing() { return steadyFrames >= 5 && millis() - lastFrameDrawnMs < 200; }

// Draws `kind` over the canvas as it is now (saving what it covers first). False when there was no room to save.
bool paintSheetOverCanvas(ControlsSheet kind) {
  if (kind == SHEET_BAR) {
    int barTop = SCREEN_HEIGHT - HINT_BAR_HEIGHT - 1;
    if (!captureSheetRows(barTop, HINT_BAR_HEIGHT + 1)) return false;
    if (screenHints[1][0]) paintHintBarPages(screenHints[0], screenHints[1]); else paintHintBar(screenHints[0]);
    return true;
  }
  char buffer[2][96];
  SheetPart parts[SHEET_MAX_PARTS];
  int count = collectSheetParts(buffer, parts);
  SheetLayout layout = layoutSheet(parts, count);
  if (!captureSheetRows(layout.top, layout.height) && !screenKeepsRedrawing()) return false;
  drawSheet(kind, parts, layout);
  return true;
}

void pushCanvasNow() { applyScanlines(); sendCanvasNow(); }

void showSheet(ControlsSheet kind) {
  if (displayTimedOut || !screenHints[0][0]) return;
  if (!paintSheetOverCanvas(kind)) {
    if (kind != SHEET_CONTROLS || !paintSheetOverCanvas(SHEET_BAR)) return;
    kind = SHEET_BAR;
  }
  sheetShown = kind;
  pushCanvasNow();
}

void hideSheet() {
  if (sheetShown == SHEET_NONE) return;
  restoreSheetRows();
  releaseSheetRows();
  sheetShown = SHEET_NONE;
  pushCanvasNow();
}

// An app opened (or closed): an old card belongs to the old screen, so it goes without putting rows back.
int tutorialAppIndex = -1;   // DeckOS.ino sets this to APP_TUTORIAL so the auto-popup skips the interactive tutorial
void noteAppOpened(int app) {
  releaseSheetRows();
  sheetShown = SHEET_NONE;
  tutorialPending = false;
  if (app < 0 || app > 30 || !tutorialModeEnabled || app == tutorialAppIndex) return;
  uint32_t bit = 1u << app;
  if (tutorialShownForApps & bit) return;
  tutorialShownForApps |= bit;
  tutorialPending = true;
}

// Called by presentFrame() once the app has drawn a new frame.
bool keysAlwaysShown = false;   // first-boot setup: nobody knows about holding Fn yet, so the keys stay at the bottom of the screen
void finishControlsForFrame() {
  const uint32_t frameMs = millis();
  steadyFrames = frameMs - lastFrameDrawnMs < 200 ? (uint8_t)min(steadyFrames + 1, 100) : 0;
  lastFrameDrawnMs = frameMs;
  if (!screenHintsRecordedThisFrame) screenHints[0][0] = screenHints[1][0] = 0;
  screenHintsRecordedThisFrame = false;
  if (keysAlwaysShown && sheetShown == SHEET_NONE && screenHints[0][0]) {
    if (screenHints[1][0]) paintHintBarPages(screenHints[0], screenHints[1]); else paintHintBar(screenHints[0]);
    return;
  }
  if (tutorialPending && screenHints[0][0]) {
    tutorialPending = false;
    tutorialUntilMs = millis() + 3000;
    if (paintSheetOverCanvas(SHEET_TUTORIAL)) sheetShown = SHEET_TUTORIAL;
    return;
  }
  if (sheetShown != SHEET_NONE && !paintSheetOverCanvas(sheetShown)) { releaseSheetRows(); sheetShown = SHEET_NONE; }
}

// Called from every key poll: Fn held alone shows the controls, letting go hides them; the tutorial card times out.
bool sheetPinnedForTest = false;   // deckos:sheet controls: the PC can't hold Fn, so the card stays until deckos:sheet off
void serviceControlsSheet() {
  uint32_t now = millis();
  if (sheetShown == SHEET_TUTORIAL && (int32_t)(now - tutorialUntilMs) >= 0) hideSheet();
  bool fnAlone = false;
  if (M5Cardputer.Keyboard.isPressed()) {
    Keyboard_Class::KeysState state = M5Cardputer.Keyboard.keysState();
    fnAlone = state.fn && state.word.empty() && !state.enter && !state.del && !state.tab && !state.ctrl && !state.opt && !state.alt;
  }
  if (fnAlone && !swallowHeldKey && !displayTimedOut) {
    if (!fnAloneSinceMs) fnAloneSinceMs = now ? now : 1;
    if ((sheetShown == SHEET_NONE || sheetShown == SHEET_TUTORIAL) && now - fnAloneSinceMs >= 400) {
      if (sheetShown == SHEET_TUTORIAL) hideSheet();
      showSheet(SHEET_CONTROLS);
    }
  } else {
    fnAloneSinceMs = 0;
    if ((sheetShown == SHEET_CONTROLS || sheetShown == SHEET_BAR) && !sheetPinnedForTest) hideSheet();
  }
}

bool keyDismissesTutorial(const KeyPress& key) {
  if (!key.any || sheetShown != SHEET_TUTORIAL) return false;
  hideSheet();
  return true;
}

// Faint grid behind content, the "terminal" look.
void drawBackgroundGrid(int top, int bottom) {
  for (int x = 0; x < SCREEN_WIDTH; x += 20) screenCanvas.drawFastVLine(x, top, bottom - top, theme.dark);
  for (int y = top; y < bottom; y += 20) screenCanvas.drawFastHLine(0, y, SCREEN_WIDTH, theme.dark);
}

void clearScreen() { screenCanvas.fillScreen(theme.background); }


// Full-screen message box. Returns after drawing; caller presents the frame.
// Every warning panel (CAN'T OPEN, NO WI-FI, CARD FULL...) also goes into the
// log, once: panels are redrawn every frame, so a repeat is only logged again
// after 30 s.
void logWarningPanel(const char* title, const String& lineOne, const String& lineTwo) {
  static uint32_t lastPanelHash = 0, lastPanelLoggedMs = 0;
  uint32_t panelHash = 2166136261UL;
  auto mix = [&](const char* text) { for (; *text; ++text) { panelHash ^= (uint8_t)*text; panelHash *= 16777619UL; } };
  mix(currentScreenTitle); mix(title); mix(lineOne.c_str()); mix(lineTwo.c_str());
  if (panelHash == lastPanelHash && millis() - lastPanelLoggedMs < 30000) return;
  lastPanelHash = panelHash; lastPanelLoggedMs = millis();
  logf(LEVEL_WARN, currentScreenTitle[0] ? currentScreenTitle : "SCREEN", "%s: %s%s%s", title, lineOne.c_str(), lineTwo.length() ? " / " : "", lineTwo.c_str());
}

static const int MESSAGE_PANEL_TOP = 36;   // below the tabs and header rows of the apps
void drawMessagePanel(const char* title, const String& lineOne, const String& lineTwo, bool isWarning, bool logIt = true) {
  if (isWarning && logIt) logWarningPanel(title, lineOne, lineTwo);
  // Both texts word-wrap: the first in the normal color, the second in the info color. The second always gets its place (it
  // says which keys answer a question), and the first up to 3 lines; only text that's longer still ends in "...".
  static const int CORNER = 5, TITLE_BAND = 20, LINE_SPACING = 13, MAX_BODY_LINES = 4;
  int panelX = 16, panelWidth = SCREEN_WIDTH - 32, textRoom = panelWidth - 12;
  String bodyLines[MAX_BODY_LINES]; uint16_t bodyColors[MAX_BODY_LINES]; int bodyLineCount = 0;
  screenCanvas.setFont(FONT_BODY);
  screenCanvas.setTextSize(1);
  auto addWrapped = [&](const String& text, uint16_t color, int lineLimit) {
    int start = 0, length = text.length();
    while (start < length && bodyLineCount < lineLimit) {
      while (start < length && text[start] == ' ') start++;
      if (start >= length) break;
      int end = length, lastBreak = -1;
      for (int index = start + 1; index <= length; ++index) {   // longest run of whole words that fits
        if (index < length && text[index] != ' ') continue;
        if (screenCanvas.textWidth(text.substring(start, index)) > textRoom) break;
        lastBreak = index;
      }
      end = lastBreak > start ? lastBreak : length;              // one word wider than the panel: let fitTextToWidth cut it
      bool lastLineAndMoreLeft = bodyLineCount == lineLimit - 1 && end < length;
      bodyLines[bodyLineCount] = fitTextToWidth(lastLineAndMoreLeft ? text.substring(start) : text.substring(start, end), textRoom);
      bodyColors[bodyLineCount++] = color;
      start = end;
    }
  };
  addWrapped(lineOne, theme.normal, 3);
  addWrapped(lineTwo, theme.info, bodyLineCount < 3 ? 3 : MAX_BODY_LINES);

  // A card: soft shadow, dark rounded body, a title band in the frame color (sky blue, red for warnings) with dark text.
  // A fourth line makes it a little taller.
  int extraHeight = max(0, bodyLineCount - 3) * LINE_SPACING;
  int panelY = MESSAGE_PANEL_TOP - extraHeight / 2, panelHeight = 72 + extraHeight;
  uint16_t frameColor = isWarning ? theme.alert : theme.bright;
  screenCanvas.fillRoundRect(panelX + 2, panelY + 3, panelWidth, panelHeight, CORNER, theme.selectText);
  screenCanvas.fillRoundRect(panelX, panelY, panelWidth, panelHeight, CORNER, theme.dark);
  screenCanvas.fillRoundRect(panelX, panelY, panelWidth, TITLE_BAND + CORNER, CORNER, frameColor);
  screenCanvas.fillRect(panelX + 1, panelY + TITLE_BAND, panelWidth - 2, CORNER, theme.dark);
  screenCanvas.drawRoundRect(panelX, panelY, panelWidth, panelHeight, CORNER, frameColor);
  screenCanvas.setFont(&fonts::FreeSansBold9pt7b);
  if (screenCanvas.textWidth(title) > textRoom) screenCanvas.setFont(FONT_BODY);   // long titles: narrower font, never cut
  screenCanvas.setTextDatum(middle_center);
  screenCanvas.setTextColor(theme.selectText);
  screenCanvas.drawString(fitTextToWidth(title, textRoom), SCREEN_WIDTH / 2, panelY + TITLE_BAND / 2 + 1);
  screenCanvas.setFont(FONT_BODY);
  screenCanvas.setTextDatum(top_center);
  const int bodyTop = panelY + TITLE_BAND + 4, bodyHeight = panelHeight - TITLE_BAND - 4 - 4;
  int firstLineY = bodyTop + (bodyHeight - bodyLineCount * LINE_SPACING) / 2;
  for (int line = 0; line < bodyLineCount; ++line) {
    screenCanvas.setTextColor(bodyColors[line]);
    screenCanvas.drawString(bodyLines[line], SCREEN_WIDTH / 2, firstLineY + line * LINE_SPACING);
  }
}

// ---------------------------------------------------------------- the states every network screen shares 
// When saved data was last fetched, as the clock shows time: "10:42p" or "22:42". Empty when unknown.
String clockTextFromEpoch(uint32_t epoch) {
  if (!epoch) return "";
  time_t moment = epoch; struct tm local;
  if (!localtime_r(&moment, &local)) return "";
  char text[10];
  if (use24HourClock) snprintf(text, sizeof(text), "%d:%02d", local.tm_hour, local.tm_min);
  else snprintf(text, sizeof(text), "%d:%02d%c", displayHour(local.tm_hour), local.tm_min, local.tm_hour < 12 ? 'a' : 'p');
  return text;
}
uint32_t epochNowIfKnown() { time_t now = time(nullptr); return now > 1700000000 ? (uint32_t)now : 0; }

// A small turning arc: something is loading in the background and the screen still works.
void drawRefreshSpinner(int centerX, int centerY) {
  int startAngle = (millis() / 3) % 360;
  screenCanvas.fillArc(centerX, centerY, 3, 5, startAngle, startAngle + 270, theme.accent);
}

// The line in a screen's corner that says how fresh the data is: a spinner while it loads, "10:42p" when it was
// updated, "offline 10:42p" in red when the last try failed and older data is on screen. Right-aligned at rightX.
void drawFreshness(int rightX, int topY, bool loading, bool lastTryFailed, uint32_t updatedEpoch, bool twoLines = false) {
  screenCanvas.setFont(FONT_SMALL); screenCanvas.setTextDatum(top_right);
  String when = clockTextFromEpoch(updatedEpoch);
  bool online = WiFi.status() == WL_CONNECTED;
  if (loading) { drawRefreshSpinner(rightX - 5, topY + (twoLines && lastTryFailed ? 24 : 5)); if (!twoLines || !lastTryFailed) rightX -= 13; }
  screenCanvas.setTextColor(lastTryFailed ? theme.alert : theme.dim);
  if (!lastTryFailed) screenCanvas.drawString(when, rightX, topY);
  else if (!when.length()) screenCanvas.drawString(online ? "no answer" : "offline", rightX, topY);
  else if (twoLines) { screenCanvas.drawString(online ? "saved" : "offline", rightX, topY); screenCanvas.drawString(when, rightX, topY + 10); }
  else screenCanvas.drawString((online ? "saved " : "offline ") + when, rightX, topY);
}

// One look for a screen with nothing to show yet: the same titles and keys in every app.
enum ScreenState : uint8_t { SCREEN_LOADING, SCREEN_EMPTY, SCREEN_FAILED, SCREEN_OFFLINE };
void drawScreenState(ScreenState state, const String& detail) {
  switch (state) {
    case SCREEN_LOADING:
      drawMessagePanel("LOADING", detail, "", false);
      drawRefreshSpinner(SCREEN_WIDTH / 2, MESSAGE_PANEL_TOP + 72 - 12);
      break;
    case SCREEN_EMPTY:   drawMessagePanel("NOTHING HERE YET", detail, "R refresh", false); break;
    case SCREEN_FAILED:  drawMessagePanel("COULDN'T LOAD", detail, "R try again", true); break;
    case SCREEN_OFFLINE: drawMessagePanel("OFFLINE", detail.length() ? detail : String("No Wi-Fi right now"), "R try again", true); break;
  }
}

// Blocking yes/no question. Y or Enter = yes, N / ` / Backspace = no. Red when yes throws something away, blue otherwise.
bool askYesNo(const char* title, const String& question, bool yesLosesSomething = true) {
  for (;;) {
    M5Cardputer.update();
    clearScreen();
    drawStatusBar(title);
    drawMessagePanel(title, question, "OK/Y = YES     N/DEL = NO", yesLosesSomething, false);   // not logged: questions name your notes, Wi-Fi...
    presentFrame();
    KeyPress press = readNavigationKey();
    if (press.any) {
      if (press.enter || press.typedCharacter == 'y' || press.typedCharacter == 'Y') return true;
      if (press.back || press.typedCharacter == 'n' || press.typedCharacter == 'N') return false;
    }
    delay(15);
  }
}

// Shows "no SD card" and lets the user retry. Returns true once a card mounts,
// false if they back out.
bool requireSdCard(const char* appTitle) {
  if (sdCardStillPresent()) return true;
  for (;;) {
    M5Cardputer.update();
    clearScreen();
    drawStatusBar(appTitle);
    drawMessagePanel("NO SD CARD", lastSdError.length() ? lastSdError : String("Insert a microSD card"), "R = RETRY     DEL = BACK", true);
    presentFrame();
    KeyPress press = readNavigationKey();
    if (press.any) {
      if (press.typedCharacter == 'r' || press.typedCharacter == 'R' || press.enter) {
        clearScreen(); drawStatusBar(appTitle); drawMessagePanel("SD CARD", "Checking card...", "", false); presentFrame();
        if (mountSdCard()) return true;
      }
      if (press.back) return false;
    }
    delay(20);
  }
}

// Single-line text prompt (file names, Wi-Fi password). Returns false if cancelled.
bool promptForText(const char* title, const char* label, String& text, size_t maxLength, bool hideCharacters) {
  uint32_t blinkStartMs = millis();
  for (;;) {
    M5Cardputer.update();
    KeyPress press = readTypingKey();
    if (press.any) {
      if (press.enter) return true;
      if (press.escape) return false;
      if (press.backspace) { if (text.length()) text.remove(text.length() - 1); }
      else if (press.typedCharacter && text.length() < maxLength) text += press.typedCharacter;
      blinkStartMs = millis();
    }
    clearScreen();
    drawStatusBar(title);
    screenCanvas.fillRoundRect(8, 24, SCREEN_WIDTH - 16, 62, 5, theme.dark);
    screenCanvas.drawRoundRect(8, 24, SCREEN_WIDTH - 16, 62, 5, theme.dim);
    screenCanvas.setFont(FONT_BODY);
    screenCanvas.setTextDatum(top_left);
    screenCanvas.setTextColor(theme.info);
    screenCanvas.drawString(fitTextToWidth(label, SCREEN_WIDTH - 32), 16, 32);
    screenCanvas.fillRoundRect(15, 50, SCREEN_WIDTH - 30, 24, 3, theme.background);
    screenCanvas.drawRoundRect(15, 50, SCREEN_WIDTH - 30, 24, 3, theme.bright);
    String shown = text;
    if (hideCharacters) { shown = ""; for (size_t i = 0; i < text.length(); ++i) shown += '*'; }
    bool cursorVisible = ((millis() - blinkStartMs) / 450) % 2 == 0;
    screenCanvas.setFont(&fonts::FreeMono9pt7b);
    screenCanvas.setTextColor(theme.normal);
    String visible = shown;
    while (visible.length() && screenCanvas.textWidth(visible) > SCREEN_WIDTH - 44) visible.remove(0, 1);
    screenCanvas.setTextDatum(middle_left);
    screenCanvas.drawString(visible, 20, 62);
    if (cursorVisible) screenCanvas.fillRect(21 + screenCanvas.textWidth(visible), 55, 2, 14, theme.accent);
    screenCanvas.setFont(FONT_SMALL);
    screenCanvas.setTextDatum(middle_center);
    screenCanvas.setTextColor(theme.dim);
    screenCanvas.drawString("OK: done      ESC: cancel", SCREEN_WIDTH / 2, 98);
    drawHintBar("OK done  ESC cancel  DEL erase");
    presentFrame();
    delay(15);
  }
}
