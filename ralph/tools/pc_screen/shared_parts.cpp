// The bars, lists, pop-ups and message panels every DeckOS screen shares, with the longest words they really get.
#include "gallery.h"
uint8_t screenBrightness = 100;
static void list(const char* title, int selected, bool tabs) {
  pc::nowUs += 1000000; clearScreen(); drawStatusBar(title);
  static const char* names[] = { "All", "Starred", "Recent" };
  if (tabs) drawTabRow(names, 3, 1);
  const char* rows[][2] = { { "BBC World Service", "News" }, { "A station with a really long name that never ends", "ROCK" }, { "KDKA", "Pittsburgh" }, { "Wi-Fi", "Connected" }, { "Jgpqy descenders", "12:42p" }, { "Radio Paradise", "192k" }, { "SomaFM", "x" } };
  int top = tabs ? 34 : 20, height = 16, shown = (CONTENT_BOTTOM - top) / height;
  beginListRows(top, height, selected);
  for (int i = 0; i < shown; ++i) drawListRow(top + i * height, height, i == selected, rows[i][0], rows[i][1], theme.normal, theme.info, 70);
  drawScrollbar(top, shown * height, 2, shown, 20);
}
static int passed = 0, failed = 0;
static void check(bool ok, const std::string& what) { if (ok) ++passed; else { ++failed; printf("FAIL %s\n", what.c_str()); } }
static int pixels(int color, int left, int top, int right, int bottom) {
  const uint8_t* all = (const uint8_t*)screenCanvas.getBuffer(); int count = 0;
  for (int y = top; y < bottom; ++y) for (int x = left; x < right; ++x) { uint8_t two = all[(y * SCREEN_WIDTH + x) / 2]; count += (x & 1 ? two & 15 : two >> 4) == color; }
  return count;
}
static int checkAll(const char* controlsFile) {
  startPretendCardputer();
  std::ifstream in(controlsFile); std::string line; int twoColumns = 0;
  while (std::getline(in, line)) {
    size_t bar = line.rfind('|'); std::string first = line.substr(0, bar), second = line.substr(bar + 1);
    check(first.size() < sizeof(screenHints[0]) && second.size() < sizeof(screenHints[1]), "too long to keep: " + line);
    drawHintBarPages(first.c_str(), second.c_str());
    char buffer[2][96]; SheetPart parts[SHEET_MAX_PARTS]; int count = collectSheetParts(buffer, parts); SheetLayout layout = layoutSheet(parts, count);
    check(count < SHEET_MAX_PARTS && layout.partCount == count, "a key is missing on the controls card: " + line);
    for (int i = 0; i < count; ++i) check(sheetPartWidth(parts[i]) <= layout.width - 12 && (layout.columns == 1 || sheetPartWidth(parts[i]) <= layout.columnWidth), "wider than its column: " + line);
    check(layout.top > STATUS_BAR_HEIGHT && layout.top + layout.height <= SCREEN_HEIGHT && (int)screenCanvas.textWidth(sheetGlobalText()) <= layout.width - 10, "card off the screen: " + line);
    twoColumns += layout.columns == 2;
  }
  check(twoColumns > 0, "no card ever uses two columns");
  for (const char* question : { "Finish?", "Throw away the answers so far and start again?", "12 items are not answered. They will be left off the list. Finish?", "Delete \"A note title that goes on and on and on until it is far too long for any small screen to show\"?" }) {
    clearScreen(); drawMessagePanel("QUESTION", question, "OK/Y = YES     N/DEL = NO", true, false);
    check(pixels(SLOT_INFO, 16, 40, 224, 115) > 250, std::string("no YES and NO under: ") + question);
    check(pixels(SLOT_INFO, 0, 0, 22, SCREEN_HEIGHT) + pixels(SLOT_NORMAL, 0, 0, 22, SCREEN_HEIGHT) + pixels(SLOT_INFO, 218, 0, 240, SCREEN_HEIGHT) + pixels(SLOT_NORMAL, 218, 0, 240, SCREEN_HEIGHT) == 0, std::string("touches the edge: ") + question);
  }
  printf("shared screens: %d passed, %d failed, %d cards with two columns\n", passed, failed, twoColumns);
  return failed ? 1 : 0;
}
int main(int argc, char** argv) {
  if (argc > 2 && !strcmp(argv[1], "check")) return checkAll(argv[2]);
  std::string folder = argc > 1 ? argv[1] : ".";
  startPretendCardputer(); Gallery g;
  auto panel = [&](const char* bar, const char* title, const char* one, const char* two, bool warning) { clearScreen(); drawStatusBar(bar); drawMessagePanel(title, one, two, warning, false); g.add(); };
  for (int t : { 4, 0, 1, 2, 3 }) {
    applyTheme(t);
    list("RADIO", 1, true); g.add();
    panel("SETTINGS", "WI-FI", "Forget A Long Network Name 5G?", "OK/Y = YES     N/DEL = NO", true);
    clearScreen(); drawStatusBar("NOTES"); drawHintBarPages("OK open  N new  R rename", "D delete  TAB sort"); paintSheetOverCanvas(SHEET_CONTROLS); g.add(); releaseSheetRows();
    list("PODCASTS", 0, false); drawToast("Added to your starred stations"); g.add();
  }
  g.save((folder + "/themes.ppm").c_str(), 4, 1);
  applyTheme(THEME_SLATE);
  panel("GROCERY", "GROCERY", "Send to your phone over the internet (ntfy.sh)?", "OK/Y = YES     N/DEL = NO", false);
  panel("GROCERY", "FINISH EARLY", "12 items are not answered. They will be left off the list. Finish?", "OK/Y = YES     N/DEL = NO", true);
  panel("GROCERY", "START OVER", "Throw away the answers so far and start again?", "OK/Y = YES     N/DEL = NO", true);
  panel("RADIO", "RADIO", "A Long Station Name restarted the Cardputer. Try?", "OK/Y = YES     N/DEL = NO", false);
  panel("VOICE NOTE", "SAVED, NOT SENT", "Couldn't verify the website", "It's in RECORDER", true);
  panel("NOTES", "DELETE NOTE", "Delete \"The one with a very long title indeed\"?", "OK/Y = YES     N/DEL = NO", true);
  clearScreen(); drawStatusBar("WEATHER"); drawScreenState(SCREEN_LOADING, "Getting the forecast"); g.add();
  clearScreen(); drawStatusBar("HEADLINES"); drawScreenState(SCREEN_OFFLINE, ""); g.add();
  WiFi.now = WL_DISCONNECTED; M5Cardputer.Power.level = 8; pc::nowUs += 60000000ull;
  clearScreen(); drawStatusBar("DAYS UNTIL"); drawFreshness(SCREEN_WIDTH - 6, 20, false, true, 1798743000); g.add();
  M5Cardputer.Power.level = 100; M5Cardputer.Power.charging = true; pc::nowUs += 60000000ull;
  clearScreen(); drawStatusBar("A TITLE THAT IS MUCH TOO LONG FOR THE BAR"); drawFreshness(SCREEN_WIDTH - 6, 20, true, false, 1798743000); g.add();
  drawHintBarPages("OK open  L last list  P phone setup  E edit the list  N new  R rename", "D delete  TAB sort  X remove  S star  / search  Any key: list  \\ settings");
  clearScreen(); drawStatusBar("GROCERY"); paintSheetOverCanvas(SHEET_CONTROLS); g.add(); releaseSheetRows();
  clearScreen(); drawStatusBar("GROCERY"); paintHintBar("OK open  N new  R rename  D delete");
  drawTogglePill(230, 30, true); drawTogglePill(230, 46, false); drawTogglePill(230, 62, true, true); drawSliderBar(20, 30, 120, 8, 0.6f, theme.accent); drawProgressBar(20, 50, 120, 8, 0.4f, theme.good); drawProgressRing(60, 90, 20, 5, 0.7f, theme.accent); drawWifiIcon(100, 90); g.add();
  g.save((folder + "/shared.ppm").c_str(), 3, 2);
}
