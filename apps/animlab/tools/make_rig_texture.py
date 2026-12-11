#!/usr/bin/env python3
"""Generates the Rig Lab body-part atlas (apps/animlab/assets/textures/rig_parts.png).

Run from the repo root:  python3 apps/animlab/tools/make_rig_texture.py

128x64, flat colours with thick dark outlines so stretching, squash and shear are easy to see.
Regions (x, y, w, h) — must match apps/animlab/config/rig/stickman.json:
  torso      (0, 0, 20, 56)    vertical, a stripe across the chest
  legs       (24, 0, 14, 60)   vertical
  head       (44, 0, 28, 28)   circle with an eye (shows facing / mirroring)
  upper arm  (44, 32, 32, 10)
  forearm    (80, 0, 30, 8)
  hand open  (80, 16, 12, 12)
  hand fist  (96, 16, 12, 12)
"""
from PIL import Image, ImageDraw
import os

OUT = os.path.join(os.path.dirname(__file__), "..", "assets", "textures")
os.makedirs(OUT, exist_ok=True)

INK = (30, 28, 40, 255)


def box(d, x, y, w, h, fill, radius=3):
    d.rounded_rectangle([x, y, x + w - 1, y + h - 1], radius=radius, fill=fill, outline=INK, width=2)


im = Image.new("RGBA", (128, 64), (0, 0, 0, 0))
d = ImageDraw.Draw(im)
box(d, 0, 0, 20, 56, (70, 130, 220, 255), 5)
d.rectangle([2, 14, 17, 19], fill=(240, 240, 250, 255))               # chest stripe
box(d, 24, 0, 14, 60, (60, 70, 90, 255), 4)
d.ellipse([44, 0, 71, 27], fill=(250, 205, 160, 255), outline=INK, width=2)
d.ellipse([60, 9, 65, 14], fill=INK)                                   # eye, facing right
box(d, 44, 32, 32, 10, (70, 130, 220, 255), 4)
box(d, 80, 0, 30, 8, (250, 205, 160, 255), 3)
d.ellipse([80, 16, 91, 27], fill=(250, 205, 160, 255), outline=INK, width=2)        # open hand
d.rounded_rectangle([96, 16, 107, 27], radius=2, fill=(230, 160, 120, 255), outline=INK, width=2)  # fist
im.save(os.path.join(OUT, "rig_parts.png"))
print("wrote rig_parts.png")
