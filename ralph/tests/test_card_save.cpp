// PC checks for card_save.h: whatever goes wrong while a file is saved, the old text or the new text is there afterwards, whole.
// The pretend card behaves like the real library: writes wait in memory, a full card is only noticed later, close() never says so.
// REQUIRES: card_save.h
#include "test_support.h"
#include <map>
#include <string>
#include <vector>
struct String : std::string {
  using std::string::string; String() {} String(const std::string& s) : std::string(s) {}
  bool endsWith(const char* s) const { std::string t = s; return size() >= t.size() && compare(size() - t.size(), t.size(), t) == 0; }
  int lastIndexOf(char c) const { size_t at = rfind(c); return at == npos ? -1 : (int)at; }
  String substring(int from) const { return String(substr(from)); } String substring(int from, int to) const { return String(substr(from, to - from)); }
};
struct Print { virtual ~Print() {} virtual size_t write(uint8_t) = 0; virtual size_t write(const uint8_t*, size_t) = 0; };
struct PowerCut {};
static std::map<std::string, std::string> card; static size_t room = 1 << 20; static int changesLeft = -1; static bool renamesWork = true, dark = false;
// Every change on the card is a moment the power can go. From then on nothing reaches it anymore (false).
static bool changes() { if (dark) return false; if (changesLeft == 0) { dark = true; throw PowerCut(); } if (changesLeft > 0) --changesLeft; return true; }
enum { FILE_READ, FILE_WRITE };
struct File {
  std::string path, waiting; bool open = false; std::vector<std::string> inside; size_t listed = 0;
  explicit operator bool() const { return open; } bool isDirectory() const { return !inside.empty(); } String name() const { return String(path.substr(path.rfind('/') + 1)); }
  size_t size() const { return card[path].size(); }
  File openNextFile() { File f; if (listed < inside.size()) { f.path = inside[listed++]; f.open = true; } return f; }
  size_t write(const uint8_t* data, size_t n) { waiting.append((const char*)data, n); return n; }
  void close() { if (open && !waiting.empty()) { std::string text; text.swap(waiting); if (changes()) { size_t fits = min(room, text.size()); card[path].append(text, 0, fits); room -= fits; } } open = false; }
  static size_t min(size_t a, size_t b) { return a < b ? a : b; }
};
struct CardMock {
  File open(const String& path, int mode = FILE_READ) {
    File f; f.path = path; f.open = mode == FILE_WRITE || card.count(path);
    if (mode == FILE_WRITE) { if (changes()) card[path] = ""; }
    else if (!f.open) { for (auto& e : card) if (e.first.rfind(path + "/", 0) == 0) f.inside.push_back(e.first); f.open = !f.inside.empty(); }
    return f;
  }
  bool exists(const String& path) { return card.count(path) > 0; }
  bool remove(const String& path) { return changes() && card.erase(path) > 0; }
  bool rename(const String& from, const String& to) { if (!changes() || !renamesWork || !card.count(from) || card.count(to)) return false; card[to] = card[from]; card.erase(from); return true; }
} SD;
#include "card_save.h"

static void fresh(const char* old) { card.clear(); if (old) card["/n/a.md"] = old; room = 1 << 20; changesLeft = -1; renamesWork = true; dark = false; }
static bool save(const char* text) { return saveCardFile("/n/a.md", text, strlen(text)); }

int main() {
  fresh(nullptr); CHECK(save("first") && card.size() == 1 && card["/n/a.md"] == "first", "a new file");
  CHECK(save("second") && card.size() == 1 && card["/n/a.md"] == "second", "replacing it leaves nothing else behind");
  CHECK(save("") && card["/n/a.md"].empty(), "an empty file can be saved");

  for (size_t left = 0; left < 5; ++left) { fresh("the old text"); room = left; CHECK(!save("hello") && card.size() == 1 && card["/n/a.md"] == "the old text", "full card: it says so and the old text stays"); }
  fresh(nullptr); room = 2; CHECK(!save("hello") && card.empty(), "full card, new file: no half file");
  fresh("the old text"); renamesWork = false; CHECK(!save("hello") && card["/n/a.md"] == "the old text", "a swap that fails: the old text stays");
  fresh("the old text"); { CardSave unfinished("/n/a.md"); unfinished.write((const uint8_t*)"x", 1); } CHECK(card.size() == 1 && card["/n/a.md"] == "the old text", "given up half way: nothing changed");

  // the power goes at every possible moment, then DeckOS starts again and looks at the folder
  int moments = 0;
  for (; moments < 50; ++moments) {
    fresh("the old text"); changesLeft = moments; bool cut = false;
    try { save("hello"); } catch (const PowerCut&) { cut = true; }
    changesLeft = -1; dark = false; recoverSdFolder("/n");
    CHECK(card.count("/n/a.md") && (card["/n/a.md"] == "the old text" || card["/n/a.md"] == "hello"), "power cut: one whole text is there");
    CHECK(!card.count("/n/a.md.deckos-old"), "and no leftover that could bring a deleted file back");
    CHECK(save("again") && card.size() == 1 && card["/n/a.md"] == "again", "and saving works again");
    if (!cut) break;
  }
  CHECK(moments >= 5, "the power really was cut at each step");

  // somebody's own files with similar names are left alone
  fresh("note"); card["/n/a.md.bak"] = "theirs"; recoverSdFolder("/n"); CHECK(save("new") && card["/n/a.md.bak"] == "theirs", "a .bak file of the owner's stays");
  return finishTests("card_save");
}
