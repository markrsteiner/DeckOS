"""Turns deckos:shot lines in a device log into PNGs (one per shot, in order). Usage: shot_to_png.py <log> <output prefix>"""
import struct, sys, zlib

def write_png(path, width, height, rgb_rows):
    raw = b"".join(b"\x00" + bytes(row) for row in rgb_rows)
    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b"")
    open(path, "wb").write(png)

palette, rows, count = [(0, 0, 0)] * 16, {}, 0
for line in open(sys.argv[1], encoding="utf-8", errors="replace"):
    line = line.strip()
    if line.startswith("SHOTPAL "):
        _, index, color = line.split()
        palette = list(palette); palette[int(index)] = tuple(bytes.fromhex(color))
    elif line.startswith("SHOTROW "):
        parts = line.split()
        if len(parts) != 3: continue
        y, data = int(parts[1]), parts[2][:240]
        try:
            rows[y] = bytes.fromhex(data) if len(data) == 240 else None
        except ValueError:
            rows[y] = None                     # another log line got mixed in: filled from the row above
    if (line.startswith("SHOTROW 134 ") or line.startswith("RESULT shot")) and rows:
        if True:
            for row_index in range(135):
                if rows.get(row_index) is None: rows[row_index] = rows.get(row_index - 1) or bytes(120)
            scale = 3
            out = []
            for row_index in range(135):
                pixels = []
                for value in rows[row_index]:
                    for slot in (value >> 4, value & 15):
                        pixels.extend(palette[slot] * scale)
                for _ in range(scale): out.append(pixels)
            count += 1
            path = f"{sys.argv[2]}{count}.png"
            write_png(path, 240 * scale, 135 * scale, out)
            print(path)
            rows = {}
