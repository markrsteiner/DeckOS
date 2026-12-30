// PC checks for the GROCERY app's logic (DeckOS/grocery_logic.h): the one-at-a-time queue with skip and back,
// "other" / "not this, but", the saved run, the list that gets sent, and which keys do what.
// REQUIRES: grocery_logic.h
#include "grocery_logic.h"
#include "test_support.h"

// For text that comes out of a function: keeps the std::string alive while it is compared.
#define CHECK_STRING(actual, expected, description) do { std::string actualString = (actual); CHECK_EQUAL_TEXT(actualString.c_str(), expected, description); } while (0)

static GrocerySession freshSession(std::initializer_list<const char*> names) {
  std::vector<GroceryListEntry> entries;
  for (const char* name : names) entries.push_back({ "Test", name });
  GrocerySession session;
  session.startFresh(entries);
  return session;
}

static std::string currentName(const GrocerySession& session) { return session.current() ? session.current()->name : "(none)"; }

static void testQueueSkipAndBack() {
  GrocerySession session = freshSession({ "Milk", "Eggs", "Bread", "Butter" });
  CHECK_STRING(currentName(session), "Milk", "starts at the first item");
  CHECK(session.skipCurrent(), "skip with others left says something else is next");
  CHECK_STRING(currentName(session), "Eggs", "skipping moves on");
  session.answerCurrent(GROCERY_BUY);
  session.answerCurrent(GROCERY_DONT_BUY);
  CHECK_STRING(currentName(session), "Butter", "next in line");
  session.answerCurrent(GROCERY_BUY);
  CHECK_STRING(currentName(session), "Milk", "the skipped item comes round again at the end");
  CHECK(session.current()->skippedBefore, "and it is marked as skipped before");
  CHECK(!session.skipCurrent(), "skipping the only one left reports that nothing else is next");
  CHECK_STRING(currentName(session), "Milk", "it comes straight back");
  session.answerCurrent(GROCERY_BUY);
  CHECK(session.allAnswered(), "nothing waiting after the last answer");
  CHECK_EQUAL_INT(session.buyCount(), 3, "milk, eggs, butter to buy");
  CHECK_EQUAL_INT(session.dontBuyCount(), 1, "bread not needed");
  CHECK(!session.answerCurrent(GROCERY_BUY), "no current item to answer when everything is answered");
}

static void testBack() {
  GrocerySession session = freshSession({ "Milk", "Eggs", "Bread" });
  session.answerCurrent(GROCERY_BUY);
  session.skipCurrent();                       // eggs skipped: line is Bread, Eggs
  CHECK_STRING(currentName(session), "Bread", "bread is next after skipping eggs");
  CHECK(session.goBack(), "back undoes the skip");
  CHECK_STRING(currentName(session), "Eggs", "eggs are on screen again");
  CHECK(!session.current()->skippedBefore, "undoing a skip clears its mark");
  CHECK(session.goBack(), "back undoes the milk answer");
  CHECK_STRING(currentName(session), "Milk", "milk is back");
  CHECK_EQUAL_INT(session.buyCount(), 0, "and it is no longer counted");
  CHECK(!session.goBack(), "nothing left to take back at the very start");
  session.answerCurrent(GROCERY_DONT_BUY);
  session.goBack();
  session.answerCurrent(GROCERY_BUY);          // changed my mind
  CHECK_EQUAL_INT(session.buyCount(), 1, "an answer can be changed with back");
  CHECK_EQUAL_INT(session.dontBuyCount(), 0, "the old answer is gone");
}

static void testOtherAndNotThisBut() {
  GrocerySession session = freshSession({ "Regular milk", "Eggs" });
  bool already = false;
  int added = session.addWanted("  oat   milk ", "", already);
  CHECK(added >= 0 && !already, "a new typed item is added");
  CHECK_EQUAL_TEXT(session.items[added].name.c_str(), "Oat milk", "spaces tidied and the first letter capital");
  CHECK(session.items[added].isCustom, "it is marked as typed in");
  CHECK_EQUAL_INT(session.buyCount(), 1, "a typed item is wanted at once");
  CHECK_STRING(currentName(session), "Regular milk", "adding does not change what is on screen");
  CHECK(session.goBack(), "back removes the typed item again");
  CHECK_EQUAL_INT((long long)session.items.size(), 2, "it is gone");

  int again = session.addWanted("EGGS", "", already);
  CHECK(already && again == 1, "typing an item that is already listed does not add a copy");
  CHECK_EQUAL_INT(session.buyCount(), 1, "it is just turned to BUY");
  CHECK_EQUAL_INT(session.waitingCount(), 1, "and it no longer needs asking");
  session.goBack();
  CHECK_EQUAL_INT(session.waitingCount(), 2, "back puts it in the line again");
  CHECK_EQUAL_INT(session.buyCount(), 0, "and not wanted any more");

  CHECK(!session.replaceCurrent("   "), "not this, but with nothing typed changes nothing");
  CHECK_EQUAL_INT(session.dontBuyCount(), 0, "so the current item is untouched");
  CHECK(session.replaceCurrent("lactose free milk"), "not this, but works");
  CHECK_EQUAL_INT(session.dontBuyCount(), 1, "the current item is DON'T BUY");
  CHECK_EQUAL_INT(session.buyCount(), 1, "and the new one is BUY");
  CHECK_STRING(currentName(session), "Eggs", "on to the next item");
  std::string list = session.buildShoppingListText("");
  CHECK(list.find("- Lactose free milk (instead of Regular milk)") != std::string::npos, "the list says what it replaces");
  CHECK(list.find("- Regular milk\n") == std::string::npos, "and the replaced item is not on the list");
  CHECK(session.goBack(), "one back undoes both halves");
  CHECK_STRING(currentName(session), "Regular milk", "the replaced item is on screen again");
  CHECK_EQUAL_INT(session.buyCount(), 0, "the typed one is gone");
  CHECK_EQUAL_INT(session.dontBuyCount(), 0, "and the answer is undone");
  CHECK_EQUAL_INT((long long)session.items.size(), 2, "no leftovers");
}

static void testReview() {
  GrocerySession session = freshSession({ "A", "B", "C" });
  session.answerCurrent(GROCERY_BUY);
  session.setState(0, GROCERY_DONT_BUY);
  CHECK_EQUAL_INT(session.buyCount(), 0, "review can switch an item off");
  session.setState(2, GROCERY_BUY);            // C was never asked: it leaves the line
  CHECK_EQUAL_INT(session.waitingCount(), 1, "an unasked item that is flagged leaves the line");
  CHECK_STRING(currentName(session), "B", "B is still waiting");
  bool already;
  session.addWanted("Soap", "", already);
  CHECK(session.removeCustom(3), "a typed item can be removed in review");
  CHECK(!session.removeCustom(0), "a listed item cannot");
  CHECK_EQUAL_INT((long long)session.items.size(), 3, "list is back to three");
  CHECK_EQUAL_INT(session.dropWaiting(), 1, "finishing early leaves out what is still waiting");
  CHECK(session.allAnswered(), "nothing waits afterwards");
  CHECK_EQUAL_INT(session.buyCount(), 1, "only C is bought");
}

static void testShoppingListText() {
  GrocerySession session;
  session.startFresh({ { "Fridge", "Milk" }, { "Fruits", "Apples" }, { "Fridge", "Eggs" }, { "Fruits", "Grapes" } });
  session.answerCurrent(GROCERY_BUY);          // Milk
  session.answerCurrent(GROCERY_BUY);          // Apples
  session.answerCurrent(GROCERY_DONT_BUY);     // Eggs
  session.answerCurrent(GROCERY_BUY);          // Grapes
  bool already;
  session.addWanted("paper plates", "", already);
  std::string text = session.buildShoppingListText("Mon Dec 14");
  const char* expected = "Grocery list - Mon Dec 14\n4 items to buy\n\nfridge:\n- Milk\n\nfruits:\n- Apples\n- Grapes\n\nother:\n- Paper plates\n";
  CHECK_EQUAL_TEXT(text.c_str(), expected, "the list groups by section and leaves out what isn't needed");
  GrocerySession empty = freshSession({ "X" });
  empty.answerCurrent(GROCERY_DONT_BUY);
  CHECK(empty.buildShoppingListText("").find("0 items to buy") != std::string::npos, "an empty list says 0 items");
  GrocerySession single = freshSession({ "X" });
  single.answerCurrent(GROCERY_BUY);
  CHECK(single.buildShoppingListText("").find("1 item to buy") != std::string::npos, "one item is singular");
}

static void testSaveAndRestore() {
  std::vector<GroceryListEntry> master = { { "A", "Milk" }, { "A", "Eggs" }, { "B", "Bread" }, { "B", "Butter" }, { "B", "Jam" } };
  GrocerySession session;
  session.startFresh(master);
  session.answerCurrent(GROCERY_BUY);          // Milk
  session.skipCurrent();                       // Eggs skipped
  session.answerCurrent(GROCERY_DONT_BUY);     // Bread
  bool already;
  session.addWanted("Oat milk", "Milk", already);
  std::string saved = session.serialize();
  GrocerySession restored;
  CHECK(restored.restore(master, saved), "a saved run restores");
  CHECK_EQUAL_INT(restored.buyCount(), 2, "buys come back (Milk and the typed Oat milk)");
  CHECK_EQUAL_INT(restored.dontBuyCount(), 1, "don't buys come back");
  CHECK_STRING(currentName(restored), "Butter", "the line continues where it was");
  restored.answerCurrent(GROCERY_BUY);
  restored.answerCurrent(GROCERY_BUY);
  CHECK_STRING(currentName(restored), "Eggs", "the skipped item is still at the back of the line");
  CHECK(restored.current()->skippedBefore, "and still marked");
  bool foundCustom = false;
  for (const GroceryItem& item : restored.items) if (item.isCustom && item.name == "Oat milk" && item.insteadOf == "Milk") foundCustom = true;
  CHECK(foundCustom, "the typed item keeps what it replaces");

  // items.txt edited between runs: Jam removed, Cheese added.
  std::vector<GroceryListEntry> editedMaster = { { "A", "Milk" }, { "A", "Eggs" }, { "B", "Bread" }, { "B", "Butter" }, { "B", "Cheese" } };
  GrocerySession edited;
  CHECK(edited.restore(editedMaster, saved), "restoring against an edited list works");
  int cheese = -1;
  for (size_t index = 0; index < edited.items.size(); ++index) if (edited.items[index].name == "Cheese") cheese = (int)index;
  CHECK(cheese >= 0 && edited.items[cheese].state == GROCERY_PENDING, "a new item in items.txt is asked");
  CHECK_EQUAL_INT(edited.waiting.back(), cheese, "at the end of the line");
  GrocerySession garbage;
  CHECK(!garbage.restore(master, "hello"), "something that isn't a saved run is refused");
  CHECK(!garbage.restore(master, ""), "an empty file is refused");
  GrocerySession damaged;
  CHECK(damaged.restore(master, "DECKOS-GROCERY 1\nX\tA\tMilk\t\t0\nB\tA\t\t\t0\nB\tA\tNothing like it\t\t0\nB\tA\tEggs\n"), "damaged lines are skipped");
  CHECK_EQUAL_INT(damaged.buyCount(), 1, "and good ones still count (Eggs with missing fields)");
}

static void testItemsFile() {
  std::string text = groceryDefaultItemsText();
  std::vector<GroceryListEntry> parsed = parseGroceryItemsText(text);
  CHECK_EQUAL_INT((long long)parsed.size(), GROCERY_DEFAULT_ITEM_COUNT, "the written default list reads back in full");
  bool same = parsed.size() == (size_t)GROCERY_DEFAULT_ITEM_COUNT;
  for (size_t index = 0; same && index < parsed.size(); ++index)
    same = parsed[index].name == GROCERY_DEFAULT_ITEMS[index].name && parsed[index].category == GROCERY_DEFAULT_ITEMS[index].category;
  CHECK(same, "same names, same sections, same order");
  std::vector<GroceryListEntry> hand = parseGroceryItemsText("# comment\n\n[Pantry]\r\n  rice  \n\n#skip\n[Fridge]\nmilk\n|\n[ ]\nsoda\n");
  CHECK_EQUAL_INT((long long)hand.size(), 3, "comments and blank lines are ignored");
  CHECK_EQUAL_TEXT(hand[0].category.c_str(), "Pantry", "a heading sets the section");
  CHECK_EQUAL_TEXT(hand[0].name.c_str(), "Rice", "names are trimmed and capitalised");
  CHECK_EQUAL_TEXT(hand[2].category.c_str(), "Fridge", "an empty heading keeps the old section");
  CHECK_EQUAL_INT((long long)parseGroceryItemsText("").size(), 0, "an empty file has no items");
  std::vector<GroceryListEntry> unheaded = parseGroceryItemsText("bread");
  CHECK_EQUAL_TEXT(unheaded[0].category.c_str(), "Groceries", "items before any heading get a default section");

  // Neutral starter list: non-empty, no duplicates, clean round-trip through formatGroceryItemsText()
  CHECK(GROCERY_DEFAULT_ITEM_COUNT >= 20, "starter list has at least 20 neutral staples");
  for (int index = 0; index < GROCERY_DEFAULT_ITEM_COUNT; ++index)
    for (int other = index + 1; other < GROCERY_DEFAULT_ITEM_COUNT; ++other)
      if (!strcmp(GROCERY_DEFAULT_ITEMS[index].name, GROCERY_DEFAULT_ITEMS[other].name)) { printf("duplicate item: %s\n", GROCERY_DEFAULT_ITEMS[index].name); ++failedChecks; }
  std::vector<GroceryListEntry> starter = groceryDefaultEntries();
  std::string formatted = formatGroceryItemsText(starter);
  std::vector<GroceryListEntry> reparsed = parseGroceryItemsText(formatted);
  CHECK_EQUAL_INT((long long)reparsed.size(), (long long)starter.size(), "formatGroceryItemsText round-trips cleanly");
  CHECK(formatted.find("[Produce]") != std::string::npos && formatted.find("[Pantry]") != std::string::npos, "starter list uses [Category] headings");
  // Edit/add/remove round-trip
  starter.push_back({ "Bakery", "Sourdough" });
  starter.erase(starter.begin());
  std::vector<GroceryListEntry> edited = parseGroceryItemsText(formatGroceryItemsText(starter));
  CHECK_EQUAL_INT((long long)edited.size(), (long long)starter.size(), "add + delete round-trips cleanly");
  CHECK_EQUAL_TEXT(edited.back().category.c_str(), "Bakery", "new category preserved");
  CHECK_EQUAL_TEXT(edited.back().name.c_str(), "Sourdough", "new item preserved");
}

static void testCleanName() {
  CHECK_STRING(groceryCleanName("  hello   world  "), "Hello world", "spaces collapse and trim");
  CHECK_STRING(groceryCleanName("a|b\tc`d"), "Ab cd", "bar and backtick are dropped, a tab is a space");
  CHECK_STRING(groceryCleanName("caf\xC3\xA9"), "Caf", "anything that isn't plain ASCII is dropped");
  CHECK_STRING(groceryCleanName(""), "", "nothing stays nothing");
  CHECK_STRING(groceryCleanName("\t|`"), "", "only unusable characters leaves nothing");
  CHECK_EQUAL_INT((long long)groceryCleanName(std::string(100, 'x'), 40).size(), 40, "the length is capped");
  CHECK_STRING(groceryCleanName("aaaa bbbb", 5), "Aaaa", "a cut never leaves a trailing space");
}

static void testChunking() {
  std::string text = "Grocery list\n3 items to buy\n\nfridge:\n- Milk\n- Eggs\n- Butter\n";
  std::vector<std::string> whole = groceryChunkText(text, 4000);
  CHECK_EQUAL_INT((long long)whole.size(), 1, "a short list is one part");
  CHECK_EQUAL_TEXT(whole[0].c_str(), text.c_str(), "unchanged");
  std::vector<std::string> parts = groceryChunkText(text, 30);
  CHECK(parts.size() > 1, "a long list is split");
  std::string joined;
  bool allShort = true, cutAtLineEnds = true;
  for (const std::string& part : parts) { joined += part; allShort = allShort && part.size() <= 30; cutAtLineEnds = cutAtLineEnds && part.back() == '\n'; }
  CHECK_EQUAL_TEXT(joined.c_str(), text.c_str(), "the parts put together are the whole list");
  CHECK(allShort, "every part fits");
  CHECK(cutAtLineEnds, "no item is cut in half");
  CHECK_EQUAL_INT((long long)groceryChunkText("", 100).size(), 1, "an empty text is still one (empty) part");
}

static void testIcons() {
  struct { const char* name; GroceryIcon icon; } expectations[] = {
    { "Regular milk", ICON_MILK_JUG }, { "Milk (UHT)", ICON_CARTON_MILK }, { "Chocolate milk", ICON_CARTON_CHOCOLATE }, { "Milk Boxes", ICON_JUICE_BOX },
    { "Half and Half", ICON_CARTON_CREAM }, { "Eggs", ICON_EGGS }, { "Hot Dog Buns", ICON_HOT_DOG_BUNS }, { "Sandwich Buns", ICON_BUNS },
    { "Hot dogs", ICON_HOT_DOG }, { "Cinnamon rolls", ICON_CINNAMON_ROLLS }, { "Canned biscuits", ICON_DOUGH_TUBE },
    { "Peanut butter", ICON_JAR_PEANUT_BUTTER }, { "Peanuts", ICON_PEANUTS }, { "Butter (2 sticks)", ICON_BUTTER }, { "Olive oil", ICON_OIL_GREEN },
    { "Avocado oil", ICON_OIL_GREEN }, { "Avocado", ICON_AVOCADO }, { "Olives", ICON_JAR_OLIVES }, { "Oil spray", ICON_OIL_SPRAY },
    { "Vegetable oil", ICON_OIL_GOLD }, { "Carrot sticks", ICON_CARROTS }, { "Fruit pouches", ICON_POUCH }, { "Yogurt pouch", ICON_POUCH },
    { "Yogurt (plain)", ICON_YOGURT }, { "Kraft Mac & Cheese", ICON_BOX_MAC }, { "Pepper jack cheese", ICON_CHEESE_SLICES },
    { "Bell peppers", ICON_BELL_PEPPER }, { "Salad dressing", ICON_DRESSING }, { "Salad Packs", ICON_SALAD }, { "Orange juice", ICON_JUICE_ORANGE },
    { "Mandarins", ICON_MANDARIN }, { "Apple juice", ICON_JUICE_APPLE }, { "Apples", ICON_APPLE }, { "Seltzer water", ICON_SELTZER_CAN },
    { "Bottled water", ICON_WATER_BOTTLE }, { "Green tea", ICON_TEA }, { "Frozen chicken tenders", ICON_CHICKEN_TENDERS },
    { "Chicken thighs", ICON_DRUMSTICK }, { "Chicken breast", ICON_CHICKEN_BREAST }, { "Sausage links", ICON_SAUSAGE_LINKS },
    { "Sausage (1 lb)", ICON_SAUSAGE_PATTIES }, { "Veggie sausages", ICON_SAUSAGE_VEGGIE }, { "Italian sausage", ICON_SAUSAGE_ITALIAN },
    { "Hash browns", ICON_HASH_BROWNS }, { "Potatoes", ICON_POTATO }, { "Frozen waffles", ICON_WAFFLE }, { "Rice box mixes", ICON_BOX_RICE },
    { "White rice", ICON_RICE_BOWL }, { "Noodles", ICON_SOUP_BOWL }, { "Ziploc bags", ICON_ZIP_BAGS }, { "Toilet paper", ICON_TOILET_PAPER },
    { "Paper towels", ICON_PAPER_TOWELS }, { "Coke", ICON_CAN_RED }, { "Sprite", ICON_CAN_GREEN }, { "Starry", ICON_CAN_GREEN }, { "Mtn Dew", ICON_CAN_GREEN },
    { "OAT MILK", ICON_MILK_JUG }, { "tea bags", ICON_TEA }, { "Steak", ICON_GROUND_BEEF }, { "Chamomile", ICON_GENERIC }, { "Paper plates", ICON_GENERIC },
    { "Pineapple", ICON_APPLE }, { "Cheese puffs", ICON_CRACKERS_SQUARE }, { "Crackers", ICON_CRACKERS_SQUARE }, { "Ritz crackers", ICON_CRACKERS_ROUND }, { "Kraft singles", ICON_CHEESE_SLICES },
  };
  for (auto& expectation : expectations) {
    GroceryIcon got = groceryIconForName(expectation.name);
    if (got != expectation.icon) printf("icon for \"%s\": got %d, expected %d\n", expectation.name, (int)got, (int)expectation.icon);
    CHECK(got == expectation.icon, expectation.name);
  }
  int generic = 0;
  for (int index = 0; index < GROCERY_DEFAULT_ITEM_COUNT; ++index) {
    if (groceryIconForName(GROCERY_DEFAULT_ITEMS[index].name) == ICON_GENERIC) ++generic;
  }
  CHECK(generic <= 4, "most starter list items have dedicated pictures");
}

static GroceryKeyInput key(char typed) { GroceryKeyInput input; input.typedCharacter = typed; return input; }

static void testKeys() {
  CHECK(groceryActionForKey(key('y')) == GROCERY_ACTION_BUY && groceryActionForKey(key('B')) == GROCERY_ACTION_BUY, "Y and B buy");
  GroceryKeyInput enter; enter.enter = true;
  CHECK(groceryActionForKey(enter) == GROCERY_ACTION_BUY, "Enter buys");
  CHECK(groceryActionForKey(key('n')) == GROCERY_ACTION_DONT_BUY && groceryActionForKey(key('D')) == GROCERY_ACTION_DONT_BUY, "N and D don't buy");
  CHECK(groceryActionForKey(key(' ')) == GROCERY_ACTION_SKIP && groceryActionForKey(key('s')) == GROCERY_ACTION_SKIP, "space and S skip");
  GroceryKeyInput right; right.right = true; right.typedCharacter = '/';
  GroceryKeyInput left; left.left = true; left.typedCharacter = ',';
  GroceryKeyInput up; up.up = true; up.typedCharacter = ';';
  GroceryKeyInput down; down.down = true; down.typedCharacter = '.';
  CHECK(groceryActionForKey(right) == GROCERY_ACTION_SKIP, "right skips");
  CHECK(groceryActionForKey(left) == GROCERY_ACTION_BACK, "left goes back");
  CHECK(groceryActionForKey(up) == GROCERY_ACTION_BUY, "up buys");
  CHECK(groceryActionForKey(down) == GROCERY_ACTION_DONT_BUY, "down doesn't buy");
  GroceryKeyInput backspace; backspace.backspace = true;
  CHECK(groceryActionForKey(backspace) == GROCERY_ACTION_BACK, "backspace goes back");
  GroceryKeyInput tab; tab.tab = true;
  CHECK(groceryActionForKey(tab) == GROCERY_ACTION_NOT_THIS_BUT, "Tab is not this, but");
  CHECK(groceryActionForKey(key('o')) == GROCERY_ACTION_OTHER, "O is other");
  CHECK(groceryActionForKey(key('f')) == GROCERY_ACTION_FINISH_EARLY, "F finishes early");
  GroceryKeyInput backKey; backKey.typedCharacter = '`'; backKey.escapeOrBack = true;
  CHECK(groceryActionForKey(backKey) == GROCERY_ACTION_LEAVE, "` leaves");
  CHECK(groceryActionForKey(key('q')) == GROCERY_ACTION_NONE && groceryActionForKey(key('7')) == GROCERY_ACTION_NONE, "other keys do nothing");
  GroceryKeyInput held = key('y'); held.autoRepeat = true;
  CHECK(groceryActionForKey(held) == GROCERY_ACTION_NONE, "a held key never answers twice");
  GroceryKeyInput heldEnter = enter; heldEnter.autoRepeat = true;
  CHECK(groceryActionForKey(heldEnter) == GROCERY_ACTION_NONE, "a held Enter never answers twice");
  GroceryKeyInput chord = key('n'); chord.ctrl = true;
  CHECK(groceryActionForKey(chord) == GROCERY_ACTION_NONE, "Ctrl+N is not an answer");
  GroceryKeyInput optKey = key('y'); optKey.opt = true;
  CHECK(groceryActionForKey(optKey) == GROCERY_ACTION_NONE, "Opt+Y is not an answer");
}

int main() {
  testQueueSkipAndBack();
  testBack();
  testOtherAndNotThisBut();
  testReview();
  testShoppingListText();
  testSaveAndRestore();
  testItemsFile();
  testCleanName();
  testChunking();
  testIcons();
  testKeys();
  return finishTests("grocery");
}
