#pragma once

#include "core.h"
#include "deckos_network.h"
#include "public_feed_reader.h"
#include <algorithm>
#include <lgfx/utility/lgfx_qrcode.h>

struct BriefSource { const char* name; const char* address; };
static constexpr BriefSource headlineSources[] = {
  {"BBC", "https://feeds.bbci.co.uk/news/world/rss.xml"},
  {"Al Jazeera", "https://www.aljazeera.com/xml/rss/all.xml"},
  {"Le Monde", "https://www.lemonde.fr/en/international/rss_full.xml"},
  {"DW", "https://rss.dw.com/xml/rss-en-all"},
  {"CNA", "https://www.channelnewsasia.com/api/v1/rss-outbound-feed?_format=xml&category=6311"},
};
struct BriefRefresh {
  std::vector<BriefItem> items;
  std::atomic<bool> cancelled{false}, done{false};
  std::atomic<int> current{0};
  int completed = 0, total = sizeof(headlineSources) / sizeof(headlineSources[0]);
};

template<typename Consume>
bool streamPublicPage(WebFetch& fetch, const std::atomic<bool>& cancelled, uint32_t byteLimit, Consume consume,
                      uint32_t& bytes) {
  Stream* input = fetch.stream();
  if (!input) return false;
  uint32_t began = millis(), lastData = began;
  bool complete = false;
  while (!cancelled.load() && bytes < byteLimit && millis() - began < 9000) {
    int available = input->available();
    if (available <= 0) {
      complete = !fetch.stillConnected() || (fetch.contentLength >= 0 && bytes >= (uint32_t)fetch.contentLength);
      if (complete || millis() - lastData >= 2000) break;
      vTaskDelay(pdMS_TO_TICKS(10));
      continue;
    }
    uint8_t block[512];
    int count = input->readBytes(block, min(available, (int)sizeof(block)));
    if (count > 0) {
      bytes += count;
      lastData = millis();
      for (int index = 0; index < count; ++index) if (!consume((char)block[index])) return false;
      if (fetch.contentLength >= 0 && bytes >= (uint32_t)fetch.contentLength) return true;
    }
    vTaskDelay(1);
  }
  return complete;
}

bool readBriefSource(BriefRefresh& job, const String& address, const char* label, int limit) {
  WebFetch fetch;
  if (!fetch.openPublicFeed(address, job.cancelled)) return false;
  PublicFeedReader reader(job.items, label, false, limit, false);
  uint32_t bytes = 0;
  bool complete = streamPublicPage(fetch, job.cancelled, 132 * 1024, [&](char c) {
    reader.feed(c);
    return reader.count() < limit;
  }, bytes);
  reader.finish(complete);
  logf(LEVEL_INFO, "BRIEF", "%s: %d items, %lu bytes", label, reader.count(), (unsigned long)bytes);
  return reader.count() > 0;
}

void refreshBriefsTask(void* context) {
  BriefRefresh& job = *static_cast<BriefRefresh*>(context);
  for (int index = 0; index < job.total && !job.cancelled.load(); ++index) {
    job.current = index + 1;
    const BriefSource& source = headlineSources[index];
    if (readBriefSource(job, source.address, source.name, 6)) ++job.completed;
  }
  logf(LEVEL_DEBUG, "BRIEF", "refresh heap=%lu stack_free=%u", (unsigned long)ESP.getFreeHeap(),
       (unsigned)uxTaskGetStackHighWaterMark(nullptr));
  job.done.store(true, std::memory_order_release);
  vTaskDelete(nullptr);
}

// ---------------------------------------------------------------- the saved copy (cache-first)
// The Headlines feed is saved on the SD card after each good refresh and shown the moment the
// app opens, with the time it was fetched. A file that doesn't read back cleanly is ignored.
static const uint32_t BRIEF_CACHE_MAGIC = 0x31465242;   // "BRF1"
static const uint16_t BRIEF_CACHE_VERSION = 1, BRIEF_CACHE_MAX_ITEMS = 160, BRIEF_CACHE_MAX_TEXT = 2000;
struct BriefCacheHeader { uint32_t magic; uint16_t version, count; uint32_t updatedEpoch; };
const char* briefCachePath() { return "/deckos/cache/headlines.bin"; }

void writeBriefText(File& file, const String& text, size_t& written) {
  uint16_t length = min<size_t>(text.length(), BRIEF_CACHE_MAX_TEXT);
  written += file.write((const uint8_t*)&length, sizeof(length));
  written += file.write((const uint8_t*)text.c_str(), length);
}
bool readBriefText(File& file, String& text) {
  uint16_t length = 0;
  if (file.read((uint8_t*)&length, sizeof(length)) != sizeof(length) || length > BRIEF_CACHE_MAX_TEXT) return false;
  text = "";
  if (!text.reserve(length)) return false;
  char block[128];
  while (length) {
    int count = file.read((uint8_t*)block, min<int>(length, sizeof(block)));
    if (count <= 0) return false;
    text.concat(block, count);
    length -= count;
  }
  return true;
}

void saveBriefCache(const std::vector<BriefItem>& items, uint32_t updatedEpoch) {
  if (!sdCardMounted || items.empty()) return;
  SD.mkdir("/deckos");
  SD.mkdir("/deckos/cache");
  const char* path = briefCachePath();
  SD.remove(path);
  File file = SD.open(path, FILE_WRITE);
  if (!file) return;
  uint16_t count = min<size_t>(items.size(), BRIEF_CACHE_MAX_ITEMS);
  BriefCacheHeader header{BRIEF_CACHE_MAGIC, BRIEF_CACHE_VERSION, count, updatedEpoch};
  size_t written = file.write((const uint8_t*)&header, sizeof(header)), expected = sizeof(header);
  for (uint16_t index = 0; index < count; ++index) {
    const BriefItem& item = items[index];
    for (const String* text : { &item.text, &item.summary, &item.link, &item.source }) {
      expected += sizeof(uint16_t) + min<size_t>(text->length(), BRIEF_CACHE_MAX_TEXT);
      writeBriefText(file, *text, written);
    }
    uint8_t media = item.media;
    written += file.write((const uint8_t*)&item.postId, sizeof(item.postId));
    written += file.write((const uint8_t*)&item.published, sizeof(item.published));
    written += file.write((const uint8_t*)&item.likes, sizeof(item.likes));
    written += file.write((const uint8_t*)&item.reposts, sizeof(item.reposts));
    written += file.write(&item.editionRank, 1);
    written += file.write(&media, 1);
    expected += sizeof(item.postId) + 3 * sizeof(uint32_t) + 2;
  }
  file.close();
  if (written != expected || !cardFileHas(path, expected)) SD.remove(path);   // card full or pulled: no half file left behind
}

bool loadBriefCache(std::vector<BriefItem>& items, uint32_t& updatedEpoch) {
  if (!sdCardMounted || !SD.exists(briefCachePath())) return false;
  File file = SD.open(briefCachePath(), FILE_READ);
  if (!file) return false;
  BriefCacheHeader header{};
  bool valid = file.read((uint8_t*)&header, sizeof(header)) == sizeof(header) && header.magic == BRIEF_CACHE_MAGIC &&
               header.version == BRIEF_CACHE_VERSION && header.count <= BRIEF_CACHE_MAX_ITEMS;
  std::vector<BriefItem> loaded;
  for (uint16_t index = 0; valid && index < header.count; ++index) {
    BriefItem item;
    uint8_t media = 0;
    valid = readBriefText(file, item.text) && readBriefText(file, item.summary) && readBriefText(file, item.link) &&
            readBriefText(file, item.source) &&
            file.read((uint8_t*)&item.postId, sizeof(item.postId)) == sizeof(item.postId) &&
            file.read((uint8_t*)&item.published, sizeof(item.published)) == sizeof(item.published) &&
            file.read((uint8_t*)&item.likes, sizeof(item.likes)) == sizeof(item.likes) &&
            file.read((uint8_t*)&item.reposts, sizeof(item.reposts)) == sizeof(item.reposts) &&
            file.read(&item.editionRank, 1) == 1 && file.read(&media, 1) == 1;
    item.media = media <= BriefItem::Video ? (BriefItem::Media)media : BriefItem::NoMedia;
    if (valid) loaded.push_back(std::move(item));
  }
  file.close();
  if (!valid || loaded.empty()) return false;
  items = std::move(loaded);
  updatedEpoch = header.updatedEpoch;
  return true;
}

// The refresh runs on core 0 while the list stays usable; this starts it, or returns nullptr when memory is short.
uint32_t briefLinkHash(const String& link) {   // FNV-1a; 0 means none
  uint32_t hash = 2166136261u;
  for (size_t at = 0; at < link.length(); ++at) { hash ^= (uint8_t)link[at]; hash *= 16777619u; }
  return hash ? hash : 1;
}

BriefRefresh* startBriefRefresh() {
  if (ESP.getFreeHeap() < 64 * 1024 || heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) < 24 * 1024) return nullptr;
  BriefRefresh* job = new (std::nothrow) BriefRefresh();
  if (!job) return nullptr;
  if (xTaskCreatePinnedToCore(refreshBriefsTask, "public feeds", 8192, job, 2, nullptr, 0) != pdPASS) { delete job; return nullptr; }
  return job;
}

// Leaving the app: the refresh is told to stop and the screen says so until it has (usually well under a second).
void finishBriefRefresh(const char* title, BriefRefresh*& job) {
  if (!job) return;
  job->cancelled = true;
  while (!job->done.load(std::memory_order_acquire)) {
    M5Cardputer.update();
    serviceNetwork();
    clearScreen();
    drawStatusBar(title);
    drawMessagePanel("CLOSING", "Stopping the refresh", "", false);
    presentFrame();
    waitForNextFrame();
  }
  delete job;
  job = nullptr;
}

String briefAge(const BriefItem& item) {
  time_t now = time(nullptr);
  if (!item.published || now < FIRST_VALID_CLOCK_EPOCH) return "";
  uint32_t minutes = now > item.published ? (now - item.published) / 60 : 0;
  if (minutes < 1) return "now";
  if (minutes < 60) return String(minutes) + "m";
  if (minutes < 1440) return String(minutes / 60) + "h";
  return String(minutes / 1440) + "d";
}

uint32_t briefOrderTime(const std::vector<BriefItem>& items) {
  time_t currentTime = time(nullptr);
  if (currentTime >= FIRST_VALID_CLOCK_EPOCH) return currentTime;
  uint32_t recent = 0;
  for (const BriefItem& item : items) recent = max(recent, item.published);
  return recent;
}

uint32_t briefRank(const BriefItem& item, uint32_t now) {
  uint32_t hours = item.published && now > item.published ? (now - item.published) / 3600 : 0;
  return 32 + item.editionRank * 3 + min<uint32_t>(72, item.published ? hours : 24);
}

struct HeadlineTerms {
  uint32_t keys[16];
  uint8_t count = 0;
};

HeadlineTerms headlineTerms(const String& headline) {
  HeadlineTerms terms{};
  for (const char* next = headline.c_str(); *next && terms.count < 16;) {
    while (*next && !isalnum((unsigned char)*next)) ++next;
    const char* first = next;
    while (isalnum((unsigned char)*next)) ++next;
    if (next - first < 4) continue;
    char prefix[6] = "";
    for (int index = 0; index < min<int>(5, next - first); ++index)
      prefix[index] = tolower((unsigned char)first[index]);
    static const char* const common[] = {"with", "that", "from", "says", "after", "about", "watch", "first", "over", "into", "their"};
    bool ignored = false;
    for (const char* word : common) if (!strcmp(prefix, word)) { ignored = true; break; }
    if (ignored) continue;
    uint32_t key = 2166136261u;
    for (const char* letter = prefix; *letter; ++letter) key = (key ^ (uint8_t)*letter) * 16777619u;
    if (std::find(terms.keys, terms.keys + terms.count, key) == terms.keys + terms.count)
      terms.keys[terms.count++] = key;
  }
  return terms;
}

bool sharedHeadline(const HeadlineTerms& a, const HeadlineTerms& b) {
  int shared = 0;
  for (int i = 0; i < a.count; ++i)
    if (std::find(b.keys, b.keys + b.count, a.keys[i]) != b.keys + b.count) ++shared;
  return shared >= 3 && shared * 2 >= min(a.count, b.count);
}

bool briefMatches(const BriefItem& item, const String& query, bool& phrase) {
  if (!query.length()) return true;
  String haystack = item.text + " " + item.source + " " + item.summary;
  haystack.toLowerCase();
  phrase = haystack.indexOf(query) >= 0;
  for (size_t start = 0; start < query.length();) {
    int end = query.indexOf(' ', start);
    if (end < 0) end = query.length();
    if ((size_t)end > start && haystack.indexOf(query.substring(start, end)) < 0) return false;
    start = end + 1;
  }
  return true;
}

struct BriefChoice { uint8_t index; uint32_t rank; bool phrase; };
void filterBriefs(const std::vector<BriefItem>& items, String query, std::vector<BriefChoice>& view) {
  query.toLowerCase();
  uint32_t now = briefOrderTime(items);
  view.clear();
  std::vector<HeadlineTerms> terms;
  terms.reserve(items.size());
  for (const BriefItem& item : items) terms.push_back(headlineTerms(item.text));
  for (size_t index = 0; index < items.size(); ++index) {
    bool phrase = false;
    if (!briefMatches(items[index], query, phrase)) continue;
    uint32_t rank = briefRank(items[index], now);
    // Favor independently covered stories without crowding out new items from one outlet.
    for (const BriefSource& source : headlineSources) {
      if (items[index].source == source.name) continue;
      for (size_t other = 0; other < items.size(); ++other) {
        if (items[other].source == source.name && sharedHeadline(terms[index], terms[other])) {
          rank -= 8;
          break;
        }
      }
    }
    view.push_back({(uint8_t)index, rank, phrase});
  }
  std::sort(view.begin(), view.end(), [&](const BriefChoice& a, const BriefChoice& b) {
    if (a.phrase != b.phrase) return a.phrase;
    if (a.rank != b.rank) return a.rank < b.rank;
    uint32_t aTime = items[a.index].published, bTime = items[b.index].published;
    return aTime != bTime ? aTime > bTime : a.index < b.index;
  });
  logf(LEVEL_INFO, "BRIEF", "HEADLINES: showing %u of %u items%s",
       (unsigned)view.size(), (unsigned)items.size(), query.length() ? " after search" : "");
}

size_t measureBriefLine(const String& text, size_t start, uint16_t width) {
  size_t lastSpace = start;
  for (size_t end = start; end < text.length();) {
    size_t next = end + 1;
    while (next < text.length() && ((uint8_t)text[next] & 0xC0) == 0x80) ++next;
    if (text[end] == '\n') return end;
    if (screenCanvas.textWidth(text.substring(start, next)) > width && end != start)
      return lastSpace > start ? lastSpace : end;
    if (text[end] == ' ') lastSpace = end;
    end = next;
  }
  return text.length();
}

String briefLabel(const String& text, int width) {
  if (screenCanvas.textWidth(text) <= width) return text;
  char line[168];
  int low = 0, high = min((int)sizeof(line) - 4, (int)text.length()), best = 0;
  while (low <= high) {
    int probe = (low + high) / 2, end = probe;
    while (end > 0 && ((uint8_t)text.charAt(end) & 0xC0) == 0x80) --end;
    memcpy(line, text.c_str(), end);
    memcpy(line + end, "...", 4);
    if (screenCanvas.textWidth(line) <= width) { best = end; low = probe + 1; }
    else high = probe - 1;
  }
  memcpy(line, text.c_str(), best);
  memcpy(line + best, "...", 4);
  return String(line);
}

void drawBriefQr(const String& link) {
  // Version 12 fits every stored link in byte mode. Keep the quiet zone and use actual black and white palette slots.
  uint8_t buffer[(65 * 65 + 7) / 8];
  QRCode qr;
  int version = link.length() <= 76 ? 4 : link.length() <= 134 ? 6 : 12;
  if (lgfx_qrcode_initText(&qr, buffer, version, 0, link.c_str()) != 0) return;
  int cell = qr.size + 8 <= 51 ? 2 : 1;
  int width = (qr.size + 8) * cell;
  int x = (SCREEN_WIDTH - width) / 2, y = (CONTENT_BOTTOM + STATUS_BAR_HEIGHT - width) / 2;
  screenCanvas.fillRect(x, y, width, width, SLOT_PAPER);
  for (int row = 0; row < qr.size; ++row)
    for (int col = 0; col < qr.size; ++col)
      if (lgfx_qrcode_getModule(&qr, col, row))
        screenCanvas.fillRect(x + (col + 4) * cell, y + (row + 4) * cell, cell, cell, SLOT_BLACK);
}

int readBriefItem(const char* title, const BriefItem& item, int index, int count) {
  String body = item.text;
  if (item.summary.length()) body += "\n\n" + item.summary;
  std::vector<String> lines;
  screenCanvas.setFont(FONT_BODY);
  for (size_t start = 0; start < body.length();) {
    size_t end = measureBriefLine(body, start, SCREEN_WIDTH - 18);
    lines.push_back(body.substring(start, end));
    start = end;
    if (start < body.length() && body[start] == '\n') ++start;
    while (start < body.length() && body[start] == ' ') ++start;
  }
  const int linesPerPage = 6;
  int first = 0;
  bool qr = false, redraw = true;
  uint32_t lastDrawMs = 0;
  for (;;) {
    M5Cardputer.update();
    serviceNetwork();
    KeyPress press = readNavigationKey();
    if (press.back) {
      if (!qr) return 0;
      qr = false;
      redraw = true;
    }
    if (!qr) {
      if (press.left) return index > 0 ? -1 : 0;
      if (press.right) return index + 1 < count ? 1 : 0;
      int next = first;
      if (press.up) next = max(0, first - linesPerPage);
      if (press.down || press.enter) next = min(max(0, (int)lines.size() - linesPerPage), first + linesPerPage);
      if (next != first) { first = next; redraw = true; }
    }
    if (press.typedCharacter == 'l' || press.typedCharacter == 'L') { qr = !qr; redraw = true; }
    if (redraw || millis() - lastDrawMs >= 1000) {
      clearScreen();
      drawStatusBar(qr ? "SCAN LINK" : title);
      if (qr) {
        drawBriefQr(item.link);
        drawHintBar("DEL reader");
      } else {
        screenCanvas.setTextDatum(top_left);
        screenCanvas.setFont(FONT_SMALL);
        screenCanvas.setTextColor(theme.info);
        String caption = item.source + "  " + briefAge(item);
        screenCanvas.drawString(briefLabel(caption, 187), 7, 20);
        screenCanvas.setTextDatum(top_right);
        screenCanvas.drawString(String(index + 1) + "/" + count, SCREEN_WIDTH - 7, 20);
        screenCanvas.drawFastHLine(7, 32, SCREEN_WIDTH - 14, theme.dark);
        screenCanvas.setTextDatum(top_left);
        screenCanvas.setFont(FONT_BODY);
        screenCanvas.setTextColor(theme.normal);
        for (int row = 0; row < linesPerPage && first + row < (int)lines.size(); ++row)
          screenCanvas.drawString(lines[first + row], 8, 35 + row * 13);
        drawHintBar(lines.size() > linesPerPage ? ";. page  ,/ item  L link" : ",/ item  L link  DEL back");
      }
      presentFrame();
      lastDrawMs = millis();
      redraw = false;
    }
    waitForNextFrame();
  }
}

struct PostCard {
  static constexpr int pageLines = 5;
  String body;
  std::vector<uint16_t> starts;
  int page = 0;

  // The Deck's body font has ASCII glyphs. Keep common names and punctuation legible
  // without loading an emoji font or changing the searchable source text.
  static String displayText(String raw) {
    if (std::none_of(raw.begin(), raw.end(), [](char c) { return (uint8_t)c >= 128; })) return raw;
    raw.replace("📍", "Location: "); raw.replace("👀", "[eyes] "); raw.replace("🔗", "Link: ");
    raw.replace("—", " - ");
    return toScreenText(raw);
  }

  void open(const BriefItem& item) {
    page = 0;
    starts.clear();
    body = displayText(item.text);
    if (item.summary.length()) {
      if (body.length()) body += '\n';
      body += displayText(item.summary);
    }
    body.trim();
    if (!body.length()) body = item.media == BriefItem::Photo ? "Photo post. Press L to open it on your phone." :
                               item.media == BriefItem::Video ? "Video post. Press L to open it on your phone." :
                               "Press L to read the original on your phone.";
    screenCanvas.setFont(FONT_BODY);
    for (size_t start = 0; start < body.length();) {
      starts.push_back(start);
      size_t end = measureBriefLine(body, start, SCREEN_WIDTH - 18);
      start = end;
      if (body.charAt(start) == '\n') ++start;
      while (body.charAt(start) == ' ') ++start;
    }
  }

  int pages() const { return max(1, ((int)starts.size() + pageLines - 1) / pageLines); }

  static String metric(uint32_t count) {
    if (count < 1000) return String(count);
    uint32_t scale = count >= 1000000 ? 1000000 : 1000;
    return String(count / scale) + (count < 10 * scale && count % scale >= scale / 10 ?
           "." + String(count % scale / (scale / 10)) : "") + (scale == 1000 ? "k" : "m");
  }

  // stale: saved posts; freshness then says when they were fetched ("saved 10:42p", "offline 10:42p").
  void draw(const BriefItem& item, int index, int count, bool stale, const String& freshness = "") const {
    screenCanvas.setTextDatum(top_left);
    screenCanvas.setFont(FONT_BODY);
    screenCanvas.setTextColor(theme.info);
    screenCanvas.drawString(item.source, 7, 19);
    screenCanvas.setTextDatum(top_right);
    screenCanvas.setFont(FONT_SMALL);
    screenCanvas.setTextColor(theme.dim);
    screenCanvas.drawString(briefAge(item) + "   " + (index + 1) + "/" + count, 233, 21);
    screenCanvas.drawFastHLine(7, 33, 226, theme.dark);
    screenCanvas.setTextDatum(top_left);
    screenCanvas.setFont(FONT_BODY);
    screenCanvas.setTextColor(theme.normal);
    for (int row = 0; row < pageLines; ++row) {
      int at = page * pageLines + row;
      if (at >= (int)starts.size()) break;
      String line = body.substring(starts[at], at + 1 < (int)starts.size() ? starts[at + 1] : body.length());
      line.trim();
      screenCanvas.drawString(line, 8, 36 + row * 14);
    }
    screenCanvas.setFont(FONT_SMALL);
    screenCanvas.setTextColor(stale ? theme.alert : theme.dim);
    String meta = metric(item.likes) + " likes  " + metric(item.reposts) + " reposts";
    String cue;
    if (stale) cue = freshness.length() ? freshness : String("saved");
    else if (item.media != BriefItem::NoMedia) cue = item.media == BriefItem::Photo ? "L photo" : "L video";
    if (pages() > 1) {
      cue += cue.length() ? "  p" : "Page ";
      cue += String(page + 1) + "/" + pages();
    }
    screenCanvas.drawString(briefLabel(meta, 219 - screenCanvas.textWidth(cue)), 8, 109);
    screenCanvas.setTextDatum(top_right); screenCanvas.setTextColor(theme.accent);
    screenCanvas.drawString(cue, 233, 109);
  }
};

void runBriefAppScreens(BriefRefresh*& job);
void runBriefApp() {
  BriefRefresh* job = nullptr;
  runBriefAppScreens(job);
  finishBriefRefresh("HEADLINES", job);
}

void runBriefAppScreens(BriefRefresh*& job) {
  const char* title = "HEADLINES";
  std::vector<BriefItem> items;
  std::vector<BriefChoice> view;
  String query;
  bool refresh = true, rerank = true;
  bool stale = false, lastTryFailed = false;
  uint32_t updatedEpoch = 0;
  String keepLink;
  uint32_t keepLinkHash = 0;
  int selected = 0, top = 0, liveSources = 0, sourceCount = 0;
  constexpr int rows = 4, rowHeight = 25, listTop = 32;
  if (loadBriefCache(items, updatedEpoch)) stale = true;
  static uint32_t lastSelectedLinkHash = 0;
  keepLinkHash = lastSelectedLinkHash;
  struct RememberItem {
    uint32_t& target; const std::vector<BriefItem>& items; const std::vector<BriefChoice>& view; const int& selected;
    ~RememberItem() { if (selected < (int)view.size()) target = briefLinkHash(items[view[selected].index].link); }
  } rememberItem{ lastSelectedLinkHash, items, view, selected };
  bool wasOnline = WiFi.status() == WL_CONNECTED;
  for (;;) {
    bool online = WiFi.status() == WL_CONNECTED;
    if (online && !wasOnline && lastTryFailed) refresh = true;
    wasOnline = online;
    if (refresh && !job) {
      refresh = false;
      job = online ? startBriefRefresh() : nullptr;
      lastTryFailed = !job;
    }
    if (job && job->done.load(std::memory_order_acquire)) {
      if (!job->cancelled.load() && job->completed > 0) {
        if (!view.empty() && selected < (int)view.size()) keepLink = items[view[selected].index].link;
        items = std::move(job->items);
        liveSources = job->completed;
        sourceCount = job->total;
        stale = lastTryFailed = false;
        updatedEpoch = epochNowIfKnown();
        saveBriefCache(items, updatedEpoch);
        rerank = true;
      } else if (!job->cancelled.load()) lastTryFailed = true;
      delete job;
      job = nullptr;
    }
    if (rerank) {
      filterBriefs(items, query, view);
      if (keepLink.length()) keepLinkHash = briefLinkHash(keepLink);
      if (keepLinkHash) {
        for (int at = 0; at < (int)view.size(); ++at) if (briefLinkHash(items[view[at].index].link) == keepLinkHash) { selected = at; break; }
        keepLink = ""; keepLinkHash = 0;
      }
      selected = min(selected, max(0, (int)view.size() - 1));
      top = max(0, selected - rows + 1);
      rerank = false;
    }
    M5Cardputer.update();
    serviceNetwork();
    KeyPress press = readNavigationKey();
    char key = tolower((unsigned char)press.typedCharacter);
    if (press.back) {
      if (query.length()) { query = ""; selected = 0; rerank = true; continue; }
      return;
    }
    if (key == 'r') { refresh = true; continue; }
    if (press.up) selected = max(0, selected - 1);
    if (press.down && !view.empty()) selected = min((int)view.size() - 1, selected + 1);
    if (press.left) selected = max(0, selected - rows);
    if (press.right && !view.empty()) selected = min((int)view.size() - 1, selected + rows);
    if (press.enter && !view.empty()) {
      int direction;
      do {
        direction = readBriefItem(title, items[view[selected].index], selected, view.size());
        selected += direction;
      } while (direction);
    }
    if (selected < top) top = selected;
    if (selected >= top + rows) top = selected - rows + 1;
    clearScreen();
    drawStatusBar(title);
    screenCanvas.setTextDatum(top_left);
    screenCanvas.setFont(FONT_SMALL);
    screenCanvas.setTextColor(theme.info);
    screenCanvas.drawString(briefLabel(stale ? "Saved headlines" : "World briefing", SCREEN_WIDTH - 75), 7, 20);
    if (job || stale || lastTryFailed) drawFreshness(SCREEN_WIDTH - 7, 20, job != nullptr, lastTryFailed, updatedEpoch);
    else if (sourceCount) {
      screenCanvas.setTextDatum(top_right);
      screenCanvas.drawString(String(liveSources) + "/" + sourceCount + " feeds", SCREEN_WIDTH - 7, 20);
    }
    if (view.empty()) {
      if (query.length()) drawMessagePanel("NO MATCHES IN FEEDS", "Try other words", "", false);
      else if (job) drawScreenState(SCREEN_LOADING, String("Reading ") + headlineSources[min(job->total, max(1, job->current.load())) - 1].name);
      else if (!online) drawScreenState(SCREEN_OFFLINE, "");
      else drawScreenState(SCREEN_FAILED, "The news feeds didn't answer");
    } else {
      for (int row = 0; row < rows && top + row < (int)view.size(); ++row) {
        int at = top + row, y = listTop + row * rowHeight;
        const BriefItem& item = items[view[at].index];
        bool active = at == selected;
        if (active) screenCanvas.fillRoundRect(2, y, SCREEN_WIDTH - 4, rowHeight, 3, theme.bright);
        screenCanvas.setTextDatum(top_left);
        screenCanvas.setFont(FONT_BODY);
        screenCanvas.setTextColor(active ? theme.selectText : theme.normal);
        screenCanvas.drawString(briefLabel(item.text, SCREEN_WIDTH - 16), 7, y);
        screenCanvas.setFont(FONT_SMALL);
        screenCanvas.setTextColor(active ? theme.selectText : theme.info);
        String meta = item.source + "  " + briefAge(item);
        screenCanvas.drawString(meta, 7, y + 14);
      }
    }
    drawHintBar("OK read  ;. scroll  R refresh");
    presentFrame();
    waitForNextFrame();
  }
}
