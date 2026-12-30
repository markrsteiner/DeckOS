// What the pretend internet answers. Everything here is invented: the weather, planes, games and news never happened.
#pragma once
#include <math.h>
inline std::string pretendTime(int minutesFromNow, const char* format) {   // in UTC
  time_t when = pcTime(nullptr) + minutesFromNow * 60; struct tm t; gmtime_r(&when, &t); char text[48]; strftime(text, sizeof(text), format, &t); return text;
}
inline std::string pretendLocalTime(int minutesFromNow, const char* format) {
  time_t when = pcTime(nullptr) + minutesFromNow * 60; struct tm t; localtime_r(&when, &t); char text[48]; strftime(text, sizeof(text), format, &t); return text;
}
inline std::string pretendCalendar() {
  auto event = [](int minutes, const char* title) { return "BEGIN:VEVENT\r\nUID:" + std::to_string(minutes) + "\r\nDTSTART:" + pretendTime(minutes, "%Y%m%dT%H%M%SZ") + "\r\nSUMMARY:" + title + "\r\nEND:VEVENT\r\n"; };
  return "BEGIN:VCALENDAR\r\nVERSION:2.0\r\n" + event(16, "Call the made-up plumber about the kitchen sink") + event(26 * 60, "Lunch") + "END:VCALENDAR\r\n";
}
inline int pretendSky = 3; inline bool pretendDay = true;   // the weather code outside, and whether the sun is up
inline std::string pretendWeather() {
  auto list = [](int count, auto value) { std::string all = "["; for (int i = 0; i < count; ++i) all += (i ? "," : "") + value(i); return all + "]"; };
  auto number = [](double value) { char text[16]; snprintf(text, sizeof(text), "%.1f", value); return std::string(text); };
  static const int hourCodes[12] = { 3, 3, 61, 63, 63, 71, 73, 73, 71, 2, 1, 0 }, dayCodes[5] = { 63, 73, 0, 45, 95 };
  return "{\"latitude\":40.78,\"longitude\":-73.97,\"current_units\":{\"time\":\"iso8601\",\"temperature_2m\":\"F\"},\"current\":{\"time\":\"" + pretendLocalTime(0, "%Y-%m-%dT%H:%M") +
    "\",\"interval\":900,\"temperature_2m\":37.4,\"apparent_temperature\":28.9,\"relative_humidity_2m\":81,\"weather_code\":" + std::to_string(pretendSky) + ",\"wind_speed_10m\":14.2,\"is_day\":" + (pretendDay ? "1" : "0") + "},\"hourly_units\":{\"time\":\"iso8601\"},\"hourly\":{\"time\":" +
    list(12, [](int i) { return "\"" + pretendLocalTime(i * 60, "%Y-%m-%dT%H:00") + "\""; }) + ",\"temperature_2m\":" + list(12, [&](int i) { return number(38 - i * 1.7); }) +
    ",\"weather_code\":" + list(12, [](int i) { return std::to_string(hourCodes[i]); }) + ",\"precipitation_probability\":" + list(12, [](int i) { return std::to_string(i < 2 ? 10 : i < 9 ? 100 - i * 6 : 0); }) +
    "},\"daily_units\":{\"time\":\"iso8601\"},\"daily\":{\"time\":" + list(5, [](int i) { return "\"" + pretendLocalTime(i * 1440, "%Y-%m-%d") + "\""; }) + ",\"weather_code\":" + list(5, [](int i) { return std::to_string(dayCodes[i]); }) +
    ",\"temperature_2m_max\":" + list(5, [&](int i) { return number(39 - i * 9); }) + ",\"temperature_2m_min\":" + list(5, [&](int i) { return number(24 - i * 8); }) + ",\"precipitation_probability_max\":[95,80,0,null,60]}}";
}
inline std::string pretendPlanes(const std::string& url) {   // .../point/<latitude>/<longitude>/<miles>
  double latitude = 0, longitude = 0; sscanf(url.c_str() + url.find("/point/") + 7, "%lf/%lf", &latitude, &longitude);
  std::string all;
  for (int i = 0; i < 24; ++i) {
    double miles = 2.5 + i * 2.1, direction = i * 2.4, up = miles / 60 * cos(direction), across = miles / 60 * sin(direction) / 0.76;
    char plane[320];
    snprintf(plane, sizeof(plane), "%s{\"hex\":\"a000%02x\",\"type\":\"adsb_icao\",\"flight\":\"XYZ%d  \",\"r\":\"N0%02dAB\",\"t\":\"%s\",\"alt_baro\":%s,\"gs\":%.1f,\"track\":%.2f,\"baro_rate\":%d,\"lat\":%.6f,\"lon\":%.6f,\"mlat\":[],\"seen\":0.3}",
             i ? "," : "", i, 100 + i * 37, i, i % 3 ? "B738" : i % 2 ? "C172" : "A21N", i % 7 == 6 ? "\"ground\"" : std::to_string(1800 + i * 1450).c_str(), i % 7 == 6 ? 8.0 : 140.0 + i * 12, fmod(i * 67.0, 360), i % 2 ? -900 : 1200, latitude + up, longitude + across);
    all += plane;
  }
  return "{\"ac\":[" + all + "],\"msg\":\"No error\",\"now\":1,\"total\":24}";
}
inline std::string pretendScores() {
  std::string page = "<html><head><title>Scores</title></head><body><a href=\"/all/" + pretendLocalTime(-1440, "%Y-%m-%d") + "/\">Yesterday</a><a href=\"/all/" + pretendLocalTime(0, "%Y-%m-%d") + "/\">Today</a><a href=\"/all/" + pretendLocalTime(1440, "%Y-%m-%d") + "/\">Tomorrow</a>";
  auto league = [&](const char* id) { page += std::string("<div class=\"text-center font-bold\" id=\"") + id + "\">" + id + "</div>"; };
  auto game = [&](const char* status, const char* first, const char* second) {
    page += std::string("<a class=\"text-fg no-underline\" href=\"/game\"><div>+-----------+</div><div>| ") + status + " |</div><div>| " + first + " |</div><div>| " + second + " |</div><div>+-----------+</div></a>"; };
  league("nfl"); game("Q3 4:12", "BAL 17", "PIT 20"); game("8:20 PM ET", "DAL 9-6", "NYG 4-11");
  league("nba"); game("Final/OT", "LAL 121", "BOS 118"); game("Half", "MIA 55", "CHI 61"); game("7:30 PM ET", "DEN 22-9", "PHX 18-13"); game("10:00 PM ET", "NYK 20-12", "GSW 17-15");
  league("nhl"); game("2nd 11:05", "NYR 1", "MTL 0"); game("Final", "SEA 2", "VGK 5");
  league("premier-league"); game("FT", "ARS 2", "MUN 2"); game("67'", "LIV 1", "CHE 0");
  league("ncaa-mb"); game("Final", "16 UCONN 71", "4 KANSAS 88"); game("9:00 PM ET", "23 SAINT MARY'S 11-2", "GONZAGA 12-1");
  return page + "</body></html>";
}
inline std::string pretendNews(const std::string& url) {
  static const char* const stories[][2] = {
    { "Village bakery wins prize for the world's flattest cake", "Judges called it \"a triumph of not rising\". The baker says the oven door was open the whole time." },
    { "Lighthouse keeper finds 200 lost umbrellas &amp; one very happy goat", "The goat had been missing since spring and appears to have gained weight." },
    { "Scientists teach octopus to play the drums, neighbours not amused", "A second concert is planned for Friday. Earplugs will be handed out at the door, the aquarium said." },
    { "Caf\xc3\xa9 opens on top of a glacier", "Everything on the menu is served cold. Reviews so far are warm." },
    { "Town votes to keep its crooked clock tower exactly as crooked as it is", "An engineer had offered to straighten it for free. <b>87 percent</b> said no." },
    { "Rain delays the national puddle-jumping final", "Officials admit they did not see the irony coming." } };
  int source = url.find("bbci") != url.npos ? 0 : url.find("aljazeera") != url.npos ? 1 : url.find("lemonde") != url.npos ? 2 : url.find("dw.com") != url.npos ? 3 : 4;
  std::string all = "<?xml version=\"1.0\" encoding=\"UTF-8\"?><rss version=\"2.0\"><channel><title>Made-up news</title>";
  for (int i = 0; i < 6; ++i) {
    const auto& story = stories[(i + source) % 6];
    std::string title = source ? std::string("Report ") + std::to_string(source * 10 + i) + ": " + story[0] : story[0];
    all += "<item><title><![CDATA[" + title + "]]></title><description><![CDATA[" + story[1] + "]]></description><link>https://news.example/" + std::to_string(source * 10 + i) +
           "</link><pubDate>" + pretendTime(-(i * 95 + source * 13 + 4), "%a, %d %b %Y %H:%M:%S GMT") + "</pubDate></item>";
  }
  return all + "</channel></rss>";
}
inline std::string pretendPodcast() {
  static const char* const titles[] = { "The one where nobody brought snacks", "Ep. 212: How to lose a chess game to a pigeon, with a very special guest from next door", "Listener mail &amp; one apology", "We finally read the manual" };
  std::string all = "<?xml version=\"1.0\"?><rss><channel><title>Pretend show</title>";
  for (int i = 0; i < 24; ++i) all += "<item><title>" + std::string(titles[i % 4]) + "</title><pubDate>" + pretendTime(-(i * 7 + 1) * 1440, "%a, %d %b %Y %H:%M:%S GMT") + "</pubDate><itunes:duration>" + (i % 3 ? "00:20:00" : "1:20:00") +
    "</itunes:duration><enclosure url=\"https://sound.example/episode" + std::to_string(i) + ".mp3\" length=\"" + std::to_string(16000 * (i % 3 ? 1200 : 4800)) + "\" type=\"audio/mpeg\"/></item>";
  return all + "</channel></rss>";
}
inline const std::string& pretendTone(bool withTitles) {   // a 1 kHz tone; a station also says what it's playing now and then
  static const std::string tone((const char*)testToneMp3, sizeof(testToneMp3));
  static const std::string station = [] {
    std::string all; std::string title = "StreamTitle='The Pretend Band - Song About a Toaster';"; title.resize((title.size() + 15) / 16 * 16, '\0');
    for (int block = 0; block < 64; ++block) { for (int i = 0; i < 8192; ++i) all += tone[(block * 8192 + i) % tone.size()]; all += block % 8 ? std::string(1, '\0') : std::string(1, (char)(title.size() / 16)) + title; }
    return all; }();
  return withTitles ? station : tone;
}
// How the internet behaves: "ok"; "gone" nobody answers; "error" 503; "hotel" a sign-in page instead of the answer; "cut" half an answer;
// "empty" a proper answer with nothing in it; "long" a proper answer with very long words and names
inline std::string pretendMood = "ok";
inline std::string (*pretendDamage)(const std::string&) = nullptr;   // web:junk: a proper answer with damage in it (pretend_junk.h)
inline const char* const longText = "Pneumonoultramicroscopicsilicovolcanoconiosis und die Donaudampfschifffahrtsgesellschaftskapitaensmuetzenabzeichen: a name that goes on, and on, and really never seems to stop at all";
inline std::string pretendTrouble(const std::string& url, std::string body, int& status) {
  auto has = [&](const char* part) { return url.find(part) != url.npos; }; const std::string& mood = pretendMood;
  auto swap = [&](const std::string& from, const std::string& to) { for (size_t p = 0; (p = body.find(from, p)) != body.npos; p += to.size()) body.replace(p, from.size(), to); };
  if (mood == "gone") { status = -1; return ""; } if (mood == "error") { status = 503; return "<html>Service unavailable</html>"; } if (mood == "hotel") return "<html><head><title>Welcome to the Pretend Hotel</title></head><body>Please sign in to use the Wi-Fi.</body></html>";
  if (mood == "junk") return pretendDamage(body); if (mood == "cut") return body.substr(0, body.size() / 2);
  if (mood == "empty") {
    if (has("open-meteo") || has("ntfy")) return "{}"; if (has("adsb.lol")) return "{\"ac\":[],\"msg\":\"No error\",\"now\":1,\"total\":0}"; if (has("adsbdb")) return "{\"response\":\"unknown callsign\"}"; if (has("itunes")) return "{\"resultCount\":0,\"results\":[]}";
    if (has("calendar")) return "BEGIN:VCALENDAR\r\nVERSION:2.0\r\nEND:VCALENDAR\r\n"; if (has("plaintextsports")) return "<html><body>No games today</body></html>"; if (has("zippopotam")) return "{}"; return "<?xml version=\"1.0\"?><rss><channel><title>Nothing</title></channel></rss>";
  }
  if (mood == "long") {
    const std::string name = longText; swap("<![CDATA[", "<![CDATA[" + name + " "); swap("<item><title>The", "<item><title>" + name); swap("<item><title>We", "<item><title>" + name); swap("Pretend Podcast Hour", name); swap("Made-Up Springs", name.substr(0, 60)); swap("Call the made-up plumber", name + name); swap("Lunch", name);
    swap("BAL 17", "SOUTHEASTERN LOUISIANA STATE 117"); swap("PIT 20", "NORTH CAROLINA A&amp;T AGGIES 120"); swap("Q3 4:12", "Postponed because of a very wet field"); swap("Denver", name.substr(0, 60)); swap("B738", "B738-LONGTYPE"); swap("XYZ", "LONGCALLSIGN"); swap("37.4", "-137.4"); swap("14.2", "1114.2");
  }
  return body;
}
inline pc::Stream answerListener(const std::string& url, uint64_t from) {
  if (pretendMood == "gone") { pc::Stream none; return none; } if (pretendMood == "error" || pretendMood == "empty") { pc::Stream no; no.head = "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\n\r\n"; return no; } if (pretendMood == "hotel") { pc::Stream page; page.head = "HTTP/1.1 200 OK\r\nContent-Type: text/html\r\n\r\n<html>Please sign in to use the Wi-Fi.</html>"; return page; }
  pc::Stream stream; bool episode = url.find("sound.example") != url.npos;
  stream.sound = &pretendTone(!episode); stream.from = from; if (episode) { stream.length = 16000 * 1200; stream.bytesPerSecond = 60000; }
  stream.head = std::string(from ? "HTTP/1.1 206 Partial Content" : "HTTP/1.1 200 OK") + "\r\nContent-Type: " + (pretendMood == "aac" ? "audio/aacp" : "audio/mpeg") + "\r\n" + (episode ? "Content-Length: " + std::to_string(stream.length - from) : "icy-metaint: 8192\r\nicy-br: 128") + "\r\n\r\n";
  if (pretendMood == "junk") { if (pretendDamage("").size() % 2) stream.head = pretendDamage(stream.head); static std::vector<std::unique_ptr<std::string>> kept; std::string bad; for (size_t at = 0; at < stream.sound->size(); at += 40000) bad += pretendDamage(stream.sound->substr(at, 40000)); if (bad.empty()) bad = "?"; kept.push_back(std::make_unique<std::string>(bad)); stream.sound = kept.back().get(); }
  return stream;
}
inline pc::Reply answerRequest(const std::string& url) {
  auto has = [&](const char* part) { return url.find(part) != url.npos; };
  pc::Reply reply; reply.status = 200; reply.headers["Content-Type"] = "text/plain";
  if (has("calendar.example")) reply.body = pretendCalendar();
  else if (has("ntfy.sh")) reply.body = "{}";
  else if (has("open-meteo")) reply.body = pretendWeather();
  else if (has("zippopotam")) reply.body = "{\"post code\": \"00000\", \"country\": \"United States\", \"places\": [{\"place name\": \"Made-Up Springs\", \"longitude\": \"-73.97\", \"state\": \"New York\", \"state abbreviation\": \"NY\", \"latitude\": \"40.78\"}]}";
  else if (has("adsb.lol")) reply.body = pretendPlanes(url);
  else if (has("adsbdb")) reply.body = "{\"response\":{\"flightroute\":{\"origin\":{\"iata_code\":\"DEN\",\"icao_code\":\"KDEN\",\"municipality\":\"Denver\"},\"destination\":{\"iata_code\":\"JFK\",\"icao_code\":\"KJFK\",\"municipality\":\"New York\"}}}}";
  else if (has("ipwho.is")) reply.body = "{\"success\":true,\"latitude\":40.78,\"longitude\":-73.97,\"city\":\"Made-Up Springs\"}";
  else if (has("plaintextsports")) reply.body = pretendScores();
  else if (has("bbci") || has("aljazeera") || has("lemonde") || has("dw.com") || has("channelnewsasia")) reply.body = pretendNews(url);
  else if (has("itunes.apple")) reply.body = "{\"resultCount\":2,\"results\":[{\"collectionName\":\"Pretend Podcast Hour\",\"feedUrl\":\"https://feeds.example/one\"},{\"collectionName\":\"Another Made-Up Show About Sandwiches\",\"feedUrl\":\"https://feeds.example/two\"}]}";
  else if (has("sound.example")) { reply.headers["Content-Type"] = "audio/mpeg"; const std::string& tone = pretendTone(false); while (reply.body.size() < 1600000) reply.body += tone; }   // a download: 100 seconds
  else if (has("rss") || has("feeds.")) reply.body = pretendPodcast();
  else reply.status = 404;
  if (reply.status == 200 && pretendMood != "ok") reply.body = pretendTrouble(url, reply.body, reply.status);
  return reply;
}
