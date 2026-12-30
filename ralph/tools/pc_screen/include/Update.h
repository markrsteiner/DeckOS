#pragma once
#include <WiFi.h>
enum { U_FLASH = 0, UPDATE_SIZE_UNKNOWN = -1 };
struct PcUpdate { bool begin(size_t, int = 0) { return true; } size_t write(uint8_t*, size_t n) { return n; } bool end(bool = false) { return true; } void abort() {} const char* errorString() { return "pretend"; } bool hasError() { return false; } }; inline PcUpdate Update;
enum ota_error_t { OTA_AUTH_ERROR, OTA_BEGIN_ERROR, OTA_CONNECT_ERROR, OTA_RECEIVE_ERROR, OTA_END_ERROR };
struct PcOta { void setHostname(const char*) {} void setPassword(const char*) {} void setMdnsEnabled(bool) {} void begin() {} void end() {} void handle() {} template <class T> PcOta& onStart(T) { return *this; } template <class T> PcOta& onEnd(T) { return *this; } template <class T> PcOta& onError(T) { return *this; } template <class T> PcOta& onProgress(T) { return *this; } int getCommand() { return 0; } }; inline PcOta ArduinoOTA;
struct PcMdns { bool begin(const char*) { return true; } void end() {} void addService(const char*, const char*, int) {} }; inline PcMdns MDNS;
