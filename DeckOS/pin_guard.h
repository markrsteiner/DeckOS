// =====================================================================
//  The PIN check for SHARE FILES and WI-FI UPDATE, with a limit on wrong guesses: after 5 wrong PINs nobody gets in for a
//  minute, not even with the right one, and every further 5 double the wait (up to 15 minutes). The count lasts as long as
//  the screen is open. A right PIN doesn't clear it, or someone could guess on while the owner is using the page.
//  Also here: requests that change something must come from DeckOS's own page, not from another website.
//  No hardware here: tested in ralph/tests/test_network_access.cpp.
// =====================================================================
#pragma once
#include <stdint.h>
#include <stdio.h>

struct PinGuard {
  static constexpr uint8_t TRIES = 5;
  static constexpr uint32_t FIRST_WAIT_MS = 60000, LONGEST_WAIT_MS = 15 * 60000;
  uint8_t wrongTries = 0;
  bool waiting = false;
  uint32_t waitStartMs = 0, waitMs = 0;

  bool locked(uint32_t nowMs) {
    if (waiting && nowMs - waitStartMs >= waitMs) waiting = false;
    return waiting;
  }
  void wrongPin(uint32_t nowMs) {
    if (locked(nowMs) || ++wrongTries < TRIES) return;
    wrongTries = 0;
    waitMs = waitMs == 0 ? FIRST_WAIT_MS : waitMs * 2 < LONGEST_WAIT_MS ? waitMs * 2 : LONGEST_WAIT_MS;
    waitStartMs = nowMs;
    waiting = true;
  }
  uint32_t secondsLeft(uint32_t nowMs) { return locked(nowMs) ? (waitMs - (nowMs - waitStartMs) + 999) / 1000 : 0; }
};

// True when this request carries the right PIN. Says nothing to the browser: an upload is checked before its first byte is
// kept, and that is too early to answer. A request without a PIN (every browser's first one) is not a wrong guess.
template <class Server>
bool pinAccepted(Server& server, PinGuard& guard, const char* user, const char* pin, uint32_t nowMs) {
  if (guard.locked(nowMs) || !server.hasHeader("Authorization")) return false;
  if (server.authenticate(user, pin)) return true;
  guard.wrongPin(nowMs);
  return false;
}

// The same check for a page: when it fails, the browser is asked for the PIN or told how long to wait.
template <class Server, class AskForPin>
bool pinAcceptedOrAnswered(Server& server, PinGuard& guard, const char* user, const char* pin, uint32_t nowMs, AskForPin askForPin) {
  if (pinAccepted(server, guard, user, pin, nowMs)) return true;
  if (guard.locked(nowMs)) {
    char seconds[12], message[72];
    snprintf(seconds, sizeof(seconds), "%lu", (unsigned long)guard.secondsLeft(nowMs));
    snprintf(message, sizeof(message), "Too many wrong PINs. Try again in %s seconds.", seconds);
    server.sendHeader("Retry-After", seconds);
    server.send(429, "text/plain", message);
  } else askForPin();
  return false;
}

// A browser remembers the PIN and adds it to every request, even one that some other website started. For requests that
// change something, browsers also say which site started them: it has to be this very page. Programs that aren't browsers
// send no Origin, and nobody else's website can use those. Needs "Origin" in collectHeaders().
template <class Server>
bool startedByOwnPage(Server& server) {
  if (!server.hasHeader("Origin")) return true;
  const auto origin = server.header("Origin");
  const auto host = server.hostHeader();
  return host.length() > 0 && origin.length() == host.length() + 7 && origin.startsWith("http://") && origin.endsWith(host.c_str());
}
