// =====================================================================
//  SHARE: move files between the SD card and a computer over Wi-Fi without taking the card out.
//  Settings > SHARE FILES starts a small web server. The Cardputer shows its address and a 4-digit PIN; the page asks for
//  a name ("deckos") and that PIN. Everything under /deckos can be listed, downloaded, uploaded and deleted.
//  Streams in small pieces (no whole file in memory); leaving the screen stops the server and gives its memory back.
// =====================================================================
#pragma once
#include "pin_guard.h"
#ifndef NETWORK_TEST   // ralph/tests/test_network_access.cpp brings its own web server and card
#include "core.h"
#include "deckos_network.h"
#include <WebServer.h>
#endif

static const char* SHARE_ROOT = "/deckos";
#ifdef DECKOS_TEST_BUILD
int sharePinOverride = -1;   // deckos:sharepin
#else
static constexpr int sharePinOverride = -1;   // the PIN is always random
#endif

#ifndef NETWORK_TEST
// The library's handleClient() closes the connection the moment it has answered. The side that closes first keeps the connection in
// TIME_WAIT for about 2 minutes, and lwIP has only 16 of those: ten page loads and the page stopped answering until they cleared (measured
// on the device with deckos:tcpstat: time_wait=15..16). This copy of handleClient() waits a moment for the browser to close first.
class ShareWebServer : public WebServer {
 public:
  explicit ShareWebServer(int port) : WebServer(port) {}
  void handleClientPatiently() {
    if (_currentStatus == HC_NONE) {
      _currentClient = _server.accept();
      if (!_currentClient) { delay(1); return; }
      _currentStatus = HC_WAIT_READ;
      _statusChange = millis();
    }
    bool keepClient = false;
    if (_currentClient.connected()) {
      if (_currentStatus == HC_WAIT_READ) {
        if (_currentClient.available()) {
          _currentClient.setTimeout(HTTP_MAX_SEND_WAIT);
          if (_parseRequest(_currentClient)) {
            _contentLength = CONTENT_LENGTH_NOT_SET;
            _responseCode = 0;
            _clearResponseHeaders();
            if (_chain) _chain->runChain(*this, [this]() { return _handleRequest(); });
            else _handleRequest();
            _currentStatus = HC_WAIT_CLOSE;   // answered: now let the other side hang up first
            _statusChange = millis();
            keepClient = true;
          }
        } else if (millis() - _statusChange <= HTTP_MAX_DATA_WAIT) {
          keepClient = true;
          yield();
        }
      } else if (_currentStatus == HC_WAIT_CLOSE && millis() - _statusChange <= 1500) {
        keepClient = true;
      }
    }
    if (!keepClient) {
      _currentClient = NetworkClient();
      _currentStatus = HC_NONE;
      _currentUpload.reset();
      _currentRaw.reset();
    }
  }
};

#endif

struct ShareState {
  ShareWebServer server{80};
  char pin[8] = "";
  PinGuard guard;
  File uploadFile;
  String uploadPath, uploadTempPath;   // written under a temporary name, so a failed upload never costs the old file
  uint32_t bytesSent = 0, bytesReceived = 0, filesReceived = 0, filesDeleted = 0, requests = 0;
  bool uploadFailed = false;
};
static ShareState* share = nullptr;

// Only plain paths inside /deckos: no "..", no backslashes, no control characters.
bool sharePathIsSafe(const String& path) {
  if (!path.startsWith(SHARE_ROOT) || path.indexOf("..") >= 0 || path.indexOf('\\') >= 0 || path.length() > 150) return false;
  if (path.length() > strlen(SHARE_ROOT) && path[strlen(SHARE_ROOT)] != '/') return false;
  for (size_t index = 0; index < path.length(); ++index) if ((unsigned char)path[index] < 32) return false;
  return true;
}
String shareSanitizeFileName(const String& name) {
  String clean;
  int slash = max(name.lastIndexOf('/'), name.lastIndexOf('\\'));
  for (size_t index = slash + 1; index < name.length() && clean.length() < 60; ++index) {
    char c = name[index];
    if (c >= 32 && c != '/' && c != '\\' && c != ':' && c != '*' && c != '?' && c != '"' && c != '<' && c != '>' && c != '|') clean += c;
  }
  while (clean.startsWith(".")) clean.remove(0, 1);
  return clean;
}
String shareEscapeHtml(const String& text) {
  String out;
  for (size_t index = 0; index < text.length(); ++index) {
    char c = text[index];
    if (c == '&') out += "&amp;"; else if (c == '<') out += "&lt;"; else if (c == '>') out += "&gt;"; else if (c == '"') out += "&quot;"; else if (c == '\'') out += "&#39;"; else out += c;
  }
  return out;
}
String shareUrlEncode(const String& text) {
  String out;
  const char* hex = "0123456789ABCDEF";
  for (size_t index = 0; index < text.length(); ++index) {
    unsigned char c = text[index];
    if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '/') out += (char)c;
    else { out += '%'; out += hex[c >> 4]; out += hex[c & 15]; }
  }
  return out;
}

static bool shareAuthorized() {
  return pinAcceptedOrAnswered(share->server, share->guard, "deckos", share->pin, millis(),
                               []() { share->server.requestAuthentication(BASIC_AUTH, "DeckOS"); });
}

// For requests that change something: the PIN, and started by this page rather than by another website.
static bool shareMayChange() {
  if (!shareAuthorized()) return false;
  if (startedByOwnPage(share->server)) return true;
  share->server.send(403, "text/plain", "Please use the DeckOS files page for that");
  return false;
}

static void shareSendFolderPage() {
  if (!shareAuthorized()) return;
  ++share->requests;
  String folder = share->server.hasArg("dir") ? share->server.arg("dir") : String(SHARE_ROOT);
  if (folder.length() > 1 && folder.endsWith("/")) folder.remove(folder.length() - 1);
  if (!sharePathIsSafe(folder)) { share->server.send(400, "text/plain", "Bad folder"); return; }
  File directory = SD.open(folder);
  if (!directory || !directory.isDirectory()) { share->server.send(404, "text/plain", "No such folder"); return; }
  ShareWebServer& server = share->server;
  server.sendHeader("X-Frame-Options", "DENY");   // no other site may show this page inside its own
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, "text/html", "");
  server.sendContent("<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'><title>DeckOS files</title>"
                     "<style>body{font:15px sans-serif;max-width:46em;margin:1em auto;padding:0 1em}td{padding:3px 8px}a{text-decoration:none}</style>"
                     // names travel as data, never as script, so a file can be called anything
                     "<script>function del(a){if(confirm('Delete '+a.dataset.name+'?'))fetch('/delete?path='+a.dataset.path,{method:'POST'}).then(()=>location.reload());return false}</script>");
  server.sendContent("<h2>DeckOS files</h2><p><b>" + shareEscapeHtml(folder) + "</b>");
  if (folder != SHARE_ROOT) {
    String parent = folder.substring(0, folder.lastIndexOf('/'));
    server.sendContent(" &nbsp; <a href='/?dir=" + shareUrlEncode(parent) + "'>&uarr; up</a>");
  }
  server.sendContent("</p><table>");
  int shown = 0;
  for (File entry = directory.openNextFile(); entry && shown < 400; entry = directory.openNextFile(), ++shown) {
    String name = entry.name();
    String full = folder + "/" + name;
    if (entry.isDirectory()) server.sendContent("<tr><td>&#128193; <a href='/?dir=" + shareUrlEncode(full) + "'>" + shareEscapeHtml(name) + "/</a><td><td>");
    else {
      String sizeText = entry.size() >= 1048576 ? String(entry.size() / 1048576.0, 1) + " MB" : String((entry.size() + 1023) / 1024) + " KB";
      server.sendContent("<tr><td><a href='/get?path=" + shareUrlEncode(full) + "'>" + shareEscapeHtml(name) + "</a><td>" + sizeText +
                         "<td><a href='#' data-name='" + shareEscapeHtml(name) + "' data-path='" + shareUrlEncode(full) + "' onclick='return del(this)'>delete</a>");
    }
  }
  directory.close();
  server.sendContent("</table><hr><form method=POST enctype=multipart/form-data action='/upload?dir=" + shareUrlEncode(folder) +
                     "'><input type=file name=f multiple> <input type=submit value='Upload here'></form>");
  server.sendContent("");
}

static void shareSendFile() {
  if (!shareAuthorized()) return;
  ++share->requests;
  String path = share->server.arg("path");
  if (!sharePathIsSafe(path)) { share->server.send(400, "text/plain", "Bad path"); return; }
  File file = SD.open(path, FILE_READ);
  if (!file || file.isDirectory()) { share->server.send(404, "text/plain", "No such file"); return; }
  String name = path.substring(path.lastIndexOf('/') + 1);
  share->server.sendHeader("X-Content-Type-Options", "nosniff");
  share->server.sendHeader("Content-Disposition", "attachment; filename=\"" + name + "\"");
  const uint32_t sentSize = file.size();
  share->bytesSent += sentSize;
  share->server.streamFile(file, "application/octet-stream");
  file.close();
  logf(LEVEL_INFO, "SHARE", "sent %lu bytes, %s", (unsigned long)sentSize, memorySnapshot().c_str());
}

static void shareDelete() {
  if (!shareMayChange()) return;
  ++share->requests;
  String path = share->server.arg("path");
  if (!sharePathIsSafe(path) || path == SHARE_ROOT || path.endsWith("/") || !SD.exists(path)) { share->server.send(400, "text/plain", "Can't delete that"); return; }
  File check = SD.open(path);
  bool isFolder = check && check.isDirectory();
  check.close();
  bool removed = isFolder ? SD.rmdir(path) : SD.remove(path);   // folders only when empty
  if (removed) ++share->filesDeleted;
  logf(LEVEL_INFO, "SHARE", "delete: %s", removed ? "ok" : "failed");
  share->server.send(removed ? 200 : 409, "text/plain", removed ? "Deleted" : "Not empty or failed");
}

// The web server hands over an upload before shareUploadDone() runs, so everything has to be checked here, before the card is touched.
static void shareUploadChunk() {
  HTTPUpload& upload = share->server.upload();
  if (upload.status == UPLOAD_FILE_START) {
    share->uploadFailed = true;
    share->uploadPath = share->uploadTempPath = "";
    if (share->uploadFile) share->uploadFile.close();   // left over from a connection that broke
    if (!startedByOwnPage(share->server) || !pinAccepted(share->server, share->guard, "deckos", share->pin, millis())) return;
    String folder = share->server.hasArg("dir") ? share->server.arg("dir") : String(SHARE_ROOT);
    String name = shareSanitizeFileName(upload.filename);
    if (!sharePathIsSafe(folder) || !name.length()) return;
    File sameName = SD.exists(folder + "/" + name) ? SD.open(folder + "/" + name) : File();
    bool isFolder = sameName && sameName.isDirectory();
    if (sameName) sameName.close();
    if (isFolder) return;
    share->uploadPath = folder + "/" + name;
    share->uploadTempPath = folder + "/.deckos-upload.tmp";
    SD.remove(share->uploadTempPath);
    share->uploadFile = SD.open(share->uploadTempPath, FILE_WRITE);
    share->uploadFailed = !share->uploadFile;
  } else if (upload.status == UPLOAD_FILE_WRITE) {
    if (!share->uploadFailed && share->uploadFile.write(upload.buf, upload.currentSize) != upload.currentSize) share->uploadFailed = true;
  } else if (upload.status == UPLOAD_FILE_END || upload.status == UPLOAD_FILE_ABORTED) {
    if (share->uploadFile) share->uploadFile.close();
    if (!share->uploadPath.length()) return;   // never started: wrong PIN or a bad name
    if (upload.status == UPLOAD_FILE_ABORTED) share->uploadFailed = true;
    if (!share->uploadFailed) {
      share->uploadFailed = !installSdReplacement(share->uploadPath, share->uploadTempPath, share->uploadPath + ".deckos-old",
                                                 cardFileHas(share->uploadTempPath, upload.totalSize));
    }
    if (share->uploadFailed) SD.remove(share->uploadTempPath);
    else { share->bytesReceived += upload.totalSize; ++share->filesReceived; }
    logf(LEVEL_INFO, "SHARE", "received %lu bytes %s, %s", (unsigned long)upload.totalSize, share->uploadFailed ? "FAILED" : "ok", memorySnapshot().c_str());
  }
}

static void shareUploadDone() {
  if (!shareMayChange()) return;
  ++share->requests;
  if (share->uploadFailed) { share->server.send(500, "text/plain", "Upload failed (card full or bad name)"); return; }
  String folder = share->server.hasArg("dir") ? share->server.arg("dir") : String(SHARE_ROOT);
  share->server.sendHeader("Location", "/?dir=" + shareUrlEncode(folder));
  share->server.send(303, "text/plain", "Done");
}

#ifndef NETWORK_TEST
void runShareApp() {
  if (!requireSdCard("SHARE")) return;
  LongTaskGuard keepAwakeWhileSharing;
  if (WiFi.status() != WL_CONNECTED && !waitForWifi("SHARE", 12000)) {
    clearScreen(); drawStatusBar("SHARE"); drawMessagePanel("NO WI-FI", "Sharing needs Wi-Fi.", "SETTINGS > CONNECTIVITY", true); presentFrame(); delay(1800); return;
  }
  SD.mkdir(SHARE_ROOT);
  share = new (std::nothrow) ShareState();
  if (!share) return;
  snprintf(share->pin, sizeof(share->pin), "%04d", sharePinOverride >= 0 ? sharePinOverride : (int)(esp_random() % 10000));
  const char* headers[] = { "Origin" };
  share->server.collectHeaders(headers, 1);
  share->server.on("/", HTTP_GET, shareSendFolderPage);
  share->server.on("/get", HTTP_GET, shareSendFile);
  share->server.on("/delete", HTTP_POST, shareDelete);
  share->server.on("/upload", HTTP_POST, shareUploadDone, shareUploadChunk);
  share->server.begin();
  String address = "http://" + WiFi.localIP().toString();
  logf(LEVEL_INFO, "SHARE", "serving /deckos, %s", memorySnapshot().c_str());
  for (;;) {
    M5Cardputer.update();
    serviceNetwork();
    KeyPress press = readNavigationKey();
    if (press.back) break;
    uint32_t requestsBefore = share->requests;
    share->server.handleClientPatiently();
    // Sharing keeps the device awake: the battery saver slows Wi-Fi to a crawl, and a page that doesn't answer is worse than a bright screen.
    static uint32_t lastKeepAwakeMs = 0;
    if (share->requests != requestsBefore || millis() - lastKeepAwakeMs > 2000) { lastKeepAwakeMs = millis(); resetDisplayIdle(); }
    if (WiFi.status() != WL_CONNECTED) { logf(LEVEL_WARN, "SHARE", "Wi-Fi dropped, stopping"); break; }

    clearScreen();
    drawStatusBar("SHARE");
    screenCanvas.setTextDatum(top_left);
    screenCanvas.setFont(FONT_SMALL);
    screenCanvas.setTextColor(theme.info);
    screenCanvas.drawString("Open this on your computer:", 8, STATUS_BAR_HEIGHT + 6);
    screenCanvas.setFont(&fonts::FreeSansBold9pt7b);
    screenCanvas.setTextColor(theme.bright);
    screenCanvas.drawString(address, 8, STATUS_BAR_HEIGHT + 20);
    screenCanvas.setFont(FONT_SMALL);
    screenCanvas.setTextColor(theme.info);
    screenCanvas.drawString("NAME", 8, STATUS_BAR_HEIGHT + 46);
    screenCanvas.drawString("PIN", 120, STATUS_BAR_HEIGHT + 46);
    screenCanvas.setFont(&fonts::FreeSansBold9pt7b);
    screenCanvas.setTextColor(theme.accent);
    screenCanvas.drawString("deckos", 8, STATUS_BAR_HEIGHT + 57);
    screenCanvas.drawString(share->pin, 120, STATUS_BAR_HEIGHT + 57);
    screenCanvas.setFont(FONT_SMALL);
    screenCanvas.setTextColor(theme.normal);
    char counts[60];
    snprintf(counts, sizeof(counts), "Sent %luK   Got %luK (%lu files)   Deleted %lu", (unsigned long)(share->bytesSent / 1024), (unsigned long)(share->bytesReceived / 1024),
             (unsigned long)share->filesReceived, (unsigned long)share->filesDeleted);
    if (share->guard.locked(millis())) {
      snprintf(counts, sizeof(counts), "Too many wrong PINs. Wait %lu s", (unsigned long)share->guard.secondsLeft(millis()));
      screenCanvas.setTextColor(theme.alert);
    }
    screenCanvas.drawString(counts, 8, STATUS_BAR_HEIGHT + 82);
    drawHintBar("DEL stop sharing");
    presentFrame();
    waitForNextFrame();
  }
  share->server.stop();
  logf(LEVEL_INFO, "SHARE", "stopped: sent %lu, received %lu bytes, deleted %lu, %lu requests", (unsigned long)share->bytesSent, (unsigned long)share->bytesReceived, (unsigned long)share->filesDeleted, (unsigned long)share->requests);
  delete share;
  share = nullptr;
}
#endif
