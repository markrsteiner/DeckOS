// =====================================================================
//  Deep sleep for the whole unit : hold G0 for 2 seconds (a lock and a circle show the progress) and it sleeps; it also sleeps by itself after the
//  AUTO SLEEP time (20 minutes by default) with nobody touching the keys and nothing running. Measured: asleep it draws
//  about 0.02 W (the screen off but awake: about 0.18 W), so a sleeping unit lasts weeks instead of a day or two.
//
//  Asleep, the unit wakes for: the G0 button, or by itself a little before the next alarm, countdown timer, Pomodoro phase
//  end or snoozed alert (sleep_plan.h works out when). A wake is a full restart: the clock and running timers carry on
//  (deckos_network.h), the unit comes back at the main menu, and Wi-Fi rejoins. The choice of how the sleep itself works is
//  in goToBedsideSleep() (app_alarm.h), shared with the Alarm app's "sleep till alarm".
//
//  Not asleep-able: pager mode and keyboard mode (they run their own loop; deepSleepArmed stays false there).
//  Not covered while asleep: calendar reminders and the pager (both need the radio); they resume on the next wake.
// =====================================================================
#pragma once
#include "sleep_plan.h"

static bool deepSleepArmed = false;                // set at the end of setup(): never during boot, never in pager or keyboard mode
static bool sleepButtonMustBeReleased = false;     // G0 was already down when the unit woke: the finger that woke it isn't a sleep request
static uint32_t sleepButtonDownSinceMs = 0;

bool sleepButtonIsDown() { return digitalRead(0) == LOW; }   // G0 is wired to GPIO 0 and reads low while pressed

// Why going to sleep right now would be a mistake, or nullptr if it's fine. Applies to the G0 hold and the idle sleep alike.
const char* sleepBlockedReason() {
  if (backgroundAlertShowing.load() || pendingBackgroundAlerts) return "an alert is ringing";
  struct tm localTime;
  if (alarmSetting.enabled && readLocalTime(localTime) && minutesUntilAlarm(alarmSetting, localTime.tm_wday, localTime.tm_hour, localTime.tm_min) == 0)
    return "it is the alarm's minute";
  return nullptr;
}

// Extra reasons that only stop the idle sleep: somebody (or something) is using the unit without touching the keys.
const char* autoSleepBlockedReason() {
  if (audioEngineRunning() || backgroundRadioLabel[0]) return "audio is playing";
  if (metronomeRunning.load()) return "the metronome is running";
  if (sleepSoundsPlaying.load()) return "sleep sounds are playing";
  if (longTasksRunning > 0) return "a download or file sharing is running";
  return nullptr;
}

// Everything that needs the unit awake at a set time, as one schedule. secondsUntilWake() = 0 means nothing does.
WakeSchedule buildWakeSchedule() {
  WakeSchedule schedule;
  uint32_t now = millis();
  if (countdownRunning) schedule.add(max<int32_t>(0, (int32_t)(countdownEndsAtMs - now)) / 1000, false);
  if (pomodoroTimer.phase() != POMODORO_IDLE && !pomodoroTimer.isPaused()) schedule.add(pomodoroTimer.remainingMs(now) / 1000, false);
  for (int index = 0; index < 4; ++index)
    if (snoozedBackgroundAlerts & (1 << index)) schedule.add(max<int32_t>(0, (int32_t)(backgroundSnoozeDeadlines[index] - now)) / 1000, false);
  struct tm localTime;
  if (alarmSetting.enabled && readLocalTime(localTime)) {
    int minutesAway = minutesUntilAlarm(alarmSetting, localTime.tm_wday, localTime.tm_hour, localTime.tm_min);
    if (minutesAway > 0) schedule.add((uint32_t)minutesAway * 60 - localTime.tm_sec, true);   // 0 is "this minute": sleepBlockedReason() stops that
  }
  return schedule;
}

// "Wakes itself in 1 h 20 min" or "Press G0 to wake": what the unit will do while asleep.
String sleepWakeText() {
  uint32_t wakeSeconds = buildWakeSchedule().secondsUntilWake();
  char sleepLength[24];
  describeSleepLength(wakeSeconds, sleepLength, sizeof(sleepLength));
  return wakeSeconds ? String("Wakes itself in ") + sleepLength : String("Press G0 to wake");
}

// Save any unsaved work and go to sleep. Doesn't return. showMessage: a "SLEEPING" panel for half a second first (the G0 hold
// shows its own closed lock instead, and the idle sleep has nothing to show when the screen is already off).
void startDeepSleep(const char* because, bool showMessage) {
  uint32_t wakeSeconds = buildWakeSchedule().secondsUntilWake();
  logf(LEVEL_INFO, "SLEEP", "deep sleep (%s); %s", because, wakeSeconds ? "wakes itself for a timer or alarm" : "only G0 wakes it");
  if (saveWorkBeforeSleep) saveWorkBeforeSleep();
  if (showMessage && !displayTimedOut) {
    clearScreen();
    drawStatusBar("SLEEP");
    drawMessagePanel("SLEEPING", "Press G0 to wake any time", sleepWakeText(), false);
    presentFrame();
    delay(500);
  }
  goToBedsideSleep(wakeSeconds);
}

// The hold-to-sleep picture : a padlock in the middle of a
// ring. As G0 is held a thick arc sweeps clockwise round the ring from the top (ease-in-out, sleep_plan.h); the shackle
// stands open, lifted and swung to the side, then drops shut over the last stretch. When it's done the ring closes in the
// "good" color and two small z's drift up. Drawn over whatever screen the app had.
static void drawSleepPadlock(int centerX, int centerY, int liftPixels, uint16_t metalColor, uint16_t holeColor) {
  const int bodyWidth = 26, bodyHeight = 19, shackleOuter = 9, shackleThickness = 3;
  int bodyTop = centerY - 2;
  // shackle: a half ring on two legs; when open it lifts and its left leg leaves the body
  int shackleCenterY = bodyTop - 5 - liftPixels;
  screenCanvas.fillArc(centerX, shackleCenterY, shackleOuter - shackleThickness, shackleOuter, 180, 360, metalColor);
  int legBottom = bodyTop + 2;
  screenCanvas.fillRect(centerX + shackleOuter - shackleThickness, shackleCenterY, shackleThickness, legBottom - shackleCenterY, metalColor);
  int leftLegBottom = liftPixels > 2 ? shackleCenterY + 3 : legBottom;   // open: the short leg hangs free above the body
  screenCanvas.fillRect(centerX - shackleOuter, shackleCenterY, shackleThickness, leftLegBottom - shackleCenterY, metalColor);
  // body with a lighter top edge, and a keyhole
  screenCanvas.fillRoundRect(centerX - bodyWidth / 2, bodyTop, bodyWidth, bodyHeight, 4, metalColor);
  screenCanvas.drawFastHLine(centerX - bodyWidth / 2 + 3, bodyTop + 2, bodyWidth - 6, holeColor);
  screenCanvas.fillCircle(centerX, bodyTop + 9, 3, holeColor);
  screenCanvas.fillTriangle(centerX - 2, bodyTop + 10, centerX + 2, bodyTop + 10, centerX, bodyTop + 15, holeColor);
}

static void drawSleepHold(int inflationPermille, bool done) {
  const int centerX = SCREEN_WIDTH / 2, centerY = 58, ringOuter = 36, ringThickness = 5;
  const int cardWidth = 150, cardTop = 6, cardHeight = 124;
  screenCanvas.fillRoundRect(centerX - cardWidth / 2, cardTop, cardWidth, cardHeight, 10, theme.dark);
  screenCanvas.drawRoundRect(centerX - cardWidth / 2, cardTop, cardWidth, cardHeight, 10, theme.dim);
  // the ring: a thin track, then the progress arc from 12 o'clock clockwise (M5GFX angles: 0 = 3 o'clock, clockwise)
  screenCanvas.fillArc(centerX, centerY, ringOuter - 2, ringOuter - 1, 0, 360, theme.background);
  uint16_t ringColor = done ? theme.good : theme.accent;
  int sweepDegrees = done ? 360 : 360 * inflationPermille / 1000;
  if (sweepDegrees > 0) {
    screenCanvas.fillArc(centerX, centerY, ringOuter - ringThickness, ringOuter, 270, 270 + sweepDegrees, ringColor);
    if (!done) {   // a round cap on the moving end
      float endAngle = (270 + sweepDegrees) * 3.14159f / 180;
      int capRadius = ringOuter - ringThickness / 2 - 1;
      screenCanvas.fillCircle(centerX + (int)lroundf(cosf(endAngle) * capRadius), centerY + (int)lroundf(sinf(endAngle) * capRadius), ringThickness / 2 + 1, ringColor);
    }
  }
  // inner disc behind the lock
  screenCanvas.fillCircle(centerX, centerY, ringOuter - ringThickness - 4, theme.background);
  // the lock: open (lifted 6 px) until 70 %, then it drops shut
  int liftPixels = done ? 0 : inflationPermille < 700 ? 6 : 6 - 6 * (inflationPermille - 700) / 300;
  drawSleepPadlock(centerX, centerY, liftPixels, done ? theme.good : theme.bright, theme.background);
  if (done) {   // z z
    screenCanvas.setFont(FONT_SMALL); screenCanvas.setTextDatum(middle_center); screenCanvas.setTextColor(theme.info);
    screenCanvas.drawString("z", centerX + 42, centerY - 24);
    screenCanvas.setFont(FONT_BODY);
    screenCanvas.drawString("z", centerX + 51, centerY - 35);
  }
  screenCanvas.setFont(FONT_BODY);
  screenCanvas.setTextDatum(middle_center);
  screenCanvas.setTextColor(done ? theme.good : theme.bright);
  screenCanvas.drawString(done ? "Sleeping" : "Hold to sleep", centerX, 108);
  screenCanvas.setFont(FONT_SMALL);
  screenCanvas.setTextColor(theme.dim);
  screenCanvas.drawString(done ? sleepWakeText() : String("let go to cancel"), centerX, 122);
}

// G0 has been down since pressedAtMs. Shows the lock and circle until it is let go (false) or held long enough (true).
bool runSleepHold(uint32_t pressedAtMs) {
  resetDisplayIdle();   // lights the screen if it was off or dimmed
  while (sleepButtonIsDown()) {
    uint32_t heldMs = millis() - pressedAtMs;
    bool done = heldMs >= SLEEP_BUTTON_HOLD_MS;
    drawSleepHold(sleepHoldInflationPermille(heldMs), done);
    presentFrame();
    if (done) { delay(500); return true; }
    waitForNextFrame();
  }
  return false;
}

// Called from every key poll (idleHousekeepingHook): the G0 hold, and the idle sleep once a second.
void serviceDeepSleep() {
  if (!deepSleepArmed) return;
  uint32_t now = millis();
  if (!sleepButtonIsDown()) { sleepButtonMustBeReleased = false; sleepButtonDownSinceMs = 0; }
  else if (!sleepButtonMustBeReleased) {
    if (!sleepButtonDownSinceMs) sleepButtonDownSinceMs = now;
    else if (now - sleepButtonDownSinceMs >= SLEEP_BUTTON_SHOW_MS) {
      uint32_t pressedAtMs = sleepButtonDownSinceMs;
      sleepButtonDownSinceMs = 0;
      const char* blocked = sleepBlockedReason();
      if (blocked) {
        logf(LEVEL_INFO, "SLEEP", "G0 pressed, not sleeping: %s", blocked);
        sleepButtonMustBeReleased = true;   // say so once per press
      } else if (runSleepHold(pressedAtMs)) startDeepSleep("G0 button", false);
      return;
    }
  }

  static uint32_t lastIdleCheckMs = 0;
  if (now - lastIdleCheckMs < 1000) return;
  lastIdleCheckMs = now;
  uint32_t idleMs = min(now - lastDisplayInputMs, now - lastSerialCommandMs);
  if (autoSleepIsDue(idleMs, autoSleepMinutes) && !sleepBlockedReason() && !autoSleepBlockedReason()) startDeepSleep("idle", true);
}

// End of setup(): from here the G0 hold and the idle sleep work.
void armDeepSleep() {
  pinMode(0, INPUT_PULLUP);
  sleepButtonMustBeReleased = sleepButtonIsDown();
  lastSerialCommandMs = millis();
  deepSleepArmed = true;
}

// Boot: say in the log how the last sleep ended.
void logWakeFromSleep() {
  if (!bootWokeFromDeepSleep) return;
  esp_sleep_wakeup_cause_t cause = esp_sleep_get_wakeup_cause();
  logf(LEVEL_INFO, "SLEEP", "woke from deep sleep: %s", cause == ESP_SLEEP_WAKEUP_TIMER ? "its wake timer" : cause == ESP_SLEEP_WAKEUP_EXT0 ? "the G0 button" : "another reason");
}
