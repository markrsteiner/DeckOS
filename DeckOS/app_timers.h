// =====================================================================
//  TIMERS: stopwatch with laps, and a countdown timer whose alarm keeps
//  running while you use other apps.
// =====================================================================
#pragma once
#include "core.h"
#include "deckos_network.h"
#include "audio_output.h"
#include "stopwatch_format.h"
#include <fcntl.h>
#include <unistd.h>

// drawTabRow() now lives in core.h (shared by Clock, Weather, and Timers).

// ---------------------------------------------------------------- state (kept between visits)
bool     stopwatchRunning = false;
uint32_t stopwatchStartedAtMs = 0;       // millis() when it last started
uint32_t stopwatchBankedMs = 0;          // time from earlier runs before a pause
std::vector<uint32_t> stopwatchLapTotalsMs;
int stopwatchLapCount = 0;
bool stopwatchSessionStarted = false;
time_t stopwatchStartedAtEpoch = 0, stopwatchPausedAtEpoch = 0;
uint32_t stopwatchSavedUntilMs = 0;

uint32_t stopwatchElapsedMs() { return stopwatchBankedMs + (stopwatchRunning ? millis() - stopwatchStartedAtMs : 0); }

uint32_t countdownRemainingMs() {
  if (!countdownRunning) return countdownRemainingMsWhenPaused;
  int32_t left = (int32_t)(countdownEndsAtMs - millis());
  return left > 0 ? (uint32_t)left : 0;
}

void startCountdown() {
  if (countdownRemainingMsWhenPaused == 0) countdownRemainingMsWhenPaused = countdownSetSeconds * 1000UL;
  if (countdownRemainingMsWhenPaused == 0) return;
  countdownEndsAtMs = millis() + countdownRemainingMsWhenPaused;
  countdownRunning = true;
}
void pauseCountdown() { countdownRemainingMsWhenPaused = countdownRemainingMs(); countdownRunning = false; }
void resetCountdown() { countdownRunning = false; countdownRemainingMsWhenPaused = countdownSetSeconds * 1000UL; }

// ---------------------------------------------------------------- formatting
String formatStopwatchTime(uint32_t totalMs) {
  char text[20];
  formatStopwatchTime(totalMs, text, sizeof(text));
  return String(text);
}

bool appendStopwatchRun(const char* line) {
  constexpr const char* logFile = "/deckos/stopwatch-log.csv";
  const char* mountpoint = SD.mountpoint();
  if (!mountpoint) return false;
  char path[64];
  int pathLength = snprintf(path, sizeof(path), "%s%s", mountpoint, logFile);
  if (pathLength < 0 || pathLength >= (int)sizeof(path)) return false;
  int output = open(path, O_CREAT | O_RDWR, 0644);
  if (output < 0) return false;
  off_t originalSize = lseek(output, 0, SEEK_END);
  bool saved = originalSize >= 0;
  auto writeText = [&](const char* text) { return write(output, text, strlen(text)) == (ssize_t)strlen(text); };
  if (!originalSize) saved = writeText(STOPWATCH_LOG_HEADER) && writeText("\n");
  if (originalSize > 0) {
    char last;
    saved = lseek(output, -1, SEEK_END) == originalSize - 1 && read(output, &last, 1) == 1 &&
            (last == '\n' || writeText("\n"));
  }
  if (saved) saved = writeText(line) && writeText("\n") && fsync(output) == 0;
  if (!saved && originalSize >= 0 && ftruncate(output, originalSize) != 0)
    logf(LEVEL_ERROR, "STOPWATCH", "couldn't roll back incomplete log entry");
  close(output);
  return saved;
}

void readStopwatchTimestamp(time_t epoch, CalendarDate& date, ClockTime& time) {
  struct tm localTime;
  if (epoch < FIRST_VALID_CLOCK_EPOCH || !localtime_r(&epoch, &localTime)) return;
  date = { localTime.tm_year + 1900, localTime.tm_mon + 1, localTime.tm_mday };
  time = { localTime.tm_hour, localTime.tm_min, localTime.tm_sec };
}

void saveStopwatchRun() {
  if (!stopwatchSessionStarted) return;
  uint32_t elapsed = stopwatchElapsedMs();
  time_t stoppedAt = stopwatchRunning ? time(nullptr) : stopwatchPausedAtEpoch;
  if (!requireSdCard("STOPWATCH")) return;
  String note;
  if (!promptForText("STOPWATCH", "Note (optional):", note, 60, false)) return;
  CalendarDate startDate = {}, endDate = {};
  ClockTime startTime = {}, endTime = {};
  readStopwatchTimestamp(stopwatchStartedAtEpoch, startDate, startTime);
  readStopwatchTimestamp(stoppedAt, endDate, endTime);
  char line[212];
  if (buildStopwatchLogLine(startDate, startTime, endDate, endTime, elapsed, stopwatchLapCount, note.c_str(), line, sizeof(line)) &&
      appendStopwatchRun(line)) {
    stopwatchSavedUntilMs = millis() + 1800;
    return;
  }
  clearScreen();
  drawStatusBar("STOPWATCH");
  drawMessagePanel("SAVE FAILED", "Check the SD card", "", true);
  presentFrame();
  delay(1200);
}

String formatCountdownTime(uint32_t totalSeconds) {
  uint32_t seconds = totalSeconds % 60, minutes = (totalSeconds / 60) % 60, hours = totalSeconds / 3600;
  char text[16];
  if (hours) snprintf(text, sizeof(text), "%lu:%02lu:%02lu", (unsigned long)hours, (unsigned long)minutes, (unsigned long)seconds);
  else snprintf(text, sizeof(text), "%02lu:%02lu", (unsigned long)minutes, (unsigned long)seconds);
  return String(text);
}

// ---------------------------------------------------------------- screens
// Big 7-segment time with ghost segments; a long time drops to the next real font instead of being shrunk.
void drawSevenSegmentReadout(const String& text, int centerY, uint16_t litColor) {
  drawBigNumber(text.c_str(), SCREEN_WIDTH / 2, centerY, SCREEN_WIDTH - 12, 48, litColor, middle_center, true);
}

void drawStopwatchTab() {
  uint32_t elapsedMs = stopwatchElapsedMs();
  int contentTop = STATUS_BAR_HEIGHT + 14;
  // minutes:seconds big, hundredths drawn by the same font (they're part of the text)
  drawSevenSegmentReadout(formatStopwatchTime(elapsedMs), contentTop + 26, stopwatchRunning ? theme.bright : theme.accent);

  // a dot that circles once a second while running
  if (stopwatchRunning) {
    float angle = -PI / 2 + (elapsedMs % 1000) * 2 * PI / 1000.0f;
    screenCanvas.fillCircle(SCREEN_WIDTH - 12 + cos(angle) * 5, contentTop + 6 + sin(angle) * 5, 2, theme.good);
  }

  // framed lap table
  int lapCount = stopwatchLapTotalsMs.size();
  constexpr int lapRowHeight = 13;
  int boxTop = CONTENT_BOTTOM - 3 * lapRowHeight - 4;
  screenCanvas.fillRoundRect(6, boxTop, SCREEN_WIDTH - 12, 3 * lapRowHeight + 3, 4, theme.dark);
  screenCanvas.drawRoundRect(6, boxTop, SCREEN_WIDTH - 12, 3 * lapRowHeight + 3, 4, theme.dim);
  screenCanvas.setFont(FONT_SMALL);
  if (lapCount == 0) {
    screenCanvas.setTextDatum(middle_center);
    screenCanvas.setTextColor(theme.dim);
    screenCanvas.drawString(elapsedMs ? (stopwatchRunning ? "L marks a lap" : "PAUSED") : "SPC to start", SCREEN_WIDTH / 2, boxTop + 21);
  }
  for (int shown = 0; shown < 3 && shown < lapCount; ++shown) {
    int lapIndex = lapCount - 1 - shown;
    uint32_t lapTotal = stopwatchLapTotalsMs[lapIndex];
    uint32_t lapLength = lapTotal - (lapIndex > 0 ? stopwatchLapTotalsMs[lapIndex - 1] : 0);
    int y = boxTop + 3 + shown * lapRowHeight;
    screenCanvas.setTextDatum(top_left);
    screenCanvas.setTextColor(theme.info);
    screenCanvas.drawString("LAP " + String(stopwatchLapCount - shown), 12, y);
    screenCanvas.setTextDatum(top_center);
    screenCanvas.setTextColor(shown == 0 ? theme.accent : theme.normal);
    screenCanvas.drawString(formatStopwatchTime(lapLength), SCREEN_WIDTH / 2 + 10, y);
    screenCanvas.setTextDatum(top_right);
    screenCanvas.setTextColor(theme.dim);
    screenCanvas.drawString(formatStopwatchTime(lapTotal), SCREEN_WIDTH - 12, y);
  }
  if (stopwatchSavedUntilMs && (int32_t)(stopwatchSavedUntilMs - millis()) > 0) drawToast("Saved stopwatch run");
  drawHintBarPages(stopwatchRunning ? "SPC pause  L lap  S save" : "SPC start  R reset  S save", "TAB timer  DEL back");
}

void drawCountdownTab(const String& typedDigits) {
  int contentTop = STATUS_BAR_HEIGHT + 14;
  uint32_t remainingMs = countdownRemainingMs();
  bool editing = typedDigits.length() > 0;
  uint32_t shownSeconds = editing ? 0 : (remainingMs + 999) / 1000;
  String readout;
  if (editing) {
    // typed digits fill from the right, like a microwave: 1,3,0 -> 01:30
    String padded = typedDigits;
    while (padded.length() < 6) padded = "0" + padded;
    readout = padded.substring(0, 2) + ":" + padded.substring(2, 4) + ":" + padded.substring(4, 6);
    if (readout.startsWith("00:")) readout = readout.substring(3);
  } else {
    readout = formatCountdownTime(shownSeconds);
  }
  uint16_t color = editing ? theme.info : countdownRunning ? theme.bright : (remainingMs == 0 ? theme.alert : theme.accent);
  drawSevenSegmentReadout(readout, contentTop + 26, color);

  // rounded progress bar under the digits
  int barX = 14, barY = contentTop + 57, barWidth = SCREEN_WIDTH - 28;
  uint32_t totalMs = max<uint32_t>(1, countdownSetSeconds * 1000UL);
  float fraction = editing ? 0.0f : (float)min(remainingMs, totalMs) / totalMs;
  drawProgressBar(barX, barY, barWidth, 8, fraction, countdownRunning ? theme.bright : theme.accent);

  screenCanvas.setFont(FONT_SMALL);
  screenCanvas.setTextDatum(top_center);
  screenCanvas.setTextColor(theme.info);
  String status = editing ? "Enter sets and starts" :
                  countdownRunning ? "Keeps running in other apps" :
                  remainingMs == 0 ? "Done. R resets" : "Set to " + formatCountdownTime(countdownSetSeconds);
  screenCanvas.drawString(status, SCREEN_WIDTH / 2, barY + 11);
  if (!countdownRunning) {
    static const char* presetKeys[5] = { "Q 1m", "W 5m", "E 10m", "T 25m", "Y 60m" };
    int chipY = CONTENT_BOTTOM - 16;
    int chipW = 42, gap = 4, startX = (SCREEN_WIDTH - (5 * chipW + 4 * gap)) / 2;
    for (int i = 0; i < 5; ++i) {
      int cx = startX + i * (chipW + gap);
      screenCanvas.fillRoundRect(cx, chipY, chipW, 13, 3, theme.dark);
      screenCanvas.drawRoundRect(cx, chipY, chipW, 13, 3, theme.dim);
      screenCanvas.setTextDatum(middle_center);
      screenCanvas.setTextColor(theme.info);
      screenCanvas.drawString(presetKeys[i], cx + chipW / 2, chipY + 7);
    }
    drawHintBarPages("0-9 type  ;. +/-1 min  SPC start", "R reset  TAB watch  DEL back");
  } else {
    drawHintBarPages("SPC pause  R reset", "TAB stopwatch  DEL back");
  }
}

void setCountdownTo(uint32_t seconds) {
  countdownSetSeconds = min<uint32_t>(seconds, 99 * 3600UL + 59 * 60 + 59);
  countdownRunning = false;
  countdownRemainingMsWhenPaused = countdownSetSeconds * 1000UL;
}

void runTimersApp() {
  static int activeTab = 0;
  if (countdownRunning != stopwatchRunning) activeTab = countdownRunning ? 1 : 0;
  const char* tabNames[2] = { "STOPWATCH", "TIMER" };
  String typedDigits = "";
  for (;;) {
    M5Cardputer.update();
    serviceNetwork();
    KeyPress press = readNavigationKey();
    if (press.any) {
      if (press.backspace && typedDigits.length()) typedDigits.remove(typedDigits.length() - 1);   // DEL erases one digit while typing
      else if (press.back) { if (typedDigits.length()) typedDigits = ""; else return; }
      else if (press.left || press.right || press.tab) { activeTab = 1 - activeTab; typedDigits = ""; }
      else if (activeTab == 0) {
        if (press.enter || press.space) {
          if (stopwatchRunning) {
            stopwatchBankedMs = stopwatchElapsedMs();
            stopwatchPausedAtEpoch = time(nullptr);
            stopwatchRunning = false;
          } else {
            stopwatchStartedAtMs = millis();
            if (!stopwatchSessionStarted) {
              stopwatchSessionStarted = true;
              stopwatchStartedAtEpoch = time(nullptr);
            }
            stopwatchRunning = true;
          }
        }
        if ((press.typedCharacter == 'l' || press.typedCharacter == 'L') && stopwatchRunning) {
          ++stopwatchLapCount;
          stopwatchLapTotalsMs.push_back(stopwatchElapsedMs());
          if (stopwatchLapTotalsMs.size() > 99) stopwatchLapTotalsMs.erase(stopwatchLapTotalsMs.begin());
        }
        if ((press.typedCharacter == 'r' || press.typedCharacter == 'R') && !stopwatchRunning) {
          stopwatchBankedMs = 0;
          stopwatchLapCount = 0;
          stopwatchSessionStarted = false;
          stopwatchLapTotalsMs.clear();
        }
        if (press.typedCharacter == 's' || press.typedCharacter == 'S') saveStopwatchRun();
      } else {
        char key = press.typedCharacter;
        if (isdigit((unsigned char)key) && !countdownRunning) {
          if (typedDigits.length() < 6 && !(typedDigits.length() == 0 && key == '0')) typedDigits += key;
        } else if (press.backspace && typedDigits.length()) {
          typedDigits.remove(typedDigits.length() - 1);
        } else if (press.enter || press.space) {
          if (typedDigits.length()) {
            String padded = typedDigits; while (padded.length() < 6) padded = "0" + padded;
            uint32_t seconds = padded.substring(0, 2).toInt() * 3600UL + padded.substring(2, 4).toInt() * 60UL + padded.substring(4, 6).toInt();
            typedDigits = "";
            if (seconds) { setCountdownTo(seconds); startCountdown(); }
          } else if (countdownRunning) pauseCountdown();
          else startCountdown();
        } else if (key == 'r' || key == 'R') { typedDigits = ""; resetCountdown(); }
        else if (!countdownRunning && (press.up || press.down)) {
          int32_t seconds = (int32_t)countdownSetSeconds + (press.up ? 60 : -60);
          setCountdownTo(max<int32_t>(60, seconds));
        } else if (!countdownRunning) {
          uint32_t preset = key == 'q' || key == 'Q' ? 60 : key == 'w' || key == 'W' ? 300 : key == 'e' || key == 'E' ? 600 :
                            key == 't' || key == 'T' ? 1500 : key == 'y' || key == 'Y' ? 3600 : 0;
          if (preset) { typedDigits = ""; setCountdownTo(preset); startCountdown(); }
        }
      }
    }
    clearScreen();
    drawBackgroundGrid(STATUS_BAR_HEIGHT + 13, CONTENT_BOTTOM);
    if (activeTab == 0) drawStatusBar("STOPWATCH");
    else drawStatusBar("TIMERS");
    drawTabRow(tabNames, 2, activeTab);
    if (activeTab == 0) drawStopwatchTab(); else drawCountdownTab(typedDigits);
    presentFrame();
    waitForNextFrame();   // paces to ~25 ms a frame instead of a fixed delay after it
  }
}
