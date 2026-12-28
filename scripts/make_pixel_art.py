#!/usr/bin/env python3
"""Makes the fonts and pictures of the 52x16 display from the pixel art in scripts/pixel_art/:
src/fonts/PixelFonts.cpp and src/faces/52x16/Sprites.cpp.

Every pixel is drawn as it is lit, for this display: the fonts were made for screens of this resolution,
and the arrows, icons and pictures are drawn in the files here.

    scripts/make_pixel_art.py               write the files
    scripts/make_pixel_art.py --check       fail if they are not what this script makes
    scripts/make_pixel_art.py --show NAME   print a font's or a picture's pixels

A file has blocks that start with `== name` and are its rows from the top, with # for a lit pixel; a
line that starts with "# " is a comment. In a font a block is a character (`space` is the space),
`cap N` says how many of its rows are above the line that text stands on, `gap N` how many columns
follow each character, and `bold 1` makes its strokes a column wider and a row higher. In a picture each character is the part a pixel belongs to and . is empty; the
face that shows the picture gives the parts their colors.
"""

from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parent.parent
ART = ROOT / "scripts" / "pixel_art"
FONTS_TARGET = ROOT / "src" / "fonts" / "PixelFonts.cpp"
SPRITES_TARGET = ROOT / "src" / "faces" / "52x16" / "Sprites.cpp"

# What the fonts come from, for the files the fonts are in.
ORIGINS = [
    "textFont is based on Nicety by DamienG, https://damieng.com/zx-origins, whose licence allows",
    "using it in programs; its zero is drawn like its O. mediumFont, largeFont and hugeFont are a",
    "Modified Version of Terminus Font, Copyright (c) 2010 Dimitar Toshkov Zhekov, under the SIL Open Font",
    "License 1.1 in scripts/pixel_art/OFL.txt, with a zero without its slash, and hugeFont drawn",
    "bolder. The arrows, icons, smileys and pictures are drawn for this display.",
]


def blocks(name):
    """The blocks of an art file as {name: rows}, and its settings such as cap."""
    found, settings, current = {}, {}, None
    for line in (ART / name).read_text().splitlines():
        if line.startswith("# "):
            continue
        if line.startswith("== "):
            current = line[3:]
            found[current] = []
        elif not line.strip():
            current = None
        elif current is not None:
            found[current].append(line)
        else:
            key, value = line.split()
            settings[key] = int(value)
    for block, rows in found.items():
        if len({len(row) for row in rows}) != 1:
            sys.exit(f"{name}: the rows of {block!r} are not all as wide")
    return found, settings


class Glyph:
    def __init__(self, rows, top):
        """`rows` of . and #; `top` is how far the first row is above the line."""
        self.rows, self.top = rows, top
        self.width, self.height = len(rows[0]), len(rows)


def bolder(rows, points):
    """Every stroke a column wider, to the right, and unless the character is points, as . and : are, a
    row higher, toward the middle row; a stroke on the middle row grows down."""
    middle = len(rows) // 2
    taller = []
    for r, row in enumerate(rows):
        lines = [r]
        if not points:
            lines += [r - 1] if 0 < r <= middle else [r + 1] if middle < r < len(rows) - 1 else []
            lines += [middle] if r == middle + 1 else []
        taller.append("".join("#" if any(rows[line][i] == "#" for line in lines) else "."
                              for i in range(len(row))))
    return ["".join("#" if "#" in (row + ".")[max(0, i - 1) : i + 1] else "." for i in range(len(row) + 1))
            for row in taller]


def font_file(name):
    """A font's characters, as {character: Glyph}, with its gap between characters."""
    found, settings = blocks(name)
    cap = settings["cap"]
    if settings.get("bold"):
        found = {block: rows if block == "space" else bolder(rows, block in ".:")
                 for block, rows in found.items()}
    glyphs = {(" " if block == "space" else block): Glyph(rows, cap) for block, rows in found.items()}
    return glyphs, settings.get("gap", 1), cap


def turned(rows):
    """Turned a quarter clockwise."""
    return ["".join(column) for column in zip(*rows[::-1])]


def arrows(size):
    """One glyph for each BG_TREND, as the characters 0 to 9, and X for a reading too old to have one."""
    found, _ = blocks("arrows.txt")
    up, rising, pair = (found[f"{size} {kind}"] for kind in ("up", "rising", "double"))
    shapes = {
        "1": pair, "2": up, "3": rising, "4": turned(up), "5": rising[::-1], "6": up[::-1],
        "7": pair[::-1], "9": pair, "X": found[f"{size} old"],
    }
    empty = ["." * size] * size
    shapes["0"] = shapes["8"] = empty
    return {name: Glyph(rows, size) for name, rows in shapes.items()}, 0, size


def art_font(name):
    found, settings = blocks(name)
    glyphs = {block: Glyph(rows, len(rows)) for block, rows in found.items()}
    return glyphs, 0, settings.get("cap", max(g.height for g in glyphs.values()))


FONTS = {
    "textFont": lambda: font_file("text.txt"),
    "mediumFont": lambda: font_file("medium.txt"),
    "largeFont": lambda: font_file("large.txt"),
    "hugeFont": lambda: font_file("huge.txt"),
    "trendArrows7": lambda: arrows(7),
    "trendArrows10": lambda: arrows(10),
    "trendArrows11": lambda: arrows(11),
    "smileys": lambda: art_font("smileys.txt"),
    "deviceIcons": lambda: art_font("icons.txt"),
}


def fonts_source():
    lines = ["// Made by scripts/make_pixel_art.py from scripts/pixel_art/. Do not edit."]
    lines += ["// " + line for line in ORIGINS]
    lines += ["// clang-format off", '#include "fonts/PixelFonts.h"', "", "namespace {"]
    ends = []
    for font, make in FONTS.items():
        glyphs, gap, cap = make()
        first, last = min(map(ord, glyphs)), max(map(ord, glyphs))
        bits, table = [], []
        for code in range(first, last + 1):
            glyph = glyphs.get(chr(code))
            if glyph is None:
                table.append("{0, 0, 0, 0, 0, 0}")
                continue
            while len(bits) % 8:
                bits.append(0)
            table.append("{%d, %d, %d, %d, 0, %d}" % (
                len(bits) // 8, glyph.width, glyph.height, glyph.width + gap, -glyph.top))
            bits += [1 if cell == "#" else 0 for row in glyph.rows for cell in row]
        while len(bits) % 8:
            bits.append(0)
        data = ["0x%02x" % int("".join(map(str, bits[i:i + 8])), 2) for i in range(0, len(bits), 8)]
        lines.append("const uint8_t %sBitmap[] = {" % font)
        lines += ["    " + ", ".join(data[i:i + 16]) + "," for i in range(0, len(data), 16)]
        lines += ["};", "const FontGlyph %sGlyphs[] = {" % font]
        lines += ["    " + ", ".join(table[i:i + 4]) + "," for i in range(0, len(table), 4)]
        lines += ["};", ""]
        ends.append("const ClockFont %s = {%sBitmap, %sGlyphs, 0x%02X, 0x%02X, nullptr, 0, 1, %d};" % (
            font, font, font, first, last, cap))
    return "\n".join(lines[:-1] + ["}  // namespace", ""] + ends) + "\n"


SPRITES = {
    "unicorn": "unicorn", "dragon": "dragon", "raceCar": "race car", "nyanUnicornA": "nyan unicorn a",
    "nyanUnicornB": "nyan unicorn b",
}


def sprites_source():
    found, _ = blocks("pictures.txt")
    lines = ["// Made by scripts/make_pixel_art.py from scripts/pixel_art/pictures.txt. Do not edit.",
             "// clang-format off", '#include "faces/52x16/Sprites.h"', "", "namespace {"]
    ends = []
    for name, block in SPRITES.items():
        rows = found[block]
        parts = "".join(sorted(set("".join(rows)) - {"."}))
        lines.append("const uint8_t %sPixels[] = {" % name)
        for row in rows:
            lines.append("    " + " ".join(
                "0x%02x," % (0 if cell == "." else (parts.index(cell) << 4) + 15) for cell in row))
        lines.append("};")
        ends.append('const Sprite %sSprite = {%sPixels, "%s", %d, %d};' % (
            name, name, parts, len(rows[0]), len(rows)))
    return "\n".join(lines + ["}  // namespace", ""] + ends) + "\n"


def show(name):
    if name in FONTS:
        glyphs, _, _ = FONTS[name]()
        for character, glyph in sorted(glyphs.items()):
            print(f"{character!r} {glyph.width}x{glyph.height}, {glyph.top} above the line")
            for row in glyph.rows:
                print("  " + row.replace(".", "  ").replace("#", "██"))
        return
    found, _ = blocks("pictures.txt")
    for row in found[SPRITES.get(name, name)]:
        print("  " + "".join("  " if cell == "." else cell * 2 for cell in row))


TARGETS = {FONTS_TARGET: fonts_source, SPRITES_TARGET: sprites_source}

if __name__ == "__main__":
    if sys.argv[1:2] == ["--show"]:
        show(sys.argv[2])
    elif sys.argv[1:] == ["--check"]:
        for target, make in TARGETS.items():
            if target.read_text() != make():
                sys.exit(f"{target.relative_to(ROOT)} is out of date: run scripts/make_pixel_art.py")
    else:
        for target, make in TARGETS.items():
            target.write_text(make())
