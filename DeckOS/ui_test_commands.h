// =====================================================================
//  Commands that let the PC drive the screens:
//    deckos:keys 1 enter down back esc ...   queue key presses (answers at once: how many were queued)
//    deckos:expect <condition> [timeout ms]  answers when the condition holds (PASS) or at the timeout (FAIL);
//                                           the screens keep running meanwhile
//      conditions: playing | silent | engineoff | seconds <n> | title | app <NAME or MENU> | clock | heap <bytes> | source <part of the path/link> | wait <ms>
//    deckos:testfiles make | clean          the Music test folder (two short songs); clean also removes a radio recording
//                                           made while the test files existed (test files only)
//    deckos:screen                          what's on screen and playing right now (always PASS)
//    deckos:tape reverse|forward <ms>|off    hold or release a tape key in the player
//  Key names: enter, back (`), esc (Fn+`), bs, tab, space, up/down/left/right (Fn+; . , /), or one character.
// =====================================================================
#pragma once
#include "lwip/tcp.h"
#include "lwip/priv/tcp_priv.h"
#include "lwip/tcpip.h"
#include "core.h"
#include "serial_commands.h"
#include "audio_output.h"
#include "radio_recording.h"
#include "test_tone_mp3.h"

const char* currentScreenName() { return currentAppIndex < 0 ? "MENU" : currentAppIndex < APP_COUNT ? appNames[currentAppIndex] : "?"; }

void describeAudioState(char* details, size_t capacity) {
  char title[32];
  portENTER_CRITICAL(&audioStreamTitleLock);
  snprintf(title, sizeof(title), "%s", audioStreamTitle);
  portEXIT_CRITICAL(&audioStreamTitleLock);
  snprintf(details, capacity, "screen=%s playing=%d engine=%s seconds=%lu/%lu free=%lu gain=%u ads_left=%lu title=\"%s\" info=\"%.30s\"",
           currentScreenName(), audioIsPlaying() ? 1 : 0, newEngineIsRunning() ? "new" : audioEngineRunning() ? "old" : "off",
           (unsigned long)audioCurrentSeconds, (unsigned long)audioDurationSeconds, (unsigned long)ESP.getFreeHeap(),
           (unsigned)audioGainPermille.load(), (unsigned long)audioIntroSecondsLeft(), title, audioLastInfo);
}

bool keyPressFromName(const char* name, KeyPress& press) {
  press = KeyPress(); press.any = true;
  if (!strcmp(name, "enter")) press.enter = true;
  else if (!strcmp(name, "back")) press.typedCharacter = '`';
  else if (!strcmp(name, "esc")) { press.fn = true; press.typedCharacter = '`'; press.escape = true; }
  else if (!strcmp(name, "bs")) press.backspace = true;
  else if (!strcmp(name, "tab")) press.tab = true;
  else if (!strcmp(name, "space")) { press.typedCharacter = ' '; press.space = true; }
  else if (!strcmp(name, "up")) { press.fn = true; press.typedCharacter = ';'; press.up = true; }
  else if (!strcmp(name, "down")) { press.fn = true; press.typedCharacter = '.'; press.down = true; }
  else if (!strcmp(name, "left")) { press.fn = true; press.typedCharacter = ','; press.left = true; }
  else if (!strcmp(name, "right")) { press.fn = true; press.typedCharacter = '/'; press.right = true; }
  else if (name[0] && !name[1]) press.typedCharacter = name[0];
  else return false;
  return true;
}

void handleKeysCommand(const char* arguments) {
  char copy[96]; snprintf(copy, sizeof(copy), "%s", arguments);
  int queued = 0;
  for (char* token = strtok(copy, " "); token; token = strtok(nullptr, " ")) {
    KeyPress press;
    if (!keyPressFromName(token, press)) { reportSerialResult(currentSerialTestName(), false, "unknown key \"%s\"", token); return; }
    if (!queueInjectedKey(press)) { reportSerialResult(currentSerialTestName(), false, "key queue full after %d", queued); return; }
    queued++;
  }
  reportSerialResult(currentSerialTestName(), queued > 0, "queued %d keys (%lu ms apart)", queued, (unsigned long)INJECTED_KEY_SPACING_MS);
}

void handleTapeCommand(const char* arguments) {
  char direction[8];
  unsigned long duration = 0;
  int fields = sscanf(arguments, "%7s %lu", direction, &duration);
  if (fields == 1 && !strcmp(direction, "off")) {
    injectedTapeDirection = 0;
  } else if (fields == 2 && duration > 0 && duration <= 30000 &&
             (!strcmp(direction, "reverse") || !strcmp(direction, "forward"))) {
    injectedTapeDirection = direction[0] == 'r' ? -1 : 1;
    injectedTapeUntilMs = millis() + duration;
  } else {
    reportSerialResult(currentSerialTestName(), false, "use reverse or forward with 1-30000 ms, or off");
    return;
  }
  reportSerialResult(currentSerialTestName(), true, "direction=%d duration=%lu", (int)injectedTapeDirection, duration);
}

// what deckos:expect is waiting for
enum ExpectedCondition : uint8_t { EXPECT_PLAYING, EXPECT_SILENT, EXPECT_ENGINE_OFF, EXPECT_SECONDS, EXPECT_TITLE, EXPECT_APP, EXPECT_CLOCK, EXPECT_HEAP, EXPECT_SOURCE, EXPECT_WAIT };
ExpectedCondition expectedCondition = EXPECT_PLAYING;
long expectedNumber = 0;
char expectedApp[16] = "";

bool checkExpectedCondition(char* details, size_t capacity) {
  if (injectedKeyNext < injectedKeyCount) { snprintf(details, capacity, "keys still queued"); return false; }   // let the keys land first
  if (expectedCondition != EXPECT_CLOCK) describeAudioState(details, capacity);
  switch (expectedCondition) {
    case EXPECT_PLAYING: return audioIsPlaying() && audioDecodedFrames.load();
    case EXPECT_SILENT:  return !audioIsPlaying();
    case EXPECT_ENGINE_OFF: return !audioEngineRunning();
    case EXPECT_SECONDS: return audioIsPlaying() && (long)audioCurrentSeconds >= expectedNumber;
    case EXPECT_TITLE:   return audioStreamTitle[0] != 0;
    case EXPECT_APP:     return !strcasecmp(currentScreenName(), expectedApp);
    case EXPECT_CLOCK: {
      time_t now = time(nullptr);
      snprintf(details, capacity, "epoch=%lld wifi=%d ntp=%d", (long long)now, (int)WiFi.status(), hasReceivedInternetTime);
      return now >= FIRST_VALID_CLOCK_EPOCH && hasReceivedInternetTime;
    }
    case EXPECT_HEAP:    return (long)ESP.getFreeHeap() >= expectedNumber;
    case EXPECT_WAIT:    return millis() - pendingSerialWaitStartMs >= (uint32_t)expectedNumber;
    case EXPECT_SOURCE:  return pendingAudioSource && strstr(pendingAudioSource, expectedApp) && audioIsPlaying() && audioDecodedFrames.load();
  }
  return false;
}

void handleExpectCommand(const char* arguments) {
  char copy[64]; snprintf(copy, sizeof(copy), "%s", arguments);
  char* condition = strtok(copy, " ");
  char* first = strtok(nullptr, " ");
  char* second = strtok(nullptr, " ");
  uint32_t timeoutMs = 10000;
  if (!condition) { reportSerialResult(currentSerialTestName(), false, "expect what?"); return; }
  if (!strcmp(condition, "playing")) expectedCondition = EXPECT_PLAYING;
  else if (!strcmp(condition, "silent")) expectedCondition = EXPECT_SILENT;
  else if (!strcmp(condition, "engineoff")) expectedCondition = EXPECT_ENGINE_OFF;
  else if (!strcmp(condition, "title")) expectedCondition = EXPECT_TITLE;
  else if (!strcmp(condition, "clock")) expectedCondition = EXPECT_CLOCK;
  else if (!strcmp(condition, "seconds") || !strcmp(condition, "heap") || !strcmp(condition, "wait")) {
    expectedCondition = !strcmp(condition, "seconds") ? EXPECT_SECONDS : !strcmp(condition, "heap") ? EXPECT_HEAP : EXPECT_WAIT;
    if (!first) { reportSerialResult(currentSerialTestName(), false, "%s needs a number", condition); return; }
    expectedNumber = atol(first); first = second;
  } else if (!strcmp(condition, "source")) {
    expectedCondition = EXPECT_SOURCE;
    if (!first) { reportSerialResult(currentSerialTestName(), false, "source needs a name"); return; }
    snprintf(expectedApp, sizeof(expectedApp), "%s", first); first = second;
  } else if (!strcmp(condition, "app")) {
    expectedCondition = EXPECT_APP;
    if (!first) { reportSerialResult(currentSerialTestName(), false, "app needs a name"); return; }
    snprintf(expectedApp, sizeof(expectedApp), "%s", first); first = second;
  } else { reportSerialResult(currentSerialTestName(), false, "unknown condition \"%s\"", condition); return; }
  if (first) timeoutMs = (uint32_t)atol(first);
  startSerialWait(checkExpectedCondition, timeoutMs);
}

void handleScreenCommand(const char* unused) {
  char details[200]; describeAudioState(details, sizeof(details));
  uint64_t total = sdCardMounted ? SD.totalBytes() : 0, used = sdCardMounted ? SD.usedBytes() : 0;
  reportSerialResult(currentSerialTestName(), true, "%s wifi=%d rssi=%d bssid=%s underruns_since_sound=%lu rewind=%d buffered=%lu behind=%lu rec=%d/%lu sd_free_mb=%lu",
                     details, (int)WiFi.status(), WiFi.status() == WL_CONNECTED ? (int)WiFi.RSSI() : 0, WiFi.BSSIDstr().c_str(), (unsigned long)speakerOutput.underruns.load(), rewindIsReady() ? 1 : 0,
                     (unsigned long)radioRewind.bufferedSeconds.load(), (unsigned long)radioRewind.behindSeconds.load(),
                     radioRewind.recordingNow.load() ? 1 : 0, (unsigned long)radioRewind.recordedBytes.load(), (unsigned long)((total - used) >> 20));
}

void handleFramesCommand(const char* unused) {
  reportSerialResult(currentSerialTestName(), true, "frames=%lu tape=%d seconds=%lu free=%lu underruns=%lu",
                     (unsigned long)framesPresented, (int)audioTapeDirection.load(), (unsigned long)audioCurrentSeconds,
                     (unsigned long)ESP.getFreeHeap(), (unsigned long)speakerOutput.underruns.load());
}

static const char* MUSIC_TEST_FOLDER = "/deckos/music/!DeckOS test";
String radioRecordingBeforeTests;   // the newest recording when "make" ran: anything newer was made by the test
bool testFilesMade = false;

void handleTestFilesCommand(const char* arguments) {
  if (!sdCardMounted) { reportSerialResult(currentSerialTestName(), false, "no SD card"); return; }
  if (!strcmp(arguments, "make")) {
    SD.mkdir("/deckos/music");
    SD.mkdir(MUSIC_TEST_FOLDER);
    const char* names[2] = { "song-one.mp3", "song-two.mp3" };
    size_t written = 0;
    for (const char* name : names) {
      File out = SD.open(String(MUSIC_TEST_FOLDER) + "/" + name, FILE_WRITE);
      for (int copy = 0; out && copy < 2; ++copy) written += out.write(testToneMp3, TEST_TONE_MP3_BYTES);   // 4 s each
      if (out) out.close();
    }
    radioRecordingBeforeTests = lastRadioRecordingPath;
    testFilesMade = true;
    reportSerialResult(currentSerialTestName(), written == 4 * (size_t)TEST_TONE_MP3_BYTES, "wrote %u bytes in %s", (unsigned)written, MUSIC_TEST_FOLDER);
    return;
  }
  if (!strcmp(arguments, "clean")) {
    int removed = 0;
    removed += SD.remove(String(MUSIC_TEST_FOLDER) + "/song-one.mp3");
    removed += SD.remove(String(MUSIC_TEST_FOLDER) + "/song-two.mp3");
    removed += SD.rmdir(MUSIC_TEST_FOLDER);
    bool removedRecording = false;
    if (testFilesMade && lastRadioRecordingPath.length() && lastRadioRecordingPath != radioRecordingBeforeTests)
      removedRecording = SD.remove(lastRadioRecordingPath);
    testFilesMade = false;
    reportSerialResult(currentSerialTestName(), true, "removed %d music test items%s%s", removed, removedRecording ? " and " : "",
                       removedRecording ? lastRadioRecordingPath.c_str() : "");
    return;
  }
  reportSerialResult(currentSerialTestName(), false, "testfiles make | clean");
}

// deckos:shot - the last frame drawn, as text: "SHOTPAL i rrggbb" x16, then "SHOTROW y <120 bytes hex>" x135 (4 bits a pixel,
// high nibble first). ralph/tools/shot_to_png.py turns a device log into a PNG.
void handleShotCommand(const char* unused) {
  const uint8_t* pixels = (const uint8_t*)screenCanvas.getBuffer();
  if (!pixels) { reportSerialResult(currentSerialTestName(), false, "no screen buffer"); return; }
  char line[16 + SCREEN_WIDTH + 2];
  for (int slot = 0; slot < 16; ++slot) {
    int length = snprintf(line, sizeof(line), "SHOTPAL %d %02x%02x%02x\n", slot, paletteColors[slot].r, paletteColors[slot].g, paletteColors[slot].b);
    Serial.write((const uint8_t*)line, length);
  }
  static const char hexDigits[] = "0123456789abcdef";
  const int bytesPerRow = SCREEN_WIDTH / 2;
  for (int row = 0; row < SCREEN_HEIGHT; ++row) {
    int length = snprintf(line, sizeof(line), "SHOTROW %d ", row);
    for (int column = 0; column < bytesPerRow; ++column) {
      uint8_t value = pixels[row * bytesPerRow + column];
      line[length++] = hexDigits[value >> 4]; line[length++] = hexDigits[value & 15];
    }
    line[length++] = '\n';
    // USB serial drops what doesn't fit in its send buffer: wait for room for the whole row first
    uint32_t waitStartMs = millis();
    while (Serial.availableForWrite() < length && millis() - waitStartMs < 500) delay(1);
    Serial.write((const uint8_t*)line, length);
  }
  reportSerialResult(currentSerialTestName(), true, "screen=%s %dx%d", currentScreenName(), SCREEN_WIDTH, SCREEN_HEIGHT);
}

void handleClockFaceCommand(const char* arguments) {
  clockFaceOverride = !strcmp(arguments, "day") ? 0 : !strcmp(arguments, "night") ? 1 : -1;
  reportSerialResult(currentSerialTestName(), true, "clock face %s", clockFaceOverride < 0 ? "by the hour" : clockFaceOverride ? "night" : "day");
}

// deckos:sheet controls|tutorial|bar|off - the controls sheet as if Fn were held (the PC can't hold a key), for deckos:shot.
// "controls" stays up until "off" or a key; it shows what the screen recorded in its last frame.
void handleSheetCommand(const char* arguments) {
  ControlsSheet kind = !strcmp(arguments, "tutorial") ? SHEET_TUTORIAL : !strcmp(arguments, "bar") ? SHEET_BAR :
                       !strcmp(arguments, "off") ? SHEET_NONE : SHEET_CONTROLS;
  hideSheet();
  sheetPinnedForTest = kind == SHEET_CONTROLS || kind == SHEET_BAR;
  if (kind == SHEET_TUTORIAL) tutorialUntilMs = millis() + 3000;
  if (kind != SHEET_NONE) showSheet(kind);
  reportSerialResult(currentSerialTestName(), kind == SHEET_NONE || sheetShown == kind, "sheet %s, hints \"%s\" / \"%s\"",
                     sheetShown == SHEET_NONE ? "off" : sheetShown == SHEET_BAR ? "bar" : sheetShown == SHEET_TUTORIAL ? "tutorial" : "controls",
                     screenHints[0], screenHints[1]);
}

void handleBackgroundCommand(const char* arguments) {
  backgroundRadioEnabled = !strcmp(arguments, "on");   // Settings > BACKGROUND PLAY (tests only; not saved)
  reportSerialResult(currentSerialTestName(), true, "background play %s", backgroundRadioEnabled ? "on" : "off");
}

void handleQuietHoursCommand(const char* arguments) {   // deckos:quiethours off | 22:00-7:00 (tests only; not saved)
  int start_minute = 0, end_minute = 0;
  if (!strcmp(arguments, "off")) pagerQuietHoursOn = false;
  else if (parseQuietHoursText(arguments, &start_minute, &end_minute)) { pagerQuietStartMinute = start_minute; pagerQuietEndMinute = end_minute; pagerQuietHoursOn = true; }
  else { reportSerialResult(currentSerialTestName(), false, "use off or 22:00-7:00"); return; }
  reportSerialResult(currentSerialTestName(), true, "quiet hours %s %u-%u", pagerQuietHoursOn ? "on" : "off", (unsigned)pagerQuietStartMinute, (unsigned)pagerQuietEndMinute);
}

void goToBedsideSleep(uint32_t sleepSeconds);   // app_alarm.h
void handleBedsideSleepCommand(const char* arguments) {   // deckos:bedsidesleep <seconds> (tests only)
  reportSerialResult(currentSerialTestName(), true, "deep sleep for %d s", atoi(arguments));
  delay(300);
  goToBedsideSleep((uint32_t)max(5, atoi(arguments)));
}

void handleSleepPlanCommand(const char*) {   // deckos:sleepplan (tests only): what a deep sleep would do right now, without sleeping
  WakeSchedule schedule = buildWakeSchedule();
  const char* blocked = sleepBlockedReason();
  const char* autoBlocked = autoSleepBlockedReason();
  uint32_t idleSeconds = min(millis() - lastDisplayInputMs, millis() - lastSerialCommandMs) / 1000;
  reportSerialResult(currentSerialTestName(), true, "auto sleep %u min, idle %lu s, wake timer %lu s (%d scheduled), sleep blocked: %s, idle sleep blocked: %s, armed %d",
                     (unsigned)autoSleepMinutes, (unsigned long)idleSeconds, (unsigned long)schedule.secondsUntilWake(), schedule.count,
                     blocked ? blocked : "no", autoBlocked ? autoBlocked : "no", (int)deepSleepArmed);
}

void handleMuteCommand(const char* arguments) {   // deckos:mute on|off (tests only): silence the metronome / trainer clicks
  serialTestMute = arguments && !strncmp(arguments, "on", 2);
  reportSerialResult(currentSerialTestName(), true, "clicks %s", serialTestMute ? "muted" : "back on");
}

void handleImuCommand(const char*) {   // deckos:imu: is the motion sensor there, what does it read, how often has pick-up woken the screen
  float x = 0, y = 0, z = 0;
  M5.Imu.update();
  bool readOk = M5.Imu.isEnabled() && M5.Imu.getAccel(&x, &y, &z);
  reportSerialResult(currentSerialTestName(), readOk, "sensor %d, accel %.2f %.2f %.2f g, pick up wake %s, woken %lu times, screen %s",
                     (int)M5.Imu.getType(), x, y, z, pickupToWakeEnabled ? "on" : "off", (unsigned long)pickupWakeCount,
                     displayTimedOut ? "off" : screenDimmed ? "dimmed" : "on");
}

void handleSleepShotCommand(const char* arguments) {   // deckos:sleepshot <0-1000> (tests only): draws the hold-to-sleep lock at that progress (it stays up 4 s: send deckos:shot right after)
  int inflation = constrain(atoi(arguments), 0, 1000);
  clearScreen();
  drawStatusBar("TEST");
  drawSleepHold(inflation, inflation >= 1000);
  reportSerialResult(currentSerialTestName(), true, "drawn at %d", inflation);
  uint32_t holdUntilMs = millis() + 4000;   // the screens repaint every frame: keep this one up while the PC asks for deckos:shot
  while ((int32_t)(holdUntilMs - millis()) > 0) { serviceSerialCommands(); delay(10); }
}

void handleSleepNowCommand(const char*) {   // deckos:sleepnow (tests only): the same deep sleep as holding G0 (wakes for whatever is due)
  const char* blocked = sleepBlockedReason();
  reportSerialResult(currentSerialTestName(), blocked == nullptr, blocked ? blocked : "going to sleep");
  if (blocked) return;
  delay(300);
  startDeepSleep("test command", true);
}

void handleLogTailCommand(const char* arguments) {   // deckos:logtail [bytes] (tests only): the end of the SD log, one result line per log line
  File logFile = SD.open("/deckos/radio-log.txt", FILE_READ);
  if (!logFile) { reportSerialResult(currentSerialTestName(), false, "no log file"); return; }
  size_t size = logFile.size(), want = constrain(atoi(arguments), 200, 4000);
  if (size > want) logFile.seek(size - want);
  if (size > want) logFile.readStringUntil((char)10);   // skip the partial first line
  int shown = 0;
  while (logFile.available() && shown < 40) { String line = logFile.readStringUntil((char)10); line.trim(); if (line.length()) { reportSerialResult("logline", true, "%.150s", line.c_str()); ++shown; } }
  logFile.close();
  reportSerialResult(currentSerialTestName(), true, "%d lines", shown);
}

void handleWakeReportCommand(const char*) {   // deckos:wakereport (tests only): how far off the clock was after the last bedside sleep
  Preferences wakeNotes; wakeNotes.begin("dg_bed", true);
  bool known = wakeNotes.isKey("slept");
  lastWakeClockErrorSeconds = wakeNotes.getInt("drift", 0); lastWakeSleptSeconds = wakeNotes.getUInt("slept", 0); wakeNotes.end();
  reportSerialResult(currentSerialTestName(), known, known ? "slept %lu s by the clock, which was off by %ld s after waking (positive = ran slow)" : "no measurement yet", (unsigned long)lastWakeSleptSeconds, (long)lastWakeClockErrorSeconds);
}

void handleCalendarCommand(const char* arguments) {   // deckos:calendar lead <min> | poll | status (tests only; lead isn't saved)
  if (!strncmp(arguments, "lead ", 5)) { calendarLeadMinutes = (uint8_t)atoi(arguments + 5); calendarNextPollMs = 0; reportSerialResult(currentSerialTestName(), true, "lead %u min", (unsigned)calendarLeadMinutes); return; }
  if (!strncmp(arguments, "link ", 5)) {   // writes /deckos/calendar.txt (the test link is not echoed)
    SD.mkdir("/deckos");
    File linkFile = SD.open(CALENDAR_FILE, FILE_WRITE);
    const bool linkWritten = linkFile ? true : false;
    if (linkFile) { linkFile.println(arguments + 5); linkFile.close(); }
    reportSerialResult(currentSerialTestName(), linkWritten, "calendar.txt written");
    return;
  }
  if (!strcmp(arguments, "poll")) { calendarNextPollMs = 0; reportSerialResult(currentSerialTestName(), true, "poll allowed now"); return; }
  reportSerialResult(currentSerialTestName(), upcomingReminderCount > 0, "polling=%d coming=%d status=%s free=%lu biggest=%lu", (int)(calendarPoll != nullptr), upcomingReminderCount, calendarStatusText,
                     (unsigned long)ESP.getFreeHeap(), (unsigned long)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
}

void handleSharePinCommand(const char* arguments) {   // deckos:sharepin 1234 (tests only: a fixed PIN for the next SHARE)
  sharePinOverride = atoi(arguments);
  reportSerialResult(currentSerialTestName(), true, "next share PIN fixed");
}

void handleTcpStatCommand(const char*) {   // deckos:tcpstat (tests only): lwIP TCP sockets by state
  static const char* const names[] = { "CLOSED", "LISTEN", "SYN_SENT", "SYN_RCVD", "ESTABLISHED", "FIN_WAIT_1", "FIN_WAIT_2", "CLOSE_WAIT", "CLOSING", "LAST_ACK", "TIME_WAIT" };
  int counts[11] = {};
  int timeWait = 0, listening = 0, bound = 0;
  LOCK_TCPIP_CORE();
  for (struct tcp_pcb* pcb = tcp_active_pcbs; pcb; pcb = pcb->next) if (pcb->state <= TIME_WAIT) ++counts[pcb->state];
  for (struct tcp_pcb* pcb = tcp_tw_pcbs; pcb; pcb = pcb->next) ++timeWait;
  for (struct tcp_pcb_listen* pcb = tcp_listen_pcbs.listen_pcbs; pcb; pcb = pcb->next) ++listening;
  for (struct tcp_pcb* pcb = tcp_bound_pcbs; pcb; pcb = pcb->next) ++bound;
  UNLOCK_TCPIP_CORE();
  char text[220]; size_t used = 0;
  for (int state = 0; state < 11; ++state) if (counts[state]) used += snprintf(text + used, sizeof(text) - used, "%s=%d ", names[state], counts[state]);
  reportSerialResult(currentSerialTestName(), true, "%slisten=%d time_wait=%d bound=%d", text, listening, timeWait, bound);
}

void handleRadioSleepCommand(const char* arguments) {   // deckos:radiosleep <seconds> (tests only: a short sleep timer)
  radioSleepDeadlineMs = millis() + (uint32_t)atoi(arguments) * 1000UL;
  reportSerialResult(currentSerialTestName(), true, "radio sleep timer in %d s", atoi(arguments));
}

void handleSkyTimeCommand(const char* arguments) {
  skyPreviewMinutes = !strcmp(arguments, "off") ? -1 : atoi(arguments) % 1440;   // minutes after midnight, e.g. 780 = 1 PM
  reportSerialResult(currentSerialTestName(), true, "SKY tab pretends %d", skyPreviewMinutes);
}

void handleRainPreviewCommand(const char* arguments) {
  char* end = nullptr;
  long number = strtol(arguments, &end, 10);
  if (!strcmp(arguments, "off")) weatherSceneOverride = -1;
  else if (end == arguments || *end ||
           (number != 51 && number != 61 && number != 63 && number != 65 && number != 95)) {
    reportSerialResult(currentSerialTestName(), false, "use 51, 61, 63, 65, 95, or off");
    return;
  } else weatherSceneOverride = number;
  reportSerialResult(currentSerialTestName(), true, "weather preview %d", (int)weatherSceneOverride);
}

// deckos:alert timer|alarm|pomodoro - raises that alert as if its time had come (the screen shows it on its next key poll)
void handleAlertCommand(const char* arguments) {
  uint8_t alert = !strcmp(arguments, "alarm") ? BACKGROUND_ALARM : !strcmp(arguments, "pomodoro") ? BACKGROUND_POMODORO : BACKGROUND_TIMER;
  pendingBackgroundAlerts |= alert;
  reportSerialResult(currentSerialTestName(), true, "raised %s", arguments);
}

// deckos:wifiscan - logs every access point of the current network (address, channel, signal); deckos:wifiroam <bssid> moves to one
void handleWifiScanCommand(const char* unused) {
  String ssid = WiFi.SSID();
  wifiSupervisorPaused = true;
  int found = WiFi.scanNetworks(false, false, false, 120);
  char lines[400] = ""; size_t length = 0; int mine = 0;
  for (int index = 0; index < found; ++index) {
    if (WiFi.SSID(index) != ssid) continue;
    mine++;
    if (length < sizeof(lines) - 60) length += snprintf(lines + length, sizeof(lines) - length, "[%s ch%d %ddBm] ", WiFi.BSSIDstr(index).c_str(), (int)WiFi.channel(index), (int)WiFi.RSSI(index));
  }
  WiFi.scanDelete();
  wifiSupervisorPaused = false;
  reportSerialResult(currentSerialTestName(), mine > 0, "%s: %d access points of %d seen; now on %s ch%d %ddBm  %s", ssid.c_str(), mine, found,
                     WiFi.BSSIDstr().c_str(), (int)WiFi.channel(), (int)WiFi.RSSI(), lines);
}

void handleWifiRoamCommand(const char* arguments) {
  unsigned values[6];
  if (sscanf(arguments, "%x:%x:%x:%x:%x:%x", &values[0], &values[1], &values[2], &values[3], &values[4], &values[5]) != 6) { reportSerialResult(currentSerialTestName(), false, "give a bssid like aa:bb:cc:dd:ee:ff"); return; }
  uint8_t bssid[6]; for (int index = 0; index < 6; ++index) bssid[index] = (uint8_t)values[index];
  KnownNetwork current = { WiFi.SSID(), knownWifiPassword(WiFi.SSID()) };
  wifiSupervisorPaused = true;
  beginWifiFor(current, bssid, 0);
  uint32_t startMs = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - startMs < 12000) delay(100);
  wifiSupervisorPaused = false;
  reportSerialResult(currentSerialTestName(), WiFi.status() == WL_CONNECTED, "on %s ch%d %ddBm", WiFi.BSSIDstr().c_str(), (int)WiFi.channel(), (int)WiFi.RSSI());
}

void handleWifiMeshCommand(const char* arguments) {
  if (WiFi.status() != WL_CONNECTED) {
    reportSerialResult(currentSerialTestName(), false, "connect to Wi-Fi first");
    return;
  }
  wifiMeshFeaturesEnabled = strcmp(arguments, "off") != 0;
  wifiSupervisorPaused = true;
  KnownNetwork current = { WiFi.SSID(), knownWifiPassword(WiFi.SSID()) };
  bool started = beginWifiFor(current);
  uint32_t startMs = millis();
  while (started && WiFi.status() != WL_CONNECTED && millis() - startMs < 12000) delay(100);
  wifiSupervisorPaused = false;
  reportSerialResult(currentSerialTestName(), started && WiFi.status() == WL_CONNECTED, "802.11k/v %s, on %s %ddBm", wifiMeshFeaturesEnabled ? "on" : "off", WiFi.BSSIDstr().c_str(), (int)WiFi.RSSI());
}

// deckos:nettest - DNS lookup time and TCP connect time (to the address it got) for a few hosts, 3 rounds
void handleNetTestCommand(const char* unused) {
  static const char* hosts[] = { "playerservices.streamtheworld.com", "ais-sa3.cdnstream1.com", "kexp.streamguys1.com", "www.google.com" };
  char lines[480] = ""; size_t length = 0;
  int dnsFailures = 0, connectFailures = 0, total = 0;
  uint32_t slowestDns = 0, slowestConnect = 0;
  for (int round = 0; round < 3; ++round) {
    for (const char* host : hosts) {
      IPAddress address; uint32_t startMs = millis();
      bool resolved = WiFi.hostByName(host, address) == 1;
      uint32_t dnsMs = millis() - startMs;
      uint32_t connectMs = 0; bool connected = false;
      if (resolved) {
        NetworkClient client; startMs = millis();
        connected = client.connect(address, 80, 3000);
        connectMs = millis() - startMs;
        client.stop();
      }
      total++; if (!resolved) dnsFailures++; else if (!connected) connectFailures++;
      if (dnsMs > slowestDns) slowestDns = dnsMs;
      if (connectMs > slowestConnect) slowestConnect = connectMs;
      if (length < sizeof(lines) - 70) length += snprintf(lines + length, sizeof(lines) - length, "%.12s:%s%lums/%s%lums ", host, resolved ? "" : "DNSFAIL ", (unsigned long)dnsMs, connected ? "" : "NOCONN ", (unsigned long)connectMs);
    }
  }
  reportSerialResult(currentSerialTestName(), dnsFailures == 0 && connectFailures == 0, "%d tries: dns failures %d, connect failures %d, slowest dns %lu ms, slowest connect %lu ms  %s  dns=%s gw=%s",
                     total, dnsFailures, connectFailures, (unsigned long)slowestDns, (unsigned long)slowestConnect, lines, WiFi.dnsIP().toString().c_str(), WiFi.gatewayIP().toString().c_str());
}

void handleWifiPowerCommand(const char* arguments) {
  int level = atoi(arguments);   // in quarter dBm as WiFi.setTxPower takes: 78 = 19.5 dBm (full), 60 = 15, 34 = 8.5
  WiFi.setTxPower((wifi_power_t)level);
  reportSerialResult(currentSerialTestName(), true, "transmit power %d (%.1f dBm)", (int)WiFi.getTxPower(), WiFi.getTxPower() / 4.0f);
}

// Tests the LAN and two internet routes without using DNS.
void handleWifiPathCommand(const char* arguments) {
  char localHost[16];
  unsigned localPort;
  IPAddress localAddress;
  if (sscanf(arguments, "%15s %u", localHost, &localPort) != 2 ||
      !localAddress.fromString(localHost) || !localPort || localPort > 65535 || WiFi.status() != WL_CONNECTED) {
    reportSerialResult(currentSerialTestName(), false, "use netpath <LAN IPv4 address> <TCP port> while connected");
    return;
  }
  const IPAddress hosts[] = { localAddress, IPAddress(1, 1, 1, 1), IPAddress(8, 8, 8, 8) };
  const uint16_t ports[] = { (uint16_t)localPort, 443, 443 };
  constexpr int rounds = 8;
  int successful[3] = {};
  for (int round = 0; round < rounds; ++round) {
    for (int host = 0; host < 3; ++host) {
      NetworkClient client;
      if (client.connect(hosts[host], ports[host], 1500)) successful[host]++;
      client.stop();
    }
    delay(250);
  }
  reportSerialResult(currentSerialTestName(), successful[0] == rounds && successful[1] == rounds && successful[2] == rounds,
                     "LAN %d/%d, 1.1.1.1 %d/%d, 8.8.8.8 %d/%d, Wi-Fi status %d",
                     successful[0], rounds, successful[1], rounds, successful[2], rounds, (int)WiFi.status());
}

void handleWifiBandwidthCommand(const char* arguments) {
  esp_err_t result = esp_wifi_set_bandwidth(WIFI_IF_STA, atoi(arguments) == 40 ? WIFI_BW_HT40 : WIFI_BW_HT20);
  wifi_bandwidth_t now = WIFI_BW_HT20; esp_wifi_get_bandwidth(WIFI_IF_STA, &now);
  reportSerialResult(currentSerialTestName(), result == ESP_OK, "bandwidth now %d MHz", now == WIFI_BW_HT40 ? 40 : 20);
}

void registerUiTestCommands() {
  registerSerialCommand("netpath", handleWifiPathCommand);
  registerSerialCommand("wifibw", handleWifiBandwidthCommand);
  registerSerialCommand("wifipower", handleWifiPowerCommand);
  registerSerialCommand("nettest", handleNetTestCommand);
  registerSerialCommand("wifimesh", handleWifiMeshCommand);
  registerSerialCommand("wifiscan", handleWifiScanCommand);
  registerSerialCommand("wifiroam", handleWifiRoamCommand);
  registerSerialCommand("alert", handleAlertCommand);
  registerSerialCommand("clockface", handleClockFaceCommand);
  registerSerialCommand("skytime", handleSkyTimeCommand);
  registerSerialCommand("radiosleep", handleRadioSleepCommand);
  registerSerialCommand("tcpstat", handleTcpStatCommand);
  registerSerialCommand("sharepin", handleSharePinCommand);
  registerSerialCommand("calendar", handleCalendarCommand);
  registerSerialCommand("wakereport", handleWakeReportCommand);
  registerSerialCommand("logtail", handleLogTailCommand);
  registerSerialCommand("bedsidesleep", handleBedsideSleepCommand);
  registerSerialCommand("sleepplan", handleSleepPlanCommand);
  registerSerialCommand("imu", handleImuCommand);
  registerSerialCommand("mute", handleMuteCommand);
  registerSerialCommand("voicenote", handleVoiceNoteCommand);
  registerSerialCommand("sleepnow", handleSleepNowCommand);
  registerSerialCommand("sleepshot", handleSleepShotCommand);
  registerSerialCommand("quiethours", handleQuietHoursCommand);
  registerSerialCommand("background", handleBackgroundCommand);
  registerSerialCommand("sheet", handleSheetCommand);
  registerSerialCommand("rainpreview", handleRainPreviewCommand);
  registerSerialCommand("shot", handleShotCommand);
  registerSerialCommand("testfiles", handleTestFilesCommand);
  registerSerialCommand("keys", handleKeysCommand);
  registerSerialCommand("tape", handleTapeCommand);
  registerSerialCommand("frames", handleFramesCommand);
  registerSerialCommand("expect", handleExpectCommand);
  registerSerialCommand("screen", handleScreenCommand);
}
