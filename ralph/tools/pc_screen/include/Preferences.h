// The chip's saved settings, kept in memory. pc::saved can be filled or cleared by a script.
#pragma once
#include <Arduino.h>
#include <map>
namespace pc { inline std::map<std::string, std::string> saved; inline size_t otherSettings = 200;   // 630 places of 32 bytes, like the real 20 KB; Wi-Fi and Bluetooth hold some too
  inline size_t settingsFree() { size_t used = otherSettings; for (const auto& s : saved) used += s.second.size() <= 8 ? 1 : 1 + (s.second.size() + 31) / 32; return used > 630 ? 0 : 630 - used; } }
class Preferences {
  std::string space; bool open_ = false;
  std::string key(const char* k) { return space + "/" + k; }
  bool full(const char* k) { return !pc::saved.count(key(k)) && pc::settingsFree() <= 126; }   // one page of 126 always stays spare
  template <class T> size_t put(const char* k, T v) { if (full(k)) return 0; pc::saved[key(k)] = std::string((const char*)&v, sizeof(v)); return sizeof(v); }
  template <class T> T get(const char* k, T d) { auto f = pc::saved.find(key(k)); if (f == pc::saved.end() || f->second.size() != sizeof(T)) return d; T v; memcpy(&v, f->second.data(), sizeof(T)); return v; }
public:
  static inline uint32_t begun = 0;   // how often the settings were opened
  bool begin(const char* s, bool = false) { ++begun; space = s; return open_ = true; } void end() { open_ = false; } bool isKey(const char* k) { return pc::saved.count(key(k)) > 0; } bool remove(const char* k) { return pc::saved.erase(key(k)) > 0; }
  bool clear() { for (auto i = pc::saved.begin(); i != pc::saved.end();) if (i->first.rfind(space + "/", 0) == 0) i = pc::saved.erase(i); else ++i; return true; }
#define PC_PREF(name, type) size_t put##name(const char* k, type v) { return put<type>(k, v); } type get##name(const char* k, type d = 0) { return get<type>(k, d); }
  PC_PREF(UChar, uint8_t) PC_PREF(Bool, bool) PC_PREF(Int, int32_t) PC_PREF(UInt, uint32_t) PC_PREF(ULong, uint32_t) PC_PREF(ULong64, uint64_t) PC_PREF(UShort, uint16_t) PC_PREF(Float, float) PC_PREF(Double, double)
  size_t freeEntries() { return pc::settingsFree(); }
  size_t putString(const char* k, const String& v) { if (full(k)) return 0; pc::saved[key(k)] = v.c_str(); return v.length(); } String getString(const char* k, const String& d = String()) { auto f = pc::saved.find(key(k)); return f == pc::saved.end() ? d : String(f->second); }
  size_t putBytes(const char* k, const void* v, size_t n) { if (full(k)) return 0; pc::saved[key(k)] = std::string((const char*)v, n); return n; } size_t getBytesLength(const char* k) { auto f = pc::saved.find(key(k)); return f == pc::saved.end() ? 0 : f->second.size(); }
  size_t getBytes(const char* k, void* out, size_t n) { auto f = pc::saved.find(key(k)); if (f == pc::saved.end() || f->second.size() > n) return 0; memcpy(out, f->second.data(), f->second.size()); return f->second.size(); }
};
// Walking through what's saved, as the chip's own library does it.
#define NVS_DEFAULT_PART_NAME "nvs"
enum nvs_type_t { NVS_TYPE_U32 = 4 }; struct nvs_entry_info_t { char namespace_name[16], key[16]; nvs_type_t type; };
struct PcSavedList { std::vector<std::string> keys; size_t at = 0; }; typedef PcSavedList* nvs_iterator_t;
inline void nvs_release_iterator(nvs_iterator_t list) { delete list; }
inline esp_err_t nvs_entry_find(const char*, const char* space, nvs_type_t, nvs_iterator_t* out) {
  *out = new PcSavedList(); const std::string start = std::string(space) + "/"; for (const auto& s : pc::saved) if (s.first.rfind(start, 0) == 0 && s.second.size() == 4) (*out)->keys.push_back(s.first.substr(start.size()));
  if (!(*out)->keys.empty()) return ESP_OK; delete *out; *out = nullptr; return ESP_FAIL;
}
inline esp_err_t nvs_entry_next(nvs_iterator_t* list) { if (++(*list)->at < (*list)->keys.size()) return ESP_OK; delete *list; *list = nullptr; return ESP_FAIL; }
inline esp_err_t nvs_entry_info(nvs_iterator_t list, nvs_entry_info_t* info) { snprintf(info->key, sizeof(info->key), "%s", list->keys[list->at].c_str()); return ESP_OK; }
