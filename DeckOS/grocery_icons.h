// =====================================================================
//  GROCERY icons: a small flat picture for each item (a jug for milk, a banana for bananas...).
//
//  Drawn from plain shapes (circles, boxes, triangles, lines) on any canvas that has the M5GFX drawing calls, so the same
//  code draws on the Cardputer's screen and, in ralph/tools/grocery_icon_preview.cpp, into a PNG on the PC.
//  Everything is laid out on a 48-unit grid around the centre (about -22 to +22) and scales to any pixel size.
//  Only the palette colours of the theme are used, so the pictures follow the theme.
// =====================================================================
#pragma once
#include <math.h>
#include <stdint.h>
#include "grocery_logic.h"

struct GroceryIconColors {
  uint16_t white, grey, dark;          // dark = what is behind the picture (cut-outs use it)
  uint16_t red, orange, green, blue, sky;
  uint16_t ink, black;
};

template <class Canvas>
class GroceryPen {
 public:
  GroceryPen(Canvas& canvas, int centerX, int centerY, int size, const GroceryIconColors& colors)
      : c(canvas), centerX(centerX), centerY(centerY), unit(size / 48.0f), k(colors) {}

  void draw(GroceryIcon icon) {
    switch (icon) {
      case ICON_MILK_JUG: milkJug(); break;
      case ICON_CARTON_MILK: carton(k.white, k.blue, 0); break;
      case ICON_CARTON_CREAM: carton(k.white, k.sky, 0); break;
      case ICON_CARTON_CHOCOLATE: carton(k.white, k.grey, 3); break;
      case ICON_JUICE_ORANGE: carton(k.white, k.orange, 1); break;
      case ICON_JUICE_APPLE: carton(k.white, k.green, 2); break;
      case ICON_JUICE_BOX: juiceBox(); break;
      case ICON_EGGS: eggs(); break;
      case ICON_BREAD: bread(); break;
      case ICON_BUNS: bun(); break;
      case ICON_HOT_DOG_BUNS: hotDog(true); break;
      case ICON_HOT_DOG: hotDog(false); break;
      case ICON_TORTILLAS: tortillas(); break;
      case ICON_CEREAL: cerealBox(); break;
      case ICON_COFFEE_POD: coffeePod(); break;
      case ICON_CRACKERS_SQUARE: squareCracker(); break;
      case ICON_CRACKERS_ROUND: roundCracker(); break;
      case ICON_OIL_GREEN: oilBottle(k.green); break;
      case ICON_OIL_GOLD: oilBottle(k.orange); break;
      case ICON_OIL_SPRAY: sprayCan(); break;
      case ICON_SYRUP: syrup(); break;
      case ICON_PANCAKES: pancakes(); break;
      case ICON_WAFFLE: waffle(); break;
      case ICON_PACKET: packet(); break;
      case ICON_BOX_RICE: riceBox(); break;
      case ICON_BOX_MAC: macBox(); break;
      case ICON_SOUP_BOWL: bowl(false); break;
      case ICON_RICE_BOWL: bowl(true); break;
      case ICON_POUCH: pouch(); break;
      case ICON_JAR_PEANUT_BUTTER: jar(k.orange, k.red, 0); break;
      case ICON_JAR_JELLY: jar(k.red, k.sky, 1); break;
      case ICON_JAR_PICKLES: jar(k.green, k.orange, 2); break;
      case ICON_JAR_OLIVES: jar(k.green, k.red, 3); break;
      case ICON_VANILLA: vanilla(); break;
      case ICON_FLOUR_SACK: sack(false); break;
      case ICON_SUGAR_SACK: sack(true); break;
      case ICON_CHOCOLATE: chocolateBar(); break;
      case ICON_PEANUTS: peanuts(); break;
      case ICON_ALMONDS: almonds(); break;
      case ICON_BANANA: banana(); break;
      case ICON_APPLE: apple(); break;
      case ICON_GRAPES: grapes(); break;
      case ICON_STRAWBERRY: strawberry(); break;
      case ICON_BLUEBERRIES: berries(k.sky, k.ink, false); break;
      case ICON_RASPBERRIES: berries(k.red, k.white, true); break;
      case ICON_BLACKBERRIES: berries(k.black, k.grey, true); break;
      case ICON_LEMON: lemon(); break;
      case ICON_MANDARIN: mandarin(); break;
      case ICON_AVOCADO: avocado(); break;
      case ICON_TOMATO: tomato(); break;
      case ICON_SALAD: salad(); break;
      case ICON_POTATO: potato(); break;
      case ICON_ONION: onion(); break;
      case ICON_BELL_PEPPER: bellPepper(); break;
      case ICON_BROCCOLI: broccoli(); break;
      case ICON_CUCUMBER: cucumber(); break;
      case ICON_CARROTS: carrots(); break;
      case ICON_CELERY: celery(); break;
      case ICON_GARLIC: garlic(); break;
      case ICON_ZUCCHINI: zucchini(); break;
      case ICON_JALAPENO: jalapeno(); break;
      case ICON_YOGURT: yogurt(); break;
      case ICON_CHEESE_WEDGE: cheeseWedge(); break;
      case ICON_CHEESE_SLICES: cheeseSlices(); break;
      case ICON_CHEESE_SHREDS: cheeseShreds(); break;
      case ICON_STRING_CHEESE: stringCheese(); break;
      case ICON_BUTTER: butter(); break;
      case ICON_DELI_MEAT: deliMeat(); break;
      case ICON_MOZZARELLA: mozzarella(); break;
      case ICON_SQUEEZE_KETCHUP: squeezeBottle(k.red, k.white); break;
      case ICON_SQUEEZE_MUSTARD: squeezeBottle(k.orange, k.white); break;
      case ICON_SQUEEZE_MAYO: squeezeBottle(k.white, k.sky); break;
      case ICON_SQUEEZE_BBQ: squeezeBottle(k.grey, k.red); break;
      case ICON_DRESSING: dressingBottle(); break;
      case ICON_CINNAMON_ROLLS: cinnamonRoll(); break;
      case ICON_DOUGH_TUBE: doughTube(); break;
      case ICON_HASH_BROWNS: hashBrowns(); break;
      case ICON_FRIES: fries(); break;
      case ICON_CHICKEN_TENDERS: chickenTenders(); break;
      case ICON_ICE_CREAM: iceCream(); break;
      case ICON_POPSICLE: popsicle(); break;
      case ICON_GROUND_BEEF: groundBeef(); break;
      case ICON_CHICKEN_BREAST: chickenBreast(); break;
      case ICON_DRUMSTICK: drumstick(); break;
      case ICON_SAUSAGE_LINKS: sausageLinks(); break;
      case ICON_SAUSAGE_PATTIES: sausagePatties(); break;
      case ICON_SAUSAGE_ITALIAN: italianSausage(); break;
      case ICON_SAUSAGE_VEGGIE: veggieSausage(); break;
      case ICON_BACON: bacon(); break;
      case ICON_SALAMI: salami(); break;
      case ICON_WATER_BOTTLE: waterBottle(); break;
      case ICON_SELTZER_CAN: can(k.blue, k.white, true); break;
      case ICON_TEA: teaCup(); break;
      case ICON_CAN_GREEN: can(k.green, k.white, false); break;
      case ICON_CAN_RED: can(k.red, k.white, false); break;
      case ICON_SPORTS_BOTTLE: sportsBottle(k.orange); break;
      case ICON_SPORTS_BOTTLE_RED: sportsBottle(k.red); break;
      case ICON_PAPER_TOWELS: paperTowels(); break;
      case ICON_TOILET_PAPER: toiletPaper(); break;
      case ICON_SOAP_PUMP: soapPump(); break;
      case ICON_ZIP_BAGS: zipBags(); break;
      case ICON_FOIL: foil(); break;
      case ICON_VINEGAR: vinegar(); break;
      default: shoppingBag(); break;
    }
  }

 private:
  Canvas& c;
  int centerX, centerY;
  float unit;
  GroceryIconColors k;

  // ---- the shapes. Positions and sizes are in grid units; every one is filled and has no outline.
  int X(float v) const { return centerX + (int)lroundf(v * unit); }
  int Y(float v) const { return centerY + (int)lroundf(v * unit); }
  int S(float v) const { int pixels = (int)lroundf(v * unit); return pixels < 1 ? 1 : pixels; }
  static int smallest(int a, int b) { return a < b ? a : b; }

  void box(float x, float y, float w, float h, uint16_t color, float radius = 0) {
    int left = X(x), top = Y(y), width = X(x + w) - left, height = Y(y + h) - top;
    if (width < 1) width = 1;
    if (height < 1) height = 1;
    int round = (int)lroundf(radius * unit);
    if (round > 0) c.fillRoundRect(left, top, width, height, smallest(round, smallest(width, height) / 2), color);
    else c.fillRect(left, top, width, height, color);
  }
  void frame(float x, float y, float w, float h, uint16_t color, float radius = 0) {
    int left = X(x), top = Y(y), width = X(x + w) - left, height = Y(y + h) - top;
    int round = (int)lroundf(radius * unit);
    if (round > 0) c.drawRoundRect(left, top, width, height, smallest(round, smallest(width, height) / 2), color);
    else c.drawRect(left, top, width, height, color);
  }
  void disc(float x, float y, float radius, uint16_t color) { c.fillCircle(X(x), Y(y), S(radius), color); }
  void ring(float x, float y, float radius, uint16_t color) { c.drawCircle(X(x), Y(y), S(radius), color); }
  void oval(float x, float y, float radiusX, float radiusY, uint16_t color) { c.fillEllipse(X(x), Y(y), S(radiusX), S(radiusY), color); }
  void ovalLine(float x, float y, float radiusX, float radiusY, uint16_t color) { c.drawEllipse(X(x), Y(y), S(radiusX), S(radiusY), color); }
  void tri(float x1, float y1, float x2, float y2, float x3, float y3, uint16_t color) { c.fillTriangle(X(x1), Y(y1), X(x2), Y(y2), X(x3), Y(y3), color); }
  void quad(float x1, float y1, float x2, float y2, float x3, float y3, float x4, float y4, uint16_t color) {
    tri(x1, y1, x2, y2, x3, y3, color);
    tri(x1, y1, x3, y3, x4, y4, color);
  }
  void line(float x1, float y1, float x2, float y2, uint16_t color) { c.drawLine(X(x1), Y(y1), X(x2), Y(y2), color); }
  void dot(float x, float y, uint16_t color) { c.fillCircle(X(x), Y(y), unit >= 1.6f ? 2 : 1, color); }
  // A line a few pixels thick (a square brush, like drawThickLine in core.h).
  void stroke(float x1, float y1, float x2, float y2, float thicknessUnits, uint16_t color) {
    int half = (int)lroundf(thicknessUnits * unit / 2);
    for (int offsetX = -half; offsetX <= half; ++offsetX)
      for (int offsetY = -half; offsetY <= half; ++offsetY)
        c.drawLine(X(x1) + offsetX, Y(y1) + offsetY, X(x2) + offsetX, Y(y2) + offsetY, color);
  }
  // A rounded bar from one point to another that can be thicker at one end (carrots, sausages, cucumbers...).
  void bar(float x1, float y1, float x2, float y2, float radiusAtStart, float radiusAtEnd, uint16_t color) {
    int startX = X(x1), startY = Y(y1), endX = X(x2), endY = Y(y2);
    int steps = abs(endX - startX) > abs(endY - startY) ? abs(endX - startX) : abs(endY - startY);
    if (steps < 1) steps = 1;
    for (int step = 0; step <= steps; ++step) {
      float progress = (float)step / steps;
      int radius = (int)lroundf((radiusAtStart + (radiusAtEnd - radiusAtStart) * progress) * unit);
      c.fillCircle(startX + (int)lroundf((endX - startX) * progress), startY + (int)lroundf((endY - startY) * progress), radius < 1 ? 1 : radius, color);
    }
  }
  // The lower half of an oval, drawn row by row (bowls, mounds): nothing that is already on the canvas gets erased.
  void lowerHalfOval(float x, float y, float radiusX, float radiusY, uint16_t color) { halfOval(x, y, radiusX, radiusY, color, 1); }
  void upperHalfOval(float x, float y, float radiusX, float radiusY, uint16_t color) { halfOval(x, y, radiusX, radiusY, color, -1); }
  void halfOval(float x, float y, float radiusX, float radiusY, uint16_t color, int direction) {
    int middle = X(x), edge = Y(y), radiusXPixels = S(radiusX), radiusYPixels = S(radiusY);
    for (int row = 0; row <= radiusYPixels; ++row) {
      float progress = (float)row / radiusYPixels;
      int half = (int)lroundf(radiusXPixels * sqrtf(1.0f - progress * progress));
      c.fillRect(middle - half, direction > 0 ? edge + row : edge - row, half * 2 + 1, 1, color);
    }
  }

  // ---- bottles, cans and boxes
  void milkJug() {
    box(-11, -6, 22, 28, k.white, 5);
    box(-6, -15, 12, 11, k.white, 2);
    box(-6.5, -19, 13, 5, k.sky, 1);
    box(10, -1, 9, 16, k.white, 4);            // the handle: a block with a hole in it
    box(12.5, 2, 4, 9, k.dark, 2);
    box(-8, 4, 16, 12, k.blue, 2);
    disc(0, 10, 3, k.white);
    line(-11, -4, 11, -4, k.grey);
  }

  // glyph: 0 none, 1 orange slice, 2 apple, 3 chocolate squares
  void carton(uint16_t body, uint16_t band, int glyph) {
    box(-9, -8, 18, 29, body, 1);
    quad(-9, -8, 9, -8, 6, -15, -6, -15, body);
    box(-6, -19, 12, 4, k.grey, 1);
    line(-9, -8, 8, -8, k.grey);
    box(-9, 3, 18, 12, band, 0);
    if (glyph == 1) { disc(0, -1, 4.5, k.orange); disc(0, -1, 2.5, k.white); }
    if (glyph == 2) { disc(0, -1, 4.5, k.red); tri(0, -5, 4, -7, 3, -3, k.green); }
    if (glyph == 3) { for (int column = 0; column < 2; ++column) for (int row = 0; row < 2; ++row) box(-4 + column * 4.5f, -4 + row * 4.5f, 3.5f, 3.5f, k.orange); }
    if (glyph == 0) { box(-3, 5, 6, 8, k.white, 3); }
  }

  void juiceBox() {
    stroke(2, -12, 8, -22, 1.6f, k.red);               // the straw
    stroke(8, -22, 13, -22, 1.6f, k.red);
    box(-11, -12, 22, 32, k.sky, 2);
    box(-11, -12, 22, 5, k.white, 1);
    box(-11, 2, 22, 11, k.white);
    disc(0, 7.5f, 3.5f, k.blue);
    line(-11, -7, 10, -7, k.grey);
  }

  void bottle(float x, float bodyWidth, uint16_t body, uint16_t cap, uint16_t label) {
    float half = bodyWidth / 2;
    box(x - half, -8, bodyWidth, 29, body, 4);
    box(x - 3.5f, -16, 7, 10, body, 1);
    box(x - 4, -20, 8, 4, cap, 1);
    box(x - half + 1.5f, 3, bodyWidth - 3, 12, label, 1);
  }

  void oilBottle(uint16_t oil) {
    bottle(0, 17, oil, k.black, k.white);
    drop(0, 9.5f, 3.5f, oil);
  }
  void drop(float x, float y, float radius, uint16_t color) {
    disc(x, y + radius * 0.35f, radius, color);
    tri(x - radius * 0.8f, y, x + radius * 0.8f, y, x, y - radius * 1.7f, color);
  }

  void sprayCan() {
    box(-8, -7, 16, 28, k.grey, 3);
    box(-8, -7, 16, 4, k.white, 1);
    box(-5, -13, 10, 6, k.blue, 1);
    box(-2.5f, -16, 5, 3, k.white);
    box(-8, 4, 16, 10, k.green, 0);
    dot(11, -14, k.white); dot(15, -11, k.white); dot(14, -17, k.white); dot(18, -14, k.white); dot(17, -8, k.white); dot(20, -18, k.white);
  }

  void syrup() {
    bottle(0, 18, k.orange, k.red, k.white);
    quad(0, 4, 5, 9, 0, 14, -5, 9, k.red);             // the maple leaf
    box(-0.5f, 13, 1, 3, k.red);
  }

  void squeezeBottle(uint16_t body, uint16_t label) {
    box(-9, -6, 18, 28, body, 5);
    quad(-9, -6, 9, -6, 3, -14, -3, -14, body);
    box(-2.5f, -20, 5, 7, k.white, 1);
    box(-7, 5, 14, 11, label, 2);
    disc(0, 10.5f, 2.5f, body == k.white ? k.sky : k.white == label ? k.dark : body);
  }

  void dressingBottle() {
    box(-8, -6, 16, 27, k.white, 4);
    box(-4, -17, 8, 11, k.white, 1);
    box(-4.5f, -21, 9, 5, k.green, 1);
    box(-8, 3, 16, 13, k.green, 0);
    oval(0, 9.5f, 3.5f, 2, k.white);
    tri(-2, 8, 0, 4, 2, 8, k.white);
  }

  void vinegar() {
    box(-9, -7, 18, 28, k.white, 5);
    box(-4, -15, 8, 9, k.white, 1);
    box(-4.5f, -19, 9, 4, k.sky, 1);
    box(-7, 2, 14, 13, k.sky, 2);
    tri(-3.5f, 4.5f, 3.5f, 4.5f, 0, 12.5f, k.white);
  }

  void vanilla() {
    box(-7, -4, 14, 25, k.orange, 3);
    box(-3, -14, 6, 10, k.orange, 1);
    box(-4, -19, 8, 5, k.black, 1);
    box(-5.5f, 5, 11, 10, k.white, 1);
    disc(0, 10, 2.5f, k.orange);
  }

  void can(uint16_t body, uint16_t band, bool bubbles) {
    box(-9, -14, 18, 30, body, 3);
    box(-9, -16, 18, 3, k.grey, 1);
    box(-9, 14, 18, 3, k.grey, 1);
    box(-3, -18, 6, 2, k.white);
    box(-9, -3, 18, 8, band);
    line(-9, -3, 8, 2, body);
    if (bubbles) { ring(12, -12, 2.5f, k.white); ring(16, -6, 2, k.white); ring(11, -3, 1.5f, k.white); }
  }

  void waterBottle() {
    box(-8, -8, 16, 29, k.sky, 5);
    box(-4, -15, 8, 8, k.sky, 1);
    box(-4.5f, -19, 9, 4, k.white, 1);
    box(-8, 3, 16, 8, k.blue);
    line(-6, -4, -6, 1, k.white); line(-4, -5, -4, 0, k.white);
    for (int ridge = 0; ridge < 3; ++ridge) line(-8, 13 + ridge * 2.5f, 7, 13 + ridge * 2.5f, k.white);
  }

  void sportsBottle(uint16_t body) {
    box(-10, -7, 20, 28, body, 5);
    box(-5, -14, 10, 8, body, 1);
    box(-6, -19, 12, 5, k.white, 1);
    box(-2, -22, 4, 3, k.white);
    box(-10, 3, 20, 12, k.white);
    tri(-2, 4, 4, 4, 0, 10, k.red == body ? k.dark : k.red);      // a lightning bolt
    tri(-4, 9, 3, 9, 0, 14, k.red == body ? k.dark : k.red);
  }

  void teaCup() {
    quad(-13, -5, 13, -5, 10, 14, -10, 14, k.white);
    box(12, -1, 9, 11, k.white, 4);
    box(14.5f, 2, 4, 5, k.dark, 2);
    box(-17, 14, 34, 3, k.grey, 1);
    oval(0, -5, 13, 3, k.green);
    line(0, -6, 4, -14, k.white);
    box(2, -20, 7, 7, k.green, 1);
    for (int wave = -1; wave <= 1; wave += 2) { line(wave * 5.0f - 2, -12, wave * 5.0f, -17, k.grey); line(wave * 5.0f, -17, wave * 5.0f - 2, -21, k.grey); }
  }

  void paperTowels() {
    oval(0, 15, 13, 4.5f, k.white);
    box(-13, -15, 26, 30, k.white);
    oval(0, -15, 13, 4.5f, k.white);
    oval(0, -15, 4.5f, 1.8f, k.dark);
    ovalLine(0, -15, 13, 4.5f, k.grey);
    box(-13, -2, 26, 7, k.sky);
    for (float spot = -9; spot <= 9; spot += 6) dot(spot, 1.5f, k.white);
    for (float mark = -10; mark <= 10; mark += 5) dot(mark, -8, k.grey);
  }

  void toiletPaper() {
    oval(0, 11, 13, 4.5f, k.white);
    box(-13, -9, 26, 20, k.white);
    oval(0, -9, 13, 4.5f, k.white);
    oval(0, -9, 5.5f, 2.2f, k.dark);
    ovalLine(0, -9, 13, 4.5f, k.grey);
    box(8, 9, 9, 13, k.white, 1);
    for (float mark = -9; mark <= 9; mark += 6) dot(mark, 3, k.grey);
  }

  void soapPump() {
    box(-10, -6, 20, 28, k.sky, 5);
    box(-2, -14, 4, 9, k.white, 1);
    box(-3, -19, 13, 5, k.white, 1);
    box(-8, 4, 16, 12, k.white, 2);
    disc(-2, 10, 2.5f, k.sky); disc(3, 8, 1.8f, k.sky); disc(3, 13, 1.5f, k.sky);
  }

  void zipBags() {
    frame(-15, -14, 30, 32, k.white, 3);
    box(-15, -14, 30, 5, k.blue, 1);
    box(-15, -8, 30, 1, k.white);
    disc(-5, 8, 4, k.green); disc(4, 11, 4, k.green); disc(6, 3, 3.5f, k.green); disc(-6, 14, 3.5f, k.green);
    stroke(-8, -3, -4, -3, 1.2f, k.white);
  }

  void foil() {
    quad(-16, -4, 16, -4, 21, -18, -11, -18, k.white);
    line(-12, -9, 16, -9, k.grey);
    line(-8, -14, 18, -14, k.grey);
    box(-18, -4, 36, 20, k.sky, 2);
    box(-18, 3, 36, 7, k.white);
    for (float tooth = -16; tooth < 16; tooth += 4) tri(tooth, -4, tooth + 2, -1, tooth + 4, -4, k.dark);
  }

  // ---- boxes and sacks
  void cerealBox() {
    box(-12, -20, 24, 40, k.sky, 2);
    box(-12, -20, 24, 5, k.blue, 1);
    lowerHalfOval(0, 5, 9, 7, k.white);
    oval(0, 5, 9, 2.5f, k.orange);
    ring(-4, -4, 2.2f, k.orange); ring(3, -7, 2.2f, k.orange); ring(5, -1, 2.2f, k.orange); ring(-1, 1, 2.2f, k.orange); ring(-6, -9, 2.2f, k.orange);
  }

  void riceBox() {
    box(-12, -18, 24, 36, k.red, 2);
    box(-12, -18, 24, 5, k.grey, 1);
    oval(0, 4, 8, 7, k.white);
    for (int grain = -1; grain <= 1; ++grain) { oval(grain * 3.5f, 2, 1.2f, 2, k.grey); oval(grain * 3.5f + 1, 7, 1.2f, 2, k.grey); }
  }

  void macBox() {
    box(-12, -18, 24, 36, k.sky, 2);
    box(-12, -18, 24, 5, k.blue, 1);
    for (int elbow = 0; elbow < 3; ++elbow) { float elbowX = -5 + (elbow % 2) * 9.0f, elbowY = -4 + elbow * 8.0f; disc(elbowX, elbowY, 4.5f, k.orange); disc(elbowX, elbowY, 1.8f, k.sky); }
  }

  void sack(bool sugar) {
    box(-13, -12, 26, 34, k.white, 3);
    quad(-13, -12, 13, -12, 9, -19, -9, -19, k.white);
    line(-13, -12, 12, -12, k.grey);
    stroke(-7, -17, 7, -17, 1.4f, k.orange);
    box(-9, 0, 18, 15, sugar ? k.blue : k.orange, 2);
    if (sugar) { box(-4, 3, 8, 8, k.white, 1); line(-4, 5, 3, 5, k.blue); }
    else { line(0, 13, 0, 3, k.white); for (int leaf = 0; leaf < 3; ++leaf) { oval(-2.2f, 5.0f + leaf * 3, 1.6f, 1.1f, k.white); oval(2.2f, 6.5f + leaf * 3, 1.6f, 1.1f, k.white); } }
  }

  void packet() {
    box(-7, -20, 14, 40, k.sky, 0);
    for (float tooth = -7; tooth < 7; tooth += 3) { tri(tooth, -20, tooth + 1.5f, -17, tooth + 3, -20, k.dark); tri(tooth, 20, tooth + 1.5f, 17, tooth + 3, 20, k.dark); }
    box(-7, -7, 14, 14, k.white);
    drop(0, 1, 3.2f, k.orange);
  }

  void pouch() {
    box(-9, -12, 18, 32, k.green, 4);
    box(-3, -19, 6, 8, k.white, 1);
    box(-4, -23, 8, 4, k.orange, 1);
    disc(0, 7, 6.5f, k.white);
    disc(0, 7, 3.5f, k.red);
    tri(0, 3, 3, 1, 2, 5, k.green);
  }

  // glyph: 0 peanut, 1 jelly swirl, 2 pickle, 3 olives
  void jar(uint16_t body, uint16_t lid, int glyph) {
    box(-12, -16, 24, 7, lid, 1);
    box(-11, -10, 22, 30, body, 4);
    box(-11, 1, 22, 12, k.white);
    if (glyph == 0) { oval(-2, 7, 3.2f, 2.4f, k.orange); oval(2.5f, 7, 3, 2.2f, k.orange); }
    if (glyph == 1) { disc(0, 7, 4, k.red); disc(3, 5, 1.5f, k.white); }
    if (glyph == 2) { bar(-5, 9, 5, 5, 2.2f, 2.2f, k.green); }
    if (glyph == 3) { disc(-5, 7, 2.6f, k.black); disc(0, 7, 2.6f, k.black); disc(5, 7, 2.6f, k.black); dot(-5, 7, k.red); dot(0, 7, k.red); dot(5, 7, k.red); }
  }

  void chocolateBar() {
    box(-13, -19, 26, 38, k.orange, 2);
    line(0, -19, 0, 6, k.dark);
    line(-13, -11, 12, -11, k.dark); line(-13, -3, 12, -3, k.dark);
    quad(-14, 5, 14, -1, 14, 20, -14, 20, k.white);   // the wrapper, torn open
    line(-14, 5, 14, -1, k.grey);
    box(-14, 11, 28, 5, k.red);
  }

  void peanuts() {
    peanutShape(-8, -9, k.orange);
    peanutShape(8, -2, k.orange);
    peanutShape(-5, 10, k.orange);
  }
  void peanutShape(float x, float y, uint16_t color) {
    oval(x - 4.5f, y, 7, 5.5f, color);
    oval(x + 5, y, 6.5f, 5, color);
    dot(x - 5, y - 1, k.dark); dot(x + 4, y + 1, k.dark); dot(x, y - 2, k.dark); dot(x + 7, y - 1, k.dark);
  }
  void almonds() {
    almondShape(-9, -8, k.orange);
    almondShape(8, -3, k.orange);
    almondShape(-3, 11, k.orange);
  }
  void almondShape(float x, float y, uint16_t color) {
    oval(x, y, 6, 8.5f, color);
    tri(x - 3, y - 6, x + 3, y - 6, x, y - 12, color);
    line(x - 2, y - 3, x - 2, y + 5, k.dark);
  }

  // ---- bakery
  void bread() {
    box(-19, -1, 38, 22, k.orange, 5);
    disc(-11, -3, 8, k.orange); disc(0, -6, 9.5f, k.orange); disc(11, -3, 8, k.orange);
    box(-17, -4, 34, 8, k.orange);
    line(-9, -8, -5, -2, k.dark); line(-2, -11, 2, -5, k.dark); line(5, -8, 9, -2, k.dark);
    box(-19, 16, 38, 2, k.red);
  }

  void bun() {
    oval(0, -4, 19, 13, k.orange);
    box(-21, -3, 42, 14, k.dark);
    for (float leaf = -16; leaf <= 16; leaf += 5) disc(leaf, 3.5f, 2.8f, k.green);
    box(-18, 6, 36, 4, k.red, 2);
    box(-19, 11, 38, 7, k.orange, 3);
    dot(-8, -9, k.white); dot(-1, -12, k.white); dot(7, -9, k.white); dot(-4, -5, k.white); dot(4, -5, k.white); dot(11, -4, k.white);
  }

  void hotDog(bool bunOnly) {
    if (bunOnly) {                                   // an open bun: top half and bottom half
      box(-21, -13, 42, 11, k.orange, 5);
      box(-21, 1, 42, 11, k.orange, 5);
      dot(-9, -9, k.white); dot(-1, -10, k.white); dot(8, -9, k.white); dot(-4, -6, k.white); dot(13, -7, k.white);
      return;
    }
    box(-21, -5, 42, 16, k.orange, 7);              // back of the bun, the sausage on it, then the front of the bun
    bar(-19, -2, 19, -2, 5, 5, k.red);
    float zigzagX = -16;
    for (int step = 0; step < 7; ++step, zigzagX += 4) stroke(zigzagX, step % 2 ? -3.0f : -6.0f, zigzagX + 4, step % 2 ? -6.0f : -3.0f, 1.2f, k.white);
    box(-21, 1, 42, 12, k.orange, 6);
    line(-19, 1, 19, 1, k.dark);
  }

  void tortillas() {
    disc(-3, -3, 16, k.white);
    ring(-3, -3, 16, k.grey);
    disc(3, 3, 16, k.white);
    ring(3, 3, 16, k.grey);
    dot(-2, -2, k.orange); dot(9, 6, k.orange); dot(-5, 9, k.orange); dot(5, -3, k.orange); dot(12, 11, k.orange);
  }

  void coffeePod() {
    quad(-11, -9, 11, -9, 7, 17, -7, 17, k.sky);
    box(-13, -13, 26, 5, k.white, 1);
    box(-11, -9, 22, 4, k.blue);
    disc(0, 5, 4.5f, k.white);
    disc(0, 5, 2, k.blue);
    for (int wave = -1; wave <= 1; wave += 2) { line(wave * 6.0f, -16, wave * 6.0f + 2, -19, k.grey); line(wave * 6.0f + 2, -19, wave * 6.0f, -22, k.grey); }
  }

  void squareCracker() {
    box(-14, -14, 28, 28, k.orange, 3);
    for (int column = 0; column < 3; ++column) for (int row = 0; row < 3; ++row) disc(-7.0f + column * 7, -7.0f + row * 7, 1.4f, k.dark);
    for (float notch = -12; notch <= 12; notch += 6) { box(notch - 1, -14, 2, 2, k.dark); box(notch - 1, 12, 2, 2, k.dark); }
  }

  void roundCracker() {
    for (int scallop = 0; scallop < 12; ++scallop) { float angle = scallop * 6.2832f / 12; disc(cosf(angle) * 14, sinf(angle) * 14, 3.5f, k.orange); }
    disc(0, 0, 14, k.orange);
    for (int hole = 0; hole < 8; ++hole) { float angle = hole * 6.2832f / 8; disc(cosf(angle) * 8, sinf(angle) * 8, 1.3f, k.dark); }
    disc(0, 0, 1.6f, k.dark);
  }

  void pancakes() {
    oval(0, 11, 18, 6, k.orange); ovalLine(0, 11, 18, 6, k.dark);
    oval(0, 4, 18, 6, k.orange);  ovalLine(0, 4, 18, 6, k.dark);
    oval(0, -3, 18, 6, k.orange); ovalLine(0, -3, 18, 6, k.dark);
    box(-5, -9, 10, 6, k.white, 1);
    dot(-1, -6, k.orange);
  }

  void waffle() {
    box(-16, -16, 32, 32, k.orange, 4);
    for (int bar = -1; bar <= 1; ++bar) { line(bar * 5.3f, -16, bar * 5.3f, 15, k.dark); line(-16, bar * 5.3f, 15, bar * 5.3f, k.dark); }
    box(-4, -4, 8, 8, k.white, 1);
  }

  void cinnamonRoll() {
    disc(0, 0, 17, k.orange);
    ring(0, 0, 12, k.dark); ring(0, 0, 7, k.dark); ring(0, 0, 2.5f, k.dark);
    stroke(-9, -6, 2, -9, 1.6f, k.white); stroke(2, -9, 10, -3, 1.6f, k.white); stroke(-10, 4, 0, 9, 1.6f, k.white);
    stroke(0, 9, 9, 6, 1.6f, k.white); stroke(-4, -1, 5, 1, 1.6f, k.white);
  }

  void doughTube() {
    box(-9, -19, 18, 38, k.sky, 2);
    box(-9, -19, 18, 4, k.grey, 1);
    box(-9, 15, 18, 4, k.grey, 1);
    line(-9, -8, 8, -3, k.white); line(-9, 6, 8, 11, k.white);
    disc(0, 0, 5.5f, k.white);
    disc(0, 0, 3, k.orange);
  }

  // ---- fruit and vegetables
  void banana() {
    disc(-2, 2, 19, k.orange);
    disc(5, -6, 17, k.dark);
    disc(-14, -10, 2, k.black);
    box(10, 12, 4, 3, k.black);
    stroke(-15, -12, -17, -17, 2.2f, k.green);
  }

  void apple() {
    disc(-5, 2, 11.5f, k.red);
    disc(5, 2, 11.5f, k.red);
    box(-6, -8, 12, 16, k.red);
    tri(-3.5f, -9, 3.5f, -9, 0, -5.5f, k.dark);
    stroke(0, -8, 2, -15, 1.6f, k.orange);
    tri(3, -13, 11, -17, 8, -10, k.green);
    disc(-8, -1, 1.8f, k.white);
  }

  void tomato() {
    disc(0, 3, 15, k.red);
    tri(-8, -8, 0, -4, -3, -14, k.green); tri(8, -8, 0, -4, 3, -14, k.green); tri(-4, -8, 4, -8, 0, -2, k.green);
    disc(-7, 0, 2, k.white);
  }

  void grapes() {
    stroke(0, -12, 2, -19, 1.6f, k.orange);
    tri(2, -17, 11, -20, 8, -13, k.green);
    const float spotsX[] = { -8, 0, 8, -4, 4, 0 };
    const float spotsY[] = { -8, -8, -8, 0, 0, 8 };
    for (int grape = 0; grape < 6; ++grape) disc(spotsX[grape], spotsY[grape] + 3, 5.2f, k.green);
    for (int grape = 0; grape < 6; ++grape) dot(spotsX[grape] - 1.5f, spotsY[grape] + 1.5f, k.white);
    disc(0, 16, 4.5f, k.green);
  }

  void strawberry() {
    oval(0, -3, 13, 11, k.red);
    tri(-13, -1, 13, -1, 0, 20, k.red);
    tri(-9, -11, 0, -6, -4, -17, k.green); tri(9, -11, 0, -6, 4, -17, k.green); tri(-4, -10, 4, -10, 0, -3, k.green);
    const float seedX[] = { -6, 0, 6, -3, 3, 0, -8, 8 };
    const float seedY[] = { 0, 1, 0, 7, 7, 13, 6, 6 };
    for (int seed = 0; seed < 8; ++seed) dot(seedX[seed], seedY[seed], k.white);
  }

  void berries(uint16_t fruit, uint16_t shine, bool bumpy) {
    const float spotsX[] = { -9, 3, -3, 10, -10, 6 };
    const float spotsY[] = { -6, -8, 3, 2, 8, 11 };
    stroke(-2, -14, 4, -19, 1.4f, k.green);
    tri(0, -14, 9, -19, 8, -11, k.green);
    for (int berry = 0; berry < 6; ++berry) {
      disc(spotsX[berry], spotsY[berry] + 3, 6.4f, fruit);
      if (bumpy) { dot(spotsX[berry] - 2, spotsY[berry] + 1, shine); dot(spotsX[berry] + 2, spotsY[berry] + 1, shine); dot(spotsX[berry], spotsY[berry] + 5, shine); }
      else { dot(spotsX[berry] - 2, spotsY[berry] + 1, shine); }
    }
  }

  void lemon() {
    oval(0, 1, 17, 12, k.orange);
    tri(-16, -4, -23, 1, -16, 5, k.orange);
    tri(16, -4, 23, 1, 16, 5, k.orange);
    tri(4, -10, 12, -17, 9, -9, k.green);
    dot(-6, -3, k.white); dot(-3, -5, k.white);
  }

  void mandarin() {
    oval(0, 3, 17, 14, k.orange);
    disc(0, -10, 2.5f, k.dark);
    tri(0, -12, 11, -19, 8, -10, k.green);
    dot(-8, -1, k.white); dot(-5, -4, k.white);
  }

  void avocado() {
    disc(0, 7, 14.5f, k.green);
    disc(0, -8, 9, k.green);
    box(-9, -8, 18, 15, k.green);
    disc(0, 8, 10.5f, k.white);
    disc(0, -6, 5.5f, k.white);
    box(-5.5f, -6, 11, 14, k.white);
    disc(0, 8, 5, k.orange);
  }

  void salad() {
    disc(-9, 1, 10, k.green); disc(9, 1, 10, k.green); disc(0, -7, 11, k.green); disc(0, 8, 12, k.green);
    line(0, 18, 0, -8, k.white); line(0, 12, -11, -2, k.white); line(0, 12, 11, -2, k.white); line(0, 4, -6, -8, k.white); line(0, 4, 6, -8, k.white);
    disc(10, 12, 4.5f, k.red);
  }

  void potato() {
    oval(0, 2, 18, 12.5f, k.orange);
    disc(-12, -4, 5.5f, k.orange); disc(11, -7, 5, k.orange); disc(8, 10, 5, k.orange);
    dot(-6, -2, k.dark); dot(5, 3, k.dark); dot(-2, 8, k.dark); dot(10, -3, k.dark); dot(-12, 5, k.dark);
  }

  void onion() {
    disc(0, 5, 14, k.orange);
    tri(-6, -3, 6, -3, 0, -18, k.orange);
    line(-6, -3, -9, 16, k.dark); line(0, -6, 0, 19, k.dark); line(6, -3, 9, 16, k.dark);
    line(-2, 19, -4, 23, k.grey); line(0, 19, 0, 23, k.grey); line(2, 19, 4, 23, k.grey);
  }

  void bellPepper() {
    disc(-7, 4, 11, k.red); disc(7, 4, 11, k.red); box(-14, 0, 28, 14, k.red, 6);
    disc(-6, 12, 8, k.red); disc(6, 12, 8, k.red);
    line(-4, -4, -4, 18, k.dark); line(4, -4, 4, 18, k.dark);
    box(-2.5f, -16, 5, 9, k.green, 1);
    tri(-8, -6, 8, -6, 0, -10, k.green);
  }

  void broccoli() {
    box(-4.5f, 2, 9, 19, k.white, 2);
    line(-1, 6, -1, 20, k.grey);
    disc(-9, -2, 8, k.green); disc(9, -2, 8, k.green); disc(0, -9, 9.5f, k.green); disc(-4, 3, 8, k.green); disc(5, 3, 8, k.green);
    dot(-9, -4, k.dark); dot(0, -11, k.dark); dot(9, -4, k.dark); dot(-3, 2, k.dark); dot(5, 2, k.dark);
  }

  void cucumber() {
    bar(-17, 12, 8, -13, 6.5f, 6.5f, k.green);
    dot(-10, 3, k.white); dot(-4, -3, k.white); dot(2, -9, k.white);
    disc(12, 13, 7.5f, k.green);
    disc(12, 13, 5.5f, k.white);
    disc(12, 13, 2.8f, k.green);
  }

  void carrots() {
    bar(-11, -15, -9, 9, 5, 2.2f, k.orange);
    bar(0, -16, 3, 13, 5, 2.2f, k.orange);
    bar(11, -13, 9, 9, 5, 2.2f, k.orange);
    line(-13, -8, -10, -8, k.dark); line(-3, -9, 1, -9, k.dark); line(8, -6, 12, -6, k.dark); line(-12, -1, -9, -1, k.dark); line(-1, 2, 3, 2, k.dark);
    tri(-14, -15, -8, -15, -11, -21, k.green); tri(-3, -16, 3, -16, 0, -22, k.green); tri(8, -13, 14, -13, 11, -19, k.green);
  }

  void celery() {
    bar(-10, 19, -11, -9, 3.6f, 4.4f, k.green);
    bar(0, 20, 0, -10, 3.6f, 4.4f, k.green);
    bar(10, 19, 11, -9, 3.6f, 4.4f, k.green);
    line(-10, 10, -10, -5, k.white); line(0, 12, 0, -6, k.white); line(10, 10, 10, -5, k.white);
    disc(-12, -13, 5, k.green); disc(-3, -15, 5, k.green); disc(4, -14, 5, k.green); disc(12, -13, 5, k.green);
  }

  void garlic() {
    disc(0, 5, 13, k.white);
    tri(-6, -4, 6, -4, 0, -19, k.white);
    line(-4, -4, -8, 16, k.grey); line(0, -6, 0, 18, k.grey); line(4, -4, 8, 16, k.grey);
    line(-3, 18, -4, 22, k.grey); line(0, 18, 0, 22, k.grey); line(3, 18, 4, 22, k.grey);
  }

  void zucchini() {
    bar(-16, 13, 13, -12, 7.5f, 7.5f, k.green);
    stroke(13, -12, 18, -17, 3, k.orange);
    dot(-9, 5, k.white); dot(-3, -1, k.white); dot(3, -7, k.white); dot(-12, 10, k.white);
    disc(-17, 14, 4, k.white); disc(-17, 14, 2, k.green);
  }

  void jalapeno() {
    bar(-14, -8, 13, 13, 7, 2, k.green);
    disc(-15, -9, 6, k.dark);
    disc(-15, -9, 5, k.green);
    stroke(-16, -12, -20, -18, 2.5f, k.orange);
    dot(-8, -2, k.white); dot(-4, 1, k.white);
  }

  // ---- fridge
  void yogurt() {
    quad(-11, -9, 11, -9, 8, 17, -8, 17, k.white);
    box(-12.5f, -13, 25, 5, k.sky, 1);
    quad(-10, -1, 10, -1, 9, 8, -9, 8, k.red);
    disc(0, 3.5f, 2.5f, k.white);
    stroke(9, -16, 15, -22, 1.8f, k.orange);
  }

  void cheeseWedge() {
    quad(-18, 4, 16, 4, 20, -10, -14, -10, k.orange);
    box(-18, 4, 34, 15, k.orange);
    line(-18, 4, 16, 4, k.dark);
    line(16, 4, 16, 18, k.dark);
    disc(-8, 11, 2.8f, k.dark); disc(4, 13, 2, k.dark); disc(10, 8, 1.6f, k.dark);
    disc(0, -3, 2.2f, k.dark); disc(10, -4, 1.6f, k.dark);
  }

  void cheeseSlices() {
    box(-16, -17, 24, 18, k.orange); frame(-16, -17, 24, 18, k.dark);
    box(-12, -11, 24, 18, k.orange); frame(-12, -11, 24, 18, k.dark);
    box(-8, -5, 24, 18, k.orange); frame(-8, -5, 24, 18, k.dark);
    box(-4, 1, 24, 18, k.orange); frame(-4, 1, 24, 18, k.dark);
    tri(-4, 1, 3, 1, -4, 8, k.white);
  }

  void cheeseShreds() {
    // a heap of short strands, widest at the bottom
    for (int row = 0; row < 5; ++row) {
      int strands = 2 + row;
      for (int strand = 0; strand < strands; ++strand) {
        float x = (strand - (strands - 1) / 2.0f) * 7.5f + (row % 2 ? 2.0f : -1.0f);
        float y = -12 + row * 6.5f;
        float tilt = ((strand + row) % 3 - 1) * 2.5f;
        stroke(x - 4, y - tilt, x + 4, y + tilt, 2.2f, k.orange);
        line(x - 3, y - tilt + 2, x + 3, y + tilt + 2, k.dark);
      }
    }
  }

  void stringCheese() {
    bar(-12, 15, 4, -15, 4.5f, 4.5f, k.white);
    bar(0, 17, 14, -12, 4.5f, 4.5f, k.white);
    stroke(-14, 12, -7, 14, 5, k.red);
    stroke(-2, 14, 5, 16, 5, k.red);
    line(-9, 0, 0, -12, k.grey); line(8, 0, 14, -10, k.grey);
  }

  void butter() {
    quad(-18, -3, 14, -3, 20, -12, -12, -12, k.orange);
    box(-18, -3, 32, 18, k.orange);
    line(-18, -3, 14, -3, k.dark);
    box(-18, 5, 32, 10, k.white);
    box(-13, 8, 17, 4, k.sky);
    line(14, -3, 14, 14, k.dark);
    line(20, -12, 20, 2, k.dark);
    box(14, -3, 6, 17, k.orange);
  }

  void deliMeat() {
    oval(-5, 7, 13, 8, k.orange); ovalLine(-5, 7, 13, 8, k.dark);
    oval(5, 0, 13, 8, k.orange); ovalLine(5, 0, 13, 8, k.dark);
    oval(-2, -8, 13, 8, k.orange); ovalLine(-2, -8, 13, 8, k.dark);
    line(-8, -9, 3, -8, k.dark); line(2, -1, 11, 0, k.dark); line(-9, 6, 0, 8, k.dark);
  }

  void mozzarella() {
    disc(0, 4, 15, k.white);
    ring(0, 4, 15, k.grey);
    disc(-6, -1, 3, k.grey);
    oval(8, -13, 6, 3, k.green); tri(3, -13, 14, -18, 12, -10, k.green);
    dot(5, 10, k.grey);
  }

  // ---- freezer
  void hashBrowns() {
    box(-16, -12, 32, 26, k.orange, 6);
    for (float stripe = -12; stripe <= 12; stripe += 6) { line(stripe, -10, stripe + 6, -4, k.dark); line(stripe, 6, stripe + 6, 12, k.dark); }
    line(-14, 0, -10, 4, k.dark); line(2, -2, 6, 2, k.dark);
    snow(14, -14);
  }
  void snow(float x, float y) {
    line(x - 4, y, x + 4, y, k.sky); line(x, y - 4, x, y + 4, k.sky); line(x - 3, y - 3, x + 3, y + 3, k.sky); line(x - 3, y + 3, x + 3, y - 3, k.sky);
  }

  void fries() {
    box(-10, -18, 4, 20, k.orange); box(-5, -22, 4, 24, k.orange); box(0, -19, 4, 21, k.orange); box(5, -16, 4, 18, k.orange); box(-14, -12, 4, 14, k.orange); box(10, -13, 4, 15, k.orange);
    quad(-15, -2, 15, -2, 11, 19, -11, 19, k.red);
    box(-6, 4, 12, 6, k.white, 1);
    box(-15, -3, 30, 3, k.red);
  }

  void chickenTenders() {
    bar(-12, 12, -3, -10, 5.5f, 5, k.orange);
    bar(-3, 15, 9, -7, 5.5f, 5, k.orange);
    bar(6, 12, 15, -11, 5, 4.5f, k.orange);
    dot(-9, 2, k.dark); dot(-6, -4, k.dark); dot(1, 8, k.dark); dot(5, 0, k.dark); dot(11, 3, k.dark); dot(12, -4, k.dark);
  }

  void iceCream() {
    tri(-10, 0, 10, 0, 0, 22, k.orange);
    line(-6, 2, 3, 16, k.dark); line(1, 2, 6, 10, k.dark); line(6, 2, -3, 16, k.dark); line(-1, 2, -6, 10, k.dark);
    disc(0, -2, 11, k.red);
    disc(0, -11, 8, k.white);
    disc(0, -20, 2.5f, k.red);
    box(-12, -3, 24, 3, k.white, 1);
  }

  void popsicle() {
    box(-2, 8, 4, 14, k.orange, 1);
    box(-9, -21, 18, 31, k.red, 8);
    box(-9, -6, 18, 5, k.white);
    disc(9, -19, 5, k.dark);
    dot(-4, -15, k.white);
    snow(-16, -16);
  }

  // ---- meat
  void groundBeef() {
    box(-19, 3, 38, 16, k.white, 2);
    oval(0, 4, 16, 11, k.red);
    dot(-8, 2, k.white); dot(-2, -3, k.white); dot(5, 3, k.white); dot(10, 0, k.white); dot(-4, 7, k.white); dot(2, 9, k.white);
    line(-19, 3, 19, 3, k.grey);
    line(-14, -9, 14, -9, k.sky);
  }

  void chickenBreast() {
    oval(-1, 3, 17, 12, k.orange);
    oval(10, -4, 9, 7, k.orange);
    line(-10, 0, -2, 4, k.dark); line(-6, 7, 2, 9, k.dark); line(8, -4, 12, -2, k.dark);
    dot(-9, 8, k.white); dot(2, -3, k.white); dot(8, 6, k.white);
  }

  void drumstick() {
    disc(-6, -5, 12.5f, k.orange);
    bar(-3, -2, 9, 10, 8, 3.2f, k.orange);
    stroke(9, 10, 16, 17, 3.5f, k.white);
    disc(15, 14, 3.5f, k.white); disc(19, 18, 3.5f, k.white);
    line(-10, -9, -4, -9, k.dark); line(-8, -3, 0, -2, k.dark);
    dot(-3, 4, k.white);
  }

  void sausageLinks() {
    bar(-15, -11, 5, -7, 4.8f, 4.8f, k.orange);
    bar(-14, -1, 7, 3, 4.8f, 4.8f, k.orange);
    bar(-12, 9, 9, 13, 4.8f, 4.8f, k.orange);
    line(-17, -14, -17, -8, k.dark); line(-16, -4, -16, 2, k.dark); line(-14, 6, -14, 12, k.dark);
    dot(-6, -10, k.white); dot(0, -8, k.white); dot(-5, 0, k.white); dot(3, 2, k.white); dot(-3, 10, k.white); dot(4, 12, k.white);
  }

  void sausagePatties() {
    disc(-6, -5, 12, k.orange); ring(-6, -5, 12, k.dark);
    disc(7, 7, 12, k.orange); ring(7, 7, 12, k.dark);
    dot(-10, -8, k.dark); dot(-4, -1, k.dark); dot(-3, -10, k.dark); dot(5, 4, k.dark); dot(11, 11, k.dark); dot(7, 13, k.dark); dot(3, 10, k.dark);
  }

  void italianSausage() {
    bar(-15, 11, 14, -9, 7.5f, 7.5f, k.red);
    line(-8, 12, 6, 2, k.dark);
    dot(-5, 3, k.white); dot(2, -4, k.white); dot(7, -1, k.white); dot(-10, 8, k.white);
    stroke(-17, 12, -20, 15, 2, k.grey); stroke(15, -10, 19, -13, 2, k.grey);
  }

  void veggieSausage() {
    bar(-15, 11, 14, -9, 7.5f, 7.5f, k.orange);
    tri(-2, -4, 6, -12, 8, -5, k.green); tri(-8, 4, -14, -2, -4, 0, k.green);
    dot(-5, 8, k.white); dot(5, 3, k.white); dot(9, -4, k.white);
  }

  void bacon() {
    for (int strip = 0; strip < 3; ++strip) {
      float baseline = -11 + strip * 11.0f;
      for (int segment = 0; segment < 6; ++segment) {
        float x1 = -18 + segment * 6.0f, x2 = x1 + 6;
        float y1 = baseline + (segment % 2 ? -2.2f : 2.2f), y2 = baseline + (segment % 2 ? 2.2f : -2.2f);
        stroke(x1, y1, x2, y2, 4, k.red);
        stroke(x1 + 1, y1, x2 - 1, y2, 1.1f, k.white);
      }
    }
  }

  void salami() {
    disc(-6, -4, 12.5f, k.red); ring(-6, -4, 12.5f, k.dark);
    disc(7, 6, 12.5f, k.red); ring(7, 6, 12.5f, k.dark);
    dot(-10, -7, k.white); dot(-4, -2, k.white); dot(-2, -9, k.white); dot(-9, 1, k.white); dot(4, 3, k.white); dot(10, 9, k.white); dot(6, 12, k.white); dot(12, 3, k.white);
  }

  // ---- bowls
  void bowl(bool rice) {
    lowerHalfOval(0, 3, 19, 16, rice ? k.sky : k.white);
    box(-7, 18, 14, 3, rice ? k.sky : k.white, 1);
    if (rice) {
      upperHalfOval(0, 4, 15, 11, k.white);        // the heap of rice above the rim
      box(-19, 3, 38, 2, k.white);
      dot(-6, -3, k.grey); dot(0, -5, k.grey); dot(6, -3, k.grey); dot(-3, 0, k.grey); dot(4, 0, k.grey); dot(9, 1, k.grey);
      stroke(11, -12, 22, -3, 1.5f, k.orange); stroke(15, -14, 23, -6, 1.5f, k.orange);   // chopsticks
    } else {
      oval(0, 3, 19, 5, k.orange);
      stroke(-12, 3, -6, 1, 1.4f, k.dark); stroke(-5, 4, 2, 2, 1.4f, k.dark); stroke(3, 3, 10, 5, 1.4f, k.dark);
      for (int steam = -1; steam <= 1; ++steam) { float x = steam * 7.0f; line(x - 1, -4, x + 1, -8, k.grey); line(x + 1, -8, x - 1, -12, k.grey); line(x - 1, -12, x + 1, -16, k.grey); }
    }
  }

  void eggs() {
    for (int egg = -1; egg <= 1; ++egg) {
      float middle = egg * 14.0f;
      oval(middle, -4, 6, 8.5f, k.white);
      ovalLine(middle, -4, 6, 8.5f, k.grey);
    }
    box(-21, 3, 42, 15, k.grey, 3);
    line(-7, 4, -7, 17, k.dark); line(7, 4, 7, 17, k.dark);
  }

  void shoppingBag() {
    box(-15, -8, 30, 29, k.sky, 3);
    frame(-7, -17, 14, 14, k.white, 6);
    frame(-6, -16, 12, 12, k.white, 5);
    box(-15, -8, 30, 5, k.blue);
    bar(-6, 6, 8, -4, 3, 3, k.orange);
    tri(-9, 2, -2, -4, -3, 5, k.green);
  }
};

template <class Canvas>
void drawGroceryIcon(Canvas& canvas, GroceryIcon icon, int centerX, int centerY, int size, const GroceryIconColors& colors) {
  GroceryPen<Canvas> pen(canvas, centerX, centerY, size, colors);
  pen.draw(icon);
}
