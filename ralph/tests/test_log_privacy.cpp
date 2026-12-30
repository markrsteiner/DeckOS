// Does the log keep secrets? Runs the real download code (DeckOS/web_fetch.h) with made-up secrets through everything that can
// happen on the way, and reads every line it logs and every error it would show.
// REQUIRES: website_name.h web_fetch.h
#define NETWORK_TEST
#include "test_support.h"
#include <atomic>
#include <ctype.h>
#include <map>
#include <stdarg.h>
#include <stdlib.h>
#include <string>
#include <vector>
#include "website_name.h"

struct String : std::string {
  using std::string::string;
  String() {}
  String(const std::string& s) : std::string(s) {}
  explicit String(int32_t n) : std::string(std::to_string(n)) {}
  explicit String(char c) : std::string(1, c) {}
  bool startsWith(const char* s) const { return rfind(s, 0) == 0; }
  int indexOf(const std::string& s, size_t from = 0) const { size_t at = find(s, from); return at == npos ? -1 : (int)at; }
  int indexOf(char c, size_t from = 0) const { size_t at = find(c, from); return at == npos ? -1 : (int)at; }
  String substring(size_t from) const { return substr(from); }
  String substring(size_t from, size_t to) const { return substr(from, to - from); }
  void toLowerCase() { for (char& c : *this) c = (char)tolower(c); }
  long toInt() const { return atol(c_str()); }
};
enum LogLevel { LEVEL_DEBUG, LEVEL_INFO, LEVEL_WARN, LEVEL_ERROR };
static std::string logged;
static void logf(LogLevel, const char* tag, const char* format, ...) { char line[2000]; va_list a; va_start(a, format); vsnprintf(line, sizeof(line), format, a); va_end(a); logged += std::string(tag) + " " + line + "\n"; }
static struct { uint32_t getFreeHeap() { return 100000; } } ESP;
enum { MALLOC_CAP_8BIT }; static uint32_t heap_caps_get_largest_free_block(int) { return 50000; }
static void serviceBackgroundTasks() {}
static const char* const WEBSITE_NOT_VERIFIED = "Couldn't verify the website";
struct Stream {}; struct WiFiClient { bool refused = false; void stop() {} void setHandshakeTimeout(int) {} }; using SecureWebClient = WiFiClient;
enum { HTTPC_DISABLE_FOLLOW_REDIRECTS };

// The pretend internet: what each request answers
struct Answer { int status; std::string location; bool refused = false; };
static std::vector<Answer> answers; static size_t asked = 0; static bool beginWorks = true; static std::vector<std::string> requests;
struct HTTPClient {
  Answer now{ 0, "" }; WiFiClient* client = nullptr;
  static String errorToString(int) { return "connection refused"; }
  void end() {} void setTimeout(uint32_t) {} void setConnectTimeout(int32_t) {} void useHTTP10(bool) {} void setFollowRedirects(int) {} void setReuse(bool) {} void setUserAgent(const char*) {}
  void collectHeaders(const char**, size_t) {} void addHeader(const char*, const String&) {} bool connected() { return true; } Stream* getStreamPtr() { return nullptr; } int getSize() { return 10; }
  bool begin(WiFiClient& c, const String& url) { client = &c; requests.push_back(url); return beginWorks; }
  int GET() { now = answers[asked < answers.size() ? asked++ : answers.size() - 1]; client->refused = now.refused; return now.status; }
  String header(const char* name) { return std::string(name) == "Location" ? String(now.location) : String(); }
};
#include "web_fetch.h"

static bool keptSecret(const WebFetch& fetch) {
  for (const char* secret : { "SECRET", "hunter2", "/feed", "/ical", "?", "@" }) if ((logged + std::string(fetch.errorText)).find(secret) != std::string::npos) { printf("  leaked %s in:\n%s", secret, logged.c_str()); return false; }
  return true;
}

int main() {
  // ---- which website, and nothing else
  const char* names[][2] = {
    { "https://example.com/feed/SECRET?key=SECRET", "https://example.com" }, { "http://example.com?SECRET", "http://example.com" }, { "https://example.com#SECRET", "https://example.com" },
    { "https://example.com:8443/SECRET", "https://example.com:8443" }, { "https://me:hunter2@example.com/x", "https://example.com" }, { "https://me:hun@ter2@example.com/x", "https://example.com" },
    { "https://example.com/a@SECRET", "https://example.com" }, { "https://example.com\\SECRET", "https://example.com" }, { "https://", "https://" }, { "", "(not a web link)" }, { "SECRET", "(not a web link)" }, { "webcal://example.com/SECRET", "(not a web link)" } };
  for (auto& n : names) CHECK_EQUAL_TEXT(WebsiteName(n[0]).text, n[1], "only the website's name");
  CHECK(strlen(WebsiteName(("https://" + std::string(500, 'a')).c_str()).text) == 63, "a very long name is cut short");

  // ---- the real download code, with everything that can happen
  const std::string feed = "https://me:hunter2@pod.example/feed/SECRET1?key=SECRET2";
  const std::vector<std::vector<Answer>> stories = {
    { { 200, "" } }, { { 404, "" } }, { { -1, "" } }, { { -1, "", true } }, { { 302, "" } }, { { 302, "ftp://x.example/SECRET3" } }, { { 302, "/feed/SECRET4" }, { 200, "" } }, { { 302, "https://cdn.example/SECRET5?t=SECRET6" }, { 500, "" } },
    { { 301, "http://plain.example/SECRET7" }, { 200, "" } }, { { 302, "https://loop.example/SECRET8" } } };
  for (const auto& story : stories) for (int kind = 0; kind < 3; ++kind) for (bool works : { true, false }) {
    WebFetch fetch; std::atomic<bool> cancelled{ false }; logged.clear(); requests.clear(); asked = 0; answers = story; beginWorks = works; fetch.hideUrlInLogs = kind == 1;
    const bool opened = kind == 2 ? fetch.openPublicFeed(feed, cancelled) : fetch.open(feed);
    CHECK(keptSecret(fetch), "nothing private in the log or the error"); CHECK(opened || fetch.errorText.length(), "a failure says something");
    CHECK(kind != 1 || logged.find("example") == std::string::npos, "a private calendar link doesn't even show its website");
    if (kind == 1) { bool safe = true; for (const std::string& r : requests) safe &= r.rfind("https://", 0) == 0; CHECK(safe, "a private link never goes over plain http"); }
  }
  { WebFetch fetch; logged.clear(); requests.clear(); asked = 0; beginWorks = true; answers = { { 404, "" } }; fetch.open(feed);
    CHECK(logged.find("https://pod.example") != std::string::npos && logged.find("404") != std::string::npos, "still enough in the log to find a problem"); CHECK_EQUAL_TEXT(requests[0].c_str(), feed.c_str(), "and the request itself is unchanged"); }
  return finishTests("log_privacy");
}
