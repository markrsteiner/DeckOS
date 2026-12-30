// Days until the next occurrence of dates saved on the SD card.
#pragma once
#include "core.h"
#include "countdowns.h"
#include <algorithm>

constexpr const char* COUNTDOWN_FILE = "/deckos/countdowns.txt";
constexpr const char* COUNTDOWN_TEMP_FILE = "/deckos/countdowns.tmp";
constexpr const char* COUNTDOWN_BACKUP_FILE = "/deckos/countdowns.bak";
constexpr size_t MAX_COUNTDOWN_FILE_BYTES = 16 * 1024;

bool readCountdownList(std::vector<CountdownEntry>& entries, std::vector<String>& otherLines) {
  if (!recoverSdReplacement(COUNTDOWN_FILE, COUNTDOWN_BACKUP_FILE)) return false;
  if (!SD.exists(COUNTDOWN_FILE)) return true;
  File file = SD.open(COUNTDOWN_FILE, FILE_READ);
  if (!file || file.size() > MAX_COUNTDOWN_FILE_BYTES) return false;
  while (file.available()) {
    serviceBackgroundTasks();
    String line = file.readStringUntil('\n');
    if (line.endsWith("\r")) line.remove(line.length() - 1);
    CountdownEntry entry = {};
    if (parseCountdownLine(line.c_str(), entry)) entries.push_back(entry);
    else otherLines.push_back(line);
  }
  return true;
}

bool saveCountdownList(const std::vector<CountdownEntry>& entries, const std::vector<String>& otherLines) {
  CardSave save(COUNTDOWN_FILE, COUNTDOWN_TEMP_FILE, COUNTDOWN_BACKUP_FILE);
  size_t bytes = 0;
  for (const String& line : otherLines) bytes += save.print(line) + save.print('\n');
  for (const CountdownEntry& entry : entries) {
    char line[64];
    formatCountdownLine(entry, line, sizeof(line));
    bytes += save.print(line) + save.print('\n');
  }
  return bytes <= MAX_COUNTDOWN_FILE_BYTES && save.finish();
}

void showCountdownError(const char* message) {
  clearScreen();
  drawStatusBar("DAYS UNTIL");
  drawMessagePanel("DATE PROBLEM", message, "Press any key", true);
  presentFrame();
  do { M5Cardputer.update(); delay(20); } while (!readNavigationKey().any);
}

void sortCountdowns(std::vector<CountdownEntry>& entries, CalendarDate today, bool clockKnown) {
  std::sort(entries.begin(), entries.end(), [&](const CountdownEntry& left, const CountdownEntry& right) {
    int leftDays = clockKnown ? daysUntil(left, today) : dayNumber(left.date);
    int rightDays = clockKnown ? daysUntil(right, today) : dayNumber(right.date);
    if (clockKnown && (leftDays < 0) != (rightDays < 0)) return leftDays >= 0;
    if (leftDays == rightDays) return strcmp(left.name, right.name) < 0;
    return clockKnown && leftDays < 0 ? leftDays > rightDays : leftDays < rightDays;
  });
}

int findCountdown(const std::vector<CountdownEntry>& entries, const CountdownEntry& selected, int fallback) {
  for (size_t index = 0; index < entries.size(); ++index) {
    const CountdownEntry& entry = entries[index];
    if (dayNumber(entry.date) == dayNumber(selected.date) && entry.yearly == selected.yearly &&
        strcmp(entry.name, selected.name) == 0) return index;
  }
  return constrain(fallback, 0, max(0, (int)entries.size() - 1));
}

void drawCountdownsScreen(const std::vector<CountdownEntry>& entries, int selectedIndex, CalendarDate today, bool clockKnown) {
  clearScreen();
  drawStatusBar("DAYS UNTIL");
  if (entries.empty()) {
    drawMessagePanel("NO DATES YET", "Press N to add a date", "", false);
    drawHintBar("N new date  DEL back");
    return;
  }
  const CountdownEntry& selected = entries[selectedIndex];
  CalendarDate shownDate = clockKnown ? nextOccurrence(selected, today) : selected.date;
  char dateLine[30], remaining[26];
  snprintf(dateLine, sizeof(dateLine), "%04d-%02d-%02d%s", shownDate.year, shownDate.month, shownDate.day, selected.yearly ? "  Yearly" : "");
  if (!clockKnown) snprintf(remaining, sizeof(remaining), "Clock not set");
  else {
    int days = daysUntil(selected, today);
    if (!days) snprintf(remaining, sizeof(remaining), "Today");
    else if (days == 1) snprintf(remaining, sizeof(remaining), "1 day");
    else if (days == -1) snprintf(remaining, sizeof(remaining), "1 day ago");
    else snprintf(remaining, sizeof(remaining), "%d days%s", abs(days), days < 0 ? " ago" : "");
  }
  screenCanvas.fillRoundRect(6, 19, SCREEN_WIDTH - 12, 57, 5, theme.dark);
  screenCanvas.drawRoundRect(6, 19, SCREEN_WIDTH - 12, 57, 5, theme.dim);
  screenCanvas.fillRoundRect(14, 20, SCREEN_WIDTH - 28, 2, 1, clockKnown ? theme.accent : theme.alert);
  static TextScroll nameScroll;
  screenCanvas.setFont(FONT_BODY);
  screenCanvas.setTextColor(theme.info);
  drawScrollingText(selected.name, 12, 23, SCREEN_WIDTH - 24, 14, nameScroll);
  drawBigNumber(remaining, SCREEN_WIDTH / 2, 50, SCREEN_WIDTH - 24, 26, clockKnown ? theme.bright : theme.alert);
  screenCanvas.setFont(FONT_SMALL);
  screenCanvas.setTextDatum(middle_center);
  screenCanvas.setTextColor(theme.accent);
  screenCanvas.drawString(dateLine, SCREEN_WIDTH / 2, 69);

  constexpr int listTop = 79, rowHeight = 14, visibleRows = 3;
  int firstIndex = constrain(selectedIndex - 1, 0, max(0, (int)entries.size() - visibleRows));
  beginListRows(listTop, rowHeight, selectedIndex - firstIndex);
  for (int row = 0; row < visibleRows && row + firstIndex < (int)entries.size(); ++row) {
    int index = row + firstIndex;
    const CountdownEntry& entry = entries[index];
    CalendarDate date = clockKnown ? nextOccurrence(entry, today) : entry.date;
    char shortDate[14];
    snprintf(shortDate, sizeof(shortDate), "%02d-%02d", date.month, date.day);
    drawListRow(listTop + row * rowHeight, rowHeight, index == selectedIndex, entry.name, shortDate, theme.normal, theme.info, 48);
  }
  drawScrollbar(listTop, visibleRows * rowHeight, firstIndex, visibleRows, (int)entries.size());
  drawHintBarPages(";. select  N new  Y yearly", "D delete  DEL back");
}

void runCountdownsApp() {
  if (!requireSdCard("DAYS UNTIL")) return;
  std::vector<CountdownEntry> entries;
  std::vector<String> otherLines;
  if (!readCountdownList(entries, otherLines)) { showCountdownError("Couldn't open dates"); return; }
  static CountdownEntry lastSelection = {};
  CalendarDate today = {};
  bool clockKnown = false;
  int selectedIndex = 0;
  uint32_t lastClockCheck = millis() - 1000;
  bool needsSort = true;
  CountdownEntry selection = lastSelection;
  for (;;) {
    if (millis() - lastClockCheck >= 1000) {
      lastClockCheck = millis();
      struct tm localTime;
      bool knownNow = readLocalTime(localTime);
      CalendarDate newDate = knownNow ? CalendarDate{ localTime.tm_year + 1900, localTime.tm_mon + 1, localTime.tm_mday } : CalendarDate{};
      if (clockKnown != knownNow || (knownNow && dayNumber(today) != dayNumber(newDate))) {
        clockKnown = knownNow;
        today = newDate;
        needsSort = true;
      }
    }
    if (needsSort) {
      sortCountdowns(entries, today, clockKnown);
      selectedIndex = findCountdown(entries, selection, selectedIndex);
      needsSort = false;
    }
    M5Cardputer.update();
    serviceNetwork();
    KeyPress key = readNavigationKey();
    if (key.back) break;
    selectedIndex = stepListSelection(selectedIndex, (int)entries.size(), key, true);
    char character = tolower((unsigned char)key.typedCharacter);
    if (character == 'n') {
      String name, dateText;
      if (promptForText("NEW DATE", "Name:", name, 39, false)) {
        name.trim();
        if (!name.length() || name.indexOf('|') >= 0) showCountdownError("Use a name without |");
        else if (promptForText("NEW DATE", "Date (YYYY-MM-DD):", dateText, 10, false)) {
          CountdownEntry entry = {};
          if (!parseIsoDate(dateText.c_str(), entry.date)) showCountdownError("Use YYYY-MM-DD");
          else {
            snprintf(entry.name, sizeof(entry.name), "%s", name.c_str());
            entries.push_back(entry);
            if (saveCountdownList(entries, otherLines)) { selection = entry; needsSort = true; }
            else { entries.pop_back(); showCountdownError("Couldn't save dates"); }
          }
        }
      }
    } else if (character == 'y' && !entries.empty()) {
      CountdownEntry& entry = entries[selectedIndex];
      entry.yearly = !entry.yearly;
      if (saveCountdownList(entries, otherLines)) { selection = entry; needsSort = true; }
      else { entry.yearly = !entry.yearly; showCountdownError("Couldn't save dates"); }
    } else if (character == 'd' && !entries.empty() && askYesNo("DAYS UNTIL", String("Delete ") + entries[selectedIndex].name + "?")) {
      CountdownEntry removed = entries[selectedIndex];
      entries.erase(entries.begin() + selectedIndex);
      if (!saveCountdownList(entries, otherLines)) {
        entries.insert(entries.begin() + selectedIndex, removed);
        showCountdownError("Couldn't save dates");
      }
      selectedIndex = min(selectedIndex, max(0, (int)entries.size() - 1));
    }
    if (!needsSort && !entries.empty()) selection = entries[selectedIndex];
    if (needsSort) continue;
    drawCountdownsScreen(entries, selectedIndex, today, clockKnown);
    presentFrame();
    waitForNextFrame();
  }
  lastSelection = entries.empty() ? CountdownEntry{} : entries[selectedIndex];
}
