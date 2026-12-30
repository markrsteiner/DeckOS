// =====================================================================
//  GROCERY: the pure logic (no Arduino, no screen), so ralph/tests can build it on the PC.
//
//  The checklist goes through the items ONE AT A TIME. Each item is answered with
//    BUY        "we need more"
//    DON'T BUY  "we have enough"
//    SKIP       "ask me again later": it goes to the back of the line and comes round again
//  and an answer can be taken back (BACK). "Other" adds a typed item, and "not this, but" answers DON'T BUY to
//  the current item and adds a typed replacement in one step. When nothing is waiting any more the app shows the
//  DONE dialog, where the list can be reviewed and changed before it is sent.
//
//  Files (see app_grocery.h): /deckos/grocery/items.txt is the master list, written in this format
//      # a comment
//      [Pantry]
//      Bread
//      Rice
//      [Produce]
//      Bananas
// =====================================================================
#pragma once
#include <ctype.h>
#include <stdint.h>
#include <string.h>
#include <algorithm>
#include <string>
#include <vector>

// ---------------------------------------------------------------- icons
// One entry per distinct picture. grocery_icons.h draws them; groceryIconForName() picks one from the item's name.
enum GroceryIcon : uint8_t {
  ICON_GENERIC = 0,
  ICON_MILK_JUG, ICON_CARTON_MILK, ICON_CARTON_CREAM, ICON_CARTON_CHOCOLATE, ICON_JUICE_ORANGE, ICON_JUICE_APPLE, ICON_JUICE_BOX,
  ICON_EGGS, ICON_BREAD, ICON_BUNS, ICON_HOT_DOG_BUNS, ICON_TORTILLAS, ICON_CEREAL, ICON_COFFEE_POD, ICON_CRACKERS_SQUARE, ICON_CRACKERS_ROUND,
  ICON_OIL_GREEN, ICON_OIL_GOLD, ICON_OIL_SPRAY, ICON_SYRUP, ICON_PANCAKES, ICON_WAFFLE, ICON_PACKET, ICON_BOX_RICE, ICON_BOX_MAC,
  ICON_SOUP_BOWL, ICON_RICE_BOWL, ICON_POUCH, ICON_JAR_PEANUT_BUTTER, ICON_JAR_JELLY, ICON_JAR_PICKLES, ICON_JAR_OLIVES, ICON_VANILLA,
  ICON_FLOUR_SACK, ICON_SUGAR_SACK, ICON_CHOCOLATE, ICON_PEANUTS, ICON_ALMONDS,
  ICON_BANANA, ICON_APPLE, ICON_GRAPES, ICON_STRAWBERRY, ICON_BLUEBERRIES, ICON_RASPBERRIES, ICON_BLACKBERRIES, ICON_LEMON, ICON_MANDARIN, ICON_AVOCADO, ICON_TOMATO,
  ICON_SALAD, ICON_POTATO, ICON_ONION, ICON_BELL_PEPPER, ICON_BROCCOLI, ICON_CUCUMBER, ICON_CARROTS, ICON_CELERY, ICON_GARLIC, ICON_ZUCCHINI, ICON_JALAPENO,
  ICON_YOGURT, ICON_CHEESE_WEDGE, ICON_CHEESE_SLICES, ICON_CHEESE_SHREDS, ICON_STRING_CHEESE, ICON_BUTTER, ICON_DELI_MEAT, ICON_MOZZARELLA, ICON_HOT_DOG,
  ICON_SQUEEZE_KETCHUP, ICON_SQUEEZE_MUSTARD, ICON_SQUEEZE_MAYO, ICON_SQUEEZE_BBQ, ICON_DRESSING, ICON_CINNAMON_ROLLS, ICON_DOUGH_TUBE,
  ICON_HASH_BROWNS, ICON_FRIES, ICON_CHICKEN_TENDERS, ICON_ICE_CREAM, ICON_POPSICLE,
  ICON_GROUND_BEEF, ICON_CHICKEN_BREAST, ICON_DRUMSTICK, ICON_SAUSAGE_LINKS, ICON_SAUSAGE_PATTIES, ICON_SAUSAGE_ITALIAN, ICON_SAUSAGE_VEGGIE, ICON_BACON, ICON_SALAMI,
  ICON_WATER_BOTTLE, ICON_SELTZER_CAN, ICON_TEA, ICON_CAN_GREEN, ICON_CAN_RED, ICON_SPORTS_BOTTLE, ICON_SPORTS_BOTTLE_RED,
  ICON_PAPER_TOWELS, ICON_TOILET_PAPER, ICON_SOAP_PUMP, ICON_ZIP_BAGS, ICON_FOIL, ICON_VINEGAR,
  GROCERY_ICON_COUNT
};

struct GroceryIconRule { const char* keyword; GroceryIcon icon; };

// The first rule whose keyword is inside the (lower-case) name wins, so the specific ones come first
// ("hot dog bun" before "hot dog", "peanut butter" before "peanut", "olive oil" before "olive").
static const GroceryIconRule GROCERY_ICON_RULES[] = {
  { "chocolate milk", ICON_CARTON_CHOCOLATE }, { "milk box", ICON_JUICE_BOX }, { "uht", ICON_CARTON_MILK },
  { "half and half", ICON_CARTON_CREAM }, { "creamer", ICON_CARTON_CREAM }, { "milk", ICON_MILK_JUG },
  { "orange juice", ICON_JUICE_ORANGE }, { "apple juice", ICON_JUICE_APPLE }, { "juice", ICON_JUICE_ORANGE },
  { " egg", ICON_EGGS },
  { "cinnamon roll", ICON_CINNAMON_ROLLS }, { "biscuit", ICON_DOUGH_TUBE },
  { "hot dog bun", ICON_HOT_DOG_BUNS }, { "hotdog bun", ICON_HOT_DOG_BUNS }, { " bun", ICON_BUNS }, { " roll", ICON_BUNS },
  { "bread", ICON_BREAD }, { "bagel", ICON_BREAD }, { "toast", ICON_BREAD },
  { "tortilla", ICON_TORTILLAS }, { "cereal", ICON_CEREAL }, { "k-cup", ICON_COFFEE_POD }, { "kcup", ICON_COFFEE_POD }, { " coffee", ICON_COFFEE_POD },
  { "ritz", ICON_CRACKERS_ROUND }, { "cracker", ICON_CRACKERS_SQUARE }, { "puffs", ICON_CRACKERS_SQUARE },
  { "oil spray", ICON_OIL_SPRAY }, { "cooking spray", ICON_OIL_SPRAY }, { "olive oil", ICON_OIL_GREEN }, { "avocado oil", ICON_OIL_GREEN },
  { "vegetable oil", ICON_OIL_GOLD }, { "canola", ICON_OIL_GOLD }, { " oil", ICON_OIL_GOLD },
  { "syrup", ICON_SYRUP }, { "pancake", ICON_PANCAKES }, { "waffle", ICON_WAFFLE }, { "liquid iv", ICON_PACKET },
  { "kraft mac", ICON_BOX_MAC }, { "mac &", ICON_BOX_MAC }, { "mac and", ICON_BOX_MAC }, { "rice box", ICON_BOX_RICE }, { "couscous", ICON_BOX_RICE },
  { "soup", ICON_SOUP_BOWL }, { "ramen", ICON_SOUP_BOWL }, { "noodle", ICON_SOUP_BOWL }, { "pasta", ICON_SOUP_BOWL }, { " rice", ICON_RICE_BOWL },
  { "pouch", ICON_POUCH },
  { "peanut butter", ICON_JAR_PEANUT_BUTTER }, { "peanut", ICON_PEANUTS }, { "almond", ICON_ALMONDS }, { "walnut", ICON_ALMONDS }, { "cashew", ICON_ALMONDS }, { "pecan", ICON_ALMONDS }, { " nuts", ICON_PEANUTS },
  { "powdered sugar", ICON_SUGAR_SACK }, { "sugar", ICON_SUGAR_SACK }, { "flour", ICON_FLOUR_SACK },
  { "chocolate", ICON_CHOCOLATE }, { "candy", ICON_CHOCOLATE }, { "vanilla", ICON_VANILLA },
  { "banana", ICON_BANANA }, { "apple", ICON_APPLE }, { "grape", ICON_GRAPES }, { "strawberr", ICON_STRAWBERRY }, { "blueberr", ICON_BLUEBERRIES },
  { "raspberr", ICON_RASPBERRIES }, { "blackberr", ICON_BLACKBERRIES }, { "lemon", ICON_LEMON }, { " lime", ICON_LEMON },
  { "mandarin", ICON_MANDARIN }, { "orange", ICON_MANDARIN }, { "clementine", ICON_MANDARIN }, { "avocado", ICON_AVOCADO }, { "tomato", ICON_TOMATO },
  { "dressing", ICON_DRESSING }, { "salad", ICON_SALAD }, { "lettuce", ICON_SALAD }, { "spinach", ICON_SALAD },
  { "hash brown", ICON_HASH_BROWNS }, { "potato", ICON_POTATO },
  { "onion", ICON_ONION }, { "bell pepper", ICON_BELL_PEPPER }, { "broccoli", ICON_BROCCOLI }, { "cucumber", ICON_CUCUMBER }, { "carrot", ICON_CARROTS },
  { "celery", ICON_CELERY }, { "garlic", ICON_GARLIC }, { "zucchini", ICON_ZUCCHINI }, { "jalapeno", ICON_JALAPENO },
  { "yogurt", ICON_YOGURT },
  { "kraft singles", ICON_CHEESE_SLICES }, { "pepper jack", ICON_CHEESE_SLICES }, { "provolone", ICON_CHEESE_SLICES }, { "swiss", ICON_CHEESE_SLICES },
  { "mexican cheese", ICON_CHEESE_SHREDS }, { "shredded", ICON_CHEESE_SHREDS }, { "string cheese", ICON_STRING_CHEESE },
  { "mozzarella", ICON_MOZZARELLA }, { "parmesan", ICON_CHEESE_WEDGE }, { "cheese", ICON_CHEESE_WEDGE },
  { "butter", ICON_BUTTER }, { "deli", ICON_DELI_MEAT }, { "turkey", ICON_DELI_MEAT }, { " ham", ICON_DELI_MEAT },
  { "hot dog", ICON_HOT_DOG }, { "jelly", ICON_JAR_JELLY }, { " jam", ICON_JAR_JELLY }, { "pickle", ICON_JAR_PICKLES }, { "olive", ICON_JAR_OLIVES },
  { "ketchup", ICON_SQUEEZE_KETCHUP }, { "mustard", ICON_SQUEEZE_MUSTARD }, { "mayo", ICON_SQUEEZE_MAYO }, { "bbq", ICON_SQUEEZE_BBQ },
  { "fries", ICON_FRIES }, { "tender", ICON_CHICKEN_TENDERS }, { "nugget", ICON_CHICKEN_TENDERS }, { "ice cream", ICON_ICE_CREAM }, { "popsicle", ICON_POPSICLE },
  { "ground beef", ICON_GROUND_BEEF }, { "beef", ICON_GROUND_BEEF }, { "steak", ICON_GROUND_BEEF }, { "chicken breast", ICON_CHICKEN_BREAST },
  { "chicken", ICON_DRUMSTICK }, { "veggie sausage", ICON_SAUSAGE_VEGGIE }, { "italian sausage", ICON_SAUSAGE_ITALIAN }, { "links", ICON_SAUSAGE_LINKS },
  { "sausage", ICON_SAUSAGE_PATTIES }, { "bacon", ICON_BACON }, { "salami", ICON_SALAMI },
  { "seltzer", ICON_SELTZER_CAN }, { " water", ICON_WATER_BOTTLE }, { " tea", ICON_TEA }, { "mtn dew", ICON_CAN_GREEN }, { "sprite", ICON_CAN_GREEN }, { "starry", ICON_CAN_GREEN },
  { "coke", ICON_CAN_RED }, { "cola", ICON_CAN_RED }, { "pepsi", ICON_CAN_RED }, { " soda", ICON_CAN_RED },
  { "gatorade", ICON_SPORTS_BOTTLE }, { "body armor", ICON_SPORTS_BOTTLE_RED }, { "powerade", ICON_SPORTS_BOTTLE },
  { "paper towel", ICON_PAPER_TOWELS }, { "toilet paper", ICON_TOILET_PAPER }, { "soap", ICON_SOAP_PUMP }, { "ziploc", ICON_ZIP_BAGS }, { " zip", ICON_ZIP_BAGS },
  { "foil", ICON_FOIL }, { "vinegar", ICON_VINEGAR },
};

inline std::string groceryLowerCase(const std::string& text) {
  std::string lower = text;
  for (char& letter : lower) letter = (char)tolower((unsigned char)letter);
  return lower;
}

inline GroceryIcon groceryIconForName(const std::string& itemName) {
  std::string lower = " " + groceryLowerCase(itemName);   // the leading space lets " oil" mean "the word oil"
  for (const GroceryIconRule& rule : GROCERY_ICON_RULES)
    if (lower.find(rule.keyword) != std::string::npos) return rule.icon;
  return ICON_GENERIC;
}

// ---------------------------------------------------------------- the neutral starter list
struct GroceryDefaultItem { const char* category; const char* name; };
static const GroceryDefaultItem GROCERY_DEFAULT_ITEMS[] = {
  { "Produce", "Apples" },
  { "Produce", "Bananas" },
  { "Produce", "Salad greens" },
  { "Produce", "Tomatoes" },
  { "Produce", "Onions" },
  { "Produce", "Potatoes" },
  { "Produce", "Garlic" },
  { "Produce", "Carrots" },
  { "Dairy & Eggs", "Milk" },
  { "Dairy & Eggs", "Eggs" },
  { "Dairy & Eggs", "Butter" },
  { "Dairy & Eggs", "Cheese" },
  { "Dairy & Eggs", "Yogurt" },
  { "Meat & Protein", "Chicken breast" },
  { "Meat & Protein", "Ground beef" },
  { "Meat & Protein", "Beans" },
  { "Pantry", "Bread" },
  { "Pantry", "Rice" },
  { "Pantry", "Pasta" },
  { "Pantry", "Pasta sauce" },
  { "Pantry", "Olive oil" },
  { "Pantry", "Cereal or oats" },
  { "Pantry", "Peanut butter" },
  { "Pantry", "Coffee or tea" },
  { "Frozen", "Frozen vegetables" },
  { "Frozen", "Frozen fruit" },
  { "Drinks", "Water" },
  { "Drinks", "Orange juice" },
  { "Household", "Paper towels" },
  { "Household", "Toilet paper" },
  { "Household", "Dish soap" },
  { "Household", "Hand soap" },
};
static const int GROCERY_DEFAULT_ITEM_COUNT = (int)(sizeof(GROCERY_DEFAULT_ITEMS) / sizeof(GROCERY_DEFAULT_ITEMS[0]));

static const char* const GROCERY_OTHER_CATEGORY = "Other";   // where typed items go

// ---------------------------------------------------------------- items
enum GroceryState : uint8_t { GROCERY_PENDING = 0, GROCERY_BUY, GROCERY_DONT_BUY };

struct GroceryItem {
  std::string name;
  std::string insteadOf;           // "not this, but": the item this one replaces (empty otherwise)
  uint8_t categoryIndex = 0;       // into GrocerySession::categories
  GroceryState state = GROCERY_PENDING;
  bool skippedBefore = false;      // was skipped at least once and has come back around
  bool isCustom = false;           // typed in with OTHER / NOT THIS, BUT (not part of items.txt)
};

// A name that is safe in a file and on the screen: printable ASCII only, no tab or | or ` (the file formats use them),
// one space between words, no space at either end, first letter capital, at most maxLength characters.
inline std::string groceryCleanName(const std::string& typed, size_t maxLength = 40) {
  std::string clean;
  bool pendingSpace = false;
  for (char letter : typed) {
    unsigned char code = (unsigned char)letter;
    if (code < 32 || code > 126 || letter == '|' || letter == '`') { if (code == '\t' || code == ' ' || code == '\n' || code == '\r') pendingSpace = true; continue; }
    if (letter == ' ') { pendingSpace = true; continue; }
    if (pendingSpace && !clean.empty()) clean += ' ';
    pendingSpace = false;
    clean += letter;
  }
  if (clean.size() > maxLength) { clean.resize(maxLength); while (!clean.empty() && clean.back() == ' ') clean.pop_back(); }
  if (!clean.empty()) clean[0] = (char)toupper((unsigned char)clean[0]);
  return clean;
}

// ---------------------------------------------------------------- the items.txt format
struct GroceryListEntry { std::string category, name; };

inline std::string groceryTrim(const std::string& text) {
  size_t first = 0, last = text.size();
  while (first < last && isspace((unsigned char)text[first])) ++first;
  while (last > first && isspace((unsigned char)text[last - 1])) --last;
  return text.substr(first, last - first);
}

inline std::vector<GroceryListEntry> parseGroceryItemsText(const std::string& text) {
  std::vector<GroceryListEntry> entries;
  std::string category = "Groceries";
  size_t lineStart = 0;
  while (lineStart <= text.size()) {
    size_t lineEnd = text.find('\n', lineStart);
    if (lineEnd == std::string::npos) lineEnd = text.size();
    std::string line = groceryTrim(text.substr(lineStart, lineEnd - lineStart));
    lineStart = lineEnd + 1;
    if (line.empty() || line[0] == '#') continue;
    if (line[0] == '[') {
      size_t close = line.find(']');
      std::string heading = groceryCleanName(line.substr(1, close == std::string::npos ? std::string::npos : close - 1), 20);
      if (!heading.empty()) category = heading;
      continue;
    }
    std::string name = groceryCleanName(line, 48);
    if (!name.empty()) entries.push_back({ category, name });
    if (entries.size() >= 400) break;   // a sane upper limit for a handheld
  }
  return entries;
}

inline std::string formatGroceryItemsText(const std::vector<GroceryListEntry>& entries) {
  std::string text = "# DeckOS Grocery Master List\n"
                     "# Format: [Category] headings, one item per line, # for comments.\n"
                     "# Edit on the device (E in GROCERY), via Settings > SHARE FILES,\n"
                     "# or pull the SD card and edit /deckos/grocery/items.txt in any text editor.\n"
                     "# See README.txt in this folder. Delete items.txt to restore the starter list.\n";
  // Keep categories in order of first appearance, grouping items cleanly under each heading.
  std::vector<std::string> order;
  for (const GroceryListEntry& entry : entries) {
    if (std::find(order.begin(), order.end(), entry.category) == order.end()) order.push_back(entry.category);
  }
  for (const std::string& category : order) {
    text += "\n[" + category + "]\n";
    for (const GroceryListEntry& entry : entries) {
      if (entry.category == category) text += entry.name + "\n";
    }
  }
  return text;
}

inline std::vector<GroceryListEntry> groceryDefaultEntries() {
  std::vector<GroceryListEntry> entries;
  for (int index = 0; index < GROCERY_DEFAULT_ITEM_COUNT; ++index) entries.push_back({ GROCERY_DEFAULT_ITEMS[index].category, GROCERY_DEFAULT_ITEMS[index].name });
  return entries;
}

inline std::string groceryDefaultItemsText() {
  return formatGroceryItemsText(groceryDefaultEntries());
}

inline const char* groceryReadmeText() {
  return
    "DeckOS Grocery List - SD Card Format\n"
    "====================================\n\n"
    "File: /deckos/grocery/items.txt\n\n"
    "You can edit items.txt right on the Cardputer (press E in GROCERY),\n"
    "over Wi-Fi (Settings > CONNECTIVITY > SHARE FILES), or by pulling the\n"
    "microSD card and opening items.txt in any plain text editor.\n\n"
    "FORMAT:\n"
    "  - Lines starting with # are comments (ignored).\n"
    "  - Lines in [brackets] set the category/section for items below them.\n"
    "  - Every other non-blank line is one grocery item.\n"
    "  - Blank lines are ignored.\n\n"
    "EXAMPLE:\n"
    "  # My weekend list\n"
    "  [Produce]\n"
    "  Apples\n"
    "  Spinach\n\n"
    "  [Pantry]\n"
    "  Pasta\n"
    "  Olive oil\n\n"
    "Save the file as plain UTF-8 / ASCII text (keep the .txt extension).\n"
    "If you delete items.txt, DeckOS recreates the neutral starter list.\n";
}

// ---------------------------------------------------------------- a shopping run
class GrocerySession {
 public:
  std::vector<std::string> categories;
  std::vector<GroceryItem> items;
  std::vector<int> waiting;   // indexes of the items still to be asked, in order; waiting.front() is on screen

  void startFresh(const std::vector<GroceryListEntry>& entries) {
    categories.clear(); items.clear(); waiting.clear(); undoSteps.clear();
    for (const GroceryListEntry& entry : entries) {
      GroceryItem item;
      item.name = entry.name;
      item.categoryIndex = categoryIndexFor(entry.category);
      items.push_back(item);
      waiting.push_back((int)items.size() - 1);
    }
  }

  uint8_t categoryIndexFor(const std::string& category) {
    for (size_t index = 0; index < categories.size(); ++index) if (categories[index] == category) return (uint8_t)index;
    categories.push_back(category);
    return (uint8_t)(categories.size() - 1);
  }

  int currentIndex() const { return waiting.empty() ? -1 : waiting.front(); }
  const GroceryItem* current() const { return waiting.empty() ? nullptr : &items[waiting.front()]; }
  const std::string& categoryOf(const GroceryItem& item) const { return categories[item.categoryIndex]; }
  bool allAnswered() const { return waiting.empty(); }
  int waitingCount() const { return (int)waiting.size(); }
  int countWithState(GroceryState wanted) const { int count = 0; for (const GroceryItem& item : items) if (item.state == wanted) ++count; return count; }
  int buyCount() const { return countWithState(GROCERY_BUY); }
  int dontBuyCount() const { return countWithState(GROCERY_DONT_BUY); }
  int answeredCount() const { return (int)items.size() - waitingCount(); }
  bool hasProgress() const { return !undoSteps.empty() || answeredCount() > 0; }

  // The current item: BUY or DON'T BUY. It leaves the line.
  bool answerCurrent(GroceryState answer) {
    if (waiting.empty() || answer == GROCERY_PENDING) return false;
    UndoStep step = { UNDO_ANSWER, waiting.front(), items[waiting.front()].state, items[waiting.front()].skippedBefore };
    items[waiting.front()].state = answer;
    waiting.erase(waiting.begin());
    undoSteps.push_back(step);
    return true;
  }

  // SKIP: to the back of the line. Returns false when it is the only one left (it comes straight back).
  bool skipCurrent() {
    if (waiting.empty()) return false;
    UndoStep step = { UNDO_SKIP, waiting.front(), items[waiting.front()].state, items[waiting.front()].skippedBefore };
    undoSteps.push_back(step);
    items[waiting.front()].skippedBefore = true;
    int skipped = waiting.front();
    waiting.erase(waiting.begin());
    waiting.push_back(skipped);
    return waiting.size() > 1;
  }

  // Adds an item that is wanted. A name that is already on the list just turns that item to BUY (no duplicates).
  // Returns its index, and sets alreadyOnList when it was one of the existing items.
  int addWanted(const std::string& typedName, const std::string& replaces, bool& alreadyOnList) {
    alreadyOnList = false;
    std::string name = groceryCleanName(typedName);
    if (name.empty()) return -1;
    std::string wanted = groceryLowerCase(name);
    for (size_t index = 0; index < items.size(); ++index) {
      if (groceryLowerCase(items[index].name) != wanted) continue;
      alreadyOnList = true;
      UndoStep step = { UNDO_TURN_ON, (int)index, items[index].state, items[index].skippedBefore };
      removeFromWaiting((int)index, step.waitingPosition);
      items[index].state = GROCERY_BUY;
      undoSteps.push_back(step);
      return (int)index;
    }
    GroceryItem item;
    item.name = name;
    item.insteadOf = groceryCleanName(replaces, 48);
    item.categoryIndex = categoryIndexFor(GROCERY_OTHER_CATEGORY);
    item.state = GROCERY_BUY;
    item.isCustom = true;
    items.push_back(item);
    undoSteps.push_back({ UNDO_ADD, (int)items.size() - 1, GROCERY_PENDING, false });
    return (int)items.size() - 1;
  }

  // NOT THIS, BUT: the current item is answered DON'T BUY and the typed item is added, as ONE step (BACK undoes both).
  // Returns false (and changes nothing) when there is no current item or nothing usable was typed.
  bool replaceCurrent(const std::string& typedName) {
    if (waiting.empty() || groceryCleanName(typedName).empty()) return false;
    std::string replacedName = items[waiting.front()].name;
    size_t stepsBefore = undoSteps.size();
    answerCurrent(GROCERY_DONT_BUY);
    bool alreadyOnList = false;
    addWanted(typedName, replacedName, alreadyOnList);
    UndoStep combined = { UNDO_REPLACE, 0, GROCERY_PENDING, false };
    combined.partCount = (int)(undoSteps.size() - stepsBefore);
    undoSteps.push_back(combined);
    return true;
  }

  // BACK: takes the last step back. Returns false when there is nothing to take back.
  bool goBack() {
    if (undoSteps.empty()) return false;
    UndoStep step = undoSteps.back();
    undoSteps.pop_back();
    if (step.kind == UNDO_REPLACE) {
      for (int part = 0; part < step.partCount && !undoSteps.empty(); ++part) {
        UndoStep inner = undoSteps.back();
        undoSteps.pop_back();
        undoOne(inner);
      }
      return true;
    }
    undoOne(step);
    return true;
  }

  // The review screen: change an item's answer. Items nobody has asked about yet leave the line.
  void setState(int index, GroceryState state) {
    if (index < 0 || index >= (int)items.size() || state == GROCERY_PENDING) return;
    int ignoredPosition;
    removeFromWaiting(index, ignoredPosition);
    items[index].state = state;
    undoSteps.clear();   // the steps remember positions in the line
  }

  // Review: a typed item can be removed again.
  bool removeCustom(int index) {
    if (index < 0 || index >= (int)items.size() || !items[index].isCustom) return false;
    int ignoredPosition;
    removeFromWaiting(index, ignoredPosition);
    items.erase(items.begin() + index);
    for (int& waitingIndex : waiting) if (waitingIndex > index) --waitingIndex;
    undoSteps.clear();
    return true;
  }

  // Everything still waiting is left out of the list (the "finish early" choice).
  int dropWaiting() {
    int dropped = (int)waiting.size();
    for (int index : waiting) items[index].state = GROCERY_DONT_BUY;
    waiting.clear();
    undoSteps.clear();
    return dropped;
  }

  // ---- the list that gets sent
  std::string buildShoppingListText(const std::string& dateLine) const {
    std::string text = "Grocery list";
    if (!dateLine.empty()) text += " - " + dateLine;
    int total = buyCount();
    text += "\n" + std::to_string(total) + (total == 1 ? " item" : " items") + " to buy\n";
    for (size_t category = 0; category < categories.size(); ++category) {
      bool headingWritten = false;
      for (const GroceryItem& item : items) {
        if (item.state != GROCERY_BUY || item.categoryIndex != category) continue;
        if (!headingWritten) { text += "\n" + groceryLowerCase(categories[category]) + ":\n"; headingWritten = true; }
        text += "- " + item.name;
        if (!item.insteadOf.empty()) text += " (instead of " + item.insteadOf + ")";
        text += "\n";
      }
    }
    return text;
  }

  // ---- saving a half-finished run (so leaving the app never loses it)
  // One line per item: state<TAB>category<TAB>name<TAB>instead-of<TAB>custom. The first lines are the ones still waiting,
  // in the order they will be asked (P = never skipped, S = skipped before), then the answered ones (B = buy, N = don't).
  std::string serialize() const {
    std::string text = "DECKOS-GROCERY 1\n";
    auto writeItem = [&](char stateLetter, const GroceryItem& item) {
      text += std::string(1, stateLetter) + "\t" + categories[item.categoryIndex] + "\t" + item.name + "\t" + item.insteadOf + "\t" + (item.isCustom ? "1" : "0") + "\n";
    };
    for (int index : waiting) writeItem(items[index].skippedBefore ? 'S' : 'P', items[index]);
    for (const GroceryItem& item : items) if (item.state != GROCERY_PENDING) writeItem(item.state == GROCERY_BUY ? 'B' : 'N', item);
    return text;
  }

  // Starts from the master list, then lays the saved answers over it (matched by name, so editing items.txt between
  // runs is fine). Returns false when the text is not a saved run.
  bool restore(const std::vector<GroceryListEntry>& masterList, const std::string& savedText) {
    if (savedText.compare(0, 15, "DECKOS-GROCERY ") != 0) return false;
    startFresh(masterList);
    std::vector<int> savedOrder;
    std::vector<bool> seen(items.size(), false);
    size_t lineStart = savedText.find('\n');
    lineStart = lineStart == std::string::npos ? savedText.size() : lineStart + 1;
    int linesRead = 0;
    while (lineStart < savedText.size() && linesRead < 1000) {
      size_t lineEnd = savedText.find('\n', lineStart);
      if (lineEnd == std::string::npos) lineEnd = savedText.size();
      std::string line = savedText.substr(lineStart, lineEnd - lineStart);
      lineStart = lineEnd + 1;
      ++linesRead;
      std::vector<std::string> fields;
      size_t fieldStart = 0;
      for (;;) {
        size_t tab = line.find('\t', fieldStart);
        if (tab == std::string::npos) { fields.push_back(line.substr(fieldStart)); break; }
        fields.push_back(line.substr(fieldStart, tab - fieldStart));
        fieldStart = tab + 1;
      }
      while (fields.size() < 5) fields.push_back("");
      char stateLetter = fields[0].empty() ? '?' : fields[0][0];
      if (strchr("PSBN", stateLetter) == nullptr) continue;
      std::string name = groceryCleanName(fields[2], 48);
      if (name.empty()) continue;
      int index = -1;
      if (fields[4] == "1") {
        GroceryItem custom;
        custom.name = name;
        custom.insteadOf = groceryCleanName(fields[3], 48);
        custom.categoryIndex = categoryIndexFor(GROCERY_OTHER_CATEGORY);
        custom.isCustom = true;
        items.push_back(custom);
        seen.push_back(false);
        index = (int)items.size() - 1;
      } else {
        std::string wanted = groceryLowerCase(name);
        for (size_t candidate = 0; candidate < items.size(); ++candidate)
          if (!items[candidate].isCustom && !seen[candidate] && groceryLowerCase(items[candidate].name) == wanted) { index = (int)candidate; break; }
      }
      if (index < 0) continue;   // an item that is no longer in items.txt
      seen[index] = true;
      items[index].skippedBefore = stateLetter == 'S';
      items[index].state = stateLetter == 'B' ? GROCERY_BUY : stateLetter == 'N' ? GROCERY_DONT_BUY : GROCERY_PENDING;
      if (items[index].state == GROCERY_PENDING) savedOrder.push_back(index);
    }
    // Waiting: the saved ones in their saved order, then items that are new in items.txt (never asked yet).
    waiting = savedOrder;
    for (size_t index = 0; index < items.size(); ++index)
      if (!seen[index] && !items[index].isCustom) waiting.push_back((int)index);
    undoSteps.clear();
    return true;
  }

 private:
  enum UndoKind : uint8_t { UNDO_ANSWER, UNDO_SKIP, UNDO_ADD, UNDO_TURN_ON, UNDO_REPLACE };
  struct UndoStep {
    UndoKind kind;
    int itemIndex;
    GroceryState previousState;
    bool previousSkipped;
    int waitingPosition = 0;   // UNDO_TURN_ON: where the item was in the line
    int partCount = 0;         // UNDO_REPLACE: how many steps before it belong to it
  };
  std::vector<UndoStep> undoSteps;

  void removeFromWaiting(int index, int& positionWas) {
    positionWas = 0;
    for (size_t position = 0; position < waiting.size(); ++position)
      if (waiting[position] == index) { positionWas = (int)position; waiting.erase(waiting.begin() + position); return; }
    positionWas = -1;
  }

  void undoOne(const UndoStep& step) {
    if (step.itemIndex < 0 || step.itemIndex >= (int)items.size()) return;
    GroceryItem& item = items[step.itemIndex];
    switch (step.kind) {
      case UNDO_ANSWER:
        item.state = step.previousState;
        item.skippedBefore = step.previousSkipped;
        waiting.insert(waiting.begin(), step.itemIndex);
        break;
      case UNDO_SKIP: {
        auto found = std::find(waiting.begin(), waiting.end(), step.itemIndex);
        if (found != waiting.end()) waiting.erase(found);
        item.skippedBefore = step.previousSkipped;
        waiting.insert(waiting.begin(), step.itemIndex);
        break;
      }
      case UNDO_ADD:
        if (step.itemIndex == (int)items.size() - 1) items.pop_back();
        break;
      case UNDO_TURN_ON:
        item.state = step.previousState;
        item.skippedBefore = step.previousSkipped;
        if (step.previousState == GROCERY_PENDING && step.waitingPosition >= 0)
          waiting.insert(waiting.begin() + std::min((size_t)step.waitingPosition, waiting.size()), step.itemIndex);
        break;
      case UNDO_REPLACE: break;
    }
  }
};

// ---------------------------------------------------------------- long lists: split for services with a message size limit
// Splits on line ends so no item is cut in half. Every part is at most maxBytes (a single line longer than that is cut).
inline std::vector<std::string> groceryChunkText(const std::string& text, size_t maxBytes) {
  std::vector<std::string> parts;
  std::string current;
  size_t lineStart = 0;
  while (lineStart < text.size()) {
    size_t lineEnd = text.find('\n', lineStart);
    std::string line = text.substr(lineStart, lineEnd == std::string::npos ? std::string::npos : lineEnd - lineStart + 1);
    lineStart = lineEnd == std::string::npos ? text.size() : lineEnd + 1;
    if (line.size() > maxBytes) line.resize(maxBytes);
    if (current.size() + line.size() > maxBytes) { parts.push_back(current); current.clear(); }
    current += line;
  }
  if (!current.empty() || parts.empty()) parts.push_back(current);
  return parts;
}

// ---------------------------------------------------------------- keys on the item screen
// What a key press does while the checklist shows one item. Letters are only commands here: the typing screens
// (OTHER, NOT THIS BUT) read the raw keys instead, so a letter typed in a name never answers an item.
enum GroceryAction : uint8_t {
  GROCERY_ACTION_NONE = 0, GROCERY_ACTION_BUY, GROCERY_ACTION_DONT_BUY, GROCERY_ACTION_SKIP, GROCERY_ACTION_BACK,
  GROCERY_ACTION_OTHER, GROCERY_ACTION_NOT_THIS_BUT, GROCERY_ACTION_FINISH_EARLY, GROCERY_ACTION_LEAVE
};

struct GroceryKeyInput {
  char typedCharacter = 0;
  bool enter = false, tab = false, backspace = false, up = false, down = false, left = false, right = false;
  bool escapeOrBack = false;               // the ` key (back) or Fn+`
  bool autoRepeat = false;                 // the repeats of a held key: never an answer
  bool ctrl = false, alt = false, opt = false;   // chords are never answers
};

inline GroceryAction groceryActionForKey(const GroceryKeyInput& key) {
  if (key.autoRepeat || key.ctrl || key.alt || key.opt) return GROCERY_ACTION_NONE;
  char letter = (char)tolower((unsigned char)key.typedCharacter);
  if (key.enter || key.up || letter == 'y' || letter == 'b') return GROCERY_ACTION_BUY;
  if (key.down || letter == 'n' || letter == 'd') return GROCERY_ACTION_DONT_BUY;
  if (key.right || letter == ' ' || letter == 's') return GROCERY_ACTION_SKIP;
  if (key.backspace || key.left) return GROCERY_ACTION_BACK;
  if (key.tab) return GROCERY_ACTION_NOT_THIS_BUT;
  if (letter == 'o') return GROCERY_ACTION_OTHER;
  if (letter == 'f') return GROCERY_ACTION_FINISH_EARLY;
  if (key.escapeOrBack) return GROCERY_ACTION_LEAVE;
  return GROCERY_ACTION_NONE;
}
