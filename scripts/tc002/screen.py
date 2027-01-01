#!/usr/bin/env python3
"""Shows what is on the display of a TC002 with the debug firmware, as colored blocks or a PNG file.

    python3 scripts/tc002/screen.py [address] [--png file]
"""

import argparse
from pathlib import Path
import struct
import zlib

from install import connect

WIDTH, HEIGHT, ROW = 52, 16, 52 * 3 + 36  # src/platform/tc002/LedPanel.cpp
CELL = 12


def png(rows):
    raw = b"".join(b"\0" + row for row in rows)

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    size = struct.pack(">IIBBBBB", len(rows[0]) // 3, len(rows), 8, 2, 0, 0, 0)
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", size) + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b"")


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("address", nargs="?", default="uclock.lan")
    parser.add_argument("--png", type=Path)
    options = parser.parse_args()

    adb = connect(options.address)
    frame = adb.pull("/tmp/nsclock.frame")
    pixels = [[frame[y * ROW + x * 3:y * ROW + x * 3 + 3] for x in range(WIDTH)] for y in range(HEIGHT)]
    # The LEDs are dimmed by their values; the picture is not.
    top = max(1, max(frame))
    bright = [[bytes(round(255 * (value / top) ** 0.6) for value in pixel) for pixel in row] for row in pixels]
    if options.png:
        rows = []
        for row in bright:
            line = b"".join(pixel * (CELL - 1) + b"\0\0\0" for pixel in row)
            rows += [line] * (CELL - 1) + [bytes(len(line))]
        options.png.write_bytes(png(rows))
        return
    for row in bright:
        print("".join("\x1b[48;2;{};{};{}m  ".format(*pixel) for pixel in row) + "\x1b[0m")


if __name__ == "__main__":
    main()
