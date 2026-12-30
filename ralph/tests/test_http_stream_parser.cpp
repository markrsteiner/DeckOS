// REQUIRES: http_stream_parser.h
// Reads a radio/podcast HTTP response as it arrives from the socket: the status line and headers, then the audio,
// with HTTP chunked framing and ICY (Shoutcast) metadata blocks taken out, and the song title picked up.
//
// DeckOS/http_stream_parser.h (plain C++):
//   enum HttpParseState : uint8_t { HTTP_READING_HEADERS, HTTP_READING_BODY, HTTP_DONE, HTTP_FAILED };
//   class HttpStreamParser {
//   public:
//     void reset();
//     // Feed socket bytes. Audio payload (chunk framing + ICY metadata removed) is copied into audioOut, at most
//     // audioCapacity bytes; audioWritten says how many. Returns how many INPUT bytes were used: if audioOut fills up,
//     // not all input is used, and the caller feeds the rest again later.
//     size_t feed(const uint8_t* input, size_t inputLength, uint8_t* audioOut, size_t audioCapacity, size_t& audioWritten);
//     HttpParseState state() const;           // HTTP_DONE after the last chunk ("0\r\n\r\n") or content-length bytes
//     int statusCode() const;                 // also for "ICY 200 OK" (Shoutcast)
//     bool isRedirect() const;                // 301/302/303/307/308 with a Location header
//     const char* location() const;           // "" if none; up to 1023 characters kept
//     const char* contentType() const;        // lower case, without ";parameters" ("audio/mpeg")
//     bool isChunked() const;
//     int icyMetaInterval() const;            // icy-metaint, 0 if none
//     long contentLength() const;             // -1 if not sent
//     const char* streamTitle() const;        // last StreamTitle='...' from ICY metadata, "" if none
//     bool takeTitleChanged();                // true once after each new title
//   };
// Header names are case-insensitive. A malformed status line or a chunk size that isn't hex -> HTTP_FAILED.
#include "test_support.h"
#include "http_stream_parser.h"
#include <string>
#include <utility>
#include <random>

// Feeds a whole response in pieces of the given sizes (cycling), with a small audio buffer, and collects the payload.
static std::string feedInPieces(HttpStreamParser& parser, const std::string& response, std::vector<size_t> pieceSizes, size_t audioCapacity) {
  std::string payload; size_t position = 0, piece = 0; uint8_t audio[4096];
  if (audioCapacity > sizeof(audio)) audioCapacity = sizeof(audio);
  int guard = 0;
  while (position < response.size() && guard++ < 10000000) {
    size_t length = pieceSizes[piece++ % pieceSizes.size()];
    if (length > response.size() - position) length = response.size() - position;
    size_t offset = 0;
    while (offset < length) {
      size_t written = 0;
      size_t used = parser.feed((const uint8_t*)response.data() + position + offset, length - offset, audio, audioCapacity, written);
      payload.append((const char*)audio, written);
      if (used == 0 && written == 0) break;   // parser can't take more (done / failed)
      offset += used;
    }
    position += length;
    if (parser.state() == HTTP_DONE || parser.state() == HTTP_FAILED) break;
  }
  return payload;
}

static std::string makeAudio(size_t length) { std::string audio(length, 0); for (size_t index = 0; index < length; ++index) audio[index] = (char)(index * 7 + 3); return audio; }

int main() {
  // 1. plain body with content length, headers in odd case
  std::string audio = makeAudio(3000);
  std::string plain = "HTTP/1.1 200 OK\r\nContent-Type: Audio/MPEG; charset=binary\r\nCONTENT-LENGTH: 3000\r\nServer: x\r\n\r\n" + audio;
  for (size_t pieceSize : { (size_t)1, (size_t)7, (size_t)100000 }) {
    HttpStreamParser parser; parser.reset();
    std::string got = feedInPieces(parser, plain, { pieceSize }, 512);
    CHECK(got == audio, "plain body comes through unchanged (any piece size)");
    CHECK_EQUAL_INT(parser.statusCode(), 200, "status 200");
    CHECK_EQUAL_TEXT(parser.contentType(), "audio/mpeg", "content type lower case, no parameters");
    CHECK_EQUAL_INT(parser.contentLength(), 3000, "content length");
    CHECK_EQUAL_INT(parser.state(), HTTP_DONE, "done after content-length bytes");
  }

  // 2. redirect
  HttpStreamParser redirect; redirect.reset();
  feedInPieces(redirect, "HTTP/1.1 302 Found\r\nlocation: http://19263.live.streamtheworld.com:80/WTOPFM.mp3?dist=x&a=b\r\nContent-Length: 0\r\n\r\n", { 5 }, 64);
  CHECK(redirect.isRedirect(), "302 is a redirect");
  CHECK_EQUAL_TEXT(redirect.location(), "http://19263.live.streamtheworld.com:80/WTOPFM.mp3?dist=x&a=b", "location kept exactly");
  std::string longUrl = "https://example.com/episode.mp3?signature=" + std::string(2200, 'a');
  HttpStreamParser longRedirect; longRedirect.reset();
  feedInPieces(longRedirect, "HTTP/1.1 301 Moved\r\nLocation: " + longUrl + "\r\n\r\n", { 13 }, 64);
  CHECK(longRedirect.location() == longUrl, "a signed location over 2 KB is kept whole");
  CHECK(longRedirect.takeLocation() == longUrl && !longRedirect.isRedirect(), "the next request takes ownership of the location");
  HttpStreamParser oversizedRedirect; oversizedRedirect.reset();
  feedInPieces(oversizedRedirect, "HTTP/1.1 302 Found\r\nLocation: " + longUrl + std::string(3000, 'b') + "\r\n\r\n", { 13 }, 64);
  CHECK(oversizedRedirect.state() == HTTP_FAILED, "an oversized location fails instead of using a truncated signature");

  // 3. chunked transfer
  std::string body = makeAudio(5000);
  std::string chunked = "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\nContent-Type: audio/mpeg\r\n\r\n";
  size_t offset = 0; size_t sizes[] = { 1, 255, 4096, 648 };
  for (size_t size : sizes) { char head[32]; snprintf(head, sizeof(head), "%zx;ext=1\r\n", size); chunked += head + body.substr(offset, size) + "\r\n"; offset += size; }
  chunked += "0\r\n\r\n";
  for (size_t pieceSize : { (size_t)1, (size_t)3, (size_t)1000 }) {
    HttpStreamParser parser; parser.reset();
    std::string got = feedInPieces(parser, chunked, { pieceSize }, 300);
    CHECK(parser.isChunked(), "chunked");
    CHECK(got == body, "chunk framing removed, payload intact");
    CHECK_EQUAL_INT(parser.state(), HTTP_DONE, "done after the 0 chunk");
  }

  // 4. ICY metadata (Shoutcast) every 100 bytes, with a title, an empty block, and a second title
  std::string icyAudio = makeAudio(450);
  std::string icy = "ICY 200 OK\r\nicy-name: Test FM\r\nicy-metaint: 100\r\ncontent-type: audio/mpeg\r\n\r\n";
  auto metadataBlock = [](const std::string& text) {
    size_t blocks = (text.size() + 15) / 16; std::string block(1, (char)blocks); block += text; block.resize(1 + blocks * 16, '\0'); return block;
  };
  icy += icyAudio.substr(0, 100) + metadataBlock("StreamTitle='Artist - Song One';StreamUrl='';");
  icy += icyAudio.substr(100, 100) + std::string(1, '\0');
  icy += icyAudio.substr(200, 100) + metadataBlock("StreamTitle='It''s Song Two';");
  icy += icyAudio.substr(300, 100) + std::string(1, '\0') + icyAudio.substr(400, 50);
  std::mt19937 random(1234);
  std::vector<size_t> randomPieces; for (int index = 0; index < 50; ++index) randomPieces.push_back(1 + random() % 40);
  HttpStreamParser icyParser; icyParser.reset();
  std::string firstPart = icy.substr(0, icy.find("It''s"));
  std::string gotFirst = feedInPieces(icyParser, firstPart, randomPieces, 64);
  CHECK_EQUAL_INT(icyParser.statusCode(), 200, "ICY 200 OK counts as 200");
  CHECK_EQUAL_INT(icyParser.icyMetaInterval(), 100, "icy-metaint");
  CHECK_EQUAL_TEXT(icyParser.streamTitle(), "Artist - Song One", "first title");
  CHECK(icyParser.takeTitleChanged(), "title changed once");
  CHECK(!icyParser.takeTitleChanged(), "and only once");
  std::string gotRest = feedInPieces(icyParser, icy.substr(firstPart.size()), randomPieces, 64);
  CHECK(gotFirst + gotRest == icyAudio, "metadata blocks removed, audio intact");
  CHECK_EQUAL_TEXT(icyParser.streamTitle(), "It''s Song Two", "second title (quotes inside kept)");

  // 5. chunked AND icy together: ICY counting applies to the de-chunked bytes
  for (const auto& sent : { std::pair<const char*, const char*>("ad|main - Commercial Break - https://example.com/banner/1/2/3.jpg", "Commercial Break"), { "ad|main", "" }, { "ad|main - https://example.com/a.jpg", "" }, { "https://example.com/a.jpg", "" },
      { "The Show - http://example.com", "The Show" }, { "Artist - Song", "Artist - Song" }, { "Brad|Lee - Ad", "Brad|Lee - Ad" }, { "Song -", "Song -" }, { "", "" } }) {
    HttpStreamParser tidy; std::string answer = std::string("HTTP/1.0 200 OK\r\nContent-Type: audio/mpeg\r\nicy-metaint: 100\r\n\r\n") + icyAudio.substr(0, 100) + metadataBlock(std::string("StreamTitle='") + sent.first + "';") + icyAudio.substr(100, 50);
    tidy.reset(); CHECK(feedInPieces(tidy, answer, { 7, 64, 3 }, 64) == icyAudio.substr(0, 150), "and the sound stays whole");
    CHECK_EQUAL_TEXT(tidy.streamTitle(), sent.second, "links and ad codes are left out of the title");
  }
  std::string inner = icyAudio.substr(0, 100) + metadataBlock("StreamTitle='Both';") + icyAudio.substr(100, 60);
  std::string both = "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\nIcy-MetaInt: 100\r\n\r\n";
  for (size_t position = 0; position < inner.size(); position += 37) {
    std::string part = inner.substr(position, 37); char head[16]; snprintf(head, sizeof(head), "%zX\r\n", part.size()); both += head + part + "\r\n";
  }
  both += "0\r\n\r\n";
  HttpStreamParser bothParser; bothParser.reset();
  std::string gotBoth = feedInPieces(bothParser, both, { 5, 1, 64 }, 50);
  CHECK(gotBoth == icyAudio.substr(0, 160), "chunked + icy: audio intact");
  CHECK_EQUAL_TEXT(bothParser.streamTitle(), "Both", "chunked + icy: title");

  // 6. errors
  HttpStreamParser notFound; notFound.reset();
  feedInPieces(notFound, "HTTP/1.1 404 Not Found\r\nContent-Length: 9\r\n\r\nnot found", { 4 }, 64);
  CHECK_EQUAL_INT(notFound.statusCode(), 404, "404 reported");
  CHECK(!notFound.isRedirect(), "404 isn't a redirect");
  HttpStreamParser junk; junk.reset();
  feedInPieces(junk, "garbage that is not http at all\r\n\r\n", { 3 }, 64);
  CHECK_EQUAL_INT(junk.state(), HTTP_FAILED, "not HTTP -> failed");
  HttpStreamParser badChunk; badChunk.reset();
  feedInPieces(badChunk, "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\nZZ\r\nxx\r\n", { 2 }, 64);
  CHECK_EQUAL_INT(badChunk.state(), HTTP_FAILED, "bad chunk size -> failed");

  return finishTests("HTTP stream parser");
}
