// REQUIRES: remote_shortcuts.h remote_profiles.h
// Every button in every built-in Flipper-IRDB profile has a valid, non-reserved, unique shortcut key
// and valid protocol/carrier data.
#include "test_support.h"
#include "remote_profiles.h"
#include "remote_shortcuts.h"

int main() {
  for (const RemoteProfile& profile : remotes) {
    CHECK(profile.khz >= 20 && profile.khz <= 60, "carrier frequency in range");
    for (int index = 0; index < profile.count; ++index) {
      const RemoteKey& key = profile.keys[index];
      if (key.shortcut_key == 0) continue;
      if (key.label[0] >= '0' && key.label[0] <= '9' && !key.label[1]) CHECK(key.shortcut_key == key.label[0], "a number button is on its own number key");
      CHECK(!remoteKeyIsReserved(key.shortcut_key), "shortcut key is not reserved (` L Y \\)");
      CHECK(normalizeRemoteKey(key.shortcut_key) == key.shortcut_key, "shortcut keys are stored normalized");
      CHECK(remoteButtonForKey(profile.keys, profile.count, key.shortcut_key) == index, "no two buttons in a profile share a key");
      if (key.format == IrFormat::Raw) {
        CHECK(key.pulses != nullptr && key.count >= 3 && (key.count % 2) == 1, "raw signal valid and ends on a mark");
      } else {
        CHECK(key.format == IrFormat::NecExtended || key.format == IrFormat::Samsung ||
              key.format == IrFormat::Sony12 || key.format == IrFormat::Sony15, "supported parsed protocol");
      }
    }
  }
  CHECK(normalizeRemoteKey('P') == 'p' && normalizeRemoteKey('+') == '=' && normalizeRemoteKey('_') == '-', "normalizing");
  char name[4];
  remoteKeyName(SHORTCUT_ENTER, name); CHECK(!strcmp(name, "OK"), "enter key cap");
  remoteKeyName('p', name); CHECK(!strcmp(name, "P"), "letter key cap");
  return finishTests("remote_shortcuts");
}
