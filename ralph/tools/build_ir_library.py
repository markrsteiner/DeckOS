"""
Build DeckOS/remote_profiles.h from real, verified open-source IR files in
Lucaslhm/Flipper-IRDB (CC0 1.0 Universal Public Domain).

Never invents IR codes. Every single code emitted comes straight from a fetched
Flipper-IRDB .ir file, and every source path + URL + license is recorded in
ralph/tools/ir_library_sources.json and in the header comment of remote_profiles.h.
"""
import json
import os
import re
import subprocess
import urllib.parse
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
OUT_HEADER = ROOT / "DeckOS" / "remote_profiles.h"
OUT_MANIFEST = ROOT / "ralph" / "tools" / "ir_library_sources.json"
REPO = "Lucaslhm/Flipper-IRDB"
BRANCH = "main"
RAW_BASE = f"https://raw.githubusercontent.com/{REPO}/{BRANCH}/"

# Desired category -> Flipper-IRDB folder(s) -> preferred brand substrings (display_label, path_patterns)
CATEGORIES = [
    ("TVs", ["TVs"], [
        ("Samsung TV", ["samsung"]),
        ("LG TV", ["lg"]),
        ("Sony TV", ["sony"]),
        ("Roku / TCL TV", ["roku", "tcl"]),
        ("Vizio TV", ["vizio"]),
        ("Hisense TV", ["hisense"]),
        ("Insignia TV", ["insignia"]),
        ("Panasonic TV", ["panasonic"]),
        ("Philips TV", ["philips"]),
        ("Toshiba TV", ["toshiba"]),
        ("Sharp TV", ["sharp"]),
    ]),
    ("Soundbars & Audio", ["SoundBars", "Audio_and_Video_Receivers"], [
        ("Samsung Soundbar", ["soundbars/samsung"]),
        ("Vizio Soundbar", ["soundbars/vizio"]),
        ("LG Soundbar", ["soundbars/lg"]),
        ("Sony Audio", ["soundbars/sony", "sony"]),
        ("Bose Audio", ["bose"]),
        ("Yamaha Audio", ["yamaha"]),
        ("Onkyo Receiver", ["onkyo"]),
        ("Denon Receiver", ["denon"]),
        ("JBL Soundbar", ["jbl"]),
    ]),
    ("Fans & Heaters", ["Fans", "Heaters"], [
        ("Lasko Fan", ["lasko"]),
        ("Dyson Fan", ["dyson"]),
        ("Vornado Fan", ["vornado"]),
        ("Honeywell Fan", ["honeywell"]),
        ("Bionaire Fan", ["bionaire"]),
        ("Dreo Fan", ["dreo"]),
        ("Pelonis Heater", ["pelonis"]),
        ("Duraflame Heater", ["duraflame"]),
    ]),
    ("AC Units", ["ACs"], [
        ("LG AC", ["lg"]),
        ("Midea AC", ["midea"]),
        ("Frigidaire AC", ["frigidaire"]),
        ("Hisense AC", ["hisense"]),
        ("GE AC", ["/ge/"]),
        ("Samsung AC", ["samsung"]),
        ("Haier AC", ["haier"]),
    ]),
    ("Projectors", ["Projectors"], [
        ("Epson Projector", ["epson"]),
        ("BenQ Projector", ["benq"]),
        ("Optoma Projector", ["optoma"]),
        ("ViewSonic Proj.", ["viewsonic"]),
        ("Anker Projector", ["anker"]),
        ("XGIMI Projector", ["xgimi"]),
    ]),
    ("Streaming & Cable", ["Streaming_Devices", "Cable_Boxes"], [
        ("Apple TV", ["apple"]),
        ("Roku Box", ["roku"]),
        ("DirecTV Box", ["directv"]),
        ("Dish Receiver", ["dish"]),
        ("TiVo Box", ["tivo"]),
        ("Xfinity Box", ["xfinity", "comcast"]),
    ]),
    ("LED Strips", ["LED_Lighting"], [
        ("24-Key RGB LED", ["24"]),
        ("44-Key RGB LED", ["44"]),
        ("Govee LED", ["govee"]),
        ("Magic Home LED", ["magic"]),
        ("Generic LED", ["led", "rgb", "generic"]),
    ]),
]

MAX_KEYS_PER_PROFILE = 16
MAX_RAW_PAIRS = 96

def curl_get(url: str) -> bytes:
    proc = subprocess.run(
        ["curl.exe", "-fsSL", "--max-time", "25", "-H", "User-Agent: DeckOS-Builder", url],
        capture_output=True,
    )
    if proc.returncode != 0:
        raise RuntimeError(f"curl failed ({proc.returncode}) for {url}: {proc.stderr.decode('utf-8', 'replace')}")
    return proc.stdout

def parse_four_bytes(text: str):
    parts = text.strip().split()
    if len(parts) < 4:
        return None
    out = []
    for p in parts[:4]:
        if not re.fullmatch(r"[0-9A-Fa-f]{2}", p):
            return None
        out.append(int(p, 16))
    return out

def pack_nec(addr, cmd, extended: bool) -> int:
    if extended:
        b = [addr[0], addr[1], cmd[0], cmd[1]]
    else:
        b = [addr[0], (~addr[0]) & 0xFF, cmd[0], (~cmd[0]) & 0xFF]
    return b[0] | (b[1] << 8) | (b[2] << 16) | (b[3] << 24)

def pack_samsung32(addr, cmd) -> int:
    return addr[0] | (addr[0] << 8) | (cmd[0] << 16) | (((~cmd[0]) & 0xFF) << 24)

def pack_sirc(addr, cmd, bits: int) -> int:
    if bits == 12:
        return (cmd[0] & 0x7F) | ((addr[0] & 0x1F) << 7)
    return (cmd[0] & 0x7F) | ((addr[0] & 0xFF) << 7)

def parse_ir_file(text: str):
    """Parse Flipper .ir file into supported DeckOS keys."""
    keys = []
    cur = None

    def flush():
        nonlocal cur
        if not cur:
            return
        name = cur.get("name", "").strip()
        typ = cur.get("type", "").strip().lower()
        if not name:
            cur = None
            return
        if typ == "parsed":
            proto = cur.get("protocol", "").strip()
            addr = parse_four_bytes(cur.get("address", ""))
            cmd = parse_four_bytes(cur.get("command", ""))
            if addr is not None and cmd is not None:
                if proto == "NEC":
                    keys.append((name, "IrFormat::NecExtended", pack_nec(addr, cmd, False), 38, None))
                elif proto == "NECext":
                    keys.append((name, "IrFormat::NecExtended", pack_nec(addr, cmd, True), 38, None))
                elif proto == "Samsung32":
                    keys.append((name, "IrFormat::Samsung", pack_samsung32(addr, cmd), 38, None))
                elif proto == "SIRC":
                    keys.append((name, "IrFormat::Sony12", pack_sirc(addr, cmd, 12), 40, None))
                elif proto == "SIRC15":
                    keys.append((name, "IrFormat::Sony15", pack_sirc(addr, cmd, 15), 40, None))
        elif typ == "raw":
            freq_hz = int(cur.get("frequency", "38000") or 38000)
            khz = max(20, min(60, round(freq_hz / 1000)))
            vals = []
            ok = True
            for tok in cur.get("data", "").split():
                if not tok.isdigit():
                    ok = False
                    break
                v = int(tok)
                if v < 1 or v > 65535:
                    ok = False
                    break
                vals.append(v)
            if ok and 4 <= len(vals) <= MAX_RAW_PAIRS * 2:
                if len(vals) % 2 == 0:
                    vals = vals[:-1]  # end on a mark
                if len(vals) >= 3:
                    keys.append((name, "IrFormat::Raw", 0, khz, vals))
        cur = None

    for raw in text.splitlines():
        line = raw.strip()
        if not line or line.startswith("#") or ":" not in line:
            continue
        k, v = line.split(":", 1)
        k = k.strip().lower()
        v = v.strip()
        if k == "name":
            flush()
            cur = {"name": v}
        elif cur is not None:
            cur[k] = v
    flush()
    return keys

def clean_label(raw: str) -> str:
    s = raw.replace("_", " ").strip().upper()
    s = re.sub(r"\s+", " ", s)
    aliases = {
        "VOL UP": "VOL +", "VOLUME UP": "VOL +", "VOL+": "VOL +", "VOLUME+": "VOL +",
        "VOL DOWN": "VOL -", "VOL DN": "VOL -", "VOLUME DOWN": "VOL -", "VOL-": "VOL -", "VOLUME-": "VOL -",
        "CH UP": "CH +", "CHANNEL UP": "CH +", "CH+": "CH +",
        "CH DOWN": "CH -", "CH DN": "CH -", "CHANNEL DOWN": "CH -", "CH-": "CH -",
        "PWR": "POWER", "ON OFF": "POWER", "ON/OFF": "POWER", "POWER TOGGLE": "POWER",
        "POWER ON": "PWR ON", "POWER OFF": "PWR OFF",
        "TEMP UP": "TEMP +", "TEMP+": "TEMP +", "TEMP DOWN": "TEMP -", "TEMP-": "TEMP -",
        "SPEED UP": "SPEED +", "FAN UP": "SPEED +", "SPEED+": "SPEED +",
        "SPEED DOWN": "SPEED -", "FAN DOWN": "SPEED -", "SPEED-": "SPEED -",
        "BRIGHTNESS UP": "BRIGHT +", "BRIGHT UP": "BRIGHT +", "BRIGHT+": "BRIGHT +",
        "BRIGHTNESS DOWN": "BRIGHT -", "BRIGHT DOWN": "BRIGHT -", "BRIGHT-": "BRIGHT -",
        "OSCILLATE": "SWING", "OSC": "SWING",
        "ENTER": "OK", "SELECT": "OK",
        "EXIT": "BACK", "RETURN": "BACK",
        "SOURCE": "INPUT",
    }
    return aliases.get(s, s)[:14]

PRIORITY_LABELS = [
    "POWER", "PWR ON", "PWR OFF", "MUTE", "VOL +", "VOL -",
    "CH +", "CH -", "SPEED +", "SPEED -", "TEMP +", "TEMP -",
    "BRIGHT +", "BRIGHT -", "UP", "DOWN", "LEFT", "RIGHT",
    "OK", "MENU", "BACK", "HOME", "INPUT", "PLAY", "PAUSE",
    "MODE", "SWING", "TIMER", "RED", "GREEN", "BLUE", "WHITE",
]

SHORTCUT_MAP = {
    "POWER": "p", "PWR ON": "p", "PWR OFF": "x", "MUTE": "m",
    "VOL +": "=", "VOL -": "-", "SPEED +": "=", "SPEED -": "-",
    "TEMP +": "=", "TEMP -": "-", "BRIGHT +": "=", "BRIGHT -": "-",
    "CH +": "]", "CH -": "[",
    "UP": ";", "DOWN": ".", "LEFT": ",", "RIGHT": "/",
    "OK": "\\n", "MENU": "u", "BACK": "b", "HOME": "h",
    "INPUT": "i", "MODE": "o", "SWING": "w", "TIMER": "t",
    "PLAY": " ", "PAUSE": "a", "RED": "r", "GREEN": "g", "BLUE": "e", "WHITE": "c",
}

def select_and_assign_keys(keys):
    # Deduplicate by cleaned label, preferring non-raw protocols first
    by_label = {}
    for name, fmt, word, khz, pulses in keys:
        lbl = clean_label(name)
        if not lbl:
            continue
        if lbl not in by_label or (by_label[lbl][1] == "IrFormat::Raw" and fmt != "IrFormat::Raw"):
            by_label[lbl] = (lbl, fmt, word, khz, pulses)

    ordered = []
    for p in PRIORITY_LABELS:
        if p in by_label:
            ordered.append(by_label.pop(p))
    for lbl in sorted(by_label.keys()):
        if len(ordered) >= MAX_KEYS_PER_PROFILE:
            break
        ordered.append(by_label[lbl])
    ordered = ordered[:MAX_KEYS_PER_PROFILE]

    used_shortcuts = set()
    fallback_pool = list("1234567890qdfjknsvz")
    out = []
    for lbl, fmt, word, khz, pulses in ordered:
        sc = SHORTCUT_MAP.get(lbl, "")
        if sc and sc not in used_shortcuts:
            used_shortcuts.add(sc)
        else:
            sc = ""
            for ch in fallback_pool:
                if ch not in used_shortcuts:
                    sc = ch
                    used_shortcuts.add(ch)
                    break
        out.append((lbl, fmt, word, khz, pulses, sc))
    return out

def main():
    print(f"Fetching file tree from {REPO}...")
    tree_data = json.loads(curl_get(f"https://api.github.com/repos/{REPO}/git/trees/{BRANCH}?recursive=1").decode("utf-8"))
    all_ir_paths = [
        item["path"]
        for item in tree_data.get("tree", [])
        if item.get("type") == "blob" and item["path"].endswith(".ir")
    ]
    print(f"Found {len(all_ir_paths)} .ir files in {REPO}")

    profiles = []
    manifest = []
    used_paths = set()
    raw_arrays = []

    for cat_name, folders, brands in CATEGORIES:
        cat_paths = [
            p for p in all_ir_paths
            if any(p.startswith(f + "/") for f in folders)
        ]
        print(f"\nCategory '{cat_name}': {len(cat_paths)} candidate .ir files")
        for display_name, patterns in brands:
            matches = [
                p for p in cat_paths
                if p not in used_paths and any(pat in p.lower() for pat in patterns)
            ]
            # Prefer shorter filenames (often canonical brand remotes)
            matches.sort(key=lambda p: (len(p), p))
            chosen = None
            for cand in matches[:10]:
                url = RAW_BASE + urllib.parse.quote(cand)
                try:
                    text = curl_get(url).decode("utf-8", errors="replace")
                except Exception:
                    continue
                parsed = parse_ir_file(text)
                if len(parsed) < 2:
                    continue
                # Prefer parsed (NEC/Samsung/Sony) remotes so flash stays small
                has_power = any("POW" in k[0].upper() or "PWR" in k[0].upper() or "ON" == k[0].upper() for k in parsed)
                non_raw = sum(1 for k in parsed if k[1] != "IrFormat::Raw")
                if non_raw >= 2 or (cat_name in ("Fans & Heaters", "AC Units", "LED Strips") and len(parsed) >= 2):
                    if has_power or chosen is None:
                        chosen = (cand, url, parsed)
                        if non_raw >= 3 and has_power:
                            break
            if not chosen:
                print(f"  [MISS] {display_name}")
                continue
            path, url, parsed = chosen
            used_paths.add(path)
            sel = select_and_assign_keys(parsed)
            # Dominant carrier frequency
            khz_counts = {}
            for _, _, _, khz, _, _ in sel:
                khz_counts[khz] = khz_counts.get(khz, 0) + 1
            dom_khz = max(khz_counts, key=khz_counts.get)
            protos = sorted(set(k[1].replace("IrFormat::", "") for k in sel))
            print(f"  [OK]   {display_name:20s} <- {path} ({len(sel)} keys, {','.join(protos)}, {dom_khz} kHz)")
            p_idx = len(profiles)
            key_entries = []
            for k_idx, (lbl, fmt, word, khz, pulses, sc) in enumerate(sel):
                if pulses is not None:
                    arr_name = f"ir_raw_{p_idx}_{k_idx}"
                    raw_arrays.append((arr_name, pulses))
                    key_entries.append((lbl, fmt, 0, arr_name, len(pulses), sc))
                else:
                    key_entries.append((lbl, fmt, word, "nullptr", 0, sc))
            profiles.append((cat_name, display_name, dom_khz, key_entries))
            manifest.append({
                "category": cat_name,
                "name": display_name,
                "source_repo": f"https://github.com/{REPO}",
                "source_path": path,
                "raw_url": url,
                "license": "CC0-1.0",
                "protocols": protos,
                "carrier_khz": dom_khz,
                "key_count": len(sel),
            })

    # Emit DeckOS/remote_profiles.h
    cat_names = [c[0] for c in CATEGORIES]
    lines = [
        "#pragma once",
        "// =====================================================================",
        "//  Built-in IR Remote Library — GENERATED by ralph/tools/build_ir_library.py",
        f"//  Source : https://github.com/{REPO}",
        "//  License: CC0-1.0 Universal (Public Domain Dedication)",
        "//  Every code below was parsed directly from a real Flipper-IRDB .ir file.",
        "//  Do NOT edit codes by hand; re-run build_ir_library.py to regenerate.",
        "//  Full per-file provenance: ralph/tools/ir_library_sources.json",
        "// =====================================================================",
        "#include <stdint.h>",
        "",
        "enum class IrFormat : uint8_t { Raw, NecExtended, Samsung, Sony12, Sony15, Broadlink };",
        "",
        "struct RemoteKey {",
        "  const char* label;",
        "  IrFormat format;",
        "  uint32_t word;",
        "  const uint16_t* pulses = nullptr;   // Raw: us mark/space pairs; Broadlink: 1/32768 s units",
        "  uint16_t count = 0;",
        "  char shortcut_key = 0;              // one key press sends it (remote_shortcuts.h)",
        "};",
        "",
        "struct RemoteProfile {",
        "  const char* label;",
        "  const RemoteKey* keys;",
        "  uint8_t count;",
        "  uint8_t khz;",
        "  const char* category;",
        "};",
        "",
        f"static constexpr const char* irCategories[] = {{ {', '.join(json.dumps(c) for c in cat_names)} }};",
        "static constexpr int irCategoryCount = (int)(sizeof(irCategories) / sizeof(irCategories[0]));",
        "",
    ]

    for arr_name, pulses in raw_arrays:
        lines.append(f"static constexpr uint16_t {arr_name}[] = {{")
        for i in range(0, len(pulses), 16):
            chunk = ", ".join(str(x) for x in pulses[i:i + 16])
            lines.append(f"  {chunk},")
        lines.append("};")

    if raw_arrays:
        lines.append("")

    for idx, (cat_name, display_name, khz, keys) in enumerate(profiles):
        lines.append(f"static constexpr RemoteKey remoteKeys{idx}[] = {{  // {display_name}")
        for lbl, fmt, word, arr, cnt, sc in keys:
            sc_lit = f"'{sc}'" if sc else "0"
            lines.append(f'  {{{json.dumps(lbl)}, {fmt}, 0x{word:08X}u, {arr}, {cnt}, {sc_lit}}},')
        lines.append("};")

    lines.append("")
    lines.append("static constexpr RemoteProfile remotes[] = {")
    for idx, (cat_name, display_name, khz, keys) in enumerate(profiles):
        lines.append(f'  {{{json.dumps(display_name)}, remoteKeys{idx}, {len(keys)}, {khz}, {json.dumps(cat_name)}}},')
    lines.append("};")
    lines.append("static constexpr int builtInRemoteCount = (int)(sizeof(remotes) / sizeof(remotes[0]));")
    lines.append("")

    OUT_HEADER.write_text("\n".join(lines), encoding="utf-8", newline="\n")
    OUT_MANIFEST.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8", newline="\n")
    print(f"\nWrote {OUT_HEADER} ({len(profiles)} profiles, {len(raw_arrays)} raw keys, {OUT_HEADER.stat().st_size} bytes)")
    print(f"Wrote {OUT_MANIFEST}")

if __name__ == "__main__":
    main()
