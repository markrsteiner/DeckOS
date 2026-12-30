// =====================================================================
//  WI-FI UPDATE (OTA): update DeckOS over Wi-Fi from a browser
//  or Arduino IDE / espota.
//
//  Identity:
//    Hostname / mDNS : deckos.local
//    Web login       : deckos  + 4-digit PIN shown on screen
//    ArduinoOTA pass : the same 4-digit PIN
//
//  Requires a dual-OTA partition scheme (default_8MB). If the unit was
//  flashed app-only onto a single-slot layout (e.g., huge_app), this
//  screen detects that safely and tells you how to enable OTA.
//
//  All state is allocated on the heap while this screen is open and
//  freed on exit (0 bytes static RAM).
// =====================================================================
#pragma once
#include "pin_guard.h"
#ifndef NETWORK_TEST   // ralph/tests/test_network_access.cpp brings its own web server and updater
#include "core.h"
#include "deckos_network.h"
#include <ArduinoOTA.h>
#include <ESPmDNS.h>
#include <Update.h>
#include <WebServer.h>
#include <esp_ota_ops.h>
#endif

static const char* OTA_HOSTNAME = "deckos";
static const char* OTA_USERNAME = "deckos";

struct OtaSessionState {
  WebServer server{80};
  char pin[8] = "";
  PinGuard guard;   // counts wrong PINs from the web page and the Arduino IDE together
  bool mdnsStarted = false;
  bool uploadInProgress = false;
  bool uploadOk = false;
  bool shouldReboot = false;
  uint32_t rebootAtMs = 0;
  size_t bytesWritten = 0;
  size_t expectedBytes = 0;
  char statusLine[48] = "Waiting for the update file";
  char errorLine[48] = "";
};

static OtaSessionState* otaState = nullptr;

static bool otaAuthorized() {
  if (!otaState) return false;
  return pinAcceptedOrAnswered(otaState->server, otaState->guard, OTA_USERNAME, otaState->pin, millis(),
                               []() { otaState->server.requestAuthentication(BASIC_AUTH, "DeckOS OTA"); });
}

#ifndef NETWORK_TEST
static void otaDrawScreen() {
  clearScreen();
  drawStatusBar("WI-FI UPDATE");
  if (!otaState) return;
  if (otaState->uploadInProgress || otaState->uploadOk) {
    screenCanvas.setTextDatum(top_left);
    screenCanvas.setFont(FONT_BODY);
    screenCanvas.setTextColor(otaState->uploadOk ? theme.good : theme.bright);
    screenCanvas.drawString(otaState->uploadOk ? "UPDATE COMPLETE" : "UPDATING...", 10, 26);
    screenCanvas.setFont(FONT_SMALL);
    screenCanvas.setTextColor(theme.normal);
    screenCanvas.drawString(otaState->statusLine, 10, 46);
    float progress = otaState->expectedBytes > 0
                         ? min(1.0f, (float)otaState->bytesWritten / (float)otaState->expectedBytes)
                         : (otaState->uploadOk ? 1.0f : 0.0f);
    drawProgressBar(10, 68, SCREEN_WIDTH - 20, 12, progress, otaState->uploadOk ? theme.good : theme.accent);
    char sizeText[40];
    snprintf(sizeText, sizeof(sizeText), "%lu KB written", (unsigned long)(otaState->bytesWritten / 1024));
    screenCanvas.setTextDatum(top_center);
    screenCanvas.setTextColor(theme.info);
    screenCanvas.drawString(sizeText, SCREEN_WIDTH / 2, 88);
    if (otaState->uploadOk) {
      screenCanvas.setTextColor(theme.good);
      screenCanvas.drawString("Restarting into new firmware...", SCREEN_WIDTH / 2, 106);
    }
    presentFrame();
    return;
  }

  String ipAddress = "http://" + WiFi.localIP().toString();
  screenCanvas.setTextDatum(top_left);
  screenCanvas.setFont(FONT_SMALL);
  screenCanvas.setTextColor(theme.info);
  screenCanvas.drawString("Open in browser:", 8, STATUS_BAR_HEIGHT + 5);
  screenCanvas.setFont(FONT_BODY);
  screenCanvas.setTextColor(theme.bright);
  screenCanvas.drawString(ipAddress, 8, STATUS_BAR_HEIGHT + 16);
  screenCanvas.setFont(FONT_SMALL);
  screenCanvas.setTextColor(theme.dim);
  screenCanvas.drawString("or http://deckos.local", 8, STATUS_BAR_HEIGHT + 31);

  screenCanvas.drawFastHLine(8, STATUS_BAR_HEIGHT + 45, SCREEN_WIDTH - 16, theme.dark);
  screenCanvas.setTextColor(theme.info);
  screenCanvas.drawString("USER", 8, STATUS_BAR_HEIGHT + 50);
  screenCanvas.drawString("PIN", 132, STATUS_BAR_HEIGHT + 50);
  screenCanvas.setFont(FONT_BODY);
  screenCanvas.setTextColor(theme.accent);
  screenCanvas.drawString(OTA_USERNAME, 8, STATUS_BAR_HEIGHT + 62);
  screenCanvas.drawString(otaState->pin, 132, STATUS_BAR_HEIGHT + 62);

  screenCanvas.setFont(FONT_SMALL);
  char waitLine[48];
  snprintf(waitLine, sizeof(waitLine), "Too many wrong PINs. Wait %lu s", (unsigned long)otaState->guard.secondsLeft(millis()));
  const bool waiting = otaState->guard.locked(millis());
  screenCanvas.setTextColor(waiting || otaState->errorLine[0] ? theme.alert : theme.normal);
  screenCanvas.drawString(fitTextToWidth(waiting ? waitLine : otaState->errorLine[0] ? otaState->errorLine : otaState->statusLine, SCREEN_WIDTH - 16), 8, STATUS_BAR_HEIGHT + 86);
  drawHintBar("DEL cancel update");
  presentFrame();
}
#else
static void otaDrawScreen() {}
#endif

static void otaSendPage() {
  if (!otaAuthorized()) return;
  static const char html[] =
      "<!doctype html><html><head><meta charset='utf-8'>"
      "<meta name='viewport' content='width=device-width,initial-scale=1'>"
      "<title>DeckOS OTA</title>"
      "<style>body{font-family:system-ui,sans-serif;max-width:460px;margin:2rem auto;padding:0 1rem;background:#11161d;color:#e6edf3}"
      ".card{background:#1b222c;border:1px solid #303a48;border-radius:10px;padding:1.25rem}"
      "h1{margin:0 0 .5rem;font-size:1.3rem;color:#79c0ff}p{color:#9aa7b8;font-size:.92rem}"
      "input[type=file]{display:block;margin:1rem 0;width:100%}"
      "button{background:#238636;color:#fff;border:0;border-radius:6px;padding:.65rem 1.2rem;font-size:1rem;cursor:pointer}"
      "</style></head><body><div class='card'><h1>DeckOS — Wi-Fi Update</h1>"
      "<p>Upload the compiled app binary (<code>DeckOS-...-app.bin</code>). Do <b>not</b> upload a <code>-merged.bin</code> here.</p>"
      "<form method='POST' action='/update' enctype='multipart/form-data'>"
      "<input type='file' name='firmware' accept='.bin' required>"
      "<button type='submit'>Upload &amp; Restart</button></form></div></body></html>";
  otaState->server.sendHeader("X-Frame-Options", "DENY");
  otaState->server.send(200, "text/html", html);
}

// An app file has this mark right after its headers. A -merged.bin (for USB) or a picture doesn't, and couldn't start.
static bool otaIsAppFile(const uint8_t* start, size_t length) {
  static const uint8_t header = 0xE9, mark[4] = { 0x32, 0x54, 0xCD, 0xAB };
  return length >= 36 && start[0] == header && memcmp(start + 32, mark, sizeof(mark)) == 0;
}

static void otaHandleUpload() {
  if (!otaState) return;
  HTTPUpload& upload = otaState->server.upload();
  if (upload.status == UPLOAD_FILE_START) {
    if (otaState->uploadInProgress) Update.abort();   // left over from a connection that broke
    otaState->uploadInProgress = otaState->uploadOk = false;
    // checked here, before the first byte is written; otaFinishUpload() answers the browser
    if (!startedByOwnPage(otaState->server) || !pinAccepted(otaState->server, otaState->guard, OTA_USERNAME, otaState->pin, millis())) return;
    otaState->uploadInProgress = true;
    otaState->uploadOk = false;
    otaState->bytesWritten = 0;
    otaState->expectedBytes = otaState->server.header("Content-Length").toInt();
    otaState->errorLine[0] = 0;
    snprintf(otaState->statusLine, sizeof(otaState->statusLine), "Uploading %.32s", upload.filename.c_str());
    stopAudioEngine();
    logf(LEVEL_INFO, "OTA", "web upload started");
    if (!Update.begin(UPDATE_SIZE_UNKNOWN, U_FLASH)) {
      otaState->uploadInProgress = false;
      snprintf(otaState->errorLine, sizeof(otaState->errorLine), "Can't start update");
      logf(LEVEL_ERROR, "OTA", "Update.begin failed: %s", Update.errorString());
    }
    otaDrawScreen();
  } else if (upload.status == UPLOAD_FILE_WRITE && otaState->uploadInProgress) {
    if (!otaState->bytesWritten && !otaIsAppFile(upload.buf, upload.currentSize)) {
      otaState->uploadInProgress = false;
      snprintf(otaState->errorLine, sizeof(otaState->errorLine), "Wrong file. It ends in -app.bin");
      logf(LEVEL_ERROR, "OTA", "refused: not an app file");
      Update.abort();
      otaDrawScreen();
    } else if (Update.write(upload.buf, upload.currentSize) != upload.currentSize) {
      otaState->uploadInProgress = false;
      snprintf(otaState->errorLine, sizeof(otaState->errorLine), "Write failed");
      logf(LEVEL_ERROR, "OTA", "Update.write failed: %s", Update.errorString());
      Update.abort();
    } else {
      otaState->bytesWritten += upload.currentSize;
      static uint32_t lastRedrawMs = 0;
      if (millis() - lastRedrawMs > 180) { lastRedrawMs = millis(); otaDrawScreen(); }
    }
  } else if (upload.status == UPLOAD_FILE_END && otaState->uploadInProgress) {
    otaState->uploadInProgress = false;
    if (Update.end(true)) {
      otaState->uploadOk = true;
      otaState->shouldReboot = true;
      otaState->rebootAtMs = millis() + 1800;
      snprintf(otaState->statusLine, sizeof(otaState->statusLine), "Success! Restarting...");
      logf(LEVEL_INFO, "OTA", "web update complete: %lu bytes", (unsigned long)otaState->bytesWritten);
    } else {
      snprintf(otaState->errorLine, sizeof(otaState->errorLine), "Verify failed");
      logf(LEVEL_ERROR, "OTA", "Update.end failed: %s", Update.errorString());
    }
    otaDrawScreen();
  } else if (upload.status == UPLOAD_FILE_ABORTED && otaState->uploadInProgress) {
    Update.abort();
    otaState->uploadInProgress = false;
    snprintf(otaState->errorLine, sizeof(otaState->errorLine), "Upload cancelled");
    otaDrawScreen();
  }
}

static void otaFinishUpload() {
  if (!otaAuthorized()) return;
  if (!startedByOwnPage(otaState->server)) { otaState->server.send(403, "text/plain", "Please use the DeckOS update page for that"); return; }
  bool ok = otaState && otaState->uploadOk;
  otaState->server.sendHeader("Connection", "close");
  otaState->server.send(ok ? 200 : 500, "text/plain", ok ? "Update complete! Cardputer is restarting." : "Update failed. Check Cardputer screen.");
}

#ifndef NETWORK_TEST
void runOtaApp() {
  const esp_partition_t* nextSlot = esp_ota_get_next_update_partition(nullptr);
  if (!nextSlot || nextSlot == esp_ota_get_running_partition()) {   // with one place, "next" is the DeckOS that is running: never write over that
    clearScreen();
    drawStatusBar("WI-FI UPDATE");
    drawMessagePanel("UPDATES BY USB ONLY", "Room for one DeckOS here.", "A full install makes room.", true);
    drawHintBar("Any key back");
    presentFrame();
    waitForAnyKey();
    return;
  }
  if (WiFi.status() != WL_CONNECTED && !waitForWifi("WI-FI UPDATE", 12000)) {
    clearScreen();
    drawStatusBar("WI-FI UPDATE");
    drawMessagePanel("NO WI-FI", "The update needs Wi-Fi.", "Settings > CONNECTIVITY", true);
    drawHintBar("Any key back");
    presentFrame();
    waitForAnyKey();
    return;
  }

  LongTaskGuard keepAwake;
  stopAudioEngine();
  otaState = new (std::nothrow) OtaSessionState();
  if (!otaState) return;
  snprintf(otaState->pin, sizeof(otaState->pin), "%04d", (int)(esp_random() % 10000));

  otaState->mdnsStarted = MDNS.begin(OTA_HOSTNAME);
  if (otaState->mdnsStarted) MDNS.addService("http", "tcp", 80);

  ArduinoOTA.setHostname(OTA_HOSTNAME);
  ArduinoOTA.setPassword(otaState->pin);
  ArduinoOTA.onStart([]() {
    if (!otaState) return;
    otaState->uploadInProgress = true;
    otaState->uploadOk = false;
    otaState->bytesWritten = 0;
    otaState->expectedBytes = 0;
    otaState->errorLine[0] = 0;
    snprintf(otaState->statusLine, sizeof(otaState->statusLine), "Receiving from IDE...");
    otaDrawScreen();
  });
  ArduinoOTA.onProgress([](unsigned int progress, unsigned int total) {
    if (!otaState) return;
    otaState->bytesWritten = progress;
    otaState->expectedBytes = total;
    static uint32_t lastDrawMs = 0;
    if (millis() - lastDrawMs > 180) { lastDrawMs = millis(); otaDrawScreen(); }
  });
  ArduinoOTA.onEnd([]() {
    if (!otaState) return;
    otaState->uploadInProgress = false;
    otaState->uploadOk = true;
    otaState->shouldReboot = true;
    otaState->rebootAtMs = millis() + 1800;
    snprintf(otaState->statusLine, sizeof(otaState->statusLine), "Success! Restarting...");
    otaDrawScreen();
  });
  ArduinoOTA.onError([](ota_error_t err) {
    if (!otaState) return;
    otaState->uploadInProgress = false;
    if (err == OTA_AUTH_ERROR) otaState->guard.wrongPin(millis());
    snprintf(otaState->errorLine, sizeof(otaState->errorLine), err == OTA_AUTH_ERROR ? "Wrong PIN from the IDE" : "OTA error (%d)", (int)err);
    otaDrawScreen();
  });
  ArduinoOTA.begin();

  const char* headers[] = { "Content-Length", "Origin" };
  otaState->server.collectHeaders(headers, 2);
  otaState->server.on("/", HTTP_GET, otaSendPage);
  otaState->server.on("/update", HTTP_POST, otaFinishUpload, otaHandleUpload);
  otaState->server.begin();
  logf(LEVEL_INFO, "OTA", "ready, slot %s", nextSlot->label);

  for (;;) {
    M5Cardputer.update();
    serviceNetwork();
    if (!otaState->guard.locked(millis())) ArduinoOTA.handle();
    otaState->server.handleClient();
    resetDisplayIdle();
    if (otaState->shouldReboot && (int32_t)(millis() - otaState->rebootAtMs) >= 0) {
      flushLogToSd();
      delay(100);
      esp_restart();
    }
    KeyPress press = readNavigationKey();
    if (press.back && !otaState->uploadInProgress) break;
    if (WiFi.status() != WL_CONNECTED && !otaState->uploadInProgress) {
      logf(LEVEL_WARN, "OTA", "Wi-Fi dropped, stopping");
      break;
    }
    otaDrawScreen();
    waitForNextFrame();
  }

  otaState->server.stop();
  ArduinoOTA.end();
  if (otaState->mdnsStarted) MDNS.end();
  delete otaState;
  otaState = nullptr;
}
#endif
