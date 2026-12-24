#!/usr/bin/env python3
"""All test-app art for the UI Lab and the Anim Lab, drawn as code in the flat vector style
(flatvec.py: flat fills, one ink outline, a lit copy shifted to the top-left for shading).

Run from the repo root (needs Inkscape on PATH and Pillow):
    python3 apps/art/make_lab_art.py [--sheet out.png]

Writes
  apps/animlab/assets/textures/{rig_parts,knight_parts,horse_parts,coin}.png   rig atlases + coin
  apps/uilab/assets/textures/*.png                                              UI test textures
and fills in the rig files' regions: every attachment with a "part" gets "src" (atlas pixels) and
"width" / "height" (rig units) from the packed atlas, so a redraw never needs a hand edit.

Rig parts are drawn at ATLAS_SCALE pixels per rig unit and packed into one atlas per rig. UI
textures keep their exact sizes and slice borders (the UI Lab checks them): they are drawn in
their own pixels, rendered at 4x and downscaled.
"""
import json
import math
import os
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from flatvec import (Svg, smooth_path, poly, star, oval, squircle, leaf, taper,  # noqa: E402
                     render_sized, INK)
from PIL import Image, ImageDraw  # noqa: E402

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
ANIM_TEX = os.path.join(ROOT, 'apps/animlab/assets/textures')
UI_TEX = os.path.join(ROOT, 'apps/uilab/assets/textures')
ANIM_RIG = os.path.join(ROOT, 'apps/animlab/config/rig')

ATLAS_SCALE = 4         # atlas pixels per rig unit
PART_OUTLINE = 3.4      # ink width in atlas pixels (≈ 0.85 rig units)
PART_LIGHT = (-3.5, -3.5)
PAD = 3                 # px between packed parts

# Palette (0..1 rgb): one set for every lab asset, light from the top-left.
SKIN = (0.96, 0.80, 0.64)
HAIR = (0.42, 0.27, 0.16)
BLUE = (0.30, 0.52, 0.84)
RED = (0.80, 0.27, 0.25)
GOLD = (0.95, 0.76, 0.28)
STEEL = (0.80, 0.83, 0.88)
DARK = (0.24, 0.27, 0.34)
LEATHER = (0.48, 0.32, 0.20)
WHITE = (0.95, 0.95, 0.97)
BAY = (0.66, 0.42, 0.24)
MANE = (0.20, 0.14, 0.11)
HOOF = (0.28, 0.25, 0.24)


def rect_path(x0, y0, x1, y1):
    return f'M{x0:.2f},{y0:.2f} L{x1:.2f},{y0:.2f} L{x1:.2f},{y1:.2f} L{x0:.2f},{y1:.2f} Z'


def line(x0, y0, x1, y1):
    return f'M{x0:.2f},{y0:.2f} L{x1:.2f},{y1:.2f}'


def dot(s, x, y, r, colour=INK):
    s.raw(f'<circle cx="{x:.2f}" cy="{y:.2f}" r="{r:.2f}" fill="{colour if isinstance(colour, str) else "#%02x%02x%02x" % tuple(int(255 * c) for c in colour)}"/>')


# ═════════════════════════════════════════════════════════════════ rig parts
# Each part: name -> (width, height in rig units, draw(svg, W, H) in atlas pixels). The drawing
# fills its canvas minus a small margin so the ink outline is never cut.

def part_canvas(w, h):
    return Svg(w * ATLAS_SCALE, h * ATLAS_SCALE, light=PART_LIGHT)


M = PART_OUTLINE * 0.6 + 1   # margin from the canvas edge


# ── Rig Lab stickman (upright parts: torso / legs / head are drawn standing) ───────────────

def torso(s, W, H, colour=BLUE, belt=WHITE):
    d = squircle(W / 2, H / 2, W / 2 - M, H / 2 - M, k=3.2)
    cid = s.shape(d, colour, outline=PART_OUTLINE,
                  lines=[line(W / 2, H * 0.08, W / 2, H * 0.62)], line_w=1.6)
    s.patch(rect_path(0, H * 0.58, W, H * 0.68), belt, cid)
    s.outline(d, PART_OUTLINE)


def legs(s, W, H):
    for cx in (W * 0.3, W * 0.7):
        s.shape(squircle(cx, H / 2, W * 0.2 - M * 0.3, H / 2 - M, k=4), DARK, outline=PART_OUTLINE)
    for cx in (W * 0.27, W * 0.73):   # shoes
        s.shape(squircle(cx, H - M - H * 0.05, W * 0.24 - M * 0.3, H * 0.05, k=3), LEATHER, outline=PART_OUTLINE)


def head_side(s, W, H, hair=HAIR):
    r = min(W, H) / 2 - M
    head = oval(W / 2, H / 2, r, r)
    s.shape(head, SKIN, outline=PART_OUTLINE)
    cap = smooth_path([(W / 2 - r, H / 2 - r * 0.05), (W / 2 - r * 0.85, H / 2 - r * 0.7), (W / 2 - r * 0.1, H / 2 - r * 1.02),
                       (W / 2 + r * 0.7, H / 2 - r * 0.78), (W / 2 + r * 0.35, H / 2 - r * 0.45), (W / 2 - r * 0.3, H / 2 - r * 0.35)])
    s.shape(cap, hair, outline=PART_OUTLINE * 0.8)
    dot(s, W / 2 + r * 0.45, H / 2 + r * 0.02, r * 0.14)
    s.lines([smooth_path([(W / 2 + r * 0.55, H / 2 + r * 0.45), (W / 2 + r * 0.8, H / 2 + r * 0.38)], closed=False)], width=1.6)


def limb(s, W, H, colour, cuff=None):
    d = squircle(W / 2, H / 2, W / 2 - M, H / 2 - M, k=5)
    cid = s.shape(d, colour, outline=PART_OUTLINE)
    if cuff:
        s.patch(rect_path(W * 0.82, 0, W, H), cuff, cid)
        s.outline(d, PART_OUTLINE)


def hand_open(s, W, H):
    r = min(W, H) / 2 - M
    s.shape(oval(W / 2, H / 2, r, r * 0.9), SKIN, outline=PART_OUTLINE)
    s.shape(leaf(W / 2 + r * 0.2, H / 2 - r * 0.4, r * 0.9, r * 0.25, 40), SKIN, outline=PART_OUTLINE * 0.7)


def hand_fist(s, W, H):
    r = min(W, H) / 2 - M
    s.shape(squircle(W / 2, H / 2, r, r * 0.85, k=4.5), (0.90, 0.64, 0.48), outline=PART_OUTLINE,
            lines=[line(W / 2 + r * 0.2, H / 2 - r * 0.5, W / 2 + r * 0.2, H / 2 + r * 0.5)], line_w=1.4)


STICKMAN = {
    'torso':    (20, 56, torso),
    'legs':     (14, 60, legs),
    'head':     (28, 28, head_side),
    'upperArm': (32, 10, lambda s, W, H: limb(s, W, H, BLUE)),
    'forearm':  (30, 8, lambda s, W, H: limb(s, W, H, SKIN)),
    'open':     (12, 12, hand_open),
    'fist':     (12, 12, hand_fist),
}


# ── Controller Lab knight ──────────────────────────────────────────────────────────────

def head_front(s, W, H):
    r = min(W, H) / 2 - M
    s.shape(oval(W / 2, H / 2, r, r), SKIN, outline=PART_OUTLINE)
    fringe = smooth_path([(W / 2 - r, H / 2 - r * 0.1), (W / 2 - r * 0.8, H / 2 - r * 0.75), (W / 2, H / 2 - r * 1.03),
                          (W / 2 + r * 0.8, H / 2 - r * 0.75), (W / 2 + r, H / 2 - r * 0.1), (W / 2, H / 2 - r * 0.45)])
    s.shape(fringe, HAIR, outline=PART_OUTLINE * 0.8)
    for x in (W / 2 - r * 0.38, W / 2 + r * 0.38):
        dot(s, x, H / 2 + r * 0.05, r * 0.13)
    s.lines([smooth_path([(W / 2 - r * 0.25, H / 2 + r * 0.48), (W / 2, H / 2 + r * 0.58), (W / 2 + r * 0.25, H / 2 + r * 0.48)],
                         closed=False)], width=1.6)


def head_back(s, W, H):
    r = min(W, H) / 2 - M
    s.shape(oval(W / 2, H / 2, r, r), HAIR, outline=PART_OUTLINE,
            lines=[smooth_path([(W / 2 + dx, H / 2 - r * 0.9), (W / 2 + dx * 1.3, H / 2), (W / 2 + dx, H / 2 + r * 0.85)], closed=False)
                   for dx in (-r * 0.45, 0, r * 0.45)], line_w=1.4)


def hat(s, W, H):
    brim = squircle(W / 2, H * 0.78, W / 2 - M, H * 0.14, k=4)
    cone = smooth_path([(W * 0.18, H * 0.8), (W * 0.36, H * 0.32), (W / 2, M), (W * 0.64, H * 0.32), (W * 0.82, H * 0.8)])
    s.shape(cone, STEEL, outline=PART_OUTLINE, lines=[line(W / 2, M + 4, W / 2, H * 0.75)], line_w=1.5)
    s.shape(brim, (0.62, 0.64, 0.70), outline=PART_OUTLINE)
    dot(s, W / 2, M + 2, 3.0, GOLD)


def sword(s, W, H):
    blade = poly([(W * 0.30, H * 0.30), (W - M - 6, H * 0.30), (W - M, H / 2), (W - M - 6, H * 0.70), (W * 0.30, H * 0.70)])
    s.shape(blade, STEEL, outline=PART_OUTLINE, lines=[line(W * 0.33, H / 2, W - M - 8, H / 2)], line_w=1.4)
    s.shape(squircle(W * 0.27, H / 2, W * 0.03, H / 2 - M, k=5), GOLD, outline=PART_OUTLINE)       # guard
    s.shape(squircle(W * 0.14, H / 2, W * 0.10, H * 0.17, k=4), LEATHER, outline=PART_OUTLINE)     # grip
    s.shape(oval(M + 4, H / 2, 4.5, 4.5), GOLD, outline=PART_OUTLINE * 0.8)                        # pommel


KNIGHT = {
    'body_blue':  (24, 40, lambda s, W, H: torso(s, W, H, BLUE, WHITE)),
    'body_red':   (24, 40, lambda s, W, H: torso(s, W, H, RED, GOLD)),
    'head_side':  (28, 28, head_side),
    'head_front': (28, 28, head_front),
    'head_back':  (28, 28, head_back),
    'hat':        (32, 16, hat),
    'arm':        (24, 8, lambda s, W, H: limb(s, W, H, BLUE, SKIN)),
    'hand':       (10, 10, hand_open),
    'sword':      (36, 10, sword),
    'legs':       (20, 30, legs),
}


# ── Horse (side view, facing +x; every part drawn along its bone: +x = bone direction) ──

def horse_body(s, W, H):
    pts = [(M + W * 0.02, H * 0.42), (W * 0.08, H * 0.16), (W * 0.30, H * 0.10), (W * 0.55, H * 0.18), (W * 0.80, H * 0.10),
           (W - M, H * 0.32), (W * 0.97, H * 0.62), (W * 0.80, H * 0.80), (W * 0.50, H - M), (W * 0.22, H * 0.84),
           (W * 0.06, H * 0.74)]
    d = smooth_path(pts)
    cid = s.shape(d, BAY, outline=PART_OUTLINE,
                  lines=[smooth_path([(W * 0.22, H * 0.25), (W * 0.18, H * 0.55), (W * 0.24, H * 0.78)], closed=False),
                         smooth_path([(W * 0.78, H * 0.22), (W * 0.84, H * 0.5), (W * 0.78, H * 0.74)], closed=False)],
                  line_w=1.6, line_opacity=0.5)
    s.patch(oval(W * 0.5, H * 0.95, W * 0.32, H * 0.14), (0.78, 0.56, 0.36), cid)   # lighter belly
    s.outline(d, PART_OUTLINE)


def horse_neck(s, W, H):
    # bone runs left → right (withers → poll); -y (top of the canvas) is the mane side
    neck = smooth_path([(M, H * 0.18), (W * 0.5, H * 0.22), (W - M, H * 0.30), (W - M, H * 0.72), (W * 0.5, H * 0.82),
                        (M, H - M)])
    s.shape(neck, BAY, outline=PART_OUTLINE,
            lines=[smooth_path([(W * 0.15, H * 0.7), (W * 0.6, H * 0.62), (W * 0.9, H * 0.55)], closed=False)], line_opacity=0.5)
    mane = smooth_path([(M, H * 0.30), (W * 0.15, M), (W * 0.35, H * 0.10), (W * 0.55, M + 1), (W * 0.75, H * 0.12),
                        (W - M, H * 0.20), (W - M - 2, H * 0.36), (W * 0.5, H * 0.32)])
    s.shape(mane, MANE, outline=PART_OUTLINE,
            lines=[line(W * x, H * 0.12, W * (x - 0.05), H * 0.3) for x in (0.25, 0.45, 0.65, 0.85)], line_w=1.3)


def horse_head(s, W, H):
    # bone from poll (left) to muzzle (right); ears on top (-y)
    for x, a in ((W * 0.14, -25), (W * 0.24, -10)):
        s.shape(leaf(x, H * 0.34, H * 0.36, W * 0.04, a), BAY, outline=PART_OUTLINE)
    head = smooth_path([(M, H * 0.40), (W * 0.20, H * 0.22), (W * 0.55, H * 0.30), (W * 0.86, H * 0.42), (W - M, H * 0.62),
                        (W * 0.93, H * 0.86), (W * 0.70, H * 0.84), (W * 0.40, H * 0.80), (W * 0.12, H - M)])
    cid = s.shape(head, BAY, outline=PART_OUTLINE)
    s.patch(oval(W * 0.90, H * 0.66, W * 0.12, H * 0.22), (0.38, 0.27, 0.20), cid)    # dark muzzle
    s.patch(leaf(W * 0.38, H * 0.30, W * 0.42, H * 0.06, 95), WHITE, cid)             # blaze
    s.outline(head, PART_OUTLINE)
    dot(s, W * 0.30, H * 0.46, H * 0.07)
    dot(s, W * 0.92, H * 0.60, H * 0.035)                                            # nostril
    s.shape(taper([(M + 2, H * 0.35), (W * 0.10, H * 0.30), (W * 0.22, H * 0.40)], H * 0.12, 0.3), MANE,
            outline=PART_OUTLINE * 0.8)                                                # forelock


def horse_tail(s, W, H):
    # bone from the dock (left) out; the tail falls toward the canvas top, which is "down" once the
    # bone points back-and-down from the croup
    t = taper([(M + 2, H * 0.62), (W * 0.35, H * 0.68), (W * 0.65, H * 0.45), (W - M - 2, H * 0.36)], H * 0.30, 0.25)
    s.shape(t, MANE, outline=PART_OUTLINE,
            lines=[smooth_path([(W * 0.2, H * 0.68 - k), (W * 0.55, H * 0.58 - k), (W * 0.85, H * 0.40 - k * 0.5)], closed=False)
                   for k in (-3, 3, 9)], line_w=1.3)


def horse_upper(s, W, H):
    # thigh / forearm along the bone: wide at the body end (left), narrower at the knee
    d = smooth_path([(M, H * 0.12), (W * 0.45, H * 0.18), (W - M, H * 0.30), (W - M, H * 0.70), (W * 0.45, H * 0.85),
                     (M, H - M)])
    s.shape(d, BAY, outline=PART_OUTLINE)


def horse_lower(s, W, H):
    # cannon + fetlock + hoof at the far end (right); the hoof's sole is the canvas' right edge
    hoof_x = W * 0.78
    s.shape(squircle(W * 0.42, H / 2, W * 0.40, H * 0.30, k=6), BAY, outline=PART_OUTLINE)
    s.shape(oval(W * 0.74, H / 2, W * 0.08, H * 0.36), (0.38, 0.27, 0.20), outline=PART_OUTLINE)   # fetlock
    hoof = poly([(hoof_x, H * 0.14 + 1), (W - M, H * 0.06 + 1), (W - M, H - M), (hoof_x, H * 0.86 - 1)])
    s.shape(hoof, HOOF, outline=PART_OUTLINE)


HORSE = {
    'body':  (100, 40, horse_body),
    'neck':  (44, 24, horse_neck),
    'head':  (40, 22, horse_head),
    'tail':  (36, 18, horse_tail),
    'upper': (34, 18, horse_upper),
    'lower': (34, 10, horse_lower),
}


# ═════════════════════════════════════════════════════════════════ atlas packing

def build_atlas(parts, out_png, tmp):
    jobs, sizes = [], {}
    for name, (w, h, draw) in parts.items():
        s = part_canvas(w, h)
        draw(s, w * ATLAS_SCALE, h * ATLAS_SCALE)
        svg = s.write(os.path.join(tmp, f'{os.path.basename(out_png)}_{name}.svg'))
        png = svg[:-4] + '.png'
        jobs.append((svg, png, w * ATLAS_SCALE, h * ATLAS_SCALE))
        sizes[name] = (w, h, png)
    render_sized(jobs)
    # shelf packing, tallest first
    order = sorted(parts, key=lambda n: -parts[n][1])
    width = 512 if max(parts[n][0] for n in parts) * ATLAS_SCALE <= 512 - 2 * PAD else 1024
    x = y = PAD
    shelf = 0
    regions = {}
    for n in order:
        w, h = parts[n][0] * ATLAS_SCALE, parts[n][1] * ATLAS_SCALE
        if x + w + PAD > width:
            x, y, shelf = PAD, y + shelf + PAD, 0
        regions[n] = (x, y, w, h)
        x += w + PAD
        shelf = max(shelf, h)
    height = 1
    while height < y + shelf + PAD:
        height *= 2
    atlas = Image.new('RGBA', (width, height), (0, 0, 0, 0))
    for n, (x, y, w, h) in regions.items():
        atlas.paste(Image.open(sizes[n][2]).convert('RGBA'), (x, y))
    atlas.save(out_png)
    return {n: (regions[n], parts[n][0], parts[n][1]) for n in regions}


def fill_rig(rig_file, regions):
    """Every attachment with "part" gets "src" + "width" / "height" from the atlas."""
    with open(rig_file) as f:
        rig = json.load(f)
    missing = []

    def visit(o):
        if isinstance(o, dict):
            if 'part' in o and 'texture' in o:
                p = o['part']
                if p not in regions:
                    missing.append(p)
                else:
                    (x, y, w, h), uw, uh = regions[p]
                    o['src'] = [x, y, w, h]
                    if o.get('type') != 'mesh':      # a mesh carries its own vertices
                        o['width'], o['height'] = uw, uh
            for v in o.values():
                visit(v)
        elif isinstance(o, list):
            for v in o:
                visit(v)
    visit(rig)
    if missing:
        raise SystemExit(f'{rig_file}: unknown parts {missing}')
    with open(rig_file, 'w') as f:
        f.write(compact_json(rig) + '\n')


def compact_json(o, ind=0):
    """JSON with small objects / number lists on one line (rig files stay readable)."""
    flat = json.dumps(o)
    if len(flat) <= 110 or not isinstance(o, (dict, list)):
        return flat
    if isinstance(o, list) and all(isinstance(v, (int, float)) or (isinstance(v, list) and all(isinstance(x, (int, float)) for x in v)) for v in o):
        return flat                          # mesh data: vertices, triangles, weights
    pad = '  ' * (ind + 1)
    if isinstance(o, dict):
        inner = (',\n').join(f'{pad}{json.dumps(k)}: {compact_json(v, ind + 1)}' for k, v in o.items())
        return '{\n' + inner + '\n' + '  ' * ind + '}'
    inner = (',\n').join(pad + compact_json(v, ind + 1) for v in o)
    return '[\n' + inner + '\n' + '  ' * ind + ']'


# ═════════════════════════════════════════════════════════════════ UI Lab textures
# Exact sizes and slice borders: the UI Lab measures them (TextureFillTest, selftest).

def ui_slice_debug(s, W, H):
    """48x48, border 16: red corners with a round white dot, green edges with one dark tick along
    their stretch direction, blue centre (fill semantics unchanged; flat style)."""
    b = 16
    s.shape(rect_path(b, b, W - b, H - b), (0.30, 0.50, 0.86), outline=1.2)
    for x0, y0, x1, y1, tick in ((b, 0, W - b, b, line(W / 2, 4, W / 2, b - 4)),
                                 (b, H - b, W - b, H, line(W / 2, H - b + 4, W / 2, H - 4)),
                                 (0, b, b, H - b, line(4, H / 2, b - 4, H / 2)),
                                 (W - b, b, W, H - b, line(W - b + 4, H / 2, W - 4, H / 2))):
        s.shape(rect_path(x0, y0, x1, y1), (0.34, 0.70, 0.36), outline=1.2, lines=[tick], line_w=2.0, line_opacity=0.9)
    for cx, cy in ((b / 2, b / 2), (W - b / 2, b / 2), (b / 2, H - b / 2), (W - b / 2, H - b / 2)):
        s.shape(rect_path(cx - b / 2, cy - b / 2, cx + b / 2, cy + b / 2), (0.86, 0.30, 0.28), outline=1.2)
        s.shape(oval(cx, cy, 4, 4), WHITE, outline=1.0)


def ui_gold_panel(s, W, H):
    """96x96, border 32 (2x art): dark panel, gold frame, diamond ornaments in the corners."""
    s.shape(squircle(W / 2, H / 2, W / 2 - 2, H / 2 - 2, k=10), GOLD, outline=2.4)
    s.shape(squircle(W / 2, H / 2, W / 2 - 11, H / 2 - 11, k=12), (0.17, 0.18, 0.24), outline=2.0)
    for cx, cy in ((14, 14), (W - 14, 14), (14, H - 14), (W - 14, H - 14)):
        s.shape(poly([(cx, cy - 8), (cx + 8, cy), (cx, cy + 8), (cx - 8, cy)]), (0.98, 0.88, 0.50), outline=1.8)
    s.lines([rect_path(7, 7, W - 7, H - 7)], width=1.0, opacity=0.45)


def ui_button(pressed):
    def draw(s, W, H):
        top = (0.36, 0.58, 0.92) if not pressed else (0.24, 0.42, 0.74)
        off = 0 if not pressed else 3
        s.shape(squircle(W / 2, H / 2 + 3, W / 2 - 3, H / 2 - 5, k=6), (0.16, 0.26, 0.48), outline=2.2)     # base
        s.shape(squircle(W / 2, H / 2 - 1 + off, W / 2 - 3, H / 2 - 7, k=6), top, outline=2.2)
    return draw


def ui_picture(s, W, H):
    """160x100 landscape: sky, sun, hills, an UP arrow — aspect ratio and cropping are obvious."""
    s.shape(rect_path(0, 0, W, H), (0.55, 0.78, 0.95), outline=0)
    s.shape(oval(W * 0.80, H * 0.24, 11, 11), GOLD, outline=1.6)
    s.cluster([oval(W * 0.25, H * 0.95, W * 0.38, H * 0.38), oval(W * 0.75, H, W * 0.42, H * 0.30)], (0.42, 0.68, 0.34),
              outline=1.6, inner=0)
    s.shape(poly([(W * 0.5, H * 0.12), (W * 0.62, H * 0.36), (W * 0.54, H * 0.36), (W * 0.54, H * 0.62), (W * 0.46, H * 0.62),
                  (W * 0.46, H * 0.36), (W * 0.38, H * 0.36)]), RED, outline=1.8)
    s.outline(rect_path(1, 1, W - 1, H - 1), 2.0)


def ui_brick(s, W, H):
    """32x32 tile that repeats seamlessly: bricks are drawn across the edges at ±W offsets."""
    s.shape(rect_path(0, 0, W, H), (0.58, 0.56, 0.54), outline=0)
    rows = [(0, 0), (H / 2, W / 4)]   # running bond: every other row shifted half a brick
    for y0, shift in rows:
        for x0 in (-W, 0, W):
            for bx in (0, W / 2):
                x = x0 + bx + shift
                d = rect_path(x + 1, y0 + 1, x + W / 2 - 1, y0 + H / 2 - 1)
                s.shape(d, (0.72, 0.38, 0.28), outline=1.1, light=(-0.8, -0.8))


def ui_pill(s, W, H):
    """96x32, caps 16 px (three-slice H)."""
    r = H / 2 - 2
    d = (f'M{2 + r:.2f},2 L{W - 2 - r:.2f},2 A{r:.2f},{r:.2f} 0 0 1 {W - 2 - r:.2f},{H - 2:.2f} '
         f'L{2 + r:.2f},{H - 2:.2f} A{r:.2f},{r:.2f} 0 0 1 {2 + r:.2f},2 Z')
    s.shape(d, (0.38, 0.74, 0.48), outline=2.2, lines=[line(2 + r, H * 0.3, W - 2 - r, H * 0.3)], line_w=1.2, line_opacity=0.35)


def coin(s, W, H):
    r = W / 2 - 3
    s.shape(oval(W / 2, H / 2, r, r), GOLD, outline=2.6)
    s.shape(oval(W / 2, H / 2, r * 0.72, r * 0.72), (0.88, 0.66, 0.20), outline=1.4)
    s.shape(star(W / 2, H / 2, r * 0.46, r * 0.2, 5), (1.0, 0.90, 0.52), outline=1.4)


UI = [  # (file, width, height, draw)
    ('slice_debug.png', 48, 48, ui_slice_debug),
    ('panel_gold.png', 96, 96, ui_gold_panel),
    ('button_normal.png', 64, 64, ui_button(False)),
    ('button_pressed.png', 64, 64, ui_button(True)),
    ('picture.png', 160, 100, ui_picture),
    ('tile_brick.png', 32, 32, ui_brick),
    ('pill_h.png', 96, 32, ui_pill),
    ('coin.png', 64, 64, coin),
]
UI_RENDER = 4   # render at 4x, Lanczos down


def build_ui(tmp):
    jobs = []
    for name, w, h, draw in UI:
        s = Svg(w, h)
        draw(s, w, h)
        svg = s.write(os.path.join(tmp, 'ui_' + name[:-4] + '.svg'))
        jobs.append((svg, svg[:-4] + '.png', w * UI_RENDER, h * UI_RENDER))
    render_sized(jobs)
    out = []
    for (name, w, h, _), (_, png, _, _) in zip(UI, jobs):
        im = Image.open(png).convert('RGBA').resize((w, h), Image.LANCZOS)
        im.save(os.path.join(UI_TEX, name))
        out.append(os.path.join(UI_TEX, name))
        if name == 'pill_h.png':
            v = im.transpose(Image.Transpose.ROTATE_90)
            v.save(os.path.join(UI_TEX, 'pill_v.png'))
            out.append(os.path.join(UI_TEX, 'pill_v.png'))
        if name == 'coin.png':
            im.save(os.path.join(ANIM_TEX, 'coin.png'))   # Effects Lab: same coin
            out.append(os.path.join(ANIM_TEX, 'coin.png'))
    return out


# ═════════════════════════════════════════════════════════════════ review sheet

def review_sheet(images, out):
    ims = [(os.path.relpath(p, ROOT), Image.open(p).convert('RGBA')) for p in images]
    cols, cell = 4, 300
    rows = (len(ims) + cols - 1) // cols
    sheet = Image.new('RGBA', (cols * cell, rows * (cell + 24)), (52, 56, 68, 255))
    d = ImageDraw.Draw(sheet)
    for i, (name, im) in enumerate(ims):
        k = min((cell - 20) / im.width, (cell - 20) / im.height, 4)
        t = im.resize((max(1, int(im.width * k)), max(1, int(im.height * k))), Image.NEAREST if k > 1 else Image.LANCZOS)
        x, y = (i % cols) * cell, (i // cols) * (cell + 24)
        sheet.alpha_composite(t, (x + (cell - t.width) // 2, y + (cell - t.height) // 2))
        d.text((x + 6, y + cell + 4), name.replace('apps/', ''), fill=(230, 230, 230, 255))
    sheet.save(out)
    return out


def write_header(lines):
    out = os.path.join(ROOT, 'apps/animlab/src/LabAtlas.hpp')
    with open(out, 'w') as f:
        f.write('#pragma once\n// GENERATED by apps/art/make_lab_art.py: atlas regions (pixels) of the Anim Lab rigs.\n'
                '// Do not edit; re-run the script after changing a part.\n#include "utils/Math2D.hpp"\n\n'
                'namespace Zhenzhu::LabAtlas {\n\n'
                f'constexpr float kPixelsPerUnit = {ATLAS_SCALE}.f;\n\n' + '\n'.join(lines) + '\n\n} // namespace Zhenzhu::LabAtlas\n')


def main():
    sheet_out = sys.argv[sys.argv.index('--sheet') + 1] if '--sheet' in sys.argv else None
    with tempfile.TemporaryDirectory() as tmp:
        made, header = [], []
        for rig, atlas, parts in (('stickman.json', 'rig_parts.png', STICKMAN), ('knight.json', 'knight_parts.png', KNIGHT),
                                  ('horse.json', 'horse_parts.png', HORSE)):
            png = os.path.join(ANIM_TEX, atlas)
            regions = build_atlas(parts, png, tmp)
            fill_rig(os.path.join(ANIM_RIG, rig), regions)
            made.append(png)
            prefix = atlas.split('_')[0].replace('rig', 'stickman')
            header.append(f'// {atlas}')
            for name in sorted(regions):
                (x, y, w, h), uw, uh = regions[name]
                header.append(f'constexpr Rect {prefix}_{name} = {{ {x}.f, {y}.f, {w}.f, {h}.f }};   // {uw} x {uh} units')
        write_header(header)
        made += build_ui(tmp)
    for p in made:
        print('wrote', os.path.relpath(p, ROOT))
    if sheet_out:
        print('sheet', review_sheet(made, sheet_out))


if __name__ == '__main__':
    main()
