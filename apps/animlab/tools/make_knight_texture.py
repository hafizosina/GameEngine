#!/usr/bin/env python3
"""Generates the Controller Lab figure's part atlas (apps/animlab/assets/textures/knight_parts.png).

Run from the repo root:  python3 apps/animlab/tools/make_knight_texture.py

128x128, flat colours with thick dark outlines. Regions (x, y, w, h) — must match
apps/animlab/config/rig/knight.json:
  body_blue   (0, 0, 24, 40)     default outfit
  body_red    (26, 0, 24, 40)    "red" skin
  head_side   (52, 0, 28, 28)    one eye on the right (side facing)
  head_front  (82, 0, 28, 28)    two eyes (front facing)
  head_back   (0, 44, 28, 28)    hair, no face (back facing)
  hat         (30, 44, 32, 16)   "hat" skin
  arm         (64, 44, 24, 8)
  hand        (64, 56, 10, 10)
  sword       (90, 44, 36, 10)   socket follower sprite (hilt on the left)
  legs        (0, 76, 20, 30)
"""
from PIL import Image, ImageDraw
import os

OUT = os.path.join(os.path.dirname(__file__), "..", "assets", "textures")
os.makedirs(OUT, exist_ok=True)

INK  = (30, 28, 40, 255)
SKIN = (250, 205, 160, 255)


def box(d, x, y, w, h, fill, radius=3):
    d.rounded_rectangle([x, y, x + w - 1, y + h - 1], radius=radius, fill=fill, outline=INK, width=2)


im = Image.new("RGBA", (128, 128), (0, 0, 0, 0))
d = ImageDraw.Draw(im)
box(d, 0, 0, 24, 40, (70, 130, 220, 255), 6)                            # body_blue
d.rectangle([3, 16, 20, 20], fill=(240, 240, 250, 255))                # belt
box(d, 26, 0, 24, 40, (210, 70, 70, 255), 6)                           # body_red
d.rectangle([29, 16, 46, 20], fill=(250, 210, 90, 255))                # gold belt
d.ellipse([52, 0, 79, 27], fill=SKIN, outline=INK, width=2)            # head_side
d.ellipse([70, 10, 75, 15], fill=INK)
d.ellipse([82, 0, 109, 27], fill=SKIN, outline=INK, width=2)           # head_front
d.ellipse([88, 10, 93, 15], fill=INK)
d.ellipse([98, 10, 103, 15], fill=INK)
d.ellipse([0, 44, 27, 71], fill=(120, 80, 50, 255), outline=INK, width=2)   # head_back (hair)
d.polygon([(32, 58), (46, 44), (60, 58)], fill=(150, 150, 165, 255), outline=INK)  # hat
d.rectangle([30, 56, 61, 59], fill=(110, 110, 125, 255), outline=INK)
box(d, 64, 44, 24, 8, (70, 130, 220, 255), 3)                          # arm
d.ellipse([64, 56, 73, 65], fill=SKIN, outline=INK, width=2)           # hand
box(d, 90, 47, 8, 4, (120, 80, 50, 255), 1)                            # sword: hilt
d.rectangle([97, 44, 99, 53], fill=(200, 170, 60, 255), outline=INK)   #        guard
d.polygon([(100, 46), (123, 46), (125, 48), (123, 51), (100, 51)], fill=(215, 220, 230, 255), outline=INK)
box(d, 0, 76, 20, 30, (60, 70, 90, 255), 4)                            # legs
im.save(os.path.join(OUT, "knight_parts.png"))
print("wrote knight_parts.png")
