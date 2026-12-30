"""Packs the newest normal build with an installer, to keep on the SD card:  py -3 -I ralph/tools/make_card_zip.py
Writes Firmware/DeckOS-reflash.zip. Refuses a -TEST build, a full image with anything saved in it, and firmware that names this user."""
import hashlib, os, pathlib, sys, zipfile
root = pathlib.Path(__file__).resolve().parents[2]; parts = root / "ralph/tools/card_zip"
arduino = pathlib.Path(os.environ["LOCALAPPDATA"]) / "DeckOS-arduino/packages/esp32"
full = max((f for f in (root / "Firmware").glob("DeckOS-*-merged.bin") if "-TEST-" not in f.name), key=lambda f: f.name)
app = full.with_name(full.name.replace("-merged", "-app")); version = full.name[len("DeckOS-"):-len("-merged.bin")]
newer = [f.name for f in (root / "DeckOS").rglob("*") if f.is_file() and f.stat().st_mtime > app.stat().st_mtime]
esptool = max(arduino.glob("tools/esptool_py/*/esptool.exe")); start = next(arduino.glob("hardware/esp32/*/tools/partitions/boot_app0.bin"))
whole, only = full.read_bytes(), app.read_bytes(); trouble = []
if newer: trouble.append(f"these changed after the build, run build.bat first: {', '.join(newer[:5])}")
if whole[0x10000:0x10000 + len(only)] != only: trouble.append("the two builds don't match")
if whole[0x9000:0xE000].strip(b"\xff"): trouble.append("the full image has saved settings in it")
if whole[0xE000:0x10000] != start.read_bytes(): trouble.append("the start note isn't the one in the full image")
user = os.environ.get("USERNAME", "").encode().lower()
if user and (user in whole.lower()): trouble.append("the firmware names this computer's user")
if trouble: sys.exit("NOT MADE: " + "; ".join(trouble))
out = root / "Firmware/DeckOS-reflash.zip"; folder = "DeckOS-reflash/"
with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
    def add(name, data, runs=False):
        info = zipfile.ZipInfo(folder + name, (2026, 12, 22, 12, 0, 0)); info.compress_type = zipfile.ZIP_DEFLATED; info.create_system = 3; info.external_attr = (0o755 if runs else 0o644) << 16; z.writestr(info, data)
    text = lambda f, end: f.read_text(encoding="utf-8").replace("@VERSION@", version).replace("@ESPTOOL@", esptool.parent.name).replace("\n", end).encode()
    add("READ-ME-FIRST.txt", text(parts / "READ-ME-FIRST.txt", "\r\n")); add("REFLASH-WINDOWS.bat", text(parts / "REFLASH-WINDOWS.bat", "\r\n")); add("reflash-mac-linux.sh", text(parts / "reflash-mac-linux.sh", "\n"), True)
    add("DeckOS-full.bin", whole); add("DeckOS-update.bin", only); add("start-first.bin", start.read_bytes())
    add("esptool.exe", esptool.read_bytes(), True); add("esptool-LICENSE.txt", (esptool.parent / "LICENSE").read_bytes())
    add("THIRD-PARTY-NOTICES.txt", (root / "THIRD-PARTY-NOTICES.txt").read_bytes())
    for f in sorted((root / "LICENSES").iterdir()): add("LICENSES/" + f.name, f.read_bytes())
print(f"{out.name}: DeckOS {version}, {out.stat().st_size / 1e6:.1f} MB, sha256 {hashlib.sha256(out.read_bytes()).hexdigest()}")
