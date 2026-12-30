// =====================================================================
//  Shared "now playing" screen for podcasts and music: progress, scope,
//  skip, volume, resume. The audio engine must already be running.
// =====================================================================
#pragma once
#include "core.h"
#include "deckos_network.h"
#include "audio_output.h"
#include "cassette_view.h"
#include <functional>

enum MediaPlayerExit { PLAYER_BACK, PLAYER_FINISHED, PLAYER_NEXT, PLAYER_PREVIOUS, PLAYER_BACKGROUND };

struct MediaPlayerOptions {
  const char* statusTitle = "PLAYER";
  String headline;                 // episode or song title
  String subline;                  // show name, or artist
  String source;                   // SD path or web link
  bool sourceIsFile = true;
  uint32_t resumeSeconds = 0;      // jump here once playback starts (SD files only)
  int skipBackSeconds = 5, skipForwardSeconds = 5;
  bool commaSlashChangeTrack = false;   // music: ,/ = previous/next song instead of skipping time
  bool* shuffleSetting = nullptr;       // music: S toggles this and the badge shows it
  String trackCounter;                  // "3 / 12"
  bool keepPlayingOnBack = false;       // podcasts: back leaves the sound playing and returns PLAYER_BACKGROUND
  bool attachToRunningAudio = false;    // come back to a player whose sound is already playing: don't start it again
  bool cassetteView = false;            // podcasts: a tape cassette instead of the progress bar (music keeps the bar)
  std::function<void(uint32_t playedSeconds, uint32_t totalSeconds)> savePosition;   // every 15 s and on exit
};

String formatPlayerTime(uint32_t totalSeconds) {
  char text[12];
  if (totalSeconds >= 3600) snprintf(text, sizeof(text), "%lu:%02lu:%02lu", (unsigned long)(totalSeconds / 3600), (unsigned long)(totalSeconds / 60 % 60), (unsigned long)(totalSeconds % 60));
  else snprintf(text, sizeof(text), "%lu:%02lu", (unsigned long)(totalSeconds / 60), (unsigned long)(totalSeconds % 60));
  return text;
}

MediaPlayerExit runMediaPlayer(MediaPlayerOptions& options) {
  setAudioTapeDirection(0);
  if (!options.attachToRunningAudio) requestAudio(options.sourceIsFile ? AUDIO_REQUEST_FILE : AUDIO_REQUEST_STREAM, options.source.c_str());
  uint32_t requestedAtMs = millis();
  // files and podcast streams (HTTP Range) can both start in the middle
  bool resumePending = !options.attachToRunningAudio && options.resumeSeconds > 5;
  uint32_t resumeAtSeconds = options.resumeSeconds;
  bool volumeChanged = false;
  uint32_t lastPositionSaveMs = millis();
  TextScroll headlineScroll, sublineScroll;
  MediaPlayerExit exitReason = PLAYER_BACK;
  bool sawPlayback = options.attachToRunningAudio;
  bool failureLogged = false;
  CassetteDeck cassette_deck;
  // built once, not on every frame
  char skipHintText[72];
  snprintf(skipHintText, sizeof(skipHintText), "SPC pause  ,/ -%ds +%ds", options.skipBackSeconds, options.skipForwardSeconds);   // page 2: volume, back
  logf(LEVEL_INFO, "PLAYER", "%s: %s%s", options.statusTitle, options.headline.c_str(),
       resumePending ? (" (resume at " + String(options.resumeSeconds) + " s)").c_str() : "");

  for (;;) {
    M5Cardputer.update();
    serviceNetwork();
    KeyPress press = readNavigationKey();
    bool playing = audioIsPlaying();
    bool decodedFrames = !audioConnecting && audioDecodedFrames.load();
    if (decodedFrames && !sawPlayback) logf(LEVEL_INFO, "PLAYER", "decoded audio after %lu ms", (unsigned long)(millis() - requestedAtMs));
    if (decodedFrames) sawPlayback = true;
    bool cutOff = audioCutOff && sawPlayback && !playing && !options.commaSlashChangeTrack;   // music just goes on to the next song
    bool finished = !cutOff && (audioFinished || (sawPlayback && !audioConnecting && !playing && !audioIsPaused));
    bool failed = cutOff || audioConnectFailed || audioRefusedAac || (!sawPlayback && !audioConnecting && millis() - requestedAtMs > 12000);
    int8_t tapeKey = !finished && !failed && playing ? tapeDirectionFromKeys() : 0;
    bool needsDownloadToRewind = tapeKey < 0 && !options.sourceIsFile;
    int8_t tape = needsDownloadToRewind ? 0 : tapeKey;
    setAudioTapeDirection(tape);
    if (failed && !failureLogged) {
      failureLogged = true;
      logf(LEVEL_ERROR, "PLAYER", "can't play: %s (last decoder message: %s)",
           cutOff ? "cut off" : audioRefusedAac ? "it's AAC, DeckOS plays MP3 only" : audioConnectFailed ? "open/connect failed" : "no sound within 12 s",
           audioLastInfo[0] ? audioLastInfo : "none");
      queueMemoryLine();
      if (cutOff) {
        resumeAtSeconds = audioCurrentSeconds;
        if (options.savePosition) options.savePosition(resumeAtSeconds, audioDurationSeconds);
      }
    }
    if (!failed) failureLogged = false;

    if (resumePending && decodedFrames && millis() - requestedAtMs > 700) {
      pendingSeekSeconds = resumeAtSeconds;
      requestAudio(AUDIO_REQUEST_SEEK, nullptr);
      resumePending = false;
      logf(LEVEL_INFO, "PLAYER", "requesting resume at %lu s", (unsigned long)resumeAtSeconds);
    }

    if (press.any) {
      if (press.back) { exitReason = (options.keepPlayingOnBack && playing && !finished && !failed) ? PLAYER_BACKGROUND : PLAYER_BACK; break; }
      if (press.space || press.enter) {
        if (finished || failed) {
          logf(LEVEL_INFO, "PLAYER", "trying again");
          if (cutOff) resumePending = resumeAtSeconds > 5;
          requestAudio(options.sourceIsFile ? AUDIO_REQUEST_FILE : AUDIO_REQUEST_STREAM, options.source.c_str()); requestedAtMs = millis(); sawPlayback = false;
        }
        else requestAudio(AUDIO_REQUEST_PAUSE_TOGGLE, nullptr);
      }
      if (press.left || press.right) {
        if (options.commaSlashChangeTrack) { exitReason = press.right ? PLAYER_NEXT : PLAYER_PREVIOUS; break; }
        if (!finished && playing) {
          int target = (int)audioCurrentSeconds + (press.right ? options.skipForwardSeconds : -options.skipBackSeconds);
          pendingSeekSeconds = max(0, target);
          requestAudio(AUDIO_REQUEST_SEEK, nullptr);
        }
      }
      if (options.commaSlashChangeTrack && (press.typedCharacter == '[' || press.typedCharacter == ']') && playing) {
        int target = (int)audioCurrentSeconds + (press.typedCharacter == ']' ? options.skipForwardSeconds : -options.skipBackSeconds);
        pendingSeekSeconds = max(0, target);
        requestAudio(AUDIO_REQUEST_SEEK, nullptr);
      }
      if (options.shuffleSetting && (press.typedCharacter == 's' || press.typedCharacter == 'S')) *options.shuffleSetting = !*options.shuffleSetting;
      if (volumeStepFromKey(press)) {
        int newVolume = speakerVolume + 12 * volumeStepFromKey(press);
        speakerVolume = constrain(newVolume, 0, 255);
        volumeChanged = true;
      }
    }
    if (finished && sawPlayback) {
      if (options.savePosition) options.savePosition(audioDurationSeconds ? audioDurationSeconds : audioCurrentSeconds, audioDurationSeconds);
      if (options.commaSlashChangeTrack) { exitReason = PLAYER_FINISHED; break; }
    }
    if (options.savePosition && playing && sawPlayback && millis() - lastPositionSaveMs > 15000) {
      lastPositionSaveMs = millis();
      options.savePosition(audioCurrentSeconds, audioDurationSeconds);
    }

    // ---------------- draw
    uint32_t playedSeconds = audioCurrentSeconds, totalSeconds = audioDurationSeconds;
    clearScreen();
    drawStatusBar(options.statusTitle);
    String headline = options.headline;
    if (strlen(audioTagTitle) && options.commaSlashChangeTrack) headline = audioTagTitle;
    screenCanvas.setFont(FONT_BODY);
    screenCanvas.setTextColor(theme.bright);
    constexpr int areaWidth = SCREEN_WIDTH - 90;
    drawScrollingText(headline.c_str(), 6, 18, areaWidth, 15, headlineScroll);
    String subline = options.subline;
    if (strlen(audioTagArtist) && options.commaSlashChangeTrack) subline = audioTagArtist;
    screenCanvas.setFont(FONT_SMALL);
    screenCanvas.setTextColor(theme.info);
    drawScrollingText(subline.c_str(), 6, 33, areaWidth, 11, sublineScroll);

    const char* stateText = cutOff ? "CUT OFF" : failed ? "CAN'T PLAY" : audioConnecting || (!sawPlayback && !failed) ? "LOADING" : finished ? "DONE" :
                            tape < 0 ? "REWIND" : tape > 0 ? "WIND" : audioIsPaused ? "PAUSED" : "PLAYING";
    uint16_t stateColor = failed ? theme.alert : finished ? theme.dim : audioIsPaused ? theme.accent : (sawPlayback ? theme.good : theme.accent);
    int badgeWidth = screenCanvas.textWidth(stateText) + 10;
    screenCanvas.fillRoundRect(SCREEN_WIDTH - badgeWidth - 4, 19, badgeWidth, 13, 3, stateColor);
    screenCanvas.setTextDatum(middle_right);
    screenCanvas.setTextColor(theme.background);
    screenCanvas.drawString(stateText, SCREEN_WIDTH - 9, 26);
    screenCanvas.setTextColor(theme.dim);
    String extras = options.trackCounter;
    if (options.shuffleSetting && *options.shuffleSetting) extras = "SHUFFLE  " + extras;
    if (extras.length()) screenCanvas.drawString(extras, SCREEN_WIDTH - 6, 38);

    if (failed) {
      screenCanvas.setTextDatum(top_left); screenCanvas.setTextColor(theme.alert);
      String reason = audioRefusedAac ? String("This is AAC - DeckOS plays MP3 only") : strlen(audioLastInfo) ? String(audioLastInfo) : String("Couldn't open it");
      screenCanvas.drawString(fitTextToWidth(reason, SCREEN_WIDTH - 12), 6, 46);
    }
    if (options.cassetteView && !failed) {
      float played_fraction = totalSeconds ? (float)min(playedSeconds, totalSeconds) / totalSeconds : -1.0f;
      bool rolling = sawPlayback && playing && !audioIsPaused && !finished;
      cassette_deck.update(played_fraction, rolling, tape);
      cassette_deck.draw(played_fraction);
      drawOscilloscope(CASSETTE_SIDE_LEFT, 46, SCREEN_WIDTH - CASSETTE_SIDE_LEFT - 4, 52);
      screenCanvas.setFont(FONT_SMALL);
      screenCanvas.setTextDatum(top_left);
      screenCanvas.setTextColor(theme.accent);
      screenCanvas.drawString(formatPlayerTime(playedSeconds), CASSETTE_SIDE_LEFT, 102);
      screenCanvas.setTextDatum(top_right);
      screenCanvas.setTextColor(theme.normal);
      screenCanvas.drawString(totalSeconds ? "-" + formatPlayerTime(totalSeconds > playedSeconds ? totalSeconds - playedSeconds : 0) : String("--:--"), SCREEN_WIDTH - 4, 102);
      screenCanvas.setTextDatum(top_left);
      screenCanvas.setTextColor(theme.info);
      screenCanvas.drawString("VOL " + String(speakerVolume * 100 / 255) + "%", CASSETTE_SIDE_LEFT, 112);
    } else {
      if (!failed) drawOscilloscope(4, 44, SCREEN_WIDTH - 8, 42);
      int barX = 6, barY = 90, barWidth = SCREEN_WIDTH - 12;
      screenCanvas.drawRect(barX, barY, barWidth, 8, theme.dim);
      int progressWidth = totalSeconds ? (int)((uint64_t)(barWidth - 4) * min(playedSeconds, totalSeconds) / totalSeconds) : 0;
      screenCanvas.fillRect(barX + 2, barY + 2, progressWidth, 4, theme.bright);
      screenCanvas.setFont(FONT_BODY);
      screenCanvas.setTextDatum(top_left);
      screenCanvas.setTextColor(theme.accent);
      screenCanvas.drawString(formatPlayerTime(playedSeconds), barX, barY + 10);
      screenCanvas.setTextDatum(top_right);
      screenCanvas.setTextColor(theme.normal);
      screenCanvas.drawString(totalSeconds ? "-" + formatPlayerTime(totalSeconds > playedSeconds ? totalSeconds - playedSeconds : 0) : String("--:--"), barX + barWidth, barY + 10);
      screenCanvas.setTextDatum(top_center);
      screenCanvas.setTextColor(theme.info);
      screenCanvas.drawString("VOL " + String(speakerVolume * 100 / 255) + "%", SCREEN_WIDTH / 2, barY + 10);
    }
    if (needsDownloadToRewind) drawToast("Download to rewind with Q");
    if (options.commaSlashChangeTrack) {
      drawHintBarPages(",/ song  [ ] 5s  SPC pause", "Hold Q/E tape  S shuffle  DEL back");
    } else drawHintBarPages(skipHintText, options.sourceIsFile ? "Hold Q/E tape  -= vol  DEL back" : "Hold E wind  -= vol  DEL back");
    presentFrame();
    waitForNextFrame();   // paces to ~25 ms a frame instead of a fixed delay after it
  }
  setAudioTapeDirection(0);
  if (options.savePosition && sawPlayback && (exitReason == PLAYER_BACK || exitReason == PLAYER_BACKGROUND)) options.savePosition(audioCurrentSeconds, audioDurationSeconds);
  if (exitReason != PLAYER_BACKGROUND) { requestAudio(AUDIO_REQUEST_STOP, nullptr); delay(60); }
  if (volumeChanged) saveSettings();
  return exitReason;
}
