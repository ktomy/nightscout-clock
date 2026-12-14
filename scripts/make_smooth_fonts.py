#!/usr/bin/env python3
"""Makes src/fonts/SmoothFonts.cpp: the fonts, trend arrows and smileys of the 52x16 display.

Their shapes are the strokes drawn here. Each pixel gets the share of it that the strokes cover, so
curves and diagonals have soft edges, while stems and bars lie on whole pixels and stay sharp.

    scripts/make_smooth_fonts.py               write the file
    scripts/make_smooth_fonts.py --check       fail if the file is not what this script makes
    scripts/make_smooth_fonts.py --show NAME   print a font's glyphs as text
"""

import math
from pathlib import Path
import sys

TARGET = Path(__file__).resolve().parent.parent / "src" / "fonts" / "SmoothFonts.cpp"
SAMPLES = 8  # in each direction of a pixel


def arc(cx, cy, rx, ry, start, end):
    """Points on an ellipse, in degrees clockwise from the right."""
    count = max(4, int(abs(end - start) / 6))
    angles = [math.radians(start + (end - start) * i / count) for i in range(count + 1)]
    return [(cx + rx * math.cos(a), cy + ry * math.sin(a)) for a in angles]


class Glyph:
    """Strokes and whole rectangles in a box of pixels; `cuts` are rectangles taken out again."""

    def __init__(self, width, height, strokes=(), rects=(), cuts=(), top=0, fills=()):
        self.width, self.height, self.top = width, height, top
        self.strokes, self.rects, self.cuts, self.fills = strokes, rects, cuts, fills

    @staticmethod
    def inside(rects, x, y):
        return any(left <= x < left + w and top <= y < top + h for left, top, w, h in rects)

    @staticmethod
    def in_polygon(points, x, y):
        odd = False
        for (ax, ay), (bx, by) in zip(points, points[1:] + points[:1]):
            if (ay > y) != (by > y) and x < (bx - ax) * (y - ay) / (by - ay) + ax:
                odd = not odd
        return odd

    def covers(self, x, y):
        if self.inside(self.cuts, x, y):
            return False
        if self.inside(self.rects, x, y) or any(self.in_polygon(p, x, y) for p in self.fills):
            return True
        for width, points in self.strokes:
            for (ax, ay), (bx, by) in zip(points, points[1:]):
                dx, dy = bx - ax, by - ay
                length = dx * dx + dy * dy
                t = max(0, min(1, ((x - ax) * dx + (y - ay) * dy) / length)) if length else 0
                if math.hypot(x - ax - t * dx, y - ay - t * dy) <= width / 2:
                    return True
        return False

    def pixels(self):
        """Rows of coverage from 0 to 15."""
        rows = []
        for row in range(self.height):
            line = []
            for column in range(self.width):
                hits = sum(
                    self.covers(column + (i + 0.5) / SAMPLES, row + (j + 0.5) / SAMPLES)
                    for i in range(SAMPLES) for j in range(SAMPLES))
                level = round(15 * hits / SAMPLES ** 2)
                line.append(0 if level < 3 else 15 if level > 12 else level)
            rows.append(line)
        return rows


def characters(w, h, s, narrow=None):
    """Digits w wide and h high with strokes s wide, and capitals of about the same width."""
    half = s / 2
    top, bottom = half, h - half
    bar = round(h / 2 - half)  # the row where a middle bar starts
    middle = bar + half

    def ring(width, y0, y1, left=0.0):
        """A closed round shape between two rows, as wide as the box."""
        rx = (width - s) / 2
        ry = min(rx, (y1 - y0) / 2)
        cx = left + width / 2
        points = arc(cx, y0 + ry, rx, ry, 180, 360) + arc(cx, y1 - ry, rx, ry, 0, 180)
        return (s, points + [(cx - rx, y0 + ry)])

    r = (w - s) / 2
    cx = w / 2
    low = bar + s + 0.0
    rise = min(r, middle - top)
    g = {
        "0": Glyph(w, h, [ring(w, top, bottom)]),
        "2": Glyph(
            w, h,
            [(s, arc(cx, top + r, r, r, 188, 385) + [(half * 1.05, bottom - half * 0.6)])],
            [(0, h - s, w, s)]),
        "3": Glyph(
            w, h,
            [(s, arc(cx, (top + middle) / 2, r, (middle - top) / 2, 200, 450)),
             (s, arc(cx, (middle + bottom) / 2, r, (bottom - middle) / 2, 270, 520))],
            [(cx - half, bar, half, s)]),
        "4": Glyph(
            w, h, [(s, [(w - s * 1.6, -s * 0.2), (half * 0.7, round(h * 0.6) + s * 0.3)])],
            [(0, round(h * 0.6), w, s), (w - s - (w >= 7), 0, s, h)]),
        "5": Glyph(
            w, h, [(s, arc(cx, (bar - 1 + half + bottom) / 2, r, (bottom - bar + 1 - half) / 2, 215, 520))],
            [(0, 0, w - (w >= 7), s), (0, 0, s, bar + half)]),
        "6": Glyph(
            w, h, [ring(w, middle - s * 0.25, bottom), (s, arc(cx, top + r, r, r, 335, 180)
                                                         + [(half, bottom - r)])]),
        "7": Glyph(
            w, h, [(s, [(w - half * 1.1, s * 0.8), (w * 0.5 - half * 0.7, h + s)])], [(0, 0, w, s)]),
        "8": Glyph(w, h, [ring(w - 0.0, top, middle), ring(w, middle, bottom)]),
        "9": Glyph(
            w, h, [ring(w, top, middle + s * 0.25), (s, [(w - half, top + r)]
                                                      + arc(cx, bottom - r, r, r, 0, 155))]),
    }
    one = s + max(1, round(s * 0.8))
    if w >= 7:
        one += 1
    g["1"] = Glyph(one, h, [(s * 0.95, [(one - half, half * 0.8), (half * 0.4, s * 1.6)])],
                   [(one - s, 0, s, h)])
    return g, ring


def punctuation(h, s):
    """Their dots are s wide."""
    dot = int(s)
    plus = 2 * dot + 1 if s < 2 else 2 * dot + 2 + (dot % 2)
    start = (h - plus) // 2
    arm = (plus - dot) // 2
    bar = start + arm
    return {
        ".": Glyph(dot, h, rects=[(0, h - dot, dot, dot)]),
        ":": Glyph(dot, h, rects=[(0, h // 4 - (dot > 2) + (s < 2), dot, dot),
                                  (0, h - h // 4 - dot + (dot > 2) - (s < 2), dot, dot)]),
        "-": Glyph(plus, h, rects=[(0, bar, plus, dot)]),
        "+": Glyph(plus, h, rects=[(0, bar, plus, dot), (arm, start, dot, plus)]),
    }


def word_letters(w, h, s, ring, bar):
    """The letters of HIGH and LOW."""
    half = s / 2
    wide = w + 2 + (3 if s > 2 else 0)
    return {
        "H": Glyph(w, h, rects=[(0, 0, s, h), (w - s, 0, s, h), (0, bar, w, s)]),
        "I": Glyph(int(s), h, rects=[(0, 0, s, h)]),
        "L": Glyph(w - 1, h, rects=[(0, 0, s, h), (0, h - s, w - 1, s)]),
        "O": Glyph(w, h, [ring(w, half, h - half)]),
        "G": Glyph(
            w, h,
            [(s, arc(w / 2, half + (w - s) / 2, (w - s) / 2, (w - s) / 2, 335, 180)
              + arc(w / 2, h - half - (w - s) / 2, (w - s) / 2, (w - s) / 2, 180, 0)
              + [(w - half, bar + half)])],
            [(w - s, bar, s, h - bar - (w - s) / 2 - half), (w // 2, bar, w - w // 2, s)]),
        "W": Glyph(
            wide, h, [(s * 0.9, [(s * 1.4, h - half), (wide / 2, h * 0.42), (wide - s * 1.4, h - half)])],
            [(0, 0, s, h - 1), (wide - s, 0, s, h - 1)]),
    }


# The small font, as the clock's messages need all capitals. # is full, o about a half.
SMALL = {
    "0": ["o###o", "#...#", "#...#", "#...#", "#...#", "#...#", "o###o"],
    "1": [".#", "##", ".#", ".#", ".#", ".#", ".#"],
    "2": ["o###o", "#...#", "....#", "...#o", "..#o.", ".#o..", "#####"],
    "3": ["o###o", "#...#", "....#", "..##o", "....#", "#...#", "o###o"],
    "4": ["...#.", "..##.", ".#o#.", "#o.#.", "#####", "...#.", "...#."],
    "5": ["#####", "#....", "####o", "....#", "....#", "#...#", "o###o"],
    "6": ["o###o", "#....", "#....", "####o", "#...#", "#...#", "o###o"],
    "7": ["#####", "....#", "...o#", "...#o", "..o#.", "..#o.", "..#.."],
    "8": ["o###o", "#...#", "#...#", "o###o", "#...#", "#...#", "o###o"],
    "9": ["o###o", "#...#", "#...#", "o####", "....#", "....#", "o###o"],
    "A": ["o###o", "#...#", "#...#", "#####", "#...#", "#...#", "#...#"],
    "B": ["####o", "#...#", "#...#", "####o", "#...#", "#...#", "####o"],
    "C": ["o###o", "#...#", "#....", "#....", "#....", "#...#", "o###o"],
    "D": ["####o", "#...#", "#...#", "#...#", "#...#", "#...#", "####o"],
    "E": ["####", "#...", "#...", "###.", "#...", "#...", "####"],
    "F": ["####", "#...", "#...", "###.", "#...", "#...", "#..."],
    "G": ["o###o", "#...#", "#....", "#.###", "#...#", "#...#", "o###o"],
    "H": ["#...#", "#...#", "#...#", "#####", "#...#", "#...#", "#...#"],
    "I": ["#", "#", "#", "#", "#", "#", "#"],
    "J": ["...#", "...#", "...#", "...#", "...#", "#..#", "o##o"],
    "K": ["#...#", "#..#.", "#.#..", "##...", "#.#..", "#..#.", "#...#"],
    "L": ["#...", "#...", "#...", "#...", "#...", "#...", "####"],
    "M": ["#...#", "##.##", "#.#.#", "#.#.#", "#...#", "#...#", "#...#"],
    "N": ["#...#", "##..#", "#o#.#", "#.#o#", "#..##", "#...#", "#...#"],
    "O": ["o###o", "#...#", "#...#", "#...#", "#...#", "#...#", "o###o"],
    "P": ["####o", "#...#", "#...#", "####o", "#....", "#....", "#...."],
    "Q": ["o###o", "#...#", "#...#", "#...#", "#.#.#", "#..#o", "o##o#"],
    "R": ["####o", "#...#", "#...#", "####o", "#.#..", "#..#.", "#...#"],
    "S": ["o####", "#....", "#....", "o###o", "....#", "....#", "####o"],
    "T": ["#####", "..#..", "..#..", "..#..", "..#..", "..#..", "..#.."],
    "U": ["#...#", "#...#", "#...#", "#...#", "#...#", "#...#", "o###o"],
    "V": ["#...#", "#...#", "#...#", "#...#", "o#.#o", ".#.#.", "..#.."],
    "W": ["#...#", "#...#", "#...#", "#.#.#", "#.#.#", "##.##", "#...#"],
    "X": ["#...#", "#...#", ".#.#.", "..#..", ".#.#.", "#...#", "#...#"],
    "Y": ["#...#", "#...#", ".#.#.", "..#..", "..#..", "..#..", "..#.."],
    "Z": ["#####", "....#", "...#.", "..#..", ".#...", "#....", "#####"],
    " ": ["...", "...", "...", "...", "...", "...", "..."],
    "!": ["#", "#", "#", "#", "#", ".", "#"],
    '"': ["#.#", "#.#", "...", "...", "...", "...", "..."],
    "#": [".#.#.", ".#.#.", "#####", ".#.#.", "#####", ".#.#.", ".#.#."],
    "$": ["..#..", "o####", "#.#..", "o###o", "..#.#", "####o", "..#.."],
    "%": ["##..#", "##..#", "...#.", "..#..", ".#...", "#..##", "#..##"],
    "&": [".##..", "#..#.", "#.#..", ".#...", "#.#.#", "#..#.", ".##.#"],
    "'": ["#", "#", ".", ".", ".", ".", "."],
    "(": [".#", "#.", "#.", "#.", "#.", "#.", ".#"],
    ")": ["#.", ".#", ".#", ".#", ".#", ".#", "#."],
    "*": ["...", "#.#", ".#.", "#.#", "...", "...", "..."],
    "+": ["...", "...", ".#.", "###", ".#.", "...", "..."],
    ",": ["..", "..", "..", "..", "..", ".#", "#."],
    "-": ["...", "...", "...", "###", "...", "...", "..."],
    ".": [".", ".", ".", ".", ".", ".", "#"],
    "/": ["...#", "...#", "..#.", "..#.", ".#..", ".#..", "#..."],
    ":": [".", ".", "#", ".", ".", "#", "."],
    ";": ["..", "..", ".#", "..", "..", ".#", "#."],
    "<": ["....", "...#", "..#.", ".#..", "..#.", "...#", "...."],
    "=": ["...", "...", "###", "...", "###", "...", "..."],
    ">": ["....", "#...", ".#..", "..#.", ".#..", "#...", "...."],
    "?": ["o###o", "#...#", "....#", "...#o", "..#..", ".....", "..#.."],
    "@": ["o###o", "#...#", "#.###", "#.#.#", "#.###", "#....", "o###o"],
    "[": ["##", "#.", "#.", "#.", "#.", "#.", "##"],
    "\\": ["#...", "#...", ".#..", ".#..", "..#.", "..#.", "...#"],
    "]": ["##", ".#", ".#", ".#", ".#", ".#", "##"],
    "^": [".#.", "#.#", "...", "...", "...", "...", "..."],
    "_": ["....", "....", "....", "....", "....", "....", "####"],
}

# The trend arrows by size: up, up at 45 degrees, and two up. The others are these, turned.
ARROWS = {
    7: (["...#...", "..###..", ".#o#o#.", "#o.#.o#", "...#...", "...#...", "...#..."],
        [".######", ".....##", "....#o#", "...#o.#", "..#o..#", ".#o...#", "#o....."],
        [".#...#.", "###.###", "o#o.o#o", ".#...#.", ".#...#.", ".#...#.", ".#...#."]),
    9: (["....#....", "...###...", "..#####..", ".##o#o##.", "##o.#.o##", "o...#...o", "....#....",
         "....#....", "....#...."],
        ["..#######", "..o######", ".....####", "....##o##", "...##o.##", "..##o..##", ".##o...o#",
         "##o......", "#o......."],
        ["..#...#..", ".###.###.", "##o###o##", "#.#o.o#.#", "..#...#..", "..#...#..", "..#...#..",
         "..#...#..", "..#...#.."]),
    11: (["....o#o....", "...o###o...", "..o#####o..", ".o##o#o##o.", "o##o.#.o##o", "##o..#..o##",
          "o...o#o...o", "....o#o....", "....o#o....", "....o#o....", "....o#o...."],
         ["...########", "...o#######", ".......####", "......##o##", ".....##o.##", "....##o..##",
          "...##o...##", "..##o....o#", ".##o.......", "##o........", "#o........."],
         ["..#.....#..", ".###...###.", "##o##.##o##", "#.###o###.#", "..#o...o#..", "..##...##..",
          "..##...##..", "..##...##..", "..##...##..", "..##...##..", "..##...##.."]),
}


class Drawn(Glyph):
    """A glyph given as rows of text."""

    LEVELS = {".": 0, "o": 6, "#": 15}

    def __init__(self, rows):
        super().__init__(len(rows[0]), len(rows))
        self.rows = rows

    def pixels(self):
        return [[self.LEVELS[cell] for cell in row] for row in self.rows]


def arrows(size):
    """One glyph for each BG_TREND, as the characters 0 to 9, and X for a reading that is too old."""
    up, rising, pair = ARROWS[size]
    stroke = 2.0 if size >= 11 else 1.7 if size >= 9 else 1.3
    edge = size * 0.17
    shapes = {
        "1": pair, "2": up, "3": rising, "4": ["".join(row) for row in zip(*up[::-1])],
        "5": rising[::-1], "6": up[::-1], "7": pair[::-1], "9": pair,
    }
    glyphs = {name: Drawn(rows) for name, rows in shapes.items()}
    glyphs["0"] = glyphs["8"] = Glyph(size, size)
    glyphs["X"] = Glyph(size, size, [(stroke, [(edge, edge), (size - edge, size - edge)]),
                                     (stroke, [(edge, size - edge), (size - edge, edge)])])
    return glyphs


def smileys():
    """Two moments each of H happy, S shocked and D dizzy: the capital and the small letter."""
    ring = (1.3, arc(8, 8, 7.25, 7.25, 0, 360))
    eyes = [(4, 5, 2, 3), (10, 5, 2, 3)]
    wink = [(4, 6, 2, 2), (10, 6, 2, 2)]
    return {
        "H": Glyph(16, 16, [ring, (1.4, arc(8, 8.6, 3.9, 3.4, 20, 160))], eyes),
        "h": Glyph(16, 16, [ring, (1.4, arc(8, 9.2, 3.2, 1.9, 15, 165))], wink),
        "S": Glyph(16, 16, [ring, (1.3, arc(8, 11, 1.6, 1.9, 0, 360))], eyes),
        "s": Glyph(16, 16, [ring, (1.3, arc(8, 11, 1.1, 1.1, 0, 360))], eyes),
        "D": Glyph(16, 16, [ring],
                   [(4 + x, 11 - x % 2, 1, 1) for x in range(8)]
                   + [(4 + x, 4 + y, 1, 1) for x, y in ((0, 0), (2, 0), (1, 1), (0, 2), (2, 2))]
                   + [(9 + x, 4 + y, 1, 1) for x, y in ((0, 0), (2, 0), (1, 1), (0, 2), (2, 2))]),
        "d": Glyph(16, 16, [ring],
                   [(4 + x, 10 + x % 2, 1, 1) for x in range(8)]
                   + [(5, 4, 1, 3), (4, 5, 3, 1), (10, 4, 1, 3), (9, 5, 3, 1)]),
    }


def icons():
    """Parts of the device faces' icons, which are drawn over each other in their own colors."""
    return {
        "S": Glyph(15, 15, [(3, arc(7.5, 7.5, 6, 6, 0, 360))]),  # sensor
        "s": Glyph(15, 15, [(0.1, [(0, 0), (0, 0)])], fills=[arc(7.5, 7.5, 2, 2, 0, 360)]),
        "P": Glyph(15, 15, [(2, [(1.5, 3), (1.5, 12), (3, 13.5), (12, 13.5), (13.5, 12), (13.5, 3),
                                 (12, 1.5), (3, 1.5), (1.5, 3)])], [(3, 10, 2, 1), (7, 10, 1, 1), (10, 10, 2, 1)]),
        "p": Glyph(15, 15, rects=[(4, 4, 7, 4)]),  # its screen
        "I": Drawn(["...#...", "..o#o..", "..###..", ".o###o.", ".#####.", "o#####o", "##.####",
                    "##.####", "o#..##o", ".o###o."]),  # a drop of insulin
        "C": Drawn(["..o###o..", ".#######.", "o##.####o", "######.##", "#########", "##.###.##",
                    "o########", ".###.###.", "..o###o..", "........."]),  # a cookie
        # The units of an age, beside big digits.
        "d": Drawn(["....#", "....#", "o####", "#...#", "#...#", "#...#", "o####"]),
        "h": Drawn(["#....", "#....", "####o", "#...#", "#...#", "#...#", "#...#"]),
        "m": Drawn([".....", ".....", "##o#o", "#.#.#", "#.#.#", "#.#.#", "#.#.#"]),
    }


def number_font(w, h, s, capitals=None):
    glyphs, ring = characters(w, h, s)
    glyphs.update(punctuation(h, s))
    if capitals:
        glyphs.update(word_letters(capitals, h, s, ring, round(h / 2 - s / 2)))
    return glyphs


FONTS = {
    "smoothSmall": {name: Drawn(rows) for name, rows in SMALL.items()},
    "smoothMedium": number_font(7, 12, 2, 7),
    "smoothTime": number_font(8, 14, 2),
    "smoothLarge": number_font(9, 14, 3, 8),
    "smoothHuge": number_font(11, 16, 3, 10),
    "trendArrows7": arrows(7),
    "trendArrows9": arrows(9),
    "trendArrows11": arrows(11),
    "smileys": smileys(),
    "deviceIcons": icons(),
}


def show(font):
    for name, glyph in sorted(FONTS[font].items()):
        print(f"{name!r} {glyph.width}x{glyph.height}")
        for row in glyph.pixels():
            print("  " + "".join(" .:-=+*%#"[(level * 8 + 7) // 15] * 2 for level in row))


def source():
    lines = [
        "// Made by scripts/make_smooth_fonts.py. Do not edit.",
        "// clang-format off",
        '#include "fonts/SmoothFonts.h"',
        "",
        "namespace {",
    ]
    fonts = []
    for font, glyphs in FONTS.items():
        names = sorted(glyphs)
        first, last = ord(names[0]), ord(names[-1])
        if font == "smoothSmall":
            last = ord("z")  # small letters look like the capitals
        data, table = [], []
        for code in range(first, last + 1):
            glyph = glyphs.get(chr(code))
            if glyph is None and chr(code).isalpha():
                glyph = glyphs.get(chr(code).upper())
            if glyph is None:
                table.append("{0, 0, 0, 0, 0, 0}")
                continue
            if len(data) % 2:
                data.append(0)
            table.append("{%d, %d, %d, %d, 0, %d}" % (
                len(data) // 2, glyph.width, glyph.height, glyph.width + 1, -glyph.height))
            data += [level for row in glyph.pixels() for level in row]
        if len(data) % 2:
            data.append(0)
        data = ["0x%x%x" % pair for pair in zip(data[::2], data[1::2])]
        lines.append("const uint8_t %sPixels[] = {" % font)
        lines += ["    " + ", ".join(data[i:i + 16]) + "," for i in range(0, len(data), 16)]
        lines += ["};", "const FontGlyph %sGlyphs[] = {" % font]
        lines += ["    " + ", ".join(table[i:i + 4]) + "," for i in range(0, len(table), 4)]
        lines += ["};", ""]
        height = glyphs[names[0]].height
        fonts.append("const ClockFont %s = {%sPixels, %sGlyphs, 0x%02X, 0x%02X, nullptr, 0, 4, %d};" % (
            font, font, font, first, last, height))
    return "\n".join(lines[:-1] + ["}  // namespace", ""] + fonts) + "\n"


if __name__ == "__main__":
    if sys.argv[1:2] == ["--show"]:
        show(sys.argv[2])
    elif sys.argv[1:] == ["--check"]:
        if TARGET.read_text() != source():
            sys.exit("src/fonts/SmoothFonts.cpp is out of date: run scripts/make_smooth_fonts.py")
    else:
        TARGET.write_text(source())
