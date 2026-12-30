// =====================================================================
//  PODCASTS: your shows from /deckos/podcasts/podcasts.txt, newest
//  episodes from each show's feed, stream or download to the SD card,
//  and pick up where you left off. S searches Apple's podcast directory.
// =====================================================================
#pragma once
#include "core.h"
#include <nvs.h>
#include "deckos_network.h"
#include "audio_output.h"
#include "media_player.h"
#include "web_fetch.h"
#include <algorithm>
#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

const char* PODCAST_LIST_FILE = "/deckos/podcasts/podcasts.txt";
static constexpr char TIM_DILLON_FEED[] = "https://audioboom.com/channels/5093219.rss";
const char* DEFAULT_PODCASTS_TEXT =
  "# DeckOS podcasts. One per line:  SHOW NAME|FEED LINK\n"
  "# Press S in the Podcasts app to search and add shows. Lines starting with # are skipped.\n"
  "The Tim Dillon Show|https://audioboom.com/channels/5093219.rss\n"
  "Up First (NPR)|https://feeds.npr.org/510318/podcast.xml\n"
  "Planet Money (NPR)|https://feeds.npr.org/510289/podcast.xml\n"
  "The Daily (NYT)|https://feeds.simplecast.com/54nAGcIl\n"
  "# --- COMEDY (added 2026-11-28; all checked to serve MP3) ---\n"
  "The Dick Show|https://rss.libsyn.com/shows/83018/destinations/516728.xml\n"
  "The Biggest Problem in the Universe|https://rss.libsyn.com/shows/351977/destinations/2876069.xml\n"
  "Comedy Bang Bang|https://feeds.simplecast.com/byb4nhvN\n"
  "My Brother, My Brother and Me|https://feeds.simplecast.com/wjQvYtdl\n"
  "Conan O'Brien Needs a Friend|https://feeds.simplecast.com/dHoohVNH\n"
  "Bill Burr's Monday Morning|https://rss.art19.com/monday-morning\n"
  "Hello From the Magic Tavern|https://rss.art19.com/hello-from-magic-tavern\n"
  "Kill Tony|https://feeds.simplecast.com/JZSQrle9\n"
  "Your Mom's House|https://feeds.megaphone.fm/YMH5847489315\n"
  "Theo Von: This Past Weekend|https://feeds.megaphone.fm/thispastweekend\n"
  "WTF with Marc Maron|https://feeds.acast.com/public/shows/62a222737c02140013aa4c03\n"
  "The Adam Carolla Show|https://rss.pdrl.fm/c1114b/rss.art19.com/adam-carolla-show\n"
  "SmartLess|https://feeds.simplecast.com/hNaFxXpO\n"
  "Distractible|https://feeds.megaphone.fm/QCD8163454930\n"
  "Doug Loves Movies|http://feeds.feedburner.com/DougLovesMovies\n";

struct PodcastShow { String name, feedUrl; };
struct PodcastEpisode { String title, audioUrl, dateText, audioType; uint32_t durationSeconds = 0; uint32_t sizeBytes = 0; };

std::vector<PodcastShow> podcastShows;
static const int MAX_EPISODES = 20;

// ---------------------------------------------------------------- the show list file
// Shows added to the built-in list after initial setup. Appended once to an existing list (never replacing it), marked
// by a comment line so it isn't repeated; a show you removed on purpose stays removed after that one merge.
struct DefaultPodcast { const char* name; const char* feedUrl; int batch; };
static const DefaultPodcast ADDED_PODCASTS[] = {
  { "The Dick Show", "https://rss.libsyn.com/shows/83018/destinations/516728.xml", 2 },
  { "The Biggest Problem in the Universe", "https://rss.libsyn.com/shows/351977/destinations/2876069.xml", 2 },
  { "Comedy Bang Bang", "https://feeds.simplecast.com/byb4nhvN", 2 },
  { "My Brother, My Brother and Me", "https://feeds.simplecast.com/wjQvYtdl", 2 },
  { "Conan O'Brien Needs a Friend", "https://feeds.simplecast.com/dHoohVNH", 2 },
  { "Bill Burr's Monday Morning", "https://rss.art19.com/monday-morning", 2 },
  { "Hello From the Magic Tavern", "https://rss.art19.com/hello-from-magic-tavern", 2 },
  { "Kill Tony", "https://feeds.simplecast.com/JZSQrle9", 2 },
  { "Your Mom's House", "https://feeds.megaphone.fm/YMH5847489315", 2 },
  { "Theo Von: This Past Weekend", "https://feeds.megaphone.fm/thispastweekend", 2 },
  { "WTF with Marc Maron", "https://feeds.acast.com/public/shows/62a222737c02140013aa4c03", 2 },
  { "The Adam Carolla Show", "https://rss.pdrl.fm/c1114b/rss.art19.com/adam-carolla-show", 2 },
  { "SmartLess", "https://feeds.simplecast.com/hNaFxXpO", 2 },
  { "Distractible", "https://feeds.megaphone.fm/QCD8163454930", 2 },
  { "Doug Loves Movies", "http://feeds.feedburner.com/DougLovesMovies", 2 },
  { "The Tim Dillon Show", TIM_DILLON_FEED, 3 }
};

// Each batch of added shows is appended once: a marker line "# deckos-podcasts-vN" records the newest batch merged. Only
// shows of a LATER batch are added, so one you removed on purpose from an earlier batch stays removed.
static const int PODCAST_BATCH_NOW = 3;
bool mergeNewDefaultPodcasts(String& text) {   // true if something was added
  int mergedBatch = 0;
  for (int batch = PODCAST_BATCH_NOW; batch >= 1; --batch)
    if (text.indexOf(String("# deckos-podcasts-v") + batch) >= 0) { mergedBatch = batch; break; }
  if (mergedBatch >= PODCAST_BATCH_NOW) return false;
  if (text.length() && text[text.length() - 1] != '\n') text += "\n";
  int added = 0;
  for (const DefaultPodcast& show : ADDED_PODCASTS) {
    if (show.batch <= mergedBatch || text.indexOf(show.feedUrl) >= 0) continue;
    text += String(show.name) + "|" + show.feedUrl + "\n";
    added++;
  }
  text += "# deckos-podcasts-v" + String(PODCAST_BATCH_NOW) + "\n";
  logf(LEVEL_INFO, "PODCASTS", "added %d new shows to the list (batch %d)", added, PODCAST_BATCH_NOW);
  return true;
}

bool readPodcastList(String& text) {
  recoverSdReplacement(PODCAST_LIST_FILE, String(PODCAST_LIST_FILE) + ".deckos-old");
  File listFile = SD.open(PODCAST_LIST_FILE, FILE_READ);
  if (!listFile) return false;
  text = listFile.readString();
  bool whole = text.length() == listFile.size();
  listFile.close();
  return whole;
}

void loadPodcastShows() {
  podcastShows.clear();
  String text;
  bool changed = false;
  if (!readPodcastList(text) && SD.exists(PODCAST_LIST_FILE)) { logf(LEVEL_ERROR, "PODCASTS", "can't read %s", PODCAST_LIST_FILE); return; }
  if (!text.length()) {
    text = String(DEFAULT_PODCASTS_TEXT) + "# deckos-podcasts-v" + PODCAST_BATCH_NOW + "\n";
    changed = true;
  }
  if (mergeNewDefaultPodcasts(text)) changed = true;
  if (changed && !saveCardFile(PODCAST_LIST_FILE, text.c_str(), text.length())) logf(LEVEL_ERROR, "PODCASTS", "can't write %s", PODCAST_LIST_FILE);
  for (int start = 0; start < (int)text.length();) {
    int end = text.indexOf('\n', start);
    if (end < 0) end = text.length();
    String line = text.substring(start, end);
    start = end + 1;
    line.trim();
    if (!line.length() || line[0] == '#') continue;
    int bar = line.indexOf('|');
    if (bar <= 0) continue;
    PodcastShow show;
    show.name = line.substring(0, bar); show.name.trim();
    show.feedUrl = line.substring(bar + 1); show.feedUrl.trim();
    if (show.feedUrl.startsWith("http")) podcastShows.push_back(show);
  }
  auto timDillon = std::find_if(podcastShows.begin(), podcastShows.end(),
    [](const PodcastShow& show) { return show.feedUrl == TIM_DILLON_FEED; });
  if (timDillon != podcastShows.end()) std::rotate(podcastShows.begin(), timDillon, timDillon + 1);
}

bool addPodcastShow(const PodcastShow& show) {
  for (auto& existing : podcastShows) if (existing.feedUrl == show.feedUrl) return true;
  String text, cleanName = show.name;
  cleanName.replace("|", "-");
  bool readable = readPodcastList(text);
  if (text.length() && text[text.length() - 1] != '\n') text += "\n";
  text += cleanName + "|" + show.feedUrl + "\n";
  if (!readable || !saveCardFile(PODCAST_LIST_FILE, text.c_str(), text.length())) { logf(LEVEL_ERROR, "PODCASTS", "can't add to %s", PODCAST_LIST_FILE); return false; }
  podcastShows.push_back(show);
  return true;
}

bool removePodcastShow(int showIndex) {
  // rewrite the file without that show's line (comments are kept)
  String keptText;
  File listFile = SD.open(PODCAST_LIST_FILE, FILE_READ);
  if (!listFile) return false;
  while (listFile.available()) {
    String line = listFile.readStringUntil('\n');
    String trimmed = line; trimmed.trim();
    int bar = trimmed.indexOf('|');
    if (trimmed.length() && trimmed[0] != '#' && bar > 0 && trimmed.substring(bar + 1).equals(podcastShows[showIndex].feedUrl)) continue;
    keptText += line + "\n";
  }
  listFile.close();
  if (!saveCardFile(PODCAST_LIST_FILE, keptText.c_str(), keptText.length())) { logf(LEVEL_ERROR, "PODCASTS", "can't write %s", PODCAST_LIST_FILE); return false; }
  podcastShows.erase(podcastShows.begin() + showIndex);
  return true;
}

// ---------------------------------------------------------------- where episodes live on the card
String showFolderName(const PodcastShow& show) {
  String folder;
  for (size_t index = 0; index < show.name.length() && folder.length() < 24; ++index) {
    char c = show.name[index];
    if (isalnum((unsigned char)c)) folder += c; else if (c == ' ' && folder.length() && folder[folder.length() - 1] != '-') folder += '-';
  }
  if (!folder.length()) folder = shortHashOf(show.feedUrl);
  return String(PODCASTS_FOLDER) + "/" + folder;
}
// What the feed says the episode is: its enclosure type, else the link's file
// extension. DeckOS only plays MP3 (AAC needs more memory than the Cardputer has).
enum EpisodeFormat { EPISODE_FORMAT_MP3, EPISODE_FORMAT_AAC, EPISODE_FORMAT_UNKNOWN };
EpisodeFormat episodeFormat(const PodcastEpisode& episode) {
  String type = episode.audioType; type.toLowerCase();
  if (type.indexOf("mpeg") >= 0 || type.indexOf("mp3") >= 0) return EPISODE_FORMAT_MP3;
  if (type.indexOf("mp4") >= 0 || type.indexOf("m4a") >= 0 || type.indexOf("aac") >= 0) return EPISODE_FORMAT_AAC;
  String path = episode.audioUrl; path.toLowerCase();
  int queryStart = path.indexOf('?'); if (queryStart >= 0) path = path.substring(0, queryStart);
  if (path.endsWith(".mp3")) return EPISODE_FORMAT_MP3;
  if (path.endsWith(".m4a") || path.endsWith(".aac") || path.endsWith(".mp4")) return EPISODE_FORMAT_AAC;
  return EPISODE_FORMAT_UNKNOWN;
}
const char* episodeFormatName(EpisodeFormat format) { return format == EPISODE_FORMAT_MP3 ? "MP3" : format == EPISODE_FORMAT_AAC ? "AAC" : "unknown (trying as MP3)"; }

String episodeFilePath(const PodcastShow& show, const PodcastEpisode& episode) { return showFolderName(show) + "/" + shortHashOf(episode.audioUrl) + ".mp3"; }

String episodeFeedCachePath(const PodcastShow& show) {
  return showFolderName(show) + "/feed-" + shortHashOf(show.feedUrl) + ".txt";
}

bool loadEpisodeFeedCache(const PodcastShow& show, std::vector<PodcastEpisode>& episodes) {
  String path = episodeFeedCachePath(show), backup = path + ".bak";
  if (!recoverSdReplacement(path.c_str(), backup.c_str())) return false;
  File file = SD.open(path, FILE_READ);
  if (!file || file.size() > MAX_EPISODES * 1700) return false;
  episodes.clear();
  while (file.available() && episodes.size() < MAX_EPISODES) {
    serviceBackgroundTasks();
    String line = file.readStringUntil('\n');
    int titleEnd = line.indexOf('\t');
    int dateEnd = line.indexOf('\t', titleEnd + 1);
    int typeEnd = line.indexOf('\t', dateEnd + 1);
    int durationEnd = line.indexOf('\t', typeEnd + 1);
    if (titleEnd < 1 || dateEnd < 0 || typeEnd < 0 || durationEnd < 0) continue;
    PodcastEpisode episode;
    episode.title = line.substring(0, titleEnd);
    episode.dateText = line.substring(titleEnd + 1, dateEnd);
    episode.audioType = line.substring(dateEnd + 1, typeEnd);
    episode.durationSeconds = line.substring(typeEnd + 1, durationEnd).toInt();
    episode.audioUrl = line.substring(durationEnd + 1);
    if (episode.audioUrl.startsWith("http") && episode.audioUrl.length() < AUDIO_SOURCE_CAPACITY) episodes.push_back(std::move(episode));
  }
  if (!episodes.empty()) logf(LEVEL_INFO, "PODCASTS", "loaded %u cached episodes", (unsigned)episodes.size());
  return !episodes.empty();
}

void saveEpisodeFeedCache(const PodcastShow& show, const std::vector<PodcastEpisode>& episodes) {
  if (!sdCardStillPresent() || !ensureFolderExists(showFolderName(show).c_str())) return;
  String path = episodeFeedCachePath(show), temporary = path + ".tmp", backup = path + ".bak";
  CardSave save(path, temporary, backup);
  if (!save) return;
  for (const auto& episode : episodes) {
    serviceBackgroundTasks();
    if (episode.audioUrl.indexOf('\t') >= 0 || episode.audioUrl.indexOf('\n') >= 0) continue;
    String title = episode.title;
    title.replace('\t', ' '); title.replace('\n', ' '); title.replace('\r', ' ');
    String line = title + '\t' + episode.dateText + '\t' + episode.audioType + '\t' + episode.durationSeconds + '\t' + episode.audioUrl + '\n';
    save.print(line);
  }
  if (!save.finish())
    logf(LEVEL_WARN, "PODCASTS", "couldn't update offline episode list");
}

// Listening position per episode, in its own settings area. 0xFFFFFFFF = finished.
static const uint32_t EPISODE_FINISHED = 0xFFFFFFFF;
uint32_t loadEpisodePosition(const PodcastEpisode& episode) {
  Preferences positions;
  positions.begin("dg_podpos", true);
  uint32_t seconds = positions.getULong(("p" + shortHashOf(episode.audioUrl)).c_str(), 0);
  positions.end();
  return seconds;
}
// Every episode ever played keeps a spot in the chip's settings memory, which is small and shared with all other settings: once
// it's full, no setting saves anymore. So below a reserve the finished episodes go, or all of them if none is finished.
static const size_t SETTINGS_ROOM_TO_KEEP = 126 + 60;   // 126 of the free ones are the chip's own spare page
void makeRoomForEpisodePosition(Preferences& positions) {
  size_t room = positions.freeEntries();
  if (!room || room >= SETTINGS_ROOM_TO_KEEP) return;   // 0: the chip couldn't say
  std::vector<String> finished;
  nvs_iterator_t entry = nullptr;
  for (esp_err_t more = nvs_entry_find(NVS_DEFAULT_PART_NAME, "dg_podpos", NVS_TYPE_U32, &entry); more == ESP_OK; more = nvs_entry_next(&entry)) {
    nvs_entry_info_t info;
    if (nvs_entry_info(entry, &info) == ESP_OK && positions.getULong(info.key, 0) == EPISODE_FINISHED) finished.push_back(info.key);
  }
  nvs_release_iterator(entry);
  for (const String& key : finished) positions.remove(key.c_str());
  if (finished.empty()) positions.clear();
  logf(LEVEL_INFO, "PODCASTS", "settings memory was filling up: forgot %s", finished.empty() ? "all listening positions" : "the finished episodes");
}
void saveEpisodePosition(const PodcastEpisode& episode, uint32_t seconds) {
  Preferences positions;
  positions.begin("dg_podpos", false);
  String key = "p" + shortHashOf(episode.audioUrl);
  if (!positions.isKey(key.c_str())) makeRoomForEpisodePosition(positions);
  positions.putULong(key.c_str(), seconds);
  positions.end();
}

// ---------------------------------------------------------------- reading a feed
// Feeds can be several MB, far more than the memory, so this reads the feed
// one character at a time and keeps only the newest episodes.
//
// Measured on the device (heap steps logged at DEBUG): the TLS connection takes ~61 KB; after it closes the free memory
// comes back but the biggest block stays split (103 KB before, 37-49 KB after). Reserving all episode text before the
// connection didn't change that (the allocator places it inside the big block anyway) and cost 19 KB, so only the reader's
// own working text gets its room once, up front (no growing and re-allocating per character), and episodes fill in place.
static const int EPISODE_TITLE_ROOM = 160, EPISODE_URL_ROOM = 480, EPISODE_DATE_ROOM = 12, EPISODE_TYPE_ROOM = 24;
class RssEpisodeReader {
public:
  std::vector<PodcastEpisode>& episodes;
  int count = 0;                       // slots filled so far
  explicit RssEpisodeReader(std::vector<PodcastEpisode>& target) : episodes(target) {
    episodes.resize(MAX_EPISODES);   // the slots themselves (no text yet: reserving room for all 20 cost 19 KB and didn't help)
    tagText.reserve(1540); cdataTail.reserve(4);
    titleText.reserve(304); dateText.reserve(64); durationText.reserve(24);
    current.title.reserve(EPISODE_TITLE_ROOM); current.audioUrl.reserve(EPISODE_URL_ROOM);
    current.dateText.reserve(EPISODE_DATE_ROOM); current.audioType.reserve(EPISODE_TYPE_ROOM);
  }
  bool done() const { return count >= MAX_EPISODES; }
  void finish() { episodes.resize(count); }   // the unused slots go (their memory is at the end, not in between)

  void feed(char c) {
    if (insideCdata) {
      // the last three characters, kept in place (no temporary Strings)
      if (cdataTail.length() >= 3) cdataTail.remove(0, 1);
      cdataTail += c;
      if (cdataTail == "]]>") { insideCdata = false; if (capture && capture->length() >= 2) capture->remove(capture->length() - 2); return; }
      if (capture && capture->length() < 300) *capture += c;
      return;
    }
    if (insideTag) {
      if (c == '>') { insideTag = false; handleTag(); return; }
      if (tagText.length() < 1536) tagText += c;
      if (tagText.length() == 8 && tagText == "![CDATA[") { insideTag = false; insideCdata = true; cdataTail = ""; }
      return;
    }
    if (c == '<') { insideTag = true; tagText = ""; return; }
    if (capture && capture->length() < 300) *capture += c;
  }

private:
  bool insideTag = false, insideCdata = false, insideItem = false;
  String tagText, cdataTail;
  String* capture = nullptr;
  PodcastEpisode current;
  String titleText, dateText, durationText;

  static String attributeValue(const String& tag, const char* name) {
    String key = String(name) + "=";
    int position = tag.indexOf(key);
    if (position < 0) return "";
    position += key.length();
    if (position >= (int)tag.length()) return "";
    char quote = tag[position];
    if (quote != '"' && quote != '\'') return "";
    int end = tag.indexOf(quote, position + 1);
    return end > position ? tag.substring(position + 1, end) : "";
  }

  // "01:02:03", "45:10", or plain seconds "3600"
  static uint32_t parseDuration(String text) {
    text.trim();
    uint32_t total = 0, part = 0;
    bool sawColon = false;
    for (size_t index = 0; index < text.length(); ++index) {
      char c = text[index];
      if (isdigit((unsigned char)c)) part = part * 10 + (c - '0');
      else if (c == ':') { total = total * 60 + part; part = 0; sawColon = true; }
      else break;
    }
    return sawColon ? total * 60 + part : part;
  }

  // "Wed, 26 Nov 2026 10:00:00 GMT" -> "Nov 26"
  static String shortDate(String text) {
    text.trim();
    int comma = text.indexOf(',');
    if (comma >= 0) text = text.substring(comma + 1);
    text.trim();
    int firstSpace = text.indexOf(' ');
    if (firstSpace < 0) return text;
    String day = text.substring(0, firstSpace);
    String month = text.substring(firstSpace + 1, firstSpace + 4);
    return month + " " + String(day.toInt());
  }

  void handleTag() {
    String tag = tagText;
    bool closing = tag.startsWith("/");
    String name = closing ? tag.substring(1) : tag;
    int space = name.indexOf(' ');
    if (space >= 0) name = name.substring(0, space);
    if (name.endsWith("/")) name.remove(name.length() - 1);
    if (name == "item") {
      if (!closing) {
        insideItem = true;
        current.title = ""; current.audioUrl = ""; current.dateText = ""; current.audioType = "";
        current.durationSeconds = 0; current.sizeBytes = 0;
        titleText = ""; dateText = ""; durationText = ""; capture = nullptr;
      } else {
        insideItem = false; capture = nullptr;
        if (current.audioUrl.length() && !done()) {
          PodcastEpisode& slot = episodes[count++];
          slot.title = toScreenText(decodeXmlEntities(titleText)); slot.title.trim();
          slot.dateText = shortDate(dateText);
          slot.durationSeconds = parseDuration(durationText);
          slot.audioUrl = current.audioUrl; slot.audioType = current.audioType; slot.sizeBytes = current.sizeBytes;
        }
      }
      return;
    }
    if (!insideItem) return;
    if (name == "title")           { capture = closing ? nullptr : &titleText; if (!closing) titleText = ""; }
    else if (name == "pubDate")    { capture = closing ? nullptr : &dateText; if (!closing) dateText = ""; }
    else if (name == "itunes:duration") { capture = closing ? nullptr : &durationText; if (!closing) durationText = ""; }
    else if (name == "enclosure" && !closing) {
      String type = attributeValue(tag, "type");
      String link = decodeXmlEntities(attributeValue(tag, "url"));
      bool looksLikeAudio = !type.length() || type.startsWith("audio");
      if (looksLikeAudio && link.length() && !current.audioUrl.length()) {
        current.audioUrl = link;
        current.audioType = type;   // e.g. "audio/mpeg" (MP3) or "audio/x-m4a" (AAC, which DeckOS can't play)
        current.sizeBytes = attributeValue(tag, "length").toInt();
      }
    } else if (!closing && capture) {
      // a tag inside the title, like <b>, ends nothing; keep capturing
    }
  }
};

bool loadEpisodes(const PodcastShow& show, std::vector<PodcastEpisode>& episodes, String& errorText) {
  episodes.clear();
  auto heapStep = [](const char* step) {
    logf(LEVEL_DEBUG, "PODCASTS", "heap %s: %luK free, biggest %luK", step, (unsigned long)(ESP.getFreeHeap() / 1024),
         (unsigned long)(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) / 1024));
  };
  heapStep("before feed");
  RssEpisodeReader reader(episodes);   // all its memory BEFORE the connection's (see RssEpisodeReader)
  heapStep("slots reserved");
  WebFetch fetch;
  logf(LEVEL_INFO, "PODCASTS", "feed %s: %s", show.name.c_str(), WebsiteName(show.feedUrl).text);
  bool opened = fetch.open(show.feedUrl, 15000);
  heapStep("connected");
  if (!opened) {
    errorText = fetch.errorText;
    logf(LEVEL_ERROR, "PODCASTS", "feed didn't open: %s", errorText.c_str());
    episodes.clear();
    return false;
  }
  Stream* stream = fetch.stream();
  uint8_t chunk[512];
  int32_t remaining = fetch.contentLength;
  uint32_t lastDataMs = millis();
  uint32_t bytesRead = 0;
  while (!reader.done()) {
    serviceBackgroundTasks();
    int available = stream->available();
    if (available > 0) {
      int count = stream->readBytes(chunk, min(available, (int)sizeof(chunk)));
      for (int index = 0; index < count && !reader.done(); ++index) reader.feed((char)chunk[index]);
      bytesRead += count;
      lastDataMs = millis();
      if (remaining > 0) { remaining -= count; if (remaining <= 0) break; }
      // keep the screen alive on big feeds
      if ((bytesRead & 0x3FFF) < (uint32_t)count) {
        clearScreen(); drawStatusBar("PODCASTS");
        drawMessagePanel("READING FEED", show.name, String(bytesRead / 1024) + " KB, " + String(reader.count) + " episodes", false);
        presentFrame();
      }
    } else {
      if (!fetch.stillConnected()) break;
      if (millis() - lastDataMs > 10000) break;
      delay(5);
    }
    M5Cardputer.update();
  }
  heapStep("feed read");
  fetch.close();
  heapStep("connection closed");
  reader.finish();
  heapStep("slots trimmed");
  if (episodes.empty()) {
    errorText = bytesRead ? "No episodes found in the feed" : "The feed came back empty";
    logf(LEVEL_ERROR, "PODCASTS", "%s (%lu bytes read, content length %ld)", errorText.c_str(), (unsigned long)bytesRead, (long)fetch.contentLength);
    return false;
  }
  logf(LEVEL_INFO, "PODCASTS", "%u episodes from %lu bytes%s", (unsigned)episodes.size(), (unsigned long)bytesRead,
       remaining > 0 ? " (feed cut off before its end)" : "");
  queueMemoryLine();
  return true;
}

// ---------------------------------------------------------------- search (Apple's podcast directory)
// The reply is JSON, read as it arrives: pick out "collectionName" and "feedUrl".
bool searchPodcasts(const String& searchText, std::vector<PodcastShow>& results, String& errorText) {
  results.clear();
  WebFetch fetch;
  String url = "https://itunes.apple.com/search?media=podcast&entity=podcast&limit=12&term=" + urlEncode(searchText);
  if (!fetch.open(url, 12000)) { errorText = fetch.errorText; return false; }
  Stream* stream = fetch.stream();
  const String nameKey = "\"collectionName\":\"", feedKey = "\"feedUrl\":\"";
  String recent;            // the last few characters, to spot the keys
  String* capture = nullptr;
  String nameText, feedText;
  bool escaped = false;
  uint32_t lastDataMs = millis();
  for (;;) {
    serviceBackgroundTasks();
    int value = stream->available() ? stream->read() : -1;
    if (value < 0) {
      if (!fetch.stillConnected() || millis() - lastDataMs > 8000) break;
      delay(3);
      continue;
    }
    lastDataMs = millis();
    char c = (char)value;
    if (capture) {
      if (escaped) { escaped = false; if (c == 'n') *capture += ' '; else if (c != 'u') *capture += c; continue; }
      if (c == '\\') { escaped = true; continue; }
      if (c == '"') {
        if (capture == &feedText && nameText.length()) results.push_back({ toScreenText(nameText), feedText });
        capture = nullptr;
        continue;
      }
      if (capture->length() < 200) *capture += c;
      continue;
    }
    recent += c;
    if (recent.length() > 20) recent.remove(0, recent.length() - 20);
    if (recent.endsWith(nameKey)) { nameText = ""; capture = &nameText; recent = ""; }
    else if (recent.endsWith(feedKey)) { feedText = ""; capture = &feedText; recent = ""; }
  }
  fetch.close();
  if (results.empty()) { errorText = "Nothing found for \"" + searchText + "\""; return false; }
  return true;
}

// ---------------------------------------------------------------- downloading an episode
bool downloadEpisode(const PodcastShow& show, const PodcastEpisode& episode, String& errorText) {
  constexpr uint32_t downloadSdClock = 12000000, recoverySdClock = 8000000;
  LongTaskGuard keepAwakeWhileDownloading;
  if (audioEngineRunning()) { errorText = "Previous audio is closing"; return false; }
  if ((!sdCardMounted || sdCardFrequency > downloadSdClock) && !mountSdCard(downloadSdClock)) {
    errorText = lastSdError;
    return false;
  }
  if (!ensureFolderExists(showFolderName(show).c_str())) { errorText = lastSdError; return false; }
  String finalPath = episodeFilePath(show, episode);
  String partialPath = finalPath + ".part";
  String diskPath = String(SD.mountpoint()) + partialPath;
  WebFetch fetch;
  logf(LEVEL_INFO, "PODCASTS", "download from %s -> %s", WebsiteName(episode.audioUrl).text, finalPath.c_str());
  if (!fetch.open(episode.audioUrl, 15000)) { errorText = fetch.errorText; logf(LEVEL_ERROR, "PODCASTS", "download didn't open: %s", errorText.c_str()); return false; }
  if (fetch.contentType.startsWith("text/") || fetch.contentType.startsWith("application/json")) {
    errorText = "The link returned a web page";
    logf(LEVEL_ERROR, "PODCASTS", "download returned %s", fetch.contentType.c_str());
    return false;
  }
  int output = open(diskPath.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0666);
  if (output < 0) { errorText = "Can't write to the SD card"; logf(LEVEL_ERROR, "PODCASTS", "can't create %s (errno %d)", partialPath.c_str(), errno); return false; }
  int32_t responseBytes = fetch.contentLength;
  String downloadUrl = std::move(fetch.finalUrl);
  String validator = std::move(fetch.rangeValidator);
  int32_t totalBytes = responseBytes > 0 ? responseBytes : (int32_t)episode.sizeBytes;
  uint8_t* buffer = (uint8_t*)malloc(4096);
  if (!buffer) {
    close(output); SD.remove(partialPath); errorText = "Out of memory";
    logf(LEVEL_ERROR, "PODCASTS", "no 4 KB download buffer (%luK free, biggest block %luK)", (unsigned long)(ESP.getFreeHeap() / 1024),
         (unsigned long)(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) / 1024));
    return false;
  }
  Stream* stream = fetch.stream();
  uint32_t writtenBytes = 0, startedMs = millis(), lastDataMs = millis(), lastDrawMs = 0;
  int reconnects = 0, storageRetries = 0;
  bool cancelled = false, writeFailed = false;
  auto reconnectDownload = [&]() {
    while (responseBytes > 0 && writtenBytes < (uint32_t)responseBytes && reconnects < 4) {
      ++reconnects;
      logf(LEVEL_WARN, "PODCASTS", "download reconnect %d from byte %lu", reconnects, (unsigned long)writtenBytes);
      if (fetch.open(downloadUrl, 15000, writtenBytes, validator.c_str()) &&
          fetch.finalUrl == downloadUrl && fetch.statusCode == 206 &&
          fetch.rangeStart == writtenBytes && fetch.rangeTotal == (uint32_t)responseBytes &&
          fetch.contentLength == responseBytes - (int32_t)writtenBytes) {
        stream = fetch.stream();
        lastDataMs = millis();
        return true;
      }
      M5Cardputer.update();
      if (readNavigationKey().back) { cancelled = true; break; }
    }
    errorText = "Download cut off";
    return false;
  };
  for (;;) {
    M5Cardputer.update();
    KeyPress press = readNavigationKey();
    if (press.any && press.back) { cancelled = true; break; }
    int available = stream->available();
    if (available > 0) {
      int count = stream->readBytes(buffer, min(available, 4096));
      size_t written = 0;
      bool restartAtDiskSize = false;
      while (written < (size_t)count) {
        ssize_t result = write(output, buffer + written, count - written);
        if (result > 0) { written += result; continue; }
        int failure = result < 0 ? errno : ENOSPC;
        logf(LEVEL_WARN, "PODCASTS", "SD write stopped at %lu bytes (errno %d)", (unsigned long)(writtenBytes + written), failure);
        if (failure == ENOSPC || storageRetries >= 4) break;
        ++storageRetries;
        // A disk error can leave the open FAT file in an error state. Reopen and trust the size on the card.
        close(output);
        output = -1;
        if (!mountSdCard(recoverySdClock)) break;
        output = open(diskPath.c_str(), O_WRONLY);
        struct stat saved{};
        if (output < 0 || fstat(output, &saved) != 0 || saved.st_size < 0) break;
        if ((uint32_t)saved.st_size < writtenBytes) {
          writtenBytes = saved.st_size;
          restartAtDiskSize = lseek(output, writtenBytes, SEEK_SET) == (off_t)writtenBytes;
          break;
        }
        written = min(written, (size_t)((uint32_t)saved.st_size - writtenBytes));
        if (lseek(output, writtenBytes + written, SEEK_SET) != (off_t)(writtenBytes + written)) break;
        logf(LEVEL_INFO, "PODCASTS", "reopened download at %lu bytes with 8 MHz SD clock", (unsigned long)(writtenBytes + written));
      }
      if (restartAtDiskSize) {
        if (reconnectDownload()) continue;
        break;
      }
      if (count > 0 && written != (size_t)count) {
        writeFailed = true;
        logf(LEVEL_ERROR, "PODCASTS", "SD write failed at %lu bytes (%u of %d; %luK free, biggest %luK, card %s)", (unsigned long)writtenBytes,
             (unsigned)written, count, (unsigned long)(ESP.getFreeHeap() / 1024), (unsigned long)(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) / 1024),
             sdCardStillPresent() ? "present" : "gone");
        break;
      }
      writtenBytes += count;
      lastDataMs = millis();
      if (responseBytes > 0 && (int32_t)writtenBytes >= responseBytes) break;
    } else {
      if (!fetch.stillConnected() || millis() - lastDataMs > 15000) {
        if (responseBytes <= 0 && !fetch.stillConnected()) break;
        if (!reconnectDownload()) break;
      }
      delay(2);
    }
    if (millis() - lastDrawMs > 250) {
      lastDrawMs = millis();
      clearScreen();
      drawStatusBar("DOWNLOADING");
      screenCanvas.setFont(FONT_BODY);
      screenCanvas.setTextDatum(top_left);
      screenCanvas.setTextColor(theme.normal);
      screenCanvas.drawString(fitTextToWidth(episode.title, SCREEN_WIDTH - 12), 6, 24);
      screenCanvas.setTextColor(theme.info);
      screenCanvas.drawString(fitTextToWidth(show.name, SCREEN_WIDTH - 12), 6, 40);
      int barX = 6, barY = 62, barWidth = SCREEN_WIDTH - 12;
      screenCanvas.drawRect(barX, barY, barWidth, 12, theme.dim);
      if (totalBytes > 0) screenCanvas.fillRect(barX + 2, barY + 2, (int)((uint64_t)(barWidth - 4) * min<uint32_t>(writtenBytes, totalBytes) / totalBytes), 8, theme.bright);
      else screenCanvas.fillRect(barX + 2 + (millis() / 8) % (barWidth - 24), barY + 2, 20, 8, theme.bright);   // unknown size: sliding block
      uint32_t elapsedMs = max<uint32_t>(1, millis() - startedMs);
      uint32_t kilobytesPerSecond = writtenBytes / elapsedMs;   // bytes per ms = KB per s (close enough)
      char line[64];
      if (totalBytes > 0) snprintf(line, sizeof(line), "%.1f of %.1f MB   %lu KB/s", writtenBytes / 1048576.0f, totalBytes / 1048576.0f, (unsigned long)kilobytesPerSecond);
      else snprintf(line, sizeof(line), "%.1f MB   %lu KB/s", writtenBytes / 1048576.0f, (unsigned long)kilobytesPerSecond);
      screenCanvas.setTextColor(theme.accent);
      screenCanvas.drawString(line, 6, 80);
      drawHintBar("DEL cancel");
      presentFrame();
    }
  }
  free(buffer);
  if (output >= 0) {
    if (!cancelled && !writeFailed && !errorText.length()) {
      struct stat saved{};
      writeFailed = fsync(output) != 0 || fstat(output, &saved) != 0 || saved.st_size != (off_t)writtenBytes;
    }
    if (close(output) != 0 && !cancelled) writeFailed = true;
  } else writeFailed = true;
  fetch.close();
  bool complete = !cancelled && !writeFailed && !errorText.length() && writtenBytes > 0 &&
                  (responseBytes <= 0 || (int32_t)writtenBytes == responseBytes);
  if (!complete) {
    SD.remove(partialPath);
    if (cancelled) errorText = "Cancelled";
    else if (writeFailed) errorText = "Couldn't finish writing to SD";
    else if (!errorText.length()) errorText = "Download cut off";
    logf(cancelled ? LEVEL_INFO : LEVEL_ERROR, "PODCASTS", "download failed: %s (%lu of %ld bytes in %lu s)", errorText.c_str(),
         (unsigned long)writtenBytes, (long)totalBytes, (unsigned long)((millis() - startedMs) / 1000));
    return false;
  }
  String backupPath = finalPath + ".bak";
  if (!recoverSdReplacement(finalPath.c_str(), backupPath.c_str()) ||
      !installSdReplacement(finalPath.c_str(), partialPath.c_str(), backupPath.c_str(), true)) {
    errorText = "Couldn't rename the finished file";
    logf(LEVEL_ERROR, "PODCASTS", "rename %s -> %s failed", partialPath.c_str(), finalPath.c_str());
    return false;
  }
  logf(LEVEL_INFO, "PODCASTS", "downloaded %lu bytes in %lu s", (unsigned long)writtenBytes, (unsigned long)((millis() - startedMs) / 1000));
  return true;
}

// ---------------------------------------------------------------- screens
void showPodcastMessage(const char* title, const String& lineOne, const String& lineTwo, bool isWarning) {
  for (;;) {
    M5Cardputer.update();
    clearScreen(); drawStatusBar("PODCASTS"); drawMessagePanel(title, lineOne, lineTwo, isWarning); presentFrame();
    if (readNavigationKey().any) return;
    waitForNextFrame();   // paces to ~25 ms a frame instead of a fixed delay after it
  }
}

void showPodcastBusy(const String& lineOne, const String& lineTwo) {
  clearScreen(); drawStatusBar("PODCASTS"); drawMessagePanel("ONE MOMENT", lineOne, lineTwo, false); presentFrame();
}

// Generic scrolling list: returns the chosen index, or -1 for back.
// extraKeys gets every key press first; return true to leave the list (index in chosenIndex).
template <typename RowDrawer, typename KeyHandler>
int runScrollingList(const char* title, int itemCount, int& selectedIndex, const char* hintText,
                     RowDrawer drawRow, KeyHandler handleKey, const char* secondHint = nullptr, bool wrapAround = false) {
  const int rowHeight = 15, visibleRows = 7;
  int firstVisibleIndex = max(0, selectedIndex - visibleRows + 1);
  for (;;) {
    M5Cardputer.update();
    serviceNetwork();
    KeyPress press = readNavigationKey();
    if (press.any) {
      int result = -2;
      if (handleKey(press, selectedIndex, result)) return result;
      if (press.back) return -1;
      selectedIndex = stepListSelection(selectedIndex, itemCount, press, wrapAround);
      if (press.left) selectedIndex = max(0, selectedIndex - visibleRows);
      if (press.right && itemCount) selectedIndex = min(itemCount - 1, selectedIndex + visibleRows);
      if (press.enter && itemCount) return selectedIndex;
    }
    if (selectedIndex < firstVisibleIndex) firstVisibleIndex = selectedIndex;
    if (selectedIndex >= firstVisibleIndex + visibleRows) firstVisibleIndex = selectedIndex - visibleRows + 1;
    clearScreen();
    drawStatusBar(title);
    int listTop = STATUS_BAR_HEIGHT + 1;
    if (itemCount && selectedIndex >= firstVisibleIndex) beginListRows(listTop, rowHeight, selectedIndex - firstVisibleIndex);
    for (int row = 0; row < visibleRows && firstVisibleIndex + row < itemCount; ++row) {
      int index = firstVisibleIndex + row;
      drawRow(index, listTop + row * rowHeight, rowHeight, index == selectedIndex);
    }
    if (itemCount > visibleRows) {
      int trackHeight = visibleRows * rowHeight;
      int thumbHeight = max(6, trackHeight * visibleRows / itemCount);
      int thumbTop = listTop + (trackHeight - thumbHeight) * firstVisibleIndex / max(1, itemCount - visibleRows);
      screenCanvas.drawFastVLine(SCREEN_WIDTH - 3, listTop, trackHeight, theme.dark);
      screenCanvas.fillRect(SCREEN_WIDTH - 4, thumbTop, 3, thumbHeight, theme.dim);
    }
    if (secondHint) drawHintBarPages(hintText, secondHint);
    else drawHintBar(hintText);
    presentFrame();
    waitForNextFrame();   // paces to ~25 ms a frame instead of a fixed delay after it
  }
}

// ---------------------------------------------------------------- playing in the background
// Back from the player leaves the episode playing (Settings > BACKGROUND PLAY), like the radio. Only a small state stays in memory.
// Opening Podcasts again goes straight back to the player without restarting the sound.
struct PodcastBackgroundState {
  PodcastEpisode episode;
  String showName, source;
  bool isLocal = false, attachedToPlayer = false;
  uint32_t lastSaveMs = 0;
};
PodcastBackgroundState* podcastBackground = nullptr;
bool podcastLeaveAppRequested = false;   // the episode list and the show list close themselves after a background hand-off

void saveBackgroundPodcastPosition(bool finished) {
  if (!podcastBackground) return;
  uint32_t played = audioCurrentSeconds, total = audioDurationSeconds;
  bool nearEnd = finished || (total > 60 && played + 30 >= total);
  if (nearEnd) saveEpisodePosition(podcastBackground->episode, EPISODE_FINISHED);
  else if (played > 10) saveEpisodePosition(podcastBackground->episode, played);
  podcastBackground->lastSaveMs = millis();
}

void stopBackgroundPodcast() {
  if (!podcastBackground) return;
  saveBackgroundPodcastPosition(audioFinished && !audioCutOff);
  delete podcastBackground;
  podcastBackground = nullptr;
  backgroundRadioLabel[0] = 0;
  stopAudioEngine();
  logf(LEVEL_INFO, "PODCASTS", "background episode stopped (%s)", memorySnapshot().c_str());
}

// Called from every screen's frame (the same hook as the background radio).
void serviceBackgroundPodcast() {
  if (!podcastBackground || podcastBackground->attachedToPlayer) return;
  if (audioFinished || audioConnectFailed || (!podcastBackground->isLocal && WiFi.status() != WL_CONNECTED)) { stopBackgroundPodcast(); return; }
  if (audioIsPlaying() && millis() - podcastBackground->lastSaveMs > 15000) saveBackgroundPodcastPosition(false);
}

void playEpisode(const PodcastShow& show, const PodcastEpisode& episode) {
  if (podcastBackground) stopBackgroundPodcast();
  if (radioInBackground) stopBackgroundRadio();
  String localPath = episodeFilePath(show, episode);
  bool isLocal = SD.exists(localPath);
  if (!isLocal && WiFi.status() != WL_CONNECTED && !waitForWifi("PODCASTS", 10000)) { showPodcastMessage("NO WI-FI", "Streaming needs Wi-Fi.", "Download episodes to play offline", true); return; }
  EpisodeFormat format = episodeFormat(episode);
  // A file on the card says what it really is in its first bytes (older DeckOS
  // saved every download as .mp3, AAC ones too): "ftyp" at byte 4 = MP4/M4A (AAC),
  // "ID3" or an 0xFFEx sync word = MP3.
  if (isLocal) {
    File episodeFile = SD.open(localPath, FILE_READ);
    uint8_t firstBytes[12] = { 0 };
    int bytesRead = episodeFile ? episodeFile.read(firstBytes, sizeof(firstBytes)) : 0;
    if (episodeFile) episodeFile.close();
    if (bytesRead >= 8 && !memcmp(firstBytes + 4, "ftyp", 4)) format = EPISODE_FORMAT_AAC;
    else if (bytesRead >= 3 && (!memcmp(firstBytes, "ID3", 3) || (firstBytes[0] == 0xFF && (firstBytes[1] & 0xE0) == 0xE0))) format = EPISODE_FORMAT_MP3;
    logf(LEVEL_DEBUG, "PODCASTS", "file starts %02X %02X %02X %02X %02X %02X %02X %02X", firstBytes[0], firstBytes[1], firstBytes[2], firstBytes[3],
         firstBytes[4], firstBytes[5], firstBytes[6], firstBytes[7]);
    if (bytesRead <= 0) {
      logf(LEVEL_ERROR, "PODCASTS", "can't read %s", localPath.c_str());
      showPodcastMessage("CAN'T READ EPISODE", "Check the card or download again", "", true);
      return;
    }
  }
  logf(LEVEL_INFO, "PODCASTS", "episode format: %s (feed type \"%s\")", episodeFormatName(format), episode.audioType.c_str());
  if (format == EPISODE_FORMAT_AAC) {
    logf(LEVEL_WARN, "PODCASTS", "not playing: AAC episode from %s", WebsiteName(episode.audioUrl).text);
    showPodcastMessage("CAN'T PLAY", "This episode is AAC - DeckOS plays MP3 only", isLocal ? "X in the list deletes the file" : "Any key: back", true);
    return;
  }
  if (!startAudioEngine()) { showPodcastMessage("AUDIO ERROR", audioEngineRunning() ? "Previous audio is closing" : "Not enough memory to play", "", true); return; }
  uint32_t savedPosition = loadEpisodePosition(episode);
  logf(LEVEL_INFO, "PODCASTS", "play %s from %s, saved position %s", episode.title.c_str(), isLocal ? localPath.c_str() : WebsiteName(episode.audioUrl).text,
       savedPosition == EPISODE_FINISHED ? "finished" : String(savedPosition).c_str());
  MediaPlayerOptions options;
  options.cassetteView = true;
  options.keepPlayingOnBack = backgroundRadioEnabled;
  options.statusTitle = "PODCASTS";
  options.headline = episode.title;
  options.subline = show.name + (isLocal ? "  (on SD card)" : "  (streaming)");
  options.source = isLocal ? localPath : episode.audioUrl;
  options.sourceIsFile = isLocal;
  options.resumeSeconds = (savedPosition != EPISODE_FINISHED && savedPosition > 10) ? savedPosition - 5 : 0;
  options.savePosition = [&](uint32_t playedSeconds, uint32_t totalSeconds) {
    bool nearEnd = totalSeconds > 60 && playedSeconds + 30 >= totalSeconds;
    if (playedSeconds >= savedPosition || savedPosition == EPISODE_FINISHED || nearEnd)
      saveEpisodePosition(episode, nearEnd ? EPISODE_FINISHED : playedSeconds);
  };
  MediaPlayerExit leftHow = runMediaPlayer(options);
  if (leftHow == PLAYER_BACKGROUND) {
    podcastBackground = new (std::nothrow) PodcastBackgroundState();
    if (podcastBackground) {
      podcastBackground->episode = episode; podcastBackground->showName = show.name; podcastBackground->source = options.source;
      podcastBackground->isLocal = isLocal; podcastBackground->lastSaveMs = millis();
      snprintf(backgroundRadioLabel, sizeof(backgroundRadioLabel), "P %.5s", show.name.c_str());
      podcastLeaveAppRequested = true;
      logf(LEVEL_INFO, "PODCASTS", "playing in the background (%s)", memorySnapshot().c_str());
      return;
    }
  }
  stopAudioEngine();
}

// Opening Podcasts while an episode plays in the background: the player again, the sound untouched.
void returnToBackgroundPodcast() {
  PodcastBackgroundState* state = podcastBackground;
  state->attachedToPlayer = true;
  backgroundRadioLabel[0] = 0;
  MediaPlayerOptions options;
  options.cassetteView = true;
  options.keepPlayingOnBack = true;
  options.attachToRunningAudio = true;
  options.statusTitle = "PODCASTS";
  options.headline = state->episode.title;
  options.subline = state->showName + (state->isLocal ? "  (on SD card)" : "  (streaming)");
  options.source = state->source;
  options.sourceIsFile = state->isLocal;
  options.savePosition = [state](uint32_t playedSeconds, uint32_t totalSeconds) {
    bool nearEnd = totalSeconds > 60 && playedSeconds + 30 >= totalSeconds;
    saveEpisodePosition(state->episode, nearEnd ? EPISODE_FINISHED : playedSeconds);
  };
  MediaPlayerExit leftHow = runMediaPlayer(options);
  if (leftHow == PLAYER_BACKGROUND) {
    state->attachedToPlayer = false;
    state->lastSaveMs = millis();
    snprintf(backgroundRadioLabel, sizeof(backgroundRadioLabel), "P %.5s", state->showName.c_str());
    podcastLeaveAppRequested = true;
    return;
  }
  delete state;
  podcastBackground = nullptr;
  stopAudioEngine();
}

void runEpisodeList(const PodcastShow& show) {
  static String lastShowKey, lastEpisodeKey;
  std::vector<PodcastEpisode> episodes;
  bool cached = WiFi.status() != WL_CONNECTED && loadEpisodeFeedCache(show, episodes);
  if (!cached) {
    if (WiFi.status() != WL_CONNECTED && !waitForWifi("PODCASTS", 10000)) {
      showPodcastMessage("NO WI-FI", "Loading episodes needs Wi-Fi.", "SETTINGS > CONNECTIVITY", true);
      return;
    }
    String errorText;
    showPodcastBusy("Reading " + show.name, "");
    if (loadEpisodes(show, episodes, errorText)) saveEpisodeFeedCache(show, episodes);
    else if (!loadEpisodeFeedCache(show, episodes)) {
      showPodcastMessage("FEED PROBLEM", errorText, "Any key: back", true);
      return;
    }
  }

  // which episodes are on the card / started / finished
  std::vector<uint8_t> downloaded(episodes.size(), 0);
  std::vector<uint32_t> positions(episodes.size(), 0);
  auto refreshMarks = [&]() {
    for (size_t index = 0; index < episodes.size(); ++index) {
      downloaded[index] = SD.exists(episodeFilePath(show, episodes[index])) ? 1 : 0;
      positions[index] = loadEpisodePosition(episodes[index]);
    }
  };
  refreshMarks();
  int selectedIndex = 0;
  String showKey = shortHashOf(show.feedUrl);
  if (showKey == lastShowKey) {
    for (size_t index = 0; index < episodes.size(); ++index) {
      if (shortHashOf(episodes[index].audioUrl) == lastEpisodeKey) { selectedIndex = index; break; }
    }
  }
  for (;;) {
    int chosen = runScrollingList(show.name.c_str(), episodes.size(), selectedIndex, "OK play  D download  DEL back",
      [&](int index, int rowY, int rowHeight, bool selected) {
        const PodcastEpisode& episode = episodes[index];
        bool finished = positions[index] == EPISODE_FINISHED;
        String rightText = episode.dateText;
        if (finished) rightText = "PLAYED";
        else if (positions[index] > 30 && episode.durationSeconds) rightText = "-" + formatPlayerTime(episode.durationSeconds > positions[index] ? episode.durationSeconds - positions[index] : 0);   // what's left, like in the player
        drawListRow(rowY, rowHeight, selected, episode.title, rightText, finished ? theme.dim : theme.normal, positions[index] > 30 && !finished ? theme.accent : theme.info, 62);
        if (downloaded[index]) screenCanvas.fillRect(3, rowY + 3, 2, rowHeight - 7, selected ? theme.selectText : theme.good);   // green tick = on the SD card
      },
      [&](KeyPress& press, int& index, int& result) -> bool {
        if (!episodes.size()) return false;
        char key = press.typedCharacter;
        if (key == 'd' || key == 'D') {
          if (downloaded[index]) {
            showPodcastMessage("ON SD CARD", "Enter plays the download", "", false);
            return false;
          }
          if (!requireSdCard("PODCASTS")) return false;
          if (WiFi.status() != WL_CONNECTED && !waitForWifi("PODCASTS", 10000)) {
            showPodcastMessage("NO WI-FI", "Downloads need Wi-Fi", "", true);
            return false;
          }
          if (episodeFormat(episodes[index]) == EPISODE_FORMAT_AAC) {
            logf(LEVEL_WARN, "PODCASTS", "not downloading: AAC episode from %s", WebsiteName(episodes[index].audioUrl).text);
            showPodcastMessage("CAN'T DOWNLOAD", "This episode is AAC - DeckOS plays MP3 only", "Any key: back", true);
            return false;
          }
          String downloadError;
          if (!downloadEpisode(show, episodes[index], downloadError) && downloadError != "Cancelled") showPodcastMessage("DOWNLOAD FAILED", downloadError, "Any key: back", true);
          refreshMarks();
        }
        if ((key == 'x' || key == 'X') && downloaded[index]) {
          if (askYesNo("PODCASTS", "Delete this episode from the SD card?") && !SD.remove(episodeFilePath(show, episodes[index])))
            showPodcastMessage("DELETE FAILED", "Check the SD card", "", true);
          refreshMarks();
        }
        if (key == 'm' || key == 'M') {
          saveEpisodePosition(episodes[index], positions[index] == EPISODE_FINISHED ? 0 : EPISODE_FINISHED);
          refreshMarks();
        }
        return false;
      }, "M mark played  X delete  DEL back");
    if (chosen < 0) {
      lastShowKey = showKey;
      lastEpisodeKey = episodes.empty() ? String() : shortHashOf(episodes[selectedIndex].audioUrl);
      return;
    }
    // While an episode plays, the list (20 episodes of text, ~12 KB) is put away: on the device the Podcasts screen
    // otherwise left 15 KB free after the https connection and the speaker couldn't get its DMA memory. It comes back
    // from the SD cache (saved when the feed was read) afterwards.
    PodcastEpisode chosenEpisode = episodes[chosen];
    episodes.clear(); episodes.shrink_to_fit();
    playEpisode(show, chosenEpisode);
    if (podcastLeaveAppRequested) return;   // it plays in the background: leave, so the feed never competes with its memory
    if (!loadEpisodeFeedCache(show, episodes)) {
      String errorText;
      showPodcastBusy("Reading " + show.name, "");
      if (!loadEpisodes(show, episodes, errorText)) { showPodcastMessage("FEED PROBLEM", errorText, "Any key: back", true); return; }
    }
    downloaded.assign(episodes.size(), 0);
    positions.assign(episodes.size(), 0);
    if (selectedIndex >= (int)episodes.size()) selectedIndex = max(0, (int)episodes.size() - 1);
    if (episodes.empty()) return;
    refreshMarks();
  }
}

void runPodcastSearch() {
  String searchText = "";
  if (!promptForText("PODCASTS", "Search for a podcast:", searchText, 40, false)) return;
  searchText.trim();
  if (!searchText.length()) return;
  if (WiFi.status() != WL_CONNECTED && !waitForWifi("PODCASTS", 10000)) { showPodcastMessage("NO WI-FI", "Search needs Wi-Fi.", "", true); return; }
  showPodcastBusy("Searching for", "\"" + searchText + "\"");
  std::vector<PodcastShow> results;
  String errorText;
  if (!searchPodcasts(searchText, results, errorText)) { showPodcastMessage("SEARCH", errorText, "Any key: back", true); return; }
  int selectedIndex = 0;
  int chosen = runScrollingList("SEARCH RESULTS", results.size(), selectedIndex, "OK add this show  DEL back",
    [&](int index, int rowY, int rowHeight, bool selected) {
      bool alreadyAdded = false;
      for (auto& show : podcastShows) if (show.feedUrl == results[index].feedUrl) alreadyAdded = true;
      drawListRow(rowY, rowHeight, selected, results[index].name, alreadyAdded ? "ADDED" : "", theme.normal, theme.good, 40);
    },
    [&](KeyPress&, int&, int&) -> bool { return false; });
  if (chosen < 0) return;
  if (!requireSdCard("PODCASTS")) return;
  if (!addPodcastShow(results[chosen])) { showPodcastMessage("SD CARD", "Couldn't save podcasts.txt", "", true); return; }
  runEpisodeList(results[chosen]);
}

void runPodcastsApp() {
  podcastLeaveAppRequested = false;
  if (podcastBackground) { returnToBackgroundPodcast(); if (podcastLeaveAppRequested) { podcastLeaveAppRequested = false; return; } }
  if (!requireSdCard("PODCASTS")) return;
  static String lastSelectedShow;
  loadPodcastShows();
  int selectedIndex = 0;
  for (size_t index = 0; index < podcastShows.size(); ++index) {
    if (shortHashOf(podcastShows[index].feedUrl) == lastSelectedShow) { selectedIndex = index; break; }
  }
  for (;;) {
    if (podcastLeaveAppRequested) { podcastLeaveAppRequested = false; return; }   // an episode went to the background (also from the search)
    if (podcastShows.empty()) {
      clearScreen(); drawStatusBar("PODCASTS");
      drawMessagePanel("NO SHOWS YET", "Press S to search for one", "or edit podcasts.txt", false);
      drawHintBar("S search  DEL back");
      presentFrame();
      M5Cardputer.update();
      KeyPress press = readNavigationKey();
      if (press.any) {
        if (press.back) return;
        if (press.typedCharacter == 's' || press.typedCharacter == 'S') runPodcastSearch();
      }
      waitForNextFrame();   // paces to ~25 ms a frame instead of a fixed delay after it
      continue;
    }
    bool wantsSearch = false;
    int chosen = runScrollingList("PODCASTS", podcastShows.size(), selectedIndex, "OK open  S search  X remove  DEL back",
      [&](int index, int rowY, int rowHeight, bool selected) {
        drawListRow(rowY, rowHeight, selected, podcastShows[index].name, "", theme.normal, theme.info, 0);
      },
      [&](KeyPress& press, int& index, int& result) -> bool {
        char key = press.typedCharacter;
        if (key == 's' || key == 'S') { wantsSearch = true; result = -3; return true; }
        if ((key == 'x' || key == 'X') && podcastShows.size()) {
          if (askYesNo("PODCASTS", "Remove " + podcastShows[index].name + "?")) {
            if (!removePodcastShow(index)) showPodcastMessage("SD CARD", "Couldn't save podcasts.txt", "", true);
            if (index >= (int)podcastShows.size()) index = max(0, (int)podcastShows.size() - 1);
            result = -3; return true;   // redraw the list with the new count
          }
        }
        return false;
      }, nullptr, true);   // the show list wraps (episodes don't)
    if (wantsSearch) { runPodcastSearch(); continue; }
    if (chosen == -3) continue;
    if (chosen < 0) {
      lastSelectedShow = shortHashOf(podcastShows[selectedIndex].feedUrl);
      return;
    }
    runEpisodeList(podcastShows[chosen]);
    if (podcastLeaveAppRequested) { podcastLeaveAppRequested = false; return; }
  }
}
