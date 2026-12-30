// Host unit test for the ANCS descriptor-range logic.
// Built and run on the PC by ralph/run_tests.py with MSVC; it never runs on the Cardputer.
//
// The test expects DeckOS/ancs_discovery.h to exist. That header must be plain C++
// (only <stdint.h>, no NimBLE / Arduino includes) and must provide:
//
//   struct AncsCharacteristicRecord { uint16_t definitionHandle; uint16_t valueHandle; };
//   struct DescriptorSearchRange    { uint16_t firstHandle; uint16_t lastHandle; bool valid; };
//
//   // Where to look for the descriptors (the 0x2902 CCCD) of one characteristic:
//   // from target.valueHandle + 1 up to (the next characteristic's definitionHandle - 1),
//   // or up to serviceEndHandle when no characteristic follows it.
//   // allCharacteristics may be in any order. valid = false when the range is empty
//   // or target.valueHandle is 0.
//   DescriptorSearchRange descriptorRangeFor(const AncsCharacteristicRecord& target,
//                                            const AncsCharacteristicRecord* allCharacteristics,
//                                            int characteristicCount,
//                                            uint16_t serviceEndHandle);
//
//   // True for the Client Characteristic Configuration descriptor UUID (0x2902).
//   bool isClientConfigDescriptor(uint16_t descriptorUuid16);
#include <stdint.h>
#include <stdio.h>
#include "ancs_discovery.h"

static int failedChecks = 0;
static int passedChecks = 0;

static void expectRange(const char* caseName, DescriptorSearchRange actual, bool expectedValid, uint16_t expectedFirst, uint16_t expectedLast) {
  bool matches = actual.valid == expectedValid && (!expectedValid || (actual.firstHandle == expectedFirst && actual.lastHandle == expectedLast));
  if (matches) { passedChecks++; return; }
  failedChecks++;
  printf("FAIL %s: got valid=%d range 0x%04X-0x%04X, expected valid=%d range 0x%04X-0x%04X\n", caseName, (int)actual.valid,
         actual.firstHandle, actual.lastHandle, (int)expectedValid, expectedFirst, expectedLast);
}

static void expectTrue(const char* caseName, bool condition) {
  if (condition) { passedChecks++; return; }
  failedChecks++;
  printf("FAIL %s\n", caseName);
}

int main() {
  // Layout like a real iPhone: Control Point, Notification Source (+CCCD), Data Source (+CCCD).
  //   0x0030 service | 0x0031/0x0032 Control Point | 0x0033/0x0034 Notification Source, 0x0035 CCCD
  //   0x0036/0x0037 Data Source, 0x0038 CCCD | service end 0x0038
  const AncsCharacteristicRecord controlPoint       = { 0x0031, 0x0032 };
  const AncsCharacteristicRecord notificationSource = { 0x0033, 0x0034 };
  const AncsCharacteristicRecord dataSource         = { 0x0036, 0x0037 };
  const AncsCharacteristicRecord iphoneOrder[] = { controlPoint, notificationSource, dataSource };

  expectRange("notification source range, iPhone order", descriptorRangeFor(notificationSource, iphoneOrder, 3, 0x0038), true, 0x0035, 0x0035);
  expectRange("data source is last, range runs to service end", descriptorRangeFor(dataSource, iphoneOrder, 3, 0x0038), true, 0x0038, 0x0038);
  expectRange("control point has no descriptors", descriptorRangeFor(controlPoint, iphoneOrder, 3, 0x0038), false, 0, 0);

  // Same handles, discovered in a different order: the answer must not change.
  const AncsCharacteristicRecord shuffledOrder[] = { dataSource, controlPoint, notificationSource };
  expectRange("notification source range, shuffled order", descriptorRangeFor(notificationSource, shuffledOrder, 3, 0x0038), true, 0x0035, 0x0035);
  expectRange("data source range, shuffled order", descriptorRangeFor(dataSource, shuffledOrder, 3, 0x0038), true, 0x0038, 0x0038);

  // Notification Source listed last in its service, with an extra descriptor after the CCCD.
  const AncsCharacteristicRecord dataFirst[] = { { 0x0041, 0x0042 }, { 0x0044, 0x0045 }, { 0x0047, 0x0048 } };
  expectRange("last characteristic with two descriptors", descriptorRangeFor(dataFirst[2], dataFirst, 3, 0x004B), true, 0x0049, 0x004B);
  expectRange("middle characteristic", descriptorRangeFor(dataFirst[1], dataFirst, 3, 0x004B), true, 0x0046, 0x0046);

  // Edge cases.
  const AncsCharacteristicRecord missing = { 0, 0 };
  expectRange("missing characteristic (handle 0)", descriptorRangeFor(missing, iphoneOrder, 3, 0x0038), false, 0, 0);
  const AncsCharacteristicRecord endsAtService[] = { { 0x0050, 0x0051 } };
  expectRange("value handle is the service end", descriptorRangeFor(endsAtService[0], endsAtService, 1, 0x0051), false, 0, 0);
  const AncsCharacteristicRecord highHandles[] = { { 0xFFF0, 0xFFF1 } };
  expectRange("no overflow near 0xFFFF", descriptorRangeFor(highHandles[0], highHandles, 1, 0xFFFF), true, 0xFFF2, 0xFFFF);

  expectTrue("0x2902 is the client config descriptor", isClientConfigDescriptor(0x2902));
  expectTrue("0x2901 is not", !isClientConfigDescriptor(0x2901));
  expectTrue("0x2803 is not", !isClientConfigDescriptor(0x2803));

  printf("ANCS discovery: %d passed, %d failed\n", passedChecks, failedChecks);
  return failedChecks == 0 ? 0 : 1;
}
