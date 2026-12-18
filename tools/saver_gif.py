#!/usr/bin/env python3
"""The screen saver (ui/saver.h) as GIFs for the docs, drawn by the real code.

    make saver-gif     -> docs/ux/saver.gif (4x, the OLED's look), saver-1x.gif, saver-sheet.png

Needs Pillow. The frames come from build/host/saver_frames at the firmware's 10 a second.
"""
import subprocess
import sys
from PIL import Image

W, H = 128, 32
ON, OFF, GAP = (236, 244, 255), (14, 16, 22), (6, 7, 10)


def frames(tool, start, length, step):
    raw = subprocess.run([tool, str(start), str(length), str(step)], check=True, capture_output=True).stdout
    return [raw[i:i + W * H] for i in range(0, len(raw), W * H)]


def panel(f, s):
    if s == 1:
        im = Image.new('RGB', (W, H), OFF)
        im.putdata([ON if p else OFF for p in f])
        return im
    im = Image.new('RGB', ((W + 2) * s, (H + 2) * s), GAP)
    px = im.load()
    for y in range(H):
        for x in range(W):
            col = ON if f[y * W + x] else OFF
            for dy in range(s - 1):
                for dx in range(s - 1):
                    px[(x + 1) * s + dx, (y + 1) * s + dy] = col
    return im


def gif(fs, path, s, step):
    ims = [panel(f, s) for f in fs]
    ims[0].save(path, save_all=True, append_images=ims[1:], duration=step, loop=0, optimize=True)


def main():
    tool, out = sys.argv[1], sys.argv[2]
    step = 100  # saver::kFrameMs
    fs = frames(tool, 0, 40000, step)  # the grow-in and one whole gust
    gif(fs, f'{out}/saver.gif', 4, step)
    gif(fs, f'{out}/saver-1x.gif', 1, step)
    keys = [frames(tool, ms, 1, step)[0] for ms in (600, 6000, 13000, 21000, 33000)]
    ims = [panel(f, 4) for f in keys]
    sheet = Image.new('RGB', (ims[0].width, ims[0].height * len(ims)), GAP)
    for i, im in enumerate(ims):
        sheet.paste(im, (0, i * im.height))
    sheet.save(f'{out}/saver-sheet.png')


if __name__ == '__main__':
    main()
