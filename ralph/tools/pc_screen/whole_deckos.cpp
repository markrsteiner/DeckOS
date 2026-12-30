// All of DeckOS on the PC: the real program from start-up to every app, with keys pressed by a script and a picture taken wherever
// the script says so. Nothing here touches a real Cardputer, card, network or phone.
//   whole_deckos <pictures.ppm or none> <pictures across> <scale> <script words...>       steps run in order:
//     up down left right ok back esc bs tab space     press and let go; any single character is that key; "text:hello" types it
//     hold:<key>  let-go        keep a key down, let it go         w<ms>      wait            shot  keep a picture of the screen
//     in:<APP NAME or MENU>     fail unless that is what's open
//     uptime:<ms>  it has been on for that long already (millis() starts over after 4294967296)
//     cold (just switched on)  tutorial-off  tutorial-at:<step id> (left there last time)
//     one-slot   the Cardputer has room for one DeckOS      old-folder   the card's files are where the very first DeckOS kept them
//     fresh  no-card  new-card (nothing on it)  start-web:<like web:>  boot:pager  boot:keyboard   started like that      restarts  last step: DeckOS restarts itself here
//     every-file   one of each file DeckOS reads is on the card      junk:<n>   damage all of them, and from now on every web answer; each n damages differently
//     start-junk:<n>   started with a damaged card, damaged settings and damaged web answers
//     film  film-end   keep every picture sent in between (60 at most)
//     count-sent  sent-at-most:<n>  sent-at-least:<n>   pictures sent to the display since then
//     web:aac   stations and podcasts send AAC, which DeckOS doesn't play
//     work  work:<name>   print what the screen did per frame since the last "work": files and settings opened, memory asked for, time
//     memory   remember how much is in use      memory:<bytes>   fail if it has grown more than that since
//     card:full  card:room:<bytes>  card:roomy   how much more fits on the card      on-card:<file>|<text>  never-on-card:<file>|<text>   what is in a file (never: also right when there is no file)
//     episodes:<n>  episodes-done:<n>   that many podcast episodes were played before (done: to the end)      room-for:<n>   fail unless n more settings can be saved
//     alert:<number>  answer:<number>|<title>   the phone announces a notification, and sends the text of one (Pager mode)      phone-junk:<n>   20000 damaged packets from the phone
//     connecting:<ms>   how long opening a connection takes      rewinds:<n>   fail unless the card holds the last minute of n radio stations
//     says:<text>  never-says:<text>   what the last shown screen has written on it
//     web:<ok gone error hotel cut empty long>  how the internet answers from now on, see pretend_internet.h
//     phone:<app>|<title>|<text>  a notification from the phone (Pager mode)      theme:<0-4> wifi:<on|off>  card:<in|out>  battery:<0-100>
//     memory:<bytes>  the biggest piece of memory that is free from now on
//   After the last step the program stops. It fails when the screens stop asking for keys for a minute of their own time.
#include <random>
#include <M5Cardputer.h>
#include "lgfx/utility/lgfx_qrcode.h"
#define ARDUINO 10800   // only now: the drawing library must keep thinking it is on a PC
#include "sketch.h"     // DeckOS.ino, with its functions announced first, as the Arduino tools do
#include "gallery.h"
#include "pretend_world.h"
#include "pretend_junk.h"
static Junk junk(1);
const uint8_t certificateListStart[1] = {}, certificateListEnd[1] = {};

size_t pcMemoryInUse();
static Shot lastShown; static Shot shownBefore, shownBeforeThat; static bool filming = false; static std::vector<Shot> film; static std::string flash;   // flash: a picture up for less than 0.1 s between two that are the same
static uint32_t framesShown = 0, sentBefore = 0, piecesOfMemory = 0;
#ifndef __SANITIZE_ADDRESS__
void* operator new(size_t size) { ++piecesOfMemory; if (void* p = malloc(size ? size : 1)) return p; throw std::bad_alloc(); }
void operator delete(void* p) noexcept { free(p); } void operator delete(void* p, size_t) noexcept { free(p); }
#endif
struct Script {
  std::vector<std::string> steps; size_t next = 0; Gallery pictures; uint64_t readyUs = 0, upUs = 0; bool failed = false; uint32_t asks = 0;
  static bool setKey(const std::string& name, Keyboard_Class::KeysState& keys) {
    auto letter = [&](char c, bool fn = false) { keys.word.push_back(c); keys.fn = fn; };
    if (name == "ok") keys.enter = true; else if (name == "bs") keys.del = true; else if (name == "tab") keys.tab = true;
    else if (name == "space") { keys.space = true; letter(' '); } else if (name == "fn") keys.fn = true; else if (name == "opt") keys.opt = true; else if (name == "ctrl") keys.ctrl = true; else if (name.rfind("alt+", 0) == 0) { keys.alt = true; letter(name[4]); }
    else if (name == "up") letter(';', true); else if (name == "down") letter('.', true); else if (name == "left") letter(',', true); else if (name == "right") letter('/', true);
    else if (name == "back") letter('`'); else if (name == "esc") letter('`', true); else if (name.size() == 1) letter(name[0]); else return false;
    return true;
  }
  void change(const Keyboard_Class::KeysState& keys) { M5Cardputer.Keyboard.now = keys; M5Cardputer.Keyboard.changed = true; }
  void step() {   // called whenever DeckOS looks at its keys
    if (pc::nowUs < readyUs) return;
    if (upUs) { change({}); upUs = 0; readyUs = pc::nowUs + 90000; return; }
    if (next >= steps.size()) throw pc::Stop();
    std::string what = steps[next++]; Keyboard_Class::KeysState keys;
    if (what == "shot") pictures.shots.push_back(lastShown);
    else if (what[0] == 'w' && what.size() > 1 && isdigit((unsigned char)what[1])) readyUs = pc::nowUs + atol(what.c_str() + 1) * 1000ull;
    else if (what.rfind("text:", 0) == 0) { std::vector<std::string> letters; for (char c : what.substr(5)) letters.push_back(c == ' ' ? "space" : std::string(1, c)); steps.insert(steps.begin() + next, letters.begin(), letters.end()); }
    else if (what == "let-go") change({});
    else if (what.rfind("memory:", 0) == 0) pc::biggestBlock = atol(what.c_str() + 7);
    else if (what.rfind("hold:", 0) == 0 && setKey(what.substr(5), keys)) change(keys);
    else if (what.rfind("theme:", 0) == 0) applyTheme(atoi(what.c_str() + 6));
    else if (what.rfind("battery:", 0) == 0) M5Cardputer.Power.level = atoi(what.c_str() + 8);
    else if (what.rfind("in:", 0) == 0) { if (what.substr(3) != (currentAppIndex < 0 ? "MENU" : appNames[currentAppIndex])) { printf("FAIL step %d: expected %s, but this is %s\n", (int)next, what.c_str() + 3, currentAppIndex < 0 ? "MENU" : appNames[currentAppIndex]); pictures.shots.push_back(lastShown); failed = true; throw pc::Stop(); } }
    else if (what == "ringing" || what == "quiet") { if (backgroundAlertShowing.load() != (what == "ringing")) { printf("FAIL step %d: it should be %s\n", (int)next, what.c_str()); exit(1); } }
    else if (what.rfind("never-asked:", 0) == 0) { for (const auto& url : pc::asked) if (url.find(what.substr(12)) != url.npos) { printf("FAIL step %d: %s was asked\n", (int)next, what.c_str() + 12); exit(1); } }
    else if (what.rfind("asked:", 0) == 0) { bool found = false; for (const auto& url : pc::asked) found = found || url.find(what.substr(6)) != url.npos; if (!found) { printf("FAIL step %d: %s was never asked\n", (int)next, what.c_str() + 6); exit(1); } }
    else if (what.rfind("sky:", 0) == 0) { pretendSky = atoi(what.c_str() + 4); pretendDay = what.back() != 'n'; }   // sky:71 snow by day, sky:71n at night
    else if (what.rfind("stall:", 0) == 0) { pc::stallUntilUs = pc::nowUs + atoi(what.c_str() + 6) * 1000ull; }   // the internet goes quiet for so many ms
    else if (what.rfind("connecting:", 0) == 0) pc::connectMs = atoi(what.c_str() + 11);   // each connection takes so many ms to open
    else if (what.rfind("rewinds:", 0) == 0) { int kept = 0; for (const auto& f : pcCard.files) kept += f.first.find("/radio/rewind/") != std::string::npos && !f.second->empty(); if (kept != atoi(what.c_str() + 8)) { printf("FAIL step %d: %d rewind files, not %s\n", (int)next, kept, what.c_str() + 8); exit(1); } }
    else if (what == "sounding" || what == "silent") { bool sounds = scopeLastUpdateMs && millis() - scopeLastUpdateMs < 500; if (sounds != (what == "sounding")) { printf("FAIL step %d: it should be %s\n", (int)next, what.c_str()); exit(1); } }
    else if (what == "white-paper") { RGB paper = paletteColors[SLOT_PAPER]; if (paper.r < 200 || paper.g < 200 || paper.b < 200) { printf("FAIL step %d: the paper color isn't white here\n", (int)next); exit(1); } }
    else if (what == "restarts") { printf("FAIL step %d: DeckOS didn't restart\n", (int)next); exit(1); }
    else if (what.rfind("phone:", 0) == 0 && pagerNotifications) {
      for (size_t p = 0; (p = what.find('%', p)) != what.npos; ++p) if (p + 2 < what.size()) what.replace(p, 3, 1, (char)strtol(what.substr(p + 1, 2).c_str(), nullptr, 16));   // %C3%A9 is an e with an accent: Windows would change it on the way
      size_t a = what.find('|'), b = what.find('|', a + 1); static uint32_t uid = 0; int kept = min((int)pagerNotificationCount, PAGER_MAX_KEPT - 1);
      memmove(pagerNotifications + 1, pagerNotifications, kept * sizeof(PagerNotification)); PagerNotification& n = pagerNotifications[0]; n = {};
      n.notificationUid = ++uid; n.detailsLoaded = n.forHistory = true; n.receivedAtMs = millis(); bool call = what.compare(6, 9, "call:com.") == 0; n.flags = call ? 0x18 : 0x10; n.category = call ? ANCS_INCOMING_CALL : ANCS_SOCIAL; pagerNotificationCount = kept + 1;
      snprintf(n.appIdentifier, sizeof(n.appIdentifier), "%s", what.substr(call ? 11 : 6, a - (call ? 11 : 6)).c_str()); snprintf(n.title, sizeof(n.title), "%s", what.substr(a + 1, b - a - 1).c_str()); snprintf(n.message, sizeof(n.message), "%s", what.substr(b + 1).c_str());
      pagerNewestAlertUid = uid; pagerWakeForNewAlert = pagerListChanged = true;
    }
    else if (what.rfind("alert:", 0) == 0) {   // the phone says there is a new notification with this number; DeckOS then asks for its text
      pagerLinkState = LINK_READY; ancsControlValueHandle = 1; const uint32_t uid = atoi(what.c_str() + 6);
      const uint8_t packet[8] = { 0, 0x10, ANCS_SOCIAL, 1, (uint8_t)uid, (uint8_t)(uid >> 8), 0, 0 }; handleNotificationSource(packet, 8);
    }
    else if (what.rfind("answer:", 0) == 0) {   // the text of one, in pieces, the way Bluetooth brings it
      const uint32_t uid = atoi(what.c_str() + 7); size_t bar = what.find('|'); std::string all; all += '\0'; for (int i = 0; i < 4; ++i) all += (char)(uid >> i * 8);
      auto part = [&](char id, const std::string& text) { all += id; all += (char)text.size(); all += (char)(text.size() >> 8); all += text; };
      part(0, "com.example.app"); part(1, what.substr(bar + 1)); part(3, "Some made-up words"); part(5, pretendLocalTime(0, "%Y%m%dT%H%M%S"));
      for (size_t at = 0; at < all.size(); at += 20) handleDataSource((const uint8_t*)all.data() + at, (int)std::min<size_t>(20, all.size() - at));
    }
    else if (what.rfind("phone-junk:", 0) == 0) {   // 20000 damaged packets, both kinds
      std::mt19937 dice(atoi(what.c_str() + 11)); pagerLinkState = LINK_READY; ancsControlValueHandle = 1;
      for (int i = 0; i < 20000; ++i) {
        std::vector<uint8_t> packet(dice() % 257); for (auto& b : packet) b = dice() % 3 ? dice() % 8 : (uint8_t)dice(); if (packet.size() > 4 && dice() % 2) { packet[0] = 0; memcpy(&packet[1], &detailRequestUid, 4); }
        uint8_t* exact = (uint8_t*)malloc(packet.size()); memcpy(exact, packet.data(), packet.size()); if (dice() % 3) handleDataSource(exact, (int)packet.size()); else handleNotificationSource(exact, (int)packet.size()); free(exact);
        if (dice() % 40 == 0) { detailRequestInFlight = false; sendNextDetailRequest(); } if (dice() % 2000 == 0) resetAncsHandles(), ancsControlValueHandle = 1;
        if (pagerNotificationCount < 0 || pagerNotificationCount > PAGER_MAX_KEPT || detailQueueCount < 0 || detailQueueCount > PAGER_QUEUE_SIZE || dataSourceLength > DATA_SOURCE_BUFFER_BYTES) { printf("FAIL step %d: a list grew too long\n", (int)next); exit(1); }
      }
    }
    else if (what.rfind("says:", 0) == 0 || what.rfind("never-says:", 0) == 0) {
      const bool wanted = what[0] == 's'; const std::string text = what.substr(what.find(':') + 1);
      if ((screenCanvas.shownWords.find(text) != std::string::npos) != wanted) { printf("FAIL step %d: the screen %s \"%s\": %s\n", (int)next, wanted ? "doesn't say" : "says", text.c_str(), screenCanvas.shownWords.substr(0, 200).c_str()); exit(1); }
    }
    else if (what == "film") { filming = true; film.clear(); }
    else if (what == "film-end") { filming = false; for (auto& shot : film) pictures.shots.push_back(shot); }
    else if (what == "count-sent") sentBefore = framesShown;
    else if (what.rfind("sent-at-most:", 0) == 0 || what.rfind("sent-at-least:", 0) == 0) {
      const bool most = what[8] == 'm'; const uint32_t sent = framesShown - sentBefore, limit = atoi(what.c_str() + what.find(':') + 1);
      if (most ? sent > limit : sent < limit) { printf("FAIL step %d: %u pictures were sent to the display, %s %u\n", (int)next, (unsigned)sent, most ? "more than" : "fewer than", (unsigned)limit); throw pc::Stop(); }
    }
    else if (what == "work" || what.rfind("work:", 0) == 0) {   // what a screen does over and over
      static uint32_t frames, files, settings, memory; static clock_t busy;
      if (what != "work" && framesShown > frames) { const double n = framesShown - frames; printf("WORK %-14s %5.0f frames, each: %.2f files %.2f settings %.1f pieces of memory %.2f ms\n", what.c_str() + 5, n, (SD.opened - files) / n, (Preferences::begun - settings) / n, (piecesOfMemory - memory) / n, (clock() - busy) * 1000.0 / CLOCKS_PER_SEC / n); }
      frames = framesShown; files = SD.opened; settings = Preferences::begun; memory = piecesOfMemory; busy = clock();
    }
    else if (what == "memory" || what.rfind("memory:", 0) == 0) {   // the pretend card and the list of asked links don't count
      pc::asked.clear(); pc::asked.shrink_to_fit(); static size_t before = 0; size_t now = pcMemoryInUse(); for (const auto& f : pcCard.files) now -= f.second->capacity();
      if (what == "memory") before = now; else { long grew = (long)(now - before); printf("memory grew %ld bytes\n", grew); if (grew > atol(what.c_str() + 7)) { printf("FAIL step %d: that's more than %s\n", (int)next, what.c_str() + 7); exit(1); } }
    }
    else if (what.rfind("web:", 0) == 0) pretendMood = what.substr(4);
    else if (what == "wifi:on") WiFi.now = WL_CONNECTED; else if (what == "wifi:off") WiFi.now = WL_DISCONNECTED;
    else if (what == "card:full") pcCard.limit = pcCard.used(); else if (what.rfind("card:room:", 0) == 0) pcCard.limit = pcCard.used() + atol(what.c_str() + 10); else if (what == "card:roomy") pcCard.limit = SIZE_MAX;
    else if (what.rfind("on-card:", 0) == 0 || what.rfind("never-on-card:", 0) == 0) {
      const bool wanted = what[0] == 'o'; size_t from = what.find(':') + 1, bar = what.find('|'); auto f = pcCard.files.find("/deckos/" + what.substr(from, bar - from)); const bool found = f != pcCard.files.end() && f->second->find(what.substr(bar + 1)) != std::string::npos;
      if (found != wanted) { printf("FAIL step %d: %s, but %s\n", (int)next, what.c_str(), f == pcCard.files.end() ? "there is no such file" : ("it has: " + f->second->substr(0, 200)).c_str()); exit(1); }
    }
    else if (what.rfind("episodes", 0) == 0) { const bool done = what[8] == '-'; for (int i = atoi(what.c_str() + (done ? 14 : 9)); i--;) { uint32_t at = done ? EPISODE_FINISHED : 100; pc::saved["dg_podpos/p" + std::to_string(done) + std::to_string(i)] = std::string((const char*)&at, 4); } }
    else if (what.rfind("room-for:", 0) == 0) { const int room = (int)pc::settingsFree() - 126; if (room < atoi(what.c_str() + 9)) { printf("FAIL step %d: only %d more settings fit\n", (int)next, room); exit(1); } }
    else if (what == "every-file") putEveryFile(); else if (what.rfind("junk:", 0) == 0) { junk = Junk(atoi(what.c_str() + 5)); junk.damageCard(); pretendMood = "junk"; }
    else if (what == "card:out") pcCard.inserted = false; else if (what == "card:in") pcCard.inserted = true;
    else if (setKey(what, keys)) { change(keys); upUs = 1; readyUs = pc::nowUs + 60000; }
    else { printf("I don't know the step \"%s\"\n", what.c_str()); exit(2); }
  }
};

int main(int count, char** words) {
  if (count < 5) { printf("whole_deckos <pictures.ppm> <across> <scale> <steps...>\n"); return 2; }
  Script script; bool fresh = false, newCard = false, oldFolder = false, tutorialOff = false; int tutorialAt = 0; uint32_t startJunk = 0;
  pc::resetReason = ESP_RST_EXT;   // not switched on just now, or every run would begin in the tutorial
  for (int i = 4; i < count; ++i) if (!strcmp(words[i], "fresh")) { fresh = true; pc::resetReason = ESP_RST_POWERON; } else if (!strcmp(words[i], "cold")) pc::resetReason = ESP_RST_POWERON; else if (!strcmp(words[i], "tutorial-off")) tutorialOff = true; else if (!strncmp(words[i], "tutorial-at:", 12)) tutorialAt = atoi(words[i] + 12); else if (!strcmp(words[i], "boot:pager")) { pagerBootMagic = PAGER_BOOT_MAGIC; pc::resetReason = ESP_RST_SW; } else if (!strcmp(words[i], "boot:keyboard")) { keyboardBootMagic = KEYBOARD_BOOT_MAGIC; pc::resetReason = ESP_RST_SW; } else if (!strcmp(words[i], "no-card")) pcCard.inserted = false; else if (!strcmp(words[i], "new-card")) newCard = true; else if (!strcmp(words[i], "one-slot")) pc::oneSlot = true; else if (!strcmp(words[i], "old-folder")) oldFolder = true; else if (!strncmp(words[i], "uptime:", 7)) { uint64_t us = strtoull(words[i] + 7, nullptr, 10) * 1000; pc::bootEpoch -= (time_t)(us / 1000000); pc::nowUs += us; } else if (!strncmp(words[i], "start-junk:", 11)) startJunk = atoi(words[i] + 11); else if (!strncmp(words[i], "start-web:", 10)) pretendMood = words[i] + 10; else script.steps.push_back(words[i]);
  pretendDamage = [](const std::string& text) { return junk.damage(text); };
  makePretendWorld(fresh);
  if (tutorialAt) { TutorialPlace place; place.stepIndex = tutorialStepIndex(tutorialAt); saveTutorialPlace(place); }
  if (tutorialOff) saveMenuFlag("tutorial", false);
  if (startJunk) { junk = Junk(startJunk); putEveryFile(); junk.damageCard(); junk.damageSettings(); pretendMood = "junk"; }
  if (newCard) pcCard.files.clear();
  if (oldFolder) { auto files = pcCard.files; pcCard.files.clear(); for (auto& f : files) pcCard.files["/deckos-gift" + f.first.substr(7)] = f.second; }
  screenCanvas.shown = [] {
    static uint64_t shownUs = 0; const uint64_t wasUpUs = pc::nowUs - shownUs; shownUs = pc::nowUs;
    ++framesShown; shownBeforeThat = shownBefore; shownBefore = lastShown; lastShown = takeShot(); if (filming && film.size() < 60) film.push_back(lastShown);
    auto apart = [](const std::vector<uint8_t>& a, const std::vector<uint8_t>& b) { size_t n = min(a.size(), b.size()), d = 0; for (size_t i = 0; i < n; ++i) d += a[i] != b[i]; return n ? d * 100 / n : 0; };
    if (flash.empty() && wasUpUs < 100000 && apart(shownBefore.rgb, lastShown.rgb) >= 15 && apart(shownBeforeThat.rgb, lastShown.rgb) <= 2 && !shownBeforeThat.rgb.empty()) { char at[64]; snprintf(at, sizeof(at), "a picture flashed by at %.2f s, app %d", pc::nowUs / 1e6 - 60, currentAppIndex); flash = at; }
  };
  M5Cardputer.onUpdate = [&] { ++script.asks; script.step(); };
  std::string ended = "finished";
  try { setup(); for (;;) loop(); } catch (pc::Stop&) {}
  if (script.next < script.steps.size() && script.next + 2 >= script.steps.size() && script.steps.back() == "restarts") { script.next = script.steps.size(); ended = "DeckOS restarted, as it should,"; }
  if (!script.failed && script.next < script.steps.size()) ended = "DeckOS restarted or went to sleep at step " + std::to_string(script.next);
  if (!flash.empty()) printf("FLASH %s\n", flash.c_str());
  printf("%s after %.1f s of DeckOS time, app %d, %u key checks\n", ended.c_str(), pc::nowUs / 1e6 - 60, currentAppIndex, script.asks);
  if (!script.pictures.shots.empty() && strcmp(words[1], "none")) script.pictures.save(words[1], atoi(words[2]), atoi(words[3]));
  fflush(stdout); _exit(script.failed || script.next < script.steps.size() ? 1 : 0);   // background tasks may still hold things: just stop
}
