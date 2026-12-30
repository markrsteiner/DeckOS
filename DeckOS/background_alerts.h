// Full-screen alerts own the display and keys until dismissed.
#pragma once
#include "core.h"
#include "audio_output.h"
#include "chime.h"

void (*wakeForBackgroundAlert)() = nullptr;
std::atomic<bool> backgroundAlertShowing{false};
uint8_t alarmSnoozeMinutes = 5;
uint8_t alarmTone = 0;
constexpr uint16_t alarmFrequencies[] = { 2637, 1760, 1109 };

bool showPendingBackgroundAlert() {
  if (!pendingBackgroundAlerts || backgroundAlertDeferred) return false;
  backgroundAlertShowing.store(true);

  int alertIndex = pendingBackgroundAlerts & BACKGROUND_ALARM ? 1 : pendingBackgroundAlerts & BACKGROUND_TIMER ? 0 : pendingBackgroundAlerts & BACKGROUND_CALENDAR ? 3 : 2;
  uint8_t alert = 1 << alertIndex;
  pendingBackgroundAlerts &= ~alert;
  const char* titles[] = { "TIMER", "ALARM", "POMODORO", "CALENDAR" };
  const char* title = titles[alertIndex];
  uint8_t snoozeMinutes = alert == BACKGROUND_ALARM ? alarmSnoozeMinutes : 5;
  const char* message = alert == BACKGROUND_TIMER ? "Time's up" : alert == BACKGROUND_ALARM ? "Alarm ringing" : alert == BACKGROUND_CALENDAR ? calendarAlertText :
                        pomodoroTimer.phase() == POMODORO_WORK ? "Work session started" : "Time for a break";
  logf(LEVEL_INFO, title, "%s", alert == BACKGROUND_CALENDAR ? "event reminder" : message);

  resetDisplayIdle();
  if (wakeForBackgroundAlert) wakeForBackgroundAlert();
  M5Cardputer.Display.setBrightness(max((int)screenBrightness, 120));
  clearScreen();
  drawStatusBar(title);
  char hint[40];
  snprintf(hint, sizeof(hint), "OK: stop    S: snooze %u min", snoozeMinutes);
  drawMessagePanel(title, message, hint, false);   // on the screen itself: nobody half asleep holds FN to look it up
  snprintf(hint, sizeof(hint), "OK stop  S snooze %u min", snoozeMinutes);
  drawHintBar(hint);
  applyScanlines();
  sendCanvasNow();

  bool decoderOwnsSpeaker = audioEngineRunning();
  if (decoderOwnsSpeaker) holdAudioForAlert.store(true);

  // Let the two queued capture blocks finish so the recorder can continue
  // writing complete blocks after it gets the microphone back.
  bool micPaused = false;
  if (M5Cardputer.Mic.isRunning()) {
    uint32_t waitStartedMs = millis();
    while (M5Cardputer.Mic.isRecording() && millis() - waitStartedMs < 300) delay(5);
    if (!M5Cardputer.Mic.isRecording()) {
      M5Cardputer.Mic.end();
      micPaused = true;
    }
  }

  bool speakerWasRunning = M5Cardputer.Speaker.isRunning();
  uint8_t previousVolume = M5Cardputer.Speaker.getVolume();
  bool speakerAttempted = false, canPlayTone = false;
  // A pomodoro dings once, shows its message a moment and dismisses itself ; alarms and timers ring until stopped.
  const bool oneShot = alert == BACKGROUND_POMODORO || alert == BACKGROUND_CALENDAR;
  const uint32_t oneShotLongestMs = alert == BACKGROUND_CALENDAR ? 15000 : 7000;   // a calendar reminder stays up longer
  bool toneStarted = false;
  uint32_t startMs = millis(), lastToneMs = startMs - 1000;
  bool waitForRelease = M5Cardputer.Keyboard.isPressed();
  while (millis() - startMs < 90000) {
    serviceBackgroundTasks();
    serviceLog();
    M5Cardputer.update();
    uint32_t now = millis();
    if (!speakerAttempted && !M5Cardputer.Mic.isRunning() && (!decoderOwnsSpeaker || audioQuietForAlert.load())) {
      speakerAttempted = true;
      // the engine closed its I2S channel for the alert (audioQuietForAlert), so M5's Speaker uses I2S1 as usual
      canPlayTone = speakerWasRunning || M5Cardputer.Speaker.begin();
      if (canPlayTone) M5Cardputer.Speaker.setVolume(alert == BACKGROUND_ALARM ? alarmVolume : timerVolume);
      else logf(LEVEL_WARN, title, "speaker didn't start for alert");
    }
    if (canPlayTone) chimeService();   // keeps the sound's next 75 ms ready
    if (oneShot && ((toneStarted && !chimeIsActive() && now - startMs >= (alert == BACKGROUND_CALENDAR ? 15000UL : 2500UL)) || now - startMs >= oneShotLongestMs)) {
      logf(LEVEL_INFO, title, "done (one ding)");
      break;
    }
    if (canPlayTone && now - lastToneMs >= 1000 && !chimeIsActive() && !(oneShot && toneStarted)) {
      toneStarted = true;
      // the alarm's three tones are three chime motifs; timers and pomodoros get the falling three-bell chime
      static const ChimeSound alarmSounds[] = { CHIME_ALARM_BRIGHT, CHIME_ALARM_CLASSIC, CHIME_ALARM_GENTLE };   // Marimba, Classic, Gentle
      playChime(alert == BACKGROUND_ALARM ? alarmSounds[alarmTone % 3] : alert == BACKGROUND_CALENDAR ? CHIME_PAGER : CHIME_TIMER, false);
      lastToneMs = now;
    }
    if (waitForRelease) {
      waitForRelease = M5Cardputer.Keyboard.isPressed();
    } else {
      KeyPress pressed = readKeyboardKey();
      bool snooze = pressed.typedCharacter == 's' || pressed.typedCharacter == 'S';
      if (snooze || pressed.enter || pressed.backspace || pressed.escape || pressed.typedCharacter == '`') {
        if (snooze) {
          backgroundSnoozeDeadlines[alertIndex] = now + snoozeMinutes * 60 * 1000UL;
          snoozedBackgroundAlerts |= alert;
        }
        swallowHeldKey = true;
        if (snooze) logf(LEVEL_INFO, title, "snoozed for %u min", snoozeMinutes);
        else logf(LEVEL_INFO, title, "stopped");
        break;
      }
    }
    delay(20);
  }
  if (canPlayTone) {
    M5Cardputer.Speaker.stop();
    chimeRelease();
    M5Cardputer.Speaker.setVolume(previousVolume);
    if (!speakerWasRunning) M5Cardputer.Speaker.end();
  }
  if (decoderOwnsSpeaker) holdAudioForAlert.store(false);
  if (micPaused) switchToMicrophone();
  M5Cardputer.Display.setBrightness(screenBrightness);
  backgroundAlertClosedAtMs = millis();
  resetDisplayIdle();
  backgroundAlertShowing.store(false);
  return true;
}
