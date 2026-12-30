// REQUIRES: list_navigation.h
// stepListIndex(selected, count, up, down, autoRepeat, wrapAround): wraps only on a fresh press, never on auto-repeat.
#include "test_support.h"
#include "list_navigation.h"

int main() {
  CHECK(stepListIndex(0, 5, false, true, false, false) == 1, "down moves");
  CHECK(stepListIndex(3, 5, true, false, false, false) == 2, "up moves");
  CHECK(stepListIndex(4, 5, false, true, false, false) == 4, "no wrap: stays at the bottom");
  CHECK(stepListIndex(0, 5, true, false, false, false) == 0, "no wrap: stays at the top");
  CHECK(stepListIndex(4, 5, false, true, false, true) == 0, "wrap: bottom to top");
  CHECK(stepListIndex(0, 5, true, false, false, true) == 4, "wrap: top to bottom");
  CHECK(stepListIndex(4, 5, false, true, true, true) == 4, "held key stops at the bottom");
  CHECK(stepListIndex(0, 5, true, false, true, true) == 0, "held key stops at the top");
  CHECK(stepListIndex(2, 5, false, true, true, true) == 3, "held key still moves inside the list");
  CHECK(stepListIndex(0, 0, false, true, false, true) == 0, "empty list");
  CHECK(stepListIndex(0, 1, false, true, false, true) == 0, "one row wraps onto itself");
  CHECK(stepListIndex(9, 5, false, false, false, true) == 4, "out of range is pulled back in");
  CHECK(stepListIndex(2, 5, false, false, false, true) == 2, "no key: unchanged");
  return finishTests("list_navigation");
}
