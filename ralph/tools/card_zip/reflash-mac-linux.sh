#!/bin/sh
# Puts DeckOS (back) on a Cardputer over USB.   sh reflash-mac-linux.sh
cd "$(dirname "$0")" || exit 1
if command -v esptool >/dev/null 2>&1; then tool="esptool"
elif command -v esptool.py >/dev/null 2>&1; then tool="esptool.py"
elif python3 -c "import esptool" >/dev/null 2>&1; then tool="python3 -m esptool"
else echo "This needs Espressif's esptool. Install it with:  pip3 install esptool"; exit 1; fi
echo "1  Put DeckOS back and KEEP settings, Wi-Fi and everything saved. Try this first."
echo "2  Start over: ERASES everything inside the Cardputer. The SD card isn't touched."
printf "Type 1 or 2, then Enter: "; read -r mode
case "$mode" in
  1) $tool --chip esp32s3 --baud 921600 write_flash 0x10000 DeckOS-update.bin 0xe000 start-first.bin ;;
  2) printf "This erases everything inside the Cardputer. Type ERASE to go on: "; read -r sure
     [ "$sure" = "ERASE" ] || { echo "Nothing was changed."; exit 1; }
     $tool --chip esp32s3 --baud 921600 write_flash 0x0 DeckOS-full.bin ;;
  *) echo "Nothing was changed."; exit 1 ;;
esac || { echo "That didn't work. Unplug it, hold G0 on its top edge, plug it in, let go, and run this again."; exit 1; }
echo "Done. If the screen stays dark, switch the Cardputer off and on."
