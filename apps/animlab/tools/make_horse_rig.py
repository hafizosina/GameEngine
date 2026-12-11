#!/usr/bin/env python3
"""Writes apps/animlab/config/rig/horse.json: a side-view horse (facing +x) with a four-beat walk.

Run from the repo root:  python3 apps/animlab/tools/make_horse_rig.py
then                     python3 apps/art/make_lab_art.py   (draws horse_parts.png, fills the regions)

The walk is the real lateral sequence: left hind, left front, right hind, right front, a quarter cycle
apart, every hoof on the ground ~70 % of the cycle. Each leg: the upper bone sweeps from forward
(-SWING) to back (+SWING) during stance, then swings forward again while the lower bone folds back
(the hoof lifts). One "footstep" event per touchdown, int = leg (0 LH, 1 LF, 2 RH, 3 RF), string =
the hoof sound. Bone angles: degrees clockwise, 90 = straight down; timeline values are added to
the setup rotation.
"""
import json
import math
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'art'))
from make_lab_art import compact_json  # noqa: E402

OUT = os.path.join(os.path.dirname(__file__), '..', 'config', 'rig', 'horse.json')

WALK = 1.0          # s per cycle
STANCE = 0.70       # fraction of the cycle each hoof is down
SWING = 12.0        # degrees each side of vertical (upper leg)
FOLD = 58.0         # degrees the lower leg folds back mid-swing
STEPS = 16          # keys per cycle (linear between: smooth enough at this density)
# leg: (index, phase of touchdown, near side?)
LEGS = {'lh': (0, 0.00, True), 'lf': (1, 0.25, True), 'rh': (2, 0.50, False), 'rf': (3, 0.75, False)}
FAR = '#a8968a'     # far-side legs are tinted darker: they read as behind the body


def smooth(x):
    return x * x * (3 - 2 * x)


def upper_angle(p):
    if p < STANCE:
        return -SWING + 2 * SWING * p / STANCE
    return SWING - 2 * SWING * smooth((p - STANCE) / (1 - STANCE))


def lower_angle(p):
    return 0.0 if p < STANCE else FOLD * math.sin(math.pi * (p - STANCE) / (1 - STANCE))


def keys(fn, phase=0.0):
    return [{'time': round(WALK * k / STEPS, 4), 'value': round(fn(((k / STEPS) - phase) % 1.0), 3)} for k in range(STEPS + 1)]


def wave(amp, cycles, phase=0.0, duration=WALK, steps=STEPS, translate=False):
    out = []
    for k in range(steps + 1):
        t = k / steps
        v = round(amp * math.sin(2 * math.pi * (cycles * t + phase)), 3)
        out.append({'time': round(duration * t, 4), 'x': 0, 'y': v} if translate else {'time': round(duration * t, 4), 'value': v})
    return out


def main():
    bones = [
        {'name': 'root'},
        {'name': 'body', 'parent': 'root', 'y': -71},
        {'name': 'neck', 'parent': 'body', 'x': 40, 'y': -10, 'rotation': -58, 'length': 36},
        {'name': 'head', 'parent': 'neck', 'x': 36, 'rotation': 98, 'length': 36},
        {'name': 'tail', 'parent': 'body', 'x': -48, 'y': -10, 'rotation': 150, 'length': 30},
    ]
    roots = {'lf': (32, 10), 'rf': (37, 10), 'lh': (-34, 10), 'rh': (-29, 10)}   # y: hooves meet y = 0
    for leg in ('lf', 'rf', 'lh', 'rh'):
        x, y = roots[leg]
        bones.append({'name': f'{leg}_upper', 'parent': 'body', 'x': x, 'y': y, 'rotation': 90, 'length': 28})
        bones.append({'name': f'{leg}_lower', 'parent': f'{leg}_upper', 'x': 28, 'length': 30})

    def slot(name, bone, far=False):
        s = {'name': name, 'bone': bone, 'attachment': name.split('_')[-1] if '_' in name else name}
        if far:
            s['color'] = FAR
        return s
    slots = []
    for leg in ('rh', 'rf'):                       # far side first (behind)
        slots += [slot(f'{leg}_upper', f'{leg}_upper', True), slot(f'{leg}_lower', f'{leg}_lower', True)]
    slots += [slot('tail', 'tail'), slot('body', 'body'), slot('neck', 'neck'), slot('head', 'head')]
    for leg in ('lh', 'lf'):
        slots += [slot(f'{leg}_upper', f'{leg}_upper'), slot(f'{leg}_lower', f'{leg}_lower')]

    tex = 'tex.horse.parts'

    def att(part, x=0, y=0):
        return {'texture': tex, 'part': part, 'src': [0, 0, 1, 1], 'x': x, 'y': y}
    attachments = {
        'body': {'body': att('body')},
        'neck': {'neck': att('neck', 20)},
        'head': {'head': att('head', 16, -1)},
        'tail': {'tail': att('tail', 16)},
    }
    for leg in LEGS:
        attachments[f'{leg}_upper'] = {'upper': att('upper', 12)}
        attachments[f'{leg}_lower'] = {'lower': att('lower', 16)}

    walk_bones = {
        'body': {'translate': wave(0.8, 2, 0.25, translate=True)},
        'neck': {'rotate': wave(3.0, 2, 0.1)},
        'head': {'rotate': wave(-2.0, 2, 0.1)},
        'tail': {'rotate': wave(6.0, 1)},
    }
    for leg, (_, phase, _) in LEGS.items():
        walk_bones[f'{leg}_upper'] = {'rotate': keys(upper_angle, phase)}
        walk_bones[f'{leg}_lower'] = {'rotate': keys(lower_angle, phase)}
    steps = sorted((round(WALK * phase, 4), i) for _, (i, phase, _) in LEGS.items())
    walk_events = [{'time': t, 'name': 'footstep', 'int': i} for t, i in steps]

    idle_bones = {
        'body': {'translate': wave(0.6, 1, 0.0, duration=2.0, steps=8, translate=True)},
        'neck': {'rotate': wave(2.0, 1, 0.2, duration=2.0, steps=8)},
        'tail': {'rotate': wave(10.0, 1, 0.0, duration=2.0, steps=8)},
    }

    rig = {
        'skeleton': {'version': 1, 'note': 'Horse Lab: side-view horse, four-beat walk (LH, LF, RH, RF). Generated by '
                                           'apps/animlab/tools/make_horse_rig.py; regions by apps/art/make_lab_art.py.'},
        'bones': bones,
        'slots': slots,
        'skins': [{'name': 'default', 'attachments': attachments}],
        'events': {'footstep': {'string': 'sfx.hoof'}},
        'animations': {
            'idle': {'duration': 2.0, 'bones': idle_bones},
            'walk': {'duration': WALK, 'bones': walk_bones, 'events': walk_events},
        },
        'controllers': {
            'horse': {
                'params': {'speed': {'type': 'float'}},
                'start': 'idle',
                'states': {'idle': {'animation': 'idle'}, 'walk': {'animation': 'walk', 'speedParam': 'speed'}},
                'transitions': [
                    {'from': 'idle', 'to': 'walk', 'when': [{'param': 'speed', 'op': '>', 'value': 0.05}]},
                    {'from': 'walk', 'to': 'idle', 'when': [{'param': 'speed', 'op': '<=', 'value': 0.05}]},
                ],
            }
        },
    }
    with open(OUT, 'w') as f:
        f.write(compact_json(rig) + '\n')
    print('wrote', os.path.relpath(OUT))


if __name__ == '__main__':
    main()
