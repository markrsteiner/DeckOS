// =====================================================================
//  Web downloads for podcasts: follows redirects (podcast links usually
//  bounce through 2-3 tracking sites), picks plain or encrypted per hop,
//  and avoids "chunked" replies so the bytes can be read straight through.
// =====================================================================
#pragma once
#include <memory>
#include <new>
#include "screen_text.h"
#include "website_name.h"
#ifndef NETWORK_TEST   // ralph/tests/test_log_privacy.cpp brings its own
#include "core.h"
#include <HTTPClient.h>
#include <WiFiClient.h>
#include "secure_web.h"
#endif
#include <atomic>

class WebFetch {
public:
  int statusCode = 0;
  int32_t contentLength = -1;   // -1 when the server doesn't say
  String finalUrl;
  String contentType;
  String errorText;
  String rangeValidator;
  bool hideUrlInLogs = false;
  bool preferHttp11 = false;    // some servers (adsb.lol) refuse HTTP/1.0 with 426; the caller then handles chunkedReply
  bool chunkedReply = false;    // the reply came as "Transfer-Encoding: chunked" (only possible with preferHttp11)   // private links (the calendar): log lines say "(private link)" and never the address
  String shownUrl(const String& url) const { return hideUrlInLogs ? String("(private link)") : String(WebsiteName(url).text); }
  uint32_t rangeStart = 0, rangeTotal = 0;

  bool open(String url, uint32_t timeoutMs = 12000, int32_t offset = -1, const char* validator = nullptr) {
    return openUrl(std::move(url), timeoutMs, offset, validator, nullptr);
  }

  bool openPublicFeed(const String& url, const std::atomic<bool>& cancelled) {
    return openUrl(url, 3500, -1, nullptr, &cancelled);
  }

private:
  bool openUrl(String url, uint32_t timeoutMs, int32_t offset, const char* validator, const std::atomic<bool>* cancelled) {
    close();
    finalUrl = ""; errorText = ""; rangeValidator = ""; rangeStart = rangeTotal = 0; chunkedReply = false;
    for (int hop = 0; hop < (cancelled ? 4 : 12); ++hop) {
      if (cancelled && cancelled->load()) return false;
      if (!cancelled) serviceBackgroundTasks();
      bool encrypted = url.startsWith("https://");
      if (cancelled && !encrypted) { errorText = "Feed needs HTTPS"; return false; }
      if (!encrypted && !url.startsWith("http://")) { errorText = "Not a web link"; logf(LEVEL_ERROR, "WEB", "not a web link: %s", shownUrl(url).c_str()); return false; }
      if (encrypted) logf(LEVEL_DEBUG, "WEB", "https needs ~40 KB: %luK free, biggest block %luK", (unsigned long)(ESP.getFreeHeap() / 1024),
                          (unsigned long)(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) / 1024));
      httpClient.end();
      plainClient.stop(); secureClient.stop();
      httpClient.setTimeout(timeoutMs);
      httpClient.setConnectTimeout(cancelled ? timeoutMs : 8000);
      if (cancelled) secureClient.setHandshakeTimeout(6);
      httpClient.useHTTP10(!preferHttp11);         // no chunked replies (unless the caller asked for HTTP/1.1)
      httpClient.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
      httpClient.setReuse(false);
      bool started = encrypted ? httpClient.begin(secureClient, url) : httpClient.begin(plainClient, url);
      if (!started) { errorText = "Bad link"; logf(LEVEL_ERROR, "WEB", "bad link: %s", shownUrl(url).c_str()); return false; }
      httpClient.setUserAgent(cancelled ? "DeckOS/2.0 (personal feed reader)" : "Mozilla/5.0 (DeckOS 2.0; M5Stack Cardputer) PodcastPlayer");
      static const char* wantedHeaders[] = { "Location", "Content-Type", "Content-Range", "ETag", "Last-Modified", "Transfer-Encoding" };
      httpClient.collectHeaders(wantedHeaders, 6);
      if (offset >= 0) {
        httpClient.addHeader("Range", "bytes=" + String(offset) + "-");
        if (validator && *validator) httpClient.addHeader("If-Range", validator);
      }
      statusCode = httpClient.GET();
      if (!cancelled) serviceBackgroundTasks();
      if (cancelled && cancelled->load()) return false;
      if (statusCode == 301 || statusCode == 302 || statusCode == 303 || statusCode == 307 || statusCode == 308) {
        String location = httpClient.header("Location");
        if (!location.length()) { errorText = "Redirect with no address"; logf(LEVEL_ERROR, "WEB", "HTTP %d redirect with no Location", statusCode); return false; }
        if (location.startsWith("//")) location = url.substring(0, url.indexOf("//")) + location;   // another site, same kind of link
        else if (location.startsWith("/")) {   // same site, new path
          int pathStart = url.indexOf('/', url.indexOf("//") + 2);
          location = (pathStart > 0 ? url.substring(0, pathStart) : url) + location;
        }
        // A private link never leaves the encrypted road, whoever asks for it.
        if (hideUrlInLogs && encrypted && !location.startsWith("https://")) { errorText = "Unsafe redirect"; logf(LEVEL_ERROR, "WEB", "private link redirected to plain http: refused"); return false; }
        url = location;
        logf(LEVEL_DEBUG, "WEB", "HTTP %d -> %s", statusCode, shownUrl(url).c_str());
        continue;
      }
      if (statusCode == 200 || statusCode == 206) {
        finalUrl = url; contentLength = httpClient.getSize();
        contentType = httpClient.header("Content-Type");
        contentType.toLowerCase();
        chunkedReply = httpClient.header("Transfer-Encoding").indexOf("chunked") >= 0;
        rangeValidator = httpClient.header("ETag");
        if (!rangeValidator.length() || rangeValidator.startsWith("W/")) rangeValidator = httpClient.header("Last-Modified");
        if (statusCode == 206) {
          unsigned long start, end, total;
          if (sscanf(httpClient.header("Content-Range").c_str(), "bytes %lu-%lu/%lu", &start, &end, &total) == 3 &&
              start <= end && end < total && end - start + 1 == (unsigned long)contentLength) {
            rangeStart = start;
            rangeTotal = total;
          }
        }
        logf(LEVEL_INFO, "WEB", "HTTP %d, %ld bytes, after %d redirect%s", statusCode, (long)contentLength, hop, hop == 1 ? "" : "s");
        return true;
      }
      errorText = encrypted && statusCode < 0 && secureClient.refused ? String(WEBSITE_NOT_VERIFIED) : statusCode < 0 ? String("No answer (") + HTTPClient::errorToString(statusCode) + ")" : "Server said " + String(statusCode);
      logf(LEVEL_ERROR, "WEB", "%s from %s (%luK free, biggest block %luK)", errorText.c_str(), shownUrl(url).c_str(), (unsigned long)(ESP.getFreeHeap() / 1024),
           (unsigned long)(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) / 1024));
      httpClient.end();
      return false;
    }
    errorText = "Too many redirects";
    logf(LEVEL_ERROR, "WEB", "too many redirects, last: %s", shownUrl(url).c_str());
    return false;
  }

public:
  Stream* stream() { return httpClient.getStreamPtr(); }
  bool stillConnected() { return httpClient.connected(); }
  void close() { httpClient.end(); plainClient.stop(); secureClient.stop(); }
  ~WebFetch() { close(); }

private:
  HTTPClient httpClient;
  WiFiClient plainClient;
  SecureWebClient secureClient;
};

// Percent-encode for a search term in a link.
String urlEncode(const String& text) {
  String encoded;
  const char* hex = "0123456789ABCDEF";
  for (size_t index = 0; index < text.length(); ++index) {
    char c = text[index];
    if (isalnum((unsigned char)c) || c == '-' || c == '_' || c == '.' || c == '~') encoded += c;
    else if (c == ' ') encoded += '+';
    else { encoded += '%'; encoded += hex[(c >> 4) & 15]; encoded += hex[c & 15]; }
  }
  return encoded;
}

// Text to keep or measure the way the screen shows it (screen_text.h), without control characters.
String toScreenText(const String& text) {
  std::unique_ptr<char[]> plain(new (std::nothrow) char[text.length() * 2 + 4]);   // "..." for one 3-byte letter is the most it grows
  if (!plain) return text;
  size_t length = plainScreenText(text.c_str(), plain.get(), text.length() * 2 + 4), kept = 0;
  for (size_t i = 0; i < length; ++i) if ((uint8_t)plain[i] >= 0x20 || plain[i] == '\n') plain[kept++] = plain[i];
  plain[kept] = 0;
  return String(plain.get());
}

String decodeXmlEntities(const String& text) {
  if (text.indexOf('&') < 0) return text;
  String result;
  for (size_t index = 0; index < text.length(); ++index) {
    char c = text[index];
    if (c != '&') { result += c; continue; }
    int end = text.indexOf(';', index);
    if (end < 0 || end - (int)index > 10) { result += c; continue; }
    String entity = text.substring(index + 1, end);
    if (entity == "amp") result += '&';
    else if (entity == "lt") result += '<';
    else if (entity == "gt") result += '>';
    else if (entity == "quot") result += '"';
    else if (entity == "apos" || entity == "#39") result += '\'';
    else if (entity == "nbsp") result += ' ';
    else if (entity.startsWith("#")) {
      long code = entity.startsWith("#x") || entity.startsWith("#X") ? strtol(entity.c_str() + 2, nullptr, 16) : entity.substring(1).toInt();
      if (code >= 32 && code < 127) result += (char)code;
      else if (code >= 0x80 && code < 0x800) { result += (char)(0xC0 | code >> 6); result += (char)(0x80 | (code & 63)); }   // as UTF-8, like the rest
      else if (code >= 0x800 && code < 0x10000) { result += (char)(0xE0 | code >> 12); result += (char)(0x80 | (code >> 6 & 63)); result += (char)(0x80 | (code & 63)); }
    } else { result += '&'; result += entity; result += ';'; }
    index = end;
  }
  return result;
}

// Short, stable id for a link (FNV-1a), used for file names and saved positions.
String shortHashOf(const String& text) {
  uint32_t hash = 2166136261UL;
  for (size_t index = 0; index < text.length(); ++index) { hash ^= (uint8_t)text[index]; hash *= 16777619UL; }
  char hex[10];
  snprintf(hex, sizeof(hex), "%08lx", (unsigned long)hash);
  return hex;
}
