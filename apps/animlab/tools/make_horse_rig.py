#!/usr/bin/env python3
"""Writes apps/animlab/config/rig/horse.json: a side-view horse (facing +x) that stands, walks,
gallops and jumps; a jump lands cleanly, or (a bad landing) stumbles, struggles, falls down, lies
there and gets up again.

Run from the repo root:  python3 apps/animlab/tools/make_horse_rig.py
(the atlas regions are kept from the current file; after changing the parts run
python3 apps/art/make_lab_art.py, which redraws horse_parts.png and refills them).

How the legs are made: a gait is data (cycle time, stride, when each hoof lands, how long it stays
down, how high it lifts). For every key the script places each hoof (planted hooves slide back at
ground speed, so they never skate; swinging hooves follow an arc) and solves the two-bone leg with
IK, front knees bending forward and hocks backward, the way a horse's legs fold. One-shot poses
(crouch, tuck, stumble, struggle, lying down) give each hoof a target or fixed angles. The script
then re-samples the result the way the engine does (linear keys) and reports how far any planted
hoof goes below the ground.

Engine space: y down, degrees clockwise (90 = straight down), timeline values are added to setup.
"""
import json
import math
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'art'))
from make_lab_art import compact_json  # noqa: E402

OUT = os.path.join(os.path.dirname(__file__), '..', 'config', 'rig', 'horse.json')

# ── body plan (rig units) ───────────────────────────────────────────────────────────────────────
BODY_Y = -70.0                    # body bone above the root (ground)
L1, L2 = 28.0, 33.0               # upper leg bone, hoof sole along the lower leg bone
HIPS = {'lf': (32.0, 10.0), 'rf': (37.0, 10.0), 'lh': (-34.0, 10.0), 'rh': (-29.0, 10.0)}
FRONT = {'lf', 'rf'}
LEG_INDEX = {'lh': 0, 'lf': 1, 'rh': 2, 'rf': 3}      # footstep event "int"
FAR = '#a8968a'                   # far-side legs tinted darker: they read as behind the body
HOOF = 'sfx.hoof'

# ── gaits: touchdown phase per leg, duty = fraction of the cycle the hoof is down ──────────────
GAITS = {
    # four-beat lateral walk: LH LF RH RF a quarter apart, three hooves down most of the time
    'walk': dict(duration=1.0, stride=30.0, duty=0.70, lift=7.0, reach=0.0,
                 phase={'lh': 0.00, 'lf': 0.25, 'rh': 0.50, 'rf': 0.75},
                 body_y=lambda p: 0.8 * math.sin(2 * math.pi * (2 * p + 0.25)),
                 body_rot=lambda p: 0.0,
                 neck=lambda p: 3.0 * math.sin(2 * math.pi * (2 * p + 0.1)),
                 head=lambda p: -2.0 * math.sin(2 * math.pi * (2 * p + 0.1)),
                 tail=lambda p: 6.0 * math.sin(2 * math.pi * p)),
    # transverse gallop: LH RH LF RF, then all four off the ground (suspension)
    'run': dict(duration=0.55, stride=160.0, duty=0.27, lift=16.0, reach=4.0,
                phase={'lh': 0.00, 'rh': 0.10, 'lf': 0.30, 'rf': 0.40},
                body_y=lambda p: 3.0 - 3.0 * math.cos(2 * math.pi * (p - 0.83)),
                body_rot=lambda p: -4.0 * math.cos(2 * math.pi * (p - 0.20)),
                neck=lambda p: 6.0 * math.sin(2 * math.pi * (p - 0.35)) + 10.0,
                head=lambda p: -4.0 * math.sin(2 * math.pi * (p - 0.35)),
                tail=lambda p: -28.0 + 5.0 * math.sin(2 * math.pi * p)),
}
GAIT_KEYS = 24                    # keys per cycle (the engine interpolates linearly between them)
for g in GAITS.values():
    g['ground_speed'] = g['stride'] / g['duration']   # units / s: the Anim Lab scrolls its ground at these


def smooth(x):
    return x * x * (3 - 2 * x)


def hip_world(leg, by, brot):
    hx, hy = HIPS[leg]
    a = math.radians(brot)
    return (hx * math.cos(a) - hy * math.sin(a), BODY_Y + by + hx * math.sin(a) + hy * math.cos(a))


def solve_leg(leg, hip, target):
    """Two-bone IK → (upper world angle, lower angle relative to the upper)."""
    dx, dy = target[0] - hip[0], target[1] - hip[1]
    d = max(abs(L1 - L2) + 1e-3, min(math.hypot(dx, dy), L1 + L2 - 1e-4))
    th = math.degrees(math.atan2(dy, dx))
    a = math.degrees(math.acos((L1 * L1 + d * d - L2 * L2) / (2 * L1 * d)))
    g = math.degrees(math.acos((L1 * L1 + L2 * L2 - d * d) / (2 * L1 * L2)))
    s = -1.0 if leg in FRONT else 1.0       # front: knee forward (lower folds back); hind: hock back
    return th + s * a, -s * (180.0 - g)


def sole(leg, by, brot, upper, rel):
    hip = hip_world(leg, by, brot)
    k = (hip[0] + L1 * math.cos(math.radians(upper)), hip[1] + L1 * math.sin(math.radians(upper)))
    lw = math.radians(upper + rel)
    return (k[0] + L2 * math.cos(lw), k[1] + L2 * math.sin(lw))


# Setup pose: standing square, hooves under the hips.
SETUP = {leg: solve_leg(leg, hip_world(leg, 0, 0), (HIPS[leg][0], 0.0)) for leg in HIPS}


# ── poses: body offset / rotation, neck / head / tail rotation; per leg a hoof target
#    ('at', dx from under the hip, y) or fixed angles ('fk', upper world, lower relative) ────────
def pose(by=0.0, brot=0.0, neck=0.0, head=0.0, tail=0.0, legs=None):
    return dict(by=by, brot=brot, neck=neck, head=head, tail=tail, legs=legs or {})


def at(dx=0.0, y=0.0):
    return ('at', dx, y)


def angles(upper, rel):
    return ('fk', upper, rel)


def legs(lf, rf, lh, rh):
    return {'lf': lf, 'rf': rf, 'lh': lh, 'rh': rh}


def stand(by=0.0, brot=0.0, **kw):
    return pose(by, brot, legs=legs(at(), at(), at(), at()), **kw)


def leg_angles(leg, p):
    spec = p['legs'][leg]
    if spec[0] == 'fk':
        return spec[1], spec[2]
    return solve_leg(leg, hip_world(leg, p['by'], p['brot']), (HIPS[leg][0] + spec[1], spec[2]))


def gait_pose(g, p):
    feet = {}
    half = g['stride'] * g['duty'] / 2
    for leg, ph in g['phase'].items():
        u = (p - ph) % 1.0
        if u < g['duty']:                              # planted: slides back at ground speed
            feet[leg] = at(g['reach'] + half - g['stride'] * u, 0.0)
        else:                                          # swinging forward on an arc
            w = (u - g['duty']) / (1 - g['duty'])
            feet[leg] = at(g['reach'] - half + 2 * half * smooth(w), -g['lift'] * math.sin(math.pi * w))
    return pose(g['body_y'](p), g['body_rot'](p), g['neck'](p), g['head'](p), g['tail'](p), feet)


# ── one-shot animations: [(time, pose)] ─────────────────────────────────────────────────────────
TUCK_FRONT = angles(22.0, 125.0)      # forearm forward, cannon folded under
TRAIL_HIND = angles(128.0, -12.0)     # pushed off, stretched back
TUCK_HIND = angles(100.0, -72.0)
REACH_FRONT = angles(64.0, 12.0)      # reaching for the ground
READY_HIND = angles(84.0, -62.0)

JUMP_TAKEOFF = 0.15                   # "takeoff" event: the lab launches the root here
JUMP = [
    (0.00, stand()),
    (JUMP_TAKEOFF, pose(7, 2, neck=6, head=-4, legs=legs(at(2), at(2), at(-4), at(-4)))),
    (0.25, pose(0, -14, neck=-12, head=8, tail=-30, legs=legs(TUCK_FRONT, TUCK_FRONT, TRAIL_HIND, TRAIL_HIND))),
    (0.50, pose(0, -8, neck=-8, head=4, tail=-20,
                legs=legs(angles(20, 130), angles(26, 128), TUCK_HIND, TUCK_HIND))),
]
AIR_POSE = pose(0, 7, neck=-4, head=4, tail=-24, legs=legs(REACH_FRONT, angles(58, 18), READY_HIND, READY_HIND))
AIR = [
    (0.00, AIR_POSE),
    (0.30, pose(0, 9, neck=-2, head=6, tail=-30, legs=legs(angles(60, 16), angles(62, 14), READY_HIND, READY_HIND))),
    (0.60, AIR_POSE),
]
LAND_HIND = 0.12
LAND = [
    (0.00, pose(2, 6, neck=4, tail=-20, legs=legs(at(6), at(6), READY_HIND, READY_HIND))),
    (LAND_HIND, pose(8, 2, neck=10, head=-4, tail=-10, legs=legs(at(6), at(6), at(-4), at(-4)))),
    (0.40, stand()),
]

# Bad landing: the near foreleg buckles on touchdown, the horse pitches onto its knee, fights to
# get its legs under it twice, loses it and goes down; it lies there until told to get up.
KNEEL_LF = at(-22, -3)                # hoof folded back under: the knee takes the weight
STUMBLE = [
    (0.00, pose(2, 6, neck=4, tail=-20, legs=legs(at(6), at(8), READY_HIND, READY_HIND))),
    (0.10, pose(10, 10, neck=16, head=6, tail=-14, legs=legs(at(-8, -2), at(10), at(2), at(2)))),
    (0.30, pose(20, 14, neck=26, head=10, tail=-6, legs=legs(KNEEL_LF, at(14), at(-2), at(-2)))),
    (0.55, pose(22, 12, neck=22, head=8, tail=-10, legs=legs(KNEEL_LF, at(18), at(-4), at(-4)))),
]
STRUGGLE = [
    (0.00, STUMBLE[-1][1]),
    (0.25, pose(12, 2, neck=-16, head=-6, tail=-24, legs=legs(at(4), at(8), at(-2), at(-6)))),      # heaves up
    (0.42, pose(26, 12, neck=18, head=10, tail=-8, legs=legs(at(-14, -4), at(26), at(16, -3), at(-4)))),  # slips
    (0.68, pose(16, -6, neck=-22, head=-8, tail=-28, legs=legs(at(8), at(4), at(-12), at(-16)))),  # tries again
    (0.86, pose(22, 2, neck=-6, head=2, tail=-16, legs=legs(at(26, -12), at(10, -16), at(-18), at(-10)))),  # paddles
    (1.06, pose(30, 8, neck=10, head=6, tail=-10, legs=legs(KNEEL_LF, at(22), at(-26), at(-20)))),
    (1.30, pose(34, 6, neck=16, head=6, tail=-6, legs=legs(at(-12, -2), at(18), at(-28), at(-24)))),
]
FALL_THUD = 0.45                      # "thud" event: the body hits the ground
# Lying down: belly on the ground (body 50 lower), forelegs folded under (forearm forward, cannon
# back along the ground), hind legs tucked (thigh back, cannon forward), neck low, head resting.
DOWN_LEGS = legs(angles(15, 165), angles(18, 160), angles(165, -165), angles(162, -164))
DOWN_NECK, DOWN_HEAD = 68.0, -80.0    # neck ≈ 10° below level, head ≈ 25° down: muzzle on the ground
DOWN_POSE = pose(50, 0, neck=DOWN_NECK, head=DOWN_HEAD, tail=8, legs=DOWN_LEGS)
FALL = [
    (0.00, STRUGGLE[-1][1]),
    (0.20, pose(40, 10, neck=30, head=10, tail=-4, legs=legs(at(-6, -6), at(24, -2), at(-30, -2), at(-28)))),
    (FALL_THUD, pose(50, 0, neck=56, head=-50, tail=12, legs=DOWN_LEGS)),
    (0.70, DOWN_POSE),
]
DOWN = [(t, pose(50 - 0.5 * max(0.0, math.sin(2 * math.pi * t / 2.0)), 0,
                 neck=DOWN_NECK - 2.0 * math.sin(2 * math.pi * t / 2.0), head=DOWN_HEAD,
                 tail=8 + 10 * max(0.0, math.sin(2 * math.pi * t / 2.0)) ** 4,
                 legs=DOWN_LEGS)) for t in [i * 0.25 for i in range(9)]]
GETUP = [
    (0.00, DOWN_POSE),
    (0.30, pose(40, -14, neck=6, head=6, tail=-6, legs=legs(at(18), at(22), at(6, -1), at(8, -1)))),   # forelegs out, hind still folded
    (0.60, pose(22, -16, neck=-14, head=-2, tail=-14, legs=legs(at(6), at(8), at(-14), at(-10)))),         # front up
    (0.90, pose(8, -4, neck=-8, head=0, tail=-10, legs=legs(at(2), at(2), at(-4), at(-4)))),               # hind up
    (1.20, stand()),
]
IDLE = [(t, stand(0.6 * math.sin(2 * math.pi * t / 2.0),
                  neck=2.0 * math.sin(2 * math.pi * (t / 2.0 + 0.2)),
                  tail=10.0 * math.sin(2 * math.pi * t / 2.0))) for t in [i * 0.25 for i in range(9)]]


# ── keys ────────────────────────────────────────────────────────────────────────────────────────
def r(v):
    return round(v, 3)


def timelines(keyed):
    """[(time, pose)] → the animation's "bones" timelines."""
    bones = {'body': {'translate': [], 'rotate': []}, 'neck': {'rotate': []}, 'head': {'rotate': []},
             'tail': {'rotate': []}}
    for leg in HIPS:
        bones[f'{leg}_upper'] = {'rotate': []}
        bones[f'{leg}_lower'] = {'rotate': []}
    for t, p in keyed:
        t = round(t, 4)
        bones['body']['translate'].append({'time': t, 'x': 0, 'y': r(p['by'])})
        bones['body']['rotate'].append({'time': t, 'value': r(p['brot'])})
        for b in ('neck', 'head', 'tail'):
            bones[b]['rotate'].append({'time': t, 'value': r(p[b])})
        for leg in HIPS:
            upper, rel = leg_angles(leg, p)
            bones[f'{leg}_upper']['rotate'].append({'time': t, 'value': r(upper - p['brot'] - SETUP[leg][0])})
            bones[f'{leg}_lower']['rotate'].append({'time': t, 'value': r(rel - SETUP[leg][1])})
    return bones


def gait_animation(name):
    g = GAITS[name]
    keyed = [(g['duration'] * k / GAIT_KEYS, gait_pose(g, k / GAIT_KEYS)) for k in range(GAIT_KEYS + 1)]
    steps = sorted((round(g['duration'] * ph, 4), LEG_INDEX[leg]) for leg, ph in g['phase'].items())
    return {'duration': g['duration'], 'bones': timelines(keyed),
            'events': [{'time': t, 'name': 'footstep', 'int': i} for t, i in steps]}


SUB_STEP = 1 / 30                     # one-shots: a solved key every this many seconds


def hoof_point(leg, p):
    """Where a pose puts the hoof (root space)."""
    spec = p['legs'][leg]
    if spec[0] == 'at':
        return HIPS[leg][0] + spec[1], spec[2]
    return sole(leg, p['by'], p['brot'], spec[1], spec[2])


def blend(p, q, k):
    """Pose between two keyframes (k 0..1): body and rotations blend; each hoof moves in a straight
    line between where the two poses put it and the leg is re-solved, so a hoof never passes
    below the ground. (Fixed-angle poses bend the joints the way the IK does, so re-solving keeps
    their shape.)"""
    out = pose(*(p[n] + (q[n] - p[n]) * k for n in ('by', 'brot', 'neck', 'head', 'tail')))
    for leg in HIPS:
        (x0, y0), (x1, y1) = hoof_point(leg, p), hoof_point(leg, q)
        out['legs'][leg] = at(x0 + (x1 - x0) * k - HIPS[leg][0], y0 + (y1 - y0) * k)
    return out


def densify(keyed):
    """Keyframes eased in and out (smoothstep), solved every SUB_STEP."""
    out = []
    for (t0, p), (t1, q) in zip(keyed, keyed[1:]):
        n = max(1, round((t1 - t0) / SUB_STEP))
        out += [(t0 + (t1 - t0) * i / n, blend(p, q, smooth(i / n))) for i in range(n)]
    out.append(keyed[-1])
    return out


def oneshot(keyed, events=None, dense=True):
    keyed = densify(keyed) if dense else keyed
    a = {'duration': keyed[-1][0], 'bones': timelines(keyed)}
    if events:
        a['events'] = events
    return a


def step(t, leg):
    return {'time': t, 'name': 'footstep', 'int': LEG_INDEX[leg]}


# ── check: sample the keys the way the engine does, measure the hooves ──────────────────────────
def lerp_keys(keys, t, field='value'):
    if t <= keys[0]['time']:
        return keys[0][field]
    for a, b in zip(keys, keys[1:]):
        if t <= b['time']:
            k = (t - a['time']) / (b['time'] - a['time'])
            return a[field] + (b[field] - a[field]) * k
    return keys[-1][field]


def check(name, anim, until=None):
    worst = 0.0
    end = until if until is not None else anim['duration']
    for i in range(int(end * 240) + 1):
        t = i / 240
        by = lerp_keys(anim['bones']['body']['translate'], t, 'y')
        brot = lerp_keys(anim['bones']['body']['rotate'], t)
        for leg in HIPS:
            up = SETUP[leg][0] + brot + lerp_keys(anim['bones'][f'{leg}_upper']['rotate'], t)
            rel = SETUP[leg][1] + lerp_keys(anim['bones'][f'{leg}_lower']['rotate'], t)
            worst = max(worst, sole(leg, by, brot, up, rel)[1])
    print(f'  {name:8s} deepest hoof below ground {worst:.2f} units')
    return worst


def keep_regions(rig):
    """Carry the atlas regions of the current file over (make_lab_art.py fills them)."""
    try:
        with open(OUT) as f:
            old = json.load(f)
    except (OSError, ValueError):
        return
    regions = {}
    for slot in old['skins'][0]['attachments'].values():
        for a in slot.values():
            if 'part' in a and 'src' in a:
                regions[a['part']] = (a['src'], a.get('width'), a.get('height'))
    for slot in rig['skins'][0]['attachments'].values():
        for a in slot.values():
            if a['part'] in regions:
                a['src'], w, h = regions[a['part']]
                if w is not None:
                    a['width'], a['height'] = w, h


def main():
    bones = [
        {'name': 'root'},
        {'name': 'body', 'parent': 'root', 'y': BODY_Y},
        {'name': 'neck', 'parent': 'body', 'x': 40, 'y': -10, 'rotation': -58, 'length': 36},
        {'name': 'head', 'parent': 'neck', 'x': 36, 'rotation': 98, 'length': 36},
        {'name': 'tail', 'parent': 'body', 'x': -48, 'y': -10, 'rotation': 150, 'length': 30},
    ]
    for leg in ('lf', 'rf', 'lh', 'rh'):
        x, y = HIPS[leg]
        bones.append({'name': f'{leg}_upper', 'parent': 'body', 'x': x, 'y': y, 'rotation': r(SETUP[leg][0]), 'length': L1})
        bones.append({'name': f'{leg}_lower', 'parent': f'{leg}_upper', 'x': L1, 'rotation': r(SETUP[leg][1]), 'length': 30})

    def slot(name, far=False):
        s = {'name': name, 'bone': name, 'attachment': name.split('_')[-1]}
        if far:
            s['color'] = FAR
        return s
    slots = []
    for leg in ('rh', 'rf'):                       # far side first (behind)
        slots += [slot(f'{leg}_upper', True), slot(f'{leg}_lower', True)]
    slots += [slot('tail'), slot('body'), slot('neck'), slot('head')]
    for leg in ('lh', 'lf'):
        slots += [slot(f'{leg}_upper'), slot(f'{leg}_lower')]

    def att(part, x=0, y=0):
        return {'texture': 'tex.horse.parts', 'part': part, 'src': [0, 0, 1, 1], 'x': x, 'y': y}
    attachments = {'body': {'body': att('body')}, 'neck': {'neck': att('neck', 20)},
                   'head': {'head': att('head', 16, -1)}, 'tail': {'tail': att('tail', 16)}}
    for leg in HIPS:
        attachments[f'{leg}_upper'] = {'upper': att('upper', 12)}
        attachments[f'{leg}_lower'] = {'lower': att('lower', 16)}

    animations = {
        'idle': oneshot(IDLE, dense=False),
        'walk': gait_animation('walk'),
        'run': gait_animation('run'),
        'jump': oneshot(JUMP, [{'time': JUMP_TAKEOFF, 'name': 'takeoff'}]),
        'air': oneshot(AIR),
        'land': oneshot(LAND, [step(0.0, 'lf'), step(0.0, 'rf'), step(LAND_HIND, 'lh'), step(LAND_HIND, 'rh')]),
        'stumble': oneshot(STUMBLE, [step(0.0, 'lf'), step(0.0, 'rf'), step(0.10, 'lh'), step(0.10, 'rh')]),
        'struggle': oneshot(STRUGGLE),
        'fall': oneshot(FALL, [{'time': FALL_THUD, 'name': 'thud'}]),
        'down': oneshot(DOWN, dense=False),
        'getup': oneshot(GETUP),
    }

    def cond(param, op=None, value=None):
        c = {'param': param}
        if op is not None:
            c['op'], c['value'] = op, value
        return c
    walking, running, stopped = cond('speed', '>', 0.05), cond('speed', '>', 1.5), cond('speed', '<=', 0.05)
    airborne, grounded = cond('grounded', '==', False), cond('grounded', '==', True)
    jump = [cond('jump'), grounded]

    def after(state):   # leave a one-shot at its end into the gait the speed asks for
        return [{'from': state, 'to': 'run', 'exitTime': 1, 'mix': 0.1, 'when': [running]},
                {'from': state, 'to': 'walk', 'exitTime': 1, 'mix': 0.1, 'when': [walking]},
                {'from': state, 'to': 'idle', 'exitTime': 1, 'mix': 0.1}]
    controller = {
        'params': {'speed': {'type': 'float'}, 'grounded': {'type': 'bool', 'default': True},
                   'vy': {'type': 'float'}, 'jump': {'type': 'trigger'}, 'badLanding': {'type': 'bool'},
                   'getUp': {'type': 'trigger'}},
        'start': 'idle',
        'states': {'idle': {'animation': 'idle'}, 'walk': {'animation': 'walk'}, 'run': {'animation': 'run'},
                   'jump': {'animation': 'jump', 'mode': 'hold'}, 'air': {'animation': 'air'},
                   'land': {'animation': 'land', 'mode': 'hold'},
                   'stumble': {'animation': 'stumble', 'mode': 'hold'},
                   'struggle': {'animation': 'struggle', 'mode': 'hold'},
                   'fall': {'animation': 'fall', 'mode': 'hold'}, 'down': {'animation': 'down'},
                   'getup': {'animation': 'getup', 'mode': 'hold'}},
        'transitions': [
            # "mix" only where no hoof sinks more than 1 unit at any starting phase. Blending joint angles
            # between two gaits with planted hooves dips up to ~2.5 units, so walk <-> run, leaving the
            # gallop and the landings stay cuts.
            # off the ground and no longer rising (past the apex, or pushed off an edge)
            {'from': 'any', 'to': 'air', 'mix': 0.1, 'when': [airborne, cond('vy', '>=', 0)], 'priority': 20},
            {'from': 'air', 'to': 'stumble', 'when': [grounded, cond('badLanding', '==', True)], 'priority': 21},
            {'from': 'air', 'to': 'land', 'when': [grounded], 'priority': 20},
            {'from': 'idle', 'to': 'jump', 'mix': 0.08, 'when': jump, 'priority': 10},
            {'from': 'walk', 'to': 'jump', 'mix': 0.08, 'when': jump, 'priority': 10},
            {'from': 'run', 'to': 'jump', 'when': jump, 'priority': 10},
            {'from': 'land', 'to': 'jump', 'mix': 0.08, 'when': jump, 'priority': 10},
            {'from': 'stumble', 'to': 'struggle', 'exitTime': 1},
            {'from': 'struggle', 'to': 'fall', 'exitTime': 1},
            {'from': 'fall', 'to': 'down', 'exitTime': 1},
            {'from': 'down', 'to': 'getup', 'mix': 0.1, 'when': [cond('getUp')]},
            *after('land'),
            *after('getup'),
            {'from': 'idle', 'to': 'run', 'mix': 0.1, 'when': [running]},
            {'from': 'idle', 'to': 'walk', 'mix': 0.2, 'when': [walking]},
            {'from': 'walk', 'to': 'run', 'when': [running]},
            {'from': 'walk', 'to': 'idle', 'mix': 0.2, 'when': [stopped]},
            {'from': 'run', 'to': 'walk', 'when': [cond('speed', '<=', 1.5), walking]},
            {'from': 'run', 'to': 'idle', 'when': [stopped]},
        ],
    }

    rig = {
        'skeleton': {'version': 1, 'note': 'Horse lab: side-view horse; idle, walk (four-beat), run (gallop), jump, '
                                           'air, land; bad landing: stumble, struggle, fall, down, getup. Generated '
                                           'by apps/animlab/tools/make_horse_rig.py (legs by IK); regions by '
                                           'apps/art/make_lab_art.py.'},
        'bones': bones,
        'slots': slots,
        'skins': [{'name': 'default', 'attachments': attachments}],
        'events': {'footstep': {'string': HOOF}, 'takeoff': {}, 'thud': {}},
        'animations': animations,
        'controllers': {'horse': controller},
    }
    keep_regions(rig)

    print('hoof check (engine-style linear keys):')
    worst = max(check(n, animations[n], until=JUMP_TAKEOFF if n == 'jump' else None)
                for n in ('idle', 'walk', 'run', 'jump', 'land', 'stumble', 'struggle', 'fall', 'down', 'getup'))
    print(f'ground speed: walk {GAITS["walk"]["ground_speed"]:.1f}, run {GAITS["run"]["ground_speed"]:.1f} units/s')
    with open(OUT, 'w') as f:
        f.write(compact_json(rig) + '\n')
    print('wrote', os.path.relpath(OUT), f'(worst {worst:.2f})')


if __name__ == '__main__':
    main()
