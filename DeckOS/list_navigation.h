// =====================================================================
//  Up/down in a list (plain C++, PC-tested in ralph/tests/test_list_navigation.cpp).
//  Scrollable lists wrap from the last row to the first and back, but only on a fresh press: a held key
//  (auto-repeat) stops at the end instead of spinning round.
// =====================================================================
#pragma once

inline int stepListIndex(int selected, int count, bool up, bool down, bool autoRepeat, bool wrapAround) {
  if (count <= 0) return 0;
  if (selected < 0) selected = 0;
  if (selected > count - 1) selected = count - 1;
  if (up) {
    if (selected > 0) return selected - 1;
    return wrapAround && !autoRepeat ? count - 1 : 0;
  }
  if (down) {
    if (selected < count - 1) return selected + 1;
    return wrapAround && !autoRepeat ? 0 : count - 1;
  }
  return selected;
}
