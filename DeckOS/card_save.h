// Saving a file on the SD card so that a full card, a card pulled out or a power cut never costs the file that was there.
// The SD library keeps up to 4 KB of writes waiting in memory: on a full card print() still says "written", and close() tells
// nobody that it wasn't. So the new text goes to a second file, the card is asked how much of it really arrived, and only then
// do the two trade places. The include that comes before this one has to know SD, File, String and Print.
#pragma once
#include <vector>

bool cardFileHas(const String& path, size_t bytes) {
  if (!SD.exists(path)) return false;
  File file = SD.open(path, FILE_READ);
  bool whole = file && file.size() == bytes;
  if (file) file.close();
  return whole;
}

// The power went out in the middle of a swap: put the old file back, or clear it away if the new one made it.
bool recoverSdReplacement(const String& destination, const String& backup) {
  if (!SD.exists(backup)) return true;
  if (SD.exists(destination)) { SD.remove(backup); return true; }
  return SD.rename(backup, destination);
}

bool installSdReplacement(const String& destination, const String& temporary, const String& backup, bool wroteAll) {
  bool hadOriginal = SD.exists(destination);
  bool installed = wroteAll && (!SD.exists(backup) || SD.remove(backup)) &&
                   (!hadOriginal || SD.rename(destination, backup)) && SD.rename(temporary, destination);
  if (installed) {
    if (hadOriginal) SD.remove(backup);
  } else {
    if (!SD.exists(destination)) recoverSdReplacement(destination, backup);
    if (SD.exists(temporary)) SD.remove(temporary);
  }
  return installed;
}

// Print the whole new file into it, then finish(). Without a finish() that says true, the old file is still there.
class CardSave : public Print {
  String path, temporary, backup;
  File file;
  size_t asked = 0;
public:
  CardSave(const String& path, const String& temporary, const String& backup) : path(path), temporary(temporary), backup(backup) {
    if (!recoverSdReplacement(path, backup)) return;
    if (SD.exists(temporary)) SD.remove(temporary);
    file = SD.open(temporary, FILE_WRITE);
  }
  explicit CardSave(const String& path) : CardSave(path, path + ".deckos-new", path + ".deckos-old") {}
  CardSave(const CardSave&) = delete;
  CardSave& operator=(const CardSave&) = delete;
  ~CardSave() { if (file) { file.close(); SD.remove(temporary); } }
  explicit operator bool() { return (bool)file; }
  using Print::write;
  size_t write(uint8_t byte) override { return write(&byte, 1); }
  size_t write(const uint8_t* bytes, size_t count) override { asked += count; return file ? file.write(bytes, count) : 0; }
  bool finish() {
    if (!file) return false;
    file.close();
    file = File();
    return installSdReplacement(path, temporary, backup, cardFileHas(temporary, asked));
  }
};

// For folders full of files with names of their own: puts back every file whose swap was cut off.
void recoverSdFolder(const char* folderPath) {
  std::vector<String> cutOff;
  File folder = SD.open(folderPath);
  if (!folder || !folder.isDirectory()) return;
  for (File entry = folder.openNextFile(); entry; entry = folder.openNextFile()) {
    String name = entry.name();
    if (name.endsWith(".deckos-old")) cutOff.push_back(String(folderPath) + "/" + name.substring(name.lastIndexOf('/') + 1));
    entry.close();
  }
  folder.close();
  for (const String& backup : cutOff) recoverSdReplacement(backup.substring(0, backup.length() - strlen(".deckos-old")), backup);
}

bool saveCardFile(const String& path, const char* text, size_t length) {
  CardSave save(path);
  if (!save) return false;
  save.write((const uint8_t*)text, length);
  return save.finish();
}
