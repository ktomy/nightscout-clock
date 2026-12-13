#!/usr/bin/env python3
"""Makes src/faces/52x16/Sprites.cpp: the animals and cars of the 52x16 faces.

Most are drawn here from shapes in named parts. A pixel belongs to the part that covers most of it, and
keeps the share that all parts cover together, so outlines are soft and the faces choose the colors.

    scripts/make_smooth_sprites.py            write the file
    scripts/make_smooth_sprites.py --check    fail if the file is not what this script makes
"""

from collections import Counter
import math
from pathlib import Path
import sys

from make_smooth_fonts import Glyph, arc

TARGET = Path(__file__).resolve().parent.parent / "src" / "faces" / "52x16" / "Sprites.cpp"
SAMPLES = 8


def ellipse(cx, cy, rx, ry):
    return arc(cx, cy, rx, ry, 0, 360)


def curve(*points, steps=14):
    """A smooth line through the points."""
    padded = [points[0], *points, points[-1]]
    line = []
    for p0, p1, p2, p3 in zip(padded, padded[1:], padded[2:], padded[3:]):
        for i in range(steps):
            t = i / steps
            line.append(tuple(
                0.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t
                       + (3 * b - a - 3 * c + d) * t ** 3)
                for a, b, c, d in zip(p0, p1, p2, p3)))
    return line + [points[-1]]


def part(fills=(), strokes=(), rects=()):
    return Glyph(0, 0, strokes, rects, (), 0, fills)


def tapered(points, start, end):
    """A line whose width goes from start to end."""
    last = len(points) - 2
    return [(start + (end - start) * i / last, pair)
            for i, pair in enumerate(zip(points, points[1:]))]


def unicorn():
    # The mane's six bands, from the top: each from the crest out to a tip.
    bands = []
    for k in range(6):
        bands.append(tapered(curve(
            (10.3 + 0.55 * k, 2.6 + 1.5 * k), (14 + 0.4 * k, 1.5 + 2.0 * k),
            (18.2 + 0.1 * k, 2.6 + 2.15 * k), (21.2 - 0.1 * k, 2.2 + 2.35 * k),
            (23.6 - 0.35 * k, 3.6 + 2.35 * k)), 2.7, 1.3))
    return 24, 16, {
        "H": part([[(5.4, 5.6), (8.4, 4.0), (1.6, -0.6)]]),
        "B": part([ellipse(10.2, 8.6, 4.4, 4.4), ellipse(5.2, 11.4, 4.4, 2.9),
                   [(6, 12), (14, 7), (16.5, 10), (17, 16.5), (9, 16.5)],
                   [(8.6, 5), (10.6, 0.8), (12.2, 5)]]),
        "N": part(rects=[(2, 11, 1, 1)]),
        "E": part(rects=[(7, 8, 2, 2)]),
        **{str(k): part(strokes=band) for k, band in enumerate(bands)},
    }


def dragon():
    return 15, 16, {
        "S": part([ellipse(11.2, 5.4, 3.0, 2.6), [(11, 3.8), (14.9, 4.6), (14.9, 6.3), (11, 7.9)],
                   ellipse(7.2, 10.6, 4.1, 3.5), [(6.5, 9), (9.2, 4), (12, 7), (10.5, 11)],
                   [(4, 12), (9.5, 12), (10.5, 15.9), (8.4, 15.9), (7.7, 14.2), (6.4, 14.2), (6, 15.9),
                    (3.9, 15.9)]],
                  [*tapered(curve((4.5, 11.5), (1.8, 13.2), (0.8, 10.6)), 2.6, 0.9),
                   *tapered(curve((11.5, 8.0), (14.2, 8.6)), 1.4, 1.0)]),
        "D": part([ellipse(9.3, 11.4, 1.8, 2.4)]),
        "W": part([[(6.6, 9.5), (4.6, 6.2), (0.6, 4.6), (1.2, 2.6), (0.2, 0.2), (3.8, 1.2), (6.6, 3.2),
                    (8.2, 7.4)]]),
        "H": part([[(9.2, 3.8), (7.6, 0.2), (10.9, 3.0)], [(11.0, 3.0), (10.6, 0.3), (12.4, 3.0)]]),
        "E": part(rects=[(11, 4, 1, 1)]),
        "T": part(rects=[(13, 7, 1, 1)]),
    }


# An open-wheel car whose nose points right, as rows of parts; a small letter is a softened pixel. The
# gaps are around the wheels, which the face draws.
RACE_CAR = [
    "WWWWW.................",
    "WWWWW......hHHh.......",
    ".WW.......HHHHHH......",
    ".WW..bBBb.HHHVVV......",
    ".BBBBBBBBBHHHHHh......",
    "BBBBBBBBBBBBBBBBBBb...",
    "BBSSSSSSSSSSSSSSBBBBb.",
    "B.......SSSSS.......BB",
    "........BBBBB.......WW",
    "........bBBBb.......WW",
]


def nyan(step):
    near, far = ((-1.2, 1.4), (1.2, -1.4))[step]
    return 17, 16, {
        "B": part([ellipse(5.6, 9.2, 4.6, 3.1), ellipse(12.2, 5.8, 2.7, 2.5),
                   [(7.5, 8), (10.5, 4.5), (13, 8), (9, 11.5)], ellipse(14.4, 7.0, 1.9, 1.5),
                   [(10.6, 4), (11.4, 1.6), (12.6, 4)]],
                  [(1.7, [(3.0, 11), (3.0 + near, 14.4)]), (1.7, [(8.2, 11), (8.2 + far, 14.4)])]),
        "F": part(rects=[(round(3.0 + near - 0.8), 14, 2, 2), (round(8.2 + far - 0.8), 14, 2, 2)]),
        "H": part([[(12.4, 3.8), (14.0, 3.9), (16.2, -0.4)]]),
        "M": part(strokes=tapered(curve((11.4, 2.8), (8.6, 4.4), (7.6, 7.6), (5.8, 8.6)), 2.4, 1.2)),
        "T": part(strokes=tapered(curve((1.6, 8.4), (-0.2, 9.6), (0.8, 12.2)), 2.0, 1.2)),
        "E": part(rects=[(13, 5, 1, 1)]),
    }


SPRITES = {
    "unicorn": unicorn(), "dragon": dragon(), "raceCar": RACE_CAR, "nyanUnicornA": nyan(0),
    "nyanUnicornB": nyan(1),
}


def pixels(width, height, parts):
    """Rows of (part, coverage 0 to 15); later parts lie over earlier ones."""
    names = list(parts)
    rows = []
    for row in range(height):
        line = []
        for column in range(width):
            found = Counter()
            for i in range(SAMPLES):
                for j in range(SAMPLES):
                    x, y = column + (i + 0.5) / SAMPLES, row + (j + 0.5) / SAMPLES
                    top = next((name for name in reversed(names) if parts[name].covers(x, y)), None)
                    if top is not None:
                        found[top] += 1
            level = round(15 * sum(found.values()) / SAMPLES ** 2)
            level = 0 if level < 4 else 15 if level > 11 else level
            line.append((found.most_common(1)[0][0], level) if level else (None, 0))
        rows.append(line)
    return rows


def source():
    lines = ["// Made by scripts/make_smooth_sprites.py. Do not edit.", "// clang-format off",
             '#include "faces/52x16/Sprites.h"', "", "namespace {"]
    ends = []
    for name, sprite in SPRITES.items():
        if isinstance(sprite, list):
            width, height = len(sprite[0]), len(sprite)
            names = sorted(set("".join(sprite).upper()) - {"."})
            rows = [[(None, 0) if cell == "." else (cell.upper(), 15 if cell.isupper() else 6)
                     for cell in row] for row in sprite]
        else:
            width, height, parts = sprite
            names = list(parts)
            rows = pixels(width, height, parts)
        lines.append("const uint8_t %sPixels[] = {" % name)
        for line in rows:
            lines.append("    " + " ".join(
                "0x%02x," % (0 if part is None else (names.index(part) << 4) + level)
                for part, level in line))
        lines.append("};")
        ends.append('const Sprite %sSprite = {%sPixels, "%s", %d, %d};' % (
            name, name, "".join(names), width, height))
    return "\n".join(lines + ["}  // namespace", ""] + ends) + "\n"


if __name__ == "__main__":
    if sys.argv[1:] == ["--check"]:
        if TARGET.read_text() != source():
            sys.exit("src/faces/52x16/Sprites.cpp is out of date: run scripts/make_smooth_sprites.py")
    else:
        TARGET.write_text(source())
