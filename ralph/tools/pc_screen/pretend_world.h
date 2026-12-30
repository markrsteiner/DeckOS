// The made-up owner, card and internet for the PC pictures. Everything here is invented.
#pragma once
#include "pretend_internet.h"
inline void makePretendWorld(bool fresh) {
  pc::hears = [](uint64_t sample) { double t = sample / 16000.0, loud = fmod(t, 1.4) < 1.0 ? fabs(sin(t * 9)) * 0.5 + 0.1 : 0.01; return (int16_t)(9000 * loud * (sin(t * 6.2832 * 170) + 0.6 * sin(t * 6.2832 * 510) + 0.3 * sin(t * 6.2832 * 1190))); };   // someone talking, more or less
  pc::web = answerRequest; pc::listen = answerListener;
  if (fresh) return;
  Preferences settings; settings.begin("dg_core");
  settings.putBool("setupDone", true); settings.putUChar("calLead", 15); settings.putString("wifiName", "Pretend Wi-Fi"); settings.putString("wifiPass", "made-up-password");
  settings.putBool("locSet", true); settings.putFloat("homeLat", 40.78f); settings.putFloat("homeLon", -73.97f); settings.putString("locLabel", "Central Park");
  auto file = [](const char* path, const std::string& text) { pcCard.files[path] = std::make_shared<std::string>(text); };
  file("/deckos/calendar.txt", "https://calendar.example/private.ics\n");
  std::string song; for (int i = 0; i < 16; ++i) song += pretendTone(false);   // 32 s
  for (const char* name : { "The Pretend Band - Song About a Toaster", "The Pretend Band - B Side", "Nobody - A very long title that goes on and on and does not stop", "zz last one" }) file((std::string("/deckos/music/") + name + ".mp3").c_str(), song);
  if (pretendMood == "long") {   // start-web:long: long names on the card and for the Wi-Fi too
    const std::string name = "Donaudampfschifffahrtsgesellschaftskapitaen and the very long name of nearly everything";
    settings.putString("wifiName", "The Wi-Fi with 32 letters in it!"); settings.putString("locLabel", "Llanfairpwllgwyngyllgogerychwyrndrobwll");
    file(("/deckos/notes/" + name + ".md").c_str(), "# " + name + "\n\n" + name + name + "\n"); file(("/deckos/recordings/" + name + ".wav").c_str(), std::string(64000, '\0'));
    file("/deckos/radio/stations.txt", "KLONGNAME|1234.5 FM|" + name + "|https://radio.example/long\n" + "WVNP|89.9 FM|WV Public Radio|https://radio.example/short\n"); file(("/deckos/music/" + name + " " + name + ".mp3").c_str(), song);
  }
  file("/deckos/countdowns.txt", "# made-up dates\n2027-01-02|Dentist\n1990-03-14|Pi day|yearly\n2027-07-20|The very long name of a holiday that never ends\n2026-12-01|Old concert\n2026-12-31|New Year's Eve|yearly\n");
}
