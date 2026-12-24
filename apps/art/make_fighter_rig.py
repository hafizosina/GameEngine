#!/usr/bin/env python3
"""The fighter: a side-view humanoid (facing +x) with two arms, two legs and a sword, made to test
mixing — the legs walk or run while the upper body attacks and an additive flinch runs over both.

Run from the repo root (needs Inkscape and Pillow):  python3 apps/art/make_fighter_rig.py
Writes rig/fighter.json and textures/fighter_parts.png into the Anim Lab and the animation prototype
(each app only reads its own folder).

Legs are solved like the horse's (apps/animlab/tools/make_horse_rig.py): planted feet slide back at
ground speed and a two-bone IK gives the angles. The controller's walk / run states divide the
"speed" param (units / s) by that ground speed, so feet don't skate at any speed.

Engine space: y down, degrees clockwise (90 = straight down); keys are added to the setup pose.
"""
import json
import math
import os
import shutil
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from make_lab_art import (ROOT, BLUE, DARK, GOLD, LEATHER, RED, SKIN, WHITE, M, PART_OUTLINE, build_atlas,  # noqa: E402
                          compact_json, fill_rig, head_side, limb, sword)
from flatvec import smooth_path, squircle  # noqa: E402

APPS = [os.path.join(ROOT, 'apps/animlab'), os.path.join(ROOT, 'apps/animproto')]

# ── body plan (rig units) ───────────────────────────────────────────────────────────────────────
L1, L2, ANKLE = 21.0, 21.0, 5.0       # thigh, shin, ankle height above the sole
HIP_Y = -45.5                         # standing with the knees a little soft
TORSO, NECK = 30.0, 32.0
UP_ARM, LOW_ARM = 15.0, 14.0
LEGS = ('n', 'f')                     # near, far
FAR = '#9a9aa8'                       # far limbs are tinted darker
ARM_REST = {'n': (100.0, -20.0), 'f': (84.0, -20.0)}   # upper (90 = down along the torso), elbow


def smooth(x):
    return x * x * (3 - 2 * x)


def leg(hip_y, foot_x, foot_y, hip_rot=0.0):
    """Ankle over (foot_x, sole height foot_y) → (thigh world angle, knee)."""
    dx, dy = foot_x, foot_y - ANKLE - hip_y
    d = min(math.hypot(dx, dy), L1 + L2 - 1e-3)
    th = math.degrees(math.atan2(dy, dx))
    a = math.degrees(math.acos((L1 * L1 + d * d - L2 * L2) / (2 * L1 * d)))
    g = math.degrees(math.acos((L1 * L1 + L2 * L2 - d * d) / (2 * L1 * L2)))
    return th - a, 180.0 - g          # knee forward, shin folds back


SETUP = leg(HIP_Y, 0.0, 0.0)


# A pose: hips offset and lean, torso / head turn, arms (upper, elbow), legs: ('at', x, y, foot pitch)
# or ('fk', thigh relative to the hips, knee, foot relative to the shin).
def pose(hy=0.0, hx=0.0, hrot=0.0, torso=0.0, head=0.0, arm_n=ARM_REST['n'], arm_f=ARM_REST['f'], n=('at', 0, 0, 0), f=('at', 0, 0, 0)):
    return dict(hy=hy, hx=hx, hrot=hrot, torso=torso, head=head, arm={'n': arm_n, 'f': arm_f}, leg={'n': n, 'f': f})


def leg_keys(p, side):
    """Rotation keys (thigh, shin, foot), added to the setup pose."""
    s = p['leg'][side]
    if s[0] == 'fk':
        return s[1], s[2], s[3]
    up, knee = leg(HIP_Y + p['hy'], s[1] - p['hx'], s[2])
    foot = s[3] - (up + knee)         # world pitch s[3]
    return up - SETUP[0] - p['hrot'], knee - SETUP[1], foot + (SETUP[0] + SETUP[1])


def timelines(keyed):
    b = {'hips': {'translate': [], 'rotate': []}}
    names = ['torso', 'head'] + [f'{s}_{x}' for s in LEGS for x in ('upper_arm', 'lower_arm', 'thigh', 'shin', 'foot')]
    b.update({n: {'rotate': []} for n in names})
    for t, p in keyed:
        t = round(t, 4)
        v = {'torso': p['torso'], 'head': p['head']}
        for s in LEGS:
            v[f'{s}_upper_arm'] = p['arm'][s][0] - ARM_REST[s][0]
            v[f'{s}_lower_arm'] = p['arm'][s][1] - ARM_REST[s][1]
            v[f'{s}_thigh'], v[f'{s}_shin'], v[f'{s}_foot'] = leg_keys(p, s)
        b['hips']['translate'].append({'time': t, 'x': round(p['hx'], 3), 'y': round(p['hy'], 3)})
        b['hips']['rotate'].append({'time': t, 'value': round(p['hrot'], 3)})
        for n in names:
            b[n]['rotate'].append({'time': t, 'value': round(v[n], 3)})
    return b


HEEL, TOE = (-4.0, 5.0), (12.0, 5.0)   # sole corners in foot space


def sole_y(pitch):
    """Sole height that keeps the lower corner of a foot turned by `pitch` exactly on the ground."""
    w = math.radians(pitch)
    return ANKLE - max(c[0] * math.sin(w) + c[1] * math.cos(w) for c in (HEEL, TOE))


# ── gaits ───────────────────────────────────────────────────────────────────────────────────────
GAITS = {
    'walk': dict(duration=0.9, stride=52.0, duty=0.60, lift=5.0, lean=2.0, hips=lambda p: 1.2 - 1.0 * math.cos(4 * math.pi * (p - 0.05)),
                 arm=24.0, elbow=-22.0, kick=18.0),
    'run':  dict(duration=0.56, stride=106.0, duty=0.34, lift=15.0, lean=13.0, hips=lambda p: 4.0 - 2.6 * math.cos(4 * math.pi * (p - 0.42)),
                 arm=46.0, elbow=-82.0, kick=55.0),
}
for g in GAITS.values():
    g['speed'] = g['stride'] / g['duration']
KEYS = 24


def gait_pose(g, p):
    half = g['stride'] * g['duty'] / 2

    def foot(phase):                                     # phase 0 = heel strikes in front
        if phase < g['duty']:
            u = phase / g['duty']
            pitch = g['kick'] * 0.7 * smooth(max(0.0, (u - 0.75) / 0.25))   # heel peels off
            return ('at', half - g['stride'] * phase, sole_y(pitch), pitch)
        w = (phase - g['duty']) / (1 - g['duty'])
        pitch = g['kick'] * (0.7 * (1 - smooth(min(1.0, w / 0.8))) + 0.5 * math.sin(math.pi * min(1.0, w * 1.4)))
        y = sole_y(pitch) - g['lift'] * math.sin(math.pi * w)
        return ('at', -half + 2 * half * smooth(w), y, pitch)
    swing = math.cos(2 * math.pi * p)                    # near foot in front at p = 0 → near arm back
    return pose(hy=g['hips'](p), torso=g['lean'] + 1.5 * math.sin(4 * math.pi * p), head=-g['lean'] * 0.6,
                arm_n=(92 + g['arm'] * swing, g['elbow'] + 6 * swing), arm_f=(92 - g['arm'] * swing, g['elbow'] - 6 * swing),
                n=foot(p), f=foot((p + 0.5) % 1.0))


def gait(name):
    g = GAITS[name]
    return {'duration': g['duration'], 'bones': timelines([(g['duration'] * k / KEYS, gait_pose(g, k / KEYS)) for k in range(KEYS + 1)]),
            'events': [{'time': 0, 'name': 'footstep'}, {'time': g['duration'] / 2, 'name': 'footstep'}]}


# ── one-shots, eased between key poses and solved often enough that feet stay put ───────────────
def mix(a, b, k):
    if isinstance(a, dict):
        return {n: mix(a[n], b[n], k) for n in a}
    if isinstance(a, tuple):
        return tuple(mix(x, y, k) for x, y in zip(a, b))
    return a if isinstance(a, str) else a + (b - a) * k


def as_fk(p):
    q = dict(p)
    q['leg'] = {s: ('fk', *leg_keys(p, s)) for s in LEGS}
    return q


def sole_depth(p):
    """How far the deepest sole corner is below the ground (negative = above)."""
    worst = -1e9
    for s in LEGS:
        th, kn, ft = leg_keys(p, s)
        u = SETUP[0] + p['hrot'] + th
        k = u + SETUP[1] + kn
        w = math.radians(k - SETUP[0] - SETUP[1] + ft)
        y = HIP_Y + p['hy'] + L1 * math.sin(math.radians(u)) + L2 * math.sin(math.radians(k))
        worst = max(worst, *(y + c[0] * math.sin(w) + c[1] * math.cos(w) for c in (HEEL, TOE)))
    return worst


def grounded(p):
    """Lifts the hips when an eased pose would push a foot through the floor."""
    d = sole_depth(p)
    return p if d <= 0 else dict(as_fk(p), hy=p['hy'] - d)


def oneshot(keyed, events=None):
    out = []
    for (t0, a), (t1, b) in zip(keyed, keyed[1:]):
        if any(a['leg'][s][0] != b['leg'][s][0] for s in LEGS):
            a, b = as_fk(a), as_fk(b)
        n = max(1, round((t1 - t0) * 30))
        out += [(t0 + (t1 - t0) * i / n, mix(a, b, smooth(i / n))) for i in range(n)]
    out.append(keyed[-1])
    return {'duration': keyed[-1][0], 'bones': timelines([(t, grounded(p)) for t, p in out]), **({'events': events} if events else {})}


STAND_N, STAND_F = ('at', 5, 0, 0), ('at', -5, 0, 0)


def stand(**k):
    return pose(n=STAND_N, f=STAND_F, **k)


IDLE = [(t, stand(hy=0.7 + 0.7 * math.sin(math.pi * t), torso=1.2 * math.sin(math.pi * t), head=-1.0 * math.sin(math.pi * t),
                  arm_n=(100 + 2.5 * math.sin(math.pi * t), -24), arm_f=(84 - 2.5 * math.sin(math.pi * t), -24)))
        for t in [i * 0.25 for i in range(9)]]

# Lying on the back, head to the left: hips turned -88, legs stretched along the ground.
LIE = pose(hy=-HIP_Y - 10, hx=-14, hrot=-88, torso=-2, head=4, arm_n=(120, -30), arm_f=(60, -20),
           n=('fk', 6, -8, 14), f=('fk', -16, 28, 4))
FALL = [(0.0, stand()),
        (0.18, pose(hy=6, hx=-6, hrot=-26, torso=-10, head=18, arm_n=(20, -30), arm_f=(10, -40), n=('fk', -18, 24, 10), f=('fk', -4, 30, 10))),
        (0.42, LIE),
        (0.52, pose(hy=-HIP_Y - 11, hx=-15, hrot=-84, torso=-6, head=10, arm_n=(105, -40), arm_f=(48, -30), n=('fk', -2, 10, 20), f=('fk', -20, 40, 10))),
        (0.66, LIE)]
DOWN = [(t, dict(LIE, torso=-2 - 1.5 * math.sin(math.pi * t))) for t in [i * 0.25 for i in range(9)]]
GETUP = [(0.0, LIE),
         (0.30, pose(hy=-HIP_Y - 11, hx=-10, hrot=-20, torso=16, head=-4, arm_n=(130, -20), arm_f=(60, -50), n=('at', 16, 0, 0), f=('at', 8, 0, 0))),
         (0.60, pose(hy=17, hx=2, hrot=6, torso=28, head=-14, arm_n=(110, -40), arm_f=(80, -60), n=('at', 8, 0, 0), f=('at', -4, 0, 0))),
         (0.85, stand())]

HIT, HIT_WINDOW = 0.16, 0.09


def upper_only(anim, keep):
    anim['bones'] = {b: t for b, t in anim['bones'].items() if b in keep}
    return anim


def attack():
    """Upper body only: wind up over the shoulder, slash down and across, recover."""
    ks = [(0.0, stand(arm_n=(60, -60))),
          (0.09, stand(torso=-12, head=8, arm_n=(-62, -70), arm_f=(60, -60))),
          (HIT, stand(torso=6, head=-2, arm_n=(-10, -16), arm_f=(96, -40))),
          (0.24, stand(torso=20, head=-10, arm_n=(66, -2), arm_f=(124, -30))),
          (0.42, stand(torso=4, arm_n=(96, -24)))]
    return upper_only(oneshot(ks, [{'time': HIT, 'name': 'hit', 'float': HIT_WINDOW}]),
                      ('torso', 'head', 'n_upper_arm', 'n_lower_arm', 'f_upper_arm', 'f_lower_arm'))


def flinch():
    """Additive: only changes, so it adds to whatever is playing and ends at no change."""
    def r(*kv):
        return {'rotate': [{'time': t, 'value': v} for t, v in kv]}
    red = [{'time': 0, 'color': '#ff7070'}, {'time': 0.12, 'color': '#ff7070'}, {'time': 0.32, 'color': '#ffffff'}]
    slots = ['torso', 'head'] + [f'{s}_{x}' for s in LEGS for x in ('upper_arm', 'lower_arm', 'thigh', 'shin', 'foot')]
    return {'duration': 0.36,
            'bones': {'torso': r((0, 0), (0.06, -22), (0.36, 0)), 'head': r((0, 0), (0.08, -20), (0.36, 0)),
                      'n_upper_arm': r((0, 0), (0.08, 26), (0.36, 0)), 'f_upper_arm': r((0, 0), (0.08, -26), (0.36, 0)),
                      'hips': {'translate': [{'time': 0, 'x': 0, 'y': 0}, {'time': 0.06, 'x': -4, 'y': 0}, {'time': 0.36, 'x': 0, 'y': 0}]}},
            'slots': {n: {'color': red} for n in slots}}


# ── controller ──────────────────────────────────────────────────────────────────────────────────
def controller():
    def c(param, op=None, value=None):
        return {'param': param} if op is None else {'param': param, 'op': op, 'value': value}
    up, down = c('down', '==', False), c('down', '==', True)
    walk, run = c('speed', '>', 5), c('speed', '>', 110)
    stop, slow = c('speed', '<=', 5), c('speed', '<=', 100)
    return {
        'params': {'speed': {'type': 'float'}, 'attack': {'type': 'trigger'}, 'hurt': {'type': 'trigger'}, 'down': {'type': 'bool'}},
        'defaultMix': 0.15,
        'start': 'idle',
        'states': {'idle': {'animation': 'idle'},
                   'walk': {'animation': 'walk', 'speed': round(1 / GAITS['walk']['speed'], 6), 'speedParam': 'speed'},
                   'run': {'animation': 'run', 'speed': round(1 / GAITS['run']['speed'], 6), 'speedParam': 'speed'},
                   'fall': {'animation': 'fall', 'mode': 'hold'}, 'down': {'animation': 'down'},
                   'getup': {'animation': 'getup', 'mode': 'hold', 'interrupt': 'never'}},
        'transitions': [
            {'from': 'idle', 'to': 'fall', 'when': [down], 'priority': 10, 'mix': 0.08},
            {'from': 'walk', 'to': 'fall', 'when': [down], 'priority': 10, 'mix': 0.08},
            {'from': 'run', 'to': 'fall', 'when': [down], 'priority': 10, 'mix': 0.08},
            {'from': 'getup', 'to': 'fall', 'when': [down], 'priority': 10, 'force': True},
            {'from': 'fall', 'to': 'down', 'exitTime': 1},
            {'from': 'down', 'to': 'getup', 'when': [up], 'mix': 0.1},
            {'from': 'getup', 'to': 'idle', 'exitTime': 1},
            {'from': 'idle', 'to': 'run', 'when': [run]},
            {'from': 'idle', 'to': 'walk', 'when': [walk]},
            {'from': 'walk', 'to': 'run', 'when': [run], 'sync': True},
            {'from': 'run', 'to': 'idle', 'when': [stop], 'mix': 0.2},
            {'from': 'run', 'to': 'walk', 'when': [slow], 'sync': True},
            {'from': 'walk', 'to': 'idle', 'when': [stop], 'mix': 0.2}],
        'layers': [
            {'name': 'action', 'mask': 'upper', 'start': 'none',
             'states': {'none': {}, 'attack': {'animation': 'attack', 'mode': 'hold', 'interrupt': 'never'}},
             'transitions': [{'from': 'any', 'to': 'none', 'when': [down], 'force': True, 'priority': 10, 'mix': 0.08},
                             {'from': 'none', 'to': 'attack', 'when': [c('attack'), up], 'mix': 0.06},
                             {'from': 'attack', 'to': 'none', 'exitTime': 1, 'mix': 0.15}]},
            {'name': 'react', 'additive': True, 'start': 'none',
             'states': {'none': {}, 'flinch': {'animation': 'flinch', 'mode': 'hold'}},
             'transitions': [{'from': 'any', 'to': 'flinch', 'when': [c('hurt')], 'toSelf': True, 'mix': 0.03},
                             {'from': 'flinch', 'to': 'none', 'exitTime': 1, 'mix': 0}]}],
    }


# ── art: parts are drawn along their bone (+x), torso and head upright ──────────────────────────
def torso_art(colour, belt):
    def draw(s, W, H):
        d = smooth_path([(W * .16, H * .10), (W * .5, M), (W * .86, H * .10), (W - M, H * .36), (W * .84, H * .72), (W * .88, H - M),
                         (W * .16, H - M), (W * .14, H * .70), (M, H * .34)])
        cid = s.shape(d, colour, outline=PART_OUTLINE)
        s.patch(f'M0,{H * .78:.1f} L{W},{H * .78:.1f} L{W},{H * .89:.1f} L0,{H * .89:.1f} Z', belt, cid)
        s.outline(d, PART_OUTLINE)
    return draw


def foot_art(s, W, H):
    s.shape(smooth_path([(M, H * .30), (W * .34, M), (W * .62, H * .42), (W - M, H * .66), (W - M, H - M), (M, H - M)]), LEATHER, outline=PART_OUTLINE)


def fist_arm(s, W, H):
    s.shape(squircle(W * .42, H / 2, W * .42 - M, H * .40 - M * .3, k=5), SKIN, outline=PART_OUTLINE)
    s.shape(squircle(W - H * .5 - 1, H / 2, H * .5 - M * .8, H * .5 - M * .8, k=3.4), SKIN, outline=PART_OUTLINE)


def leg_art(s, W, H):
    """Thigh and shin as one straight trouser leg; the mesh bends it."""
    d = smooth_path([(M, H * .5), (W * .05, H * .12), (W * .28, M), (W * .60, H * .10), (W * .92, H * .12), (W - M, H * .24),
                     (W - M, H * .80), (W * .92, H * .90), (W * .60, H * .92), (W * .28, H - M), (W * .05, H * .88)])
    s.shape(d, DARK, outline=PART_OUTLINE)


def arm_art(colour):
    def draw(s, W, H):
        s.shape(squircle(W * .66, H / 2, W * .27, H * .36, k=5), SKIN, outline=PART_OUTLINE)
        s.shape(squircle(W - H * .5 - 1, H / 2, H * .5 - M * .8, H * .5 - M * .8, k=3.4), SKIN, outline=PART_OUTLINE)
        s.shape(squircle(W * .26, H / 2, W * .26 - M, H / 2 - M, k=5), colour, outline=PART_OUTLINE)
    return draw


# ── meshes (the "soft" skins): a grid over the picture, weighted to the bones it covers ──────────
def grid_mesh(part, us, vs, place, bones=None, weigh=None):
    """us, vs: grid lines over the picture (0..1); place(u, v) → slot bone space; weigh(x, y) → [bone, weight, ...]."""
    pts = [(u, v, *place(u, v)) for v in vs for u in us]
    n = len(us)
    tri = [i for r in range(len(vs) - 1) for c in range(n - 1)
           for i in (r * n + c, r * n + c + 1, (r + 1) * n + c + 1, (r + 1) * n + c + 1, (r + 1) * n + c, r * n + c)]
    m = {'type': 'mesh', 'texture': 'tex.fighter.parts', 'part': part, 'src': [0, 0, 1, 1],
         'vertices': [round(k, 3) for p in pts for k in p[2:]], 'uvs': [round(k, 4) for p in pts for k in p[:2]], 'triangles': tri}
    if bones:
        m |= {'bones': bones, 'weights': [weigh(p[2], p[3]) for p in pts]}
    return m


def blend(x, x0, x1):
    """Weights going from bone 0 (x <= x0) to bone 1 (x >= x1)."""
    k = round(smooth(min(1.0, max(0.0, (x - x0) / (x1 - x0)))), 4)
    return [0, 1] if k == 0 else [1, 1] if k == 1 else [0, round(1 - k, 4), 1, k]


def limb_mesh(part, upper, lower, joint, x0, w, h, soft):
    """A straight limb from x0 (in the upper bone's space); more columns where it bends."""
    xs = [x0, x0 + (joint - soft - x0) * .5] + [joint + soft * k / 3 for k in range(-3, 4)]
    xs += [joint + soft + (x0 + w - joint - soft) * k for k in (.5, 1)]
    return grid_mesh(part, [(x - x0) / w for x in xs], [0, .5, 1], lambda u, v: (x0 + u * w, (v - .5) * h),
                     [upper, {'name': lower, 'x': joint}], lambda x, y: blend(x, joint - soft, joint + soft))


def leg_mesh(s):
    return limb_mesh('leg', f'{s}_thigh', f'{s}_shin', L1, -4, 48, 12, 6.0)


def arm_mesh(s, part='arm'):
    return limb_mesh(part, f'{s}_upper_arm', f'{s}_lower_arm', UP_ARM, -3, 36, 10, 4.5)


def torso_mesh(part='torso'):
    """Upright picture on a bone pointing up. The belt stays with the hips, the chest with the torso."""
    return grid_mesh(part, [0, .25, .5, .75, 1], [k / 8 for k in range(9)], lambda u, v: (13 - (v - .5) * 36, (u - .5) * 22),
                     ['torso', 'hips'], lambda x, y: blend(-x, -14, 3))


EYE_U, EYE_V, EYE_R = .711, .509, .085       # the eye in head_side's picture
HEAD_US = [0, .18, .36, .5, EYE_U - EYE_R, EYE_U, EYE_U + EYE_R, 1]
HEAD_VS = [0, .12, .25, .38, EYE_V - EYE_R, EYE_V, EYE_V + EYE_R, .75, 1]


def head_mesh():
    return grid_mesh('head', HEAD_US, HEAD_VS, lambda u, v: (8 - (v - .5) * 24, 1 + (u - .5) * 24))


def face(shut=0.0, hair=0.0):
    """Deform offsets: `shut` 0..1 closes the eye, `hair` units throws the hair back."""
    out = []
    for v in HEAD_VS:
        for u in HEAD_US:
            x = y = 0.0
            if abs(u - EYE_U) < EYE_R * 1.1 and abs(v - EYE_V) < EYE_R * 1.1:
                x = (v - EYE_V) * 24 * .8 * shut       # up on the head is +x
            elif v < .3 and u < .55:
                y = -hair * (1 - v / .3)
            out += [round(x, 3), round(y, 3)]
    return {'offsets': out} if any(out) else {}


def face_keys(*kv):
    return {'head': {'deform': {'head': [{'time': t, **face(*f)} for t, *f in kv]}}}


def add_faces(anims):
    """Only the soft skins show these: a region has no vertices to move."""
    end = {n: a['duration'] for n, a in anims.items()}
    anims['idle']['slots'] = face_keys((0, 0), (1.3, 0), (1.37, 1), (1.43, 1), (1.52, 0))
    anims['fall']['slots'] = face_keys((0, 0), (.1, .5), (.4, .5, 1.5), (end['fall'], 1))
    anims['down']['slots'] = face_keys((0, 1))
    anims['getup']['slots'] = face_keys((0, 1), (.25, 0))
    anims['flinch']['slots'] |= face_keys((0, 0), (.05, 1, 2.5), (.2, 1, -1), (end['flinch'], 0))
    return anims


PARTS = {
    'leg': (48, 12, leg_art), 'arm': (36, 10, arm_art(BLUE)), 'arm_red': (36, 10, arm_art(RED)),
    'torso': (22, 36, torso_art(BLUE, WHITE)), 'torso_red': (22, 36, torso_art(RED, GOLD)), 'head': (24, 24, head_side),
    'upper_arm': (20, 9, lambda s, W, H: limb(s, W, H, BLUE)), 'upper_arm_red': (20, 9, lambda s, W, H: limb(s, W, H, RED)),
    'lower_arm': (21, 9, fist_arm),
    'thigh': (28, 12, lambda s, W, H: limb(s, W, H, DARK)), 'shin': (26, 10, lambda s, W, H: limb(s, W, H, DARK)),
    'foot': (18, 9, foot_art), 'sword': (36, 10, sword),
}


def build_rig():
    bones = [{'name': 'root'}, {'name': 'hips', 'parent': 'root', 'y': HIP_Y},
             {'name': 'torso', 'parent': 'hips', 'rotation': -90, 'length': TORSO},
             {'name': 'head', 'parent': 'torso', 'x': NECK, 'length': 16}]
    for s in ('f', 'n'):
        dx = 1.5 if s == 'f' else -1.5
        bones += [{'name': f'{s}_upper_arm', 'parent': 'torso', 'x': 26, 'y': -dx, 'rotation': ARM_REST[s][0] + 90, 'length': UP_ARM},
                  {'name': f'{s}_lower_arm', 'parent': f'{s}_upper_arm', 'x': UP_ARM, 'rotation': ARM_REST[s][1], 'length': LOW_ARM},
                  {'name': f'{s}_thigh', 'parent': 'hips', 'rotation': round(SETUP[0], 3), 'length': L1},
                  {'name': f'{s}_shin', 'parent': f'{s}_thigh', 'x': L1, 'rotation': round(SETUP[1], 3), 'length': L2},
                  {'name': f'{s}_foot', 'parent': f'{s}_shin', 'x': L2, 'rotation': round(-SETUP[0] - SETUP[1], 3), 'length': 8}]

    def slot(name, bone=None, far=False):
        o = {'name': name, 'bone': bone or name, 'attachment': name.split('_', 1)[-1]}
        return {**o, 'color': FAR} if far else o
    slots = [slot(f'f_{x}', far=True) for x in ('upper_arm', 'lower_arm', 'foot', 'shin', 'thigh')]
    slots += [slot(f'n_{x}') for x in ('foot', 'shin', 'thigh')] + [slot('torso'), slot('head'), slot('sword', 'n_lower_arm'), slot('n_lower_arm'), slot('n_upper_arm')]

    def att(part, x=0, y=0, rot=0):
        return {'texture': 'tex.fighter.parts', 'part': part, 'src': [0, 0, 1, 1], 'x': x, 'y': y, 'rotation': rot}
    a = {'torso': {'torso': att('torso', 13, 0, 90)}, 'head': {'head': att('head', 8, 1, 90)},
         'sword': {'sword': att('sword', LOW_ARM + 1.5, -11, -80)}}
    for s in LEGS:
        a |= {f'{s}_upper_arm': {'upper_arm': att('upper_arm', 7)}, f'{s}_lower_arm': {'lower_arm': att('lower_arm', 7.5)},
              f'{s}_thigh': {'thigh': att('thigh', 10)}, f'{s}_shin': {'shin': att('shin', 10)}, f'{s}_foot': {'foot': att('foot', 4, 1)}}
    red = {'torso': {'torso': att('torso_red', 13, 0, 90)}} | {f'{s}_upper_arm': {'upper_arm': att('upper_arm_red', 7)} for s in LEGS}
    # The same slots and animations with bending parts: the lower halves are hidden, the upper slot draws the whole limb.
    soft = {'torso': {'torso': torso_mesh()}, 'head': {'head': head_mesh()}}
    soft_red = {'torso': {'torso': torso_mesh('torso_red')}}
    for s in LEGS:
        soft |= {f'{s}_thigh': {'thigh': leg_mesh(s)}, f'{s}_shin': {'shin': None},
                 f'{s}_upper_arm': {'upper_arm': arm_mesh(s)}, f'{s}_lower_arm': {'lower_arm': None}}
        soft_red |= {f'{s}_upper_arm': {'upper_arm': arm_mesh(s, 'arm_red')}}
    return {
        'skeleton': {'version': 1, 'note': 'Fighter: legs and upper body animate separately (controller layers). Generated by apps/art/make_fighter_rig.py.'},
        'bones': bones, 'slots': slots,
        'skins': [{'name': 'default', 'attachments': a}, {'name': 'red', 'attachments': red},
                  {'name': 'soft', 'attachments': soft}, {'name': 'soft_red', 'attachments': soft_red}],
        'skinSets': {'soft': ['soft'], 'soft_red': ['soft', 'soft_red']},
        'masks': {'upper': {'bones': ['torso']}},
        'sockets': [{'name': 'blade', 'bone': 'n_lower_arm', 'x': LOW_ARM + 4, 'y': -26, 'rotation': -80}],
        'events': {'footstep': {}, 'hit': {'float': HIT_WINDOW}},
        'animations': add_faces({'idle': oneshot(IDLE), 'walk': gait('walk'), 'run': gait('run'), 'attack': attack(), 'flinch': flinch(),
                       'fall': oneshot(FALL), 'down': oneshot(DOWN), 'getup': oneshot(GETUP)}),
        'controllers': {'fighter': controller()},
    }


def check(rig):
    """Re-sample the keys as the engine does: how far does a planted sole sink or skate?"""
    def at(keys, t, f='value'):
        for a, b in zip(keys, keys[1:]):
            if t <= b['time']:
                k = (t - a['time']) / (b['time'] - a['time'])
                return a[f] + (b[f] - a[f]) * k
        return keys[-1][f]
    for name in ('idle', 'walk', 'run', 'fall', 'down', 'getup'):
        an, worst = rig['animations'][name], 0.0
        for i in range(int(an['duration'] * 240)):
            t, b = i / 240, an['bones']
            hy, hr = HIP_Y + at(b['hips']['translate'], t, 'y'), at(b['hips']['rotate'], t)
            for s in LEGS:
                u = SETUP[0] + hr + at(b[f'{s}_thigh']['rotate'], t)
                k = u + SETUP[1] + at(b[f'{s}_shin']['rotate'], t)
                w = math.radians(k - SETUP[0] - SETUP[1] + at(b[f'{s}_foot']['rotate'], t))
                y = hy + L1 * math.sin(math.radians(u)) + L2 * math.sin(math.radians(k))
                worst = max(worst, *(y + c[0] * math.sin(w) + c[1] * math.cos(w) for c in (HEEL, TOE)))
        print(f'  {name:6s} deepest sole below ground {worst:.2f} units')


def main():
    rig = build_rig()
    check(rig)
    print('ground speed: ' + ', '.join(f'{n} {g["speed"]:.1f}' for n, g in GAITS.items()) + ' units/s')
    first = os.path.join(APPS[0], 'config/rig/fighter.json')
    with open(first, 'w') as f:
        json.dump(rig, f)
    png = os.path.join(APPS[0], 'assets/textures/fighter_parts.png')
    with tempfile.TemporaryDirectory() as tmp:
        fill_rig(first, build_atlas(PARTS, png, tmp))
    for app in APPS[1:]:
        shutil.copy(first, os.path.join(app, 'config/rig/fighter.json'))
        shutil.copy(png, os.path.join(app, 'assets/textures/fighter_parts.png'))
    print('wrote fighter.json and fighter_parts.png for ' + ', '.join(os.path.basename(a) for a in APPS))


if __name__ == '__main__':
    main()
