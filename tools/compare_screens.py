#!/usr/bin/env python3
"""Compare real screens (make screens) with the mock-ups (tools/ux_mock.py), pixel for pixel.

    python3 tools/compare_screens.py build/screens docs/ux name [name...]

Both are drawn at 5x with the same palette. The beat pips and glitch marker (x >= 105,
y <= 4) are left out: the mock-ups show assorted beats and clock states. Prints the differing pixels.
"""
import sys

from PIL import Image


def pixels(path):
    img = Image.open(path).convert("RGB")
    return [[img.getpixel(((x + 1) * 5 + 1, (y + 1) * 5 + 1))[0] > 128 for x in range(128)] for y in range(32)]


def main():
    real_dir, mock_dir, names = sys.argv[1], sys.argv[2], sys.argv[3:]
    worst = 0
    for n in names:
        a, b = pixels("%s/%s.png" % (real_dir, n)), pixels("%s/%s.png" % (mock_dir, n))
        diff = [(x, y) for y in range(32) for x in range(128) if a[y][x] != b[y][x] and not (x >= 105 and y <= 4)]
        worst = max(worst, len(diff))
        print("%-12s %4d pixels differ%s" % (n, len(diff), (" e.g. " + str(diff[:6])) if diff else ""))
    return 0 if worst == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
