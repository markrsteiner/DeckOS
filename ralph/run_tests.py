"""DeckOS checks. Everything here runs on the PC, no Cardputer needed (except with --device).

  py -3 -I ralph/run_tests.py                    all checks (compiles the normal and the test build)
  py -3 -I ralph/run_tests.py --quick            skip the compile, reuse the last build
  py -3 -I ralph/run_tests.py --update-baseline  record current RAM/flash/symbols as the new baseline

  --device needs a test build in Firmware/: run "build.bat test" first.

Exit code 0 only when every check passes. A summary is saved to ralph/last-test-results.txt.
The compile goes to build/ (the same folder build.bat uses) and does NOT write a .bin to Firmware/.
"""
import concurrent.futures, glob, hashlib, json, os, pathlib, re, subprocess, sys

project_root = pathlib.Path(__file__).resolve().parents[1]
ralph_folder = project_root / "ralph"
sketch_folder = project_root / "DeckOS"
build_folder = project_root / "build"
test_build_folder = project_root / "build-test"   # "build.bat test": with the USB test commands
baseline_file = ralph_folder / "baseline.json"
compile_log_file = ralph_folder / "last-compile.log"
results_file = ralph_folder / "last-test-results.txt"
arduino_cli = project_root / "tools" / "arduino-cli.exe"
arduino_config = project_root / "tools" / "arduino-cli.yaml"
board_fqbn = "esp32:esp32:m5stack_cardputer:PartitionScheme=default_8MB,CDCOnBoot=cdc,FlashSize=8M"
arduino_data_folder = pathlib.Path(os.environ.get("LOCALAPPDATA", "")) / "DeckOS-arduino"

RAM_SLACK_BYTES = 2048           # static RAM may grow at most this much over the baseline; new apps allocate on open
BIG_STATIC_SYMBOL_BYTES = 2048   # a NEW global/static buffer this big fails the check
APP_PARTITION_BYTES = 3342336    # default_8MB OTA slot size
FLASH_HEADROOM_FRACTION = 0.95

quick_mode = "--quick" in sys.argv
update_baseline = "--update-baseline" in sys.argv
check_results = []   # (name, passed, detail)


def record(check_name, passed, detail=""):
    check_results.append((check_name, passed, detail))
    print(f"[{'PASS' if passed else 'FAIL'}] {check_name}" + (f": {detail}" if detail else ""), flush=True)


def read_text(path):
    return path.read_text(encoding="utf-8", errors="replace") if path.exists() else ""


def load_baseline():
    baseline = json.loads(baseline_file.read_text()) if baseline_file.exists() else None
    if baseline is not None and "static_ram_bytes" not in baseline:
        return {"partial": True, **baseline}
    return baseline


def find_tool(pattern):
    matches = sorted(glob.glob(str(arduino_data_folder / "packages" / "esp32" / "tools" / "**" / pattern), recursive=True))
    return matches[-1] if matches else None


# ---------------------------------------------------------------- 1. firmware compiles
def compile_firmware():
    if not arduino_cli.exists():
        record("compile", False, "tools/arduino-cli.exe missing: run build.bat nopause once to install the toolchain")
        return None
    shorten = arduino_cli.parent / "shorten-paths.txt"   # written by build.bat: keeps your folder names out of the firmware
    if not shorten.exists():
        record("compile", False, "tools/shorten-paths.txt missing: run build.bat nopause once")
        return None
    def compile_command(folder, cpp_flags):   # the same as in build.bat, or each would compile everything again
        flags = {"cpp": cpp_flags, "c": "", "S": ""}
        properties = [part for language, extra in flags.items() for part in ("--build-property", f'compiler.{language}.extra_flags={extra}"@{shorten}"')]
        return [str(arduino_cli), "--config-file", str(arduino_config), "compile", "-b", board_fqbn, *properties, "--build-path", str(folder), str(sketch_folder)]
    command, test_command = compile_command(build_folder, ""), compile_command(test_build_folder, "-DDECKOS_TEST_BUILD ")
    test_build = subprocess.Popen(test_command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace")
    finished = subprocess.run(command, capture_output=True, text=True, errors="replace")
    test_output = test_build.communicate()[0]
    (ralph_folder / "last-compile-test.log").write_text(test_output, encoding="utf-8")
    record("compile_test_build", test_build.returncode == 0, "" if test_build.returncode == 0 else "see ralph/last-compile-test.log. "
           + " | ".join([line for line in test_output.splitlines() if "error" in line.lower()][:5]))
    compile_output = finished.stdout + finished.stderr
    compile_log_file.write_text(compile_output, encoding="utf-8")
    if finished.returncode != 0:
        first_errors = [line for line in compile_output.splitlines() if "error" in line.lower()][:5]
        record("compile", False, "build failed; see ralph/last-compile.log. " + " | ".join(first_errors))
        return None
    record("compile", True)
    return compile_output


def parse_sizes(compile_output):
    flash_match = re.search(r"Sketch uses (\d+) bytes", compile_output)
    ram_match = re.search(r"Global variables use (\d+) bytes", compile_output)
    if not flash_match or not ram_match:
        return None
    return {"flash_bytes": int(flash_match.group(1)), "static_ram_bytes": int(ram_match.group(1))}


def big_static_symbols():
    nm_tool = find_tool("xtensa-esp32s3-elf-nm.exe")
    elf_file = build_folder / "DeckOS.ino.elf"
    if not nm_tool or not elf_file.exists():
        return None
    listing = subprocess.run([nm_tool, "-S", "--size-sort", "-C", str(elf_file)], capture_output=True, text=True, errors="replace").stdout
    symbols = {}
    for line in listing.splitlines():
        parts = line.split(None, 3)
        # RAM: .bss and .data that really live in internal DRAM (0x3FC88000-0x3FCFFFFF on the ESP32-S3).
        # nm also tags const tables in flash-mapped rodata (0x3C......) as "d"; those cost no RAM.
        if len(parts) == 4 and parts[2] in "bBdD" and 0x3FC88000 <= int(parts[0], 16) < 0x3FD00000:
            size = int(parts[1], 16)
            if size >= BIG_STATIC_SYMBOL_BYTES:
                symbols[parts[3]] = size
    return symbols


def check_public_build_has_no_test_commands():
    """Anyone with a cable can send USB commands, so the normal build may only have the harmless ones."""
    sources = "\n".join(read_text(path) for path in sketch_folder.glob("*.h"))
    commands = dict(re.findall(r'registerSerialCommand\("(\w+)", (\w+)\)', sources))
    nm_tool, normal_elf, test_elf = find_tool("xtensa-esp32s3-elf-nm.exe"), build_folder / "DeckOS.ino.elf", test_build_folder / "DeckOS.ino.elf"
    if not nm_tool or not normal_elf.exists() or not test_elf.exists():
        record("public_build_no_test_commands", False, "need nm and both builds: run without --quick once")
        return
    def handlers_in(elf):
        listing = subprocess.run([nm_tool, "-C", str(elf)], capture_output=True, text=True, errors="replace").stdout
        return {name for name, handler in commands.items() if re.search(r"\b" + handler + r"\(", listing)}
    in_normal, in_test = handlers_in(normal_elf), handlers_in(test_elf)
    record("public_build_no_test_commands", in_normal == {"ping", "mem"} and in_test == set(commands),
           f"normal build answers: {', '.join(sorted(in_normal))}; test build has {len(in_test)} of {len(commands)}")


def check_firmware_names_no_folders():
    """The compiler writes source file names into the firmware. They must not say whose computer it was built on."""
    found = []
    for folder in (build_folder, test_build_folder):
        firmware = folder / "DeckOS.ino.bin"
        content = firmware.read_bytes().lower().replace(b"/", b"\\") if firmware.exists() else b"c:\\users\\"
        places = (str(project_root), str(arduino_data_folder), str(pathlib.Path.home()), "c:\\users\\")
        found += [folder.name for place in places if place.lower().encode("mbcs" if os.name == "nt" else "utf-8", "replace") in content][:1]
    record("firmware_names_no_folders", not found, f"folder names of this computer are in the firmware in {', '.join(found)}" if found else "")


# ---------------------------------------------------------------- 2. memory and size budgets
def check_budgets(sizes, symbols, baseline):
    if sizes is None:
        record("ram_budget", False, "could not read sizes from compile output")
        return
    if baseline is None or baseline.get("partial"):
        record("ram_budget", False, "no size baseline yet: record it with --update-baseline once the code compiles")
        return
    ram_change = sizes["static_ram_bytes"] - baseline["static_ram_bytes"]
    record("ram_budget", ram_change <= RAM_SLACK_BYTES,
           f"static RAM {sizes['static_ram_bytes']} bytes ({ram_change:+d} vs baseline {baseline['static_ram_bytes']}, limit +{RAM_SLACK_BYTES})")
    flash_limit = int(APP_PARTITION_BYTES * FLASH_HEADROOM_FRACTION)
    record("flash_budget", sizes["flash_bytes"] <= flash_limit,
           f"app {sizes['flash_bytes']} bytes ({sizes['flash_bytes'] - baseline['flash_bytes']:+d} vs baseline), limit {flash_limit}")
    if symbols is None:
        record("no_new_big_buffers", False, "xtensa nm or build/DeckOS.ino.elf not found")
        return
    new_big_symbols = {name: size for name, size in symbols.items() if name not in baseline.get("big_static_symbols", {})}
    record("no_new_big_buffers", not new_big_symbols,
           "new RAM symbols >= 2 KB: " + ", ".join(f"{name} ({size} B)" for name, size in new_big_symbols.items()) if new_big_symbols else "")


# ---------------------------------------------------------------- 3. ground rules
PRIVATE_IN_LOGS = re.compile(r"ssid|\bnetwork\.name|\bnameLine|knownWifiNetworks\[|savedWifiName|joiningNetwork|password|\w*topic\b|localIP|dnsIP|gateway|macAddress|"
                             r"latitude|longitude|\blat\b|\blon\b|zip\w*\b|foundCity|placeLabel|homeLabel|\bairport\(|\bcity\b|\burl\b|\w+Url\b|\blink\b|location\b|"
                             r"calendarAlertText|reminder\.|\.sender|\.body|\bpin\b|giftMessage|GIFT_\w+", re.IGNORECASE)


def log_calls(source):
    for start in re.finditer(r"\b(?:logf|queueLogLine|reportSerialResult)\(", source):
        depth, at, in_text = 1, start.end(), False
        while depth and at < len(source):
            c = source[at]
            if in_text:
                if c == "\\": at += 1
                elif c == '"': in_text = False
            elif c == '"': in_text = True
            elif source.startswith("')'", at) or source.startswith("'('", at): at += 2
            elif c == "(": depth += 1
            elif c == ")": depth -= 1
            at += 1
        yield source.count("\n", 0, start.start()) + 1, source[start.start():at]


def check_log_keeps_secrets():
    """The log lands on the SD card and on USB. No call may be handed a link, place, network name, address, PIN or message."""
    found = []
    for path in sorted(sketch_folder.glob("*.*")):
        if path.name in ("ui_test_commands.h", "engine_selftests.h"):   # test builds only
            continue
        for line_number, call in log_calls(read_text(path)):
            values = re.sub(r'"(?:\\.|[^"\\])*"', '""', call)
            values = re.sub(r"(?:WebsiteName|shownUrl)\([\w.\[\]>-]*\)|[\w.\[\]]+\.startsWith\(|[\w.]+\.length\(\) *\?", "", values)
            if PRIVATE_IN_LOGS.search(values):
                found.append(f"{path.name}:{line_number} ({PRIVATE_IN_LOGS.search(values).group(0)})")
    if "drawMessagePanel(title, question," not in read_text(sketch_folder / "core.h") or not re.search(r"drawMessagePanel\(title, question,[^;]*, false\);", read_text(sketch_folder / "core.h")):
        found.append("core.h: askYesNo() must not log its question")
    senders = {path.name: read_text(path) for path in sketch_folder.glob("*.h") if "https://ntfy.sh/" in read_text(path)}
    asks_first = "phoneDeliveryAllowed(" in senders.get("app_voice_note.h", "") and senders.get("app_grocery.h", "").count("phoneDeliveryAllowed(") >= 2
    record("phone_delivery_asks_first", set(senders) == {"app_grocery.h", "app_voice_note.h"} and asks_first, "something can be sent to ntfy.sh without asking the first time" if not asks_first else "")
    record("log_keeps_secrets", not found, "private values in log calls: " + ", ".join(found) if found else "")


def check_readme_names_services():
    """The README's privacy table must name every service the code talks to. Stations and podcasts are the user's own choice."""
    code = ""
    for path in sketch_folder.glob("*.*"):
        if path.name in ("ui_test_commands.h", "engine_selftests.h", "test_tone_mp3.h", "app_radio.h", "app_podcasts.h", "packed_stations.h"):   # the last three: starter lists, and how their links begin
            continue
        for line in read_text(path).splitlines():
            line = re.sub(r"(?<!:)//.*", "", line)
            if not re.search(r'"[^"|]+\|https?://', line):   # NAME|LINK lines: the starter podcast list and examples
                code += line + "\n"
    services = {"itunes.apple.com"} | set(re.findall(r'"https?://([a-z0-9-]+(?:\.[a-z0-9-]+)+)', code)) | set(re.findall(r'"([a-z0-9.-]+\.(?:com|gov|org))"', code))
    services -= {"x.com"}   # only shown as a QR code for the phone, never contacted
    missing = sorted(services - set(re.findall(r"[a-z0-9-]+(?:\.[a-z0-9-]+)+", read_text(project_root / "README.md"))))
    record("readme_names_every_service", len(services) >= 15 and not missing, f"{len(services)} services" + (", missing: " + ", ".join(missing) if missing else ""))


def check_third_party_notices():
    """THIRD-PARTY-NOTICES.txt names the library versions, fonts and license files that are really used, and nothing unlicensed is."""
    notices = read_text(project_root / "THIRD-PARTY-NOTICES.txt")
    missing = [f"{name} {version}" for name, version in re.findall(r"(M5\w+)@([\d.]+)", read_text(project_root / "build.bat")) if not re.search(rf"{name} {re.escape(version)}\s", notices)]
    missing += [f"ESP32 core {version}" for version in re.findall(r"core install esp32:esp32@([\d.]+)", read_text(project_root / "build.bat")) if f"ESP32 {version}" not in notices]
    missing += ["minimp3's commit"] if re.search(r"commit (\w{40})", read_text(sketch_folder / "src" / "minimp3" / "README.txt")).group(1) not in notices else []
    code = "\n".join(read_text(path) for path in [*sketch_folder.glob("*.h"), sketch_folder / "DeckOS.ino"])
    credited = {"DejaVu": "DejaVu Sans", "Orbitron_Light_": "Orbitron", "FreeMono": "FreeMono,", "FreeMonoBold": "FreeMonoBold", "FreeSansBold": "FreeSansBold", "Font4": "Font4", "Font7": "Font7"}
    fonts = {re.sub(r"\d+(pt7b)?$", "", name) if not re.fullmatch(r"Font\d", name) else name for name in re.findall(r"fonts::(\w+)", code)}
    missing += [f"font {name}" for name in sorted(fonts) if name not in credited or credited[name] not in notices]
    files = set(re.findall(r"LICENSES/[\w.-]+\.txt", notices))
    missing += [name for name in sorted(files) if not (project_root / name).is_file()]
    missing += [f"LICENSES/{path.name} isn't mentioned" for path in (project_root / "LICENSES").iterdir() if f"LICENSES/{path.name}" not in files]
    record("third_party_notices", not missing, ", ".join(missing) or f"{len(fonts)} kinds of fonts, the library versions and {len(files)} license files")


def check_ground_rules(baseline):
    check_readme_names_services()
    check_third_party_notices()
    check_log_keeps_secrets()
    decoder = (sketch_folder / "src" / "minimp3" / "minimp3.h").read_bytes().replace(b"\r\n", b"\n")
    written_down = read_text(sketch_folder / "src" / "minimp3" / "README.txt")
    pinned = hashlib.sha256(decoder).hexdigest() in written_down
    record("mp3_decoder_untouched", pinned, "" if pinned else "minimp3.h isn't the version its README.txt names")
    unchecked = [f"{path.name}: {word}" for path in sketch_folder.glob("*.*") if path.name != "secure_web.h"
                 for word in ("setInsecure", "ClientSecure", "VERIFY_NONE", "VERIFY_OPTIONAL") if word in read_text(path)]
    record("https_always_checked", not unchecked, "https goes through SecureWebClient (secure_web.h); found " + ", ".join(unchecked) if unchecked else "")
    limit = re.search(r"SecureWebClient\(\) \{ setHandshakeTimeout\((\d+)\); \}", read_text(sketch_folder / "secure_web.h"))
    record("https_wait_is_short", bool(limit) and int(limit.group(1)) <= 15, "" if limit else "SecureWebClient needs its own handshake limit: the library waits 2 minutes")
    all_sources = "\n".join(read_text(path) for path in sketch_folder.glob("*.*"))
    record("no_nimble_arduino", "NimBLEDevice.h" not in all_sources, "use the IDF's raw NimBLE host API, not NimBLE-Arduino")
    serial_prints = [path.name for path in sketch_folder.glob("*.*") if re.search(r"\bSerial\.print", read_text(path))]
    baseline_serial = set(baseline.get("files_with_serial_print", [])) if baseline else set()
    new_serial = [name for name in serial_prints if name not in baseline_serial]
    record("logging_uses_queueLogLine", not new_serial, ("new Serial.print in " + ", ".join(new_serial)) if new_serial else "")


# ---------------------------------------------------------------- 4. pager / ANCS
def find_vcvars():
    for pattern in [r"C:\Program Files\Microsoft Visual Studio\2022\*\VC\Auxiliary\Build\vcvars64.bat",
                    r"C:\Program Files (x86)\Microsoft Visual Studio\2019\*\VC\Auxiliary\Build\vcvars64.bat"]:
        matches = glob.glob(pattern)
        if matches:
            return matches[0]
    return None


def check_ancs():
    header = sketch_folder / "ancs_discovery.h"
    if not header.exists():
        record("ancs_unit_test", False, "DeckOS/ancs_discovery.h not written yet (interface is in ralph/tests/test_ancs_discovery.cpp)")
    else:
        vcvars = find_vcvars()
        if not vcvars:
            record("ancs_unit_test", False, "MSVC (vcvars64.bat) not found")
        else:
            out_folder = ralph_folder / "tests" / "out"
            out_folder.mkdir(exist_ok=True)
            test_exe = out_folder / "test_ancs_discovery.exe"
            compile_command = (f'call "{vcvars}" >nul && cl /nologo /EHsc /std:c++17 /W4 /I "{sketch_folder}" '
                               f'"{ralph_folder / "tests" / "test_ancs_discovery.cpp"}" /Fo"{out_folder}\\\\" /Fe"{test_exe}"')
            built = subprocess.run(compile_command, shell=True, capture_output=True, text=True, errors="replace")
            if built.returncode != 0:
                record("ancs_unit_test", False, "host compile failed: " + " | ".join(built.stdout.splitlines()[-4:]))
            else:
                ran = subprocess.run([str(test_exe)], capture_output=True, text=True, errors="replace")
                record("ancs_unit_test", ran.returncode == 0, ran.stdout.strip().replace("\n", " | "))
    pager_source = read_text(sketch_folder / "app_pager.h")
    whole_service_search = re.search(r"ble_gattc_disc_all_dscs\([^;]*ancsServiceStart\s*,\s*ancsServiceEnd", pager_source)
    wired_in = '#include "ancs_discovery.h"' in pager_source and "descriptorRangeFor(" in pager_source and not whole_service_search
    record("ancs_wired_into_pager", wired_in,
           "app_pager.h must include ancs_discovery.h, call descriptorRangeFor(), and stop searching descriptors over the whole service")


# ---------------------------------------------------------------- 5. microphone
def check_microphone():
    audio_source = read_text(sketch_folder / "audio_output.h")
    recorder_source = read_text(sketch_folder / "app_recorder.h")
    count_match = re.search(r"MIC_SETUP_COUNT\s*=\s*(\d+)", audio_source)
    names_match = re.search(r"micSetupNames\[MIC_SETUP_COUNT\]\s*=\s*\{([^}]*)\}", audio_source)
    setup_count = int(count_match.group(1)) if count_match else 0
    name_count = len(re.findall(r'"[^"]*"', names_match.group(1))) if names_match else -1
    record("mic_new_setups_added", setup_count >= 5 and name_count == setup_count,
           f"MIC_SETUP_COUNT={setup_count}, names={name_count} (need >= 5 and equal, so the new ideas can be tried on MIC TEST)")
    record("mic_loopback_test", "LOOPBACK" in recorder_source,
           "recorder needs a LOOPBACK test: play a tone through the speaker, record it, log the peak for every setup")


# ---------------------------------------------------------------- 6. system-wide logging
def check_logging():
    all_sources = {path.name: read_text(path) for path in sketch_folder.glob("*.*")}
    combined = "\n".join(all_sources.values())
    record("log_levels", bool(re.search(r"\blogf\s*\(", combined)) and all(level in combined for level in ["ERROR", "WARN", "INFO", "DEBUG"]),
           "need logf(level, fmt, ...) with ERROR/WARN/INFO/DEBUG levels")
    record("log_reports_drops", bool(re.search(r"dropped\s*%", combined, re.IGNORECASE)),
           "a full queue must be counted and reported as 'dropped N lines'")
    record("log_flushed_centrally", "flushLogToSd" in all_sources.get("DeckOS.ino", "") + all_sources.get("core.h", ""),
           "flushLogToSd() must be called from the main loop or core.h, not only from some apps")
    record("log_captures_idf", "esp_log_set_vprintf" in combined, "ESP-IDF log output must reach the SD log")
    record("log_boot_reason", "esp_reset_reason" in combined, "boot must log the reset reason")


# ---------------------------------------------------------------- 7. unit tests for every pure-logic header
def compile_and_run_host_test(test_file):
    """Build one ralph/tests/test_*.cpp with MSVC against DeckOS/ and run it. Returns (passed, detail)."""
    required_headers = re.findall(r"//\s*REQUIRES:\s*(.+)", read_text(test_file))
    missing = [header for line in required_headers for header in line.split() if not (sketch_folder / header).exists()]
    if missing:
        return False, "not written yet: DeckOS/" + ", DeckOS/".join(missing) + f" (interface at the top of ralph/tests/{test_file.name})"
    vcvars = find_vcvars()
    if not vcvars:
        return False, "MSVC (vcvars64.bat) not found"
    out_folder = ralph_folder / "tests" / "out"
    out_folder.mkdir(exist_ok=True)
    test_exe = out_folder / (test_file.stem + ".exe")
    vcvars = vcvars.replace("vcvars64", "vcvarsamd64_x86")   # a 32-bit program, like the Cardputer: sizes wrap where they do there
    checker = glob.glob(str(pathlib.Path(vcvars).parents[2] / "Tools" / "MSVC" / "*" / "bin" / "Hostx64" / "x86" / "clang_rt.asan_dynamic-i386.dll"))
    memory_checker = "/fsanitize=address /Zi /O1" if checker else ""   # stops a test that reads or writes where it shouldn't
    compile_command = (f'call "{vcvars}" >nul && cl /nologo /EHsc /std:c++17 /W4 {memory_checker} /Fd"{out_folder / test_file.stem}.pdb" /I "{sketch_folder}" /I "{ralph_folder / "tests"}" '
                       f'"{test_file}" /Fo"{out_folder}\\\\" /Fe"{test_exe}"')
    built = subprocess.run(compile_command, shell=True, capture_output=True, text=True, errors="replace")
    if built.returncode != 0:
        errors = [line for line in built.stdout.splitlines() if "error" in line.lower()][:3]
        return False, "host compile failed: " + " | ".join(errors or built.stdout.splitlines()[-3:])
    paths = os.pathsep.join([*(str(pathlib.Path(item).parent) for item in checker[-1:]), os.environ.get("PATH", "")])
    ran = subprocess.run([str(test_exe)], capture_output=True, text=True, errors="replace", timeout=180, env={**os.environ, "PATH": paths})
    memory_problem = [re.sub(r"[A-Z]:\\.*\\", "", line.strip()) for line in ran.stderr.splitlines() if "ERROR: Addr" in line or "DeckOS\\DeckOS" in line][:4]
    return ran.returncode == 0, " | ".join([*memory_problem, ran.stdout.strip().replace("\n", " | ")[-300:]])


def write_pc_sketch(target):
    """DeckOS.ino as one PC file: like the Arduino tools, announce every function before the first one."""
    lines = read_text(sketch_folder / "DeckOS.ino").splitlines()
    functions = [(number, re.match(r"(?!static|template|constexpr|struct|enum)(\w[\w \*&]*\([^=]*?\)) \{", line)) for number, line in enumerate(lines)]
    functions = [(number, match.group(1)) for number, match in functions if match]
    structs = set(re.findall(r"^struct (\w+)", "\n".join(lines), re.MULTILINE))
    announced = [f"{text};" for _, text in functions if not any(name in text for name in structs)]
    first = functions[0][0]
    path = (sketch_folder / "DeckOS.ino").as_posix()
    target.write_text("\n".join([f'#line 1 "{path}"', *lines[:first], *announced, f'#line {first + 1} "{path}"', *lines[first:]]) + "\n", encoding="utf-8")


def build_pc_screen(program, whole_program=False):
    """Compiles ralph/tools/pc_screen/<program>.cpp: DeckOS's real drawing code on a pretend Cardputer. Returns (exe, problem)."""
    vcvars = find_vcvars()
    if not vcvars:
        return None, "MSVC (vcvars64.bat) not found"
    tools, library = ralph_folder / "tools" / "pc_screen", project_root / "sketchbook" / "libraries" / "M5GFX" / "src"
    out_folder = ralph_folder / "tests" / "out" / ("pc_whole" if whole_program else "pc_screen")
    if whole_program:   # a 32-bit program: sizes and lengths wrap around where they do on the Cardputer
        vcvars = vcvars.replace("vcvars64", "vcvarsamd64_x86")
    out_folder.mkdir(parents=True, exist_ok=True)
    flags = (f'/nologo /EHsc /std:{"c++20" if whole_program else "c++17"} /permissive /Zc:strictStrings- /Zc:__cplusplus /utf-8 /w /bigobj /D LGFX_SDL /FI pc_compiler.h /I "{tools / "include"}" /I "{tools / "include" / "system"}" /I "{out_folder}" /I "{tools}" /I "{library}" /I "{sketch_folder}"')
    fonts = library / "lgfx" / "Fonts"
    sources = [tools / "display_library.cpp", tools / "pc_tasks.cpp", *sorted((library / "lgfx" / "utility").glob("*.c")), fonts / "IPA" / "lgfx_font_japan.c", *sorted((fonts / "efont").glob("*.c"))]
    objects = [out_folder / (source.stem + ".obj") for source in sources]
    newest = max(path.stat().st_mtime for path in [*sources, *tools.glob("include/**/*.h"), library / "lgfx" / "v1" / "LGFXBase.cpp"])
    steps = []
    if not all(item.exists() and item.stat().st_mtime > newest for item in objects):   # the library rarely changes: built once
        steps.append(f'cl /c /O2 /MP {flags} ' + " ".join(f'"{source}"' for source in sources) + f' /Fo"{out_folder}\\\\"')
    exe = out_folder / (program + ".exe")
    if whole_program:
        write_pc_sketch(out_folder / "sketch.h")
        objects.append(sketch_folder / "src" / "minimp3" / "minimp3.cpp")
    steps.append(f'cl /O1 {flags} "{tools / (program + ".cpp")}" ' + " ".join(f'"{item}"' for item in objects) + f' /Fo"{out_folder}\\\\" /Fe"{exe}"')
    for step in steps:
        built = subprocess.run(f'call "{vcvars}" >nul && {step}', shell=True, capture_output=True, text=True, errors="replace")
        if built.returncode != 0:
            return None, "compile failed: " + " | ".join([line for line in built.stdout.splitlines() if "error" in line.lower()][:3])
    return exe, ""


def every_controls_text():
    """Every pair of key lists a screen can offer: for "a ? x : y" both x and y."""
    found = set()
    for path in sorted(sketch_folder.glob("*.*")):
        source = read_text(path)
        for match in re.finditer(r"\bdrawHintBar(?:Pages)?\(", source):
            depth, inside, arguments, position = 1, False, [""], match.end()
            while depth and position < len(source):
                character = source[position]
                if inside:
                    inside = not (character == '"' and source[position - 1] != "\\")
                elif character == '"':
                    inside = True
                elif character in "()":
                    depth += 1 if character == "(" else -1
                elif character == "," and depth == 1:
                    arguments.append("")
                    position += 1
                    continue
                if depth:
                    arguments[-1] += character
                position += 1
            texts = [[text.replace("\\\\", "\\") for text in re.findall(r'"((?:\\.|[^"\\])*)"', argument) if len(text) > 2] or [""] for argument in arguments[:2]]
            found.update((first, second) for first in texts[0] for second in (texts[1] if len(texts) > 1 else [""]))
    return sorted(pair for pair in found if any(pair))


def check_whole_deckos():
    """Runs all of DeckOS on the pretend Cardputer: first start, then every app on the menu opens and ESC gets home again."""
    exe, problem = build_pc_screen("whole_deckos", whole_program=True)
    if problem:
        record("whole_deckos", False, problem)
        return
    source = read_text(sketch_folder / "DeckOS.ino")
    names = re.findall(r'"([^"]+)"', re.search(r"appNames\[APP_COUNT\]\s*=\s*\{(.*?)\};", source, re.DOTALL).group(1))
    keys = re.search(r'appShortcuts\[\] = "(\w+)"', source).group(1).lower()
    leave = ["hold:back", "w1300", "let-go", "w800", "ok", "w1500"]   # the tutorial asks before it lets go
    runs = {"first start": ["fresh", "w4000", "in:WHAT IS THIS?", "ok", "w1500", "hold:back", "w1300", "let-go", "w800", *leave, "back", "w900", "back", "w1500", "in:MENU"]}
    # switched on with Tutorial Mode on: straight into it. Not after any other kind of start (every run below), nor with it off
    runs["switched on"] = ["cold", "w4000", "in:WHAT IS THIS?", "ok", "w1500", "hold:back", "w1300", "let-go", "w800", *leave, "in:MENU", "never-says:Wi-Fi?"]
    runs["switched on halfway through"] = ["cold", "tutorial-at:52", "w4000", "in:WHAT IS THIS?", "says:Pick it back up?", "ok", "w1500", *leave, "in:MENU"]
    runs["switched on, Tutorial Mode off"] = ["cold", "tutorial-off", "w4000", "in:MENU"]
    # finished from the menu: asks for Wi-Fi and a place, then whether that was enough
    to_specs = ["tutorial-at:92", "w3000", "in:MENU", keys[names.index("WHAT IS THIS?")], "w2000", "says:Pick it back up?", "ok", "w800", "ok", "w300", "says:My specs.", "ok", "w900", "says:My brain"]
    skipped = [*to_specs, "back", "w900"]
    to_specs += [*["ok", "w400"] * 7, "w600"]
    runs["the end, done with it"] = [*to_specs, "says:Change the Wi-Fi?", "back", "w900", "says:Where are you?", "back", "w900", "says:Done with the tutorial?", "ok", "w1500", "in:MENU", "never-says:WHAT IS THIS?"]
    runs["the end, specs skipped"] = [*skipped, "says:Change the Wi-Fi?", "back", "w900", "back", "w900", "back", "w1500", "in:MENU"]
    runs["the end, not done with it"] = [*to_specs, "says:Change the Wi-Fi?", "back", "w900", "says:Where are you?", "back", "w900", "says:Done with the tutorial?", "back", "w1500", "in:MENU", "says:WHAT IS THIS?"]
    runs["the end, yes to Wi-Fi"] = [*to_specs, "says:Change the Wi-Fi?", "ok", "w4000", "never-says:Change the Wi-Fi?", "back", "w1500", "says:Where are you?", "back", "w900", "back", "w1500", "in:MENU"]
    for name, key in zip(names, keys):
        goodbye = ["ok", "w1500", "hold:back", "w1300", "let-go", "w800", *leave] if name == "WHAT IS THIS?" else ["back", "w1500"]
        for wifi in ("wifi:on", "wifi:off"):
            runs[f"{name} {wifi}"] = [wifi, "w3000", "in:MENU", key, "w4500", f"in:{name}", *goodbye, "in:MENU"]
        runs[f"{name} no card"] = ["no-card", "w3000", "in:MENU", key, "w4500", f"in:{name}", *goodbye, "in:MENU"]
    # using them: ESC leaves every place where you type, ringing stops with OK, and a whole shopping list can be answered and sent
    key_of = dict(zip(names, keys))
    def use(app, *steps):
        return ["w3000", key_of[app], "w4500", f"in:{app}", *steps, "back", "w1500", "in:MENU"]
    everything = ["ok", "w100"] * 32
    runs.update({
        "ESC leaves the new date box": use("DAYS UNTIL", "n", "w500", "text:Trip", "back", "w900", "in:DAYS UNTIL"),
        "ESC leaves a note": use("NOTES", "n", "w500", "text:Test", "ok", "w900", "text:hello", "back", "w900", "in:NOTES"),
        "a timer rings and OK stops it": use("TIMERS", "tab", "w500", "1", "ok", "w2500", "ringing", "ok", "w900", "quiet", "in:TIMERS"),
        "a calendar reminder rings and OK stops it": use("CLOCK", "w62000", "ringing", "ok", "w900", "quiet", "in:CLOCK"),
        "weather, then Today shows it": ["w3000", key_of["WEATHER"], "w5500", "asked:open-meteo", "back", "w900", "in:MENU", *use("CLOCK", "right", "right", "right", "right", "w900")[1:]],
        "PLANES reopens with the airport you picked": use("PLANES", "w5000", "p", "w900", "down", "w300", "ok", "w1200", "text:nmi", "w900", "ok", "w1200", "says:Navi Mumbai", "back", "w900", "back", "w1500", "in:MENU", "j", "w900", "in:PLANES", "w5000", "p", "w900", "says:Navi Mumbai", "back", "w900"),
        "planes, one opened, the airport, then offline": use("PLANES", "w4000", "asked:adsb.lol", "ok", "w900", "back", "w900", "in:PLANES", "right", "w900", "a", "w900", "n", "w2500", "wifi:off", "r", "w3000"),
        "scores, one opened, yesterday, then offline": use("SCORES", "w2500", "asked:plaintextsports", "ok", "w900", "back", "w900", "in:SCORES", "left", "w3000", "wifi:off", "r", "w3000"),
        "headlines, one read, then offline": use("HEADLINES", "w4500", "asked:lemonde", "ok", "w900", "down", "back", "w900", "in:HEADLINES", "wifi:off", "r", "w3000"),
        "radio plays, survives slow internet, stops": use("RADIO", "down", "down", "ok", "w3000", "sounding", "stall:8000", "w11000", "sounding", "f", "w900", "ok", "w1500", "silent", "back", "w900", "in:RADIO"),
        "down moves one station, no letter jump": use("RADIO", "down", "down", "ok", "w900", "asked:wvpublic", "back", "w900"),
        "FN shows its card in the tutorial, with hardly any memory left": ["w3000", key_of["WHAT IS THIS?"], "w2000", "ok", "w1500", "hold:back", "w1300", "let-go", "w3000", "memory:12000", "hold:fn", "w900", "says:CONTROLS", "let-go", "w500", "never-says:CONTROLS", *leave, "in:MENU"],
        "FN shows its card while a station plays, with hardly any memory left": use("RADIO", "down", "down", "ok", "w3000", "sounding", "memory:9000", "hold:fn", "w900", "says:CONTROLS", "let-go", "w500", "never-says:CONTROLS", "back", "w900"),
        "a secure station plays, and its certificate is let go": use("RADIO", *["down"] * 5, "ok", "w4000", "asked:amperwave", "sounding", "back", "w900", "in:RADIO"),
        "a podcast plays, winds and stops": use("PODCASTS", "ok", "w4000", "down", "ok", "w4000", "sounding", "right", "w1500", "sounding", "back", "w1500", "silent", "back", "w900", "in:PODCASTS"),
        "music plays, pauses, next song": use("MUSIC", "ok", "w3000", "sounding", "space", "w1500", "silent", "space", "w1500", "right", "w3000", "sounding", "back", "w1500", "silent"),
        "sleep sounds play and stop": use("SLEEP SOUNDS", "ok", "w3000", "down", "w1500", "t", "w900", "ok", "w900"),
        "record, play it back, delete it": use("RECORDER", "r", "w4000", "ok", "w2500", "ok", "w1200", "sounding", "w4000", "silent", "back", "w900", "d", "w900", "y", "w900", "in:RECORDER"),
        "a voice note, kept here": ["w3000", "hold:opt", "w3500", "let-go", "w2000", "n", "w1500", "never-asked:ntfy.sh", "ok", "w900", "in:MENU"],
        "a voice note, sent, with a readable QR code": ["w3000", "hold:opt", "w3500", "let-go", "w2000", "y", "w3500", "asked:ntfy.sh", "white-paper", "back", "w1500", "in:MENU"],
        "a TV remote sends": use("IR REMOTE", "down", "ok", "w900", "ok", "w900", "ok", "w900", "p", "w900", "1", "w900", "l", "w900", "back", "w600", "back", "w600", "back", "w600", "back", "w600", "in:IR REMOTE"),
        "Pager restarts into its own mode": ["w3000", key_of["PAGER"], "w4500", "ok", "w1500", "restarts"],
        "Keyboard restarts into its own mode": ["w3000", key_of["PAGER"], "w4500", "k", "w1500", "restarts"],
        "Pager: a message, a call, the list, out": ["boot:pager", "w5000", "phone:com.example.chat|Someone|Hello there", "w1500", "phone:call:com.example.phone|Someone|Incoming Call", "w1500", "tab", "w900", "down", "ok", "w900", "tab", "w900", "back", "w1500", "restarts"],
        "Keyboard: connect, out": ["boot:keyboard", "w5000", "ok", "w1500", "a", "w900", "hold:opt", "w900", "restarts"],
        "every settings page opens, sliders and switches move": use("SETTINGS", *[step for page in range(9) for step in ("ok", "w500", "down", "right", "left", "w300", "back", "w500", "in:SETTINGS", "down")]),
        "file sharing starts and stops": use("SETTINGS", "down", "down", "down", "down", "ok", "w500", "down", "ok", "w3000", "back", "w900", "back", "w900", "in:SETTINGS"),
        "Wi-Fi update starts and stops, then offline": use("SETTINGS", "up", "ok", "w500", "ok", "w3000", "back", "w900", "wifi:off", "ok", "w14000", "ok", "w900", "back", "w900", "in:SETTINGS"),
        "Wi-Fi update with room for one DeckOS: refused": ["one-slot", *use("SETTINGS", "up", "ok", "w500", "ok", "w900", "says:UPDATES BY USB ONLY", "never-says:PIN", "back", "w900", "back", "w900", "in:SETTINGS")],
        "files from the very first DeckOS move along": ["old-folder", *use("DAYS UNTIL", "says:Pi day", "on-card:countdowns.txt|Pi day")],
        "Wi-Fi list, password box, out": use("SETTINGS", "down", "down", "down", "down", "ok", "w500", "ok", "w3000", "ok", "w900", "back", "w900", "back", "w900", "back", "w900", "in:SETTINGS"),
        "Asteroids: play, pause, leave, play again": use("GAMES", "ok", "w1500", "hold:space", "w900", "let-go", "h", "w500", "p", "w500", "p", "w30000", "back", "w900", "in:GAMES", "ok", "w1500", "back", "w900"),
        "Brick Breaker: play, lose a ball, leave": use("GAMES", "down", "ok", "w900", "ok", "w20000", "ok", "w900", "p", "w500", "p", "back", "w900", "in:GAMES"),
        "Pong: play, pause, again, leave": use("GAMES", "down", "down", "ok", "w3000", "hold:up", "w900", "let-go", "space", "w500", "space", "w9000", "r", "w900", "back", "w900", "in:GAMES"),
        "Blackjack: three hands, leave": use("GAMES", "down", "down", "down", "down", "ok", "w900", "right", "ok", "w900", "n", "s", "w6000", "ok", "w900", "n", "d", "s", "w6000", "ok", "w900", "n", "h", "w500", "h", "w500", "h", "w500", "s", "w6000", "back", "w900", "in:GAMES"),
        "Roulette: bet, clear, bet, spin twice, leave": use("GAMES", "up", "up", "up", "ok", "w900", "ok", "c", "ok", "down", "ok", "space", "w5000", "ok", "space", "w5000", "back", "w900", "in:GAMES"),
        "Craps: bet and roll, leave": use("GAMES", "up", "up", "ok", "w900", "ok", "space", "w900", "space", "w900", "down", "ok", "space", "w900", "up", "up", "ok", "space", "w900", "back", "w900", "in:GAMES"),
        "poker, two hands": use("GAMES", "up", "w300", "ok", "w4500", *(["c", "w1900"] * 6), "r", "w1900", "ok", "w1900", "r", "w1900", *(["c", "w1900"] * 3), "f", "w1900", "in:GAMES", "back", "w800"),
        "chess, moves, undo, a new game": use("GAMES", *(["down", "w200"] * 3), "ok", "w5000", "ok", "w300", "up", "w200", "up", "w200", "ok", "w4000", "u", "w600", "ok", "w300", "up", "w200", "ok", "w4000", "n", "w500", "y", "w800", "back", "w800"),
        "chess at the hardest level": use("GAMES", *(["down", "w200"] * 3), "d", "w300", "d", "w300", "ok", "w5000", "ok", "w300", "up", "w200", "ok", "w9000", "left", "w200", "down", "w200", "ok", "w300", "up", "w200", "ok", "w9000", "back", "w500", "n", "w500", "back", "w500", "y", "w800"),
        "a shopping list, kept here": use("GROCERY", "ok", "w600", *everything, "w1500", "ok", "w1500", "n", "w1500", "ok", "w900"),
        "a shopping list, sent": use("GROCERY", "ok", "w600", *everything, "w1500", "ok", "w1500", "y", "w3000", "asked:ntfy.sh", "ok", "w900"),
    })
    # trouble, and getting over it: no Wi-Fi, no answer, an error, a hotel's sign-in page, half an answer, nothing in it, very long text
    good_text = {"WEATHER": "Overcast", "SCORES": "ARS", "HEADLINES": "Village bakery", "PLANES": "XYZ100"}
    for app, good in good_text.items():
        for bad, well in (("wifi:off", "wifi:on"), *((f"web:{mood}", "web:ok") for mood in ("gone", "error", "hotel", "empty"))):
            runs[f"{app}: {bad}, then R"] = [bad, "w3000", key_of[app], "w22000", f"in:{app}", f"never-says:{good}", well, "w1500", "r", "w9000", f"says:{good}", "back", "w1500", "in:MENU"]
            if not (app == "PLANES" and bad == "web:empty"):   # there, an empty answer is good news: no planes
                runs[f"{app}: loaded, then {bad}"] = use(app, "w5000", f"says:{good}", bad, "r", "w16000", f"says:{good}")
        runs[f"{app}: back online by itself"] = ["wifi:off", "w3000", key_of[app], "w12000", "wifi:on", "w40000", f"says:{good}", "back", "w1500", "in:MENU"]
        for mood in ("cut", "long"):
            looking = ["right", "w900", "right", "w900"] if app == "WEATHER" else ["ok", "w900", "down", "w900", "back", "w900", f"in:{app}"]
            runs[f"{app}: {mood} answers"] = use(app, f"web:{mood}", "r", "w9000", *looking)
    runs["PLANES: a sign-in page isn't an empty sky"] = ["web:hotel", *use("PLANES", "w5000", "never-says:No planes up")]
    for app, good in {"MUSIC": "Pretend Band", "NOTES": "No notes yet", "DAYS UNTIL": "Pi day", "RECORDER": "No recordings", "GROCERY": "GROCERIES"}.items():
        runs[f"{app}: card put in, R"] = ["no-card", "w3000", key_of[app], "w6000", "says:NO SD CARD", "card:in", "r", "w3000", f"says:{good}", "back", "w1500", "in:MENU"]
        runs[f"{app}: card pulled while open"] = ["w3000", key_of[app], "w6000", f"says:{good}", "card:out", "down", "ok", "w3000", "down", "w1500", "back", "w1500", "back", "w1500", "back", "w900", "in:MENU"]
    for app, says in {"MUSIC": "NO MUSIC HERE", "NOTES": "No notes yet", "DAYS UNTIL": "NO DATES YET", "RECORDER": "No recordings", "GROCERY": "32 items"}.items():
        runs[f"{app}: a brand-new card"] = ["new-card", *use(app, "w1500", f"says:{says}")]
    runs.update({
        "music playing, card pulled": use("MUSIC", "ok", "w3000", "sounding", "card:out", "w30000", "back", "w1500"),
        "recording, card pulled": use("RECORDER", "r", "w3000", "card:out", "w6000", "ok", "w3000", "back", "w1500", "back", "w900"),
        "a note isn't lost when the card is pulled": use("NOTES", "n", "w500", "text:Test", "ok", "w900", "text:hello", "card:out", "w900", "back", "w1500", "says:Save failed", "n", "w900", "says:hello", "card:in", "w900", "back", "w2500", "never-says:Save failed", "says:Test"),
        "a feed that fails, then works": ["web:error", *use("PODCASTS", "ok", "w5000", "says:FEED PROBLEM", "web:ok", "ok", "w900", "ok", "w6000", "says:nobody brought", "back", "w900")],
        "podcasts with very long names": ["start-web:long", *use("PODCASTS", "ok", "w5000", "down", "w4000", "ok", "w4000", "sounding", "back", "w1500", "back", "w900")],
        "radio: a web page isn't a station": ["web:hotel", *use("RADIO", "down", "down", "ok", "w9000", "says:Wi-Fi sign-in", "silent", "back", "w900")],
        "radio comes back after the internet does": ["new-card", *use("RADIO", "down", "down", "ok", "w3000", "sounding", "web:gone", "stall:12000", "w25000", "says:RETRYING", "web:ok", "w35000", "sounding", "x", "w900", "says:LIVE", "back", "w900")],
        "radio waits for Wi-Fi": ["new-card", *use("RADIO", "down", "down", "ok", "w3000", "sounding", "wifi:off", "stall:20000", "w40000", "x", "w900", "says:waiting for it", "wifi:on", "w35000", "sounding", "x", "w900", "back", "w900")],
        "radio: OK stops the retrying": ["new-card", *use("RADIO", "down", "down", "ok", "w3000", "web:gone", "stall:12000", "w25000", "says:RETRYING", "ok", "w900", "says:STOPPED", "web:ok", "w40000", "silent", "back", "w900")],
        "radio gives up after ten minutes": ["new-card", *use("RADIO", "down", "down", "ok", "w3000", "web:gone", "stall:12000", "w640000", "x", "w900", "never-says:RETRYING", "web:ok", "w40000", "silent", "ok", "w3000", "sounding", "back", "w900")],
        "a podcast that loses its connection keeps its place, and carries on": use("PODCASTS", "ok", "w4000", "down", "ok", "w4000", "w40000", "sounding", "web:gone", "stall:30000", "w50000", "fn", "w500", "says:CUT OFF", "says:Enter carries on", "web:ok", "ok", "w6000", "sounding", "back", "w2500", "never-says:PLAYED", "back", "w900"),
        "a podcast that loses its connection isn't finished": use("PODCASTS", "ok", "w4000", "down", "ok", "w4000", "w40000", "web:gone", "stall:30000", "w50000", "fn", "w500", "back", "w2500", "never-says:PLAYED", "says:-19:", "back", "w900"),
        "a still screen isn't sent over and over, a changed one is": use("SETTINGS", "w1500", "count-sent", "w5000", "sent-at-most:6", "sent-at-least:4", "w300", "count-sent", "w100", "sent-at-most:0", "theme:1", "w60", "sent-at-least:1", "w300", "count-sent", "w100", "sent-at-most:0", "down", "w60", "sent-at-least:1", "back", "w900"),
        "an alert stopped right away leaves the screen": ["w3000", "s", "w56400", "ringing", "w20", "ok", "w150", "quiet", "never-says:plumber", "says:GENERAL", "back", "w900", "in:MENU"],
        "the menu city keeps moving": ["w4000", "count-sent", "w2000", "sent-at-least:100", "in:MENU"],
        "a downloaded podcast whose card is pulled out keeps its place": use("PODCASTS", "ok", "w4000", "down", "d", "w9000", "ok", "w4000", "says:on SD card", "sounding", "w5000", "card:out", "w4000", "says:CUT OFF", "says:SD card stopped", "card:in", "ok", "w6000", "sounding", "back", "w2500", "never-says:PLAYED", "back", "w900"),
        "an AAC station is refused, the next one plays": use("RADIO", "down", "down", "web:aac", "ok", "w3000", "says:AAC ONLY", "silent", "web:ok", "back", "w900", "down", "ok", "w4000", "sounding", "back", "w900"),
        "an AAC podcast is refused": use("PODCASTS", "ok", "w4000", "down", "web:aac", "ok", "w3000", "says:MP3 only", "silent", "back", "w900", "back", "w900"),
        "a station that takes long to come back keeps its rewind": use("RADIO", "down", "w200", "ok", "w5000", "sounding", "rewinds:1", "connecting:17000", "ok", "w1500", "silent", "ok", "w21000", "fn", "w300", "sounding", "w3000", "rewinds:1", "back", "w900", "back", "w900"),
        "Pager: a late answer doesn't cost the next one": ["boot:pager", "w3000", "alert:1", "w6000", "alert:2", "answer:1|Late", "w500", "answer:2|Second", "w2500", "says:Second", "on-card:pager-history.txt|Second"],
        "Pager: two at once are both in the history": ["boot:pager", "w3000", "alert:1", "alert:2", "answer:1|First", "answer:2|Second", "w3000", "says:Second", "on-card:pager-history.txt|First", "on-card:pager-history.txt|Second"],
        "Pager: damaged packets from the phone": ["boot:pager", "w3000", "phone-junk:1", "w3000", "phone-junk:2", "w3000"],
        "accents and quotes from a phone": ["boot:pager", "w5000", "phone:com.example.chat|Jos%C3%A9|Don%E2%80%99t forget the caf%C3%A9", "w1500", "says:Jose", "says:Don't forget the cafe", "back", "w900", "back", "w1500", "restarts"],
    })
    # a full card: what was there stays, the owner is told, and saving works again once there is room
    note = ["n", "w500", "text:Test", "ok", "w900", "text:hello", "back", "w1500", "on-card:notes/Test.md|hello", "card:full"]
    dillon = "podcasts/podcasts.txt|Tim Dillon"
    shopping = ["ok", "w900", "ok", "w300", "f", "w900", "y", "w900", "card:full", "ok", "w1500"]
    runs.update({
        "full card: the old note stays": use("NOTES", *note, "ok", "w900", "x", "back", "w1500", "says:Save failed", "on-card:notes/Test.md|hello", "n", "w500", "card:roomy", "back", "w1500", "on-card:notes/Test.md|hellox"),
        "full card: no new note": use("NOTES", "card:full", "n", "w500", "text:New", "ok", "w900", "says:Save failed", "never-on-card:notes/New.md|", "x", "w900"),
        "full card: podcast list, first time": ["new-card", "w3000", "card:full", key_of["PODCASTS"], "w4500", "says:Tim Dillon", "never-on-card:podcasts/podcasts.txt|", "card:roomy", "back", "w1500", key_of["PODCASTS"], "w2000", f"on-card:{dillon}", "back", "w1500", "in:MENU"],
        "full card: removing a podcast": use("PODCASTS", "card:full", "x", "w500", "y", "w900", "says:Couldn't save", f"on-card:{dillon}", "x", "w900", "card:roomy", "x", "w500", "y", "w900", f"never-on-card:{dillon}", "on-card:podcasts/podcasts.txt|Up First"),
        "nearly full card: station list, first time": ["new-card", "w3000", "card:room:500", key_of["RADIO"], "w4500", "in:RADIO", "never-on-card:radio/stations.txt|", "back", "w900", "card:roomy", key_of["RADIO"], "w3000", "on-card:radio/stations.txt|", "back", "w1500", "in:MENU"],
        "full card: dates": use("DAYS UNTIL", "card:full", "d", "w500", "y", "w900", "says:Couldn't save", "on-card:countdowns.txt|Dentist", "on-card:countdowns.txt|Pi day", "x", "w900"),
        "full card: shopping answers": use("GROCERY", "card:full", "ok", "w900", "says:NOT SAVED", "x", "w900", "ok", "w900", "says:Bananas", "back", "w900"),
        "full card: a finished shopping list isn't lost": use("GROCERY", *shopping, "n", "w1500", "says:NOT SAVED", "x", "w900", "says:ALL DONE", "card:roomy", "ok", "w1500", "n", "w1500", "says:KEPT HERE", "on-card:grocery/last-list.txt|", "x", "w900"),
        "listening places leave room for settings": use("PODCASTS", "episodes-done:250", "episodes:30", "ok", "w4000", "ok", "w9000", "back", "w1500", "room-for:60", "back", "w900"),
    })
    # opening, using and leaving everything again and again takes no memory
    visits = {
        "CLOCK": "right w600 right w600 right w600 right w600", "WEATHER": "w5000 right w500 right w500 r w4000", "PLANES": "w6000 ok w900 back w900 a w900 n w2500", "SCORES": "w3000 ok w600 back w600 left w3000 l w500",
        "HEADLINES": "w5000 ok w600 down w500 back w900 r w4000", "RADIO": "w2000 down w200 down w200 ok w4000 r w3000 r w1500 b w900 back w900 space", "PODCASTS": "w2000 ok w4000 down w300 ok w4000 back w1500 back w900", "MUSIC": "w2000 ok w3000 right w3000 back w1500",
        "NOTES": "w2000 n w500 T e s t ok w900 h e l l o back w1500 d w500 y w900", "RECORDER": "w2000 r w3000 ok w2500 ok w3000 back w900 d w900 y w900", "SLEEP SOUNDS": "w2000 ok w2500 ok w900", "GROCERY": "w2000 ok w600 ok w200 back w900",
        "IR REMOTE": "w2000 down w300 ok w900 ok w900 ok w900 p w900 back w600 back w600 back w600", "TIMERS": "w2000 tab w500 1 w300 back w300", "DAYS UNTIL": "w2000 n w500 back w900", "SETTINGS": "w2000 up w300 ok w500 ok w3000 back w900 back w900",
        "ALARM": "w2000", "POMODORO": "w2000 ok w900 ok w900", "METRONOME": "w2000 ok w2000 ok w500",
        **{f"GAMES {n}": "w1500 " + "down w200 " * n + "ok w4000 ok w500 back w700 y w700" for n in range(8)},
    }
    for name, steps in visits.items():
        once = ["in:MENU", key_of[name if name in key_of else "GAMES"], *steps.split(), "back", "w1500", "back", "w900", "back", "w900", "esc", "w600"]
        runs[f"{name}: ten visits take no memory"] = ["w70000", "ok", "w900", *once * 3, "memory", *once * 10, "memory:2500"]   # w70000: the made-up reminder is over by then
    # damaged files, web answers, sounds and settings: no crash, no freeze, and home again. The number picks the damage
    reading = {
        "CLOCK": visits["CLOCK"], "WEATHER": visits["WEATHER"], "PLANES": visits["PLANES"], "SCORES": visits["SCORES"], "HEADLINES": visits["HEADLINES"], "PODCASTS": visits["PODCASTS"],
        "RADIO": visits["RADIO"], "MUSIC": "w2000 " + "ok w3000 right w1500 left w900 back w900 down w300 " * 8, "NOTES": "w2000 ok w900 down w200 a b back w1500 down w200 ok w900 back w1500", "RECORDER": "w2000 ok w4000 right w900 back w900",
        "GROCERY": "w2000 l w1500 x w900 e w900 down w200 back w900 ok w600 ok w200 back w900", "IR REMOTE": "w2000 down w300 down w300 ok w900 ok w900 p w900 back w600 back w600", "DAYS UNTIL": "w2000 down w300 e w500 back w900",
        "SETTINGS": "w2000 " + "ok w400 back w400 down w200 " * 7, "SLEEP SOUNDS": visits["SLEEP SOUNDS"], "ALARM": "w2000 ok w900 ok w900 back w600", "GAMES": "w1500 ok w3000 back w900 y w900",
    }
    for name, steps in reading.items():
        once = [key_of[name], *steps.split(), "back", "w1500", "back", "w900", "back", "w900", "esc", "w900"]
        for number in range(1, 4):
            runs[f"{name}: damaged data {number}"] = ["every-file", "w3000", *once, f"junk:{number}", *once, *once]
            runs[f"{name}: started with damaged data {number}"] = [f"start-junk:{number}", "w3000", *once, *once]
    runs["a sound file with a junk size"] = ["every-file", *use("MUSIC", "down", "w200", "down", "w200", "ok", "w3000", "says:loops", "says:CAN'T PLAY", "back", "w900")]
    runs["a sound file with size unknown"] = ["every-file", *use("MUSIC", *["down", "w200"] * 7, "ok", "w900", "says:unknown size", "says:0:0", "never-says:--:--", "sounding", "back", "w900")]
    runs["WEATHER: half an answer isn't shown as zeros"] = ["start-web:cut", *use("WEATHER", "w5000", "never-says:Overcast", "web:ok", "r", "w5000", "says:Overcast")]
    # millis() starts over after 49.7 days: every fifth run again, with that happening early, in the middle or late
    for number, name in enumerate(list(runs)[::5]):
        runs[f"{name}, the clock rolls over"] = [f"uptime:{4294967296 - (5000, 9000, 20000)[number % 3]}", *runs[name]]

    def run_one(name):
        try:
            ran = subprocess.run([str(exe), "none", "1", "1", *runs[name]], capture_output=True, text=True, errors="replace", timeout=120)
        except subprocess.TimeoutExpired:
            return f"{name}: hangs"
        flash = [line for line in ran.stdout.splitlines() if line.startswith("FLASH")]   # the pretend internet downloads in no time, so that screen may
        if flash and not ran.returncode and "a downloaded podcast" not in name:
            return f"{name}: {flash[0]}"
        return f"{name}: {(ran.stdout.strip().splitlines() or ['crashed, code %x' % (ran.returncode & 0xffffffff)])[0]}" if ran.returncode else ""

    with concurrent.futures.ThreadPoolExecutor(6) as pool:
        problems = [problem for problem in pool.map(run_one, runs) if problem]
    record("whole_deckos", not problems, " | ".join(problems[:12]) or f"{len(runs)} runs: first start, {len(names)} apps open and get home (Wi-Fi on, off, no card), typing, ringing, a shopping list, every kind of trouble and getting over it, a full card, ten visits each without a leak, the clock rolling over, damaged files and web answers, no picture flashing by")


def check_game_rules():
    """Plays the real games with made-up players: scoring, winning, losing, starting again, saved results."""
    exe, problem = build_pc_screen("game_rules", whole_program=True)
    if problem:
        record("game_rules", False, problem)
        return
    try:
        ran = subprocess.run([str(exe)], capture_output=True, text=True, errors="replace", timeout=240)
    except subprocess.TimeoutExpired:
        record("game_rules", False, "hangs")
        return
    failures = [line for line in ran.stdout.splitlines() if line.startswith("FAIL")]
    record("game_rules", ran.returncode == 0 and ", 0 failed" in ran.stdout, " | ".join(failures[:6]) or ran.stdout.strip().splitlines()[-1])


def check_shared_screens():
    exe, problem = build_pc_screen("shared_parts")
    if problem:
        record("shared_screens", False, problem)
        return
    controls = every_controls_text()
    texts = exe.parent / "controls.txt"
    texts.write_text("".join(f"{first}|{second}\n" for first, second in controls), encoding="utf-8")
    ran = subprocess.run([str(exe), "check", str(texts)], capture_output=True, text=True, errors="replace", timeout=60)
    record("shared_screens", ran.returncode == 0 and len(controls) > 60, ran.stdout.strip().replace("\n", " | ")[-300:])


def start_unit_tests():
    """Starts them in the background, so they run while the firmware compiles. Each has its own .obj and .exe."""
    test_files = [path for path in sorted((ralph_folder / "tests").glob("test_*.cpp")) if path.name != "test_ancs_discovery.cpp"]
    pool = concurrent.futures.ThreadPoolExecutor(max_workers=max(1, min(4, (os.cpu_count() or 2) // 2)))
    return test_files, [pool.submit(compile_and_run_host_test, test_file) for test_file in test_files]


def check_unit_tests(test_files, unit_test_runs):
    check_shared_screens()
    check_whole_deckos()
    check_game_rules()
    # test_ancs_discovery.cpp is reported as ancs_unit_test
    outcomes = [running.result() for running in unit_test_runs]
    for test_file, (passed, detail) in zip(test_files, outcomes):
        record("unit:" + test_file.stem.replace("test_", ""), passed, detail)


# ---------------------------------------------------------------- 8. nothing hangs off the screen
def check_text_fits():
    sys.path.insert(0, str(ralph_folder / "tools"))
    import text_fit
    import io, contextlib
    report = io.StringIO()
    with contextlib.redirect_stdout(report):
        problems = text_fit.check()
    summary = report.getvalue().strip().splitlines()
    record("text_fits_screen", not problems,
           (f"{len(problems)} strings too wide, e.g. " + " | ".join(line[9:] for line in summary[:3])) if problems else summary[-1])
    report = io.StringIO()
    with contextlib.redirect_stdout(report):
        wrong_names = text_fit.check_key_names()
    record("hint_key_names", not wrong_names,
           (" | ".join(report.getvalue().strip().splitlines()[:3])) if wrong_names else "OK / SPC / DEL / ESC everywhere")
    report = io.StringIO()
    with contextlib.redirect_stdout(report):
        lost_caps = text_fit.check_hint_caps()
    record("hint_keeps_key_caps", not lost_caps,
           (" | ".join(report.getvalue().strip().splitlines()[:3])) if lost_caps else "every hint fits with its key caps")


# ---------------------------------------------------------------- 9. features wired in (static checks; the device proves the rest)
def check_phase_two_features():
    all_sources = {path.name: read_text(path) for path in sketch_folder.glob("*.*")}
    combined = "\n".join(all_sources.values())
    def uses(header, file_name): return f'#include "{header}"' in all_sources.get(file_name, "")
    def any_file_includes(header): return any(f'#include "{header}"' in text for text in all_sources.values())

    titles = set(re.findall(r'drawStatusBar\(\s*"([^"]+)"', combined))
    wanted_titles = ["ALARM", "POMODORO", "METRONOME", "DAYS UNTIL", "STOPWATCH"]
    missing_titles = [title for title in wanted_titles if title not in titles]
    record("new_apps_have_screens", not missing_titles, ("no drawStatusBar(\"...\") screen yet for: " + ", ".join(missing_titles)) if missing_titles else "")

    background_defined = bool(re.search(r"\bvoid\s+serviceBackgroundTasks\s*\(", combined))
    called_on_every_screen = "serviceBackgroundTasks()" in all_sources.get("core.h", "")
    called_in_pager_mode = "serviceBackgroundTasks()" in all_sources.get("app_pager.h", "")
    record("background_tasks_everywhere", background_defined and called_on_every_screen and called_in_pager_mode,
           "need serviceBackgroundTasks() (alarm, timer, pomodoro), called from core.h's frame/key path AND app_pager.h's loop")
    record("alarm_uses_schedule", any_file_includes("alarm_schedule.h") and "alarmMatches(" in combined, "the alarm must use alarm_schedule.h")
    record("pomodoro_in_background", any_file_includes("pomodoro.h") and re.search(r"pomodoro\w*\.update\(", combined) is not None,
           "a PomodoroTimer must be updated from the background tasks")
    time_kept_in_rtc = re.search(r"RTC_NOINIT_ATTR[^;\n]*(epoch|time|clock)", combined, re.IGNORECASE) is not None
    record("clock_survives_restart", time_kept_in_rtc and re.search(r"settimeofday\s*\(", combined) is not None,
           "keep the time across software restarts (pager mode switch): save epoch in RTC_NOINIT memory, settimeofday() at boot")
    record("stopwatch_saves_to_sd", "/deckos/stopwatch-log.csv" in combined and "buildStopwatchLogLine(" in combined,
           "the stopwatch must log start/end/duration/laps/note to /deckos/stopwatch-log.csv")
    record("countdowns_on_sd", "/deckos/countdowns.txt" in combined and "parseCountdownLine(" in combined, "DAYS UNTIL keeps its dates in /deckos/countdowns.txt")
    record("radio_flags_stations", uses("station_flags.h", "app_radio.h") and "/deckos/radio/flagged.txt" in combined and "FLAGGED" in all_sources.get("app_radio.h", ""),
           "radio: flag key, flagged.txt, and a FLAGGED folder view")
    record("weather_five_day_columns", uses("forecast_layout.h", "app_weather.h") and "forecastColumn(" in all_sources.get("app_weather.h", ""),
           "weather: 5-day forecast as columns via forecast_layout.h")
    record("metronome_uses_timing", any_file_includes("metronome.h") and "beatIntervalMicroseconds(" in combined, "the metronome must use metronome.h")


# ---------------------------------------------------------------- 10. tests on the real Cardputer (--device)
# Each command runs on the device over USB (DeckOS/serial_commands.h) and must answer "RESULT <name> PASS".
# The pass conditions are written next to each command; the firmware's self-test decides and says why in its details.
DEVICE_TEST_COMMANDS = [
    ("ping", "deckos:ping"),                                        # the test port answers
    ("selftest_decode", "deckos:selftest_decode"),                  # built-in MP3 decodes on the chip: all frames, 1 kHz tone, < 25% real time
    ("selftest_playback", "deckos:selftest_playback"),              # built-in MP3 through the engine to the speaker: 0 underruns, duration +-10%
    ("selftest_audio_cancel", "deckos:selftest_audio_cancel"),      # a stalled local TLS peer cannot crash shutdown or retain engine memory
    ("selftest_engine_memory", "deckos:selftest_engine_memory"),    # start/stop x5: heap back within 2 KB; engine footprint <= 66 KB
    ("selftest_stream WESA 90.5", "deckos:selftest_stream WESA 90.5"),      # each station: LIVE within 10 s, 0 underruns after 3 s,
    ("selftest_stream WYEP 91.3", "deckos:selftest_stream WYEP 91.3"),      #   free heap stays >= 30 KB, 20 s of play
    ("selftest_stream DEFCON", "deckos:selftest_stream DEFCON"),            # SomaFM
    ("selftest_stream WFAN 660", "deckos:selftest_stream WFAN 660"),        # Audacy (amperwave), a hard one
    ("selftest_stream KNX 97.1", "deckos:selftest_stream KNX 97.1"),
    ("selftest_stream WORD 101.5", "deckos:selftest_stream WORD 101.5"),    # StreamTheWorld redirect
    ("selftest_https", "deckos:selftest_https KDKA 93.7"),           # plays over https itself (no plain-http fallback); free >= 24 KB
    ("selftest_podcast", "deckos:selftest_podcast"),                 # newest Up First episode makes sound within 15 s
]


def check_device():
    if "--device" not in sys.argv:
        print("[SKIP] device tests (run with --device)")
        return
    script = ralph_folder / "tools" / "device_test.ps1"
    log_file = ralph_folder / "last-device-log.txt"
    commands = ",".join(command for _, command in DEVICE_TEST_COMMANDS)
    ran = subprocess.run(["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", str(script), "-Flash",
                          "-Commands", commands, "-TimeoutSeconds", "150", "-LogFile", str(log_file)],
                         capture_output=True, text=True, errors="replace", timeout=60 * 60)
    if ran.returncode == 2:
        record("device", False, "no Cardputer on USB: plug it in, switched on, then run with --device again")
        return
    results = {}
    for line in ran.stdout.splitlines():
        match = re.match(r"DEVICE (\S+) (PASS|FAIL)\s*(.*)", line)
        if match:
            results[match.group(1)] = (match.group(2) == "PASS", match.group(3))
    for name, command in DEVICE_TEST_COMMANDS:
        test_name = command.replace("deckos:", "").strip().replace(" ", "_")   # same rule as the firmware and device_test.ps1
        found = results.get(test_name)
        record("device:" + test_name, bool(found and found[0]), (found[1] if found else "no result (see ralph/last-device-log.txt)")[:200])


# ---------------------------------------------------------------- main
def main():
    baseline = load_baseline()
    unit_tests = None if update_baseline else start_unit_tests()
    compile_output = None
    if quick_mode:
        compile_output = read_text(compile_log_file) or None
        print("[SKIP] compile (--quick): reusing ralph/last-compile.log")
    else:
        compile_output = compile_firmware()
    sizes = parse_sizes(compile_output) if compile_output else None
    symbols = big_static_symbols() if compile_output else None

    if update_baseline:
        if sizes is None or symbols is None:
            print("Can't update the baseline without a successful compile.")
            return 1
        serial_files = [path.name for path in sketch_folder.glob("*.*") if re.search(r"\bSerial\.print", read_text(path))]
        previous_baseline = baseline or {}
        # the Serial.print list was recorded on the untouched project; keep it
        baseline_file.write_text(json.dumps({**sizes, "big_static_symbols": symbols,
                                             "files_with_serial_print": previous_baseline.get("files_with_serial_print", serial_files)}, indent=2))
        print(f"Baseline saved: {sizes}, {len(symbols)} big RAM symbols")
        baseline = load_baseline()

    if compile_output:
        check_budgets(sizes, symbols, baseline)
    check_public_build_has_no_test_commands()
    check_firmware_names_no_folders()
    check_ground_rules(baseline)
    check_ancs()
    check_microphone()
    check_logging()
    check_unit_tests(*(unit_tests or start_unit_tests()))
    check_text_fits()
    check_phase_two_features()
    check_device()

    failed = [name for name, passed, _ in check_results if not passed]
    summary = f"{len(check_results) - len(failed)} passed, {len(failed)} failed" + (f" ({', '.join(failed)})" if failed else "")
    print("\n" + summary)
    results_file.write_text("\n".join(f"{'PASS' if passed else 'FAIL'} {name}: {detail}" for name, passed, detail in check_results)
                            + "\n\n" + summary + "\n", encoding="utf-8")
    return 0 if not failed else 1


if __name__ == "__main__":
    sys.exit(main())
