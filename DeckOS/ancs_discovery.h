// =====================================================================
//  ANCS descriptor ranges: where to look for the switches that turn the
//  iPhone's notifications on.
//
//  One ble_gattc_disc_all_dscs() over the whole ANCS service doesn't work:
//  NimBLE reports the same handle as chr_val_handle for every descriptor it
//  finds, so the 0x2902 CCCDs never match the Notification Source / Data
//  Source value handles. Instead, search each characteristic's own range:
//  from just after its value handle up to just before the next
//  characteristic's declaration (or the service end).
//
//  Plain C++ on purpose (only <stdint.h>): ralph/tests/test_ancs_discovery.cpp
//  compiles and runs this on the PC.
// =====================================================================
#pragma once
#include <stdint.h>

struct AncsCharacteristicRecord { uint16_t definitionHandle; uint16_t valueHandle; };
struct DescriptorSearchRange    { uint16_t firstHandle; uint16_t lastHandle; bool valid; };

// Where target's descriptors live. allCharacteristics may be in any order.
// valid = false when target is missing (valueHandle 0) or has no room for descriptors.
inline DescriptorSearchRange descriptorRangeFor(const AncsCharacteristicRecord& target,
                                                const AncsCharacteristicRecord* allCharacteristics,
                                                int characteristicCount,
                                                uint16_t serviceEndHandle) {
  DescriptorSearchRange searchRange = { 0, 0, false };
  if (target.valueHandle == 0 || target.valueHandle >= serviceEndHandle) return searchRange;
  // 32-bit math so 0xFFFF + 1 can't wrap around
  uint32_t firstHandle = (uint32_t)target.valueHandle + 1;
  uint32_t lastHandle = serviceEndHandle;
  for (int index = 0; index < characteristicCount; ++index) {
    uint32_t nextDefinition = allCharacteristics[index].definitionHandle;
    if (nextDefinition > target.valueHandle && nextDefinition - 1 < lastHandle) lastHandle = nextDefinition - 1;
  }
  if (firstHandle > lastHandle) return searchRange;
  searchRange.firstHandle = (uint16_t)firstHandle;
  searchRange.lastHandle = (uint16_t)lastHandle;
  searchRange.valid = true;
  return searchRange;
}

// The Client Characteristic Configuration descriptor: writing 0x0001 to it turns notifications on.
inline bool isClientConfigDescriptor(uint16_t descriptorUuid16) { return descriptorUuid16 == 0x2902; }
