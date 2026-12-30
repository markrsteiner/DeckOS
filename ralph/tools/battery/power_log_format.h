// =====================================================================
//  The row layout of /deckos/power-log.csv (pure C++, PC-tested in ralph/tests/test_power_log.cpp). power_monitor.h fills in a
//  PowerLogRow from the device; this file only turns it into a safe CSV line.
// =====================================================================
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>

struct PowerLogRow {
  uint32_t uptimeSeconds = 0;
  char clockText[20] = "";
  int batteryMillivolts = 0, batteryPercent = 0, charging = 0;
  char display[4] = "";        // ON, DIM or OFF
  char screen[40] = "";        // the screen or app that was open
  int cpuMegahertz = 0;
  int busyCore0 = -1, busyCore1 = -1;   // percent over the window; -1 = unknown
  int loopsPerSecond = 0;
  char topTask[16] = "";               // the busiest task that is not an idle task in the window ("loopTask", "wifi", "tiT" ...)
  int topTaskPercent = 0;              // its share of one core's time over the window
  int wifiConnected = 0, wifiSignalDbm = 0;
  char wifiPowerSave[8] = "";  // none, min, max or n/a
  uint32_t freeHeapKilobytes = 0, lowestHeapKilobytes = 0;
  int chipTemperatureTenths = 0;
};

static inline const char* powerLogHeader() {
  return "uptime_s,clock,battery_mv,percent,charging,display,screen,cpu_mhz,busy_core0,busy_core1,frames_per_s,wifi,rssi_dbm,wifi_ps,heap_free_k,heap_low_k,chip_temp_c,top_task,event";
}

// How busy a core was: 100 minus the share of the window its idle task ran. Always 0 to 100.
static inline int powerBusyPercent(uint32_t idleMicros, uint32_t windowMicros) {
  if (windowMicros == 0) return 0;
  if (idleMicros >= windowMicros) return 0;
  return 100 - (int)((uint64_t)idleMicros * 100 / windowMicros);
}

// A text field that can't break the CSV: commas and line breaks become spaces.
static inline void powerCopyCsvSafe(char* out, size_t capacity, const char* text) {
  size_t length = 0;
  for (; text[length] && length + 1 < capacity; ++length) out[length] = (text[length] == ',' || text[length] == '\n' || text[length] == '\r') ? ' ' : text[length];
  out[length] = 0;
}

static inline void powerFormatRow(const PowerLogRow& row, const char* event, char* out, size_t capacity) {
  char screen[sizeof(row.screen)], clockText[sizeof(row.clockText)], eventText[16], taskText[sizeof(row.topTask)];
  powerCopyCsvSafe(screen, sizeof(screen), row.screen);
  powerCopyCsvSafe(clockText, sizeof(clockText), row.clockText);
  powerCopyCsvSafe(eventText, sizeof(eventText), event ? event : "");
  powerCopyCsvSafe(taskText, sizeof(taskText), row.topTask[0] ? row.topTask : "-");
  int temperatureWhole = row.chipTemperatureTenths / 10, temperatureTenth = row.chipTemperatureTenths % 10;
  if (temperatureTenth < 0) temperatureTenth = -temperatureTenth;
  snprintf(out, capacity, "%lu,%s,%d,%d,%d,%s,%s,%d,%d,%d,%d,%d,%d,%s,%lu,%lu,%d.%d,%s:%d,%s",
           (unsigned long)row.uptimeSeconds, clockText, row.batteryMillivolts, row.batteryPercent, row.charging, row.display, screen,
           row.cpuMegahertz, row.busyCore0, row.busyCore1, row.loopsPerSecond, row.wifiConnected, row.wifiSignalDbm, row.wifiPowerSave,
           (unsigned long)row.freeHeapKilobytes, (unsigned long)row.lowestHeapKilobytes, temperatureWhole, temperatureTenth, taskText, row.topTaskPercent, eventText);
}
