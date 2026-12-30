// =====================================================================
//  How the arrows move in the main menu, in both views. The real menu (DeckOS.ino) and the tutorial's practice menu
//  (tutorial_course.h) both use this, so practice can't drift away from the real thing.
//  Plain C++, tested in ralph/tests/test_menu_navigation.cpp.
// =====================================================================
#pragma once

// The ring: right and down go to the next app, left and up to the one before, round and round.
inline int menuRingDirection(bool left, bool right, bool up, bool down) { return (right || down) - (left || up); }
inline int stepMenuRing(int position, int count, int direction) { return count > 0 ? ((position + direction) % count + count) % count : 0; }

// The grid (TAB): left and right are the same as on the ring; up and down move one row and stop at the edges.
inline int stepMenuGrid(int position, int count, int columns, bool left, bool right, bool up, bool down) {
  if (left) return stepMenuRing(position, count, -1);
  if (right) return stepMenuRing(position, count, 1);
  if (up && position - columns >= 0) return position - columns;
  if (down && position + columns < count) return position + columns;
  return position;
}
