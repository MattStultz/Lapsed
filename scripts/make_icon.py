#!/usr/bin/env python3
"""Draws the Lapsed launcher icon (camera lens with a clock face and a trail of
time-lapse frames) into assets/images/lapsed{,_100,_80}.png.

Run with:  uv run --with pillow scripts/make_icon.py
"""

import math
import pathlib

from PIL import Image, ImageDraw

ROOT = pathlib.Path(__file__).resolve().parent.parent
OUT_DIR = ROOT / "assets" / "images"
S = 1024  # draw large, downsample for anti-aliasing

BG_TOP = (16, 20, 28)
BG_BOTTOM = (28, 44, 58)
BODY = (230, 232, 236)
BODY_SHADE = (196, 200, 208)
ACCENT = (99, 226, 183)  # matches the app's dark-theme primary
LENS_DARK = (18, 22, 30)
REC = (232, 128, 128)


def lerp(a, b, t):
    return tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(3))


def draw_icon() -> Image.Image:
    img = Image.new("RGB", (S, S))
    px = ImageDraw.Draw(img)
    for y in range(S):
        px.line([(0, y), (S, y)], fill=lerp(BG_TOP, BG_BOTTOM, y / S))

    d = ImageDraw.Draw(img)

    # Trail of frames arcing over the camera: older frames are smaller/dimmer.
    for i in range(5):
        t = i / 4
        angle = math.radians(200 + 140 * t)
        cx = S / 2 + math.cos(angle) * 360
        cy = 470 + math.sin(angle) * 300
        w = 70 + 40 * t
        h = w * 0.62
        shade = lerp((60, 80, 96), ACCENT, t)
        d.rounded_rectangle([cx - w / 2, cy - h / 2, cx + w / 2, cy + h / 2], radius=12, fill=shade)

    # Camera body.
    d.rounded_rectangle([170, 400, 854, 860], radius=90, fill=BODY)
    d.rounded_rectangle([330, 330, 560, 430], radius=36, fill=BODY)       # viewfinder hump
    d.rounded_rectangle([170, 780, 854, 860], radius=60, fill=BODY_SHADE)  # base shade
    d.rounded_rectangle([170, 760, 854, 800], radius=0, fill=BODY_SHADE)
    d.ellipse([700, 450, 770, 520], fill=REC)                              # REC light

    # Lens: accent ring, dark glass, clock face.
    cx, cy, r = S / 2, 615, 215
    d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=ACCENT)
    r2 = r - 38
    d.ellipse([cx - r2, cy - r2, cx + r2, cy + r2], fill=LENS_DARK)
    for k in range(12):
        a = math.radians(k * 30)
        inner = r2 - (34 if k % 3 == 0 else 22)
        x1, y1 = cx + math.cos(a) * inner, cy + math.sin(a) * inner
        x2, y2 = cx + math.cos(a) * (r2 - 10), cy + math.sin(a) * (r2 - 10)
        d.line([(x1, y1), (x2, y2)], fill=(150, 160, 170), width=10 if k % 3 == 0 else 6)
    # Hands at ~10:10.
    for angle_deg, length, width in ((-60, 0.55, 22), (-150, 0.75, 14)):
        a = math.radians(angle_deg)
        d.line([(cx, cy), (cx + math.cos(a) * r2 * length, cy + math.sin(a) * r2 * length)],
               fill=ACCENT, width=width)
    d.ellipse([cx - 20, cy - 20, cx + 20, cy + 20], fill=ACCENT)
    return img


def main() -> None:
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    big = draw_icon()
    for size, name in ((256, "lapsed.png"), (100, "lapsed_100.png"), (80, "lapsed_80.png")):
        big.resize((size, size), Image.LANCZOS).save(OUT_DIR / name, optimize=True)
        print("wrote", OUT_DIR / name)


if __name__ == "__main__":
    main()
