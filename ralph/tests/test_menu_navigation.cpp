// PC checks for the arrows in the main menu, ring and grid (DeckOS/menu_navigation.h), and that the tutorial's practice menu
// moves the same way.
// REQUIRES: menu_navigation.h
// REQUIRES: tutorial_course.h
#include <initializer_list>
#include "menu_navigation.h"
#include "tutorial_course.h"
#include "test_support.h"

int main() {
  for (int count : { 21, 22 }) {   // with and without WHAT IS THIS?
    bool ring = true, grid = true, vertical = true;
    for (int at = 0; at < count; ++at) {
      int next = (at + 1) % count, before = (at + count - 1) % count;
      ring = ring && stepMenuRing(at, count, menuRingDirection(false, true, false, false)) == next && stepMenuRing(at, count, menuRingDirection(false, false, false, true)) == next
                  && stepMenuRing(at, count, menuRingDirection(true, false, false, false)) == before && stepMenuRing(at, count, menuRingDirection(false, false, true, false)) == before
                  && stepMenuRing(at, count, menuRingDirection(false, false, false, false)) == at;
      grid = grid && stepMenuGrid(at, count, 3, true, false, false, false) == before && stepMenuGrid(at, count, 3, false, true, false, false) == next && stepMenuGrid(at, count, 3, false, false, false, false) == at;
      vertical = vertical && stepMenuGrid(at, count, 3, false, false, true, false) == (at >= 3 ? at - 3 : at) && stepMenuGrid(at, count, 3, false, false, false, true) == (at + 3 < count ? at + 3 : at);
    }
    CHECK(ring, "the ring turns both ways and wraps"); CHECK(grid, "left and right mean the same on the grid"); CHECK(vertical, "up and down move a row and stop at the edges");
  }
  // the practice menu, against the same rules
  for (int id : { 81, 84 }) for (LessonInput key : { LessonInput::Left, LessonInput::Right, LessonInput::Up, LessonInput::Down }) {
    TutorialCourse course; course.start(0, tutorialStepIndex(id)); int expected = course.cursor, count = course.step().count; bool same = true;
    int direction = menuRingDirection(key == LessonInput::Left, key == LessonInput::Right, key == LessonInput::Up, key == LessonInput::Down);
    for (int i = 0; i < 12 && !course.rewarding; ++i) { course.input(key, i); expected = stepMenuRing(expected, count, direction); same = same && course.cursor == expected; }
    CHECK(same, "practice moves like the real ring");
  }
  TutorialCourse find; find.start(0, tutorialStepIndex(81)); CHECK(find.cursor != PRACTICE_GAMES && find.step().target == PRACTICE_GAMES, "GAMES has to be found");
  TutorialCourse again; again.start(0, tutorialStepIndex(84)); CHECK(again.cursor == PRACTICE_GAMES && again.step().target == PRACTICE_CLOCK, "the second time starts where they came home: on GAMES");
  TutorialCourse arrive; arrive.start(0, tutorialStepIndex(83)); arrive.input(LessonInput::Back, 10); arrive.update(5000, true); CHECK(arrive.step().id == 84 && arrive.cursor == PRACTICE_GAMES, "also when they get there by playing");
  return finishTests("menu_navigation");
}
