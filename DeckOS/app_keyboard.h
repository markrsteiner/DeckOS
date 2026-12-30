// =====================================================================
//  KEYBOARD MODE: the Cardputer's keys type into a phone or computer as a Bluetooth keyboard.
//
//  Its own boot mode, like the Pager (Bluetooth needs the memory the radio uses), and deliberately separate from it:
//  it has its OWN Bluetooth address and name ("DeckOS Keys"), so the phone sees a different device from the Pager and
//  the Pager's pairing is never touched. It only advertises when asked (2 minutes at a time), never reconnects by
//  itself, and leaves again on Opt or after 10 idle minutes. Raw NimBLE host API, like the Pager.
//  The key report builder is hid_keyboard.h (PC-tested); the GATT service is hid_gatt.h.
// =====================================================================
#pragma once
#include "core.h"
#include "hid_gatt.h"
#include <esp_attr.h>
#include <esp_mac.h>
#include "host/ble_hs.h"
#include "host/ble_gap.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"
extern "C" void ble_store_config_init(void);

// ---------------------------------------------------------------- restart into keyboard mode
RTC_NOINIT_ATTR uint32_t keyboardBootMagic;
static const uint32_t KEYBOARD_BOOT_MAGIC = 0x61F7E201;
bool bootedIntoKeyboardMode() { return keyboardBootMagic == KEYBOARD_BOOT_MAGIC; }   // btInUse() (app_pager.h) keeps Bluetooth's memory for this boot too
void restartIntoKeyboardMode() { keyboardBootMagic = KEYBOARD_BOOT_MAGIC; delay(50); esp_restart(); }
void restartOutOfKeyboardMode() { keyboardBootMagic = 0; delay(50); esp_restart(); }

// ---------------------------------------------------------------- the link
enum KeyboardLinkState { KEYBOARD_IDLE, KEYBOARD_ADVERTISING, KEYBOARD_CONNECTED };
static volatile KeyboardLinkState keyboardLinkState = KEYBOARD_IDLE;
static uint16_t keyboardConnection = BLE_HS_CONN_HANDLE_NONE;
static char keyboardNote[44] = "Starting Bluetooth...";
static const uint32_t KEYBOARD_ADVERTISE_MS = 120000;   // each time you ask: two minutes, then it stops by itself

static int keyboardGapEvent(struct ble_gap_event* event, void* argument);

static void startKeyboardAdvertising() {
  // flags, appearance = keyboard (0x03C1), and the HID service, so the phone lists it as a keyboard
  const uint8_t advertisement[] = { 2, 0x01, 0x06, 3, 0x19, 0xC1, 0x03, 3, 0x03, 0x12, 0x18 };
  int status = ble_gap_adv_set_data(advertisement, sizeof(advertisement));
  const char* name = "DeckOS Keys";
  uint8_t scanResponse[2 + 16];
  scanResponse[0] = 1 + strlen(name); scanResponse[1] = 0x09;
  memcpy(scanResponse + 2, name, strlen(name));
  if (status == 0) status = ble_gap_adv_rsp_set_data(scanResponse, 2 + strlen(name));
  struct ble_gap_adv_params parameters;
  memset(&parameters, 0, sizeof(parameters));
  parameters.conn_mode = BLE_GAP_CONN_MODE_UND;
  parameters.disc_mode = BLE_GAP_DISC_MODE_GEN;
  parameters.itvl_min = 160; parameters.itvl_max = 240;   // 100-150 ms
  if (status == 0) status = ble_gap_adv_start(BLE_OWN_ADDR_RANDOM, nullptr, KEYBOARD_ADVERTISE_MS, &parameters, keyboardGapEvent, nullptr);
  if (status && status != BLE_HS_EALREADY) {
    logf(LEVEL_ERROR, "KEYBOARD", "advertising didn't start (%d)", status);
    snprintf(keyboardNote, sizeof(keyboardNote), "Bluetooth can't be found (code %d)", status);
    keyboardLinkState = KEYBOARD_IDLE;
    return;
  }
  logf(LEVEL_INFO, "KEYBOARD", "advertising as DeckOS Keys for %lu s", (unsigned long)(KEYBOARD_ADVERTISE_MS / 1000));
  snprintf(keyboardNote, sizeof(keyboardNote), "Phone's Bluetooth: DeckOS Keys");
  keyboardLinkState = KEYBOARD_ADVERTISING;
}

static int keyboardGapEvent(struct ble_gap_event* event, void* argument) {
  switch (event->type) {
    case BLE_GAP_EVENT_CONNECT:
      if (event->connect.status == 0) {
        keyboardConnection = event->connect.conn_handle;
        keyboardLinkState = KEYBOARD_CONNECTED;
        snprintf(keyboardNote, sizeof(keyboardNote), "Pairing...");
        logf(LEVEL_INFO, "KEYBOARD", "phone connected, pairing");
        int status = ble_gap_security_initiate(keyboardConnection);
        if (status) logf(LEVEL_ERROR, "KEYBOARD", "couldn't start pairing (%d)", status);
      } else {
        keyboardLinkState = KEYBOARD_IDLE;
        snprintf(keyboardNote, sizeof(keyboardNote), "Connection failed. OK to try again");
      }
      break;
    case BLE_GAP_EVENT_DISCONNECT:
      keyboardConnection = BLE_HS_CONN_HANDLE_NONE;
      hidReportSubscribed = false;
      keyboardLinkState = KEYBOARD_IDLE;   // no automatic reconnecting: press ENT when you want it again
      snprintf(keyboardNote, sizeof(keyboardNote), "Disconnected. OK to connect again");
      logf(LEVEL_INFO, "KEYBOARD", "phone disconnected (reason %d)", event->disconnect.reason);
      break;
    case BLE_GAP_EVENT_ENC_CHANGE:
      if (event->enc_change.status == 0) {
        snprintf(keyboardNote, sizeof(keyboardNote), "Connected. Tap a text box on the phone");
        logf(LEVEL_INFO, "KEYBOARD", "link encrypted");
      } else {
        logf(LEVEL_ERROR, "KEYBOARD", "pairing failed (%d)", event->enc_change.status);
        snprintf(keyboardNote, sizeof(keyboardNote), "Pairing failed. Forget DeckOS Keys");
        ble_gap_terminate(event->enc_change.conn_handle, BLE_ERR_REM_USER_CONN_TERM);
      }
      break;
    case BLE_GAP_EVENT_REPEAT_PAIRING: {   // only ever about this keyboard's own address, never the Pager's
      struct ble_gap_conn_desc description;
      if (ble_gap_conn_find(event->repeat_pairing.conn_handle, &description) == 0) ble_store_util_delete_peer(&description.peer_id_addr);
      return BLE_GAP_REPEAT_PAIRING_RETRY;
    }
    case BLE_GAP_EVENT_SUBSCRIBE:
      if (event->subscribe.attr_handle == hidReportValueHandle) {
        hidReportSubscribed = event->subscribe.cur_notify;
        logf(LEVEL_INFO, "KEYBOARD", "phone %s the keyboard", hidReportSubscribed ? "turned on" : "turned off");
      }
      break;
    case BLE_GAP_EVENT_ADV_COMPLETE:
      if (keyboardConnection == BLE_HS_CONN_HANDLE_NONE) {
        keyboardLinkState = KEYBOARD_IDLE;
        snprintf(keyboardNote, sizeof(keyboardNote), "Stopped waiting. OK to connect");
        logf(LEVEL_INFO, "KEYBOARD", "advertising time is up");
      }
      break;
    default: break;
  }
  return 0;
}

static void onKeyboardHostSynced() {
  // A different address from the Pager's (which uses the chip's own): the phone sees a separate device, and the
  // Pager's pairing is never involved.
  uint8_t address[6];
  esp_read_mac(address, ESP_MAC_BT);
  address[0] ^= 0x5A;
  address[5] |= 0xC0;   // a static random address has its two top bits set
  int status = ble_hs_id_set_rnd(address);
  if (status) logf(LEVEL_ERROR, "KEYBOARD", "couldn't set the keyboard's address (%d)", status);
  logf(LEVEL_INFO, "KEYBOARD", "Bluetooth ready");
  startKeyboardAdvertising();
}

static void onKeyboardHostReset(int reason) { logf(LEVEL_ERROR, "KEYBOARD", "Bluetooth host reset, reason %d", reason); }

static void keyboardHostTask(void* parameter) {
  nimble_port_run();
  nimble_port_freertos_deinit();
}

static bool startKeyboardBluetooth() {
  esp_err_t startStatus = nimble_port_init();
  if (startStatus != ESP_OK) {
    logf(LEVEL_ERROR, "KEYBOARD", "Bluetooth didn't start: %s, %s", esp_err_to_name(startStatus), memorySnapshot().c_str());
    return false;
  }
  ble_hs_cfg.sync_cb = onKeyboardHostSynced;
  ble_hs_cfg.reset_cb = onKeyboardHostReset;
  ble_hs_cfg.store_status_cb = ble_store_util_status_rr;
  ble_hs_cfg.sm_io_cap = BLE_SM_IO_CAP_NO_IO;
  ble_hs_cfg.sm_bonding = 1;
  ble_hs_cfg.sm_mitm = 0;
  ble_hs_cfg.sm_sc = 1;
  ble_hs_cfg.sm_our_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
  ble_hs_cfg.sm_their_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
  ble_svc_gap_init();
  ble_svc_gatt_init();
  if (!addHidKeyboardService()) logf(LEVEL_ERROR, "KEYBOARD", "keyboard service didn't register");
  ble_svc_gap_device_name_set("DeckOS Keys");
  ble_store_config_init();
  nimble_port_freertos_init(keyboardHostTask);
  return true;
}

// ---------------------------------------------------------------- the screen
static void drawKeyboardScreen(bool phoneListening, const char* tape, uint32_t keysSent, bool fnHeld) {
  clearScreen();
  drawStatusBar("KEYBOARD");
  screenCanvas.setTextDatum(top_left);
  screenCanvas.setFont(&fonts::FreeSansBold9pt7b);
  screenCanvas.setTextColor(phoneListening ? theme.good : theme.accent);
  const char* headline = phoneListening ? "TYPING TO PHONE" : keyboardLinkState == KEYBOARD_ADVERTISING ? "WAITING FOR PHONE" : keyboardLinkState == KEYBOARD_CONNECTED ? "CONNECTING..." : "NOT CONNECTED";
  screenCanvas.drawString(headline, 8, STATUS_BAR_HEIGHT + 6);
  screenCanvas.setFont(FONT_SMALL);
  screenCanvas.setTextColor(theme.info);
  screenCanvas.drawString(fitTextToWidth(keyboardNote, SCREEN_WIDTH - 12).c_str(), 8, STATUS_BAR_HEIGHT + 28);
  screenCanvas.fillRoundRect(6, STATUS_BAR_HEIGHT + 44, SCREEN_WIDTH - 12, 26, 4, theme.dark);
  screenCanvas.setFont(&fonts::FreeMonoBold9pt7b);
  screenCanvas.setTextColor(theme.bright);
  screenCanvas.drawString(tape, 12, STATUS_BAR_HEIGHT + 50);
  screenCanvas.setFont(FONT_SMALL);
  screenCanvas.setTextColor(fnHeld ? theme.accent : theme.normal);
  char counts[48];
  snprintf(counts, sizeof(counts), "%lu keys sent   %s", (unsigned long)keysSent, fnHeld ? "FN: ; . , / are arrows" : "Fn + ; . , / = arrows");
  screenCanvas.drawString(counts, 8, STATUS_BAR_HEIGHT + 78);
  int x = 8;   // this mode has no controls card to ask for, so the way out stays on the screen
  if (!phoneListening && keyboardLinkState == KEYBOARD_IDLE) { x += drawHintCap("OK", x, STATUS_BAR_HEIGHT + 100) + 3; screenCanvas.setTextColor(theme.info); screenCanvas.drawString("connect", x, STATUS_BAR_HEIGHT + 100); x += screenCanvas.textWidth("connect") + 10; }
  x += drawHintCap("OPT", x, STATUS_BAR_HEIGHT + 100) + 3;
  screenCanvas.setTextColor(theme.info);
  screenCanvas.drawString("leave", x, STATUS_BAR_HEIGHT + 100);
  drawHintBar(phoneListening ? "OPT stop  FN+ESC Esc  FN+DEL Delete" : "OK connect   OPT leave");
  presentFrame();
}

// ---------------------------------------------------------------- the mode
// Runs instead of the normal menu after a keyboard-mode restart. Never returns.
void runKeyboardModeForever() {
  WiFi.mode(WIFI_OFF);
  setCpuFrequencyMhz(80);
  bool cardOk = mountSdCard();
  logf(LEVEL_INFO, "KEYBOARD", "keyboard mode, SD %s, %s", cardOk ? "ok" : "not found", memorySnapshot().c_str());
  const bool bluetoothStarted = startKeyboardBluetooth();
  if (!bluetoothStarted) snprintf(keyboardNote, sizeof(keyboardNote), "Bluetooth didn't start. OPT leaves");
  uint8_t sentReport[8] = {};
  uint32_t keysSent = 0, lastActivityMs = millis();
  char tape[22] = "";
  bool wasListening = false;
  // the key that opened this mode may still be down: wait for it so it isn't typed
  uint32_t waitStartedMs = millis();
  while (M5Cardputer.Keyboard.isPressed() && millis() - waitStartedMs < 1500) { M5Cardputer.update(); delay(10); }
  for (;;) {
    serviceBackgroundTasks();
    M5Cardputer.update();
    serviceLog();
    serviceSerialCommands();
    uint32_t now = millis();
    auto state = M5Cardputer.Keyboard.keysState();
    bool connected = keyboardConnection != BLE_HS_CONN_HANDLE_NONE;
    bool phoneListening = connected && hidReportSubscribed;
    if (phoneListening != wasListening) { wasListening = phoneListening; lastActivityMs = now; }
    const bool keysChanged = M5Cardputer.Keyboard.isChange();   // ask once per loop: the library reports a change only the first time
    if (keysChanged && M5Cardputer.Keyboard.isPressed()) lastActivityMs = now;
    if (state.opt && state.hid_keys.empty()) break;   // Opt alone leaves
    if (bluetoothStarted && !connected && keyboardLinkState == KEYBOARD_IDLE && state.enter && keysChanged) startKeyboardAdvertising();
    if (!connected && now - lastActivityMs > 600000) break;   // nobody connected for 10 minutes: go back to normal
    if (phoneListening) {
      uint8_t report[8];
      hidBuildKeyboardReport(state.modifiers, state.fn, state.hid_keys.data(), state.hid_keys.size(), report);
      if (memcmp(report, sentReport, 8) != 0) {
        bool pressedSomething = false;
        for (int slot = 2; slot < 8; ++slot) if (report[slot] && !memchr(sentReport + 2, report[slot], 6)) pressedSomething = true;
        if (sendHidKeyboardReport(keyboardConnection, report)) {
          memcpy(sentReport, report, 8);
          if (pressedSomething) {
            ++keysSent;
            size_t length = strlen(tape);
            if (length > sizeof(tape) - 3) { memmove(tape, tape + 1, length); --length; }
            tape[length] = state.enter ? '>' : state.del ? '<' : state.space ? '_' : state.word.empty() ? '.' : state.word.back();
            tape[length + 1] = 0;
          }
        }
      }
    } else {
      memset(sentReport, 0, sizeof(sentReport));
    }
    drawKeyboardScreen(phoneListening, tape, keysSent, state.fn);
    delay(8);   // reports go out within about 10 ms of a key change
  }
  const uint8_t allKeysUp[8] = {};
  if (keyboardConnection != BLE_HS_CONN_HANDLE_NONE) { sendHidKeyboardReport(keyboardConnection, allKeysUp); ble_gap_terminate(keyboardConnection, BLE_ERR_REM_USER_CONN_TERM); delay(100); }
  logf(LEVEL_INFO, "KEYBOARD", "leaving keyboard mode, %lu keys sent", (unsigned long)keysSent);
  flushLogToSd();
  clearScreen(); drawStatusBar("KEYBOARD"); drawMessagePanel("LEAVING KEYBOARD", "Restarting...", "", false); presentFrame();
  restartOutOfKeyboardMode();
}
