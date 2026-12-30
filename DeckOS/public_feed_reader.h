#pragma once

#include "web_fetch.h"

struct BriefItem {
  String text, summary, link, source;
  uint64_t postId = 0;
  uint32_t published = 0, likes = 0, reposts = 0;
  uint8_t editionRank = 0;
  enum Media : uint8_t { NoMedia, Photo, Video } media = NoMedia;
};

String feedAttribute(const String& tag, const char* name) {
  String key = String(" ") + name + '=';
  int start = tag.indexOf(key);
  if (start < 0) return "";
  start += key.length();
  char quote = tag.charAt(start++);
  if (quote != '"' && quote != '\'') return "";
  int end = tag.indexOf(quote, start);
  return end < 0 ? String() : tag.substring(start, end);
}

String feedCleanText(String raw, bool hasHtml = false) {
  if (hasHtml) {
    raw = decodeXmlEntities(raw);
    String plain;
    plain.reserve(raw.length());
    bool tag = false;
    for (char c : raw) {
      if (c == '<') { tag = true; continue; }
      if (c == '>' && tag) { tag = false; plain += ' '; continue; }
      if (!tag) plain += c;
    }
    raw = std::move(plain);
  }
  raw.replace("&nbsp;", " ");
  raw.replace("&mdash;", "-");
  raw.replace("&ndash;", "-");
  raw = decodeXmlEntities(raw);
  raw.replace("\xc2\xa0", " ");
  // Retain UTF-8 in the feed data for keyword searches.
  String clean;
  clean.reserve(raw.length());
  bool space = false;
  for (char c : raw) {
    if (isspace((unsigned char)c)) { space = clean.length() > 0; continue; }
    if ((unsigned char)c < 32) continue;
    if (space) clean += ' ';
    clean += c;
    space = false;
  }
  return clean;
}

// The chosen feeds publish RFC 822 dates in UTC or with a numeric offset.
uint32_t feedPublicationTime(const String& text) {
  int comma = text.indexOf(',');
  const char* start = text.c_str() + (comma >= 0 ? comma + 1 : 0);
  int day, year, hour, minute, second, offset = 0;
  char month[4] = "", zone[8] = "";
  if (sscanf(start, "%d %3s %d %d:%d:%d %7s", &day, month, &year, &hour, &minute, &second, zone) < 6) return 0;
  if (year < 2000 || year > 2100 || day < 1 || day > 31 || hour < 0 || hour > 23 ||
      minute < 0 || minute > 59 || second < 0 || second > 60) return 0;
  const char* months = "JanFebMarAprMayJunJulAugSepOctNovDec";
  const char* found = strstr(months, month);
  if (!found || (found - months) % 3) return 0;
  if ((zone[0] == '+' || zone[0] == '-') && strlen(zone) == 5) {
    int number = atoi(zone + 1);
    offset = (number / 100 * 60 + number % 100) * (zone[0] == '-' ? -60 : 60);
  }
  // mktime interprets local time. Use calendar arithmetic so DeckOS's timezone never affects feed dates.
  unsigned monthIndex = (found - months) / 3 + 1;
  year -= monthIndex <= 2;
  int era = year / 400;
  unsigned yearOfEra = year - era * 400;
  unsigned dayOfYear = (153 * (monthIndex > 2 ? monthIndex - 3 : monthIndex + 9) + 2) / 5 + day - 1;
  int days = era * 146097 + yearOfEra * 365 + yearOfEra / 4 - yearOfEra / 100 + dayOfYear - 719468;
  return (int64_t)days * 86400 + hour * 3600 + minute * 60 + second - offset;
}

bool publicHandle(const String& handle) {
  if (!handle.length() || handle.length() > 15) return false;
  for (unsigned char c : handle) {
    if (!(c >= 'A' && c <= 'Z') && !(c >= 'a' && c <= 'z') && !(c >= '0' && c <= '9') && c != '_') return false;
  }
  return true;
}

bool parsePublicPostLink(String path, BriefItem& item) {
  if (!path.startsWith("/")) return false;
  int split = path.indexOf("/status/", 1);
  if (split < 0) return false;
  String handle = path.substring(1, split);
  if (!publicHandle(handle)) return false;
  const char* first = path.c_str() + split + 8;
  if (!isdigit((unsigned char)*first)) return false;
  char* end;
  uint64_t id = strtoull(first, &end, 10);
  if (end - first > 19 || !id || (*end && *end != '#' && *end != '?')) return false;
  item.postId = id;
  // X post IDs encode creation time, including reposts shown on another account's profile.
  item.published = ((id >> 22) + 1288834974657ULL) / 1000;
  item.source = String('@') + handle;
  item.link = "https://x.com" + path.substring(0, end - path.c_str());
  return true;
}

uint32_t feedCount(const String& text) {
  uint64_t whole = 0, fraction = 0, decimalScale = 1, multiplier = 1;
  bool decimal = false;
  for (unsigned char c : text) {
    if (c >= '0' && c <= '9') {
      if (whole > 1000000000) return 1000000000;
      if (!decimal) whole = whole * 10 + c - '0';
      else if (decimalScale < 1000) { fraction = fraction * 10 + c - '0'; decimalScale *= 10; }
    } else if (c == '.') decimal = true;
    else if (c == 'K' || c == 'k') multiplier = 1000;
    else if (c == 'M' || c == 'm') multiplier = 1000000;
  }
  return min<uint64_t>(1000000000, whole * multiplier + fraction * multiplier / decimalScale);
}

// Incremental tokenizer for publisher RSS and public HTML profile cards. One bounded tag at a time.
class FeedMarkup {
public:
  template <typename Text, typename Tag>
  void feed(char c, Text receiveText, Tag receiveTag) {
    if (cdata) {
      if (c == ']') {
        if (brackets == 2) receiveText(']');
        else ++brackets;
      } else if (c == '>' && brackets == 2) {
        cdata = false;
        brackets = 0;
      } else {
        while (brackets) { receiveText(']'); --brackets; }
        receiveText(c);
      }
      return;
    }
    if (!inTag) {
      if (c != '<') { receiveText(c); return; }
      inTag = true;
      tag = "";
      return;
    }
    if (quote) {
      if (c == quote) quote = 0;
    } else if (c == '"' || c == '\'') quote = c;
    else if (c == '>') {
      inTag = false;
      receiveTag(tag);
      return;
    } else if (c == '<') tag = "";
    if (tag.length() < 620) tag += c;
    if (tag.length() == 8 && tag == "![CDATA[") {
      inTag = false;
      cdata = true;
    }
  }

private:
  String tag;
  char quote = 0;
  bool inTag = false, cdata = false;
  uint8_t brackets = 0;
};

class PublicFeedReader {
public:
  PublicFeedReader(std::vector<BriefItem>& output, const char* source, bool posts, int maximum, bool originals = false)
      : items(output), publisher(source), isPosts(posts), originalsOnly(originals), limit(maximum) {}

  int count() const { return accepted; }
  void feed(char c) {
    markup.feed(c, [this](char value) {
      if (capture && capture->length() < captureLimit) *capture += value;
    }, [this](const String& tag) {
      if (isPosts) postTag(tag); else rssTag(tag);
    });
  }
  void finish(bool complete) {
    if (isPosts && complete) savePost();
  }

private:
  std::vector<BriefItem>& items;
  const char* publisher;
  bool isPosts, originalsOnly, inside = false, hasPostBody = false, inStats = false;
  int limit, accepted = 0, textDepth = 0;
  size_t captureLimit = 0;
  String date, metric;
  String* capture = nullptr;
  FeedMarkup markup;
  BriefItem item;
  enum class Metric : uint8_t { None, Likes, Reposts };
  Metric metricKind = Metric::None;

  void captureText(String& field, size_t size) {
    capture = &field;
    captureLimit = size;
  }

  void saveNews() {
    item.text = feedCleanText(std::move(item.text));
    item.summary = feedCleanText(std::move(item.summary), true);
    item.link = feedCleanText(std::move(item.link));
    if (!item.text.length() || (!item.link.startsWith("https://") && !item.link.startsWith("http://"))) return;
    for (const BriefItem& entry : items) {
      if (entry.link == item.link || entry.text.equalsIgnoreCase(item.text)) return;
    }
    item.source = publisher;
    item.published = feedPublicationTime(date);
    items.push_back(std::move(item));
    ++accepted;
  }

  void rssTag(const String& tag) {
    if (tag == "item" || tag.startsWith("item ")) {
      inside = true;
      item = {};
      date = "";
      capture = nullptr;
      return;
    }
    if (!inside) return;
    if (tag == "/item") {
      inside = false;
      capture = nullptr;
      item.editionRank = accepted;
      saveNews();
    } else if (tag == "title") captureText(item.text, 216);
    else if (tag == "link") captureText(item.link, 300);
    else if (tag == "description") captureText(item.summary, 570);
    else if (tag == "pubDate") captureText(date, 56);
    else if (tag == "/title" || tag == "/link" || tag == "/description" || tag == "/pubDate") capture = nullptr;
    else if (capture && (tag == "br" || tag.startsWith("br ") || tag == "/p")) *capture += ' ';
  }

  void savePost() {
    if (!inside || !item.postId || !hasPostBody || accepted >= limit) return;
    if (originalsOnly && !item.source.substring(1).equalsIgnoreCase(publisher)) return;
    item.text = cleanPost(std::move(item.text), 780);
    item.summary = cleanPost(std::move(item.summary), 330);
    if (!item.text.length() && !item.summary.length() && item.media == BriefItem::NoMedia) return;
    for (const BriefItem& entry : items) if (entry.postId == item.postId) return;
    items.push_back(std::move(item));
    ++accepted;
  }

  static String cleanPost(String raw, size_t limit) {
    bool clipped = raw.length() >= limit;
    if (clipped) {
      size_t end = raw.length() - 1;
      while (end && ((uint8_t)raw[end] & 0xc0) == 0x80) --end;
      raw.remove(end);
    }
    String clean;
    for (size_t start = 0; start < raw.length();) {
      int end = raw.indexOf('\n', start);
      if (end < 0) end = raw.length();
      String line = feedCleanText(raw.substring(start, end));
      if (line.length()) {
        if (clean.length()) clean += '\n';
        clean += line;
      }
      start = end + 1;
    }
    if (clipped) clean += "...";
    return clean;
  }

  void postTag(const String& tag) {
    if (tag.startsWith("div class=\"timeline-item")) {
      savePost();
      item = {};
      inside = true;
      hasPostBody = false;
      inStats = false;
      textDepth = 0;
      metricKind = Metric::None;
      capture = nullptr;
      return;
    }
    if (!inside || accepted >= limit) return;
    if (textDepth) {
      if (tag == "/div" && --textDepth == 0) { capture = nullptr; return; }
      if (tag.startsWith("div ") || tag == "div") ++textDepth;
      if (tag.startsWith("br") && capture && capture->length() < captureLimit) *capture += '\n';
      return;
    }
    if (!item.postId && tag.startsWith("a class=\"tweet-link\"")) parsePublicPostLink(feedAttribute(tag, "href"), item);
    if (!hasPostBody && tag.startsWith("div class=\"tweet-content")) {
      hasPostBody = true;
      textDepth = 1;
      captureText(item.text, 780);
    }
    if (tag.startsWith("a class=\"quote-link\"")) {
      String path = feedAttribute(tag, "href");
      int split = path.indexOf("/status/", 1);
      if (split > 1 && publicHandle(path.substring(1, split)))
        item.summary = "Quoted @" + path.substring(1, split) + "\n";
    }
    if (tag.startsWith("div class=\"quote-text")) {
      textDepth = 1;
      captureText(item.summary, 330);
    }
    if (tag.startsWith("div class=\"attachment image") && item.media == BriefItem::NoMedia) item.media = BriefItem::Photo;
    if (tag.startsWith("div class=\"attachment video") || tag.startsWith("div class=\"video-container")) item.media = BriefItem::Video;
    if (tag.startsWith("div class=\"tweet-stats\"")) inStats = true;
    if (!inStats) return;
    if (capture == &metric) {
      if (metricKind == Metric::Likes) item.likes = feedCount(metric);
      if (metricKind == Metric::Reposts) item.reposts = feedCount(metric);
      capture = nullptr;
      metricKind = Metric::None;
    }
    if (tag.startsWith("span class=\"icon-heart\"")) metricKind = Metric::Likes;
    else if (tag.startsWith("span class=\"icon-retweet\"")) metricKind = Metric::Reposts;
    if (metricKind != Metric::None && tag == "/span") {
      metric = "";
      captureText(metric, 20);
    }
  }
};
