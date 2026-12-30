// =====================================================================
//  NOTES: plain markdown (.md) notes saved to /deckos/notes on the SD card
// =====================================================================
#pragma once
#include "core.h"
#include "notes_font.h"
#include <algorithm>

struct NoteFileInfo {
  String fileName;      // "Grocery list.md"
  time_t lastWritten;
  size_t sizeBytes;
};

static const size_t NOTE_MAX_BYTES = 32 * 1024;

std::vector<NoteFileInfo> listNoteFiles() {
  std::vector<NoteFileInfo> notes;
  File folder = SD.open(NOTES_FOLDER);
  if (!folder || !folder.isDirectory()) return notes;
  for (File entry = folder.openNextFile(); entry; entry = folder.openNextFile()) {
    if (!entry.isDirectory()) {
      String name = entry.name();
      int slash = name.lastIndexOf('/');
      if (slash >= 0) name = name.substring(slash + 1);
      String lower = name; lower.toLowerCase();
      if (lower.endsWith(".md") && !name.startsWith(".")) notes.push_back({ name, entry.getLastWrite(), entry.size() });
    }
    entry.close();
  }
  folder.close();
  std::sort(notes.begin(), notes.end(), [](const NoteFileInfo& a, const NoteFileInfo& b) { return a.lastWritten > b.lastWritten; });
  return notes;
}

String noteTitleFromFileName(const String& fileName) {
  return fileName.endsWith(".md") || fileName.endsWith(".MD") ? fileName.substring(0, fileName.length() - 3) : fileName;
}

// Keep only characters that are safe in a FAT file name.
String makeSafeFileName(const String& title) {
  String safe = "";
  for (size_t index = 0; index < title.length(); ++index) {
    char c = title[index];
    if (isalnum((unsigned char)c) || c == ' ' || c == '-' || c == '_' || c == '(' || c == ')') safe += c;
  }
  safe.trim();
  if (safe.length() > 48) safe = safe.substring(0, 48);
  return safe;
}

String notePath(const String& fileName) { return String(NOTES_FOLDER) + "/" + fileName; }

bool loadNoteText(const String& fileName, String& text, String& errorMessage) {
  File noteFile = SD.open(notePath(fileName), FILE_READ);
  if (!noteFile) { errorMessage = "Couldn't open the file"; return false; }
  if (noteFile.size() > NOTE_MAX_BYTES) { noteFile.close(); errorMessage = "File is over 32 KB, too big to edit here"; return false; }
  text = noteFile.readString();
  noteFile.close();
  text.replace("\r\n", "\n");
  text.replace("\r", "\n");
  return true;
}

bool saveNoteText(const String& fileName, const String& text, String& errorMessage) {
  if (!sdCardReadyToSave()) { errorMessage = "SD card is missing"; return false; }
  if (saveCardFile(notePath(fileName), text.c_str(), text.length())) return true;
  errorMessage = "Save failed (card full?)";
  return false;
}

// ---------------------------------------------------------------- editor
struct VisualLine { int startIndex; int length; };

// The editor uses a fixed-width 8x8 font (notes_font.h) so the
// cursor math stays simple: 8 px per character, 10 px per line.
#define EDITOR_FONT (&NOTES_FONT)
static const int EDITOR_CHAR_WIDTH = 8;
static const int EDITOR_COLUMNS = 28;
static const int EDITOR_TOP = STATUS_BAR_HEIGHT + 3;
static const int EDITOR_LINE_HEIGHT = 10;
static const int EDITOR_ROWS = (CONTENT_BOTTOM - EDITOR_TOP) / EDITOR_LINE_HEIGHT;

// Soft-wrap the text into screen lines, breaking at spaces when it can.
void buildVisualLines(const String& text, std::vector<VisualLine>& lines) {
  lines.clear();
  int length = text.length();
  int lineStart = 0;
  while (lineStart <= length) {
    int newline = text.indexOf('\n', lineStart);
    int paragraphEnd = newline < 0 ? length : newline;
    int position = lineStart;
    if (position == paragraphEnd) lines.push_back({ position, 0 });
    while (position < paragraphEnd) {
      int remaining = paragraphEnd - position;
      if (remaining <= EDITOR_COLUMNS) { lines.push_back({ position, remaining }); position = paragraphEnd; break; }
      int breakAt = position + EDITOR_COLUMNS;
      int lastSpace = -1;
      for (int scan = breakAt; scan > position; --scan) if (text[scan] == ' ') { lastSpace = scan; break; }
      if (lastSpace > position) { lines.push_back({ position, lastSpace - position + 1 }); position = lastSpace + 1; }
      else { lines.push_back({ position, EDITOR_COLUMNS }); position += EDITOR_COLUMNS; }
    }
    if (newline < 0) break;
    lineStart = newline + 1;
    if (lineStart == length) { lines.push_back({ length, 0 }); break; }
  }
  if (lines.empty()) lines.push_back({ 0, 0 });
}

int visualLineOfCursor(const std::vector<VisualLine>& lines, int cursorIndex) {
  for (int line = lines.size() - 1; line >= 0; --line) if (cursorIndex >= lines[line].startIndex) return line;
  return 0;
}

int countWords(const String& text) {
  int words = 0; bool insideWord = false;
  for (size_t index = 0; index < text.length(); ++index) {
    bool isLetter = !isspace((unsigned char)text[index]);
    if (isLetter && !insideWord) words++;
    insideWord = isLetter;
  }
  return words;
}

void drawEditor(const String& fileName, const String& text, int cursorIndex, int firstVisibleLine, const std::vector<VisualLine>& lines, bool hasUnsavedChanges, const String& flashMessage) {
  clearScreen();
  String title = noteTitleFromFileName(fileName);
  if (hasUnsavedChanges) title += " *";
  drawStatusBar(title.c_str());
  // black text on white paper, no scanlines
  screenCanvas.fillRect(0, STATUS_BAR_HEIGHT, SCREEN_WIDTH, SCREEN_HEIGHT - STATUS_BAR_HEIGHT, SLOT_PAPER);
  screenCanvas.setFont(EDITOR_FONT);

  int cursorLine = visualLineOfCursor(lines, cursorIndex);
  // margin line, like a notebook
  screenCanvas.drawFastVLine(3, EDITOR_TOP, EDITOR_ROWS * EDITOR_LINE_HEIGHT, SLOT_ALERT);
  screenCanvas.setTextDatum(top_left);
  for (int row = 0; row < EDITOR_ROWS; ++row) {
    int lineIndex = firstVisibleLine + row;
    if (lineIndex >= (int)lines.size()) break;
    const VisualLine& line = lines[lineIndex];
    String lineText = text.substring(line.startIndex, line.startIndex + line.length);
    // markdown flavor: headings bright, bullet/quote lines normal, else normal
    bool paragraphStart = line.startIndex == 0 || text[line.startIndex - 1] == '\n';
    uint16_t color = SLOT_BLACK;
    int paragraphBegin = paragraphStart ? line.startIndex : text.lastIndexOf('\n', line.startIndex - 1) + 1;
    char firstCharacter = paragraphBegin < (int)text.length() ? text[paragraphBegin] : 0;
    char secondCharacter = paragraphBegin + 1 < (int)text.length() ? text[paragraphBegin + 1] : 0;
    if (firstCharacter == '#') color = SLOT_INK;                                                       // headings: navy
    else if ((firstCharacter == '-' || firstCharacter == '*') && secondCharacter == ' ') color = SLOT_BLACK;  // bullets
    else if (firstCharacter == '>') color = SLOT_DIM;                                                  // quotes
    (void)secondCharacter;
    screenCanvas.setTextColor(color);
    screenCanvas.drawString(lineText, 6, EDITOR_TOP + row * EDITOR_LINE_HEIGHT + 1);
    if (lineIndex == cursorLine) screenCanvas.fillRect(0, EDITOR_TOP + row * EDITOR_LINE_HEIGHT, 3, 10, SLOT_INK);
  }
  // blinking block cursor
  if ((millis() / 450) % 2 == 0 && cursorLine >= firstVisibleLine && cursorLine < firstVisibleLine + EDITOR_ROWS) {
    int column = cursorIndex - lines[cursorLine].startIndex;
    int cursorX = 6 + column * EDITOR_CHAR_WIDTH, cursorY = EDITOR_TOP + (cursorLine - firstVisibleLine) * EDITOR_LINE_HEIGHT;
    screenCanvas.fillRect(cursorX, cursorY + 9, EDITOR_CHAR_WIDTH, 2, SLOT_INK);
    screenCanvas.drawFastVLine(cursorX, cursorY, 10, SLOT_INK);
  }
  // footer
  int barTop = SCREEN_HEIGHT - HINT_BAR_HEIGHT;
  screenCanvas.fillRect(0, barTop, SCREEN_WIDTH, HINT_BAR_HEIGHT, SLOT_PAPER);
  screenCanvas.drawFastHLine(0, barTop - 1, SCREEN_WIDTH, SLOT_DIM);
  screenCanvas.setFont(FONT_SMALL);
  char positionText[20];
  snprintf(positionText, sizeof(positionText), "%dw", countWords(text));
  int footerCenterY = barTop + HINT_BAR_HEIGHT / 2;
  int footerTextWidth = SCREEN_WIDTH - 12 - screenCanvas.textWidth(positionText);
  screenCanvas.setTextDatum(middle_left);
  if (flashMessage.length()) {
    screenCanvas.setTextColor(flashMessage.startsWith("NOT") ? SLOT_ALERT : SLOT_INK);
    screenCanvas.drawString(fitTextToWidth(flashMessage, footerTextWidth), 3, footerCenterY);
  } else {
    screenCanvas.setTextColor(SLOT_DIM);
    screenCanvas.drawString(fitTextToWidth("ESC: save and close", footerTextWidth), 3, footerCenterY);
  }
  screenCanvas.setTextDatum(middle_right);
  screenCanvas.setTextColor(SLOT_INK);
  screenCanvas.drawString(positionText, SCREEN_WIDTH - 3, footerCenterY);
  presentFrame();
}

void runNoteEditor(const String& fileName, String text) {
  scanlinesPaused = true;
  struct ResumeScanlines { ~ResumeScanlines() { scanlinesPaused = false; } } resumeScanlinesOnExit;
  int cursorIndex = text.length();
  int firstVisibleLine = 0;
  int preferredColumn = -1;     // remembered column when moving up/down
  bool hasUnsavedChanges = false;
  String flashMessage = "";
  uint32_t flashUntilMs = 0;
  uint32_t lastChangeMs = 0;
  std::vector<VisualLine> lines;
  buildVisualLines(text, lines);

  auto showFlash = [&](const String& message) { flashMessage = message; flashUntilMs = millis() + 2200; };
  auto saveNow = [&]() -> bool {
    String errorMessage;
    if (saveNoteText(fileName, text, errorMessage)) { hasUnsavedChanges = false; showFlash("SAVED"); return true; }
    logf(LEVEL_ERROR, "NOTES", "not saved: %s", errorMessage.c_str());
    showFlash("NOT SAVED: " + errorMessage);
    return false;
  };
  saveWorkBeforeSleep = [&]() { if (hasUnsavedChanges) saveNow(); };   // deep sleep (G0, or idle) saves the note first
  struct ForgetSaveBeforeSleep { ~ForgetSaveBeforeSleep() { saveWorkBeforeSleep = nullptr; } } forgetSaveBeforeSleepOnExit;

  for (;;) {
    M5Cardputer.update();
    KeyPress press = readTypingKey();
    if (press.any) {
      bool textChanged = false;
      int cursorLine = visualLineOfCursor(lines, cursorIndex);
      // Keyboard shortcuts: Ctrl+S saves, Ctrl+Enter saves and closes, Ctrl+Delete closes without saving
      // (asking first when there are changes). ESC saves and closes.
      if (press.ctrl && (press.typedCharacter == 's' || press.typedCharacter == 'S')) {
        saveNow();
      } else if (press.ctrl && press.enter) {
        if (!hasUnsavedChanges || saveNow()) return;
        if (askYesNo("NOTES", "Save failed. Close without saving?")) return;
      } else if (press.ctrl && (press.backspace || press.forwardDelete)) {
        if (!hasUnsavedChanges) return;
        if (askYesNo("NOTES", "Close without saving the changes?")) return;
      } else if (press.escape) {
        if (!hasUnsavedChanges) return;
        if (saveNow()) return;
        // save failed: ask before throwing work away
        if (askYesNo("NOTES", "Save failed. Close without saving?")) return;
      } else if (press.fn && (press.up || press.down)) {
        if (preferredColumn < 0) preferredColumn = cursorIndex - lines[cursorLine].startIndex;
        int targetLine = cursorLine + (press.down ? 1 : -1);
        if (targetLine >= 0 && targetLine < (int)lines.size()) {
          int lineLength = lines[targetLine].length;
          // don't land after a soft-wrap space or newline
          int maxColumn = (targetLine + 1 < (int)lines.size() && lines[targetLine + 1].startIndex == lines[targetLine].startIndex + lineLength && lineLength > 0) ? lineLength - 1 : lineLength;
          cursorIndex = lines[targetLine].startIndex + min(preferredColumn, maxColumn);
        }
      } else if (press.fn && press.left) {
        if (cursorIndex > 0) cursorIndex--;
        preferredColumn = -1;
      } else if (press.fn && press.right) {
        if (cursorIndex < (int)text.length()) cursorIndex++;
        preferredColumn = -1;
      } else if (press.forwardDelete) {
        if (cursorIndex < (int)text.length()) { text.remove(cursorIndex, 1); textChanged = true; }
      } else if (press.backspace) {
        if (cursorIndex > 0) { text.remove(cursorIndex - 1, 1); cursorIndex--; textChanged = true; }
      } else if (press.enter || press.tab || (press.typedCharacter && !press.ctrl && !press.fn)) {
        String insertion = press.enter ? String("\n") : press.tab ? String("  ") : String(press.typedCharacter);
        if (text.length() + insertion.length() > NOTE_MAX_BYTES) showFlash("NOTE IS FULL (32 KB)");
        else { text = text.substring(0, cursorIndex) + insertion + text.substring(cursorIndex); cursorIndex += insertion.length(); textChanged = true; }
      }
      if (textChanged) { hasUnsavedChanges = true; preferredColumn = -1; lastChangeMs = millis(); buildVisualLines(text, lines); }
      int newCursorLine = visualLineOfCursor(lines, cursorIndex);
      if (newCursorLine < firstVisibleLine) firstVisibleLine = newCursorLine;
      if (newCursorLine >= firstVisibleLine + EDITOR_ROWS) firstVisibleLine = newCursorLine - EDITOR_ROWS + 1;
    }
    // quiet autosave 20 s after the last change
    if (hasUnsavedChanges && lastChangeMs && millis() - lastChangeMs > 20000) { lastChangeMs = 0; saveNow(); if (!hasUnsavedChanges) showFlash("AUTOSAVED"); }
    if (flashMessage.length() && millis() > flashUntilMs) flashMessage = "";
    drawEditor(fileName, text, cursorIndex, firstVisibleLine, lines, hasUnsavedChanges, flashMessage);
    delay(12);
  }
}

// ---------------------------------------------------------------- list screen
void drawNotesList(const std::vector<NoteFileInfo>& notes, int selectedIndex, int firstVisibleIndex) {
  clearScreen();
  drawStatusBar("NOTES");
  if (notes.empty()) {
    screenCanvas.setFont(&fonts::FreeMono9pt7b);
    screenCanvas.setTextDatum(middle_center);
    screenCanvas.setTextColor(theme.normal);
    screenCanvas.drawString("No notes yet", SCREEN_WIDTH / 2, 55);
    screenCanvas.setFont(FONT_BODY);
    screenCanvas.setTextColor(theme.info);
    screenCanvas.drawString("Press N to start one", SCREEN_WIDTH / 2, 76);
  }
  const int rowHeight = 15, listTop = STATUS_BAR_HEIGHT + 1, visibleRows = 7;
  for (int row = 0; row < visibleRows; ++row) {
    int noteIndex = firstVisibleIndex + row;
    if (noteIndex >= (int)notes.size()) break;
    String rightText = notes[noteIndex].sizeBytes < 1024 ? String(notes[noteIndex].sizeBytes) + "B" : String(notes[noteIndex].sizeBytes / 1024) + "KB";
    struct tm writtenTime; time_t written = notes[noteIndex].lastWritten;
    if (written > 1700000000 && localtime_r(&written, &writtenTime)) {
      char dateText[8]; snprintf(dateText, sizeof(dateText), "%d/%d", writtenTime.tm_mon + 1, writtenTime.tm_mday);
      rightText = String(dateText);
    }
    if (row == 0 && selectedIndex >= firstVisibleIndex) beginListRows(listTop, rowHeight, selectedIndex - firstVisibleIndex);
    drawListRow(listTop + row * rowHeight, rowHeight, noteIndex == selectedIndex, noteTitleFromFileName(notes[noteIndex].fileName), rightText, theme.normal, theme.accent, 50);
  }
  drawHintBar("OK open  N new  D delete  DEL back");
  presentFrame();
}

void runNotesApp() {
  if (!requireSdCard("NOTES")) return;
  recoverSdFolder(NOTES_FOLDER);
  static String lastSelectedFile;
  std::vector<NoteFileInfo> notes = listNoteFiles();
  auto selectFile = [&](const String& fileName) {
    auto found = std::find_if(notes.begin(), notes.end(), [&](const NoteFileInfo& note) { return note.fileName == fileName; });
    return found == notes.end() ? 0 : (int)(found - notes.begin());
  };
  int selectedIndex = selectFile(lastSelectedFile), firstVisibleIndex = 0;
  for (;;) {
    M5Cardputer.update();
    KeyPress press = readNavigationKey();
    if (press.any) {
      if (press.back) {
        lastSelectedFile = notes.empty() ? String() : notes[selectedIndex].fileName;
        return;
      }
      selectedIndex = stepListSelection(selectedIndex, (int)notes.size(), press, true);
      if (press.typedCharacter == 'n' || press.typedCharacter == 'N') {
        if (!requireSdCard("NOTES")) return;
        String title = "";
        if (promptForText("NEW NOTE", "Note name:", title, 40, false)) {
          String safeName = makeSafeFileName(title);
          if (!safeName.length()) {
            struct tm now;
            char stamp[32];
            if (readLocalTime(now)) snprintf(stamp, sizeof(stamp), "Note %04d-%02d-%02d %02d%02d", now.tm_year + 1900, now.tm_mon + 1, now.tm_mday, now.tm_hour, now.tm_min);
            else snprintf(stamp, sizeof(stamp), "Note %lu", (unsigned long)(millis() / 1000));
            safeName = stamp;
          }
          String fileName = safeName + ".md";
          for (int copy = 2; SD.exists(notePath(fileName)) && copy < 100; ++copy) fileName = safeName + " " + String(copy) + ".md";
          String startingText = "# " + (title.length() ? title : safeName) + "\n\n";
          String errorMessage;
          if (!saveNoteText(fileName, startingText, errorMessage)) {
            clearScreen(); drawStatusBar("NOTES"); drawMessagePanel("CAN'T CREATE NOTE", errorMessage, "Press any key", true); presentFrame();
            while (!readNavigationKey().any) { M5Cardputer.update(); delay(20); }
          } else {
            runNoteEditor(fileName, startingText);
          }
          notes = listNoteFiles();
          selectedIndex = selectFile(fileName); firstVisibleIndex = 0;
        }
      }
      if (!notes.empty() && press.enter) {
        if (!requireSdCard("NOTES")) return;
        String fileName = notes[selectedIndex].fileName;
        String text, errorMessage;
        if (loadNoteText(fileName, text, errorMessage)) runNoteEditor(fileName, text);
        else { clearScreen(); drawStatusBar("NOTES"); drawMessagePanel("CAN'T OPEN", errorMessage, "Press any key", true); presentFrame(); while (!readNavigationKey().any) { M5Cardputer.update(); delay(20); } }
        notes = listNoteFiles();
        selectedIndex = selectFile(fileName);
      }
      if (!notes.empty() && (press.typedCharacter == 'd' || press.typedCharacter == 'D')) {
        if (askYesNo("DELETE NOTE", "Delete \"" + noteTitleFromFileName(notes[selectedIndex].fileName) + "\"?")) {
          if (!SD.remove(notePath(notes[selectedIndex].fileName))) { clearScreen(); drawStatusBar("NOTES"); drawMessagePanel("DELETE FAILED", "Card locked or missing?", "Press any key", true); presentFrame(); while (!readNavigationKey().any) { M5Cardputer.update(); delay(20); } }
          notes = listNoteFiles();
          if (selectedIndex >= (int)notes.size()) selectedIndex = max(0, (int)notes.size() - 1);
        }
      }
    }
    if (selectedIndex < firstVisibleIndex) firstVisibleIndex = selectedIndex;
    if (selectedIndex >= firstVisibleIndex + 7) firstVisibleIndex = selectedIndex - 6;
    drawNotesList(notes, selectedIndex, firstVisibleIndex);
    waitForNextFrame();   // paces to ~25 ms a frame instead of a fixed delay after it
  }
}
