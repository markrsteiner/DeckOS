// =====================================================================
//  Serial test port: lets the PC run self-tests on the real Cardputer.
//  ralph/tools/device_test.ps1 sends one command per line over USB, e.g.
//    deckos:ping
//  and DeckOS answers with exactly one line starting with "RESULT":
//    RESULT ping PASS build=Nov 28 2026 00:10:00 free=148K biggest=103K
//  Commands are read from the screen task (serviceLog), so a self-test may
//  take its time; nothing here runs in an interrupt or another task.
//  Other parts of DeckOS add their own tests with registerSerialCommand().
//
//  The normal build answers only "ping" and "mem". Commands that press keys, send screenshots or read the log exist only in a
//  test build ("build.bat test", which defines DECKOS_TEST_BUILD): anyone with a cable could use them. Never share a test build.
// =====================================================================
#pragma once
#include <Arduino.h>

#ifdef DECKOS_TEST_BUILD
#define DECKOS_BUILD_KIND "test"
#else
#define DECKOS_BUILD_KIND "normal"
#endif

typedef void (*SerialCommandHandler)(const char* arguments);
struct SerialCommand { const char* name; SerialCommandHandler handler; };
// On the heap (allocated by the first registration), not static RAM: 64 slots = 512 bytes. Keep it larger than the number of
// commands: one that doesn't fit is dropped.
static const int MAX_SERIAL_COMMANDS = 64;
SerialCommand* serialCommands = nullptr;
int serialCommandCount = 0;
// The running test's name: the command plus its arguments, spaces as underscores ("selftest_stream_KEXP_90.3").
// Handlers report with reportSerialResult(currentSerialTestName(), ...), so the PC can tell runs apart.
char serialTestName[96] = "";
const char* currentSerialTestName() { return serialTestName; }

void registerSerialCommand(const char* name, SerialCommandHandler handler) {
  if (!serialCommands) serialCommands = (SerialCommand*)calloc(MAX_SERIAL_COMMANDS, sizeof(SerialCommand));
  if (serialCommands && serialCommandCount < MAX_SERIAL_COMMANDS) serialCommands[serialCommandCount++] = { name, handler };
  else logf(LEVEL_ERROR, "SERIAL", "no room for test command \"%s\" (%d slots)", name, MAX_SERIAL_COMMANDS);
}

// One result line, straight to USB (not through the log queue, so the PC sees it at once), and into the log too.
void reportSerialResult(const char* testName, bool passed, const char* format, ...) __attribute__((format(printf, 3, 4)));
void reportSerialResult(const char* testName, bool passed, const char* format, ...) {
  char details[256];
  va_list arguments;
  va_start(arguments, format);
  vsnprintf(details, sizeof(details), format, arguments);
  va_end(arguments);
  char line[300];
  snprintf(line, sizeof(line), "RESULT %s %s %s\r\n", testName, passed ? "PASS" : "FAIL", details);
  Serial.write((const uint8_t*)line, strlen(line));   // no Serial.flush(): with a 0 ms TX timeout it can drop what's pending
  logf(passed ? LEVEL_INFO : LEVEL_ERROR, "TEST", "%s %s %s", testName, passed ? "PASS" : "FAIL", details);
}

void handlePingCommand(const char* arguments) {
  reportSerialResult(currentSerialTestName(), true, "build=%s %s kind=%s free=%luK biggest=%luK", __DATE__, __TIME__, DECKOS_BUILD_KIND, (unsigned long)(ESP.getFreeHeap() / 1024),
                     (unsigned long)(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) / 1024));
}

void handleMemoryCommand(const char* arguments) {
  reportSerialResult(currentSerialTestName(), true, "free=%lu biggest=%lu lowest=%lu", (unsigned long)ESP.getFreeHeap(),
                     (unsigned long)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT), (unsigned long)esp_get_minimum_free_heap_size());
}

// Reads whatever arrived; runs a command when a whole line is in. Lines look like "deckos:<name> <arguments>".
// A command that answers later (deckos:expect): checked every time the UI polls keys, so the screens keep running while
// the PC waits. The check returns true when its condition holds; at the deadline it's reported as a FAIL.
using SerialWaitCheck = bool (*)(char* details, size_t capacity);
SerialWaitCheck pendingSerialWait = nullptr;
uint32_t pendingSerialWaitDeadlineMs = 0, pendingSerialWaitStartMs = 0;
char pendingSerialWaitName[sizeof(serialTestName)] = "";

void startSerialWait(SerialWaitCheck check, uint32_t timeoutMs) {
  pendingSerialWait = check;
  pendingSerialWaitStartMs = millis();
  pendingSerialWaitDeadlineMs = pendingSerialWaitStartMs + timeoutMs;
  snprintf(pendingSerialWaitName, sizeof(pendingSerialWaitName), "%s", serialTestName);
}

void servicePendingSerialWait() {
  if (!pendingSerialWait) return;
  char details[160] = "";
  bool met = pendingSerialWait(details, sizeof(details));
  bool timedOut = (int32_t)(millis() - pendingSerialWaitDeadlineMs) >= 0;
  if (!met && !timedOut) return;
  pendingSerialWait = nullptr;
  reportSerialResult(pendingSerialWaitName, met, "after %lu ms: %s", (unsigned long)(millis() - pendingSerialWaitStartMs), details);
}

static uint32_t lastSerialCommandMs = 0;

void serviceSerialCommands() {
  servicePendingSerialWait();
  static char lineBuffer[96];
  static int lineLength = 0;
  static bool builtInsRegistered = false;
  if (!builtInsRegistered) {
    builtInsRegistered = true;
    registerSerialCommand("ping", handlePingCommand);
    registerSerialCommand("mem", handleMemoryCommand);
  }
  int budget = 64;   // don't let a flood of bytes stall the screen
  while (budget-- > 0 && Serial.available() > 0) {
    int received = Serial.read();
    if (received < 0) break;
    if (received == '\r') continue;
    if (received != '\n') {
      if (lineLength < (int)sizeof(lineBuffer) - 1) lineBuffer[lineLength++] = (char)received;
      continue;
    }
    lineBuffer[lineLength] = 0;
    lineLength = 0;
    if (strncmp(lineBuffer, "deckos:", 7) != 0) continue;
    lastSerialCommandMs = millis();   // a PC test in progress counts as someone being there: no idle deep sleep meanwhile
    char* commandName = lineBuffer + 7;
    char* arguments = strchr(commandName, ' ');
    if (arguments) *arguments++ = 0; else arguments = commandName + strlen(commandName);
    snprintf(serialTestName, sizeof(serialTestName), "%s%s%s", commandName, *arguments ? "_" : "", arguments);
    for (char* character = serialTestName; *character; ++character) if (*character == ' ') *character = '_';
    bool found = false;
    for (int index = 0; index < serialCommandCount; ++index) {
      if (strcmp(serialCommands[index].name, commandName) == 0) { serialCommands[index].handler(arguments); found = true; break; }
    }
    if (!found) reportSerialResult(currentSerialTestName(), false, "unknown command");
  }
}
