// Tiny check helpers for the PC unit tests in ralph/tests (built with MSVC by ralph/run_tests.py).
#pragma once
#include <stdio.h>
#include <string.h>
#include <stdint.h>

static int failedChecks = 0;
static int passedChecks = 0;

#define CHECK(condition, description) do { \
  if (condition) passedChecks++; \
  else { failedChecks++; printf("FAIL %s (line %d)\n", description, __LINE__); } \
} while (0)

#define CHECK_EQUAL_INT(actual, expected, description) do { \
  long long actualValue = (long long)(actual), expectedValue = (long long)(expected); \
  if (actualValue == expectedValue) passedChecks++; \
  else { failedChecks++; printf("FAIL %s: got %lld, expected %lld (line %d)\n", description, actualValue, expectedValue, __LINE__); } \
} while (0)

// A function, so that a text made on the spot still exists while it's compared.
static inline void checkEqualText(const char* actual, const char* expected, const char* description, int line) {
  if (actual && strcmp(actual, expected) == 0) { passedChecks++; return; }
  failedChecks++;
  printf("FAIL %s: got \"%s\", expected \"%s\" (line %d)\n", description, actual ? actual : "(null)", expected, line);
}
#define CHECK_EQUAL_TEXT(actual, expected, description) checkEqualText((actual), (expected), (description), __LINE__)

static int finishTests(const char* suiteName) {
  printf("%s: %d passed, %d failed\n", suiteName, passedChecks, failedChecks);
  return failedChecks == 0 ? 0 : 1;
}
