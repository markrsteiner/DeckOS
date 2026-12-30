// PC checks for who may use SHARE FILES and WI-FI UPDATE. Runs the real request code of DeckOS/app_share.h and DeckOS/app_ota.h
// against a pretend web server that works in the real one's order: it hands over an upload BEFORE the page's own code runs.
// REQUIRES: app_share.h app_ota.h pin_guard.h card_save.h
#define NETWORK_TEST
#include "test_support.h"
#include <algorithm>
#include <ctype.h>
#include <map>
#include <set>
#include <string>
#include <vector>

// ---------------------------------------------------------------- just enough of the Arduino world
struct String : std::string {
  using std::string::string;
  String() {}
  String(const std::string& s) : std::string(s) {}
  String(double value, int digits) { char text[32]; snprintf(text, sizeof(text), "%.*f", digits, value); assign(text); }
  explicit String(size_t value) : std::string(std::to_string(value)) {}
  bool startsWith(const char* s) const { return rfind(s, 0) == 0; }
  size_t length() const { return size(); }
  bool endsWith(const char* s) const { std::string t = s; return size() >= t.size() && compare(size() - t.size(), t.size(), t) == 0; }
  int indexOf(const char* s) const { size_t at = find(s); return at == npos ? -1 : (int)at; }
  int indexOf(char c) const { size_t at = find(c); return at == npos ? -1 : (int)at; }
  int lastIndexOf(char c) const { size_t at = rfind(c); return at == npos ? -1 : (int)at; }
  String substring(int from) const { return String(substr(from)); }
  String substring(int from, int to) const { return String(substr(from, to - from)); }
  void remove(int from, int count) { erase(from, count); }
  void remove(int from) { erase(from); }
  long toInt() const { return atol(c_str()); }
};
struct Print { virtual ~Print() {} virtual size_t write(uint8_t) = 0; virtual size_t write(const uint8_t*, size_t) = 0; };
using std::max; using std::min;
static uint32_t nowMs = 0; static uint32_t millis() { return nowMs; }
enum { LEVEL_INFO, LEVEL_WARN, LEVEL_ERROR };
static void logf(int, const char*, const char*, ...) {}
static String memorySnapshot() { return "ok"; }
static void stopAudioEngine() {}

// the card: names and contents. `cardFull` makes every write fail
static std::map<std::string, std::string> card; static bool cardFull = false; static int cardWrites = 0;
enum { FILE_READ, FILE_WRITE };
struct File {
  std::string path; bool open = false, folder = false;
  explicit operator bool() const { return open; }
  bool isDirectory() const { return folder; }
  String name() const { return String(path.substr(path.rfind('/') + 1)); }
  size_t size() const { return card[path].size(); }
  size_t listed = 0;
  File openNextFile() { File f; size_t n = 0; for (auto& entry : card) if (n++ == listed) { f.path = entry.first; f.open = true; } ++listed; return f; }
  size_t write(const uint8_t* data, size_t length) { if (!open || cardFull) return 0; ++cardWrites; card[path].append((const char*)data, length); return length; }
  void close() { open = false; }
};
struct CardMock {
  File open(const String& path, int mode = FILE_READ) {
    File f; f.path = path; f.folder = path == "/deckos" || path == "/deckos/"; f.open = f.folder || mode == FILE_WRITE || card.count(path);
    if (mode == FILE_WRITE) { card[path] = ""; ++cardWrites; }
    return f;
  }
  bool exists(const String& path) { return path == "/deckos/" || card.count(path) > 0; }   // the real card ignores a slash at the end
  bool remove(const String& path) { ++cardWrites; return card.erase(path) > 0; }
  bool rmdir(const String&) { return true; }
  bool rename(const String& from, const String& to) { if (!card.count(from) || card.count(to)) return false; card[to] = card[from]; card.erase(from); return true; }
} SD;
#include "card_save.h"

struct UpdateMock {
  std::string written; int begun = 0, aborted = 0; bool running = false, installed = false;
  bool begin(size_t, int) { ++begun; written.clear(); running = true; return true; }
  size_t write(uint8_t* data, size_t length) { written.append((char*)data, length); return length; }
  bool end(bool) { running = false; installed = true; return true; }
  void abort() { ++aborted; running = false; }
  const char* errorString() { return ""; }
} Update;
static const size_t UPDATE_SIZE_UNKNOWN = 0; enum { U_FLASH };

enum { UPLOAD_FILE_START, UPLOAD_FILE_WRITE, UPLOAD_FILE_END, UPLOAD_FILE_ABORTED };
enum { BASIC_AUTH }; static const size_t CONTENT_LENGTH_UNKNOWN = (size_t)-1;
struct HTTPUpload { int status = 0; String filename; uint8_t buf[64]; size_t currentSize = 0, totalSize = 0; };
struct WebServer {
  std::string sentPin, origin, host = "192.168.1.50", page; std::map<std::string, String> args; int answer = 0, answers = 0; bool askedForPin = false; std::map<std::string, std::string> headers; HTTPUpload current;
  explicit WebServer(int) {}
  void setContentLength(size_t) {}
  void sendContent(const String& text) { page += text; }
  template <class T> void streamFile(T&, const char*) { answer = 200; ++answers; }
  bool hasHeader(const char* name) { return std::string(name) == "Authorization" ? !sentPin.empty() : std::string(name) == "Origin" && !origin.empty(); }
  String header(const char* name) { return std::string(name) == "Origin" ? String(origin) : String("100"); }
  String hostHeader() { return String(host); }
  bool authenticate(const char* user, const char* pin) { return std::string(user) == "deckos" && sentPin == pin; }
  void requestAuthentication(int, const char*) { askedForPin = true; answer = 401; ++answers; }
  bool hasArg(const char* name) { return args.count(name) > 0; }
  String arg(const char* name) { return args.count(name) ? args[name] : String(); }
  void sendHeader(const char* name, const String& value) { headers[name] = value; }
  void send(int code, const char*, const String&) { answer = code; ++answers; }
  HTTPUpload& upload() { return current; }
  void newRequest(const char* pin) { sentPin = pin; page.clear(); args.clear(); headers.clear(); answer = answers = 0; askedForPin = false; }
};
using ShareWebServer = WebServer;
#include "app_share.h"
#include "app_ota.h"

// One upload, in WebServer's order. `cut`: the connection breaks half way. `silent`: it breaks and the server never says so.
enum Ending { WHOLE, CUT, SILENT };
static void sendFile(WebServer& server, void (*chunk)(), void (*page)(), const char* name, const std::string& data, Ending ending = WHOLE) {
  HTTPUpload& u = server.current; u = HTTPUpload(); u.filename = name;
  u.status = UPLOAD_FILE_START; chunk();
  for (size_t at = 0; at < data.size(); at += sizeof(u.buf)) {
    u.status = UPLOAD_FILE_WRITE; u.currentSize = min(sizeof(u.buf), data.size() - at); memcpy(u.buf, data.data() + at, u.currentSize); u.totalSize += u.currentSize; chunk();
    if (ending != WHOLE) break;
  }
  if (ending == SILENT) return;
  u.status = ending == CUT ? UPLOAD_FILE_ABORTED : UPLOAD_FILE_END; chunk();
  if (ending == WHOLE) page();
}
static void openShare() { delete share; share = new ShareState(); strcpy(share->pin, "4321"); card.clear(); card["/deckos/notes.md"] = "my old notes"; cardFull = false; cardWrites = 0; }
static void openUpdate() { delete otaState; otaState = new OtaSessionState(); strcpy(otaState->pin, "4321"); Update = UpdateMock(); }
static int upload(const char* pin, const char* name, const std::string& data, Ending ending = WHOLE) {
  share->server.newRequest(pin); sendFile(share->server, shareUploadChunk, shareUploadDone, name, data, ending); return share->server.answer;
}
static int visit(const char* pin) { share->server.newRequest(pin); shareSendFolderPage(); return share->server.answer; }

int main() {
  std::string big(300, 'x'); big[0] = '\xE9'; memcpy(&big[32], "\x32\x54\xCD\xAB", 4); /* the marks of an app file */ const auto untouched = [] { return card.size() == 1 && card["/deckos/notes.md"] == "my old notes" && cardWrites == 0; };

  // ---- Share Files: nothing without the PIN
  openShare();
  for (const char* pin : { "", "0000" }) for (Ending ending : { WHOLE, CUT, SILENT }) for (const char* name : { "notes.md", "new.txt" }) {
    openShare(); int answer = upload(pin, name, big, ending);
    CHECK(untouched(), "no PIN: an upload never touches the card"); CHECK(ending != WHOLE || answer == 401, "and is asked for the PIN"); CHECK(share->server.answers <= 1, "one answer per request");
  }
  openShare(); share->server.newRequest(""); share->server.args["path"] = "/deckos/notes.md"; shareDelete(); CHECK(untouched() && share->server.answer == 401, "no PIN: no deleting");
  share->server.newRequest("1111"); share->server.args["path"] = "/deckos/notes.md"; shareSendFile(); CHECK(share->server.answer == 401 && share->bytesSent == 0, "wrong PIN: no reading");

  // ---- Share Files: normal use
  openShare();
  CHECK_EQUAL_INT(visit("4321"), 200, "the right PIN opens the page");
  CHECK_EQUAL_INT(upload("4321", "new.txt", big), 303, "uploading works"); CHECK(card["/deckos/new.txt"] == big && card.size() == 2, "the file is there and nothing else");
  CHECK_EQUAL_INT(upload("4321", "notes.md", "better"), 303, "replacing works"); CHECK(card["/deckos/notes.md"] == "better", "with the new words");
  CHECK_EQUAL_INT(upload("4321", "empty.txt", ""), 303, "an empty file is fine"); CHECK(card.count("/deckos/empty.txt") == 1, "and is there");
  share->server.newRequest("4321"); share->server.args["path"] = "/deckos/new.txt"; shareDelete(); CHECK(share->server.answer == 200 && !card.count("/deckos/new.txt"), "deleting works");

  // ---- a failed upload never costs a file
  openShare(); upload("4321", "notes.md", big, CUT); CHECK(card.size() == 1 && card["/deckos/notes.md"] == "my old notes", "a cut-off upload keeps the old file and leaves no scraps");
  openShare(); cardFull = true; CHECK_EQUAL_INT(upload("4321", "notes.md", big), 500, "a full card says so"); CHECK(card.size() == 1 && card["/deckos/notes.md"] == "my old notes", "and keeps the old file");
  openShare(); upload("4321", "good.txt", "good"); CHECK_EQUAL_INT(upload("4321", "???", big), 500, "a bad name fails"); CHECK(card["/deckos/good.txt"] == "good", "without costing the file before it");
  openShare(); upload("4321", "good.txt", "good"); cardWrites = 0; upload("", "bad.txt", big); CHECK(cardWrites == 0, "no PIN: the card isn't touched after a good upload either");
  openShare(); upload("4321", "notes.md", big, SILENT); upload("", "notes.md", "sneaky"); CHECK(card["/deckos/notes.md"] == "my old notes", "a broken connection leaves no open door");
  openShare(); upload("4321", "notes.md", big, SILENT); CHECK_EQUAL_INT(upload("4321", "notes.md", "again"), 303, "trying again works"); CHECK(card["/deckos/notes.md"] == "again" && card.size() == 1, "cleanly");

  // ---- other websites: the browser adds the PIN by itself, so only the page's own requests may change anything
  const auto remove = [](const char* path) { share->server.newRequest("4321"); share->server.args["path"] = path; shareDelete(); return share->server.answer; };
  for (const char* origin : { "https://evil.example", "http://192.168.1.5", "http://192.168.1.50.evil.example", "http://evil.example/192.168.1.50", "https://192.168.1.50", "http://192.168.1.50:8080", "http://1192.168.1.50", "abcdefg192.168.1.50", "null" }) {
    openShare(); share->server.origin = origin;
    CHECK_EQUAL_INT(upload("4321", "notes.md", big), 403, "another website can't upload"); CHECK_EQUAL_INT(remove("/deckos/notes.md"), 403, "or delete"); CHECK(untouched(), "and the card isn't touched");
    openUpdate(); otaState->server.origin = origin; otaState->server.newRequest("4321"); sendFile(otaState->server, otaHandleUpload, otaFinishUpload, "fw.bin", big);
    CHECK(otaState->server.answer == 403 && Update.begun == 0 && !otaState->shouldReboot, "or install firmware");
  }
  for (const char* host : { "192.168.1.50", "deckos.local" }) { openShare(); share->server.host = host; share->server.origin = std::string("http://") + host; CHECK_EQUAL_INT(upload("4321", "new.txt", big), 303, "the page's own upload works"); CHECK_EQUAL_INT(remove("/deckos/new.txt"), 200, "and its delete"); }
  openShare(); share->server.host = ""; share->server.origin = "http://"; CHECK_EQUAL_INT(upload("4321", "new.txt", big), 403, "an empty host proves nothing");

  // ---- only inside /deckos
  for (const char* path : { "/", "", "/secret.txt", "/deckos", "/deckos/", "/deckos2/a", "/deckos/../secret.txt", "/deckos/..\\secret.txt", "deckos/notes.md", "/deckos/a\nb", "/deckos//..", "/DECKOS/../secret.txt" }) {
    openShare(); card["/secret.txt"] = "s"; card["/deckos2/a"] = "s"; const auto before = card;
    CHECK_EQUAL_INT(remove(path), 400, "can't delete outside the folder, or the folder itself");
    share->server.newRequest("4321"); share->server.args["path"] = path; shareSendFile(); CHECK(share->server.answer == 400 || share->server.answer == 404, "can't read there either");
    share->server.newRequest("4321"); share->server.args["dir"] = path; const bool inside = sharePathIsSafe(path); sendFile(share->server, shareUploadChunk, shareUploadDone, "x.txt", big);
    CHECK(!inside || strstr(path, "..") == nullptr, "a path with .. is never safe");
    CHECK(inside || (share->server.answer == 500 && card == before), "or write there"); CHECK(card.count("/secret.txt") && card["/secret.txt"] == "s" && !card.count("/x.txt"), "files outside stay as they are");
  }
  for (const char* name : { "../../evil.txt", "..\\..\\evil.txt", "/evil.txt", "C:\\evil.txt", "...evil.txt" }) { openShare(); upload("4321", name, big); CHECK(card.size() == 2 && card.count("/deckos/evil.txt"), "a sneaky name lands in the folder like any other"); }

  // ---- a file can be called anything without becoming part of the page
  openShare(); card["/deckos/a');alert(1);('<b>&\"x"] = "?"; visit("4321");
  CHECK(share->server.page.find("alert(1);('<b>") == std::string::npos && share->server.page.find("a&#39;);alert(1);(&#39;&lt;b&gt;&amp;&quot;x") != std::string::npos, "names are shown, never run");
  CHECK(share->server.page.find("data-path='/deckos/notes.md' onclick='return del(this)'") != std::string::npos && share->server.page.find("function del(a)") != std::string::npos, "the delete link still works");
  CHECK(share->server.headers["X-Frame-Options"] == "DENY", "no other site can wrap the page");

  // ---- wrong PINs
  openShare(); nowMs = 0xFFFFFF00u;   // the clock wraps during the wait
  for (int i = 0; i < 100; ++i) visit(""); CHECK_EQUAL_INT(visit("4321"), 200, "asking for the page without a PIN is no wrong guess");
  for (int i = 0; i < 4; ++i) CHECK_EQUAL_INT(visit("0000"), 401, "a wrong PIN may try again"); CHECK_EQUAL_INT(visit("4321"), 200, "four mistakes are forgiven");
  CHECK_EQUAL_INT(visit("0000"), 429, "the fifth starts the wait, and a right one in between doesn't clear the count");
  CHECK(share->server.headers["Retry-After"] == "60" && !share->server.askedForPin, "it says how long");
  CHECK_EQUAL_INT(visit("4321"), 429, "nobody gets in meanwhile"); CHECK_EQUAL_INT(upload("4321", "x.txt", big), 429, "not by uploading either"); CHECK(untouched(), "the card stays as it was");
  nowMs += 59999; CHECK_EQUAL_INT(visit("4321"), 429, "just before the end"); CHECK_EQUAL_INT(share->guard.secondsLeft(nowMs), 1, "one second left");
  nowMs += 1; CHECK_EQUAL_INT(visit("4321"), 200, "then the right PIN works again");
  uint32_t waits[7]; for (uint32_t& wait : waits) { while (visit("0000") != 429) {} wait = share->guard.waitMs / 60000; nowMs += share->guard.waitMs; }
  CHECK(waits[0] == 2 && waits[1] == 4 && waits[2] == 8 && waits[3] == 15 && waits[6] == 15, "each wait is longer, up to 15 minutes");
  long guesses = 0; openShare(); for (uint32_t start = nowMs; nowMs - start < 86400000u; nowMs += 1000) if (!share->guard.locked(nowMs)) { visit("0000"); ++guesses; }
  printf("wrong guesses possible in a whole day: %ld of 10000\n", guesses); CHECK(guesses < 600, "a day of guessing gets nowhere");
  openShare(); CHECK_EQUAL_INT(visit("4321"), 200, "opening the screen again starts fresh");

  // ---- Wi-Fi Update
  const auto update = [](const char* pin, const std::string& data, Ending ending = WHOLE) { otaState->server.newRequest(pin); sendFile(otaState->server, otaHandleUpload, otaFinishUpload, "fw.bin", data, ending); return otaState->server.answer; };
  for (const char* pin : { "", "0000" }) { openUpdate(); CHECK_EQUAL_INT(update(pin, big), 401, "no PIN: no update"); CHECK(Update.begun == 0 && Update.written.empty() && !otaState->shouldReboot && otaState->server.answers == 1, "nothing is written"); }
  openUpdate(); CHECK_EQUAL_INT(update("4321", big), 200, "the right PIN updates"); CHECK(Update.installed && Update.written == big && otaState->shouldReboot, "completely");
  for (const std::string& wrong : { std::string(300, 'x'), std::string("\xE9"), [&] { std::string bootloader = big; bootloader[32] = 0x50; return bootloader; }() }) {
    openUpdate(); CHECK_EQUAL_INT(update("4321", wrong), 500, "something else than an app file is refused"); CHECK(Update.written.empty() && Update.aborted == 1 && !Update.installed && !otaState->shouldReboot && strstr(otaState->errorLine, "-app.bin"), "before anything is written, and the screen says why");
  }
  openUpdate(); update("4321", big, CUT); CHECK(Update.aborted == 1 && !Update.installed && !otaState->shouldReboot, "a cut-off update is dropped");
  openUpdate(); update("4321", big, SILENT); std::string before = Update.written; update("", big); CHECK(!Update.installed && Update.written == before && !otaState->shouldReboot, "a broken connection leaves no open door");
  openUpdate(); for (int i = 0; i < 3; ++i) update("0000", big); CHECK_EQUAL_INT(update("4321", big), 429, "wrong PINs start the wait"); CHECK(Update.begun == 0, "and hold back even the right one");
  openUpdate(); for (int i = 0; i < 5; ++i) otaState->guard.wrongPin(nowMs); otaState->server.newRequest("4321"); otaSendPage(); CHECK_EQUAL_INT(otaState->server.answer, 429, "guesses from the Arduino IDE count too");

  delete share; share = nullptr; delete otaState; otaState = nullptr;
  return finishTests("network_access");
}
