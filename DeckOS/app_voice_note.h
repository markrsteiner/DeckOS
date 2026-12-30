// =====================================================================
//  HOLD OPT TO RECORD A VOICE NOTE.
//  From any screen, hold the OPT key alone: it records while held (up to 60 s), and letting go sends the WAV to the same
//  private ntfy.sh topic the GROCERY list uses, as an attachment the phone can play. The file also stays in
//  /deckos/recordings, so RECORDER lists it. The very first time it asks before anything is sent. Refused while something is playing (the mic and the speaker share pins).
//  ntfy.sh keeps attachments for a few hours: the copy on the SD card is the one that lasts.
// =====================================================================
#pragma once
#include "app_recorder.h"
#include "app_grocery.h"

static const uint32_t VOICE_NOTE_MAX_SECONDS = 60;
static const uint32_t VOICE_NOTE_MIN_FREE_HEAP = 90 * 1024;   // recording blocks (~13 KB) now, TLS (~40 KB) for the send
uint32_t voiceNoteTestSeconds = 0;   // deckos:voicenote <s>: the PC can't hold OPT, so the test records for this long

static bool voiceNoteKeyHeld() {
  if (voiceNoteTestSeconds) return true;
  M5Cardputer.update();
  if (!M5Cardputer.Keyboard.isPressed()) return false;
  return M5Cardputer.Keyboard.keysState().opt;
}

static void showVoiceNoteMessage(const char* title, const String& lineOne, const String& lineTwo, bool warning, uint32_t showMs) {
  uint32_t startMs = millis();
  while (millis() - startMs < showMs) {
    M5Cardputer.update();
    clearScreen(); drawStatusBar("VOICE NOTE");
    drawMessagePanel(title, lineOne, lineTwo, warning);
    presentFrame();
    if (millis() - startMs > 400 && M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed()) break;
    waitForNextFrame();
  }
}

// PUTs the file as an ntfy attachment. Never logs the topic.
static bool sendVoiceNoteToNtfy(const String& topic, const String& path, const String& fileName, uint32_t seconds, String& errorMessage) {
  File file = SD.open(path, FILE_READ);
  if (!file) { errorMessage = "Couldn't read the file back"; return false; }
  size_t size = file.size();
  logf(LEVEL_INFO, "VOICENOTE", "sending %u bytes, %s", (unsigned)size, memorySnapshot().c_str());
  SecureWebClient secureClient;
  HTTPClient http;
  http.setConnectTimeout(8000);
  http.setTimeout(20000);
  http.setReuse(false);
  if (!http.begin(secureClient, "https://ntfy.sh/" + topic)) { file.close(); errorMessage = "Bad address"; return false; }
  http.addHeader("Filename", fileName);
  http.addHeader("Title", "Voice note");
  http.addHeader("Tags", "studio_microphone");
  http.addHeader("Message", String(seconds) + " s from the Cardputer");
  http.setUserAgent("DeckOS voice note");
  uint32_t startMs = millis();
  int status = http.sendRequest("PUT", &file, size);
  http.end();
  file.close();
  if (status == 200) { logf(LEVEL_INFO, "VOICENOTE", "sent in %lu ms, HTTP 200", (unsigned long)(millis() - startMs)); return true; }
  errorMessage = secureClient.refused ? String(WEBSITE_NOT_VERIFIED) : status < 0 ? String("No answer (") + HTTPClient::errorToString(status) + ")" : "The server said " + String(status);
  logf(LEVEL_WARN, "VOICENOTE", "send failed: %s, %s", errorMessage.c_str(), memorySnapshot().c_str());
  return false;
}

// Runs from the key reader while OPT is held (core.h, serviceVoiceNoteHotkey). Returns when the note is sent or given up.
bool runVoiceNote() {
  static bool busy = false;   // the question below reads keys, and OPT held there must not start a second one
  if (busy) return true;
  busy = true;
  struct Done { ~Done() { busy = false; } } done;
  if (audioEngineRunning() || backgroundRadioLabel[0] || sleepSoundsPlaying.load() || metronomeRunning.load() || chimeIsActive()) {
    showVoiceNoteMessage("STOP THE SOUND FIRST", "The mic and speaker", "can't run together", true, 2000);
    return true;
  }
  if (ESP.getFreeHeap() < VOICE_NOTE_MIN_FREE_HEAP) {
    showVoiceNoteMessage("NOT ENOUGH MEMORY", "Close this app and", "try from the menu", true, 2000);
    return true;
  }
  if (!sdCardMounted) { showVoiceNoteMessage("NO SD CARD", "Voice notes are saved", "on the card first", true, 2000); return true; }

  struct tm now;
  char stamp[40] = "Voice note";
  if (readLocalTime(now)) strftime(stamp, sizeof(stamp), "Voice note %Y-%m-%d %H%M%S", &now);
  String fileName = String(stamp) + ".wav";
  for (int copy = 2; copy < 100 && SD.exists(recordingPath(fileName)); ++copy) fileName = String(stamp) + " " + copy + ".wav";
  String path = recordingPath(fileName);
  File wavFile = SD.open(path, FILE_WRITE);
  if (!wavFile) { showVoiceNoteMessage("CAN'T RECORD", "Couldn't create the", "file on the SD card", true, 2000); return true; }
  WavHeader header;
  wavFile.write((const uint8_t*)&header, sizeof(header));

  const bool captureStereo = micSetupIsStereo(micSetupMode);
  const int blockStride = captureStereo ? RECORD_BLOCK_SAMPLES * 2 : RECORD_BLOCK_SAMPLES;
  int16_t* blocks = (int16_t*)malloc(blockStride * RECORD_BLOCK_COUNT * sizeof(int16_t));
  if (!blocks) { wavFile.close(); SD.remove(path); showVoiceNoteMessage("NOT ENOUGH MEMORY", "", "", true, 1500); return true; }
  logf(LEVEL_INFO, "VOICENOTE", "recording, %s", memorySnapshot().c_str());
  switchToMicrophone();
  clearScope();

  auto blockAt = [&](int number) { return blocks + (number % RECORD_BLOCK_COUNT) * blockStride; };
  uint32_t dataBytes = 0;
  bool writeFailed = false;
  auto writeBlock = [&](int number) {
    int16_t* block = blockAt(number);
    if (captureStereo) {   // keep the louder side
      int64_t left = 0, right = 0;
      for (int frame = 0; frame < RECORD_BLOCK_SAMPLES; ++frame) { left += abs(block[frame * 2]); right += abs(block[frame * 2 + 1]); }
      int channel = right > left ? 1 : 0;
      for (int frame = 0; frame < RECORD_BLOCK_SAMPLES; ++frame) block[frame] = block[frame * 2 + channel];
    }
    feedScope(block, RECORD_BLOCK_SAMPLES, false);
    size_t bytes = RECORD_BLOCK_SAMPLES * sizeof(int16_t);
    if (wavFile.write((const uint8_t*)block, bytes) != bytes) writeFailed = true; else dataBytes += bytes;
  };

  uint32_t startMs = millis();
  int blockNumber = 0;
  uint32_t limitMs = voiceNoteTestSeconds ? voiceNoteTestSeconds * 1000 : VOICE_NOTE_MAX_SECONDS * 1000;
  while (!writeFailed) {
    uint32_t elapsedMs = millis() - startMs;
    if (elapsedMs >= limitMs) break;
    if (!voiceNoteTestSeconds && !voiceNoteKeyHeld()) break;
    M5Cardputer.Mic.record(blockAt(blockNumber), blockStride, RECORD_SAMPLE_RATE, captureStereo);
    if (blockNumber >= 2) writeBlock(blockNumber - 2);
    ++blockNumber;

    clearScreen(); drawStatusBar("VOICE NOTE");
    if ((millis() / 500) % 2 == 0) screenCanvas.fillCircle(16, 31, 6, theme.alert);
    screenCanvas.drawCircle(16, 31, 8, theme.alert);
    screenCanvas.setFont(&fonts::DejaVu18); screenCanvas.setTextDatum(middle_left); screenCanvas.setTextColor(theme.alert);
    screenCanvas.drawString("RECORDING", 30, 31);
    char clock[12]; snprintf(clock, sizeof(clock), "%lu:%02lu", (unsigned long)(elapsedMs / 60000), (unsigned long)(elapsedMs / 1000 % 60));
    screenCanvas.setTextDatum(middle_right); screenCanvas.setTextColor(theme.bright);
    screenCanvas.drawString(clock, SCREEN_WIDTH - 6, 31);
    drawOscilloscope(4, 46, SCREEN_WIDTH - 8, 52, true);
    // how much of the 60 s is used
    screenCanvas.drawRoundRect(4, 104, SCREEN_WIDTH - 8, 6, 3, theme.dim);
    screenCanvas.fillRoundRect(5, 105, (SCREEN_WIDTH - 10) * min(elapsedMs, limitMs) / limitMs, 4, 2, theme.alert);
    screenCanvas.setFont(FONT_SMALL); screenCanvas.setTextDatum(top_center); screenCanvas.setTextColor(theme.info);
    screenCanvas.drawString(voiceNoteTestSeconds ? "Test recording" : "Let go of OPT to send it to your phone", SCREEN_WIDTH / 2, 116);
    presentFrame();
  }
  uint32_t waitStartMs = millis();
  while (M5Cardputer.Mic.isRecording() && millis() - waitStartMs < 1000) delay(5);
  if (!writeFailed && blockNumber >= 2) writeBlock(blockNumber - 2);
  if (!writeFailed && blockNumber >= 1) writeBlock(blockNumber - 1);
  releaseMicrophone();
  free(blocks);
  header.dataSize = dataBytes;
  header.riffSize = 36 + dataBytes;
  bool headerOk = wavFile.seek(0) && wavFile.write((const uint8_t*)&header, sizeof(header)) == sizeof(header);
  wavFile.close();
  uint32_t seconds = dataBytes / 2 / RECORD_SAMPLE_RATE;
  logf(LEVEL_INFO, "VOICENOTE", "recorded %lu bytes (%lu s)", (unsigned long)dataBytes, (unsigned long)seconds);

  if (writeFailed || !headerOk) { showVoiceNoteMessage("SAVE PROBLEM", "Card full or removed?", "", true, 2500); return true; }
  if (dataBytes < RECORD_SAMPLE_RATE * 2) {   // under a second
    SD.remove(path);
    showVoiceNoteMessage("TOO SHORT", "Hold OPT while you talk,", "let go to send", false, 1800);
    return true;
  }

  // ---- send it
  if (!phoneDeliveryAllowed("VOICE NOTE")) { showVoiceNoteMessage("KEPT HERE", "It's in RECORDER,", "on the SD card", false, 2500); return true; }
  clearScreen(); drawStatusBar("VOICE NOTE");
  drawMessagePanel("SENDING", String(seconds) + " s, " + String(dataBytes / 1024) + " KB", "to your phone (ntfy)", false);
  presentFrame();
  for (uint32_t waitMs = millis(); WiFi.status() != WL_CONNECTED && millis() - waitMs < 10000;) {   // just woken: Wi-Fi may still be joining
    serviceNetwork(); delay(50);
  }
  if (WiFi.status() != WL_CONNECTED) {
    logf(LEVEL_WARN, "VOICENOTE", "no Wi-Fi after 10 s, kept on the card only");
    showVoiceNoteMessage("SAVED, NOT SENT", "No Wi-Fi. It's in", "RECORDER on the card", true, 2500);
    return true;
  }
  bool firstTime = false;
  String errorMessage;
  String topic = groceryTopic(firstTime, errorMessage);
  if (!topic.length()) { showVoiceNoteMessage("SAVED, NOT SENT", errorMessage, "It's in RECORDER", true, 3000); return true; }
  bool sent;
  { LongTaskGuard guard; sent = sendVoiceNoteToNtfy(topic, path, fileName, seconds, errorMessage); }
  if (!sent) { showVoiceNoteMessage("SAVED, NOT SENT", errorMessage, "It's in RECORDER", true, 3000); return true; }
  if (firstTime) groceryShowPhoneSetup(topic, 0);   // the phone isn't subscribed yet: show the QR code once
  else showVoiceNoteMessage("SENT", String(seconds) + " s voice note", "is on your phone", false, 1500);
  return true;
}

// Settings > CONNECTIVITY > PHONE (NTFY): the QR code for the private ntfy page (made the first time if needed).
void showPhoneSetup() {
  bool firstTime = false; String errorMessage;
  String topic = groceryTopic(firstTime, errorMessage);
  if (!topic.length()) { showVoiceNoteMessage("NO TOPIC", errorMessage.length() ? errorMessage : String("SD card needed"), "", true, 2500); return; }
  groceryShowPhoneSetup(topic, 0);
}

void handleVoiceNoteCommand(const char* arguments) {   // deckos:voicenote <seconds>: records that long (silence is fine) and sends it
  voiceNoteTestSeconds = (uint32_t)constrain(atoi(arguments), 1, 10);
  reportSerialResult(currentSerialTestName(), true, "recording %lu s, then sending", (unsigned long)voiceNoteTestSeconds);
  runVoiceNote();
  voiceNoteTestSeconds = 0;
}
