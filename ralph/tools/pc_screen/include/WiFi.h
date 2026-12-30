// The pretend internet: pc::web answers each request with made-up text. Nothing ever leaves this PC.
#pragma once
#include <Arduino.h>
#include <SD.h>
#include <map>
enum wl_status_t { WL_IDLE_STATUS = 0, WL_NO_SSID_AVAIL = 1, WL_CONNECTED = 3, WL_CONNECT_FAILED = 4, WL_DISCONNECTED = 6 };
enum wifi_mode_t { WIFI_OFF, WIFI_STA, WIFI_AP }; enum wifi_auth_mode_t { WIFI_AUTH_OPEN, WIFI_AUTH_WPA2_PSK = 3 }; enum wifi_ps_type_t { WIFI_PS_NONE, WIFI_PS_MIN_MODEM }; enum wifi_interface_t { WIFI_IF_STA }; enum wifi_bandwidth_t { WIFI_BW_HT20 = 1, WIFI_BW_HT40 };
enum { WIFI_SCAN_RUNNING = -1, WIFI_SCAN_FAILED = -2, WIFI_ALL_CHANNEL_SCAN = 1, WIFI_CONNECT_AP_BY_SIGNAL = 0 }; enum wifi_err_reason_t { WIFI_REASON_AUTH_FAIL = 202, WIFI_REASON_NO_AP_FOUND = 201, WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT = 15, WIFI_REASON_HANDSHAKE_TIMEOUT = 204, WIFI_REASON_AUTH_EXPIRE = 2 };
enum arduino_event_id_t { ARDUINO_EVENT_WIFI_STA_CONNECTED, ARDUINO_EVENT_WIFI_STA_DISCONNECTED, ARDUINO_EVENT_WIFI_STA_GOT_IP, ARDUINO_EVENT_WIFI_STA_LOST_IP, ARDUINO_EVENT_WIFI_STA_STOP, ARDUINO_EVENT_WIFI_STA_START }; typedef arduino_event_id_t WiFiEvent_t;
struct arduino_event_info_t { struct { uint8_t reason; int8_t rssi; } wifi_sta_disconnected; struct { uint8_t channel; } wifi_sta_connected; }; typedef arduino_event_info_t WiFiEventInfo_t;
struct wifi_config_t { struct { uint8_t bssid[6]; bool bssid_set; uint8_t channel; struct { int rssi; } threshold; unsigned rm_enabled : 1, btm_enabled : 1; } sta; }; struct wifi_init_config_t { int static_rx_buf_num, dynamic_rx_buf_num, dynamic_tx_buf_num, tx_buf_type, static_tx_buf_num, cache_tx_buf_num, rx_ba_win, ampdu_rx_enable, ampdu_tx_enable, nvs_enable, mgmt_sbuf_num; };
#define WIFI_INIT_CONFIG_DEFAULT() wifi_init_config_t{}
inline esp_err_t esp_wifi_init(const wifi_init_config_t*) { return ESP_OK; } inline esp_err_t esp_wifi_connect() { return ESP_OK; } inline esp_err_t esp_wifi_get_config(wifi_interface_t, wifi_config_t* c) { *c = {}; return ESP_OK; } inline esp_err_t esp_wifi_set_config(wifi_interface_t, wifi_config_t*) { return ESP_OK; } inline esp_err_t esp_wifi_get_ps(wifi_ps_type_t* p) { *p = WIFI_PS_NONE; return ESP_OK; } inline esp_err_t esp_wifi_set_ps(wifi_ps_type_t) { return ESP_OK; } inline esp_err_t esp_wifi_get_bandwidth(wifi_interface_t, wifi_bandwidth_t* b) { *b = WIFI_BW_HT20; return ESP_OK; } inline esp_err_t esp_wifi_set_bandwidth(wifi_interface_t, wifi_bandwidth_t) { return ESP_OK; }
struct esp_sntp_config_t { bool wait_for_sync, start, server_from_dhcp, renew_servers_after_new_IP; void (*sync_cb)(timeval*); int num_of_servers; }; 
#define ESP_SNTP_SERVER_LIST(...) 3
#define ESP_NETIF_SNTP_DEFAULT_CONFIG_MULTIPLE(n, list) esp_sntp_config_t{}
inline esp_err_t esp_netif_sntp_init(const esp_sntp_config_t*) { return ESP_OK; } inline esp_err_t esp_netif_sntp_start() { return ESP_OK; } inline void esp_netif_sntp_deinit() {}
class IPAddress { uint32_t v = 0; public: IPAddress() {} IPAddress(uint32_t a) : v(a) {} IPAddress(int a, int b, int c, int d) : v(a | b << 8 | c << 16 | (uint32_t)d << 24) {} operator uint32_t() const { return v; } bool fromString(const char* s) { unsigned a, b, c, d; char more; if (sscanf(s, "%u.%u.%u.%u%c", &a, &b, &c, &d, &more) != 4 || a > 255 || b > 255 || c > 255 || d > 255) return false; v = a | b << 8 | c << 16 | d << 24; return true; } bool operator==(const IPAddress& o) const { return v == o.v; } bool operator!=(const IPAddress& o) const { return v != o.v; } uint8_t operator[](int i) const { return (uint8_t)(v >> (i * 8)); } String toString() const { char b[20]; snprintf(b, sizeof(b), "%d.%d.%d.%d", (*this)[0], (*this)[1], (*this)[2], (*this)[3]); return b; } };
struct PcNetwork { String name; int signal; bool locked; };
struct PcWifi {
  wl_status_t now = WL_CONNECTED; int strength = -52; wifi_mode_t mode_ = WIFI_STA; std::vector<PcNetwork> nearby = { { "Pretend Wi-Fi", -48, true }, { "Cafe Guest", -70, false } }; uint8_t id[6] = { 2, 0, 0, 0, 0, 1 };
  wl_status_t status() { return now; } int RSSI() { return strength; } int RSSI(int i) { return nearby[i].signal; } String SSID() { return now == WL_CONNECTED ? "Pretend Wi-Fi" : ""; } String SSID(int i) { return nearby[i].name; } int encryptionType(int i) { return nearby[i].locked ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN; } int channel(int = 0) { return 6; } uint8_t* BSSID(int = 0) { return id; } String BSSIDstr() { return "02:00:00:00:00:01"; }
  int scanNetworks(bool later = false, bool = false, bool = false, int = 0) { return later ? WIFI_SCAN_RUNNING : (int)nearby.size(); } int scanComplete() { return (int)nearby.size(); } void scanDelete() {}
  bool mode(wifi_mode_t m) { mode_ = m; return true; } wifi_mode_t getMode() { return mode_; } bool disconnect(bool = false, bool = false) { return true; } template <class... A> int begin(A...) { return now; } template <class T> void onEvent(T) {} void setAutoReconnect(bool) {} void setScanMethod(int) {} void setSortMethod(int) {} void setSleep(int) {} int getTxPower() { return 78; } template <class T> bool setTxPower(T) { return true; }
  IPAddress localIP() { return IPAddress(192, 0, 2, 44); } IPAddress gatewayIP() { return IPAddress(192, 0, 2, 1); } IPAddress dnsIP(int = 0) { return IPAddress(192, 0, 2, 1); } bool setDNS(IPAddress, IPAddress = IPAddress()) { return true; } int hostByName(const char*, IPAddress& a) { a = IPAddress(192, 0, 2, 9); return now == WL_CONNECTED; } const char* disconnectReasonName(wifi_err_reason_t) { return "PRETEND"; }
  struct { template <class... A> bool connect(A...) { return true; } } STA;
}; inline PcWifi WiFi; inline PcWifi& Network = WiFi;
enum wifi_power_t { WIFI_POWER_19_5dBm = 78, WIFI_POWER_15dBm = 60, WIFI_POWER_8_5dBm = 34, WIFI_POWER_11dBm = 44, WIFI_POWER_13dBm = 52, WIFI_POWER_17dBm = 68 };

namespace pc { struct Reply { int status = 0; std::string body; std::map<std::string, std::string> headers; uint32_t afterMs = 300; }; inline std::function<Reply(const std::string& url)> web; inline std::vector<std::string> asked; }
// A station or a long file: the head, then "sound" over and over, no faster than it would really arrive. length 0: it never ends.
namespace pc { struct Stream { std::string head; const std::string* sound = nullptr; uint64_t length = 0, from = 0; uint32_t bytesPerSecond = 17000; }; inline std::function<Stream(const std::string& url, uint64_t from)> listen; inline uint64_t stallUntilUs = 0; /* nothing arrives until then */ inline uint32_t connectMs = 0; /* how long connecting takes */ }
struct Client : Stream {
  static inline Client* lastConnected = nullptr; std::string said; pc::Stream playing; uint64_t given = 0, startedUs = 0;
  int reach() { stop(); if (pc::connectMs) delay(pc::connectMs); if (!pc::listen || !canReach()) return 0; on = true; lastConnected = this; return 1; } static bool canReach();
  void hear(const char* text, size_t n) {   // the request; once it's complete, the answer starts
    said.append(text, n); if (said.find("\r\n\r\n") == said.npos) return;
    auto after = [&](const char* what) { size_t p = said.find(what); if (p == said.npos) return std::string(); p += strlen(what); return said.substr(p, said.find_first_of(" \r", p) - p); };
    std::string url = after("Host: ") + after("GET "), range = after("bytes="); pc::asked.push_back(url); said.clear();
    playing = pc::listen(url, range.empty() ? 0 : strtoull(range.c_str(), nullptr, 10)); in = playing.head; at = 0; given = 0; startedUs = pc::nowUs; on = playing.sound != nullptr;
  }
  uint64_t waiting() { if (!playing.sound || !on || pc::nowUs < pc::stallUntilUs) return 0; uint64_t sent = 48000 + (pc::nowUs - startedUs) * playing.bytesPerSecond / 1000000; if (playing.length) sent = std::min(sent, playing.length - playing.from); return sent > given ? std::min<uint64_t>(sent - given, 5000) : 0; }
  std::string in; size_t at = 0; bool on = false; uint32_t _timeout = 5000;
  virtual int connect(const char*, uint16_t) { return on = false; } virtual int connect(const char* h, uint16_t p, int32_t) { return connect(h, p); } virtual int connect(IPAddress, uint16_t) { return reach(); } virtual int connect(IPAddress, uint16_t, int32_t) { return reach(); }
  using Print::write; size_t write(const uint8_t* b, size_t n) override { hear((const char*)b, n); return n; } int available() override { return (int)(in.size() - at + waiting()); } int read() override { uint8_t b; return read(&b, 1) == 1 ? b : -1; } int peek() override { return at < in.size() ? (uint8_t)in[at] : -1; } virtual int read(uint8_t* b, size_t n) {
    if (at >= in.size() && playing.sound) { n = (size_t)std::min<uint64_t>(n, waiting()); for (size_t i = 0; i < n; ++i) b[i] = (*playing.sound)[(playing.from + given++) % playing.sound->size()]; if (playing.length && playing.from + given >= playing.length) on = false; return n ? (int)n : -1; }
    n = min(n, in.size() - at); if (n) memcpy(b, in.data() + at, n); at += n; return n ? (int)n : -1; }
  virtual void stop() { on = false; in.clear(); at = 0; said.clear(); playing = {}; given = 0; } virtual bool connected() { return on || at < in.size(); } operator bool() { return connected(); } int fd() { return on ? 1 : -1; } void setNoDelay(bool) {} IPAddress remoteIP() { return IPAddress(192, 0, 2, 7); }
};
inline bool Client::canReach() { return WiFi.status() == WL_CONNECTED; }
typedef Client NetworkClient; typedef Client WiFiClient;
struct mbedtls_x509_crt { struct { int year, mon, day, hour, min, sec; } valid_to; }; enum { MBEDTLS_ERR_X509_CERT_VERIFY_FAILED = -0x2700, MBEDTLS_ERR_X509_FATAL_ERROR = -0x3000 };
#define MBEDTLS_PRIVATE(member) private_##member
struct mbedtls_ssl_session { mbedtls_x509_crt* private_peer_cert = nullptr; };
inline void mbedtls_x509_crt_free(mbedtls_x509_crt*) {} inline void mbedtls_free(void* p) { free(p); }
struct NetworkClientSecure : Client {   // like the library, it holds on to the website's certificate until the connection closes
  using Client::connect; using Client::write;
  struct { int last_error = 0; mbedtls_ssl_session session; struct { mbedtls_ssl_session* private_session = nullptr; } ssl_ctx; } inner, *sslclient = &inner;
  NetworkClientSecure() {} NetworkClientSecure(const NetworkClientSecure&) = delete; ~NetworkClientSecure() { drop(); }
  void drop() { free(inner.session.private_peer_cert); inner.session.private_peer_cert = nullptr; inner.ssl_ctx.private_session = nullptr; }
  void setCACertBundle(const uint8_t*, size_t) {} void setInsecure() {} void setHandshakeTimeout(uint32_t) {}
  int connect(IPAddress, uint16_t, const char*, const char*, const char*, const char*) {
    drop(); if (!reach()) return 0;
    auto* certificate = (mbedtls_x509_crt*)malloc(sizeof(mbedtls_x509_crt)); *certificate = { { 2030, 1, 1, 0, 0, 0 } };
    inner.session.private_peer_cert = certificate; inner.ssl_ctx.private_session = &inner.session; return 1;
  }
  const mbedtls_x509_crt* getPeerCertificate() { return inner.session.private_peer_cert; }
  void stop() override { drop(); Client::stop(); }
  size_t write(const uint8_t* b, size_t n) override { if (inner.session.private_peer_cert) { fprintf(stderr, "https: the certificate is still in memory after the check\n"); fflush(stderr); abort(); } return Client::write(b, n); }
};
#define _binary_x509_crt_bundle_start
typedef struct { uint32_t addr; } ip_addr_t; typedef int err_t; enum { ERR_OK = 0, ERR_INPROGRESS = -5, LWIP_DNS_ADDRTYPE_IPV4 = 0, MSG_DONTWAIT = 8 };
#define LOCK_TCPIP_CORE() ((void)0)
#define UNLOCK_TCPIP_CORE() ((void)0)
#define ip_2_ip4(x) (x)
#define ip4_addr_get_u32(x) ((x)->addr)
#define ip_addr_get_ip4_u32(x) ((x)->addr)
#define IP_IS_V4(x) true
inline err_t dns_gethostbyname_addrtype(const char*, ip_addr_t* a, void (*)(const char*, const ip_addr_t*, void*), void*, uint8_t) { a->addr = IPAddress(192, 0, 2, 9); return Client::canReach() && pc::listen ? ERR_OK : -1; } inline int lwip_send(int, const void* b, size_t n, int) { if (!Client::lastConnected) return -1; Client::lastConnected->hear((const char*)b, n); return (int)n; }
