// =====================================================================
//  MUSIC: plays MP3 (and WAV) files you copy into /deckos/music on the SD
//  card. Folders work as albums. Plays through the folder, with shuffle.
// =====================================================================
#pragma once
#include "core.h"
#include "audio_output.h"
#include "media_player.h"
#include <algorithm>

struct MusicEntry { String name; bool isFolder; };

bool isPlayableMusicFile(const String& name) {
  String lower = name; lower.toLowerCase();
  return lower.endsWith(".mp3") || lower.endsWith(".wav");
}

std::vector<MusicEntry> listMusicFolder(const String& folderPath) {
  std::vector<MusicEntry> entries;
  File folder = SD.open(folderPath);
  if (!folder || !folder.isDirectory()) return entries;
  for (File item = folder.openNextFile(); item && entries.size() < 400; item = folder.openNextFile()) {
    String name = item.name();
    int slash = name.lastIndexOf('/');
    if (slash >= 0) name = name.substring(slash + 1);
    bool folderEntry = item.isDirectory();
    item.close();
    if (name.startsWith(".")) continue;   // hidden files (macOS leaves "._" copies)
    if (folderEntry || isPlayableMusicFile(name)) entries.push_back({ name, folderEntry });
  }
  folder.close();
  std::sort(entries.begin(), entries.end(), [](const MusicEntry& a, const MusicEntry& b) {
    if (a.isFolder != b.isFolder) return a.isFolder;
    String left = a.name, right = b.name; left.toLowerCase(); right.toLowerCase();
    return left < right;
  });
  return entries;
}

String songNameFromFile(const String& fileName) {
  String name = fileName;
  int dot = name.lastIndexOf('.');
  if (dot > 0) name = name.substring(0, dot);
  name.replace("_", " ");
  return name;
}

bool musicShuffleOn = false;

// Plays songs[startIndex], then onward through the folder (or shuffled).
void playMusicFrom(const String& folderPath, const std::vector<String>& songs, int startIndex) {
  if (songs.empty()) return;
  if (!startAudioEngine()) {
    clearScreen(); drawStatusBar("MUSIC"); drawMessagePanel("AUDIO ERROR", audioEngineRunning() ? "Previous audio is closing" : "Not enough memory to play", "", true); presentFrame(); delay(1500);
    return;
  }
  std::vector<int> order(songs.size());
  for (size_t index = 0; index < order.size(); ++index) order[index] = index;
  bool shuffleWasOn = musicShuffleOn;
  auto buildOrder = [&](int currentSong) {
    for (size_t index = 0; index < order.size(); ++index) order[index] = index;
    if (musicShuffleOn) {
      for (int index = order.size() - 1; index > 0; --index) std::swap(order[index], order[esp_random() % (index + 1)]);
      // keep the current song first
      auto found = std::find(order.begin(), order.end(), currentSong);
      if (found != order.end()) std::swap(*found, order[0]);
    }
  };
  buildOrder(startIndex);
  int position = musicShuffleOn ? 0 : startIndex;
  for (;;) {
    int songIndex = order[position];
    MediaPlayerOptions options;
    options.statusTitle = "MUSIC";
    options.headline = songNameFromFile(songs[songIndex]);
    String folderName = folderPath.substring(folderPath.lastIndexOf('/') + 1);
    options.subline = folderName == "music" ? String("Music") : folderName;
    options.source = folderPath + "/" + songs[songIndex];
    options.sourceIsFile = true;
    options.commaSlashChangeTrack = true;
    options.shuffleSetting = &musicShuffleOn;
    options.trackCounter = String(position + 1) + " / " + String(songs.size());
    MediaPlayerExit result = runMediaPlayer(options);
    if (musicShuffleOn != shuffleWasOn) { shuffleWasOn = musicShuffleOn; buildOrder(songIndex); position = musicShuffleOn ? 0 : songIndex; }
    if (result == PLAYER_BACK) break;
    if (result == PLAYER_PREVIOUS) position = (position + order.size() - 1) % order.size();
    else {
      position++;
      if (position >= (int)order.size()) { if (result == PLAYER_FINISHED) break; position = 0; }   // end of the album
    }
  }
  stopAudioEngine();
}

void runMusicApp() {
  if (!requireSdCard("MUSIC")) return;
  static String lastRootEntry;
  String folderPath = MUSIC_FOLDER;
  std::vector<MusicEntry> entries = listMusicFolder(folderPath);
  int selectedIndex = 0, firstVisibleIndex = 0;
  for (size_t index = 0; index < entries.size(); ++index) {
    if (entries[index].name == lastRootEntry) { selectedIndex = index; break; }
  }
  const int rowHeight = 15, visibleRows = 7;
  for (;;) {
    M5Cardputer.update();
    KeyPress press = readNavigationKey();
    if (press.any) {
      if (press.back) {
        if (folderPath == MUSIC_FOLDER) {
          lastRootEntry = entries.empty() ? String() : entries[selectedIndex].name;
          return;
        }
        String leftFolder = folderPath.substring(folderPath.lastIndexOf('/') + 1);
        folderPath = folderPath.substring(0, folderPath.lastIndexOf('/'));
        entries = listMusicFolder(folderPath);
        selectedIndex = 0;
        for (size_t index = 0; index < entries.size(); ++index) if (entries[index].name == leftFolder) selectedIndex = index;
        firstVisibleIndex = 0;
      }
      if (press.up && selectedIndex > 0) selectedIndex--;
      if (press.down && selectedIndex < (int)entries.size() - 1) selectedIndex++;
      if (press.left) selectedIndex = max(0, selectedIndex - visibleRows);
      if (press.right && !entries.empty()) selectedIndex = min((int)entries.size() - 1, selectedIndex + visibleRows);
      if (press.typedCharacter == 's' || press.typedCharacter == 'S') musicShuffleOn = !musicShuffleOn;
      bool playAll = press.typedCharacter == 'p' || press.typedCharacter == 'P';
      if ((press.enter || playAll) && !entries.empty()) {
        const MusicEntry& chosen = entries[playAll ? 0 : selectedIndex];
        if (chosen.isFolder && !playAll) {
          folderPath += "/" + chosen.name;
          entries = listMusicFolder(folderPath);
          selectedIndex = 0; firstVisibleIndex = 0;
        } else {
          std::vector<String> songs;
          int startSong = 0;
          for (size_t index = 0; index < entries.size(); ++index) {
            if (entries[index].isFolder) continue;
            if ((int)index == selectedIndex && !playAll) startSong = songs.size();
            songs.push_back(entries[index].name);
          }
          if (playAll && musicShuffleOn && !songs.empty()) startSong = esp_random() % songs.size();
          playMusicFrom(folderPath, songs, startSong);
        }
      }
    }
    if (selectedIndex < firstVisibleIndex) firstVisibleIndex = selectedIndex;
    if (selectedIndex >= firstVisibleIndex + visibleRows) firstVisibleIndex = selectedIndex - visibleRows + 1;

    clearScreen();
    String title = folderPath == MUSIC_FOLDER ? String("MUSIC") : "MUSIC / " + folderPath.substring(folderPath.lastIndexOf('/') + 1);
    drawStatusBar(title.c_str());
    int listTop = STATUS_BAR_HEIGHT + 1;
    if (entries.empty()) {
      drawMessagePanel("NO MUSIC HERE", "Copy MP3s to the SD card", "in /deckos/music", false);
    }
    if (!entries.empty() && selectedIndex >= firstVisibleIndex) beginListRows(listTop, rowHeight, selectedIndex - firstVisibleIndex);
    for (int row = 0; row < visibleRows && firstVisibleIndex + row < (int)entries.size(); ++row) {
      int index = firstVisibleIndex + row;
      const MusicEntry& entry = entries[index];
      int rowY = listTop + row * rowHeight;
      bool selected = index == selectedIndex;
      drawListRow(rowY, rowHeight, selected, entry.isFolder ? entry.name + "/" : songNameFromFile(entry.name), entry.isFolder ? "FOLDER" : "",
                  entry.isFolder ? theme.accent : theme.normal, theme.dim, 46);
    }
    if ((int)entries.size() > visibleRows) {
      int trackHeight = visibleRows * rowHeight;
      int thumbHeight = max(6, trackHeight * visibleRows / (int)entries.size());
      int thumbTop = listTop + (trackHeight - thumbHeight) * firstVisibleIndex / max(1, (int)entries.size() - visibleRows);
      screenCanvas.fillRect(SCREEN_WIDTH - 4, thumbTop, 3, thumbHeight, theme.dim);
    }
    drawHintBar(musicShuffleOn ? "OK play  P all  S shuffle on  DEL back" : "OK play  P all  S shuffle off  DEL back");
    presentFrame();
    waitForNextFrame();   // paces to ~25 ms a frame instead of a fixed delay after it
  }
}
