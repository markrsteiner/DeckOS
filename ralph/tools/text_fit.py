"""Does the fixed text on DeckOS's bars and panels fit the screen?

Measures every string literal passed to drawHintBar(), drawStatusBar(), promptForText() and drawMessagePanel() in DeckOS/*.h / *.ino,
using the real glyph widths (xAdvance) from M5GFX's font files, and reports the ones wider than the space they get.
(fitTextToWidth() would cut them with "...", so on the device they come out clipped or unreadable.)

  py -3 -I ralph/tools/text_fit.py          list every string that doesn't fit, exit 1 if any
  py -3 -I ralph/tools/text_fit.py --all    also list the ones that fit, with their widths

Strings built at run time (String(...) + ...) aren't checked here; the loop must keep those short by hand.
"""
import pathlib, re, sys

project_root = pathlib.Path(__file__).resolve().parents[2]
fonts_folder = project_root / "sketchbook" / "libraries" / "M5GFX" / "src" / "lgfx" / "Fonts"
sketch_folder = project_root / "DeckOS"

SCREEN_WIDTH = 240
# Where each kind of text goes and how much room it gets (from core.h: drawHintBar, drawStatusBar, drawMessagePanel).
PLACES = {
    "drawHintBar":   [("DejaVu9", SCREEN_WIDTH - 4)],                               # full-width bar at the bottom
    "drawHintBarPages": [("DejaVu9", SCREEN_WIDTH - 8), ("DejaVu9", SCREEN_WIDTH - 8)],  # each page alone; the page dot sits at the right edge
    "drawStatusBar": [("DejaVu12", SCREEN_WIDTH - 4 - 70)],                         # title left; clock + icons on the right
    "promptForText": [("DejaVu12", SCREEN_WIDTH - 4 - 70), ("DejaVu12", SCREEN_WIDTH - 32)],  # title in the bar; label above the typing box
    "drawMessagePanel": [("DejaVu12", SCREEN_WIDTH - 32 - 12),                       # panel title: FreeSansBold9pt7b, or DejaVu12 when that's too wide
                         ("DejaVu12", SCREEN_WIDTH - 32 - 8),                        # line one
                         ("DejaVu12", SCREEN_WIDTH - 32 - 8)],                       # line two
}


def load_gfx_font(font_name):
    """Glyph advances from an Adafruit-GFX font header: {offset, w, h, xAdvance, xOffset, yOffset} per character."""
    matches = list(fonts_folder.rglob(font_name + ".h"))
    if not matches:
        raise FileNotFoundError(f"font {font_name} not found under {fonts_folder}")
    source = matches[0].read_text(encoding="utf-8", errors="replace")
    glyph_block = re.search(r"GFXglyph\s+\w+\[\]\s*(?:PROGMEM)?\s*=\s*\{(.*?)\};", source, re.S).group(1)
    glyphs = re.findall(r"\{\s*(\d+),\s*(\d+),\s*(\d+),\s*(\d+),\s*(-?\d+),\s*(-?\d+)\s*\}", glyph_block)
    first_character = int(re.search(r"GFXfont\s+\w+\s*(?:PROGMEM)?\s*=\s*\{[^}]*?(0x[0-9a-fA-F]+|\d+)\s*,\s*(0x[0-9a-fA-F]+|\d+)\s*,\s*\d+\s*\}", source, re.S).group(1), 0)
    return {chr(first_character + index): int(glyph[3]) for index, glyph in enumerate(glyphs)}


def text_width(advances, text):
    return sum(advances.get(character, advances.get("?", 6)) for character in text)


def literal_arguments(call_arguments):
    """The string literals among a call's top-level arguments, by position (None where an argument isn't a plain literal)."""
    arguments, depth, current, in_string, escaped = [], 0, "", False, False
    for character in call_arguments:
        if in_string:
            current += character
            if escaped: escaped = False
            elif character == "\\": escaped = True
            elif character == '"': in_string = False
            continue
        if character == '"': in_string = True; current += character; continue
        if character in "([{": depth += 1
        if character in ")]}": depth -= 1
        if character == "," and depth == 0: arguments.append(current.strip()); current = ""; continue
        current += character
    arguments.append(current.strip())
    literals = []
    for argument in arguments:
        plain = re.fullmatch(r'(?:String\()?"((?:[^"\\]|\\.)*)"\)?', argument)
        literals.append(plain.group(1).encode().decode("unicode_escape") if plain else None)
    return literals


def find_calls(source, function_name):
    """(line number, argument text) for each call, handling nested parentheses."""
    for match in re.finditer(r"\b" + function_name + r"\s*\(", source):
        if re.match(r"\s*(void|bool|int)\b", source[max(0, match.start() - 6):match.start()]):
            continue
        start = match.end(); depth = 1; index = start; in_string = False
        while index < len(source) and depth:
            character = source[index]
            if in_string:
                if character == "\\": index += 1
                elif character == '"': in_string = False
            elif character == '"': in_string = True
            elif character == "(": depth += 1
            elif character == ")": depth -= 1
            index += 1
        yield source.count("\n", 0, match.start()) + 1, source[start:index - 1]


def check(show_all=False):
    fonts = {}
    problems, checked = [], []
    for path in sorted(sketch_folder.glob("*.*")):
        if path.suffix not in (".h", ".ino"): continue
        source = path.read_text(encoding="utf-8", errors="replace")
        for function_name, slots in PLACES.items():
            for line_number, arguments in find_calls(source, function_name):
                if "const char*" in arguments or "const String&" in arguments:
                    continue   # the definition itself
                for (font_name, room), literal in zip(slots, literal_arguments(arguments)):
                    if not literal: continue
                    advances = fonts.setdefault(font_name, load_gfx_font(font_name))
                    width = text_width(advances, literal)
                    entry = (path.name, line_number, function_name, width, room, literal)
                    (problems if width > room else checked).append(entry)
    for name, line, function_name, width, room, literal in problems:
        print(f"TOO WIDE {name}:{line} {function_name}: {width}px > {room}px: \"{literal}\"")
    if show_all:
        for name, line, function_name, width, room, literal in checked:
            print(f"ok       {name}:{line} {function_name}: {width}/{room}px \"{literal}\"")
    print(f"{len(problems)} too wide, {len(checked)} fit")
    return problems


# One name per key on every hint bar: OK (Enter),
# SPC, DEL (the Backspace key, the main Back key), ESC (the top-left ` key: Back where DEL has another job), TAB, OPT, FN.
KEY_NAME_FIXES = {"ENTER": "OK", "ENT": "OK", "SPACE": "SPC", "BKSP": "DEL", "BACKSPACE": "DEL", "BACK": "DEL back",
                  "`": "DEL (or ESC where DEL erases or clears)", "ESCAPE": "ESC"}
HINT_FUNCTIONS = ("drawHintBar", "drawHintBarPages", "runScrollingList")


# core.h drawHintBar(): each part is a key cap (key + 2 px padding each side), 3 px, the word; 8 px between parts. If the
# total is over 236 px the bar silently drops the caps and prints plain text, so that counts as not fitting. The ui-polish
# branch draws ` ,/ ;. as glyphs (9, 10, 5 px); the wider of glyph and text is used so the check holds on both branches.
HINT_KEY_GLYPH_WIDTHS = {"`": 9, ",/": 10, ";.": 5}


def capped_hint_width(advances, literal):
    parts = [part for part in re.split(r" {2,}", literal.strip()) if part][:8]
    total = 0
    for index, part in enumerate(parts):
        key, _, word = part.partition(" ")
        key_width = max(text_width(advances, key), HINT_KEY_GLYPH_WIDTHS.get(key, 0))
        total += key_width + 4 + ((3 + text_width(advances, word)) if word else 0) + (8 if index else 0)
    return total


def check_hint_caps():
    """Hint literals (ternaries included) that would lose their key caps."""
    advances = load_gfx_font("DejaVu9")
    problems = []
    for path in sorted(sketch_folder.glob("*.*")):
        if path.suffix not in (".h", ".ino"): continue
        source = path.read_text(encoding="utf-8", errors="replace")
        for function_name in ("drawHintBar", "drawHintBarPages"):
            for line_number, arguments in find_calls(source, function_name):
                if "const char*" in arguments: continue
                for literal in re.findall(r'"((?:[^"\\]|\\.)*)"', arguments):
                    if "  " not in literal.strip() and " " not in literal.strip(): continue
                    width = capped_hint_width(advances, literal)
                    if width > SCREEN_WIDTH - 4:
                        problems.append(f"DROPS CAPS {path.name}:{line_number}: {width}px > {SCREEN_WIDTH - 4}px: \"{literal}\"")
    for problem in problems: print(problem)
    print(f"{len(problems)} hints lose their key caps")
    return problems


def check_key_names():
    """Every string literal inside a hint call (ternaries included): the first word of each part is the key."""
    problems = []
    for path in sorted(sketch_folder.glob("*.*")):
        if path.suffix not in (".h", ".ino"): continue
        source = path.read_text(encoding="utf-8", errors="replace")
        for function_name in HINT_FUNCTIONS:
            for line_number, arguments in find_calls(source, function_name):
                if "const char*" in arguments: continue
                for literal in re.findall(r'"((?:[^"\\]|\\.)*)"', arguments):
                    for part in re.split(r" {2,}", literal.strip()):
                        key = part.split(" ")[0]
                        for name in re.split(r"[/+]", key):
                            if name in KEY_NAME_FIXES:
                                problems.append(f"KEY NAME {path.name}:{line_number}: \"{part}\" -> use {KEY_NAME_FIXES[name]}")
    for problem in problems: print(problem)
    print(f"{len(problems)} hint key names to fix")
    return problems


if __name__ == "__main__":
    too_wide = check("--all" in sys.argv)
    bad_names = check_key_names()
    lost_caps = check_hint_caps()
    sys.exit(1 if too_wide or bad_names or lost_caps else 0)
