// =====================================================================
//  DeckOS log: one small queue for every app, written to USB serial and
//  to /deckos/radio-log.txt on the SD card.
//
//  Lines look like "  123s E PAGER subscribe failed (14)":
//    seconds since boot, level letter (E/W/I/D), a short tag, the message.
//  Any task can log (audio, BLE, Wi-Fi callbacks): logging only copies into
//  a fixed RAM queue. The SD card is written later by flushLogToSd(), from
//  the screen loop. No String, no malloc per line.
// =====================================================================
#pragma once
#include "website_name.h"
#include <Arduino.h>
#include <SD.h>
#include <stdarg.h>
#include <esp_log.h>

enum LogLevel : uint8_t { LEVEL_DEBUG = 0, LEVEL_INFO = 1, LEVEL_WARN = 2, LEVEL_ERROR = 3 };
static const char LOG_LEVEL_LETTERS[] = { 'D', 'I', 'W', 'E' };   // DEBUG, INFO, WARN, ERROR

// DEBUG lines are skipped unless this is on (off by default, it's chatty).
volatile bool debugLoggingEnabled = false;

const char* RADIO_LOG_FILE = "/deckos/radio-log.txt";
static const int LOG_QUEUE_LINES = 24;
static const int LOG_LINE_LENGTH = 100;
char logQueue[LOG_QUEUE_LINES][LOG_LINE_LENGTH];
volatile int logQueueHead = 0, logQueueTail = 0;
portMUX_TYPE logQueueLock = portMUX_INITIALIZER_UNLOCKED;

extern bool sdCardMounted;   // core.h

// Lines queued at boot wait for the SD card check, so they land in the SD log
// and not only on USB serial. mountSdCard() clears this; after 10 s it no longer
// matters (the queue would rather go out to serial than overflow).
volatile bool logHeldForSdCard = true;

// The last few free slots only take ERROR lines, so a burst of chatter can't
// push out the one line that explains a failure.
static const int LOG_SLOTS_KEPT_FOR_ERRORS = 4;
volatile uint32_t droppedLogLineCount = 0;    // reported (and reset) by the next flush
volatile bool errorLineWaiting = false;
volatile uint32_t systemLinesSkippedForStack = 0;   // IDF lines not copied because the task that logged had little stack       // an ERROR line is queued: flush on the next serviceLog()

// Adds one finished line to the queue, or counts it as dropped when there's no room.
void pushLogLine(LogLevel level, const char* tag, const char* message) {
  char formattedLine[LOG_LINE_LENGTH];   // format outside the lock: the lock holds off interrupts
  snprintf(formattedLine, sizeof(formattedLine), "%5lus %c %s %s", (unsigned long)(millis() / 1000),
           LOG_LEVEL_LETTERS[level], tag, message);
  portENTER_CRITICAL(&logQueueLock);
  int linesWaiting = (logQueueHead - logQueueTail + LOG_QUEUE_LINES) % LOG_QUEUE_LINES;
  int freeSlots = LOG_QUEUE_LINES - 1 - linesWaiting;
  bool hasRoom = level == LEVEL_ERROR ? freeSlots > 0 : freeSlots > LOG_SLOTS_KEPT_FOR_ERRORS;
  if (hasRoom) {
    memcpy(logQueue[logQueueHead], formattedLine, sizeof(formattedLine));
    logQueueHead = (logQueueHead + 1) % LOG_QUEUE_LINES;
    if (level == LEVEL_ERROR) errorLineWaiting = true;   // serviceLog() writes it out right away
  } else {
    droppedLogLineCount++;
  }
  portEXIT_CRITICAL(&logQueueLock);
}

// printf-style logging: logf(LEVEL_ERROR, "PAGER", "subscribe failed (%d)", status);
// Never log anything private: no passwords, links (use WebsiteName), Wi-Fi names or addresses, places, calendar events,
// messages or note names. run_tests.py checks every call (log_keeps_secrets).
void logf(LogLevel level, const char* tag, const char* format, ...) __attribute__((format(printf, 3, 4)));
void logf(LogLevel level, const char* tag, const char* format, ...) {
  if (level == LEVEL_DEBUG && !debugLoggingEnabled) return;
  char message[LOG_LINE_LENGTH];
  va_list arguments;
  va_start(arguments, format);
  vsnprintf(message, sizeof(message), format, arguments);
  va_end(arguments);
  pushLogLine(level, tag, message);
}

// The older call used all over DeckOS: logs as INFO with no particular tag.
void queueLogLine(const char* text) { pushLogLine(LEVEL_INFO, "-", text); }

String memorySnapshot() {
  return "MEM free " + String(ESP.getFreeHeap() / 1024) + "K, biggest block " + String(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) / 1024) + "K";
}
void queueMemoryLine() {
  logf(LEVEL_INFO, "MEM", "free %luK, biggest block %luK", (unsigned long)(ESP.getFreeHeap() / 1024),
       (unsigned long)(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) / 1024));
}

// Also copies every line to the USB serial port, so a computer on the cable
// (monitor.bat) sees the same log live, SD card or not.
void flushLogToSd() {
  if (logHeldForSdCard && millis() < 10000) return;
  if (logQueueTail == logQueueHead && droppedLogLineCount == 0) return;
  File logFile;
  if (sdCardMounted) {
    static bool rotatedThisBoot = false;
    if (!rotatedThisBoot) {  // fresh log every boot; the last boot's log is kept as radio-log-previous.txt
      rotatedThisBoot = true;
      if (SD.exists(RADIO_LOG_FILE)) {
        SD.remove("/deckos/radio-log-previous.txt");
        SD.rename(RADIO_LOG_FILE, "/deckos/radio-log-previous.txt");
      }
    }
    logFile = SD.open(RADIO_LOG_FILE, FILE_APPEND);
  }
  while (logQueueTail != logQueueHead) {
    // the one place in DeckOS that writes to USB serial directly (apps log through logf)
    Serial.write((const uint8_t*)logQueue[logQueueTail], strlen(logQueue[logQueueTail]));
    Serial.write((const uint8_t*)"\r\n", 2);
    if (logFile) logFile.println(logQueue[logQueueTail]);
    logQueueTail = (logQueueTail + 1) % LOG_QUEUE_LINES;
  }
  // Say so when lines were lost, so a gap in the log is never silent.
  portENTER_CRITICAL(&logQueueLock);
  uint32_t droppedSinceLastFlush = droppedLogLineCount;
  droppedLogLineCount = 0;
  uint32_t skippedForStack = systemLinesSkippedForStack;
  systemLinesSkippedForStack = 0;
  portEXIT_CRITICAL(&logQueueLock);
  if (droppedSinceLastFlush) {
    char droppedLine[LOG_LINE_LENGTH];
    snprintf(droppedLine, sizeof(droppedLine), "%5lus W LOG dropped %lu lines (queue full; ERROR lines are kept)",
             (unsigned long)(millis() / 1000), (unsigned long)droppedSinceLastFlush);
    Serial.write((const uint8_t*)droppedLine, strlen(droppedLine));
    Serial.write((const uint8_t*)"\r\n", 2);
    if (logFile) logFile.println(droppedLine);
  }
  if (skippedForStack) {
    char skippedLine[LOG_LINE_LENGTH];
    snprintf(skippedLine, sizeof(skippedLine), "%5lus W LOG %lu system lines skipped (small task stack)", (unsigned long)(millis() / 1000),
             (unsigned long)skippedForStack);
    Serial.write((const uint8_t*)skippedLine, strlen(skippedLine));
    Serial.write((const uint8_t*)"\r\n", 2);
    if (logFile) logFile.println(skippedLine);
  }
  if (logFile) logFile.close();
}

// Called from the one path every screen runs: the key reader in core.h
// (readEditorKeyRaw, used by readNavigationKey and every "press a key" wait).
// Writes the queue out about once a second, and right away after an ERROR.
// Always runs on the screen task, so the SD card is never touched from audio,
// BLE or Wi-Fi tasks.
// Heap watchdog: every 10 s, one MEM line only when the free heap or the
// biggest free block moved by more than 4 KB since the last one, and a
// warning when the biggest block gets small (MP3 + TLS need big blocks).
static const uint32_t HEAP_CHECK_INTERVAL_MS = 10000;
static const uint32_t HEAP_CHANGE_WORTH_LOGGING = 4 * 1024;
static const uint32_t HEAP_BIGGEST_BLOCK_LOW = 20 * 1024;

void watchHeap() {
  static uint32_t lastCheckMs = 0, lastLowWarningMs = 0;
  static uint32_t loggedFreeBytes = 0, loggedBiggestBlock = 0;
  uint32_t now = millis();
  if (now - lastCheckMs < HEAP_CHECK_INTERVAL_MS) return;
  lastCheckMs = now;
  uint32_t freeBytes = ESP.getFreeHeap();
  uint32_t biggestBlock = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
  auto movedALot = [](uint32_t a, uint32_t b) { return (a > b ? a - b : b - a) > HEAP_CHANGE_WORTH_LOGGING; };
  if (movedALot(freeBytes, loggedFreeBytes) || movedALot(biggestBlock, loggedBiggestBlock)) {
    logf(LEVEL_INFO, "MEM", "free %luK (%+ldK), biggest block %luK (%+ldK), lowest ever %luK", (unsigned long)(freeBytes / 1024),
         ((long)freeBytes - (long)loggedFreeBytes) / 1024, (unsigned long)(biggestBlock / 1024), ((long)biggestBlock - (long)loggedBiggestBlock) / 1024,
         (unsigned long)(esp_get_minimum_free_heap_size() / 1024));
    loggedFreeBytes = freeBytes; loggedBiggestBlock = biggestBlock;
  }
  if (biggestBlock < HEAP_BIGGEST_BLOCK_LOW && (lastLowWarningMs == 0 || now - lastLowWarningMs > 60000)) {
    lastLowWarningMs = now;
    logf(LEVEL_WARN, "MEM", "low: biggest free block %luK (free %luK). MP3 decoder or https may fail now", (unsigned long)(biggestBlock / 1024),
         (unsigned long)(freeBytes / 1024));
  }
}

// Stack watchdog: tasks register here; once a minute each one's smallest-ever
// free stack ("high water mark", in bytes on ESP-IDF) is logged when it moved by
// 256+ bytes, and WARN under 512 bytes. A task must unregister before it's deleted.
struct WatchedTask { TaskHandle_t handle; const char* name; uint32_t stackBytes; uint32_t loggedHeadroom; };
static const int WATCHED_TASK_SLOTS = 4;
WatchedTask watchedTasks[WATCHED_TASK_SLOTS] = {};
portMUX_TYPE watchedTasksLock = portMUX_INITIALIZER_UNLOCKED;

void watchTaskStack(TaskHandle_t handle, const char* name, uint32_t stackBytes) {
  portENTER_CRITICAL(&watchedTasksLock);
  for (auto& slot : watchedTasks) if (!slot.handle) { slot = { handle, name, stackBytes, 0 }; break; }
  portEXIT_CRITICAL(&watchedTasksLock);
}
void stopWatchingTaskStack(TaskHandle_t handle) {
  portENTER_CRITICAL(&watchedTasksLock);
  for (auto& slot : watchedTasks) if (slot.handle == handle) slot = {};
  portEXIT_CRITICAL(&watchedTasksLock);
}
void watchTaskStacks() {
  static uint32_t lastCheckMs = 0;
  if (millis() - lastCheckMs < 60000) return;
  lastCheckMs = millis();
  for (auto& slot : watchedTasks) {
    portENTER_CRITICAL(&watchedTasksLock);
    WatchedTask task = slot;
    portEXIT_CRITICAL(&watchedTasksLock);
    if (!task.handle) continue;
    uint32_t headroom = uxTaskGetStackHighWaterMark(task.handle);
    if (headroom < 512) logf(LEVEL_WARN, "STACK", "%s: only %lu of %lu bytes never used", task.name, (unsigned long)headroom, (unsigned long)task.stackBytes);
    else if (task.loggedHeadroom == 0 || (task.loggedHeadroom > headroom ? task.loggedHeadroom - headroom : headroom - task.loggedHeadroom) >= 256)
      logf(LEVEL_INFO, "STACK", "%s: %lu of %lu bytes never used", task.name, (unsigned long)headroom, (unsigned long)task.stackBytes);
    else continue;
    portENTER_CRITICAL(&watchedTasksLock);
    if (slot.handle == task.handle) slot.loggedHeadroom = headroom;
    portEXIT_CRITICAL(&watchedTasksLock);
  }
}

void serviceLog() {
  watchHeap();
  watchTaskStacks();
  static uint32_t lastFlushMs = 0;
  uint32_t now = millis();
  if (!errorLineWaiting && now - lastFlushMs < 1000) return;
  lastFlushMs = now;
  errorLineWaiting = false;
  flushLogToSd();
}

// ---------------------------------------------------------------- ESP-IDF's own messages
// NimBLE, Wi-Fi, I2S, TLS and the other IDF parts log with ESP_LOGE/W. Those
// go to UART0, which the USB cable (monitor.bat) never sees and the SD log
// never got. This hook copies each WARN/ERROR line into the DeckOS queue
// (tag "IDF") and still hands every line to the original printer.
// Notes: the IDF libraries in core 3.3.7 are built with CONFIG_LOG_MAXIMUM_LEVEL=1,
// so in practice only their ERROR lines exist. The hook runs on whichever task
// logged (BLE host, Wi-Fi, audio): it only formats into the stack and copies
// into the queue, never touches the SD card, never blocks.
static vprintf_like_t originalSystemLogPrinter = nullptr;

int captureSystemLogLine(const char* format, va_list arguments) {
  // IDF's format strings start with the level letter ("E (%lu) %s: ..."), so
  // INFO/DEBUG lines are passed straight on without formatting them here. This
  // hook runs on whatever task logged, some with small stacks (sys_evt has 2 KB).
  bool worthKeeping = format && (format[0] == 'E' || format[0] == 'W') && format[1] == ' ';
  // Formatting here costs ~1 KB of the CALLING task's stack. Some IDF/M5 tasks are small (M5's spk_task overflowed and
  // crashed on an I2S error line), so on a task with under 1.5 KB of stack left, only count the line.
  if (worthKeeping && uxTaskGetStackHighWaterMark(nullptr) < 1536) { systemLinesSkippedForStack++; worthKeeping = false; }
  if (!worthKeeping) return originalSystemLogPrinter ? originalSystemLogPrinter(format, arguments) : vprintf(format, arguments);
  va_list argumentsForOriginal;
  va_copy(argumentsForOriginal, arguments);
  char systemLine[LOG_LINE_LENGTH];
  int length = vsnprintf(systemLine, sizeof(systemLine), format, arguments);
  size_t textLength = strnlen(systemLine, sizeof(systemLine));
  while (textLength && (systemLine[textLength - 1] == '\n' || systemLine[textLength - 1] == '\r')) systemLine[--textLength] = 0;
  // skip "E (12345) " -- DeckOS puts its own time stamp in front
  const char* text = systemLine + 2;
  if (*text == '(') { const char* closing = strchr(text, ')'); if (closing) text = closing + 1; }
  while (*text == ' ') text++;
  pushLogLine(format[0] == 'E' ? LEVEL_ERROR : LEVEL_WARN, "IDF", text);
  int printed = originalSystemLogPrinter ? originalSystemLogPrinter(format, argumentsForOriginal) : length;
  va_end(argumentsForOriginal);
  return printed;
}

// Call once at boot, before Wi-Fi/BLE/audio start.
void installSystemLogCapture() {
  if (originalSystemLogPrinter) return;
  originalSystemLogPrinter = esp_log_set_vprintf(captureSystemLogLine);
  esp_log_level_set("*", ESP_LOG_WARN);   // let WARN through where a component was built with it
}
