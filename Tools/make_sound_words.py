"""Draws the sound words of the style doors: Resources/Textures/sound_words.png.

Four words in English for the comic (upper row) and the same in Korean, with a brush, for the sketch (lower row).
All shapes are written down here, no font is used. Each pixel holds how far it is from the edge of the letters:
0.5 on the edge, more inside, SPREAD pixels to either side. The order matches DrawingMarks::Sound.

    python Tools/make_sound_words.py
"""
import math
import random
from multiprocessing import Pool
from pathlib import Path

from PIL import Image, ImageDraw

WIDTH, HEIGHT, SPREAD = 512, 256, 28
FINE = 2                      # distances are measured on a picture this much larger
TALL = 168                    # of a letter, pixels


def arc(x, y, rx, ry, start, end, steps=14):
    turn = [math.radians(start + (end - start) * i / steps) for i in range(steps + 1)]
    return [(x + rx * math.cos(a), y + ry * math.sin(a)) for a in turn]


# Letters 1 high, y upwards: (width, outlines, holes)
LETTERS = {
    "T": (0.74, [[(0, 1), (0.74, 1.02), (0.74, 0.73), (0.51, 0.73), (0.50, 0), (0.21, 0), (0.22, 0.73), (0, 0.72)]], []),
    "A": (0.86, [[(0.25, 1), (0.61, 1), (0.86, 0), (0.56, 0), (0.525, 0.17), (0.325, 0.17), (0.29, 0), (0, 0)]],
          [[(0.425, 0.76), (0.49, 0.40), (0.36, 0.40)]]),
    "P": (0.74, [[(0, 1)] + arc(0.38, 0.665, 0.37, 0.335, 90, -90) + [(0.29, 0.33), (0.29, 0), (0, 0)]],
          [[(0.28, 0.77)] + arc(0.36, 0.665, 0.105, 0.105, 90, -90) + [(0.28, 0.56)]]),
    "H": (0.80, [[(0, 1), (0.29, 1), (0.29, 0.64), (0.51, 0.64), (0.51, 1), (0.80, 1), (0.80, 0), (0.51, 0), (0.51, 0.37), (0.29, 0.37), (0.29, 0), (0, 0)]], []),
    "U": (0.80, [[(0, 1), (0.29, 1)] + arc(0.40, 0.34, 0.11, 0.12, 180, 360) + [(0.51, 1), (0.80, 1)] + arc(0.40, 0.36, 0.40, 0.38, 0, -180)], []),
    "D": (0.80, [[(0, 1)] + arc(0.33, 0.5, 0.47, 0.50, 90, -90) + [(0, 0)]], [[(0.28, 0.75)] + arc(0.33, 0.5, 0.17, 0.25, 90, -90) + [(0.28, 0.25)]]),
    "B": (0.80, [[(0, 1)] + arc(0.40, 0.745, 0.35, 0.255, 90, -45) + arc(0.42, 0.285, 0.38, 0.285, 45, -90) + [(0, 0)]],
          [[(0.27, 0.80)] + arc(0.36, 0.715, 0.09, 0.085, 90, -90) + [(0.27, 0.63)], [(0.27, 0.40)] + arc(0.38, 0.30, 0.11, 0.10, 90, -90) + [(0.27, 0.20)]]),
    "M": (1.06, [[(0.05, 1), (0.37, 1), (0.53, 0.55), (0.69, 1), (1.01, 1), (1.06, 0), (0.78, 0), (0.755, 0.56), (0.62, 0.14), (0.44, 0.14), (0.305, 0.56), (0.28, 0), (0, 0)]], []),
    "O": (0.90, [arc(0.45, 0.5, 0.45, 0.52, 0, 360, 40)], [arc(0.45, 0.5, 0.145, 0.25, 0, 360, 30)]),
    "R": (0.80, [[(0, 1)] + arc(0.38, 0.68, 0.37, 0.32, 90, -60) + [(0.82, 0), (0.50, 0), (0.33, 0.33), (0.29, 0.33), (0.29, 0), (0, 0)]],
          [[(0.28, 0.78)] + arc(0.36, 0.68, 0.105, 0.10, 90, -90) + [(0.28, 0.58)]]),
    "!": (0.40, [[(0.02, 1.04), (0.40, 1.04), (0.32, 0.36), (0.12, 0.36)], arc(0.215, 0.135, 0.165, 0.155, 0, 360, 24)], []),
}
ENGLISH = ["TAP", "THUD", "BAM!", "ROAR!"]

# Strokes in a square of 1, y downwards: points, and half the width at the start and the end. A ring has a middle and radii.
KOREAN = [
    [("탁", [([(0.06, 0.12), (0.50, 0.05)], 0.062, 0.046), ([(0.12, 0.29), (0.46, 0.24)], 0.044, 0.040), ([(0.12, 0.10), (0.10, 0.30), (0.09, 0.49)], 0.046, 0.044),
            ([(0.07, 0.50), (0.32, 0.47), (0.60, 0.38)], 0.056, 0.026), ([(0.76, -0.03), (0.74, 0.25), (0.68, 0.60)], 0.068, 0.034), ([(0.74, 0.29), (1.02, 0.24)], 0.050, 0.034),
            ([(0.16, 0.74), (0.45, 0.69), (0.74, 0.66), (0.68, 0.86), (0.54, 1.08)], 0.062, 0.018)], 0.0)],
    [("쿵", [([(0.10, 0.14), (0.45, 0.07), (0.82, 0.04), (0.74, 0.22), (0.56, 0.42)], 0.070, 0.024), ([(0.20, 0.31), (0.68, 0.23)], 0.046, 0.036),
            ([(-0.06, 0.60), (0.40, 0.53), (1.06, 0.46)], 0.078, 0.040), ([(0.52, 0.54), (0.49, 0.72)], 0.056, 0.040), ("ring", 0.46, 0.90, 0.27, 0.145, 0.052)], 0.0)],
    [("쾅", [([(0.02, 0.13), (0.28, 0.08), (0.52, 0.06), (0.49, 0.22), (0.40, 0.40)], 0.064, 0.024), ([(0.08, 0.27), (0.46, 0.21)], 0.040, 0.034),
            ([(0.27, 0.40), (0.26, 0.56)], 0.046, 0.044), ([(-0.05, 0.63), (0.30, 0.58), (0.66, 0.49)], 0.064, 0.030),
            ([(0.80, -0.05), (0.79, 0.28), (0.72, 0.70)], 0.074, 0.034), ([(0.79, 0.33), (1.10, 0.27)], 0.056, 0.034), ("ring", 0.46, 0.89, 0.28, 0.145, 0.054)], 0.0), "!"],
    [("어", [("ring", 0.25, 0.42, 0.225, 0.215, 0.062), ([(0.50, 0.44), (0.78, 0.38)], 0.052, 0.040), ([(0.88, -0.08), (0.86, 0.40), (0.78, 1.04)], 0.076, 0.030)], 0.0),
     ("흥", [([(0.36, -0.12), (0.60, -0.05)], 0.054, 0.036), ([(0.08, 0.13), (0.45, 0.08), (0.90, 0.02)], 0.058, 0.032), ("ring", 0.48, 0.305, 0.185, 0.105, 0.042),
            ([(-0.08, 0.61), (0.40, 0.55), (1.08, 0.45)], 0.076, 0.036), ("ring", 0.48, 0.89, 0.27, 0.150, 0.054)], 0.0), "!"],
]


def english(draw, word, scale):
    gap = 0.10
    total = sum(LETTERS[c][0] for c in word) + gap * (len(word) - 1)
    size = min(TALL, 0.80 * WIDTH / (total + 0.2)) * scale
    x = -0.5 * total
    middle = (0.5 * WIDTH * scale, 0.5 * HEIGHT * scale)
    for i, c in enumerate(word):
        width, outlines, holes = LETTERS[c]
        center = x + 0.5 * width
        bigger = 1.0 + 0.10 * math.cos(math.pi * center / max(total, 1.0)) - 0.04 * (i % 2)
        tilt = math.radians([3.0, -4.0, 2.5, -5.0, 3.0][i])
        rise = [0.02, -0.03, 0.03, -0.01, 0.02][i] + 0.10 * center

        def put(p):
            px, py = (p[0] - 0.5 * width) * bigger, (p[1] - 0.5) * bigger
            px, py = px * math.cos(tilt) - py * math.sin(tilt), px * math.sin(tilt) + py * math.cos(tilt)
            px += 0.20 * py                                    # leans ahead
            return middle[0] + (center + px) * size, middle[1] - (rise + py) * size
        for outline in outlines:
            draw.polygon([put(p) for p in outline], fill=255)
        for hole in holes:
            draw.polygon([put(p) for p in hole], fill=0)
        x += width + gap


def smooth(points, steps=60):
    """A curve through the points."""
    if len(points) == 2:
        return [(points[0][0] + (points[1][0] - points[0][0]) * i / steps, points[0][1] + (points[1][1] - points[0][1]) * i / steps) for i in range(steps + 1)]
    out, parts = [], len(points) - 1
    for i in range(steps + 1):
        t = min(i / steps * parts, parts - 1e-6)
        k = int(t)
        t -= k
        a, b, c, d = points[max(k - 1, 0)], points[k], points[k + 1], points[min(k + 2, parts)]
        out.append(tuple(0.5 * (2 * b[j] + (c[j] - a[j]) * t + (2 * a[j] - 5 * b[j] + 4 * c[j] - d[j]) * t * t + (3 * b[j] - a[j] - 3 * c[j] + d[j]) * t ** 3) for j in (0, 1)))
    return out


def brush(draw, rand, points, start, end, put, size):
    """One stroke: pressed down at the start, lifted at the end, with frayed sides and dry streaks near the end."""
    n = len(points)
    left, right, frames = [], [], []
    rough = [0.0, 0.0]
    for i, p in enumerate(points):
        a, b = points[max(i - 1, 0)], points[min(i + 1, n - 1)]
        length = math.hypot(b[0] - a[0], b[1] - a[1]) or 1.0
        along = ((b[0] - a[0]) / length, (b[1] - a[1]) / length)
        t = i / (n - 1)
        half = 1.28 * (start + (end - start) * t) * (1.0 + 0.22 * math.exp(-t * 9.0) - 0.10 * math.sin(math.pi * t))
        for side in (0, 1):
            rough[side] = 0.6 * rough[side] + rand.uniform(-1, 1) * 0.0045
        cut = 0.55 * half * (1.0 - min(1.0, t * 12.0)) - 0.9 * half * max(0.0, 1.0 - (1.0 - t) * 12.0)   # the ends are slanted
        nx, ny = -along[1], along[0]
        left.append((p[0] + nx * (half + rough[0]) - along[0] * cut, p[1] + ny * (half + rough[0]) - along[1] * cut))
        right.append((p[0] - nx * (half + rough[1]) + along[0] * cut, p[1] - ny * (half + rough[1]) + along[1] * cut))
        frames.append((p, (nx, ny), half))
    draw.polygon([put(p) for p in left + right[::-1]], fill=255)
    for k in range(3):
        at = rand.uniform(-0.55, 0.55)
        first = int(n * rand.uniform(0.62, 0.80))
        streak = [put((p[0] + s[0] * half * at, p[1] + s[1] * half * at)) for p, s, half in frames[first:]]
        if start > 0.05:
            draw.line(streak, fill=0, width=max(1, int(0.008 * size)))


def korean(draw, word, scale, rand):
    syllables = sum(part != "!" for part in word)
    size = TALL * scale * (1.02 if syllables == 1 else 0.86)
    width = 1.06 * syllables - 0.06 + (0.42 if "!" in word else 0.0)
    middle = (0.5 * WIDTH * scale, 0.5 * HEIGHT * scale)

    def place(shift):
        def put(p):
            px, py = p[0] + shift - 0.5 * width, p[1] - 0.52
            px = px * 1.12 - 0.20 * py
            py = py * 0.98 - 0.10 * px                         # climbs to the right
            return middle[0] + px * size, middle[1] + py * size
        return put
    for number, part in enumerate(word):
        if part == "!":
            put = place(1.06 * syllables + 0.16)
            brush(draw, rand, smooth([(0.10, -0.10), (0.07, 0.30), (0.02, 0.70)]), 0.095, 0.030, put, size)
            draw.polygon([put(p) for p in arc(-0.02, 0.93, 0.095, 0.075, 0, 360, 24)], fill=255)
            continue
        put = place(1.06 * number)
        for stroke in part[1]:
            if stroke[0] == "ring":
                _, x, y, rx, ry, half = stroke
                ring = [(x + rx * math.cos(a), y + ry * math.sin(a)) for a in (math.radians(-115 + 372 * i / 70) for i in range(71))]
                brush(draw, rand, ring, half, 0.62 * half, put, size)
            else:
                brush(draw, rand, smooth(stroke[0]), stroke[1], stroke[2], put, size)


def squares(row):
    """The squared distance of every place in a row to the nearest place, whose own value is added (Felzenszwalb)."""
    n = len(row)
    where, bounds, k = [0] * n, [0.0] * (n + 1), 0
    bounds[0], bounds[1] = -1e20, 1e20
    for q in range(1, n):
        while True:
            v = where[k]
            s = ((row[q] + q * q) - (row[v] + v * v)) / (2.0 * (q - v))
            if s > bounds[k]:
                break
            k -= 1
        k += 1
        where[k], bounds[k], bounds[k + 1] = q, s, 1e20
    out, k = [0.0] * n, 0
    for q in range(n):
        while bounds[k + 1] < q:
            k += 1
        out[q] = (q - where[k]) ** 2 + row[where[k]]
    return out


def distances(inside, width, height):
    far = 1e12
    rows = [squares([0.0 if inside[y * width + x] else far for x in range(width)]) for y in range(height)]
    columns = [squares([rows[y][x] for y in range(height)]) for x in range(width)]
    return columns


def cell(which):
    row, column = which
    scale, over = FINE, 3
    large = Image.new("L", (WIDTH * scale * over, HEIGHT * scale * over), 0)
    draw = ImageDraw.Draw(large)
    if row == 0:
        english(draw, ENGLISH[column], scale * over)
    else:
        korean(draw, KOREAN[column], scale * over, random.Random(7 + column))
    width, height = WIDTH * scale, HEIGHT * scale
    inside = [v > 127 for v in large.resize((width, height), Image.BOX).getdata()]
    out, into = distances(inside, width, height), distances([not v for v in inside], width, height)
    values = [0] * (width * height)
    for x in range(width):
        for y in range(height):
            signed = (math.sqrt(into[x][y]) - math.sqrt(out[x][y])) / scale
            values[y * width + x] = max(0, min(255, round(255 * (0.5 + 0.5 * signed / SPREAD))))
    picture = Image.new("L", (width, height))
    picture.putdata(values)
    return picture.resize((WIDTH, HEIGHT), Image.BOX)


def main():
    places = [(row, column) for row in range(2) for column in range(4)]
    atlas = Image.new("L", (4 * WIDTH, 2 * HEIGHT))
    with Pool(8) as pool:
        for (row, column), picture in zip(places, pool.map(cell, places)):
            atlas.paste(picture, (column * WIDTH, row * HEIGHT))
    path = Path(__file__).resolve().parent.parent / "Resources" / "Textures" / "sound_words.png"
    atlas.convert("RGB").save(path, optimize=True)
    print(path)


if __name__ == "__main__":
    main()
