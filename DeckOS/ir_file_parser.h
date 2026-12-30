// =====================================================================
//  Reads Flipper-IRDB ".ir" files (the same files the built-in remotes in remote_profiles.h came from),
//  so a new TV, fan or heater is a file on the SD card (/deckos/remote/NAME.ir) instead of a rebuild.
//  One line at a time; the caller reads the file so nothing here touches the SD card.
//
//  Supported: type "raw" (up to 96 mark/space pairs, which is all the sender can fit), and type "parsed"
//  with the protocols DeckOS can already send: NEC, NECext, Samsung32, SIRC (12 bit), SIRC15.
//  Anything else (RC5, RC6, Kaseikyo, SIRC20, NEC42, ...) is skipped and counted, never sent wrong.
//  Plain C++ so ralph/tests can build it.
// =====================================================================
#pragma once
#include "remote_profiles.h"   // IrFormat
#include <stdint.h>
#include <stdlib.h>
#include <string>
#include <vector>

struct LoadedIrKey {
  std::string label;
  IrFormat format = IrFormat::Raw;
  uint32_t word = 0;              // the bits to send, first bit in bit 0 (same packing as the built-in remotes)
  uint8_t carrier_khz = 38;
  std::vector<uint16_t> pulses;   // mark, space, mark, space... in microseconds (Raw only)
};

constexpr size_t IR_FILE_MAX_KEYS = 48;             // the key list shows 6 rows; this keeps a big air-conditioner file small
constexpr size_t IR_FILE_MAX_RAW_PAIRS = 96;        // sendRemoteKey() has room for 96 mark/space pairs
constexpr size_t IR_FILE_MAX_TOTAL_PULSES = 6000;   // 12 KB of raw timings across the whole file
constexpr size_t IR_FILE_MAX_LINE = 1536;           // longer lines are cut by the caller; a cut raw line is refused

class IrFileParser {
public:
  std::vector<LoadedIrKey> keys;
  int unsupported_key_count = 0;   // keys skipped: other protocol, raw too long, or a damaged line
  int dropped_key_count = 0;       // good keys left out because the file has more than IR_FILE_MAX_KEYS

  // line_was_cut: the caller had to stop reading this line at IR_FILE_MAX_LINE characters.
  void feedLine(const std::string& raw_line, bool line_was_cut = false) {
    std::string line = trimmed(raw_line);
    if (line.empty() || line[0] == '#') return;
    size_t colon = line.find(':');
    if (colon == std::string::npos) return;
    std::string field = line.substr(0, colon);
    std::string value = trimmed(line.substr(colon + 1));

    if (field == "name") {
      finishKey();
      key_open = true;
      key_damaged = false;
      current = LoadedIrKey();
      current.label = value;
      type.clear(); protocol.clear(); address_text.clear(); command_text.clear();
      raw_frequency = 38000;
      return;
    }
    if (!key_open) return;
    if (line_was_cut) key_damaged = true;   // whatever this line said is incomplete
    if (field == "type") type = value;
    else if (field == "protocol") protocol = value;
    else if (field == "address") address_text = value;
    else if (field == "command") command_text = value;
    else if (field == "frequency") raw_frequency = (uint32_t)atol(value.c_str());
    else if (field == "data") readRawData(value);
  }

  // Call once after the last line.
  void finish() { finishKey(); }

private:
  LoadedIrKey current;
  bool key_open = false, key_damaged = false, raw_too_long = false;
  std::string type, protocol, address_text, command_text;
  uint32_t raw_frequency = 38000;
  size_t total_pulses = 0;

  static std::string trimmed(const std::string& text) {
    size_t first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return "";
    size_t last = text.find_last_not_of(" \t\r\n");
    return text.substr(first, last - first + 1);
  }

  // "EE 87 00 00" -> bytes[0..3] = 0xEE, 0x87, 0, 0 (Flipper prints the low byte first).
  static bool readFourBytes(const std::string& text, uint8_t bytes[4]) {
    size_t at = 0;
    for (int index = 0; index < 4; ++index) {
      while (at < text.size() && text[at] == ' ') ++at;
      if (at + 2 > text.size()) return false;
      int value = 0;
      for (int digit = 0; digit < 2; ++digit) {
        char c = text[at + digit];
        int nibble = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (nibble < 0) return false;
        value = value * 16 + nibble;
      }
      bytes[index] = (uint8_t)value;
      at += 2;
    }
    return true;
  }

  void readRawData(const std::string& value) {
    current.pulses.clear();
    raw_too_long = false;
    size_t at = 0;
    while (at < value.size()) {
      while (at < value.size() && value[at] == ' ') ++at;
      if (at >= value.size()) break;
      uint32_t number = 0;
      size_t digits = 0;
      while (at < value.size() && value[at] >= '0' && value[at] <= '9') { number = number * 10 + (value[at] - '0'); ++at; ++digits; if (number > 1000000) break; }
      if (!digits || (at < value.size() && value[at] != ' ')) { key_damaged = true; return; }
      if (number > 65535) number = 65535;
      if (current.pulses.size() >= IR_FILE_MAX_RAW_PAIRS * 2) { raw_too_long = true; return; }
      current.pulses.push_back((uint16_t)number);
    }
  }

  bool decodeParsedKey() {
    uint8_t address[4], command[4];
    if (!readFourBytes(address_text, address) || !readFourBytes(command_text, command)) return false;
    if (protocol == "NEC") {
      current.format = IrFormat::NecExtended;
      current.word = address[0] | (uint32_t)(uint8_t)~address[0] << 8 | (uint32_t)command[0] << 16 | (uint32_t)(uint8_t)~command[0] << 24;
    } else if (protocol == "NECext") {
      current.format = IrFormat::NecExtended;
      current.word = address[0] | (uint32_t)address[1] << 8 | (uint32_t)command[0] << 16 | (uint32_t)command[1] << 24;
    } else if (protocol == "Samsung32") {
      current.format = IrFormat::Samsung;
      current.word = address[0] | (uint32_t)address[0] << 8 | (uint32_t)command[0] << 16 | (uint32_t)(uint8_t)~command[0] << 24;
    } else if (protocol == "SIRC") {
      if (address[0] > 0x1f || command[0] > 0x7f) return false;
      current.format = IrFormat::Sony12;
      current.word = command[0] | (uint32_t)address[0] << 7;
      current.carrier_khz = 40;
    } else if (protocol == "SIRC15") {
      if (command[0] > 0x7f) return false;
      current.format = IrFormat::Sony15;
      current.word = command[0] | (uint32_t)address[0] << 7;
      current.carrier_khz = 40;
    } else {
      return false;
    }
    return true;
  }

  void finishKey() {
    if (!key_open) return;
    key_open = false;
    bool usable = false;
    if (!key_damaged && !current.label.empty()) {
      if (type == "parsed") {
        usable = decodeParsedKey();
      } else if (type == "raw" && !raw_too_long && current.pulses.size() >= 2 &&
                 raw_frequency >= 20000 && raw_frequency <= 60000 &&
                 total_pulses + current.pulses.size() <= IR_FILE_MAX_TOTAL_PULSES) {
        current.format = IrFormat::Raw;
        current.word = 0;
        current.carrier_khz = (uint8_t)((raw_frequency + 500) / 1000);
        total_pulses += current.pulses.size();
        usable = true;
      }
    }
    if (!usable) { ++unsupported_key_count; return; }
    if (keys.size() >= IR_FILE_MAX_KEYS) { ++dropped_key_count; return; }
    if (current.format != IrFormat::Raw) current.pulses.clear();
    keys.push_back(std::move(current));
  }
};
