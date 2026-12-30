#pragma once
#include <WiFi.h>
enum { HTTPC_DISABLE_FOLLOW_REDIRECTS, HTTPC_STRICT_FOLLOW_REDIRECTS, HTTPC_ERROR_CONNECTION_REFUSED = -1 };
class HTTPClient {
  Client* client = nullptr; std::string url; pc::Reply reply;
  int ask() { pc::asked.push_back(url); reply = pc::web && WiFi.status() == WL_CONNECTED ? pc::web(url) : pc::Reply{}; delay(reply.status ? reply.afterMs : 200); if (client) { client->in = reply.body; client->at = 0; client->on = false; } return reply.status ? reply.status : HTTPC_ERROR_CONNECTION_REFUSED; }
public:
  static String errorToString(int) { return "connection refused"; }
  bool begin(Client& c, const String& u) { client = &c; url = u.c_str(); return true; } bool begin(const String& u) { client = nullptr; url = u.c_str(); return true; } void end() {}
  void setTimeout(uint32_t) {} void setConnectTimeout(int32_t) {} void useHTTP10(bool) {} void setFollowRedirects(int) {} void setReuse(bool) {} void setUserAgent(const String&) {} void collectHeaders(const char**, size_t) {} void addHeader(const String&, const String&) {}
  int GET() { return ask(); } int POST(const String&) { return ask(); } int POST(uint8_t*, size_t) { return ask(); } template <class... A> int sendRequest(A...) { return ask(); }
  String header(const char* n) { auto f = reply.headers.find(n); return f == reply.headers.end() ? String() : String(f->second); } bool hasHeader(const char* n) { return reply.headers.count(n) > 0; } int getSize() { return (int)reply.body.size(); } String getString() { return String(reply.body); } bool connected() { return client && client->connected(); } Client* getStreamPtr() { return client; } Client& getStream() { return *client; }
};
