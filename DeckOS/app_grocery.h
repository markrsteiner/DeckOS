// =====================================================================
//  GROCERY: a one-item-at-a-time shopping checklist.
//
//  Each item comes up alone, with a picture. BUY = we need more, DON'T BUY = we have enough, SKIP = ask again later.
//  OTHER adds a typed item; NOT THIS, BUT answers DON'T BUY to the current item and asks what to buy instead.
//  After the last item comes a DONE screen (finish, add items, or review and flip answers), and then the list goes to the
//  phone: it is posted over Wi-Fi to a private ntfy.sh topic (no account, no login: the phone shows it and the text can be
//  copied), and it is always saved on the SD card too.
//
//  On the SD card, /deckos/grocery/:
//    items.txt        the master list (made from the built-in list the first time; edit it with Settings > SHARE FILES)
//    session.txt      the run in progress, so leaving the app never loses answers
//    last-list.txt    the list that was last finished (L on the start screen sends it again), and list-<date>.txt copies
//    ntfy-topic.txt   the private topic name. Anyone who knows it can read the lists, so it is never logged.
//  The logic is in grocery_logic.h and the pictures in grocery_icons.h (both PC-tested).
// =====================================================================
#pragma once
#include "core.h"
#include "deckos_network.h"
#include "grocery_logic.h"
#include "grocery_icons.h"
#include <HTTPClient.h>
#include "secure_web.h"
#include <lgfx/utility/lgfx_qrcode.h>

static const char* GROCERY_FOLDER = "/deckos/grocery";
static const size_t GROCERY_FILE_MAX_BYTES = 24 * 1024;
static const size_t GROCERY_MESSAGE_MAX_BYTES = 3500;   // ntfy.sh accepts 4096 bytes per message

static String groceryPath(const char* fileName) { return String(GROCERY_FOLDER) + "/" + fileName; }

// ---------------------------------------------------------------- files
static bool groceryReadFile(const String& path, std::string& text, size_t maxBytes = GROCERY_FILE_MAX_BYTES) {
  recoverSdReplacement(path, path + ".deckos-old");
  File file = SD.open(path, FILE_READ);
  if (!file) return false;
  if (file.size() > maxBytes) { file.close(); return false; }
  text.assign(file.size(), '\0');
  size_t bytesRead = text.empty() ? 0 : file.read((uint8_t*)&text[0], text.size());
  file.close();
  text.resize(bytesRead);
  return true;
}

static bool groceryWriteFile(const String& path, const std::string& text, String& errorMessage) {
  if (!sdCardReadyToSave()) { errorMessage = "SD card is missing"; return false; }
  if (saveCardFile(path, text.data(), text.size())) return true;
  errorMessage = "Save failed (card full?)";
  return false;
}

// The master list: items.txt, made from the built-in list the first time. An empty or unreadable file gives the built-in list.
static std::vector<GroceryListEntry> groceryLoadMasterList() {
  std::string text;
  if (!groceryReadFile(groceryPath("items.txt"), text)) {
    String errorMessage;
    if (!groceryWriteFile(groceryPath("items.txt"), groceryDefaultItemsText(), errorMessage)) logf(LEVEL_WARN, "GROCERY", "couldn't write items.txt: %s", errorMessage.c_str());
    return groceryDefaultEntries();
  }
  std::vector<GroceryListEntry> entries = parseGroceryItemsText(text);
  if (entries.empty()) { logf(LEVEL_WARN, "GROCERY", "items.txt has no items, using the built-in list"); return groceryDefaultEntries(); }
  return entries;
}

// ---------------------------------------------------------------- the private ntfy topic
static bool groceryTopicIsValid(const String& topic) {
  if (topic.length() < 8 || topic.length() > 64) return false;
  for (size_t index = 0; index < topic.length(); ++index) {
    char c = topic[index];
    if (!(isalnum((unsigned char)c) || c == '-' || c == '_')) return false;
  }
  return true;
}

// Nothing goes out to ntfy.sh until someone has said yes once (or opened Settings > PHONE). Deleting ntfy-topic.txt asks again.
static bool phoneDeliveryAllowed(const char* title) {
  if (SD.exists(groceryPath("ntfy-topic.txt"))) return true;
  return askYesNo(title, "Send to your phone over the internet (ntfy.sh)?", false);
}

// Returns the topic, making a new random one the first time. firstTime says it was just made. Empty: the file is unusable.
static String groceryTopic(bool& firstTime, String& errorMessage) {
  firstTime = false;
  std::string text;
  if (groceryReadFile(groceryPath("ntfy-topic.txt"), text, 200)) {
    String topic = String(groceryTrim(text).c_str());
    if (groceryTopicIsValid(topic)) return topic;
    errorMessage = "ntfy-topic.txt must be 8-64 letters, digits, - or _";
    return "";
  }
  static const char letters[] = "abcdefghijklmnopqrstuvwxyz0123456789";
  String topic = "deckos-";
  for (int index = 0; index < 14; ++index) topic += letters[esp_random() % (sizeof(letters) - 1)];
  if (!groceryWriteFile(groceryPath("ntfy-topic.txt"), std::string(topic.c_str()), errorMessage)) return "";
  firstTime = true;
  return topic;
}

// Posts one message. Never logs the topic (it works like a password).
static bool groceryPostToNtfy(const String& topic, const String& title, const std::string& body, String& errorMessage) {
  logf(LEVEL_INFO, "GROCERY", "sending %u bytes, %s", (unsigned)body.size(), memorySnapshot().c_str());
  SecureWebClient secureClient;
  HTTPClient http;
  http.setConnectTimeout(8000);
  http.setTimeout(12000);
  http.setReuse(false);
  if (!http.begin(secureClient, "https://ntfy.sh/" + topic)) { errorMessage = "Bad address"; return false; }
  http.addHeader("Title", title);
  http.addHeader("Tags", "shopping_cart");
  http.addHeader("Content-Type", "text/plain; charset=utf-8");
  http.setUserAgent("DeckOS grocery");
  int status = http.POST((uint8_t*)body.data(), body.size());
  http.end();
  if (status == 200) { logf(LEVEL_INFO, "GROCERY", "sent, HTTP 200"); return true; }
  errorMessage = secureClient.refused ? String(WEBSITE_NOT_VERIFIED) : status < 0 ? String("No answer (") + HTTPClient::errorToString(status) + ")" : "The server said " + String(status);
  logf(LEVEL_WARN, "GROCERY", "send failed: %s, %s", errorMessage.c_str(), memorySnapshot().c_str());
  return false;
}

// ---------------------------------------------------------------- small helpers
// Wait until every key is up: the key that opened a screen must not also act in the next one (a held letter would
// otherwise be typed into a name, or answer the next item).
static void groceryWaitForKeysUp() {
  uint32_t startedMs = millis();
  while (M5Cardputer.Keyboard.isPressed() && millis() - startedMs < 1500) { M5Cardputer.update(); serviceBackgroundTasks(); delay(10); }
  M5Cardputer.update();
}

static GroceryKeyInput groceryKeyInputFrom(const KeyPress& press) {
  GroceryKeyInput input;
  input.typedCharacter = press.typedCharacter;
  input.enter = press.enter; input.tab = press.tab; input.backspace = press.backspace;
  input.up = press.up; input.down = press.down; input.left = press.left; input.right = press.right;
  input.escapeOrBack = press.back || press.escape;
  input.autoRepeat = press.autoRepeat;
  input.ctrl = press.ctrl; input.alt = press.alt; input.opt = press.opt;
  return input;
}

static GroceryIconColors groceryIconColors() {
  GroceryIconColors colors;
  colors.white = theme.normal; colors.grey = theme.dim; colors.dark = theme.dark;
  colors.red = theme.alert; colors.orange = theme.accent; colors.green = theme.good; colors.blue = theme.info; colors.sky = theme.bright;
  colors.ink = SLOT_INK; colors.black = SLOT_BLACK;
  return colors;
}

static String groceryText(const std::string& text) { return String(text.c_str()); }

static String groceryDateLine() {
  struct tm now;
  if (!readLocalTime(now)) return "";
  char text[32];
  strftime(text, sizeof(text), "%a %b %d %Y", &now);
  return text;
}

// Typing screens read the raw keys (promptForText), so every letter and . , ; / types, and only Enter and ESC act.
// The key that opened the screen is let go first, and so is the Enter that closes it.
// What is already in typed is shown and can be changed.
static bool groceryAskForText(const char* title, const String& label, String& typed) {
  groceryWaitForKeysUp();
  screenCanvas.setFont(FONT_BODY);
  String fittedLabel = fitTextToWidth(label, SCREEN_WIDTH - 20);
  bool accepted = promptForText(title, fittedLabel.c_str(), typed, 40, false);
  groceryWaitForKeysUp();
  typed.trim();
  return accepted;
}

// Word wrap into at most maxLines lines in the canvas's current font. False if it doesn't fit (a word too wide, or too many lines).
static bool groceryWrapText(const String& text, int maxWidth, int maxLines, String* lines, int& lineCount) {
  lineCount = 0;
  String current;
  int position = 0, length = text.length();
  while (position < length) {
    int wordEnd = text.indexOf(' ', position);
    if (wordEnd < 0) wordEnd = length;
    String word = text.substring(position, wordEnd);
    position = wordEnd + 1;
    if (!word.length()) continue;
    if (screenCanvas.textWidth(word) > maxWidth) return false;
    String attempt = current.length() ? current + " " + word : word;
    if (screenCanvas.textWidth(attempt) <= maxWidth) { current = attempt; continue; }
    if (lineCount >= maxLines) return false;
    lines[lineCount++] = current;
    current = word;
  }
  if (current.length()) { if (lineCount >= maxLines) return false; lines[lineCount++] = current; }
  return true;
}

// Big as it can be: 12 pt bold in two lines, else smaller fonts with more lines. Draws from (left, top); returns the bottom.
static int groceryDrawItemName(const String& name, int left, int top, int width, int bottomLimit) {
  struct NameFont { const lgfx::IFont* font; int maxLines; };
  const NameFont choices[] = { { &fonts::FreeSansBold12pt7b, 2 }, { &fonts::FreeSansBold9pt7b, 3 }, { FONT_BODY, 4 }, { FONT_SMALL, 5 } };
  String lines[5];
  int lineCount = 0;
  for (const NameFont& choice : choices) {
    screenCanvas.setFont(choice.font);
    int lineHeight = screenCanvas.fontHeight();
    int maxLines = min(choice.maxLines, max(1, (bottomLimit - top) / lineHeight));
    bool allFits = groceryWrapText(name, width, maxLines, lines, lineCount);
    if (!allFits && &choice != &choices[3]) continue;
    if (!allFits && lineCount) lines[lineCount - 1] += "...";   // the rest didn't fit: say so
    if (lineCount == 0) { lines[0] = fitTextToWidth(name, width); lineCount = 1; }
    screenCanvas.setTextDatum(top_left);
    screenCanvas.setTextColor(theme.normal);
    for (int line = 0; line < lineCount; ++line) screenCanvas.drawString(fitTextToWidth(lines[line], width), left, top + line * lineHeight);
    return top + lineCount * lineHeight;
  }
  return top;
}

// A small key cap and a word after it, like the hint bar's. Returns the x after it.
static int groceryDrawKeyCap(int x, int centerY, const char* keyName, const char* word, uint16_t wordColor) {
  screenCanvas.setFont(FONT_BODY);
  screenCanvas.setTextDatum(middle_left);
  int capWidth = screenCanvas.textWidth(keyName) + 8;
  screenCanvas.fillRoundRect(x, centerY - 8, capWidth, 16, 3, theme.dark);
  screenCanvas.drawRoundRect(x, centerY - 8, capWidth, 16, 3, theme.dim);
  screenCanvas.setTextColor(theme.normal);
  screenCanvas.drawString(keyName, x + 4, centerY);
  screenCanvas.setTextColor(wordColor);
  screenCanvas.drawString(word, x + capWidth + 6, centerY);
  return x + capWidth + 6 + screenCanvas.textWidth(word);
}

struct GroceryToast {
  String text;
  uint16_t color = 0;
  uint32_t untilMs = 0;
  void show(const String& message, uint16_t messageColor, uint32_t durationMs = 1400) { text = message; color = messageColor; untilMs = millis() + durationMs; }
  bool active() const { return text.length() && millis() < untilMs; }
};

// ---------------------------------------------------------------- saving the run
static void groceryShowMessageUntilKey(const char* title, const String& lineOne, const String& lineTwo, bool warning, const char* hint);
static void groceryPersist(const GrocerySession& session, bool& warnedAboutSave) {
  String errorMessage;
  if (groceryWriteFile(groceryPath("session.txt"), session.serialize(), errorMessage)) return;
  if (warnedAboutSave) return;   // once is enough: the answers stay in memory until you leave the app
  warnedAboutSave = true;
  logf(LEVEL_WARN, "GROCERY", "run not saved: %s", errorMessage.c_str());
  groceryShowMessageUntilKey("NOT SAVED", errorMessage, "Finish before you leave", true, "Any key: carry on");
}

// ---------------------------------------------------------------- phone setup (QR code)
static void groceryDrawQrCode(const String& link, int left, int top) {
  uint8_t modules[(37 * 37 + 7) / 8 + 4];
  QRCode qr;
  int version = link.length() <= 76 ? 4 : 5;
  if (link.length() > 104 || lgfx_qrcode_initText(&qr, modules, version, 0, link.c_str()) != 0) return;
  const int cell = 2, quietZone = 4;
  int side = (qr.size + 2 * quietZone) * cell;
  screenCanvas.fillRect(left, top, side, side, SLOT_PAPER);
  for (int row = 0; row < qr.size; ++row)
    for (int column = 0; column < qr.size; ++column)
      if (lgfx_qrcode_getModule(&qr, column, row)) screenCanvas.fillRect(left + (column + quietZone) * cell, top + (row + quietZone) * cell, cell, cell, SLOT_BLACK);
}

// Shows the page address as a QR code. sentItemCount > 0: it is shown right after a send ("sent, scan to read it"); 0: the P key.
static void groceryShowPhoneSetup(const String& topic, int sentItemCount) {
  groceryWaitForKeysUp();
  String link = "https://ntfy.sh/" + topic;
  for (;;) {
    M5Cardputer.update();
    clearScreen();
    drawStatusBar(sentItemCount > 0 ? "LIST SENT" : "PHONE SETUP");
    groceryDrawQrCode(link, 4, STATUS_BAR_HEIGHT + 3);
    screenCanvas.setFont(FONT_SMALL);
    screenCanvas.setTextDatum(top_left);
    if (sentItemCount > 0) {
      screenCanvas.setTextColor(theme.good);
      screenCanvas.drawString(String(sentItemCount) + (sentItemCount == 1 ? " item sent!" : " items sent!"), 94, 22);
      screenCanvas.setTextColor(theme.info);
      screenCanvas.drawString("Scan this with your", 94, 36);
      screenCanvas.drawString("phone's camera to open", 94, 47);
      screenCanvas.drawString("the list and copy it.", 94, 58);
    } else {
      screenCanvas.setTextColor(theme.info);
      screenCanvas.drawString("Scan with your phone's", 94, 22);
      screenCanvas.drawString("camera. Voice notes", 94, 33);
      screenCanvas.drawString("(hold OPT) and lists", 94, 44);
      screenCanvas.drawString("show up on that page.", 94, 55);
    }
    screenCanvas.setTextColor(theme.normal);
    screenCanvas.drawString("Or install the free ntfy", 94, 72);
    screenCanvas.drawString("app and add this topic:", 94, 83);
    screenCanvas.setTextColor(theme.accent);
    screenCanvas.drawString(fitTextToWidth(topic.substring(0, 16), 140), 94, 96);
    screenCanvas.drawString(fitTextToWidth(topic.substring(16), 140), 94, 107);
    drawHintBar(sentItemCount > 0 ? "OK done" : "DEL back");
    presentFrame();
    KeyPress press = readNavigationKey();
    if (press.any && !press.autoRepeat && (press.back || (sentItemCount > 0 && press.enter))) return;
    waitForNextFrame();
  }
}

// ---------------------------------------------------------------- sending
static void groceryShowMessageUntilKey(const char* title, const String& lineOne, const String& lineTwo, bool warning, const char* hint) {
  groceryWaitForKeysUp();
  for (;;) {
    M5Cardputer.update();
    clearScreen();
    drawStatusBar("GROCERY");
    drawMessagePanel(title, lineOne, lineTwo, warning);
    drawHintBar(hint);
    presentFrame();
    KeyPress press = readNavigationKey();
    if (press.any && !press.autoRepeat) return;
    waitForNextFrame();
  }
}

enum GroceryDeliveryResult { GROCERY_DELIVERY_SENT, GROCERY_DELIVERY_NOT_SENT };

// Sends the list text to the phone, then shows the QR code for the list page. Asks again on a failure.
static GroceryDeliveryResult groceryDeliver(const std::string& listText, int itemCount, bool onCard = true) {
  groceryWaitForKeysUp();
  if (!phoneDeliveryAllowed("GROCERY")) {
    if (onCard) groceryShowMessageUntilKey("KEPT HERE", "The list is saved", "on the SD card", false, "Any key");
    else groceryShowMessageUntilKey("NOT SAVED", "SD card full or missing", "Fix it, then press OK", true, "Any key");
    return GROCERY_DELIVERY_NOT_SENT;
  }
  bool firstTime = false;
  String errorMessage;
  String topic = groceryTopic(firstTime, errorMessage);
  if (!topic.length()) {
    groceryShowMessageUntilKey("CAN'T SEND", errorMessage.length() ? errorMessage : String("No topic"), onCard ? "The list is saved on the SD card" : "Not on the SD card either", true, "Any key");
    return GROCERY_DELIVERY_NOT_SENT;
  }
  std::vector<std::string> parts = groceryChunkText(listText, GROCERY_MESSAGE_MAX_BYTES);
  for (;;) {
    bool allSent = false;
    if (WiFi.status() != WL_CONNECTED && !waitForWifi("GROCERY", 12000)) {
      errorMessage = "No Wi-Fi";
    } else {
      allSent = true;
      for (size_t part = 0; part < parts.size() && allSent; ++part) {
        clearScreen(); drawStatusBar("GROCERY");
        drawMessagePanel("SENDING", "Sending to your phone...", parts.size() > 1 ? String("Part ") + String((unsigned)(part + 1)) + " of " + String((unsigned)parts.size()) : String(""), false);
        presentFrame();
        String title = parts.size() > 1 ? String("Grocery list (") + String((unsigned)(part + 1)) + "/" + String((unsigned)parts.size()) + ")" : String("Grocery list");
        allSent = groceryPostToNtfy(topic, title, parts[part], errorMessage);
      }
    }
    if (allSent) {
      groceryShowPhoneSetup(topic, itemCount);   // the QR for the list page, right when there is something to read
      return GROCERY_DELIVERY_SENT;
    }
    groceryWaitForKeysUp();
    bool retry = false, leave = false;
    while (!retry && !leave) {
      M5Cardputer.update();
      clearScreen(); drawStatusBar("GROCERY");
      drawMessagePanel("NOT SENT", errorMessage, onCard ? "Saved on the SD card" : "Not on the SD card either", true);
      drawHintBar("R try again  ESC leave");
      presentFrame();
      KeyPress press = readNavigationKey();
      if (press.any && !press.autoRepeat) {
        if (press.typedCharacter == 'r' || press.typedCharacter == 'R' || press.enter) retry = true;
        else if (press.back) leave = true;
      }
      waitForNextFrame();
    }
    if (leave) return GROCERY_DELIVERY_NOT_SENT;
  }
}

// ---------------------------------------------------------------- the screens
static void groceryDrawItemScreen(const GrocerySession& session, const GroceryItem& item, GroceryToast& toast) {
  clearScreen();
  drawStatusBar("GROCERY");
  const int panelLeft = 4, panelTop = STATUS_BAR_HEIGHT + 3, panelWidth = 96, panelHeight = CONTENT_BOTTOM - panelTop - 1;
  screenCanvas.fillRoundRect(panelLeft, panelTop, panelWidth, panelHeight, 6, theme.dark);
  drawGroceryIcon(screenCanvas, groceryIconForName(item.name), panelLeft + panelWidth / 2, panelTop + panelHeight / 2, 72, groceryIconColors());

  const int textLeft = 108, textWidth = SCREEN_WIDTH - textLeft - 4;
  screenCanvas.setFont(FONT_SMALL);
  screenCanvas.setTextDatum(top_left);
  screenCanvas.setTextColor(item.skippedBefore ? theme.accent : theme.info);
  String category = item.skippedBefore ? String("Skipped") : groceryText(session.categoryOf(item));
  category.toUpperCase();
  screenCanvas.drawString(fitTextToWidth(category, textWidth - 44), textLeft, 21);
  char position[16];
  snprintf(position, sizeof(position), "%d/%d", session.answeredCount() + 1, (int)session.items.size());
  screenCanvas.setTextDatum(top_right);
  screenCanvas.setTextColor(theme.dim);
  screenCanvas.drawString(position, SCREEN_WIDTH - 4, 21);

  int nameBottom = groceryDrawItemName(groceryText(item.name), textLeft, 36, textWidth, 98);
  screenCanvas.setFont(FONT_SMALL);
  screenCanvas.setTextDatum(top_left);

  // the three answers, where you look: this is a quick back-and-forth, not a screen to learn first. A long name gets the room instead.
  if (nameBottom <= 92) {
    int x = textLeft;
    const char* answers[2][2] = { { "OK", "buy" }, { "N", "have it" } };
    for (const auto& answer : answers) { x += drawHintCap(answer[0], x, 100) + 3; screenCanvas.setTextColor(theme.info); screenCanvas.drawString(answer[1], x, 100); x += screenCanvas.textWidth(answer[1]) + 9; }
  }
  screenCanvas.setTextDatum(top_left);

  // bottom line: the tally, or what the last key did
  const int tallyY = CONTENT_BOTTOM - 14;
  screenCanvas.setFont(FONT_SMALL);
  screenCanvas.setTextDatum(middle_left);
  if (toast.active()) {
    screenCanvas.setTextColor(toast.color);
    screenCanvas.drawString(fitTextToWidth(toast.text, textWidth), textLeft, tallyY + 6);
  } else {
    char tally[24];
    int tallyX = textLeft;
    const int tallyCounts[2] = { session.buyCount(), session.dontBuyCount() };   // what is left is in the corner: 5/32
    const char* tallyWords[2] = { "BUY", "HAVE" };
    const uint16_t tallyColors[2] = { theme.good, theme.info };
    for (int part = 0; part < 2; ++part) {
      snprintf(tally, sizeof(tally), "%s %d", tallyWords[part], tallyCounts[part]);
      screenCanvas.setTextColor(tallyColors[part]);
      screenCanvas.drawString(tally, tallyX, tallyY + 6);
      tallyX += screenCanvas.textWidth(tally) + 12;
    }
  }
  drawHintBarPages("OK buy  N have it  SPC skip", "O other  TAB not this, but  DEL back");
  presentFrame();
}

static void groceryDrawDoneScreen(const GrocerySession& session, GroceryToast& toast) {
  clearScreen();
  drawStatusBar("GROCERY");
  screenCanvas.setFont(&fonts::FreeSansBold12pt7b);
  screenCanvas.setTextDatum(top_center);
  screenCanvas.setTextColor(theme.good);
  screenCanvas.drawString("ALL DONE!", SCREEN_WIDTH / 2, 18);
  screenCanvas.setFont(FONT_BODY);
  screenCanvas.setTextDatum(top_center);
  if (toast.active()) {
    screenCanvas.setTextColor(toast.color);
    screenCanvas.drawString(fitTextToWidth(toast.text, SCREEN_WIDTH - 12), SCREEN_WIDTH / 2, 44);
  } else {
    char counts[48];
    snprintf(counts, sizeof(counts), "%d to buy   %d not needed", session.buyCount(), session.dontBuyCount());
    screenCanvas.setTextColor(theme.accent);
    screenCanvas.drawString(counts, SCREEN_WIDTH / 2, 44);
  }
  groceryDrawKeyCap(30, 70, "OK", "Done - send my list", theme.normal);
  groceryDrawKeyCap(30, 88, "O", "Add an item", theme.normal);
  groceryDrawKeyCap(30, 106, "R", "Review the list", theme.normal);
  drawHintBar("DEL last item  ESC save, leave");
  presentFrame();
}

// The review: every answer can be flipped before the list goes out. Returns when ` is pressed.
static void groceryReview(GrocerySession& session, GroceryToast& toast, bool& warnedAboutSave) {
  bool showEverything = false;
  int selectedPosition = 0, firstVisible = 0;
  const int rowHeight = 15, listTop = STATUS_BAR_HEIGHT + 16, visibleRows = 5;
  groceryWaitForKeysUp();
  for (;;) {
    M5Cardputer.update();
    std::vector<int> shown;
    for (size_t index = 0; index < session.items.size(); ++index)
      if (showEverything || session.items[index].state == GROCERY_BUY) shown.push_back((int)index);
    if (selectedPosition >= (int)shown.size()) selectedPosition = max(0, (int)shown.size() - 1);
    if (selectedPosition < firstVisible) firstVisible = selectedPosition;
    if (selectedPosition >= firstVisible + visibleRows) firstVisible = selectedPosition - visibleRows + 1;

    KeyPress press = readNavigationKey();
    if (press.any) {
      char letter = (char)tolower((unsigned char)press.typedCharacter);
      if (press.up && selectedPosition > 0) selectedPosition--;
      else if (press.down && selectedPosition + 1 < (int)shown.size()) selectedPosition++;
      else if (!press.autoRepeat && (press.enter || press.space) && !shown.empty()) {
        int index = shown[selectedPosition];
        session.setState(index, session.items[index].state == GROCERY_BUY ? GROCERY_DONT_BUY : GROCERY_BUY);
        groceryPersist(session, warnedAboutSave);
      } else if (!press.autoRepeat && letter == 'a') { showEverything = !showEverything; selectedPosition = 0; firstVisible = 0; }
      else if (!press.autoRepeat && letter == 'o') {
        String typed;
        if (groceryAskForText("OTHER", "Item to add:", typed) && typed.length()) {
          bool alreadyOnList = false;
          session.addWanted(typed.c_str(), "", alreadyOnList);
          groceryPersist(session, warnedAboutSave);
        }
      } else if (!press.autoRepeat && press.backspace && !shown.empty() && session.items[shown[selectedPosition]].isCustom) {
        session.removeCustom(shown[selectedPosition]);
        groceryPersist(session, warnedAboutSave);
      } else if (!press.autoRepeat && press.back && !press.backspace) return;
    }

    clearScreen();
    drawStatusBar("REVIEW");
    screenCanvas.setFont(FONT_SMALL);
    screenCanvas.setTextDatum(top_left);
    char heading[40];
    if (showEverything) snprintf(heading, sizeof(heading), "ALL ITEMS (%d)   %d to buy", (int)session.items.size(), session.buyCount());
    else snprintf(heading, sizeof(heading), "TO BUY (%d)", session.buyCount());
    screenCanvas.setTextColor(theme.info);
    screenCanvas.drawString(heading, 6, STATUS_BAR_HEIGHT + 3);
    if (shown.empty()) {
      screenCanvas.setFont(FONT_BODY);
      screenCanvas.setTextColor(theme.dim);
      screenCanvas.setTextDatum(middle_center);
      screenCanvas.drawString("Nothing on the list yet", SCREEN_WIDTH / 2, 70);
    }
    if (!shown.empty()) beginListRows(listTop, rowHeight, selectedPosition - firstVisible);
    for (int row = 0; row < visibleRows; ++row) {
      int position = firstVisible + row;
      if (position >= (int)shown.size()) break;
      const GroceryItem& item = session.items[shown[position]];
      String mark = item.state == GROCERY_BUY ? "[x] " : item.state == GROCERY_DONT_BUY ? "[ ] " : "[?] ";
      String right = item.isCustom ? String("NEW") : String("");
      drawListRow(listTop + row * rowHeight, rowHeight, position == selectedPosition, mark + groceryText(item.name), right,
                  item.state == GROCERY_BUY ? theme.normal : theme.dim, theme.accent, 30);
    }
    if (toast.active()) { screenCanvas.setFont(FONT_SMALL); screenCanvas.setTextDatum(bottom_left); screenCanvas.setTextColor(toast.color); screenCanvas.drawString(toast.text, 6, CONTENT_BOTTOM); }
    drawHintBarPages("OK yes/no  A all items  O add", "DEL remove typed  ESC done");
    presentFrame();
    waitForNextFrame();
  }
}

// Builds the list, keeps a copy on the SD card, sends it. Returns true when the run is over: the list is on the card or the phone.
static bool groceryFinish(GrocerySession& session, GroceryToast& toast) {
  int itemCount = session.buyCount();
  if (itemCount == 0) { toast.show("Nothing to buy yet", theme.alert, 2200); return false; }
  std::string listText = session.buildShoppingListText(groceryDateLine().c_str());
  String errorMessage;
  struct tm now;
  char stamp[40];
  if (readLocalTime(now)) snprintf(stamp, sizeof(stamp), "list-%04d-%02d-%02d_%02d%02d.txt", now.tm_year + 1900, now.tm_mon + 1, now.tm_mday, now.tm_hour, now.tm_min);
  else snprintf(stamp, sizeof(stamp), "list-%lu.txt", (unsigned long)(millis() / 1000));
  bool saved = groceryWriteFile(groceryPath("last-list.txt"), listText, errorMessage);
  if (saved) groceryWriteFile(groceryPath(stamp), listText, errorMessage);
  else logf(LEVEL_WARN, "GROCERY", "list not saved: %s", errorMessage.c_str());
  if (saved) SD.remove(groceryPath("session.txt"));   // this run is finished; the next one starts fresh
  return groceryDeliver(listText, itemCount, saved) == GROCERY_DELIVERY_SENT || saved;
}

enum GroceryChecklistEnd { GROCERY_CHECKLIST_LEFT, GROCERY_CHECKLIST_FINISHED };

static GroceryChecklistEnd groceryRunChecklist(GrocerySession& session) {
  GroceryToast toast;
  bool warnedAboutSave = false;
  groceryPersist(session, warnedAboutSave);
  groceryWaitForKeysUp();
  for (;;) {
    M5Cardputer.update();
    const GroceryItem* current = session.current();
    if (current) groceryDrawItemScreen(session, *current, toast);
    else groceryDrawDoneScreen(session, toast);
    KeyPress press = readNavigationKey();
    if (press.any) {
      GroceryAction action = groceryActionForKey(groceryKeyInputFrom(press));
      if (!current) {
        // the DONE screen: its own few keys, nothing is answered here
        char letter = (char)tolower((unsigned char)press.typedCharacter);
        if (press.autoRepeat) continue;
        if (press.enter) { if (groceryFinish(session, toast)) return GROCERY_CHECKLIST_FINISHED; }
        else if (letter == 'o') {
          String typed;
          if (groceryAskForText("OTHER", "Item to add:", typed) && typed.length()) {
            bool alreadyOnList = false;
            int index = session.addWanted(typed.c_str(), "", alreadyOnList);
            toast.show(alreadyOnList ? "Already listed: BUY" : "Added: " + groceryText(session.items[index].name), theme.good, 2200);
            groceryPersist(session, warnedAboutSave);
          }
        } else if (letter == 'r') groceryReview(session, toast, warnedAboutSave);
        else if (action == GROCERY_ACTION_BACK) { session.goBack(); groceryPersist(session, warnedAboutSave); }
        else if (action == GROCERY_ACTION_LEAVE) return GROCERY_CHECKLIST_LEFT;
        continue;
      }
      String name = groceryText(current->name);
      switch (action) {
        case GROCERY_ACTION_BUY:
          session.answerCurrent(GROCERY_BUY);
          toast.show("BUY: " + name, theme.good);
          break;
        case GROCERY_ACTION_DONT_BUY:
          session.answerCurrent(GROCERY_DONT_BUY);
          toast.show("Enough: " + name, theme.info);
          break;
        case GROCERY_ACTION_SKIP:
          toast.show(session.skipCurrent() ? "Skipped, back later" : "Last one, it stays", theme.accent);
          break;
        case GROCERY_ACTION_BACK: {
          size_t itemsBefore = session.items.size();
          if (!session.goBack()) { toast.show("Nothing to go back to", theme.dim); break; }
          const GroceryItem* now = session.current();
          toast.show(session.items.size() < itemsBefore ? String("Took back typed item") : now ? "Back to: " + groceryText(now->name) : String("Back"), theme.info);
          break;
        }
        case GROCERY_ACTION_OTHER: {
          String typed;
          if (groceryAskForText("OTHER", "Item to add:", typed) && typed.length()) {
            bool alreadyOnList = false;
            int index = session.addWanted(typed.c_str(), "", alreadyOnList);
            toast.show(alreadyOnList ? "Already listed: BUY" : "Added: " + groceryText(session.items[index].name), theme.good, 2200);
          }
          break;
        }
        case GROCERY_ACTION_NOT_THIS_BUT: {
          String typed;
          bool accepted = groceryAskForText("NOT THIS, BUT", "Not " + name + ", but:", typed);
          if (accepted && typed.length() && session.replaceCurrent(typed.c_str())) toast.show("Swapped in the new item", theme.good, 2200);
          else toast.show(accepted ? "Nothing typed, no change" : "Cancelled, no change", theme.dim, 2200);
          break;
        }
        case GROCERY_ACTION_FINISH_EARLY:
          if (askYesNo("FINISH EARLY", String(session.waitingCount()) + " items are not answered. They will be left off the list. Finish?")) {
            session.dropWaiting();
            toast.show("Unanswered left off", theme.accent, 2200);
          }
          groceryWaitForKeysUp();
          break;
        case GROCERY_ACTION_LEAVE:
          return GROCERY_CHECKLIST_LEFT;
        default: break;
      }
      groceryPersist(session, warnedAboutSave);
    }
    waitForNextFrame();
  }
}

static void groceryEnsureReadme() {
  if (!sdCardMounted || SD.exists(groceryPath("README.txt"))) return;
  String err;
  groceryWriteFile(groceryPath("README.txt"), groceryReadmeText(), err);
}

static bool grocerySaveMasterList(const std::vector<GroceryListEntry>& entries, String& errorMessage) {
  return groceryWriteFile(groceryPath("items.txt"), formatGroceryItemsText(entries), errorMessage);
}

static std::string groceryPickCategory(const std::vector<GroceryListEntry>& entries, const std::string& currentCategory) {
  std::vector<std::string> categories;
  for (const auto& entry : entries) {
    if (std::find(categories.begin(), categories.end(), entry.category) == categories.end()) categories.push_back(entry.category);
  }
  if (categories.empty()) categories.push_back("Groceries");
  int selected = 0;
  for (size_t i = 0; i < categories.size(); ++i) {
    if (categories[i] == currentCategory) { selected = (int)i; break; }
  }
  int rowCount = (int)categories.size() + 1;   // last row = + New category
  int top = 0;
  groceryWaitForKeysUp();
  for (;;) {
    M5Cardputer.update(); serviceNetwork();
    KeyPress press = readNavigationKey();
    if (press.any && press.back) return "";
    if (press.any && (press.up || press.down)) selected = stepListSelection(selected, rowCount, press, true);
    if (press.any && !press.autoRepeat && press.enter) {
      if (selected < (int)categories.size()) return categories[selected];
      String typed;
      if (groceryAskForText("NEW CATEGORY", "Category name (e.g. Bakery):", typed)) {
        std::string cleaned = groceryCleanName(typed.c_str(), 20);
        if (!cleaned.empty()) return cleaned;
      }
    }
    clearScreen(); drawStatusBar("CATEGORY");
    const int rows = 6, rowHeight = 16, firstRowY = 19;
    top = min(selected, max(top, selected - rows + 1));
    for (int row = 0; row < rows && top + row < rowCount; ++row) {
      int item = top + row, y = firstRowY + row * rowHeight;
      if (item < (int)categories.size())
        drawListRow(y, rowHeight - 1, item == selected, categories[item].c_str(), "", theme.normal, theme.info, 0);
      else
        drawListRow(y, rowHeight - 1, item == selected, "+ New category...", "", theme.accent, theme.accent, 0);
    }
    drawHintBar(";. move  OK choose  DEL cancel");
    presentFrame(); waitForNextFrame();
  }
}

// On-device master list editor: add, edit, or delete items saved straight to /deckos/grocery/items.txt.
static bool groceryEditMasterList(std::vector<GroceryListEntry>& master) {
  bool modified = false;
  int selected = 0, top = 0;
  const char* toastText = nullptr; uint32_t toastUntilMs = 0;
  auto save = [&](const char* okMsg) {
    String err;
    if (grocerySaveMasterList(master, err)) { modified = true; toastText = okMsg; }
    else { toastText = "Save failed"; logf(LEVEL_WARN, "GROCERY", "save items.txt failed: %s", err.c_str()); }
    toastUntilMs = millis() + 1800;
  };
  groceryWaitForKeysUp();
  for (;;) {
    M5Cardputer.update(); serviceNetwork();
    KeyPress press = readNavigationKey();
    char letter = (char)tolower((unsigned char)press.typedCharacter);
    if (press.any && press.back) return modified;
    if (press.any && (press.up || press.down) && !master.empty())
      selected = stepListSelection(selected, (int)master.size(), press, true);
    if (press.any && !press.autoRepeat && (letter == 'a' || letter == 'n')) {
      std::string defaultCat = master.empty() ? "Groceries" : master[selected].category;
      std::string category = groceryPickCategory(master, defaultCat);
      if (!category.empty()) {
        String typed;
        if (groceryAskForText("ADD ITEM", String("[") + category.c_str() + "] Item name:", typed)) {
          std::string cleaned = groceryCleanName(typed.c_str(), 48);
          if (!cleaned.empty()) {
            master.push_back({ category, cleaned });
            selected = (int)master.size() - 1;
            save("Added");
          }
        }
      }
      groceryWaitForKeysUp();
    } else if (press.any && !press.autoRepeat && (press.enter || letter == 'e') && !master.empty()) {
      const String before = groceryText(master[selected].name);
      String typed = before;
      if (groceryAskForText("EDIT ITEM", "Item name:", typed) && typed != before) {
        std::string cleaned = groceryCleanName(typed.c_str(), 48);
        if (!cleaned.empty()) {
          master[selected].name = cleaned;
          save("Updated item");
        }
      }
      groceryWaitForKeysUp();
    } else if (press.any && !press.autoRepeat && letter == 'c' && !master.empty()) {
      std::string newCat = groceryPickCategory(master, master[selected].category);
      if (!newCat.empty()) { master[selected].category = newCat; save("Moved category"); }
      groceryWaitForKeysUp();
    } else if (press.any && !press.autoRepeat && letter == 'd' && !master.empty()) {
      if (askYesNo("DELETE ITEM", String("Remove ") + groceryText(master[selected].name) + "?")) {
        master.erase(master.begin() + selected);
        if (selected >= (int)master.size()) selected = max(0, (int)master.size() - 1);
        save("Deleted item");
      }
      groceryWaitForKeysUp();
    }

    clearScreen();
    char header[28];
    snprintf(header, sizeof(header), "EDIT LIST (%u)", (unsigned)master.size());
    drawStatusBar(header);
    if (master.empty()) {
      drawMessagePanel("LIST IS EMPTY", "Press A to add an item", "or delete items.txt on SD", false);
    } else {
      const int rows = 6, rowHeight = 16, firstRowY = 19;
      top = min(selected, max(top, selected - rows + 1));
      for (int row = 0; row < rows && top + row < (int)master.size(); ++row) {
        int item = top + row, y = firstRowY + row * rowHeight;
        drawListRow(y, rowHeight - 1, item == selected, master[item].name.c_str(),
                    groceryText(master[item].category), theme.normal, theme.info, 92);
      }
    }
    if (toastText && millis() < toastUntilMs) drawToast(toastText);
    drawHintBarPages("A add  OK edit  D delete", "C category  DEL done");
    presentFrame(); waitForNextFrame();
  }
}

static void groceryDrawStartScreen(size_t itemCount, int answered, bool hasLastList, int lastListItems) {
  clearScreen();
  drawStatusBar("GROCERY");
  screenCanvas.fillRoundRect(4, STATUS_BAR_HEIGHT + 3, 80, 80, 6, theme.dark);
  drawGroceryIcon(screenCanvas, ICON_GENERIC, 44, STATUS_BAR_HEIGHT + 43, 64, groceryIconColors());
  screenCanvas.setTextDatum(top_left);
  screenCanvas.setFont(&fonts::FreeSansBold9pt7b);
  screenCanvas.setTextColor(theme.bright);
  screenCanvas.drawString("GROCERIES", 92, 22);
  screenCanvas.setFont(FONT_BODY);
  screenCanvas.setTextColor(theme.normal);
  char line[48];
  snprintf(line, sizeof(line), "%u items", (unsigned)itemCount);
  screenCanvas.drawString(line, 92, 44);
  if (answered > 0) {
    screenCanvas.setTextColor(theme.accent);
    snprintf(line, sizeof(line), "%d answered", answered);
    screenCanvas.drawString(line, 92, 62);
  }
  if (hasLastList) {
    screenCanvas.setFont(FONT_SMALL);
    screenCanvas.setTextColor(theme.dim);
    snprintf(line, sizeof(line), "Last list: %d to buy", lastListItems);
    screenCanvas.drawString(line, 92, 82);
  }
  int x = 92;
  const char* choices[2][2] = { { "OK", answered > 0 ? "carry on" : "start" }, { "E", "edit list" } };
  screenCanvas.setFont(FONT_SMALL);
  for (const auto& choice : choices) { x += drawHintCap(choice[0], x, 108) + 3; screenCanvas.setTextColor(theme.info); screenCanvas.drawString(choice[1], x, 108); x += screenCanvas.textWidth(choice[1]) + 10; }
  drawHintBarPages(answered > 0 ? "OK continue  E edit list" : "OK start  E edit list", "N reset  L last  P phone  ESC back");
  presentFrame();
}

static int groceryCountItemsInListText(const std::string& listText) {
  int count = 0;
  size_t position = 0;
  while ((position = listText.find("\n- ", position)) != std::string::npos) { ++count; position += 3; }
  return count;
}

void runGroceryApp() {
  if (!requireSdCard("GROCERY")) return;
  SD.mkdir("/deckos");
  SD.mkdir(GROCERY_FOLDER);
  groceryEnsureReadme();
  logf(LEVEL_INFO, "GROCERY", "opened, %s", memorySnapshot().c_str());
  std::vector<GroceryListEntry> master = groceryLoadMasterList();
  GrocerySession session;
  std::string savedRun;
  bool resumed = groceryReadFile(groceryPath("session.txt"), savedRun) && session.restore(master, savedRun) && session.hasProgress();
  if (!resumed) session.startFresh(master);
  groceryWaitForKeysUp();
  for (;;) {
    M5Cardputer.update();
    std::string lastList;
    bool hasLastList = false;
    static int lastListItems = 0;
    {
      static uint32_t lastCheckMs = 0;
      static bool cachedHasLastList = false;
      if (!lastCheckMs || millis() - lastCheckMs > 3000) {
        lastCheckMs = millis();
        cachedHasLastList = groceryReadFile(groceryPath("last-list.txt"), lastList, 8 * 1024);
        if (cachedHasLastList) lastListItems = groceryCountItemsInListText(lastList);
      }
      hasLastList = cachedHasLastList;
    }
    groceryDrawStartScreen(session.items.size(), session.hasProgress() ? session.answeredCount() : 0, hasLastList, lastListItems);
    KeyPress press = readNavigationKey();
    if (press.any && !press.autoRepeat) {
      char letter = (char)tolower((unsigned char)press.typedCharacter);
      if (press.back) {
        flushLogToSd();
        return;
      }
      if (press.enter) {
        if (groceryRunChecklist(session) == GROCERY_CHECKLIST_FINISHED) return;
        groceryWaitForKeysUp();
      } else if (letter == 'e') {
        if (groceryEditMasterList(master)) {
          if (!session.hasProgress()) session.startFresh(master);
          else {
            std::string cur = session.serialize();
            session.restore(master, cur);
          }
        }
        groceryWaitForKeysUp();
      } else if (letter == 'n' && session.hasProgress()) {
        if (askYesNo("START OVER", "Throw away the answers so far and start again?")) {
          master = groceryLoadMasterList();
          session.startFresh(master);
          String errorMessage;
          SD.remove(groceryPath("session.txt"));
        }
        groceryWaitForKeysUp();
      } else if (letter == 'l' && hasLastList) {
        std::string listText;
        if (groceryReadFile(groceryPath("last-list.txt"), listText, 8 * 1024)) groceryDeliver(listText, groceryCountItemsInListText(listText));
        groceryWaitForKeysUp();
      } else if (letter == 'p') {
        bool firstTime = false;
        String errorMessage;
        String topic = groceryTopic(firstTime, errorMessage);
        if (topic.length()) groceryShowPhoneSetup(topic, 0);
        else groceryShowMessageUntilKey("PHONE SETUP", errorMessage, "", true, "Any key");
        groceryWaitForKeysUp();
      }
    }
    waitForNextFrame();
  }
}
