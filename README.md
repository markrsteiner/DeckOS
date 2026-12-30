# DeckOS for M5Stack Cardputer

![DeckOS: menu, radio, weather, planes, a game and the remote](docs/screens.png)

**DeckOS** is a custom, all-in-one operating system for your **M5Stack Cardputer / Cardputer ADV** (ESP32-S3, 8 MB flash, 512 KB SRAM, keyboard, display, microphone, speaker, IR blaster, and microSD slot).

It ships with **no personal accounts, no saved Wi-Fi networks, and no hardcoded location** — just turn it on, and the tutorial starts by itself.

---

## Quick Start

1. **Turn it on and press OK.** The Cardputer introduces itself and starts its tutorial: about four minutes of water to tip, a song, a drum kit, singing and some math. Hold `esc` (the top-left key) to leave whenever you like: it remembers your place, and it's always on the menu as `WHAT IS THIS?`. While **Tutorial Mode** is on, switching the Cardputer on opens the tutorial.
2. **At the end it asks about Wi-Fi and your location** (a 5-digit US zip code or `latitude, longitude`, for the weather). Both are optional and can be changed anytime under **Settings > GENERAL**. Then it asks if you're done with the tutorial: `YES` turns Tutorial Mode off, so it starts at the menu from then on. The one trick to remember:
   - **Hold the `fn` key** inside any app to pop up that app's key-command overlay.
   - To hide `WHAT IS THIS?` from the main menu later, go to **Settings > GENERAL > TUTORIAL MODE > OFF**. You can always replay it from **Settings > SYSTEM > REPLAY TUTORIAL**.
3. **Navigation everywhere:**
   - Arrow keys are `;` (up), `.` (down), `,` (left), `/` (right).
   - `Enter` selects / opens.
   - `esc` (the top-left key) or `DEL` goes back. Where you type text, only `esc` leaves (notes are saved first), and `ALT`+`esc` types the `` ` `` on that key.
   - `TAB` on the main menu toggles between the 3D carousel and the All Apps grid.
   - `\` inside supported apps opens that app's own settings.
   - `-` / `=` adjust volume everywhere.
   - Hold `G0` (top button) for 2 seconds to put the Cardputer to deep sleep; tap `G0` to wake.

---

## Installing DeckOS

Get the newest `DeckOS-...-merged.bin` from **Releases** (on the right side of this page on GitHub). You also need a USB-C cable, and Chrome or Edge on a computer. Nothing to build.

1. Switch the Cardputer on, plug it in, and open [Espressif's flasher](https://espressif.github.io/esptool-js/).
2. Click **Connect** under *Program* and pick the Cardputer's port.
3. Set the flash address to **`0x0`**, choose **`DeckOS-...-merged.bin`** and click **Program**. **This erases everything inside the Cardputer**, the firmware that's on it now included. It doesn't touch the SD card.
4. When it's done, unplug it and switch it on.

**Can't connect?** Hold **`G0`** (top button) while you plug in the cable.

**A newer version later:** use [Wi-Fi update](#updating-over-wi-fi-ota) with the `-app.bin` file, also under Releases. That keeps your settings.

---

## Included Apps

| App | What it does |
|---|---|
| **WHAT IS THIS?** | The tutorial (hideable via Tutorial Mode) |
| **CLOCK** | Day/night clock, calendar, battery/network status, sunrise/sunset + moon (`SKY`), and `TODAY` summary |
| **WEATHER** | Current conditions with animated scenes, 12-hour & 5-day forecast (Open-Meteo, no API key) |
| **PLANES** | Live ADS-B aircraft radar, airport departures/arrivals, and custom ATC MP3 streams |
| **RADIO** | Internet radio (MP3) with oscilloscope, presets, favorites, and rewind |
| **PODCASTS** | RSS podcast streaming & SD downloads with directory search (`S`) and resume |
| **MUSIC** | Local MP3/WAV player from `/deckos/music/` |
| **SLEEP SOUNDS** | Built-in white/pink/brown noise, rain, ocean, fan, campfire with sleep timer |
| **GAMES** | 8 arcade, board, and casino games (Asteroids, Blackjack, Brick Breaker, Chess, Craps, Hold'em, Pong, Roulette) |
| **SCORES** | Live & recent sports scores with **Favorite Team** picker (`F` on any game, or `Settings > GENERAL`) |
| **HEADLINES** | World news RSS briefing (BBC, Al Jazeera, Le Monde, DW, CNA) |
| **NOTES** | Plain Markdown (`.md`) editor stored in `/deckos/notes/` |
| **RECORDER** | Voice memo recorder (`.wav`) stored in `/deckos/recordings/` |
| **GROCERY** | One-item-at-a-time shopping checklist with on-device editor (`E`) & plain-text SD file |
| **IR REMOTE** | **43 built-in devices** across 7 categories, **+ FIND MY DEVICE** wizard, and SD `.ir` file loading |
| **TIMERS / ALARM / POMODORO / DAYS UNTIL / METRONOME** | Everyday time & focus tools (with Tempo Trainer on `TAB` in Metronome) |
| **PAGER** | Optional iPhone notification mirror over BLE/ANCS (and optional BLE Keyboard mode) |
| **SETTINGS** | Grouped settings: General, Display, Power, Sound, Connectivity, Notifications, IR Remote, Playback, System |

> **Optional phone delivery (ntfy.sh):** Grocery lists and hold-`OPT` voice notes can be sent to your phone through [ntfy.sh](https://ntfy.sh) (no account needed). DeckOS asks before the first time. Go to **Settings > CONNECTIVITY > PHONE (NTFY)** to generate a private random topic and QR code.

---

## MicroSD Card Layout (`/deckos/`)

DeckOS automatically creates these folders on first boot (you can also copy `SD card files/deckos/` to the root of a FAT32 microSD card):

```
/deckos/
  grocery/
    items.txt         Plain-text master grocery list ([Category] + one item per line)
    README.txt        Editing instructions
  remote/
    *.ir              Your saved remotes & any Flipper-IRDB .ir files you drop in
    README.txt        Supported protocols & links
  radio/
    stations.txt      Editable station list (CALLSIGN|FREQ|GENRE|MP3_URL)
  podcasts/
    podcasts.txt      Editable podcast feeds (NAME|RSS_URL)
  music/              Drop .mp3 or .wav files here
  notes/              Plain .md markdown notes
  recordings/         Recorded .wav voice memos
  planes/atc.txt      Optional custom ATC MP3 streams
  wifi.txt            Optional: line 1 = SSID, line 2 = password (auto-imported on boot)
  countdowns.txt      Days Until entries
  calendar.txt        Optional: line 1 = private ICS calendar URL
```

### Editing the Grocery List
- **On the device:** Open **GROCERY**, press **`E`** to add, edit, move categories, or delete items.
- **On a computer:** Pull the SD card and open `/deckos/grocery/items.txt` in any text editor (or use **Settings > CONNECTIVITY > SHARE FILES** over Wi-Fi). See `grocery/README.txt` for the format. Delete `items.txt` to restore the starter list.

### Adding IR Remotes
- Open **IR REMOTE > + FIND MY DEVICE**, pick a category (TVs, Soundbars & Audio, Fans & Heaters, AC Units, Projectors, Streaming & Cable, LED Strips), step through codes firing each with `OK`, and press **`S`** when your device reacts to save it as a named `.ir` remote on your SD card.
- You can also download `.ir` files from [Lucaslhm/Flipper-IRDB](https://github.com/Lucaslhm/Flipper-IRDB) and drop them straight into `/deckos/remote/`.

---

## Flashing Ready-Made OSes From Your Browser

One of the coolest things about the Cardputer is that you can flash *other* people's firmware right from Chrome/Edge over USB-C:

- **M5Burner / M5Stack Web Tools:** Install **M5Launcher** first — then you can swap between DeckOS and dozens of community firmwares straight from your microSD card!
- **ESP Web Tools:** Any browser-based ESP32-S3 flasher works directly over USB-C.
- **Can't connect / stuck?** Hold the **`G0`** button on top while plugging in USB-C (or hold `G0`, tap reset, release `G0`) to enter download mode.

---

## Your Privacy

There is no DeckOS account, no DeckOS server, and nothing that counts or tracks you. DeckOS only goes online once you've joined Wi-Fi, and it talks straight to the services below. Like every website, each one sees your internet address, and most also see that it's DeckOS asking.

### What leaves the Cardputer

| When | Goes to | What it gets | Encrypted? |
|---|---|---|---|
| Wi-Fi connects | `time.windows.com`, `time.nist.gov`, `pool.ntp.org` | A request for the time | No |
| You set a ZIP code, or look one up in WEATHER | `api.zippopotam.us` | The ZIP code | No |
| WEATHER is open | `api.open-meteo.com` | The map position of the place | No |
| PLANES is open | `api.adsb.lol` | The middle of the radar: your location, unless you typed another | Yes |
| PLANES shows a flight's route | `api.adsbdb.com` | The flight number | Yes |
| PLANES is open and you never set a location | `ipwho.is` | Nothing extra: it guesses your town from your internet address | Yes |
| SCORES is open | `plaintextsports.com` | The date | Yes |
| HEADLINES is open | `feeds.bbci.co.uk`, `www.aljazeera.com`, `www.lemonde.fr`, `rss.dw.com`, `www.channelnewsasia.com` | Nothing extra | Yes |
| You search for a podcast | `itunes.apple.com` | Your search words | Yes |
| You play a station or podcast | The station or podcast's website, and the ad and counting services it passes you through | What you're playing | Depends on the link |
| Every 30 minutes, only if you made `calendar.txt` and switched on reminders | The website in your link | Your private link | Yes, if the link starts with `https` |
| You finish a grocery list, or hold `OPT` and let go | `ntfy.sh` | The list, or the voice recording | Yes |

**About `ntfy.sh`:** the first time, DeckOS asks before it sends anything. After that, lists and voice notes go out right away. Anyone who knows your topic name can read them, so treat it like a password. To start over, delete `/deckos/grocery/ntfy-topic.txt`: you get a new name, and DeckOS asks again.

**The microphone** is only on in RECORDER, while you hold `OPT`, and while you sing in the tutorial, which asks first. The tutorial only looks at how loud you are, except for about five seconds that it plays back to you once. Those stay in memory, are wiped right after, and are never saved or sent.

### What stays on the Cardputer

Nothing here is encrypted. Anyone holding the Cardputer or its SD card can read it.

- **Inside:** up to 6 Wi-Fi names and passwords, your location, your settings, and the pairing with your phone.
- **On the SD card:** notes, recordings, grocery lists, countdowns, podcasts and stations; the last iPhone notifications from PAGER, with their text (`pager-history.txt`, up to 24 KB); `wifi.txt` and `calendar.txt`, if you made them; and a log of what DeckOS did (`radio-log.txt` and `radio-log-previous.txt`, replaced at each start). The log has no passwords, Wi-Fi names, places, messages or full links, but it does show which stations and podcasts you played.

### Staying in control

- **Stay offline:** skip Wi-Fi. Notes, games, music, recorder, timers, remote and more work without it.
- **Forget a Wi-Fi network:** `F` on it in **Settings > CONNECTIVITY > WI-FI**. Delete `wifi.txt` too, or it comes back at the next start.
- **Calendar:** switch reminders off in **Settings > NOTIFICATIONS**, or delete `calendar.txt`.
- **A spare copy on the SD card:** after `build.bat`, `py -3 -I ralph/tools/make_card_zip.py` makes `Firmware/DeckOS-reflash.zip`: DeckOS plus an installer that puts it back on the Cardputer. Copy it to the card.
- **Before you give it away:** a full flash (`flash.bat COM3 full`) erases everything inside. The SD card is separate: erase it on a computer, or keep it.

---

## Is DeckOS Talking to the Right Website?

For `https` links, DeckOS checks that the website is really the one it asked for, using the same kind of certificate list a browser has. If that fails, you see **"Couldn't verify the website"** and nothing is sent.
- Expired certificates are only noticed once the clock is set.
- A home server with a self-made certificate won't work for the calendar, podcasts or stations.
- The list is part of the firmware, so a very old DeckOS may one day refuse good websites. Updating fixes that.
- Many radio stations, the weather and the ZIP code lookup use plain `http`: those can be read or changed along the way.

---

## Updating Over Wi-Fi (OTA)

Once connected to Wi-Fi:
1. Open **Settings > SYSTEM > WI-FI UPDATE**.
2. The screen displays an address like **`http://192.168.x.x`** (or **`http://deckos.local`**), username **`deckos`**, and a 4-digit **PIN**.
3. Open that URL in your browser, log in, and upload a compiled **`DeckOS-...-app.bin`** file (not `-merged.bin`).
4. The Cardputer verifies the image and restarts automatically!

**Use WI-FI UPDATE and SHARE FILES only on a network you trust.** Both are open only while their screen is, and need the PIN shown there (5 wrong PINs start a wait). But they use plain `http`, not encrypted: someone on the same network who can listen in could see the PIN and the files you send. SHARE FILES shows everything in `/deckos`, including `wifi.txt` and `calendar.txt` if you made them.

*(Note: Wi-Fi OTA requires the 8 MB dual-OTA partition table, which is included automatically when flashing `DeckOS-...-merged.bin` at `0x0`.)*

---

## Building & Hacking It Yourself

This entire OS is meant to be read, remixed, and rebuilt. Use **git** to branch off it — or wipe it and build something totally new from scratch!

### Windows (one-click script)
1. Run **`build.bat`**. The first run downloads `arduino-cli` 1.6.0, ESP32 core **3.3.7**, and the M5Stack libraries (`M5GFX 0.3.0`, `M5Unified 0.3.0`, `M5Cardputer 1.1.1`).
2. Outputs land in `Firmware/`:
   - `DeckOS-YYYY-MM-DD_HHMM-merged.bin` (full image for `0x0`, includes bootloader + dual-OTA partitions)
   - `DeckOS-YYYY-MM-DD_HHMM-app.bin` (app-only for `0x10000` or Wi-Fi OTA)
3. Flash over USB-C:
   - First time (or to install dual-OTA partitions): `flash.bat COM3 full`
   - Subsequent updates (keeps Wi-Fi & settings): `flash.bat COM3`
   - Live serial log: `monitor.bat COM3`
   - Sharing what you built? Use `build.bat` for that. The Arduino IDE leaves your folder names, usually with your Windows user name, inside the firmware.
   - For testing from a PC: `build.bat test`, then `flash.bat COM3 test`. A `-TEST` build can be controlled over USB (keys, screenshots, log), so don't share it or leave it on a unit you give away.

Saved Wi-Fi passwords aren't encrypted on the chip: someone holding the Cardputer can copy them over USB, whatever firmware it runs. Before giving yours away, see [Staying in control](#staying-in-control).

### Arduino IDE 2
- Board URL: `https://espressif.github.io/arduino-esp32/package_esp32_index.json` (version **3.3.7**)
- Libraries, each installed by itself ("Install without dependencies") in exactly these versions: **M5GFX 0.3.0**, **M5Unified 0.3.0**, **M5Cardputer 1.1.1**. By default the IDE picks newer ones, which DeckOS wasn't tested with.
- Open `DeckOS/DeckOS.ino` with:
  - Board: **M5Cardputer**
  - Flash Size: **8MB (64Mb)**
  - Partition Scheme: **8M with spiffs (3MB APP/1.5MB SPIFFS)** (`default_8MB`)
  - PSRAM: **Disabled**
  - USB CDC On Boot: **Enabled**

### Running PC Unit Tests
Pure-C++ modules (audio engine, dates, grocery logic, location parsing, IR file parser, scoreboard sorting, etc.) can be tested directly on your computer. So can the whole of DeckOS, in a pretend Cardputer. You need Windows, Python 3, Visual Studio 2022 (or its free Build Tools) with **Desktop development with C++**, and one finished `build.bat`:

```sh
py -3 -I ralph/run_tests.py           # everything, compiles the firmware too
py -3 -I ralph/run_tests.py --quick   # skips the compiling, once the line above has run
```

### Personalizing the Tutorial
The tutorial can show a message of your own near the end. It has none unless you add one: create `DeckOS/gift_private.h` (git ignores it) with any of these lines, then run `build.bat`:

```cpp
#define GIFT_TO "their name"
#define GIFT_FROM "your name"
#define GIFT_MESSAGE "What you want to say."
```

Long messages get more pages. The screen only has plain letters, so accents are simplified and emoji are left out. Firmware built this way has `PRIVATE` in its file name because it contains your words: don't share it.

---

## Credits & Licenses

- **Built-in IR Remote Library (`DeckOS/remote_profiles.h`)**: generated reproducibly from verified `.ir` files in **[Lucaslhm/Flipper-IRDB](https://github.com/Lucaslhm/Flipper-IRDB)** — licensed under **CC0 1.0 Universal (Public Domain Dedication)**. See `ralph/tools/ir_library_sources.json` for exact per-file provenance.
- **MP3 Decoder (`DeckOS/src/minimp3/`)**: [minimp3](https://github.com/lieff/minimp3) (CC0 / Public Domain — see `DeckOS/src/minimp3/LICENSE`).
- **Libraries and fonts**: M5Cardputer, M5Unified and M5GFX by M5Stack, the Arduino core for the ESP32, ESP-IDF, and fonts from DejaVu, Orbitron, GNU FreeFont, Adafruit and Bodmer.
- **Airports**: [OurAirports](https://ourairports.com/data/) (public domain).
- **Free public services (no accounts or keys)**: [weather data by Open-Meteo.com](https://open-meteo.com/) (CC BY 4.0, free for non-commercial use), [adsb.lol](https://adsb.lol) (aircraft, ODbL) and adsbdb.com (routes), Zippopotam.us (ZIP code to map position), ipwho.is (your rough location for PLANES, only if you never set one), Apple's podcast directory (podcast search), ntfy.sh (phone delivery), plaintextsports.com (scores), BBC/Al Jazeera/Le Monde/DW/CNA RSS (headlines).
- **Everything, with versions and license texts**: [`THIRD-PARTY-NOTICES.txt`](THIRD-PARTY-NOTICES.txt) and the `LICENSES` folder. Pass both on with any copy of DeckOS, the firmware files too.
- DeckOS isn't made or endorsed by M5Stack or anyone else named here.
- **DeckOS itself** is under the [MIT license](LICENSE): use it, change it and share it, and keep the copyright notice.
- **Built with AI**: Originally built using a combination of Claude Code, Codex, and Google Antigravity.
