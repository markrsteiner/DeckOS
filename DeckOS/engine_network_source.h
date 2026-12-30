// =====================================================================
//  The engine's network source (runs in the engine's source task, on
//  core 0 next to Wi-Fi; never in the decode task). Stack-light on purpose:
//  the request goes out in pieces, redirects are resolved in place in the
//  link buffer, reads are 512 bytes (the task also carries TLS and, with
//  CONFIG_LWIP_TCPIP_CORE_LOCKING, lwIP's send path): connects, follows redirects, and pushes the audio
//  bytes into the ring through HttpStreamParser (which takes out headers,
//  chunk framing and ICY metadata, and picks up the song title).
//  TLS is only set up for https links (SecureWebClient lives on the
//  heap, and only while it's needed).
// =====================================================================
#pragma once
#include "core.h"
#include "http_stream_parser.h"
#include "byte_ring.h"
#include "radio_rewind.h"
#include <NetworkClient.h>
#include "secure_web.h"
#include <lwip/dns.h>
#include <lwip/sockets.h>
#include <lwip/tcpip.h>

bool streamOpenCancelled();

static const int STREAM_MAX_REDIRECTS = 12;   // podcast links go through up to 8 tracking hops
static const uint32_t STREAM_CONNECT_TIMEOUT_MS = 6000;
static const uint32_t STREAM_DNS_TIMEOUT_MS = 9000;       // allow lwIP to reach the backup resolver after primary retries
static const uint32_t STREAM_SILENCE_TIMEOUT_MS = 8000;   // no bytes this long: the connection is dead

struct StreamDnsLookup {
  std::atomic<uint8_t> users{2};   // the stream worker and the lwIP callback
  std::atomic<bool> done{false};
  uint32_t address = 0;
};

void releaseStreamDnsLookup(StreamDnsLookup* lookup) {
  if (lookup->users.fetch_sub(1) == 1) delete lookup;
}

void onStreamDnsResult(const char*, const ip_addr_t* address, void* context) {
  auto* lookup = static_cast<StreamDnsLookup*>(context);
  if (address) lookup->address = ip4_addr_get_u32(ip_2_ip4(address));
  lookup->done.store(true);
  releaseStreamDnsLookup(lookup);
}

bool resolveStreamAddress(const char* host, IPAddress& address) {
  if (address.fromString(host)) return true;
  auto* lookup = new (std::nothrow) StreamDnsLookup;
  if (!lookup) return false;
  // The Wi-Fi station gets an IPv4 lease. Keep the DNS wait cancellable and finish it before allocating TLS.
  ip_addr_t cachedAddress;
  LOCK_TCPIP_CORE();
  err_t result = dns_gethostbyname_addrtype(host, &cachedAddress, onStreamDnsResult, lookup, LWIP_DNS_ADDRTYPE_IPV4);
  UNLOCK_TCPIP_CORE();
  if (result != ERR_INPROGRESS) {
    delete lookup;   // a cached answer or an immediate failure needs no callback
    if (result != ERR_OK) return false;
    address = IPAddress(ip4_addr_get_u32(ip_2_ip4(&cachedAddress)));
    return true;
  }
  uint32_t started = millis();
  while (!lookup->done.load() && !streamOpenCancelled() && millis() - started < STREAM_DNS_TIMEOUT_MS)
    vTaskDelay(pdMS_TO_TICKS(10));
  uint32_t resolvedAddress = lookup->done.load() ? lookup->address : 0;
  releaseStreamDnsLookup(lookup);
  address = IPAddress(resolvedAddress);
  return resolvedAddress != 0;
}

struct NetworkStream {
  NetworkClient plainClient;
  SecureWebClient* secureClient = nullptr;
  Client* activeClient = nullptr;
  HttpStreamParser parser;
  std::string currentUrl;          // only the active stream owns its redirect URL, including signed query strings
  bool isHttps = false;
  bool isLiveStream = true;            // no Content-Length: a radio station
  int redirectsFollowed = 0;
  uint32_t lastDataMs = 0, connectMs = 0;
  uint64_t bytesReceived = 0;
  bool reconnectedOnce = false;
  // seeking a podcast episode (a file on a web server): reopen the final link with "Range: bytes=rangeStart-"
  uint32_t rangeStart = 0;
  int64_t totalBytes = -1;             // the whole file, from the first answer's Content-Length
  bool lastRangeHonored = false;       // the server answered 206 to our Range
  uint64_t connectionBytes = 0;        // audio bytes read on the current connection (the file position = rangeStart + this)
  int resumeRetries = 0;               // reconnects of a file that stalled or was cut off (podcasts)
};
NetworkStream networkStream;

// "https://host:port/path?x" -> parts. False if it isn't an http(s) link.
bool splitStreamUrl(const char* url, bool& https, char* host, size_t hostCapacity, uint16_t& port, const char*& path) {
  if (strncmp(url, "https://", 8) == 0) { https = true; url += 8; port = 443; }
  else if (strncmp(url, "http://", 7) == 0) { https = false; url += 7; port = 80; }
  else return false;
  const char* hostEnd = url;
  while (*hostEnd && *hostEnd != '/' && *hostEnd != ':' && *hostEnd != '?') hostEnd++;
  size_t hostLength = (size_t)(hostEnd - url);
  if (hostLength == 0 || hostLength >= hostCapacity) return false;
  memcpy(host, url, hostLength); host[hostLength] = 0;
  if (*hostEnd == ':') { port = (uint16_t)atoi(hostEnd + 1); while (*hostEnd && *hostEnd != '/' && *hostEnd != '?') hostEnd++; }
  path = *hostEnd ? hostEnd : "/";
  return true;
}

void resolveStreamRedirect(std::string& url, std::string location) {
  if (location.compare(0, 7, "http://") == 0 || location.compare(0, 8, "https://") == 0) {
    url.swap(location);
    return;
  }
  size_t schemeEnd = url.find("://");
  if (location.compare(0, 2, "//") == 0) { url.resize(schemeEnd + 1); url += location; return; }
  size_t authorityEnd = url.find_first_of("/?#", schemeEnd + 3);
  if (authorityEnd == std::string::npos) authorityEnd = url.size();
  size_t queryStart = url.find_first_of("?#", authorityEnd);
  if (queryStart != std::string::npos) url.resize(queryStart);
  if (location[0] == '/') url.resize(authorityEnd);
  else if (location[0] != '?') {
    if (authorityEnd == url.size()) url += '/';
    else url.resize(url.rfind('/') + 1);
  }
  url += location;
}

void closeNetworkStream() {
  networkStream.plainClient.stop();
  if (networkStream.secureClient) { networkStream.secureClient->stop(); delete networkStream.secureClient; networkStream.secureClient = nullptr; }
  networkStream.activeClient = nullptr;
}

bool writeStreamRequestPart(const char* data, size_t length) {
  if (streamOpenCancelled()) return false;
  if (networkStream.isHttps)
    return networkStream.secureClient->write((const uint8_t*)data, length) == length;
  // NetworkClient::write can wait many seconds on a stalled socket. These are small HTTP request pieces.
  int socket = networkStream.plainClient.fd();
  uint32_t started = millis();
  while (length && !streamOpenCancelled() && millis() - started < 1500) {
    int sent = lwip_send(socket, data, length, MSG_DONTWAIT);
    if (sent > 0) { data += sent; length -= sent; }
    else if (sent < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) vTaskDelay(pdMS_TO_TICKS(5));
    else return false;
  }
  return length == 0;
}

// Opens one URL and reads until the headers are done. Returns 1 = audio follows, 0 = redirect (currentUrl updated), -1 = failed.
int openOneStreamHop(char* failureText, size_t failureCapacity) {
  if (streamOpenCancelled()) return -1;
  char host[128]; uint16_t port; const char* path; bool https;
  if (!splitStreamUrl(networkStream.currentUrl.c_str(), https, host, sizeof(host), port, path)) {
    snprintf(failureText, failureCapacity, "Not a web link"); return -1;
  }
  closeNetworkStream();
  networkStream.isHttps = https;
  uint32_t startMs = millis();
  IPAddress address;
  if (!resolveStreamAddress(host, address)) {
    if (!streamOpenCancelled()) {
      snprintf(failureText, failureCapacity, "Couldn't resolve %s", host);
      logf(LEVEL_WARN, "ENGINE", "DNS failed for %s after %lu ms", host, (unsigned long)(millis() - startMs));
    }
    return -1;
  }
  if (streamOpenCancelled()) return -1;
  if (https) {
    networkStream.secureClient = new (std::nothrow) SecureWebClient();
    if (!networkStream.secureClient) { snprintf(failureText, failureCapacity, "No memory for https"); return -1; }
    networkStream.secureClient->setHandshakeTimeout(6);
    networkStream.activeClient = networkStream.secureClient;
  } else {
    networkStream.activeClient = &networkStream.plainClient;
  }
  logf(LEVEL_DEBUG, "ENGINE", "connecting to %s:%u (wifi %d, %luK free, biggest %luK)", host, port, (int)WiFi.status(),
       (unsigned long)(ESP.getFreeHeap() / 1024), (unsigned long)(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) / 1024));
  // Up to three tries (4 s, then 3 s each): on a weak Wi-Fi link one SYN or DNS answer gets lost
  // now and then, and a single 6 s try left the station dead after an alert.
  int connected = 0;
  for (int attempt = 0; attempt < 3 && !connected && !streamOpenCancelled(); ++attempt) {
    uint32_t timeoutMs = attempt == 0 ? 4000 : 3000;
    if (https) {
      connected = networkStream.secureClient->connectTo(address, port, host, timeoutMs);
      if (networkStream.secureClient->refused) {   // trying again won't change who it is
        snprintf(failureText, failureCapacity, "%s", WEBSITE_NOT_VERIFIED);
        return -1;
      }
    } else connected = networkStream.plainClient.connect(address, port, timeoutMs);
    if (streamOpenCancelled()) return -1;
    if (!connected) {
      logf(LEVEL_WARN, "ENGINE", "connect try %d to %s failed (signal %d dBm)", attempt + 1, host, (int)WiFi.RSSI());
      if (https) networkStream.secureClient->stop(); else networkStream.plainClient.stop();
      if (WiFi.status() != WL_CONNECTED) break;
      vTaskDelay(pdMS_TO_TICKS(200));
    }
  }
  networkStream.connectMs = millis() - startMs;
  if (!connected) {
    snprintf(failureText, failureCapacity, "Couldn't connect to %s (%s)", host, https ? "https" : "http");
    logf(LEVEL_ERROR, "ENGINE", "connect failed: %s:%u %s after %lu ms (%luK free, biggest %luK)", host, port, https ? "https" : "http",
         (unsigned long)networkStream.connectMs, (unsigned long)(ESP.getFreeHeap() / 1024), (unsigned long)(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) / 1024));
    return -1;
  }
  // the request in three writes (no 1.4 KB buffer on this task's stack): "GET ", the path, then the headers
  char headers[256];
  int headersLength = snprintf(headers, sizeof(headers),
                               " HTTP/1.1\r\nHost: %s\r\nUser-Agent: DeckOS/3.0 (M5Stack Cardputer)\r\nAccept: */*\r\n"
                               "Icy-MetaData: 1\r\nConnection: close\r\n\r\n", host);
  if (headersLength <= 0 || headersLength >= (int)sizeof(headers)) { snprintf(failureText, failureCapacity, "Link too long"); return -1; }
  bool requestSent = writeStreamRequestPart("GET ", 4) && writeStreamRequestPart(path, strlen(path));
  if (networkStream.rangeStart) {
    // the Range line goes right after the request line ("GET /path HTTP/1.1" ends at the first CR LF of headers)
    char rangeLine[48];
    int rangeLength = snprintf(rangeLine, sizeof(rangeLine), "Range: bytes=%lu-\r\n", (unsigned long)networkStream.rangeStart);
    const char* firstLineEnd = strstr(headers, "\r\n") + 2;
    requestSent = requestSent && writeStreamRequestPart(headers, firstLineEnd - headers) &&
                  writeStreamRequestPart(rangeLine, rangeLength) &&
                  writeStreamRequestPart(firstLineEnd, headersLength - (firstLineEnd - headers));
  } else {
    requestSent = requestSent && writeStreamRequestPart(headers, headersLength);
  }
  if (!requestSent) {
    snprintf(failureText, failureCapacity, "Couldn't send request to %s", host);
    return -1;
  }
  networkStream.parser.reset();
  networkStream.connectionBytes = 0;
  networkStream.lastDataMs = millis();
  // read the headers (a few hundred bytes; any audio after them is kept for the ring)
  uint8_t input[2];
  while (networkStream.parser.state() == HTTP_READING_HEADERS) {
    if (streamOpenCancelled()) return -1;
    int available = networkStream.activeClient->available();
    if (available <= 0) {
      if (!networkStream.activeClient->connected() || millis() - networkStream.lastDataMs > STREAM_CONNECT_TIMEOUT_MS) {
        snprintf(failureText, failureCapacity, "No answer from %s", host); return -1;
      }
      vTaskDelay(pdMS_TO_TICKS(5));
      continue;
    }
    // one byte at a time until the blank line, so no audio is read into this little buffer before the ring can take it
    int read = networkStream.activeClient->read(input, 1);
    if (read <= 0) {
      if (millis() - networkStream.lastDataMs > STREAM_CONNECT_TIMEOUT_MS) {
        snprintf(failureText, failureCapacity, "No answer from %s", host);
        return -1;
      }
      vTaskDelay(pdMS_TO_TICKS(5));
      continue;
    }
    size_t written = 0;
    networkStream.parser.feed(input, (size_t)read, input + 1, 0, written);
    networkStream.lastDataMs = millis();
  }
  if (networkStream.parser.state() == HTTP_FAILED) { snprintf(failureText, failureCapacity, "Not an HTTP answer"); return -1; }
  int status = networkStream.parser.statusCode();
  if (networkStream.parser.isRedirect()) {
    resolveStreamRedirect(networkStream.currentUrl, networkStream.parser.takeLocation());
    logf(LEVEL_INFO, "ENGINE", "HTTP %d -> %s", status, WebsiteName(networkStream.currentUrl).text);
    return 0;
  }
  if (status != 200 && status != 206) { snprintf(failureText, failureCapacity, status == 404 || status == 410 ? "Station is gone (%d)" : "Station is off the air (%d)", status); return -1; }
  const char* type = networkStream.parser.contentType();
  if (strstr(type, "aac") || strstr(type, "mp4") || strstr(type, "m4a")) {
    audioRefusedAac = true;
    snprintf(failureText, failureCapacity, "AAC station - DeckOS plays MP3 only");
    return -1;
  }
  if (strstr(type, "text/html")) {   // a hotel's sign-in page, or a station that moved
    snprintf(failureText, failureCapacity, "Got a web page, not sound. Wi-Fi sign-in?");
    return -1;
  }
  networkStream.isLiveStream = networkStream.parser.contentLength() < 0;
  networkStream.lastRangeHonored = status == 206;
  if (!networkStream.rangeStart) networkStream.totalBytes = networkStream.parser.contentLength();
  logf(LEVEL_INFO, "ENGINE", "%s %d %s, %s%s, connect %lu ms, %luK free", https ? "https" : "http", status, type[0] ? type : "(no type)",
       networkStream.isLiveStream ? "live" : "file", networkStream.parser.isChunked() ? ", chunked" : "", (unsigned long)networkStream.connectMs,
       (unsigned long)(ESP.getFreeHeap() / 1024));
  return 1;
}

// Connects to url, following redirects. False (with audioLastInfo set) if it can't get to audio.
bool openNetworkStream() {
  if (!plainHttpUrl) { snprintf(audioLastInfo, sizeof(audioLastInfo), "Engine not ready"); return false; }
  networkStream.currentUrl = plainHttpUrl;
  networkStream.redirectsFollowed = 0;
  networkStream.bytesReceived = 0;
  networkStream.reconnectedOnce = false;
  networkStream.rangeStart = 0;
  networkStream.totalBytes = -1;
  networkStream.resumeRetries = 0;
  char failure[96] = "";
  for (int hop = 0; hop <= STREAM_MAX_REDIRECTS; ++hop) {
    int result = openOneStreamHop(failure, sizeof(failure));
    if (result == 1) return true;
    if (result < 0) break;
    networkStream.redirectsFollowed++;
    if (hop == STREAM_MAX_REDIRECTS) snprintf(failure, sizeof(failure), "Too many redirects");
  }
  closeNetworkStream();
  std::string().swap(networkStream.currentUrl);
  if (streamOpenCancelled()) return false;
  snprintf(audioLastInfo, sizeof(audioLastInfo), "%s", failure);
  logf(LEVEL_ERROR, "ENGINE", "stream didn't open: %s", failure);
  return false;
}

// Moves what's arrived into the ring (never more than the ring has room for). Returns bytes added, or -1 when the stream
// is over / dead (a live stream gets one reconnect first).
int feedRingFromNetwork(ByteRing& ring) {
  if (streamOpenCancelled()) return 0;
  if (!networkStream.activeClient) return -1;
  // rewound (radio B): the stream only goes to the rewind file, the decoder plays from that file (radio_rewind.h)
  bool timeshifted = radioRewind.shifted;
  size_t room = timeshifted ? 512 : ring.freeSpace();
  if (room < 256) return 0;
  uint8_t input[512], audio[512];
  size_t wanted = room < sizeof(input) ? room : sizeof(input);
  int available = networkStream.activeClient->available();
  if (available <= 0) {
    bool closed = !networkStream.activeClient->connected() || networkStream.parser.state() == HTTP_DONE;
    // an episode is resumed with a Range request, so a fresh connection after 4 s of nothing beats waiting out TCP's backoff
    bool silent = millis() - networkStream.lastDataMs > (networkStream.isLiveStream ? STREAM_SILENCE_TIMEOUT_MS : 4000);
    if (!closed && !silent) return 0;
    // An episode (a file with a known length) that stalls or is cut off before its end carries on from the byte it got to,
    // with a Range request (e.g. "stream ended (silent)" 10 s in, a 6 KB buffer at 160 kbps can't ride out a hiccup).
    if (!networkStream.isLiveStream && networkStream.totalBytes > 0 && networkStream.resumeRetries < 6) {
      uint64_t position = (uint64_t)networkStream.rangeStart + networkStream.connectionBytes;
      if (position + 4096 < (uint64_t)networkStream.totalBytes) {
        for (int attempt = 0; attempt < 3 && !streamOpenCancelled(); ++attempt) {
          networkStream.resumeRetries++;
          networkStream.rangeStart = (uint32_t)position;
          logf(LEVEL_WARN, "ENGINE", "episode %s at byte %lu of %lld: reconnecting from there (try %d)", closed ? "closed" : "stalled",
               (unsigned long)position, (long long)networkStream.totalBytes, networkStream.resumeRetries);
          char failure[96] = "";
          int result = 0;
          for (int hop = 0; hop < 4 && result == 0; ++hop) result = openOneStreamHop(failure, sizeof(failure));
          if (result == 1 && networkStream.lastRangeHonored) return 0;
          if (result == 1) { logf(LEVEL_WARN, "ENGINE", "the server ignored the Range: can't continue the episode"); break; }
          if (networkStream.resumeRetries >= 6) break;
        }
        return -1;
      }
    }
    if (networkStream.isLiveStream && !networkStream.reconnectedOnce) {
      networkStream.reconnectedOnce = true;
      logf(LEVEL_WARN, "ENGINE", "stream %s, reconnecting once", closed ? "closed" : "went silent");
      char failure[96];
      if (openOneStreamHop(failure, sizeof(failure)) == 1) return 0;
    }
    if (networkStream.parser.state() != HTTP_DONE) logf(LEVEL_WARN, "ENGINE", "stream ended (%s)", closed ? "closed" : "silent");
    return -1;
  }
  if ((size_t)available < wanted) wanted = (size_t)available;
  int read = networkStream.activeClient->read(input, wanted);
  if (read <= 0) return 0;
  networkStream.lastDataMs = millis();
  networkStream.bytesReceived += (uint64_t)read;
  size_t audioWritten = 0;
  networkStream.parser.feed(input, (size_t)read, audio, sizeof(audio), audioWritten);   // output <= input <= room
  networkStream.connectionBytes += audioWritten;
  if (audioWritten) {
    if (!timeshifted) ring.write(audio, audioWritten);
    rewindAppend(audio, audioWritten);
    if (streamBytesListener.load()) {               // the radio recorder (radio_recording.h)
      streamBytesCallbacks.fetch_add(1);
      StreamBytesListener listener = streamBytesListener.load();
      if (listener) listener(audio, audioWritten);
      streamBytesCallbacks.fetch_sub(1);
    }
  }
  if (networkStream.parser.takeTitleChanged()) {
    portENTER_CRITICAL(&audioStreamTitleLock);       // the radio screen reads it under the same lock
    snprintf(audioStreamTitle, sizeof(audioStreamTitle), "%s", networkStream.parser.streamTitle());
    portEXIT_CRITICAL(&audioStreamTitleLock);
    logf(LEVEL_INFO, "ENGINE", "title: %.80s", networkStream.parser.streamTitle());
  }
  if (networkStream.parser.state() == HTTP_FAILED) { logf(LEVEL_ERROR, "ENGINE", "stream data broke (bad chunk)"); return -1; }
  return (int)audioWritten;
}
