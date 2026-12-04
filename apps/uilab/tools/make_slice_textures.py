#!/usr/bin/env python3
"""Generates the UI Lab nine-slice test textures (apps/uilab/assets/textures/).

Run from the repo root:  python3 apps/uilab/tools/make_slice_textures.py

slice_debug.png   48x48, border 16: red corners with a white dot (must stay round),
                  green edges with stripes along their stretch direction, blue centre.
panel_gold.png    96x96, border 32: dark panel, gold frame, diamond ornaments in the corners.
                  Drawn at 2x (use sliceScale 0.5).
button_*.png      64x64, border 24, 2x: rounded button, normal / pressed.
picture.png       160x100 landscape picture with an "UP" arrow: shows aspect ratio and cropping
                  (stretch / contain / cover / center).
tile_brick.png    32x32 brick pattern that repeats seamlessly (tile).
pill_h.png        96x32, caps 16 px left/right (three_slice_h); pill_v.png is the same turned.
coin.png          64x64 gold coin icon for rich text ([img=tex.icon.coin]).
"""
from PIL import Image, ImageDraw
import os

OUT = os.path.join(os.path.dirname(__file__), "..", "assets", "textures")
os.makedirs(OUT, exist_ok=True)

def debug():
    s, b = 48, 16
    im = Image.new("RGBA", (s, s))
    d = ImageDraw.Draw(im)
    d.rectangle([b, b, s - b - 1, s - b - 1], fill=(40, 90, 200, 255))          # centre
    for x0, y0 in [(0, 0), (s - b, 0), (0, s - b), (s - b, s - b)]:            # corners
        d.rectangle([x0, y0, x0 + b - 1, y0 + b - 1], fill=(200, 50, 50, 255))
        d.ellipse([x0 + 4, y0 + 4, x0 + b - 5, y0 + b - 5], fill=(255, 255, 255, 255))
    for x0, y0, horiz in [(b, 0, True), (b, s - b, True), (0, b, False), (s - b, b, False)]:
        d.rectangle([x0, y0, x0 + (s - 2*b if horiz else b) - 1, y0 + (b if horiz else s - 2*b) - 1],
                    fill=(50, 160, 70, 255))
        # dark tick across the middle of each edge: stretched = one wide tick, tiled = many
        if horiz: d.rectangle([x0 + (s - 2*b)//2 - 1, y0, x0 + (s - 2*b)//2, y0 + b - 1], fill=(20, 70, 30, 255))
        else:     d.rectangle([x0, y0 + (s - 2*b)//2 - 1, x0 + b - 1, y0 + (s - 2*b)//2], fill=(20, 70, 30, 255))
        for i in range(3, b, 5):   # stripes run along the stretch direction
            if horiz: d.line([x0, y0 + i, x0 + s - 2*b - 1, y0 + i], fill=(170, 230, 170, 255))
            else:     d.line([x0 + i, y0, x0 + i, y0 + s - 2*b - 1], fill=(170, 230, 170, 255))
    im.save(os.path.join(OUT, "slice_debug.png"))

def gold_panel():
    s, b = 96, 32
    im = Image.new("RGBA", (s, s))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle([2, 2, s - 3, s - 3], radius=18, fill=(28, 34, 52, 245))
    d.rounded_rectangle([2, 2, s - 3, s - 3], radius=18, outline=(214, 176, 90, 255), width=4)
    d.rounded_rectangle([10, 10, s - 11, s - 11], radius=12, outline=(214, 176, 90, 110), width=2)
    for cx, cy in [(14, 14), (s - 15, 14), (14, s - 15), (s - 15, s - 15)]:
        d.polygon([(cx, cy - 7), (cx + 7, cy), (cx, cy + 7), (cx - 7, cy)], fill=(240, 205, 120, 255))
    im.save(os.path.join(OUT, "panel_gold.png"))

def button(name, top, bottom, offset):
    s = 64
    im = Image.new("RGBA", (s, s))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle([2, 6, s - 3, s - 3], radius=16, fill=(10, 20, 40, 160))        # shadow
    y0 = 2 + offset
    for y in range(y0, s - 8 + offset):                                               # gradient
        t = (y - y0) / (s - 10)
        c = tuple(int(top[i] + (bottom[i] - top[i]) * t) for i in range(3)) + (255,)
        d.line([4, y, s - 5, y], fill=c)
    mask = Image.new("L", (s, s))
    ImageDraw.Draw(mask).rounded_rectangle([2, y0, s - 3, s - 9 + offset], radius=16, fill=255)
    base = Image.new("RGBA", (s, s))
    base.paste(im, (0, 0))
    out = Image.new("RGBA", (s, s))
    ImageDraw.Draw(out).rounded_rectangle([2, 6, s - 3, s - 3], radius=16, fill=(10, 20, 40, 160))
    out.paste(base, (0, 0), mask)
    ImageDraw.Draw(out).rounded_rectangle([2, y0, s - 3, s - 9 + offset], radius=16,
                                          outline=(255, 255, 255, 90), width=2)
    out.save(os.path.join(OUT, name))

def picture():
    w, h = 160, 100
    im = Image.new("RGBA", (w, h))
    d = ImageDraw.Draw(im)
    for y in range(h):                                                  # sky
        t = y / h
        d.line([0, y, w, y], fill=(int(90 + 120*t), int(150 + 60*t), 230, 255))
    d.ellipse([118, 10, 146, 38], fill=(255, 215, 90, 255))             # sun, top-right
    d.polygon([(0, 100), (45, 45), (85, 100)], fill=(60, 110, 80, 255))  # hills
    d.polygon([(50, 100), (105, 38), (160, 100)], fill=(40, 90, 65, 255))
    d.polygon([(80, 8), (92, 24), (84, 24), (84, 40), (76, 40), (76, 24), (68, 24)],
              fill=(255, 255, 255, 255))                                  # UP arrow
    d.rectangle([0, 0, w - 1, h - 1], outline=(255, 255, 255, 255), width=2)   # frame
    im.save(os.path.join(OUT, "picture.png"))

def brick():
    s = 32
    im = Image.new("RGBA", (s, s), (70, 40, 35, 255))                     # mortar
    d = ImageDraw.Draw(im)
    for row, y in enumerate((1, 17)):
        off = 0 if row == 0 else 16
        for x in (-32, 0, 32):
            d.rectangle([x + off + 1, y, x + off + 30, y + 13], fill=(178, 84, 60, 255))
            d.line([x + off + 2, y + 1, x + off + 29, y + 1], fill=(210, 120, 90, 255))
    im.save(os.path.join(OUT, "tile_brick.png"))

def pill():
    # Drawn at 4x and scaled down, so the round caps are anti-aliased.
    k, w, h = 4, 96, 32
    im = Image.new("RGBA", (w * k, h * k))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle([0, 0, w*k - 1, h*k - 1], radius=16*k - 1, fill=(230, 140, 40, 255))
    d.rounded_rectangle([3*k, 3*k, w*k - 3*k, (h // 2)*k], radius=12*k, fill=(250, 185, 90, 255))
    d.ellipse([6*k, 10*k, 14*k, 18*k], fill=(255, 255, 255, 255))             # cap markers
    d.ellipse([(w - 14)*k, 10*k, (w - 6)*k, 18*k], fill=(255, 255, 255, 255))
    im = im.resize((w, h), Image.LANCZOS)
    im.save(os.path.join(OUT, "pill_h.png"))
    im.transpose(Image.Transpose.ROTATE_90).save(os.path.join(OUT, "pill_v.png"))

def coin():
    k, s = 4, 64
    im = Image.new("RGBA", (s * k, s * k))
    d = ImageDraw.Draw(im)
    d.ellipse([2*k, 2*k, (s - 2)*k, (s - 2)*k], fill=(180, 120, 20, 255))
    d.ellipse([6*k, 6*k, (s - 6)*k, (s - 6)*k], fill=(250, 200, 60, 255))
    d.ellipse([14*k, 14*k, (s - 14)*k, (s - 14)*k], outline=(200, 140, 30, 255), width=3*k)
    d.ellipse([12*k, 10*k, 24*k, 20*k], fill=(255, 240, 170, 255))          # shine
    im.resize((s, s), Image.LANCZOS).save(os.path.join(OUT, "coin.png"))

debug()
coin()
gold_panel()
picture()
brick()
pill()
button("button_normal.png",  (110, 160, 240), (45, 95, 190), 0)
button("button_pressed.png", (40, 80, 160),   (30, 60, 130), 4)
print("written to", os.path.normpath(OUT))
