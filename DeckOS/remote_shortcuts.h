// =====================================================================
//  IR remote shortcut keys (pure logic, PC-tested in
//  ralph/tests/test_remote_shortcuts.cpp). Each button in remote_profiles.h
//  carries its key. Common keys mean the same thing on every device:
//  P power, = and - up/down (volume, speed, temperature), M mute,
//  ; . , / the d-pad, ENTER OK, B back, U menu.
//  ` stays Back to the device list, L opens the full list, Y the test signal.
// =====================================================================
#pragma once
#include <string.h>

constexpr char SHORTCUT_ENTER = '\n';

inline bool remoteKeyIsReserved(char key) { return key == '`' || key == 'l' || key == 'y' || key == '\\' || key == 0; }   // \ is the app's settings

// letters match either case, + is =, _ is -
inline char normalizeRemoteKey(char typed_key) {
  if (typed_key >= 'A' && typed_key <= 'Z') return (char)(typed_key - 'A' + 'a');
  if (typed_key == '+') return '=';
  if (typed_key == '_') return '-';
  return typed_key;
}

// what the key cap says: "P", "=", "OK"
inline void remoteKeyName(char key, char (&name)[4]) {
  if (key == SHORTCUT_ENTER) { strcpy(name, "OK"); return; }
  name[0] = key >= 'a' && key <= 'z' ? (char)(key - 'a' + 'A') : key;
  name[1] = 0;
}

// index of the profile's button on this key, -1 if the profile has none
template <typename Key>
inline int remoteButtonForKey(const Key* keys, int key_count, char typed_key) {
  char key = normalizeRemoteKey(typed_key);
  if (remoteKeyIsReserved(key)) return -1;
  for (int index = 0; index < key_count; ++index)
    if (keys[index].shortcut_key == key) return index;
  return -1;
}
