// REQUIRES: ir_file_parser.h remote_profiles.h
// Verifies Flipper-IRDB ".ir" parsing (NEC, NECext, Samsung32, SIRC, SIRC15, raw),
// refusal of unsupported/corrupt keys, and integrity of the built-in IR library.
#include "test_support.h"
#include "ir_file_parser.h"
#include <string.h>
#include <string>

static void feedText(IrFileParser& parser, const std::string& text) {
  size_t start = 0;
  while (start <= text.size()) {
    size_t end = text.find('\n', start);
    if (end == std::string::npos) end = text.size();
    parser.feedLine(text.substr(start, end - start));
    start = end + 1;
  }
  parser.finish();
}

int main() {
  // Verify the generated built-in Flipper-IRDB library covers all 7 categories cleanly.
  CHECK(builtInRemoteCount >= 30, "built-in library has >= 30 verified profiles");
  CHECK_EQUAL_INT(irCategoryCount, 7, "built-in library has 7 device categories");
  for (int cat = 0; cat < irCategoryCount; ++cat) {
    int count = 0;
    for (int i = 0; i < builtInRemoteCount; ++i) {
      if (!strcmp(remotes[i].category, irCategories[cat])) {
        ++count;
        CHECK(remotes[i].count >= 2 && remotes[i].keys != nullptr, "every profile has >= 2 keys");
        CHECK(remotes[i].khz >= 20 && remotes[i].khz <= 60, "carrier frequency in valid range");
      }
    }
    CHECK(count >= 2, "every category has >= 2 built-in profiles");
  }

  // Byte order and packing, one protocol at a time (Flipper .ir format).
  IrFileParser small;
  feedText(small,
    "Filetype: IR signals file\r\nVersion: 1\r\n#\r\n"
    "name: Plain_NEC\r\ntype: parsed\r\nprotocol: NEC\r\naddress: 04 00 00 00\r\ncommand: 08 00 00 00\r\n#\r\n"
    "name: Ext\ntype: parsed\nprotocol: NECext\naddress: EE 87 00 00\ncommand: 04 8E 00 00\n#\n"
    "name: Sam\ntype: parsed\nprotocol: Samsung32\naddress: 07 00 00 00\ncommand: 02 00 00 00\n#\n"
    "name: Sony12\ntype: parsed\nprotocol: SIRC\naddress: 01 00 00 00\ncommand: 15 00 00 00\n#\n"
    "name: Sony15\ntype: parsed\nprotocol: SIRC15\naddress: 97 00 00 00\ncommand: 23 00 00 00\n#\n"
    "name: Tape\ntype: raw\nfrequency: 36000\nduty_cycle: 0.330000\ndata: 900 450 560 560 560 1690 560\n#\n");
  CHECK_EQUAL_INT(small.keys.size(), 6, "six keys");
  CHECK_EQUAL_INT(small.unsupported_key_count, 0, "none refused");
  if (small.keys.size() == 6) {
    CHECK_EQUAL_TEXT(small.keys[0].label.c_str(), "Plain_NEC", "label is kept");
    CHECK(small.keys[0].format == IrFormat::NecExtended && small.keys[0].word == 0xf708fb04u, "NEC: address, ~address, command, ~command");
    CHECK(small.keys[1].format == IrFormat::NecExtended && small.keys[1].word == 0x8e0487eeu, "NECext packing");
    CHECK(small.keys[2].format == IrFormat::Samsung && small.keys[2].word == 0xfd020707u, "Samsung32 packing");
    CHECK(small.keys[3].format == IrFormat::Sony12 && small.keys[3].word == 0x95u && small.keys[3].carrier_khz == 40, "SIRC 12 bit at 40 kHz");
    CHECK(small.keys[4].format == IrFormat::Sony15 && small.keys[4].word == 0x4ba3u, "SIRC15");
    CHECK(small.keys[5].format == IrFormat::Raw && small.keys[5].carrier_khz == 36 && small.keys[5].pulses.size() == 7, "raw keeps carrier & timings");
  }

  // Unsupported / corrupt entries are skipped and counted.
  IrFileParser mixed;
  feedText(mixed,
    "name: RC5 key\ntype: parsed\nprotocol: RC5\naddress: 05 00 00 00\ncommand: 0C 00 00 00\n#\n"
    "name: Kaseikyo key\ntype: parsed\nprotocol: Kaseikyo\naddress: 80 02 20 00\ncommand: D0 03 00 00\n#\n"
    "name: Bad hex\ntype: parsed\nprotocol: NEC\naddress: ZZ 00 00 00\ncommand: 08 00 00 00\n#\n"
    "name: Sony address too big\ntype: parsed\nprotocol: SIRC\naddress: 40 00 00 00\ncommand: 15 00 00 00\n#\n"
    "name: Odd frequency\ntype: raw\nfrequency: 5000\ndata: 100 200\n#\n"
    "name: Good\ntype: parsed\nprotocol: NECext\naddress: EE 87 00 00\ncommand: 04 8E 00 00\n#\n");
  CHECK_EQUAL_INT(mixed.keys.size(), 1, "only the good key is kept");
  CHECK_EQUAL_INT(mixed.unsupported_key_count, 5, "five refused and counted");

  // Long raw & cut line checks.
  std::string long_raw = "name: Long\ntype: raw\nfrequency: 38000\ndata:";
  for (int index = 0; index < 200; ++index) long_raw += " 500";
  long_raw += "\n#\nname: Fits\ntype: raw\nfrequency: 38000\ndata: 500 500 500 500\n";
  IrFileParser too_long;
  feedText(too_long, long_raw);
  CHECK(too_long.keys.size() == 1 && too_long.keys[0].label == "Fits", "raw over 96 pairs refused");
  CHECK_EQUAL_INT(too_long.unsupported_key_count, 1, "and counted");

  IrFileParser cut;
  cut.feedLine("name: Cut");
  cut.feedLine("type: raw");
  cut.feedLine("frequency: 38000");
  cut.feedLine("data: 500 500 500 5", true);
  cut.finish();
  CHECK_EQUAL_INT(cut.keys.size(), 0, "cut raw line refused");
  CHECK_EQUAL_INT(cut.unsupported_key_count, 1, "and counted");

  return finishTests("ir_file_parser");
}
