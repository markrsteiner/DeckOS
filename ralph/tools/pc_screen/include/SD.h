// The pretend SD card: files live in memory, nothing on the PC's disk is touched.
#pragma once
#include <Arduino.h>
#include <map>
#include <memory>
#define FILE_READ "r"
#define FILE_WRITE "w"
#define FILE_APPEND "a"
enum sdcard_type_t { CARD_NONE, CARD_MMC, CARD_SD, CARD_SDHC }; enum SeekMode { SeekSet, SeekCur, SeekEnd };
struct PcCard { bool inserted = true; std::map<std::string, std::shared_ptr<std::string>> files; std::map<std::string, bool> folders;
  size_t limit = SIZE_MAX;   // how many bytes of files fit
  size_t used() const { size_t all = 0; for (const auto& f : files) all += f.second->size(); return all; } size_t room() const { return limit == SIZE_MAX ? limit : limit - min(limit, used()); }
}; inline PcCard pcCard;
class File : public Stream {
  std::shared_ptr<std::string> data; std::string where; size_t at = 0; bool folder = false, open_ = false; std::vector<std::string> children; size_t child = 0, lost = 0;
public:
  using Print::write;
  File() {} File(std::shared_ptr<std::string> d, std::string p, bool end) : data(d), where(p), at(end ? d->size() : 0), open_(true) {} File(std::string p, std::vector<std::string> c) : where(p), folder(true), open_(true), children(c) {}
  operator bool() const { return open_; } bool isDirectory() const { return folder; } size_t size() const { return data ? data->size() : 0; } size_t position() const { return at; } time_t getLastWrite() { return pcTime(nullptr); }
  const char* path() const { return where.c_str(); } const char* name() const { size_t s = where.rfind('/'); return where.c_str() + (s == where.npos ? 0 : s + 1); }
  int available() override { return data ? (int)(data->size() - at) : 0; } int read() override { return pcCard.inserted && data && at < data->size() ? (uint8_t)(*data)[at++] : -1; } int peek() override { return data && at < data->size() ? (uint8_t)(*data)[at] : -1; }
  size_t read(uint8_t* out, size_t n) { n = min(n, data && pcCard.inserted ? data->size() - at : 0); if (n) memcpy(out, data->data() + at, n); at += n; return n; }
  // Like the real one: up to 4 KB waits in memory, so a full or missing card says "written" at first, and close() never tells.
  size_t write(const uint8_t* in, size_t n) override {
    if (!data) return 0; size_t grows = at + n > data->size() ? at + n - data->size() : 0, fits = !pcCard.inserted || lost ? 0 : n - (grows - min(grows, pcCard.room()));
    if (fits) { if (data->size() < at + fits) data->resize(at + fits); memcpy(&(*data)[at], in, fits); at += fits; }
    lost += n - fits; return lost <= 4096 ? n : fits;
  }
  bool seek(uint32_t to, SeekMode m = SeekSet) { if (lost) return false; size_t t = m == SeekSet ? to : m == SeekCur ? at + to : size() - to; if (t > size()) return false; at = t; return true; }
  void close() { *this = File(); } File openNextFile(const char* = FILE_READ);
};
struct PcSd {
  bool begin(int = 0) { return pcCard.inserted; } template <class A, class... B> bool begin(int, A&&, B&&...) { return pcCard.inserted; } void end() {} int cardType() { return pcCard.inserted ? CARD_SDHC : CARD_NONE; }
  const char* mountpoint() { return "/sd"; } uint64_t cardSize() { return 32ull << 30; } uint64_t totalBytes() { return 32ull << 30; } uint64_t usedBytes() { return 3ull << 30; }
  bool isFolder(const std::string& p) { if (p == "/") return true; if (pcCard.folders.count(p)) return true; for (auto& f : pcCard.files) if (f.first.rfind(p + "/", 0) == 0) return true; return false; }
  bool exists(const String& p) { return pcCard.inserted && (pcCard.files.count(p.c_str()) || isFolder(p.c_str())); }
  bool mkdir(const String& p) { if (!pcCard.inserted) return false; pcCard.folders[p.c_str()] = true; return true; } bool rmdir(const String& p) { return pcCard.folders.erase(p.c_str()) > 0; }
  bool remove(const String& p) { return pcCard.inserted && pcCard.files.erase(p.c_str()) > 0; }
  bool rename(const String& a, const String& b) {
    const std::string from = a.c_str(), to = b.c_str();
    if (pcCard.inserted && !pcCard.files.count(from) && isFolder(from.c_str()) && !exists(b)) {   // a folder, with everything in it
      auto files = pcCard.files; pcCard.files.clear(); for (auto& f : files) pcCard.files[f.first.rfind(from + "/", 0) == 0 ? to + f.first.substr(from.size()) : f.first] = f.second;
      auto folders = pcCard.folders; pcCard.folders.clear(); for (auto& f : folders) pcCard.folders[f.first == from || f.first.rfind(from + "/", 0) == 0 ? to + f.first.substr(from.size()) : f.first] = f.second;
      return true;
    }
    auto f = pcCard.files.find(a.c_str()); if (!pcCard.inserted || f == pcCard.files.end() || pcCard.files.count(b.c_str())) return false; pcCard.files[b.c_str()] = f->second; pcCard.files.erase(a.c_str()); return true; }
  static inline uint32_t opened = 0;   // how often a file was opened
  File open(const String& path, const char* mode = FILE_READ, bool = false) {
    ++opened;
    std::string p = path.c_str(); if (!pcCard.inserted) return File(); auto f = pcCard.files.find(p);
    if (mode[0] == 'r') { if (f != pcCard.files.end()) return File(f->second, p, false); if (!isFolder(p)) return File();
      std::map<std::string, bool> kids; std::string base = p == "/" ? p : p + "/"; auto add = [&](const std::string& q) { if (q.rfind(base, 0) == 0 && q.size() > base.size()) kids[q.substr(0, q.find('/', base.size()))] = true; };
      for (auto& e : pcCard.files) add(e.first); for (auto& e : pcCard.folders) add(e.first); std::vector<std::string> list; for (auto& k : kids) list.push_back(k.first); return File(p, list); }
    if (f == pcCard.files.end() || mode[0] == 'w') pcCard.files[p] = std::make_shared<std::string>(); return File(pcCard.files[p], p, mode[0] == 'a');
  }
}; inline PcSd SD;
inline File File::openNextFile(const char*) { return child < children.size() ? SD.open(String(children[child++])) : File(); }
