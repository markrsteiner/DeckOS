// =====================================================================
//  IR REMOTE: built-in Flipper-IRDB library (CC0-1.0, 43 devices across
//  7 categories), "+ FIND MY DEVICE" code-stepping wizard, and SD card
//  Flipper ".ir" file loading/saving under /deckos/remote/.
// =====================================================================
#pragma once
#include "core.h"
#include "remote_profiles.h"
#include "remote_shortcuts.h"
#include "ir_frames.h"
#include "ir_file_parser.h"
#include <esp32-hal-rmt.h>
#include <driver/gpio.h>
#include <algorithm>
#include <memory>
#include <new>

static const char* IR_REMOTE_FOLDER = "/deckos/remote";
static const char* IR_REMOTE_README = "/deckos/remote/README.txt";

// RMT runs at 500 kHz (2 us per tick); one symbol half holds at most 32767 ticks.
bool sendRemoteKey(int pin, uint8_t khz, const RemoteKey& key) {
  constexpr uint32_t max_ticks = 32767;
  const size_t broadlink_length = key.format == IrFormat::Broadlink ? key.count : 0;
  size_t capacity = key.format == IrFormat::Broadlink ? broadlink_length + 4u : 128u;
  std::unique_ptr<rmt_data_t[]> frame(new (std::nothrow) rmt_data_t[capacity]());
  if (!frame) return false;
  size_t count = 0;
  auto pair = [&](uint32_t mark_us, uint32_t space_us) {
    uint32_t mark_ticks = min<uint32_t>((mark_us + 1) / 2, max_ticks), space_ticks = (space_us + 1) / 2;
    if (count >= capacity) return false;
    frame[count].level0 = 1;
    frame[count].duration0 = mark_ticks;
    frame[count].level1 = 0;
    frame[count].duration1 = min(space_ticks, max_ticks);
    ++count;
    space_ticks -= min(space_ticks, max_ticks);
    while (space_ticks) {
      if (count >= capacity) return false;
      uint32_t first_half = min(space_ticks, max_ticks);
      space_ticks -= first_half;
      uint32_t second_half = min(space_ticks, max_ticks);
      space_ticks -= second_half;
      frame[count].level0 = 0; frame[count].duration0 = first_half;
      frame[count].level1 = 0; frame[count].duration1 = second_half ? second_half : 1;
      ++count;
    }
    return true;
  };
  if (key.format == IrFormat::Broadlink) {
    for (size_t i = 0; i < broadlink_length; i += 2) {
      uint32_t mark_us = (uint32_t)((uint64_t)key.pulses[i] * 1000000u / 32768u);
      uint32_t space_us = i + 1 < broadlink_length ? (uint32_t)((uint64_t)key.pulses[i + 1] * 1000000u / 32768u) : 0;
      if (!pair(mark_us, space_us)) return false;
    }
  } else if (key.format == IrFormat::Raw) {
    for (size_t i = 0; i < key.count; i += 2)
      if (!pair(key.pulses[i], i + 1 < key.count ? key.pulses[i + 1] : 0)) return false;
  } else if (key.format == IrFormat::Sony12 || key.format == IrFormat::Sony15) {
    int bits = key.format == IrFormat::Sony12 ? 12 : 15;
    for (int repeat = 0; repeat < 3; ++repeat) {
      pair(2400, 600);
      int elapsed = 3000;
      for (int bit = 0; bit < bits; ++bit) {
        int mark = key.word & (1UL << bit) ? 1200 : 600;
        elapsed += mark;
        pair(mark, bit + 1 < bits ? 600 : repeat < 2 ? 45000 - elapsed : 0);
        elapsed += 600;
      }
    }
  } else {
    pair(key.format == IrFormat::Samsung ? 4500 : 9000, 4500);
    for (int bit = 0; bit < 32; ++bit) pair(560, key.word & (1UL << bit) ? 1690 : 560);
    pair(560, 0);
  }
  gpio_set_drive_capability((gpio_num_t)pin, (gpio_drive_cap_t)(irPinDriveStrength(irPowerLevel) % GPIO_DRIVE_CAP_MAX));
  return rmtSetCarrier(pin, true, false, khz * 1000u, irCarrierDuty(irPowerLevel)) && rmtWrite(pin, frame.get(), count, 1500);
}

// Legacy overload kept for convenience
bool sendRemoteKey(int pin, const RemoteProfile& profile, const RemoteKey& key) {
  return sendRemoteKey(pin, profile.khz, key);
}

// ---------------------------------------------------------------- runtime remote representation (SD + built-in)
struct ActiveRemoteKey {
  String label;
  IrFormat format = IrFormat::Raw;
  uint32_t word = 0;
  uint8_t khz = 38;
  std::vector<uint16_t> rawPulses;   // Raw only
  const uint16_t* staticPulses = nullptr;
  uint16_t staticCount = 0;
  char shortcut_key = 0;

  RemoteKey asRemoteKey() const {
    RemoteKey k;
    k.label = label.c_str();
    k.format = format;
    k.word = word;
    if (staticPulses) { k.pulses = staticPulses; k.count = staticCount; }
    else if (!rawPulses.empty()) { k.pulses = rawPulses.data(); k.count = (uint16_t)rawPulses.size(); }
    k.shortcut_key = shortcut_key;
    return k;
  }
};

struct ActiveRemote {
  String label;
  String filePath;     // non-empty if saved on SD
  uint8_t khz = 38;
  std::vector<ActiveRemoteKey> keys;
};

struct SavedIrEntry { String name, path; };

static ActiveRemote activeRemoteFromBuiltIn(int profileIndex) {
  ActiveRemote out;
  const RemoteProfile& p = remotes[profileIndex];
  out.label = p.label;
  out.khz = p.khz;
  for (int i = 0; i < p.count; ++i) {
    ActiveRemoteKey k;
    k.label = p.keys[i].label;
    k.format = p.keys[i].format;
    k.word = p.keys[i].word;
    k.khz = p.khz;
    k.staticPulses = p.keys[i].pulses;
    k.staticCount = p.keys[i].count;
    k.shortcut_key = p.keys[i].shortcut_key;
    out.keys.push_back(std::move(k));
  }
  return out;
}

static char autoShortcutForLabel(const String& label, String& used) {
  String upper = label; upper.toUpperCase();
  auto tryPick = [&](char ch) -> char {
    if (used.indexOf(ch) >= 0) return 0;
    used += ch;
    return ch;
  };
  if (upper == "POWER" || upper == "PWR ON") return tryPick('p');
  if (upper == "PWR OFF") return tryPick('x');
  if (upper == "MUTE") return tryPick('m');
  if (upper.indexOf("VOL +") >= 0 || upper.indexOf("SPEED +") >= 0 || upper.indexOf("TEMP +") >= 0 || upper.indexOf("BRIGHT +") >= 0) return tryPick('=');
  if (upper.indexOf("VOL -") >= 0 || upper.indexOf("SPEED -") >= 0 || upper.indexOf("TEMP -") >= 0 || upper.indexOf("BRIGHT -") >= 0) return tryPick('-');
  if (upper == "CH +") return tryPick(']');
  if (upper == "CH -") return tryPick('[');
  if (upper == "UP") return tryPick(';');
  if (upper == "DOWN") return tryPick('.');
  if (upper == "LEFT") return tryPick(',');
  if (upper == "RIGHT") return tryPick('/');
  if (upper == "OK" || upper == "ENTER") return tryPick('\n');
  if (upper == "MENU") return tryPick('u');
  if (upper == "BACK" || upper == "EXIT") return tryPick('b');
  if (upper == "HOME") return tryPick('h');
  if (upper == "INPUT" || upper == "SOURCE") return tryPick('i');
  if (upper == "MODE") return tryPick('o');
  if (upper == "SWING") return tryPick('w');
  if (upper == "TIMER") return tryPick('t');
  static const char fallback[] = "1234567890qdfjknsvz";
  for (const char* p = fallback; *p; ++p) if (char c = tryPick(*p)) return c;
  return 0;
}

static bool loadActiveRemoteFromIrFile(const String& path, const String& displayName, ActiveRemote& out) {
  File file = SD.open(path, FILE_READ);
  if (!file) return false;
  IrFileParser parser;
  char lineBuf[IR_FILE_MAX_LINE + 1];
  while (file.available()) {
    size_t len = 0;
    bool cut = false;
    while (file.available()) {
      int ch = file.read();
      if (ch < 0 || ch == '\n') break;
      if (ch == '\r') continue;
      if (len < IR_FILE_MAX_LINE) lineBuf[len++] = (char)ch;
      else cut = true;
    }
    lineBuf[len] = 0;
    parser.feedLine(std::string(lineBuf, len), cut);
  }
  file.close();
  parser.finish();
  if (parser.keys.empty()) return false;
  out = ActiveRemote();
  out.label = displayName;
  out.filePath = path;
  out.khz = parser.keys[0].carrier_khz;
  String used;
  for (auto& pk : parser.keys) {
    ActiveRemoteKey k;
    k.label = pk.label.c_str();
    k.format = pk.format;
    k.word = pk.word;
    k.khz = pk.carrier_khz;
    k.rawPulses = std::move(pk.pulses);
    out.keys.push_back(std::move(k));
  }
  for (ActiveRemoteKey& k : out.keys)   // number buttons first: 1 sends 1
    if (k.label.length() == 1 && isdigit((unsigned char)k.label[0]) && used.indexOf(k.label[0]) < 0) { k.shortcut_key = k.label[0]; used += k.label[0]; }
  for (ActiveRemoteKey& k : out.keys) if (!k.shortcut_key) k.shortcut_key = autoShortcutForLabel(k.label, used);
  return true;
}

static String makeSafeIrFileName(const String& name) {
  String safe;
  for (size_t i = 0; i < name.length() && safe.length() < 32; ++i) {
    char c = name[i];
    if (isalnum((unsigned char)c) || c == ' ' || c == '-' || c == '_') safe += c;
  }
  safe.trim();
  if (!safe.length()) safe = "Remote";
  return safe;
}

static void writeIrFileHeaderByte(Print& f, uint32_t word, bool isNecExt, bool isSamsung, bool isSony12, bool isSony15) {
  uint8_t b0 = word & 0xFF, b1 = (word >> 8) & 0xFF, b2 = (word >> 16) & 0xFF, b3 = (word >> 24) & 0xFF;
  char line[64];
  if (isSony12 || isSony15) {
    uint8_t cmd = word & 0x7F;
    uint8_t addr = (uint8_t)((word >> 7) & (isSony12 ? 0x1F : 0xFF));
    snprintf(line, sizeof(line), "protocol: %s\naddress: %02X 00 00 00\ncommand: %02X 00 00 00\n",
             isSony12 ? "SIRC" : "SIRC15", addr, cmd);
  } else if (isSamsung) {
    snprintf(line, sizeof(line), "protocol: Samsung32\naddress: %02X 00 00 00\ncommand: %02X 00 00 00\n", b0, b2);
  } else if (isNecExt) {
    snprintf(line, sizeof(line), "protocol: NECext\naddress: %02X %02X 00 00\ncommand: %02X %02X 00 00\n", b0, b1, b2, b3);
  }
  f.print(line);
}

static bool saveRemoteToIrFile(const RemoteProfile& profile, const String& friendlyName, String& outPath) {
  if (!sdCardMounted) return false;
  SD.mkdir("/deckos");
  SD.mkdir(IR_REMOTE_FOLDER);
  String safe = makeSafeIrFileName(friendlyName);
  outPath = String(IR_REMOTE_FOLDER) + "/" + safe + ".ir";
  CardSave f(outPath);
  if (!f) return false;
  f.print("Filetype: IR signals file\nVersion: 1\n");
  for (int i = 0; i < profile.count; ++i) {
    const RemoteKey& k = profile.keys[i];
    f.print("#\nname: ");
    f.print(k.label);
    f.print("\n");
    if (k.format == IrFormat::Raw && k.pulses && k.count >= 2) {
      f.print("type: raw\nfrequency: ");
      f.print((unsigned long)profile.khz * 1000UL);
      f.print("\nduty_cycle: 0.330000\ndata:");
      for (uint16_t p = 0; p < k.count; ++p) {
        f.print(' ');
        f.print(k.pulses[p]);
      }
      f.print("\n");
    } else if (k.format == IrFormat::NecExtended || k.format == IrFormat::Samsung ||
               k.format == IrFormat::Sony12 || k.format == IrFormat::Sony15) {
      f.print("type: parsed\n");
      writeIrFileHeaderByte(f, k.word,
                            k.format == IrFormat::NecExtended,
                            k.format == IrFormat::Samsung,
                            k.format == IrFormat::Sony12,
                            k.format == IrFormat::Sony15);
    }
  }
  return f.finish();
}

static void irEnsureReadme() {
  if (!sdCardMounted || SD.exists(IR_REMOTE_README)) return;
  SD.mkdir("/deckos");
  SD.mkdir(IR_REMOTE_FOLDER);
  File f = SD.open(IR_REMOTE_README, FILE_WRITE);
  if (!f) return;
  f.print(
    "DeckOS IR Remotes (/deckos/remote)\n"
    "=======================================\n\n"
    "Drop Flipper-IRDB .ir files right into this folder and they will\n"
    "appear automatically in the IR REMOTE app!\n\n"
    "Supported protocols: NEC, NECext, Samsung32, SIRC (12-bit), SIRC15, raw.\n"
    "You can also use '+ FIND MY DEVICE' in the IR REMOTE app to test codes\n"
    "from the built-in library and save the one that works here.\n\n"
    "Source for built-in library:\n"
    "  https://github.com/Lucaslhm/Flipper-IRDB  (CC0-1.0 Public Domain)\n"
  );
  f.close();
}

static void listSavedIrRemotes(std::vector<SavedIrEntry>& out) {
  out.clear();
  if (!sdCardMounted) return;
  File dir = SD.open(IR_REMOTE_FOLDER);
  if (!dir || !dir.isDirectory()) return;
  for (File entry = dir.openNextFile(); entry; entry = dir.openNextFile()) {
    if (!entry.isDirectory()) {
      String name = entry.name();
      int slash = name.lastIndexOf('/');
      if (slash >= 0) name = name.substring(slash + 1);
      String lower = name; lower.toLowerCase();
      if (lower.endsWith(".ir") && !name.startsWith(".")) {
        String display = name.substring(0, name.length() - 3);
        out.push_back({ display, String(IR_REMOTE_FOLDER) + "/" + name });
      }
    }
    entry.close();
  }
  dir.close();
  std::sort(out.begin(), out.end(), [](const SavedIrEntry& a, const SavedIrEntry& b) {
    return a.name.compareTo(b.name) < 0;
  });
}

// ---------------------------------------------------------------- UI helpers
static void drawActiveRemoteShortcuts(const ActiveRemote& remote, const char* flash_text, bool flash_ok) {
  screenCanvas.setTextDatum(middle_center);
  screenCanvas.setFont(FONT_BODY);
  if (flash_text) {
    screenCanvas.fillRoundRect(40, 19, SCREEN_WIDTH - 80, 20, 4, flash_ok ? theme.bright : theme.alert);
    screenCanvas.setTextColor(theme.background);
    screenCanvas.drawString(flash_text, SCREEN_WIDTH / 2, 29);
  } else {
    screenCanvas.setTextColor(theme.dim);
    screenCanvas.drawString("press a key to send", SCREEN_WIDTH / 2, 29);
  }
  screenCanvas.setFont(FONT_SMALL);
  screenCanvas.setTextDatum(top_left);
  int count = (int)remote.keys.size();
  int columns = count > 16 ? 3 : 2, column_width = (SCREEN_WIDTH - 8) / columns;
  for (int index = 0; index < count && index < columns * 8; ++index) {
    int x = 6 + (index / 8) * column_width, y = 44 + (index % 8) * 9;
    char key_name[4];
    remoteKeyName(remote.keys[index].shortcut_key, key_name);
    screenCanvas.setTextColor(theme.info);
    screenCanvas.drawString(key_name, x, y);
    screenCanvas.setTextColor(theme.normal);
    screenCanvas.drawString(fitTextToWidth(remote.keys[index].label, column_width - 28), x + 24, y);
  }
}

static bool irInitHardware(bool& initialized, int pin) {
  if (initialized) return true;
  m5::board_t board = M5.getBoard();
  if (board == m5::board_t::board_M5CardputerADV || board == m5::board_t::board_M5Cardputer) {
    initialized = rmtInit(pin, RMT_TX_MODE, RMT_MEM_NUM_BLOCKS_1, 500000);
  }
  return initialized;
}

static void runActiveRemoteScreen(const ActiveRemote& remote, int builtInIndex, bool& initialized, int pin) {
  int button = 0;
  bool showingList = false;
  const char* sent = nullptr;
  String sentBuf;
  bool ok = false;
  uint32_t sentAt = 0, lastSendMs = 0, holdStartedMs = 0;
  int holdingButton = -1;
  const char* toastText = nullptr;
  uint32_t toastUntilMs = 0;

  auto sendIdx = [&](int idx) {
    if (idx < 0 || idx >= (int)remote.keys.size()) return;
    irInitHardware(initialized, pin);
    const ActiveRemoteKey& cmd = remote.keys[idx];
    ok = initialized && sendRemoteKey(pin, cmd.khz, cmd.asRemoteKey());
    sentBuf = cmd.label;
    sent = sentBuf.c_str();
    sentAt = millis();
    lastSendMs = sentAt;
    logf(ok ? LEVEL_INFO : LEVEL_WARN, "IR", "%s %s %s", remote.label.c_str(), cmd.label.c_str(), ok ? "sent" : "unavailable");
  };

  for (;;) {
    M5Cardputer.update();
    serviceNetwork();
    KeyPress key = readNavigationKey();
    if (!M5Cardputer.Keyboard.isPressed()) holdingButton = -1;
    const uint32_t keyTimeMs = millis();

    if (key.back) {
      if (showingList) showingList = false;
      else return;
    } else if (!showingList && key.any) {
      char typed = key.enter ? SHORTCUT_ENTER : key.up ? ';' : key.down ? '.' : key.left ? ',' : key.right ? '/' : key.typedCharacter;
      char letter = normalizeRemoteKey(typed);
      if (letter == 'l') { showingList = true; button = 0; }
      else if (letter == 's' && builtInIndex >= 0 && !key.autoRepeat) {
        String friendly = remotes[builtInIndex].label;
        if (promptForText("SAVE REMOTE", "Save name to SD:", friendly, 28, false)) {
          String savedPath;
          if (saveRemoteToIrFile(remotes[builtInIndex], friendly, savedPath)) toastText = "Saved to SD!";
          else toastText = "SD card needed";
          toastUntilMs = millis() + 2000;
        }
      } else if (letter == 'y') {
        int testBtn = max(0, remoteButtonForKey(remote.keys.data(), (int)remote.keys.size(), '-'));
        int sends = 0, failures = 0;
        uint32_t lastSend = 0;
        for (;;) {
          M5Cardputer.update();
          if (readNavigationKey().any) break;
          if (millis() - lastSend > 400) { lastSend = millis(); sendIdx(testBtn); ++sends; failures += !ok; }
          clearScreen(); drawStatusBar("IR TEST SIGNAL");
          drawMessagePanel(remote.keys[testBtn].label.c_str(), "View LED on phone camera",
                           (String(sends) + " sent, " + failures + " failed").c_str(), false);
          drawHintBar("any key stop");
          presentFrame(); waitForNextFrame();
        }
        sent = nullptr;
      } else if (typed) {
        int target = remoteButtonForKey(remote.keys.data(), (int)remote.keys.size(), typed);
        if (target < 0) {
          if (!key.autoRepeat) { sent = "no such button"; ok = false; sentAt = millis(); }
        } else if (!key.autoRepeat) {
          if (keyTimeMs - lastSendMs >= IR_MIN_GAP_BETWEEN_SENDS_MS) { sendIdx(target); holdingButton = target; holdStartedMs = keyTimeMs; }
        } else if (target == holdingButton && irKeyRepeatsWhenHeld(remote.keys[target].label.c_str()) &&
                   keyTimeMs - holdStartedMs >= IR_HOLD_DELAY_MS && keyTimeMs - lastSendMs >= irRepeatEveryMs(irHoldSpeed)) {
          sendIdx(target);
        }
      }
    } else if (showingList) {
      if (key.up) button = max(0, button - 1);
      if (key.down) button = min((int)remote.keys.size() - 1, button + 1);
      if (key.enter && keyTimeMs - lastSendMs >= IR_MIN_GAP_BETWEEN_SENDS_MS) sendIdx(button);
    }

    clearScreen();
    drawStatusBar(remote.label.c_str());
    bool flashing = sent && millis() - sentAt < 1400;
    if (!showingList) {
      drawActiveRemoteShortcuts(remote, flashing ? sent : nullptr, ok);
      if (toastText && millis() < toastUntilMs) drawToast(toastText);
      drawHintBar(builtInIndex >= 0 ? "L list  S save  Y test  DEL back" : "L list  Y test  DEL back");
    } else {
      int rows = (int)remote.keys.size();
      int first = max(0, button - 5);
      beginListRows(18, 16, button - first);
      for (int row = 0; row < 6 && first + row < rows; ++row) {
        int i = first + row;
        drawListRow(18 + row * 16, 16, i == button, remote.keys[i].label.c_str(), "", theme.normal, theme.info, 0);
      }
      if (flashing) drawToast(ok ? "IR sent" : "IR unavailable");
      drawHintBar("OK send  DEL shortcuts");
    }
    presentFrame();
    waitForNextFrame();
  }
}

static int pickIrCategory(const char* title) {
  int selected = 0, top = 0;
  for (;;) {
    M5Cardputer.update(); serviceNetwork();
    KeyPress key = readNavigationKey();
    if (key.back) return -1;
    selected = stepListSelection(selected, irCategoryCount, key, true);
    if (key.enter) return selected;
    clearScreen(); drawStatusBar(title);
    const int rows = 6, rowH = 16, listTop = 18;
    top = min(selected, max(top, selected - rows + 1));
    beginListRows(listTop, rowH, selected - top);
    for (int row = 0; row < rows && top + row < irCategoryCount; ++row) {
      int cat = top + row;
      int cnt = 0;
      for (int p = 0; p < builtInRemoteCount; ++p) if (!strcmp(remotes[p].category, irCategories[cat])) ++cnt;
      drawListRow(listTop + row * rowH, rowH, cat == selected, irCategories[cat], String(cnt), theme.normal, theme.info, 28);
    }
    drawHintBar(";. move  OK choose  DEL back");
    presentFrame(); waitForNextFrame();
  }
}

// "+ FIND MY DEVICE": pick category -> step through codes firing each -> save the one that works as a named remote.
static bool runIrFindMyDevice(bool& initialized, int pin, String& savedPathOut, String& savedNameOut) {
  int cat = pickIrCategory("FIND MY DEVICE");
  if (cat < 0) return false;
  std::vector<int> matches;
  for (int i = 0; i < builtInRemoteCount; ++i)
    if (!strcmp(remotes[i].category, irCategories[cat])) matches.push_back(i);
  if (matches.empty()) return false;

  int idx = 0;
  int testKeyOffset = 0;
  const char* flash = nullptr;
  bool flashOk = false;
  uint32_t flashAt = 0;

  auto pickTestKey = [&](const RemoteProfile& prof) -> int {
    int candidates[4] = { -1, -1, -1, -1 };
    int n = 0;
    for (int i = 0; i < prof.count && n < 4; ++i) {
      String lbl = prof.keys[i].label;
      if (lbl == "POWER" || lbl == "PWR ON" || lbl == "MUTE" || lbl == "VOL +" || lbl == "SPEED +" || lbl == "TEMP +")
        candidates[n++] = i;
    }
    if (n == 0) return 0;
    return candidates[testKeyOffset % n];
  };

  for (;;) {
    M5Cardputer.update(); serviceNetwork();
    KeyPress key = readNavigationKey();
    char ch = (char)tolower((unsigned char)key.typedCharacter);
    const RemoteProfile& prof = remotes[matches[idx]];
    int testKey = pickTestKey(prof);

    if (key.back) return false;
    if (key.left || key.up) { idx = (idx + (int)matches.size() - 1) % (int)matches.size(); testKeyOffset = 0; flash = nullptr; }
    if (key.right || key.down) { idx = (idx + 1) % (int)matches.size(); testKeyOffset = 0; flash = nullptr; }
    if (ch == 't' && !key.autoRepeat) { ++testKeyOffset; flash = nullptr; }
    if ((key.enter || key.space) && !key.autoRepeat) {
      irInitHardware(initialized, pin);
      flashOk = initialized && sendRemoteKey(pin, prof, prof.keys[testKey]);
      flash = flashOk ? "FIRED! Did it react?" : "IR unavailable";
      flashAt = millis();
      logf(flashOk ? LEVEL_INFO : LEVEL_WARN, "IR-FIND", "%s %s %s", prof.label, prof.keys[testKey].label, flashOk ? "sent" : "fail");
    }
    if (ch == 's' && !key.autoRepeat) {
      String name = prof.label;
      if (promptForText("SAVE REMOTE", "Name for this remote:", name, 28, false)) {
        String outPath;
        if (saveRemoteToIrFile(prof, name, outPath)) {
          savedPathOut = outPath;
          savedNameOut = name;
          return true;
        }
        flash = "Need SD card to save"; flashOk = false; flashAt = millis();
      }
    }

    clearScreen();
    char hdr[32];
    snprintf(hdr, sizeof(hdr), "%s %d/%d", irCategories[cat], idx + 1, (int)matches.size());
    drawStatusBar(hdr);

    screenCanvas.fillRoundRect(8, 22, SCREEN_WIDTH - 16, 74, 5, theme.dark);
    screenCanvas.drawRoundRect(8, 22, SCREEN_WIDTH - 16, 74, 5, theme.dim);
    screenCanvas.setTextDatum(top_center);
    screenCanvas.setFont(&fonts::FreeMonoBold9pt7b);
    screenCanvas.setTextColor(theme.bright);
    screenCanvas.drawString(fitTextToWidth(prof.label, SCREEN_WIDTH - 28), SCREEN_WIDTH / 2, 30);

    screenCanvas.setFont(FONT_BODY);
    screenCanvas.setTextColor(theme.accent);
    String btnLine = String("Test: ") + prof.keys[testKey].label + "   (" + String(prof.count) + " keys)";
    screenCanvas.drawString(btnLine, SCREEN_WIDTH / 2, 52);

    screenCanvas.setFont(FONT_SMALL);
    if (flash && millis() - flashAt < 1800) {
      screenCanvas.setTextColor(flashOk ? theme.good : theme.alert);
      screenCanvas.drawString(flash, SCREEN_WIDTH / 2, 74);
    } else {
      screenCanvas.setTextColor(theme.info);
      screenCanvas.drawString("Point at device & press OK", SCREEN_WIDTH / 2, 74);
    }

    screenCanvas.setTextDatum(top_center);
    screenCanvas.setTextColor(theme.dim);
    screenCanvas.drawString("S saves this remote when it works", SCREEN_WIDTH / 2, 106);

    drawHintBarPages("OK fire  ,/ next  S save", "T button  DEL back");
    presentFrame(); waitForNextFrame();
  }
}

static void runIrBrowseLibrary(bool& initialized, int pin) {
  for (;;) {
    int cat = pickIrCategory("IR LIBRARY");
    if (cat < 0) return;
    std::vector<int> matches;
    for (int i = 0; i < builtInRemoteCount; ++i)
      if (!strcmp(remotes[i].category, irCategories[cat])) matches.push_back(i);
    int selected = 0, top = 0;
    for (;;) {
      M5Cardputer.update(); serviceNetwork();
      KeyPress key = readNavigationKey();
      if (key.back) break;
      selected = stepListSelection(selected, (int)matches.size(), key, true);
      if (key.enter && !matches.empty()) {
        int profIdx = matches[selected];
        ActiveRemote ar = activeRemoteFromBuiltIn(profIdx);
        runActiveRemoteScreen(ar, profIdx, initialized, pin);
      }
      clearScreen(); drawStatusBar(irCategories[cat]);
      const int rows = 6, rowH = 16, listTop = 18;
      top = min(selected, max(top, selected - rows + 1));
      beginListRows(listTop, rowH, selected - top);
      for (int row = 0; row < rows && top + row < (int)matches.size(); ++row) {
        int idx = top + row;
        const RemoteProfile& p = remotes[matches[idx]];
        drawListRow(listTop + row * rowH, rowH, idx == selected, p.label, String(p.count) + " keys", theme.normal, theme.info, 66);
      }
      drawHintBar(";. move  OK open  DEL categories");
      presentFrame(); waitForNextFrame();
    }
  }
}

void runRemoteApp() {
  if (sdCardMounted) recoverSdFolder(IR_REMOTE_FOLDER);
  constexpr int pin = 44;
  bool initialized = false;
  irEnsureReadme();
  std::vector<SavedIrEntry> saved;
  listSavedIrRemotes(saved);
  int selected = 0, top = 0;

  for (;;) {
    M5Cardputer.update();
    serviceNetwork();
    KeyPress key = readNavigationKey();
    char ch = (char)tolower((unsigned char)key.typedCharacter);
    int totalRows = 2 + (int)saved.size();   // 0: Find My Device, 1: Browse Library, 2..: SD .ir remotes

    if (key.back) break;
    selected = stepListSelection(selected, totalRows, key, true);

    if (key.enter) {
      if (selected == 0) {
        String savedPath, savedName;
        if (runIrFindMyDevice(initialized, pin, savedPath, savedName)) {
          listSavedIrRemotes(saved);
          ActiveRemote ar;
          if (loadActiveRemoteFromIrFile(savedPath, savedName, ar)) runActiveRemoteScreen(ar, -1, initialized, pin);
        }
      } else if (selected == 1) {
        runIrBrowseLibrary(initialized, pin);
        listSavedIrRemotes(saved);
      } else {
        int sIdx = selected - 2;
        ActiveRemote ar;
        if (loadActiveRemoteFromIrFile(saved[sIdx].path, saved[sIdx].name, ar)) {
          runActiveRemoteScreen(ar, -1, initialized, pin);
        } else {
          clearScreen(); drawStatusBar("IR REMOTE");
          drawMessagePanel("CAN'T LOAD FILE", saved[sIdx].name, "Unsupported .ir format", true);
          presentFrame(); delay(1400);
        }
      }
    } else if (ch == 'd' && !key.autoRepeat && selected >= 2) {
      int sIdx = selected - 2;
      if (askYesNo("DELETE REMOTE", "Delete " + saved[sIdx].name + "?")) {
        SD.remove(saved[sIdx].path);
        listSavedIrRemotes(saved);
        if (selected >= 2 + (int)saved.size()) selected = max(0, 2 + (int)saved.size() - 1);
      }
    }

    clearScreen();
    drawStatusBar("IR REMOTE");
    const int rows = 6, rowH = 16, listTop = 18;
    totalRows = 2 + (int)saved.size();
    top = min(selected, max(top, selected - rows + 1));
    beginListRows(listTop, rowH, selected - top);
    for (int row = 0; row < rows && top + row < totalRows; ++row) {
      int i = top + row;
      if (i == 0) drawListRow(listTop + row * rowH, rowH, i == selected, "+ FIND MY DEVICE", "wizard", theme.accent, theme.accent, 54);
      else if (i == 1) drawListRow(listTop + row * rowH, rowH, i == selected, "BROWSE LIBRARY", String(builtInRemoteCount), theme.info, theme.info, 28);
      else drawListRow(listTop + row * rowH, rowH, i == selected, saved[i - 2].name.c_str(), "SD", theme.normal, theme.good, 24);
    }
    drawHintBarPages("OK open  ;. move  DEL menu", selected >= 2 ? "D delete saved remote" : "SD: /deckos/remote");
    presentFrame();
    waitForNextFrame();
  }
  if (initialized) rmtDeinit(pin);
}
