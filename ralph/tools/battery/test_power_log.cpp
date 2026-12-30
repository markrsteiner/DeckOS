// PC checks for the power log's CSV rows (DeckOS/power_log_format.h).
#include "power_log_format.h"
#include "test_support.h"
#include <string>

static int countCommas(const std::string& text) { int count = 0; for (char c : text) if (c == ',') ++count; return count; }

int main() {
  const int columns = countCommas(powerLogHeader()) + 1;
  PowerLogRow row;
  row.uptimeSeconds = 3600; snprintf(row.clockText, sizeof(row.clockText), "%s", "2026-12-18 07:05");
  row.batteryMillivolts = 3912; row.batteryPercent = 71; row.charging = 0; snprintf(row.display, sizeof(row.display), "%s", "OFF"); snprintf(row.screen, sizeof(row.screen), "%s", "MENU");
  row.cpuMegahertz = 240; row.busyCore0 = 37; row.busyCore1 = 4; row.loopsPerSecond = 15;
  row.wifiConnected = 1; row.wifiSignalDbm = -61; snprintf(row.wifiPowerSave, sizeof(row.wifiPowerSave), "%s", "none");
  row.freeHeapKilobytes = 158; row.lowestHeapKilobytes = 150; row.chipTemperatureTenths = 412;
  snprintf(row.topTask, sizeof(row.topTask), "%s", "loopTask"); row.topTaskPercent = 9;
  char line[200];
  powerFormatRow(row, "boot", line, sizeof(line));
  CHECK_EQUAL_TEXT(line, "3600,2026-12-18 07:05,3912,71,0,OFF,MENU,240,37,4,15,1,-61,none,158,150,41.2,loopTask:9,boot", "a normal row");
  CHECK_EQUAL_INT(countCommas(line) + 1, columns, "a row has as many columns as the header");

  // a screen title with a comma ("NOT THIS, BUT") must not add a column
  snprintf(row.screen, sizeof(row.screen), "%s", "NOT THIS, BUT");
  powerFormatRow(row, "", line, sizeof(line));
  CHECK_EQUAL_INT(countCommas(line) + 1, columns, "a comma in the screen title doesn't add a column");
  CHECK(std::string(line).find("NOT THIS  BUT") != std::string::npos, "the comma became a space");

  // unknown load, negative temperature, no event
  row.busyCore0 = row.busyCore1 = -1; row.chipTemperatureTenths = -25;
  powerFormatRow(row, nullptr, line, sizeof(line));
  CHECK(std::string(line).find(",-1,-1,") != std::string::npos, "unknown CPU load is -1");
  CHECK(std::string(line).find(",-2.5,") != std::string::npos, "negative temperature");
  CHECK_EQUAL_INT(countCommas(line) + 1, columns, "still the right number of columns");

  // a long event name is cut, not overflowed
  powerFormatRow(row, "this event name is much too long", line, sizeof(line));
  CHECK_EQUAL_INT(countCommas(line) + 1, columns, "a long event doesn't add columns");

  // busy percent
  CHECK_EQUAL_INT(powerBusyPercent(0, 1000000), 100, "never idle = 100% busy");
  CHECK_EQUAL_INT(powerBusyPercent(1000000, 1000000), 0, "always idle = 0% busy");
  CHECK_EQUAL_INT(powerBusyPercent(750000, 1000000), 25, "75% idle = 25% busy");
  CHECK_EQUAL_INT(powerBusyPercent(1200000, 1000000), 0, "idle time longer than the window is clamped");
  CHECK_EQUAL_INT(powerBusyPercent(5, 0), 0, "an empty window");

  // a tiny buffer still ends with a terminator
  char tiny[12];
  powerFormatRow(row, "boot", tiny, sizeof(tiny));
  CHECK(strlen(tiny) < sizeof(tiny), "a short buffer is terminated");
  return finishTests("power_log");
}
