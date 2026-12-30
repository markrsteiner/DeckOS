// =====================================================================
//  HttpStreamParser: reads a radio/podcast HTTP response as it arrives
//  from the socket. Status line + headers first, then the audio, with HTTP
//  chunked framing and ICY (Shoutcast) metadata blocks taken out, and the
//  song title picked up. If the caller's audio buffer fills, it stops and
//  reports how much input it used, so nothing is lost or copied twice.
//  Plain C++ so ralph/tests can build it on the PC.
// =====================================================================
#pragma once
#include <algorithm>
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <string>

enum HttpParseState : uint8_t { HTTP_READING_HEADERS, HTTP_READING_BODY, HTTP_DONE, HTTP_FAILED };

class HttpStreamParser {
public:
  void reset() {
    parseState = HTTP_READING_HEADERS;
    headerLine.clear(); sawStatusLine = false; headerTooLong = false;
    status = 0; locationText.clear(); contentTypeText.clear(); chunked = false; metaInterval = 0; length = -1;
    chunkStage = CHUNK_SIZE; chunkRemaining = 0; chunkSizeDigits = 0; inChunkExtension = false;
    bodyBytes = 0;
    icyStage = ICY_AUDIO; audioUntilMetadata = 0; metadataRemaining = 0; metadataText.clear();
    titleText.clear(); titleChanged = false;
  }

  size_t feed(const uint8_t* input, size_t inputLength, uint8_t* audioOut, size_t audioCapacity, size_t& audioWritten) {
    audioWritten = 0;
    size_t used = 0;
    while (used < inputLength && (parseState == HTTP_READING_HEADERS || parseState == HTTP_READING_BODY)) {
      if (parseState == HTTP_READING_HEADERS) { handleHeaderByte(input[used++]); continue; }
      if (chunked) {
        if (chunkStage == CHUNK_SIZE) { handleChunkSizeByte(input[used++]); continue; }
        if (chunkStage == CHUNK_DATA_END) {   // the CR LF after each chunk's data
          uint8_t byte = input[used++];
          if (byte == '\n') chunkStage = CHUNK_SIZE;
          else if (byte != '\r') parseState = HTTP_FAILED;
          continue;
        }
        size_t wanted = chunkRemaining < inputLength - used ? chunkRemaining : inputLength - used;
        size_t taken = deliverPayload(input + used, wanted, audioOut, audioCapacity, audioWritten);
        used += taken; chunkRemaining -= taken;
        if (chunkRemaining == 0) chunkStage = CHUNK_DATA_END;
        if (taken < wanted) break;   // the audio buffer is full
      } else {
        size_t wanted = inputLength - used;
        if (length >= 0 && (long)wanted > length - bodyBytes) wanted = (size_t)(length - bodyBytes);
        size_t taken = deliverPayload(input + used, wanted, audioOut, audioCapacity, audioWritten);
        used += taken; bodyBytes += (long)taken;
        if (length >= 0 && bodyBytes >= length) parseState = HTTP_DONE;
        if (taken < wanted) break;
      }
    }
    return used;
  }

  HttpParseState state() const { return parseState; }
  int statusCode() const { return status; }
  bool isRedirect() const { return (status == 301 || status == 302 || status == 303 || status == 307 || status == 308) && !locationText.empty(); }
  const char* location() const { return locationText.c_str(); }
  std::string takeLocation() { std::string result; result.swap(locationText); return result; }
  const char* contentType() const { return contentTypeText.c_str(); }
  bool isChunked() const { return chunked; }
  int icyMetaInterval() const { return metaInterval; }
  long contentLength() const { return length; }
  const char* streamTitle() const { return titleText.c_str(); }
  bool takeTitleChanged() { bool changed = titleChanged; titleChanged = false; return changed; }

private:
  enum ChunkStage : uint8_t { CHUNK_SIZE, CHUNK_DATA, CHUNK_DATA_END };
  enum IcyStage : uint8_t { ICY_AUDIO, ICY_LENGTH, ICY_METADATA };
  static const size_t MAX_HEADER_LINE = 4096, MAX_METADATA_KEPT = 1024;

  HttpParseState parseState = HTTP_READING_HEADERS;
  std::string headerLine; bool sawStatusLine = false, headerTooLong = false;
  int status = 0; std::string locationText, contentTypeText; bool chunked = false; int metaInterval = 0; long length = -1;
  ChunkStage chunkStage = CHUNK_SIZE; size_t chunkRemaining = 0; int chunkSizeDigits = 0; bool inChunkExtension = false;
  long bodyBytes = 0;
  IcyStage icyStage = ICY_AUDIO; int audioUntilMetadata = 0; size_t metadataRemaining = 0; std::string metadataText;
  std::string titleText; bool titleChanged = false;

  static std::string lowerCase(std::string text) { for (char& character : text) character = (char)tolower((unsigned char)character); return text; }
  static std::string trimmed(const std::string& text) {
    size_t first = text.find_first_not_of(" \t"), last = text.find_last_not_of(" \t\r");
    return first == std::string::npos ? std::string() : text.substr(first, last - first + 1);
  }

  void handleHeaderByte(uint8_t byte) {
    if (byte != '\n') {
      if (byte != '\r') {
        if (headerLine.size() < MAX_HEADER_LINE) headerLine += (char)byte;
        else headerTooLong = true;
      }
      return;
    }
    if (!sawStatusLine) {
      sawStatusLine = true;
      bool isHttp = headerLine.compare(0, 5, "HTTP/") == 0, isIcy = headerLine.compare(0, 4, "ICY ") == 0;
      size_t space = headerLine.find(' ');
      if ((!isHttp && !isIcy) || space == std::string::npos) { parseState = HTTP_FAILED; return; }
      status = atoi(headerLine.c_str() + space + 1);
      if (status < 100 || status > 999) parseState = HTTP_FAILED;
      headerLine.clear();
      headerTooLong = false;
      return;
    }
    if (headerLine.empty()) {   // end of headers
      std::string().swap(headerLine);
      parseState = HTTP_READING_BODY;
      audioUntilMetadata = metaInterval;
      if (!chunked && length == 0) parseState = HTTP_DONE;
      return;
    }
    size_t colon = headerLine.find(':');
    if (colon != std::string::npos) {
      std::string name = lowerCase(trimmed(headerLine.substr(0, colon)));
      if (name == "location") {
        if (headerTooLong) { parseState = HTTP_FAILED; return; }
        size_t first = headerLine.find_first_not_of(" \t", colon + 1), last = headerLine.find_last_not_of(" \t");
        if (first != std::string::npos) {
          headerLine.erase(last + 1);
          headerLine.erase(0, first);
          locationText.swap(headerLine);
        }
      } else if (!headerTooLong && (name == "content-type" || name == "transfer-encoding" || name == "icy-metaint" || name == "content-length")) {
        std::string value = trimmed(headerLine.substr(colon + 1));
        if (name == "content-type") contentTypeText = lowerCase(trimmed(value.substr(0, value.find(';'))));
        else if (name == "transfer-encoding") chunked = lowerCase(value).find("chunked") != std::string::npos;
        else if (name == "icy-metaint") metaInterval = atoi(value.c_str());
        else length = atol(value.c_str());
      }
    }
    headerLine.clear();
    headerTooLong = false;
  }

  void handleChunkSizeByte(uint8_t byte) {
    if (byte == '\n') {
      if (chunkSizeDigits == 0) { parseState = HTTP_FAILED; return; }
      if (chunkRemaining == 0) { parseState = HTTP_DONE; return; }   // the last chunk ("0")
      chunkStage = CHUNK_DATA; chunkSizeDigits = 0; inChunkExtension = false;
      return;
    }
    if (byte == '\r' || inChunkExtension) return;
    if (byte == ';') { inChunkExtension = true; return; }
    int digit = isdigit(byte) ? byte - '0' : (byte >= 'a' && byte <= 'f') ? byte - 'a' + 10 : (byte >= 'A' && byte <= 'F') ? byte - 'A' + 10 : -1;
    if (digit < 0 || chunkSizeDigits >= 8) { parseState = HTTP_FAILED; return; }
    if (chunkSizeDigits == 0) chunkRemaining = 0;
    chunkRemaining = chunkRemaining * 16 + (size_t)digit;
    chunkSizeDigits++;
  }

  // Body bytes (chunk framing already removed) -> audio, with ICY metadata taken out. Returns input bytes taken.
  size_t deliverPayload(const uint8_t* data, size_t count, uint8_t* audioOut, size_t audioCapacity, size_t& audioWritten) {
    size_t taken = 0;
    while (taken < count) {
      if (metaInterval <= 0 || icyStage == ICY_AUDIO) {
        size_t room = audioCapacity - audioWritten;
        if (room == 0) break;
        size_t piece = count - taken;
        if (metaInterval > 0 && piece > (size_t)audioUntilMetadata) piece = (size_t)audioUntilMetadata;
        if (piece > room) piece = room;
        memcpy(audioOut + audioWritten, data + taken, piece);
        audioWritten += piece; taken += piece;
        if (metaInterval > 0) { audioUntilMetadata -= (int)piece; if (audioUntilMetadata == 0) icyStage = ICY_LENGTH; }
      } else if (icyStage == ICY_LENGTH) {
        metadataRemaining = (size_t)data[taken++] * 16;
        metadataText.clear();
        if (metadataRemaining == 0) { icyStage = ICY_AUDIO; audioUntilMetadata = metaInterval; }
        else icyStage = ICY_METADATA;
      } else {   // ICY_METADATA
        size_t piece = count - taken < metadataRemaining ? count - taken : metadataRemaining;
        for (size_t index = 0; index < piece && metadataText.size() < MAX_METADATA_KEPT; ++index) metadataText += (char)data[taken + index];
        taken += piece; metadataRemaining -= piece;
        if (metadataRemaining == 0) { readTitle(); icyStage = ICY_AUDIO; audioUntilMetadata = metaInterval; }
      }
    }
    return taken;
  }

  // Some stations send "ad|main - Commercial Break - https://.../picture.jpg" while ads play: keep the part meant for people.
  static std::string readableTitle(std::string title) {
    const size_t link = std::min(title.find("https://"), title.find("http://"));   // npos is the largest number there is
    if (link != std::string::npos) title.erase(link);
    const size_t dash = title.find(" - ");
    if (title.compare(0, 3, "ad|") == 0) title.erase(0, dash == std::string::npos ? title.size() : dash + 3);
    if (link != std::string::npos) while (!title.empty() && (title.back() == ' ' || title.back() == '-')) title.pop_back();   // what led up to the link
    return title;
  }
  void readTitle() {
    size_t start = metadataText.find("StreamTitle='");
    if (start == std::string::npos) return;
    start += 13;
    size_t end = metadataText.find("';", start);
    if (end == std::string::npos) end = metadataText.find('\0', start);
    if (end == std::string::npos) end = metadataText.size();
    std::string title = readableTitle(metadataText.substr(start, end - start));
    if (title != titleText) { titleText = title; titleChanged = true; }
  }
};
