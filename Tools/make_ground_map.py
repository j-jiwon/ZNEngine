"""Makes Resources/Globe/ground.json, the coarse map of land and sea for Globe/Climate, from the heights that the
Earth scene has downloaded (zoom 1, the whole Earth). Run it again only to change the size of the squares.

    python Tools/make_ground_map.py
"""
import json
import math
import struct
import zlib
from pathlib import Path

ACROSS, DOWN = 128, 64
ROOT = Path(__file__).resolve().parent.parent
TILES = ROOT / "Resources" / "Downloads" / "terrarium" / "1"


def read_png(path):
    """Rows of pixels, each (red, green, blue). Only 8 bits a color and not interlaced."""
    data = path.read_bytes()
    assert data[:8] == b"\x89PNG\r\n\x1a\n", path
    at, packed = 8, b""
    while at < len(data):
        size, kind = struct.unpack(">I4s", data[at:at + 8])
        body = data[at + 8:at + 8 + size]
        if kind == b"IHDR":
            width, height, bits, color, _, _, interlaced = struct.unpack(">IIBBBBB", body)
            assert bits == 8 and color in (2, 6) and not interlaced, path
        elif kind == b"IDAT":
            packed += body
        at += 12 + size
    raw, step = zlib.decompress(packed), 3 if color == 2 else 4
    rows, before, stride = [], bytearray(width * step), width * step
    for y in range(height):
        kind = raw[y * (stride + 1)]
        row = bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        for i in range(stride):
            a = row[i - step] if i >= step else 0
            b = before[i]
            c = before[i - step] if i >= step else 0
            if kind == 1:
                add = a
            elif kind == 2:
                add = b
            elif kind == 3:
                add = (a + b) // 2
            elif kind == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                add = a if pa <= pb and pa <= pc else b if pb <= pc else c
            else:
                add = 0
            row[i] = (row[i] + add) & 255
        rows.append([(row[i], row[i + 1], row[i + 2]) for i in range(0, stride, step)])
        before = row
    return rows


def main():
    tiles = {(x, y): read_png(TILES / f"{x}_{y}") for x in range(2) for y in range(2)}

    def height(longitude, latitude):
        if latitude > 85.05:
            return -4000.0                      # the sea at the north pole
        if latitude < -85.05:
            return 2800.0                       # the ice at the south pole
        x = (longitude + 180.0) / 360.0 * 512.0
        s = math.sin(math.radians(latitude))
        y = (0.5 - math.log((1.0 + s) / (1.0 - s)) / (4.0 * math.pi)) * 512.0
        x, y = min(int(x), 511), min(max(int(y), 0), 511)
        r, g, b = tiles[x // 256, y // 256][y % 256][x % 256]
        return r * 256 + g + b / 256.0 - 32768.0

    land, heights = [], []
    for j in range(DOWN):                       # from the south, and from 180 degrees west
        for i in range(ACROSS):
            found = [height(-180.0 + (i + (a + 0.5) / 6) * 360.0 / ACROSS, -90.0 + (j + (b + 0.5) / 6) * 180.0 / DOWN)
                     for a in range(6) for b in range(6)]
            above = [h for h in found if h > 0.0]
            land.append(round(100 * len(above) / len(found)))
            heights.append(round(sum(above) / len(above)) if above else 0)

    out = ROOT / "Resources" / "Globe" / "ground.json"
    out.parent.mkdir(exist_ok=True)
    rows = lambda values: ",\n".join("    " + ", ".join(map(str, values[j * ACROSS:(j + 1) * ACROSS])) for j in range(DOWN))
    out.write_text(f'{{\n  "across": {ACROSS},\n  "down": {DOWN},\n  "land": [\n{rows(land)}\n  ],\n  "height": [\n{rows(heights)}\n  ]\n}}\n',
                   encoding="utf-8", newline="\n")

    area = sum(math.cos(math.radians(-90.0 + (j + 0.5) * 180.0 / DOWN)) * land[j * ACROSS + i] for j in range(DOWN) for i in range(ACROSS))
    whole = sum(math.cos(math.radians(-90.0 + (j + 0.5) * 180.0 / DOWN)) for j in range(DOWN)) * ACROSS
    print(f"{out}: {area / whole:.1f} % land")
    for j in reversed(range(0, DOWN, 3)):
        print("".join("#" if land[j * ACROSS + i] > 50 else "." for i in range(0, ACROSS, 2)))


main()
