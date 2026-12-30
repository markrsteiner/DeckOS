// A pretend Cardputer for the PC: just enough of the Arduino world to run DeckOS's real screens and look at them.
// Time only moves when the program waits, so every picture comes out the same each run.
#pragma once
#include <algorithm>
#include <ctype.h>
#include <functional>
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <time.h>
#include <vector>
using std::max; using std::min;
#define PROGMEM
#define IRAM_ATTR
#define RTC_NOINIT_ATTR
#define RTC_DATA_ATTR
#define F(x) x
#define constrain(v, lo, hi) ((v) < (lo) ? (lo) : (v) > (hi) ? (hi) : (v))
#ifndef PI
#define PI 3.1415926535897932384626433832795
#endif
typedef uint8_t byte;
// on the chip these two are the same type, on the PC they are not
inline uint32_t min(unsigned long a, uint32_t b) { return a < b ? (uint32_t)a : b; } inline uint32_t min(uint32_t a, unsigned long b) { return min(b, a); } inline uint32_t max(unsigned long a, uint32_t b) { return a > b ? (uint32_t)a : b; } inline uint32_t max(uint32_t a, unsigned long b) { return max(b, a); }

namespace pc {
  inline uint64_t nowUs = 60000000ull;                     // time since start
  inline time_t bootEpoch = 1798743180 - 60;               // a made-up evening in a made-up place, five hours behind UTC
  inline int zoneSeconds = -5 * 3600;
  void waitUntil(uint64_t us);                             // pc_tasks.cpp: lets the background tasks have their turn
  struct Stop {};                                          // thrown when a script has no steps left: leaves any app's endless loop
}
inline uint32_t millis() { return (uint32_t)(pc::nowUs / 1000); }
inline uint32_t micros() { return (uint32_t)pc::nowUs; }
inline void delay(uint32_t ms) { pc::waitUntil(pc::nowUs + ms * 1000ull); }
inline void delayMicroseconds(uint32_t us) { pc::nowUs += us; }
inline void yield() {}
inline time_t pcTime(time_t* out) { time_t t = pc::bootEpoch + (time_t)(pc::nowUs / 1000000); if (out) *out = t; return t; }
inline struct tm* gmtime_r(const time_t* t, struct tm* out) { return gmtime_s(out, t) ? nullptr : out; }
inline struct tm* localtime_r(const time_t* t, struct tm* out) { time_t there = *t + pc::zoneSeconds; return gmtime_r(&there, out); }
inline time_t pcMktime(struct tm* t) { time_t there = _mkgmtime(t); return there < 0 ? there : there - pc::zoneSeconds; }
#define time(x) pcTime(x)
#define mktime(x) pcMktime(x)
struct timeval { time_t tv_sec; long tv_usec; };
inline int gettimeofday(timeval* out, void*) { out->tv_sec = pcTime(nullptr); out->tv_usec = (long)(pc::nowUs % 1000000); return 0; }
inline int settimeofday(const timeval* in, void*) { pc::bootEpoch = in->tv_sec - (time_t)(pc::nowUs / 1000000); return 0; }
inline int setenv(const char*, const char*, int) { return 0; } inline void tzset() {}
inline int strcasecmp(const char* a, const char* b) { return _stricmp(a, b); } inline int strncasecmp(const char* a, const char* b, size_t n) { return _strnicmp(a, b, n); }
inline char* strdup(const char* s) { return _strdup(s); }
inline char* strcasestr(const char* s, const char* f) { size_t n = strlen(f); for (; *s; ++s) if (!_strnicmp(s, f, n)) return (char*)s; return n ? nullptr : (char*)s; }
typedef long long ssize_t;

class String {
  std::string s;
  static std::string number(long long n, int base) { if (base == 10) return std::to_string(n); char b[40]; snprintf(b, sizeof(b), base == 16 ? "%llx" : "%lld", n); return b; }
public:
  String() {} String(const char* c) : s(c ? c : "") {} String(const std::string& c) : s(c) {} String(const char* c, size_t n) : s(c, n) {}
  explicit String(char c) : s(1, c) {}
  explicit String(int n, int base = 10) : s(number(n, base)) {} explicit String(unsigned n, int base = 10) : s(number(n, base)) {}
  explicit String(long n, int base = 10) : s(number(n, base)) {} explicit String(unsigned long n, int base = 10) : s(number(n, base)) {}
  explicit String(long long n, int base = 10) : s(number(n, base)) {} explicit String(unsigned long long n, int base = 10) : s(number((long long)n, base)) {}
  explicit String(unsigned char n, int base = 10) : s(number(n, base)) {}
  explicit String(double f, int places) : String(f, (unsigned)places) {} explicit String(float f, int places) : String((double)f, (unsigned)places) {} explicit String(double f, unsigned places = 2) { char b[64]; snprintf(b, sizeof(b), "%.*f", (int)places, f); s = b; }
  explicit String(float f, unsigned places = 2) : String((double)f, places) {}
  const char* c_str() const { return s.c_str(); } char* begin() { return s.data(); } char* end() { return s.data() + s.size(); } const char* begin() const { return s.data(); } const char* end() const { return s.data() + s.size(); }
  unsigned length() const { return (unsigned)s.size(); } bool isEmpty() const { return s.empty(); } bool reserve(size_t n) { s.reserve(n); return true; } void clear() { s.clear(); }
  char operator[](size_t i) const { return i < s.size() ? s[i] : 0; } char& operator[](size_t i) { static char junk; return i < s.size() ? s[i] : (junk = 0, junk); }
  char charAt(size_t i) const { return (*this)[i]; } void setCharAt(size_t i, char c) { if (i < s.size()) s[i] = c; }
  template <typename T> String& operator+=(const T& v) { s += String(v).s; return *this; }
  template <typename T> bool concat(const T& v) { *this += v; return true; } bool concat(const char* c, size_t n) { s.append(c, n); return true; }
  bool operator==(const String& o) const { return s == o.s; } bool operator!=(const String& o) const { return s != o.s; } bool operator<(const String& o) const { return s < o.s; } bool operator>(const String& o) const { return s > o.s; }
  bool operator==(const char* o) const { return s == (o ? o : ""); } bool operator!=(const char* o) const { return !(*this == o); }
  bool equals(const String& o) const { return s == o.s; } bool equalsIgnoreCase(const String& o) const { return _stricmp(s.c_str(), o.s.c_str()) == 0; } int compareTo(const String& o) const { return strcmp(s.c_str(), o.s.c_str()); }
  bool startsWith(const String& p, size_t from = 0) const { return s.compare(min(from, s.size()), p.s.size(), p.s) == 0; } bool endsWith(const String& p) const { return s.size() >= p.s.size() && s.compare(s.size() - p.s.size(), p.s.size(), p.s) == 0; }
  int indexOf(char c, size_t from = 0) const { size_t at = s.find(c, from); return at == s.npos ? -1 : (int)at; } int indexOf(const String& p, size_t from = 0) const { size_t at = s.find(p.s, from); return at == s.npos ? -1 : (int)at; }
  int lastIndexOf(char c) const { size_t at = s.rfind(c); return at == s.npos ? -1 : (int)at; } int lastIndexOf(char c, size_t from) const { size_t at = s.rfind(c, from); return at == s.npos ? -1 : (int)at; } int lastIndexOf(const String& p) const { size_t at = s.rfind(p.s); return at == s.npos ? -1 : (int)at; }
  String substring(size_t a) const { return a >= s.size() ? String() : String(s.substr(a)); } String substring(size_t a, size_t b) const { if (a > b) std::swap(a, b); return a >= s.size() ? String() : String(s.substr(a, b - a)); }
  void remove(size_t i) { if (i < s.size()) s.erase(i); } void remove(size_t i, size_t n) { if (i < s.size()) s.erase(i, n); }
  void trim() { size_t a = 0, b = s.size(); while (a < b && isspace((unsigned char)s[a])) ++a; while (b > a && isspace((unsigned char)s[b - 1])) --b; s = s.substr(a, b - a); }
  void toLowerCase() { for (char& c : s) c = (char)tolower((unsigned char)c); } void toUpperCase() { for (char& c : s) c = (char)toupper((unsigned char)c); }
  void replace(char a, char b) { for (char& c : s) if (c == a) c = b; } void replace(const String& a, const String& b) { if (a.s.empty()) return; for (size_t at = 0; (at = s.find(a.s, at)) != s.npos; at += b.s.size()) s.replace(at, a.s.size(), b.s); }
  long toInt() const { return atol(s.c_str()); } float toFloat() const { return (float)atof(s.c_str()); } double toDouble() const { return atof(s.c_str()); }
  void toCharArray(char* out, size_t n, size_t from = 0) const { if (n) snprintf(out, n, "%s", from < s.size() ? s.c_str() + from : ""); } void getBytes(uint8_t* out, size_t n) const { toCharArray((char*)out, n); }
};
template <typename T> String operator+(const String& a, const T& b) { String r = a; r += b; return r; }
inline String operator+(const char* a, const String& b) { String r(a); r += b; return r; }
inline String operator+(char a, const String& b) { String r(a); r += b; return r; }

struct Print {
  virtual ~Print() {}
  virtual size_t write(const uint8_t*, size_t n) { return n; }
  virtual size_t write(uint8_t c) { return write(&c, 1); }
  template <typename T> size_t print(const T& v) { String t(v); return write((const uint8_t*)t.c_str(), t.length()); }
  template <typename T> size_t println(const T& v) { return print(v) + print("\r\n"); } size_t println() { return print("\r\n"); } size_t print(double v, int places) { return print(String(v, (unsigned)places)); }
  size_t printf(const char* f, ...) { char b[1024]; va_list a; va_start(a, f); int n = vsnprintf(b, sizeof(b), f, a); va_end(a); return write((const uint8_t*)b, min(n, 1023)); }
};
struct Stream : Print {
  virtual int available() { return 0; } virtual int read() { return -1; } virtual int peek() { return -1; } void setTimeout(uint32_t) {}
  virtual void flush() {}
  String readStringUntil(char stop) { String r; int c; while ((c = read()) >= 0 && c != stop) r += (char)c; return r; }
  String readString() { String r; int c; while ((c = read()) >= 0) r += (char)c; return r; }
  size_t readBytes(char* out, size_t n) { size_t i = 0; int c; while (i < n && (c = read()) >= 0) out[i++] = (char)c; return i; } size_t readBytes(uint8_t* out, size_t n) { return readBytes((char*)out, n); }
};
struct PcSerial : Stream { using Print::write; void begin(unsigned long) {} int availableForWrite() { return 4096; } void setTxTimeoutMs(uint32_t) {} operator bool() const { return true; } }; inline PcSerial Serial;
inline size_t strlcpy(char* out, const char* in, size_t n) { if (n) snprintf(out, n, "%s", in); return strlen(in); }
inline size_t strlcat(char* out, const char* in, size_t n) { size_t used = strnlen(out, n); if (used < n) strlcpy(out + used, in, n - used); return used + strlen(in); }
#include "pc_esp.h"
