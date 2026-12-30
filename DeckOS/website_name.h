// =====================================================================
//  What the log may say about a web link: only which website it is. The rest of a link can hold a personal key (private
//  podcasts and stations), a password or a place, and the log can be read from the SD card, over USB and in SHARE FILES.
//    logf(LEVEL_INFO, "WEB", "opening %s", WebsiteName(url).text);   ->   "opening https://example.com"
//  No hardware here: tested in ralph/tests/test_log_privacy.cpp.
// =====================================================================
#pragma once
#include <string.h>

struct WebsiteName {
  char text[64];
  explicit WebsiteName(const char* link) {
    const char* scheme = !strncmp(link, "https://", 8) ? "https://" : !strncmp(link, "http://", 7) ? "http://" : nullptr;
    if (!scheme) { strcpy(text, "(not a web link)"); return; }
    const char* start = link + strlen(scheme);
    const char* end = start + strcspn(start, "/?#\\");
    for (const char* c = start; c < end; ++c) if (*c == '@') start = c + 1;   // "name:password@website"
    size_t used = strlen(scheme);
    memcpy(text, scheme, used);
    while (start < end && used < sizeof(text) - 1) text[used++] = *start++;
    text[used] = 0;
  }
  template <class Text> explicit WebsiteName(const Text& link) : WebsiteName(link.c_str()) {}
};
