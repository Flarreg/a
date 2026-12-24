#!/usr/bin/env python3
"""Writes resources/tests.json: one entry per test level, made from the 86 test cards of the physics reference (part 5).

    python3 tools/make_tests.py            write resources/tests.json
    python3 tools/make_tests.py --list     print every test and its attempts

Test:  id, card, title, level (raw level string) or special, runs, and options
       watch   groups whose objects are logged whenever they move
       log     extra channels: phases, obb, rects, queue, frames, rand
       ldm     1 = Low Detail on
Run:   n name, fps, end (last step), x / y START in world coordinates (written after the reset)
       in      [step, down, player]      handed over at the start of that step, before the game's own inputs
       q       [step, offset, down, player]  pushed into the game's input queue at the head of the frame that starts with
                                         this step; offset in steps from the frame's timestamp
       w       [from, to, word, value, when]  memory writes; when: pre = before PlayerObject::update (default),
                                         cmd = before the inputs, set2 = after setYVelocity of type 2; value: number,
                                         "0x..." raw bits, or "now-24" = the step clock 24 steps earlier
       dt      [step, seconds]           this one frame gets another length
       keys    [step, device, down]      a key or a mouse button through the game's own input path
       cbs, cos, held                    Click Between Steps, Click On Steps, jump button held during the reset
       death   stop (default: log it, end the attempt 3 steps later) | real (the game's own death) | pass (log only)
       raw     [from, to]                every changed word of the player's memory in these steps
       reload  1 = load the level again before this run
"""
import json, os, sys
from levels import *

HERE = os.path.dirname(os.path.abspath(__file__))
TESTS = []


def test(id, card, title, lvl, runs, **opt):
    t = {'id': id, 'card': card, 'title': title}
    if lvl is not None: t['level'] = lvl
    t.update(opt)
    t['runs'] = runs
    TESTS.append(t)


def run(n, end, inp=(), **opt):
    r = {'n': str(n), 'end': int(end)}
    if inp: r['in'] = [list(i) for i in sorted(inp, key=lambda i: i[0])]
    for k, v in opt.items():
        if v is not None: r[k] = v
    return r


def tap(k, hold=1, p=1):
    return [[k, 1, p], [k + hold, 0, p]] if p != 1 else [[k, 1], [k + hold, 0]]


def mode(m, **kA): return {'kA2': MODES[m], **kA}


# ------------------------------------------------------------------------------------------------ self check

test('SELF', 'SELF', 'Self check: normal speed, 4 steps per frame, a plain jump', level(),
     [run('jump', 400, tap(100), check=[399, bits32(xs()[399])]), run('240fps', 200, tap(100), fps=240)])

# Direct calls and reads that need no level
test('ENV', 'DUMP', 'System, game settings, math functions', None, [], special='env')
test('CONST', 'C5-14', "Constants used by the game's physics code", None, [], special='constants')

# ------------------------------------------------------------------------------------------------ ranks 1 to 16

# C4-08: first step after a mode portal or a zoom
for m in ('ship', 'ufo', 'ball', 'wave', 'spider', 'swing', 'robot'):
    test(f'C4-08-{m}', 'C4-08', f'First step after a {m} portal on the floor', level([obj(PORTAL[m], 300, 45)]),
         [run('press at 208', 240, [[208, 1]], raw=[204, 212]), run('no press', 230), run('press at 207', 240, [[207, 1]])])
test('C4-08-zoom', 'C4-08', 'Ship on the band floor crosses a Zoom trigger',
     level([obj(13, 300, 45), obj(1913, 900, 15, k371=0.8, k10=0)]), [run('rest', 720, raw=[690, 698])])

# C4-01: falling test of the upside-down player 2 in a dual
for tag, kw in (('old', {}), ('kA32', {'kA32': 1})):
    for m in ('ship', 'ufo', 'cube', 'robot', 'ball'):
        test(f'C4-01-{m}-{tag}', 'C4-01', f'{m} dual, player 2 falls to the ceiling ({tag})', level(**mode(m, kA8=1, **kw)), [run('fall', 70)])
# the same on a single upside-down player, as a reference
test('C4-01-solo', 'C4-01', 'Upside-down ship alone, old physics', level(**mode('ship', kA11=1)), [run('fall', 70, y=105.0)])

# C5-15: flip grace of a wave
rowtop = row(600, 900, 260)
test('C5-15-a', 'C5-15', 'Wave turned upside-down next to a block row', level([obj(660, 300, 45), obj(11, 600, 290)] + rowtop), [run('hold', 520, [[0, 1]])])
test('C5-15-b', 'C5-15', 'The same from the floor side', level([obj(10, 600, 10)] + row(600, 900, 40), **mode('wave', kA11=1)), [run('hold', 520, [[0, 1]])])
test('C5-15-c', 'C5-15', 'Control with D blocks: must be seated',
     level([obj(660, 300, 45), obj(11, 600, 290)] + rowtop + row(570, 900, 275, 1755) + row(570, 900, 305, 1755)), [run('hold', 520, [[0, 1]])])

# C3-01: press window after an orb
b = next(k for k, x in enumerate(xs()) if x > 300 + 18 + 15) - 1
assert b == 255
test('C3-01', 'C3-01', 'Pink orb: last step in which a press counts', level([obj(141, 300, 45)]),
     [run('none', 262)] + [run(f'press {k}', k + 8, tap(k)) for k in range(202, 209)] + [run(f'press {k}', k + 8, tap(k)) for k in range(250, 262)])

# C5-11, U5-05: crush rule and low corridors
G = [30, 26, 24, 23, 20, 19.6, 19.4, 19]
for g in G:
    test(f'U5-05-ship-{g}', 'U5-05', f'Ship in a {g} unit corridor', level(row(600, 1200, 45 + g) + row(600, 1200, 15), **mode('ship')),
         [run('hold', 560, [[438, 1]], w=[[438, 438, 'y', 105.0 + g], [438, 438, 'vy', 0.0]], raw=[437, 442])])
    test(f'U5-05-cube-{g}', 'U5-05', f'Cube on the ground under a {g} unit ceiling', level(row(600, 1200, 15 + g)), [run('run', 560)])
for g, k31 in ((20.5, 0), (20.5, 1), (21.5, 1), (21.5, 0)):
    test(f'C5-11-ball-{g}-{k31}', 'C5-11', f'Ball in a {g} unit corridor, Enable Player Squeeze {k31}',
         level(row(600, 1200, 45 + g) + row(600, 1200, 15), **mode('ball', **({'kA31': 1} if k31 else {}))),
         [run('roll', 470, w=[[438, 438, 'y', 105.0 + g], [438, 438, 'vy', 0.0]], raw=[437, 442])])

# U2-01: the 38 single steps of T2-131, bit by bit. (mode, mini, speed, upside-down, y, vy, flags, press, vy bits, y bits)
VEC = [
    ('cube', 0, .7, 0, 300, 0, {}, 0), ('cube', 0, .9, 0, 300, 0, {}, 0), ('cube', 0, 1.1, 0, 300, 0, {}, 0), ('cube', 0, 1.3, 0, 300, 0, {}, 0),
    ('cube', 0, 1.6, 0, 300, 0, {}, 0), ('cube', 0, .9, 0, 300, -14.9, {}, 0), ('cube', 0, .9, 0, 300, 5.0, {'rising': 1}, 0),
    ('cube', 0, .9, 0, 105, 0, {'G': 1}, 1), ('cube', 0, .9, 0, 105, 0, {'G': 1, 'H': 1}, 0), ('cube', 1, 1.1, 0, 99, 0, {'G': 1}, 1),
    ('cube', 0, .9, 1, 300, 3.0, {}, 0), ('cube', 0, .9, 0, 300, 0, {'gravMod': 0.5}, 0),
    ('ship', 0, .9, 0, 300, 0, {}, 1), ('ship', 0, .9, 0, 300, 1.917, {'H': 1}, 0), ('ship', 0, .9, 0, 300, 1.916, {}, 0),
    ('ship', 0, .9, 0, 300, 1.917, {}, 0), ('ship', 0, .9, 0, 300, 7.95, {'H': 1}, 0), ('ship', 0, .9, 0, 300, -6.38, {}, 0),
    ('ship', 0, .9, 0, 300, -12.0, {'accel': 1}, 0), ('ship', 1, .9, 0, 300, -7.5, {}, 0), ('ship', 1, .9, 0, 300, 9.4, {'H': 1}, 0),
    ('ship', 0, .7, 1, 300, -1.885, {'H': 1}, 0), ('ufo', 0, .9, 0, 300, -3.0, {}, 1), ('ufo', 1, .9, 0, 300, 2.0, {}, 0),
    ('ufo', 0, .9, 0, 300, 7.2, {}, 1), ('swing', 0, .9, 0, 300, 3.333, {}, 1), ('swing', 1, .9, 1, 300, 0, {}, 0),
    ('wave', 0, .7, 0, 300, 0, {}, 1), ('wave', 0, .9, 0, 300, 0, {}, 1), ('wave', 0, 1.1, 0, 300, 0, {}, 1), ('wave', 0, 1.3, 0, 300, 0, {}, 1),
    ('wave', 0, 1.6, 0, 300, 0, {}, 1), ('wave', 1, .9, 0, 300, 0, {}, 0), ('ball', 0, .9, 0, 105, 0, {'G': 1}, 1), ('ball', 1, .9, 0, 99, 0, {'G': 1}, 1),
    ('robot', 0, .9, 0, 105, 0, {'G': 1}, 1), ('robot', 0, 1.3, 0, 300, 5.615, {'rising': 1, 'H': 1, 'charge': 0.5}, 0),
    ('spider', 0, .9, 0, 300, -14.95, {}, 0)]
VEC_K = 40
groups = {}
for i, v in enumerate(VEC, 1): groups.setdefault(v[:4], []).append((i, v))
for (m, mini, sp, up), rows in groups.items():
    runs = []
    for i, (_, _, _, _, y, vy, flags, press) in rows:
        w = [('y', float(y)), ('vy', float(vy)), ('G', 0), ('G2', 1), ('H', 0), ('S', 0), ('rising', 0), ('accel', 0), ('Hb', 0)]
        w = {**dict(w), **flags}
        if m in ('robot', 'spider') and 'charge' not in flags: w['charge'] = 1.5
        runs.append(run(f'row {i}', VEC_K + 2, [[VEC_K, 1]] if press else (), w=[[VEC_K, VEC_K, a, float(b_) if a in ('y', 'vy', 'charge', 'gravMod') else b_, 'cmd'] for a, b_ in w.items()]))
    test(f'U2-01-{m}{"-mini" if mini else ""}-{sp}{"-up" if up else ""}', 'U2-01', f'Single-step vectors: {m}, speed {sp}',
         level(**mode(m, kA3=mini, kA4=SPEEDS[sp][0], kA11=up)), runs)
test('U2-01-reverse', 'U2-01', 'Reverse correction in x, two steps', level(**mode('cube', kA4=2)),
     [run('left', 45, w=[[40, 40, 'left', 1, 'cmd'], [40, 40, 'revDebt', 7.0, 'cmd'], [40, 40, 'x', 200.0, 'cmd']]),
      run('left, no debt', 45, w=[[40, 40, 'left', 1, 'cmd'], [40, 40, 'x', 200.0, 'cmd']])])

# U1-03, U3-01, U3-03: the real input queue
flat = level()
Q3 = [[240, 1.75, 1], [240, 3.25, 0]]
test('U1-03', 'U1-03', 'Half steps: which calls run with which dt', flat,
     [run('press at 1.75, release at 3.25', 260, cbs=1, q=Q3, raw=[239, 245]), run('without the setting', 260, q=Q3), run('release late in the step', 270, cbs=1, q=[[240, 1.75, 1], [248, 1.75, 0]])],
     log=['phases', 'queue'])
Q1 = [[240, 0.1, 1], [240, 1.1, 0], [240, 2.1, 1], [240, 3.1, 0]]
test('U3-01', 'U3-01', 'Which step a queued input reaches', flat,
     [run('both off', 262, q=Q1), run('Click On Steps', 262, cos=1, q=Q1), run('Click Between Steps', 262, cbs=1, q=Q1), run('both on', 262, cbs=1, cos=1, q=Q1)], log=['queue'])
# U3-02: which presses split a step
FR = [0.05, 0.45, 0.5, 0.55, 0.95]
for m in MODES:
    lv = level() if m == 'cube' else level([obj(PORTAL[m], 300, 45)])
    ground = [q for j, f in enumerate(FR) for q in ([400 + 80 * j, 1 + f, 1], [408 + 80 * j, 1 + f, 0])]
    air_in = [i for j in range(5) for i in tap(400 + 120 * j)]
    air = [q for j, f in enumerate(FR) for q in ([416 + 120 * j, 1 + f, 1], [424 + 120 * j, 1 + f, 0])]
    test(f'U3-02-{m}', 'U3-02', f'Click Between Steps: which presses split a step, {m}', lv,
         [run('ground', 800, cbs=1, q=ground, **{'from': 396}), run('air', 1000, air_in, cbs=1, q=air, **{'from': 396})], log=['queue'])

# C4-05: second portal of the same mode
test('C4-05', 'C4-05', 'Second ship portal higher up', level([obj(13, 300, 45), obj(13, 900, 315)]), [run('hold', 740, [[207, 1]], raw=[665, 671])])
test('C4-05-wave', 'C4-05', 'Second wave portal higher up', level([obj(660, 300, 45), obj(660, 900, 315)]), [run('hold', 740, [[207, 1]])])

# U5-07: offset hitboxes. Every contact is logged and nothing kills, so one run meets all forty.
ids = [243, 244, 422, 447, 1720, 1721, 1726, 1729]
VARI = [('0', {}), ('90', {'6': 90}), ('180', {'6': 180}), ('flip x', {'4': 1}), ('scale 2', {'32': 2, '128': 2, '129': 2})]
objs = [obj(i, 300 + 120 * n, 15, v) for n, (i, v) in enumerate((i, v) for i in ids for _, v in VARI)]
test('U5-07', 'U5-07', 'Hazards with an offset hitbox: 0, 90, 180, flipped, scaled', level(objs), [run('through all', 4000, death='pass')])

# U5-08: pieces typed Solid that do nothing
P5 = [506, 520, 902, 1024, 1529]
test('U5-08-side', 'U5-08', 'Decoration-like blocks: run into them', level([obj(i, 300 * (n + 1), 15) for n, i in enumerate(P5)]), [run('run', 1200, death='pass')])
taps = [t for n in range(5) for t in tap(first(500 + 600 * n)[0])]
test('U5-08-top', 'U5-08', 'The same pieces: land on them', level([o for n, i in enumerate(P5) for o in row(600 * (n + 1), 600 * (n + 1) + 270, 30, i)]), [run('jumps', 2620, taps, death='pass')])

# U8-01: two orbs in one step
test('U8-01', 'U8-01', 'Press, release, press on two blue orbs', level([obj(84, 300, 45, k57=1), obj(84, 312, 45, k57=1)]),
     [run('two', 250, [[215, 1], [215, 0], [215, 1], [240, 0]]), run('one', 250, [[215, 1], [240, 0]])], watch=[1])

# U5-10: box after a size portal in the same pass
for sx in (286, 287, 287.5, 288, 289):
    test(f'U5-10-{sx}', 'U5-10', f'Mini portal and a spike at x {sx}', level([obj(101, 300, 15), obj(8, sx, 33)]), [run('run', 225, raw=[205, 210])])

# C7-02: pad and robot boost
for k34 in (0, 1):
    test(f'C7-02-{k34}', 'C7-02', f'Robot on a pad while holding, Fix Robot Jump {k34}', level([obj(35, 170, 52)], **mode('robot', **({'kA34': 1} if k34 else {}))), [run('hold', 260, [[100, 1]], raw=[98, 101])])

# ------------------------------------------------------------------------------------------------ ranks 16 to 32

for ey in (56.4, 55.4, 57.0, 56.0):
    test(f'U8-03-{ey}', 'U8-03', f'Mini wave at 4x through a slab at {ey}', level(row(600, 1500, ey, 468), **mode('wave', kA3=1, kA4=4)), [run('hold', 330, [[260, 1]])])

test('C4-07', 'C4-07', 'Ship portal that a trigger moved', level([obj(13, 900, 345, k57=1), obj(901, 300, 15, k51=1, k28=0, k29=-300, k10=0.5)]), [run('run', 700)], watch=[1])
test('C4-07-dual', 'C4-07', 'Moved dual portal', level([obj(286, 900, 345, k57=1), obj(901, 300, 15, k51=1, k28=0, k29=-300, k10=0.5)], **mode('ball')), [run('run', 700)], watch=[1])

test('C5-01', 'C5-01', 'Falling over the wall of a ramp', level(row(0, 240, 30) + [obj(289, 300, 15, k4=1)]), [run('run', 260, y=150.0)])

test('U3-04', 'U3-04', 'Button held while the level restarts', flat,
     [run('held', 40, held=1), run('not held', 20), run('press in step 0', 30, [[0, 1]]), run('press in step 1', 30, [[1, 1]])], log=['queue'])

SAWS = [obj(1734, 600 + 120 * i, 52 + 0.25 * i, k57=1) for i in range(57)]
for tag, trig in (('still', []), ('turned 45', [obj(1346, 60, 15, k51=1, k68=45, k10=0.5)]), ('turned 360', [obj(1346, 60, 15, k51=1, k68=360, k10=4)])):
    test(f'C5-07-{tag.replace(" ", "-")}', 'C5-07', f'Saws at rising heights, {tag}', level(SAWS + trig, end=(9000, 15)), [run('through all', 5700, death='pass')], log=['obb'])

test('U5-09-big', 'U5-09', 'Block scaled to 600 x 30: where is it solid', level([obj(1, 1000, 60, k128=20, k129=1)]),
     [run(f'jump at {x}', first(x)[0] + 110, tap(first(x)[0]), death='pass') for x in (700, 750, 790, 810, 899, 901, 1050, 1150, 1190)])
test('U5-09-moved', 'U5-09', 'Block that jumps 250 units in one step', level([obj(1, 850, 15, k57=1), obj(901, 572, 15, k51=1, k28=-250, k29=0, k10=0)]),
     [run(f'x {j}, {fps} fps', 450, x=j * 1.29825, fps=fps) for fps in (60, 240) for j in range(4)], watch=[1])

STAT = dict(k71=5, k101=2, k10=1)
base = [obj(13, 600, 255), obj(1, 1500, 300, k57=5), obj(1914, 2400, 15, k71=5, k101=2, k110=1, k10=1)]
test('U4-01-a', 'U4-01', 'Static camera that holds y', level(base + [obj(1914, 900, 15, **STAT)], **mode('ship')), [run('hold', 2200, [[0, 1]])])
test('U4-01-b', 'U4-01', 'Static camera before the portal', level(base + [obj(1914, 450, 15, **STAT)], **mode('ship')), [run('hold', 2200, [[0, 1]])])
test('U4-01-c', 'U4-01', 'Static camera with zoom 0.7', level(base + [obj(1914, 900, 15, **STAT), obj(1913, 120, 15, k371=0.7, k10=0)], **mode('ship')), [run('hold', 2200, [[0, 1]])])

test('U1-04', 'U1-04', 'Timewarp 0.5: from which step', level([obj(1935, 300, 15, k120=0.5)]), [run(f'x {j}', 280, x=j * 1.29825) for j in range(4)], log=['phases'])
test('C1-01', 'C1-01', 'Timewarp above 1', level([obj(1935, 300, 15, k120=1.5)]), [run('60 fps', 270), run('240 fps', 270, fps=240), run('144 fps', 270, fps=144)])
test('C1-01-low', 'C1-01', 'Timewarp 0.3 at several frame rates', level([obj(1935, 300, 15, k120=0.3)]), [run('60 fps', 320), run('240 fps', 320, fps=240), run('144 fps', 320, fps=144)])

c = touch(312, 25)
assert c == 219
test('U8-06', 'U8-06', 'Jump at a teleport exit', level([obj(747, 300, 45, k54=150)]), [run('none', 260)] + [run(f'press {k}', 240, tap(k)) for k in range(207, 224)])

test('U8-07', 'U8-07', 'Ball put on a block by the flip grace', level([obj(11, 300, 45), obj(1, 315, 5)], **mode('ball', kA32=1)),
     [run('none', 245)] + [run(f'press {k}', 245, tap(k)) for k in (226, 227, 228, 229, 230)])

for tag, ys_ in (('down', (15, 5, -5)), ('up', (-5, 5, 15))):
    test(f'U8-04-{tag}', 'U8-04', f'Three stacked blocks, order {ys_}', level([obj(1, 300, y) for y in ys_]), [run('run', 220, raw=[206, 210])])

for m in ('cube', 'robot', 'ball'):
    test(f'C4-03-{m}', 'C4-03', f'Slope-jump bonus in the first steps, {m}', level([obj(289, 600, 15), obj(1, 630, 15), obj(1, 660, 15)], **mode(m)),
         [run('none', 470)] + [run(f'press {k}', k + 4, tap(k)) for k in range(441, 462)])
test('C4-03-long', 'C4-03', 'The same on a long ramp', level([obj(289, 660, 60, k128=4, k129=4)]), [run('none', 540)] + [run(f'press {k}', k + 4, tap(k)) for k in range(452, 492, 2)])

test('C4-02', 'C4-02', 'Dash that starts on the ground', level(row(0, 600, 15) + [obj(1704, 450, 75)]), [run('hold', 540, [[330, 1], [520, 0]], y=135.0)])

SP = [obj(1, x, 195, k57=1) for x in range(300, 901, 30)] + [obj(1049, 400, 15, k51=1, k56=0)]
test('U6-03', 'U6-03', 'Spider under blocks that were switched off', level(SP, **mode('spider')),
     [run(f'tap {k}, {fps} fps', k + 12, tap(k), fps=fps) for fps in (60, 240) for k in (300, 308, 309, 310, 313, 318, 328, 368)], log=['rects'], watch=[1])

# ------------------------------------------------------------------------------------------------ ranks 32 to 49

T1 = lambda **k: obj(2067, 250, 15, k51=1, k10=1, **k)
PLAT = lambda y, sy, **k: obj(1, 600, y, k57=1, k128=40, k129=sy, k511=1, **k)
SH = dict(k150=1, k151=3, k154=1)
GR = dict(k150=1, k151=3)
test('U5-01-shrink', 'U5-01', 'Platform that shrinks to a third', level([PLAT(15, 3), T1(**SH)]), [run('ride', 460, y=165.0, raw=[193, 200])], watch=[1])
test('U5-01-grow', 'U5-01', 'Platform that grows to three times', level([PLAT(15, 1), T1(**GR)]), [run('ride', 460, y=135.0, raw=[193, 200])], watch=[1])
test('U5-01-shrink-356', 'U5-01', 'Shrinking platform with Scale Stick', level([PLAT(15, 3, k356=1), T1(**SH)]), [run('ride', 460, y=165.0, raw=[193, 200])], watch=[1])
test('U5-01-grow-356', 'U5-01', 'Growing platform with Scale Stick', level([PLAT(15, 1, k356=1), T1(**GR)]), [run('ride', 460, y=135.0, raw=[193, 200])], watch=[1])
test('U5-01-up', 'U5-01', 'Upside-down rider, shrinking platform', level([PLAT(300, 3), T1(**SH)], kA11=1), [run('ride', 460, y=330.0)], watch=[1])
test('U5-01-up-grow', 'U5-01', 'Upside-down rider, growing platform', level([PLAT(300, 1), T1(**GR)], kA11=1), [run('ride', 460, y=360.0)], watch=[1])

for tag, kw, h in (('-1', {}, {}), ('-1-kA33', {}, {'kA33': 1}), ('-0.5', {'128': -0.5}, {})):
    test(f'U5-06{tag}', 'U5-06', f'Block with negative scale {tag}', level([obj(1, 300, 15, {'128': -1, '129': 1, **kw})], **h),
         [run('run', 260, death='pass'), run('jump', 260, tap(142), death='pass')])

test('C5-12', 'C5-12', 'Mini cube at a normal-size portal', level([obj(99, 300, 45)], kA3=1), [run(f'x {x}', 225, x=x) for x in (0.0, 0.25, 0.5, 0.75, 1.0)])

# C5-14: 24 steps after a flip the clock difference is just below 0.1 or not, depending on the step: below in steps 70 to 480,
# equal in 31, 32 and 69, above in 33 to 68 and from 481 on. So the same head hit is made in chosen steps k. The cube jumps
# 28 steps earlier (ramp) or 32 steps earlier (block) from the same place.
CLK = [40, 50, 60, 68, 69, 70, 100, 300, 470, 479, 480, 481, 482, 490, 520]
back = lambda k, d, x: round(x - 1.298250437 * (k - d + 1), 3)
hit24 = lambda d, x: [run(f'step {k}', k + 6, tap(k - d), x=back(k, d, x), w=[[k - 4, k + 4, 'flipT', 'now-24']]) for k in CLK]
test('C5-14', 'C5-14', 'Head hits a ceiling ramp exactly 24 steps after a flip', level([obj(289, 800, 90, k5=1)]), hit24(28, 767.335))
test('C5-14-block', 'C5-14', 'Head hits a block exactly 24 steps after a flip', level([obj(1, 800, 90)]), hit24(32, 755.0))

test('C4-09', 'C4-09', 'Spider portal above the ground', level([obj(1331, 600, 255)], **mode('ship')), [run('hold', 470, [[0, 1], [441, 0]])])
for m in ('ship', 'ball', 'ufo', 'wave', 'swing'):
    test(f'C4-09-{m}', 'C4-09', f'{m} portal above the ground', level([obj(PORTAL[m], 600, 255)], **mode('ship')), [run('hold', 470, [[0, 1], [441, 0]])])

for k37 in (0, 1):
    test(f'U6-04-{k37}', 'U6-04', f'Gravity portal at a teleport exit, Dynamic Level Height {k37}', level([obj(747, 300, 45, k54=200), obj(11, 300, 245)], **({'kA37': 1} if k37 else {})), [run('run', 240)])

SPK, TOG = obj(8, 300, 15, k57=1), obj(1049, 312, 15, k11=1, k51=1, k56=0)
test('U7-10-a', 'U7-10', 'Touch toggle and spike in one pass, spike placed first', level([SPK, TOG]), [run('run', 260)], watch=[1])
test('U7-10-b', 'U7-10', 'Touch toggle and spike in one pass, toggle placed first', level([TOG, SPK]), [run('run', 260)], watch=[1])

test('C1-04', 'C1-04', 'Block locked to the player in y', level([obj(1, 300, 600, k57=1), obj(901, 60, 15, k51=1, k59=1, k10=5)]), [run('jump', 230, tap(100))], watch=[1])
test('C1-04-fast', 'C1-04', 'The same with a fast start speed', level([obj(1, 300, 600, k57=1), obj(901, 60, 15, k51=1, k59=1, k10=5)]),
     [run(f'vy {v}', 130, w=[[100, 100, 'vy', v]]) for v in (15.0, 17.0, 18.0, 20.0, 30.0)], watch=[1])

MOV = [obj(1, 900, 45, k57=1), obj(1, 960, 45, k57=2), obj(1, 1020, 45, k57=3), obj(1, 1080, 45, k57=4), obj(1, 960, 165, k57=5),
       obj(901, 60, 15, k51=1, k28=0, k29=60, k10=0.5), obj(1346, 60, 45, k51=2, k68=90, k71=5, k10=0.5),
       obj(2067, 60, 75, k51=3, k150=2, k151=2, k10=0.5), obj(3006, 60, 105, k51=4, k138=1, k222=300, k237=30, k239=30)]
test('U1-05', 'U1-05', 'Move, Rotate, Scale and Area Move: 4 steps or 1 step per frame', level(MOV), [run('60 fps', 260), run('240 fps', 260, fps=240)], watch=[1, 2, 3, 4], log=['phases'])

EXITS = [obj(1, 600, y, k57=1) for y in (200, 300, 400, 500, 600)]
test('U6-01', 'U6-01', 'Teleport with five possible exits', level([obj(2902, 300, 45, k51=1)] + EXITS),
     [run(f'try {i}', 235) for i in range(20)] + [run(f'fresh {i}', 235, reload=1) for i in range(4)] + [run(f'seed 12345, {i}', 235, seed=12345) for i in range(3)], log=['rand'])

for k3 in (0, 1):
    test(f'C4-06-{k3}', 'C4-06', f'Cube spin after a ramp launch, mini {k3}', level([obj(289, 600, 15)], kA3=k3), [run('run', 520, raw=[455, 475])])

test('U7-01', 'U7-01', 'Second dual in one level', level([obj(286, 300, 45), obj(287, 450, 45), obj(286, 600, 45)]), [run('run', 460, raw=[433, 436]), run('jumping', 460, [[250, 1], [440, 0]])])
for m in ('cube', 'robot'):
    test(f'U7-12-{m}', 'U7-12', f'Level that starts in a {m} dual', level(**mode(m, kA8=1)), [run('run', 300)])
test('U8-05', 'U8-05', 'Player 2 ends the dual', level(row(0, 600, 240) + [obj(287, 300, 200)], kA8=1), [run('run', 260, raw=[200, 215])])

test('C1-03', 'C1-03', 'How often the level end is checked', level(end=(600, 300)), [run('60 fps', 780), run('240 fps', 780, fps=240)], log=['phases'])
test('U7-05', 'U7-05', 'End trigger in front of a spike', level([obj(3600, 450, 15, k51=9), obj(1, 900, 195, k57=9), obj(8, 480, 15)]), [run('run', 700, death='real')], log=['phases'])
test('U7-05-instant', 'U7-05', 'End trigger with Instant on', level([obj(3600, 450, 15, k51=9, k487=1), obj(1, 900, 195, k57=9), obj(8, 480, 15)]), [run('run', 700, death='real')])

test('U3-03', 'U3-03', 'Press and release with the same timestamp', level(**mode('ufo')),
     [run('P R P R', 90, cos=1, y=300.0, q=[[60, 1.5, 1], [60, 1.5, 0], [60, 1.5, 1], [60, 1.5, 0]]), run('P R', 90, cos=1, y=300.0, q=[[60, 1.5, 1], [60, 1.5, 0]]),
      run('R P', 90, cos=1, y=300.0, q=[[60, 1.5, 0], [60, 1.5, 1]])], log=['queue'])

for d in (0.5, 0.25, 0.1, 0.05, 0.01):
    test(f'U5-04-{d}', 'U5-04', f'Ramp that sinks 60 units in {d} s', level(row(0, 270, 45) + [obj(291, 315, 45, k4=1, k57=1), obj(901, 285, 15, k51=1, k28=0, k29=-60, k10=d)]), [run('run', 330, y=165.0)], watch=[1])

# ------------------------------------------------------------------------------------------------ ranks 49 to 73

test('C5-03-a', 'C5-03', 'Two uphill ramps touched at once', level([obj(289, 300, 15), obj(289, 330, 45)]), [run('start', 6, x=300.0, y=133.0)])
test('C5-03-b', 'C5-03', 'Two ceiling ramps touched at once', level([obj(289, 300, 45, k4=1, k5=1), obj(289, 330, 75, k4=1, k5=1)]), [run('start', 6, x=325.0, y=137.0)])
test('C5-02', 'C5-02', 'Wall of a ramp behind a player who goes left', level([obj(289, 600, 15, k4=1)], kA20=1), [run('start', 6, x=580.0, y=125.0)])

test('U5-03-a', 'U5-03', 'Block turned by 45 degrees', level([obj(1, 300, 45, k6=45)], kA41=1), [run('fall', 80, x=230.0, y=250.0)])
for k41 in (1, 0):
    test(f'U5-03-{"b" if k41 else "c"}', 'U5-03', f'Block turned by a trigger, Allow Static Rotate {k41}',
         level([obj(1, 300, 45, k57=1), obj(1346, 240, 15, k51=1, k68=45, k10=0.1)], **({'kA41': 1} if k41 else {})), [run('fall', 80, x=230.0, y=250.0)], watch=[1])

for i, name in ((8, 'spike'), (1, 'block')):
    for ldm in (0, 1):
        test(f'U5-02-{name}-{ldm}', 'U5-02', f'High Detail {name}, Low Detail {ldm}', level([obj(i, 300, 15, k103=1)]), [run('run', 230)], ldm=ldm)

test('C4-04', 'C4-04', 'World ceiling', level(), [run('y 2795', 70, w=[[60, 60, 'y', 2795.0], [60, 60, 'vy', 0.0]]), run('y 2805', 70, w=[[60, 60, 'y', 2805.0], [60, 60, 'vy', 0.0]])])

AF = lambda **k: level([obj(1, 300, 135, k57=1), obj(3016, 150, 15, k51=1, k138=1, **k)])
for tag, k in (('mode0', {}), ('mode1', dict(k367=1, k334=1.0)), ('mode2', dict(k367=2)), ('mode0-speed', dict(k298=2.0, k300=1.0)), ('mode1-limits', dict(k367=1, k334=0.5, k298=3.0)),
               ('mode2-steer', dict(k367=2, k298=3.0, k316=0.5)), ('mode0-xonly', dict(k306=1)), ('mode0-yonly', dict(k307=1))):
    test(f'U7-06-{tag}', 'U7-06', f'Advanced Follow, {tag}', AF(**k), [run('no jump', 600), run('one jump', 600, tap(200))], watch=[1], log=['rand'])

# Keyframes: how the game builds a path from the points has no readable source, so each option is measured alone
def KF(points, block=None, **trigger):
    out = [obj(1, 450, 135, k57=1) if block is None else block]
    for i, (x, y, k) in enumerate(points): out.append(obj(3032, x, y, **{**dict(k57=2, k51=1, k373=1, k30=1, k85=2, k10=0.5, k379=1, k524=1), **({'k374': i} if i else {}), **k}))
    return level(out + [obj(3033, 150, 15, **{**dict(k76=2, k520=1, k521=1, k545=1, k522=1, k523=1, k546=1), **trigger})])
LINE = [(450, 300, {}), (510, 330, {}), (570, 270, {}), (600, 360, {})]
def each(**k): return [(x, y, dict(o, **k)) for x, y, o in LINE]
for tag, points, trigger in (('two', LINE[:2], {}), ('line', LINE, {}), ('curve', each(k378=1), {}), ('curve-first', [(450, 300, dict(k378=1))] + LINE[1:], {}),
                             ('loop', [(450, 300, dict(k376=1))] + LINE[1:], {}), ('curve-loop', [(450, 300, dict(k378=1, k376=1))] + [(x, y, dict(k378=1)) for x, y, _ in LINE[1:]], {}),
                             ('reference', [LINE[0], (510, 330, dict(k375=1)), LINE[2], LINE[3]], {}), ('proximity', each(k377=1), {}), ('turn', [(x, y, dict(k6=a)) for (x, y, _), a in zip(LINE, (0, 90, 200, 30))], {}),
                             ('scale', [(x, y, dict(k128=a, k129=a)) for (x, y, _), a in zip(LINE, (1, 2, 0.5, 1.5))], {}), ('mods', LINE, dict(k520=2, k521=0.5, k545=2)), ('target', LINE, dict(k51=1)), ('centre', LINE, dict(k51=1, k71=1))):
    test(f'T7-113-{tag}', 'T7-113', f'Keyframes, {tag}', KF(points, **trigger), [run('run', 760)], watch=[1])
for way in (0, 1, 2): test(f'T7-113-time{way}', 'T7-113', f'Keyframes, time mode {way}', KF([(x, y, dict(k10=t, k379=way)) for (x, y, _), t in zip(LINE, (0.5, 1, 0.25, 0.5))]), [run('run', 760)], watch=[1])
for ease in (0, 1, 4, 18): test(f'T7-113-ease{ease}', 'T7-113', f'Keyframes, easing {ease}', KF(each(k30=ease)), [run('run', 760)], watch=[1])

# What the replica has no source for: aiming and dynamic Rotates, dynamic Moves, camera locks, skewed Scales, Areas around other points
A3 = [obj(1, 450, 135, k57=1), obj(1, 540, 135, k57='1.4'), obj(1, 450, 135, k57=2), obj(1, 750, 285, k57=3)]
UP = obj(901, 210, 45, k51=3, k28=0, k29=-120, k10=1)
def lack(tag, card, title, things, end=600, watch=(1, 2, 3), **header): test(f'{card}-{tag}', card, title, level(things, **header), [run('run', end), run('one jump', end, tap(200))], watch=list(watch))
for tag, k in (('aim', dict(k100=1, k401=3)), ('aim-player', dict(k100=1, k138=1)), ('aim-offset', dict(k100=1, k401=3, k402=45)), ('follow', dict(k394=1, k401=3)), ('aim-slow', dict(k100=1, k401=3, k10=1, k30=1, k85=2)),
               ('dynamic', dict(k100=1, k397=1, k401=3, k10=2)), ('dynamic-player', dict(k100=1, k397=1, k138=1, k10=2)), ('dynamic-ease', dict(k100=1, k397=1, k401=3, k10=2, k403=10)),
               ('dynamic-forever', dict(k100=1, k397=1, k138=1, k10=-1)), ('dynamic-follow', dict(k394=1, k397=1, k138=1, k10=2)), ('dynamic-limits', dict(k100=1, k397=1, k138=1, k10=-1, k516=1, k518=3))):
    lack('rotate-' + tag, 'U7-07', 'Rotate, ' + tag, A3 + [UP, obj(1346, 150, 15, **{**dict(k51=1, k71=2, k10=0), **k})])
for tag, k in (('player', dict(k138=1, k10=1)), ('player-slow', dict(k138=1, k10=3, k403=20)), ('forever', dict(k138=1, k10=-1, k403=10)), ('x', dict(k71=3, k10=2, k101=1)), ('y', dict(k71=3, k10=2, k101=2)), ('ease', dict(k71=3, k10=2, k30=1, k85=2)), ('far', dict(k71=3, k10=2, k394=1, k100=0, k396=60))):
    lack('dynamic-' + tag, 'U7-07', 'Dynamic Move, ' + tag, A3 + [UP, obj(901, 150, 15, **{**dict(k51=1, k100=1, k397=1), **k})])
for tag, k, more in (('x', dict(k141=1), []), ('y', dict(k142=1), []), ('x-half', dict(k141=1, k143=0.5), []), ('zoom', dict(k141=1, k142=1), [obj(1913, 300, 15, k371=0.7, k10=1)]), ('offset', dict(k141=1, k142=1), [obj(1916, 300, 15, k28=30, k29=30, k10=1)])):
    lack('camera-' + tag, 'T7-90', 'Move locked to the camera, ' + tag, A3 + more + [obj(1, 330 + 30 * i, 15 + 30 * i) for i in range(5)] + [obj(901, 150, 15, **{**dict(k51=1, k10=1.5, k143=1, k144=1), **k})])
for tag, k in (('skew-x', dict(k450=30)), ('skew-y', dict(k451=30)), ('only-move', dict(k150=2, k151=2, k133=1)), ('relative-turn', dict(k150=2, k151=1, k452=1)), ('relative-scale', dict(k150=2, k151=2, k577=1))):
    lack('scale-' + tag, 'U7-07', 'Scale, ' + tag, [obj(1, 450, 135, k57=1), obj(1, 540, 135, k57=1, k6=30), obj(1, 480, 165, k57=2, k6=45), obj(2067, 150, 15, **{**dict(k51=1, k71=2, k150=1, k151=1, k10=1), **k})])

# Edit Advanced Follow
for tag, k in (('velocity', dict(k566=0.5, k568=2)), ('stop', dict(k566=0, k568=0)), ('push', dict(k566=1, k568=1, k300=3, k563=90))):
    test(f'U7-06-edit-{tag}', 'U7-06', f'Edit Advanced Follow, {tag}', level([obj(1, 300, 135, k57=1), obj(3016, 150, 15, k51=1, k138=1, k367=1, k334=1.0), obj(3660, 450, 15, k51=1, **k)]), [run('run', 600)], watch=[1], log=['rand'])
test('U7-06-retarget', 'U7-06', 'Change Advanced Follow target', level([obj(1, 300, 135, k57=1), obj(1, 900, 300, k57=2), obj(3016, 150, 15, k51=1, k138=1, k57=3, k361=20), obj(3661, 450, 15, k51=3, k71=2)]), [run('run', 600)], watch=[1, 2])
test('U7-06-group', 'U7-06', 'Advanced Follow of a group', level([obj(1, 300, 135, k57=1), obj(1, 900, 300, k57=2), obj(3016, 150, 15, k51=1, k71=2, k361=20)]), [run('run', 600)], watch=[1, 2])
test('U7-06-range', 'U7-06', 'Advanced Follow with a reach', level([obj(1, 450, 135, k57=1), obj(3016, 150, 15, k51=1, k138=1, k308=150, k361=10)]), [run('run', 600)], watch=[1])

DM = dict(k51=1, k71=2, k10=1)
B12 = [obj(1, 450, 105, k57=1), obj(1, 600, 195, k57=2)]
test('U7-07-a', 'U7-07', 'Move in direction mode', level(B12 + [obj(901, 150, 15, k394=1, k396=90, **DM)]), [run('run', 500)], watch=[1, 2])
test('U7-07-b', 'U7-07', 'Move to a target that moves (dynamic)', level(B12 + [obj(901, 150, 15, k100=1, k397=1, **DM), obj(901, 150, 45, k51=2, k28=0, k29=90, k10=1)]), [run('run', 500)], watch=[1, 2])
test('U7-07-b2', 'U7-07', 'The same without dynamic', level(B12 + [obj(901, 150, 15, k100=1, **DM), obj(901, 150, 45, k51=2, k28=0, k29=90, k10=1)]), [run('run', 500)], watch=[1, 2])
test('U7-07-c', 'U7-07', 'Area Rotate', level([obj(8, 450, 105, k57=1), obj(1, 480, 105, k57=1), obj(3007, 150, 15, k51=1, k138=1, k270=90, k222=300)]), [run('run', 500)], watch=[1])

COL = [obj(1, 300, y) for y in (300, 330, 360, 390)]
RG = lambda x, **k: obj(2900, x, 15, k166=3, k167=1, **k)
test('C5-08', 'C5-08', 'Landing on a wall in rotated gameplay', level(COL + [RG(450)]), [run('fall', 380, w=[[360, 360, 'x', 321.0], [360, 360, 'y', 359.0], [360, 360, 'vy', -13.4]], raw=[359, 364])])
test('C7-04', 'C7-04', 'Rotate Gameplay with Edit Velocity', level([RG(450, k169=1, k582=1, k583=2)]), [run('run', 370, raw=[345, 349])])
test('C7-04-plain', 'C7-04', 'Rotate Gameplay without it', level([RG(450)]), [run('run', 370, raw=[345, 349])])

test('C6-01-a', 'C6-01', 'Dash orb with rotation x -30 and y 150', level([obj(1704, 300, 45, k131=-30, k132=150)]), [run('hold', 300, [[230, 1], [290, 0]])])
test('C6-01-b', 'C6-01', 'Dash orb with plain rotation -30', level([obj(1704, 300, 45, k6=-30)]), [run('hold', 300, [[230, 1], [290, 0]])])
test('C6-01-c', 'C6-01', 'Dash orb flipped in x', level([obj(1704, 300, 45, k6=-30, k4=1)]), [run('hold', 300, [[230, 1], [290, 0]])])

RD = lambda rot: level([obj(1704, 300, 45), obj(2902, 420, 45, k51=1, k591=1), obj(1007, 450, 195, k57=1, k6=rot)])
test('U8-08', 'U8-08', 'Dash turned to 80 degrees by a teleport', RD(10), [run('hold', 340, [[230, 1], [330, 0]], raw=[300, 313])])
test('C6-02', 'C6-02', 'Dash turned to 30 degrees by a teleport', RD(60), [run('hold', 340, [[230, 1], [330, 0]], raw=[300, 313])])
test('C6-02-neg', 'C6-02', 'Dash turned to -30 degrees by a teleport', RD(120), [run('hold', 340, [[230, 1], [330, 0]], raw=[300, 313])])

test('U4-02', 'U4-02', 'Wave on the band floor during a zoom', level([obj(1913, 900, 15, k371=0.7, k10=2)], **mode('wave', kA11=1)), [run('hold', 1210, [[0, 1]])])
test('U4-02-ship', 'U4-02', 'Ship on the band floor during a zoom', level([obj(1913, 900, 15, k371=0.7, k10=2)], **mode('ship')), [run('rest', 1210)])

test('C5-13', 'C5-13', 'Ramp launch under a timewarp', level([obj(1935, 60, 15, k120=0.5), obj(291, 600, 15)]), [run('run', 1010)])
test('C5-13-1', 'C5-13', 'Ramp launch without a timewarp', level([obj(291, 600, 15)]), [run('run', 520)])

test('C7-03', 'C7-03', 'Rotate and Scale on one group', level([obj(1, 300, 195, k57=1), obj(1, 360, 195, k57=2), obj(1346, 60, 15, k51=1, k68=90, k71=2, k10=1), obj(2067, 60, 45, k51=1, k150=2, k151=1, k71=2, k10=1)]),
     [run('run', 300)], watch=[1, 2], log=['phases'])
for k40 in (0, 1):
    test(f'U7-11-{k40}', 'U7-11', f'Move to a group of two, 2.2 Changes {k40}', level([obj(1, 450, 300, k57=1), obj(1, 600, 105, k57=2), obj(1, 600, 195, k57=2), obj(901, 150, 15, k51=1, k71=2, k100=1, k10=0)], **({'kA40': 1} if k40 else {})),
         [run(f'try {i}', 130) for i in range(6)], watch=[1], log=['rand'])

DL = [obj(2899, 150, 15, k160=1), obj(286, 300, 45)]
test('C7-01', 'C7-01', 'Two balls that meet in a dual', level(DL, **mode('ball', kA32=1)), [run('run', 230, raw=[202, 208])])
test('C7-01-linked', 'C7-01', 'The same without Unlink Dual Gravity', level([DL[1]], **mode('ball', kA32=1)), [run('run', 230)])

for tag, k in (('touch', dict(k11=1, k201=1)), ('plain', {}), ('p1', dict(k138=1)), ('p2', dict(k200=1)), ('both', dict(k138=1, k200=1))):
    test(f'C7-05-{tag}', 'C7-05', f'Gravity trigger in a dual: {tag}', level([obj(2066, 300, 15, k148=0.5, **k)], kA8=1), [run('run', 260)])

test('U7-02', 'U7-02', 'Mode portals in a dual without linked gravity', level([DL[0], obj(11, 300, 45), obj(12, 330, 45), obj(13, 360, 45)], **mode('ship', kA8=1)), [run('run', 280)])
test('U7-02-linked', 'U7-02', 'The same with linked gravity', level([obj(11, 300, 45), obj(12, 330, 45), obj(13, 360, 45)], **mode('ship', kA8=1)), [run('run', 280)])

CEIL = row(15, 1800, 255)
test('U7-03-death1', 'U7-03', 'Two players: spike for player 1', level(CEIL + [obj(8, 300, 15)], kA8=1, kA10=1), [run('run', 500, death='real')])
test('U7-03-death2', 'U7-03', 'Two players: spike for player 2', level(CEIL + [obj(8, 300, 225, k6=180)], kA8=1, kA10=1), [run('run', 500, death='real')])
test('U7-03-hold', 'U7-03', 'Two players: held jumps', level(CEIL, kA8=1, kA10=1),
     [run('holds', 1200, [[120, 1, 2], [360, 0, 2], [480, 1, 1], [720, 0, 1], [840, 1, 1], [840, 1, 2], [1080, 0, 1], [1080, 0, 2]])])
test('U7-03-orb', 'U7-03', 'Two players: whose press fires which orb', level(CEIL + [o for x in (300, 600, 900) for o in (obj(36, x, 45, k57=1), obj(36, x, 195, k57=1))], kA8=1, kA10=1),
     [run('presses', 800, tap(218, 20, 1) + tap(449, 20, 2) + tap(680, 20, 1) + tap(680, 20, 2))], watch=[1])

for v in (0, -1, 0.5, 2):
    test(f'U7-08-{v}', 'U7-08', f'Gravity trigger with value {v}', level([obj(2066, 150, 15, k148=v)]), [run('jump', 600, tap(200))])

SPOS = lambda y=705, **k: obj(31, 300, y, {'kA2': 0, 'kA3': 0, 'kA8': 0, 'kA4': 0, 'kA9': 1, 'kA10': 0, 'kA11': 0, 'kA22': 0, **k})
for m in ('ship', 'ball', 'spider', 'wave'):
    test(f'U4-03-{m}', 'U4-03', f'Start Position high up, {m}', level([SPOS(kA2=MODES[m])]), [run('start', 40, raw=[0, 3])])

SG = [obj(1, 0, 195, k57=5, k121=1)]
test('U7-04-51', 'U7-04', 'Start key kA51 = 5', level(SG, kA8=1, kA51=5), [run('start', 20)])
test('U7-04-52', 'U7-04', 'Start key kA52 = 8', level(kA52=8), [run('start', 20)])
test('U7-04-49', 'U7-04', 'Start key kA49 = 1 as a ship', level(kA49=1, kA2=1), [run('start', 20)])
test('U7-04-54', 'U7-04', 'Start key kA54 = 5', level(SG, kA54=5), [run('start', 20)])
test('U7-04-36', 'U7-04', 'Start key kA36 = 5 (spawn group, for comparison)', level(SG, kA36=5), [run('start', 20)])
SG3 = [obj(1, 300, 195, k57=5, k121=1)]
for tag, k in (('51', dict(kA8=1, kA51=5)), ('52', dict(kA52=8)), ('49', dict(kA49=1, kA2=1)), ('54', dict(kA54=5))):
    test(f'U7-04-sp{tag}', 'U7-04', f'The same key kA{tag} in a Start Position', level(SG3 + [SPOS(15, **k)]), [run('start', 20)])

# ------------------------------------------------------------------------------------------------ ranks 73 to 87

far = level(end=(60000, 15))
test('C1-02', 'C1-02', 'Steps per frame over 10,000 frames', far, [run(f'{fps} fps', int(10000 * 240 / fps) + 8, fps=fps) for fps in (60, 144, 165)] + [run('75 fps', 4000, fps=75)], log=['frames', 'quiet'])
test('U1-01', 'U1-01', 'How frame time is cut into steps', flat, [run('calls', 20, delta=[[v, 20] for v in (0.0010, 0.0020, 0.0021, 0.0025, 0.0042, 1 / 60, 1 / 144)] + [[v, 1] for v in (0.1, 0.25, 0.5, 1.0, 5.0)])], log=['frames'])
test('U1-02', 'U1-02', 'One very long frame', flat, [run(f'{s} s', 240 + int(s * 240) + 40, dt=[[240, s]]) for s in (0.1, 0.25, 0.5, 1.0, 5.0)], log=['frames'])

for m in ('ufo', 'ship'):
    test(f'U3-05-{m}', 'U3-05', f'Key and mouse at once, {m}', level(**mode(m)),
         [run('key held, click', 220, y=200.0, keys=[[100, 'key', 1], [132, 'mouse', 1], [160, 'mouse', 0], [192, 'key', 0]]),
          run('mouse held, key', 220, y=200.0, keys=[[100, 'mouse', 1], [132, 'key', 1], [160, 'key', 0], [192, 'mouse', 0]])], log=['queue'])

test('C5-06', 'C5-06', 'Riding a ramp that sinks', level([obj(289, 300, 60, k128=4, k129=4, k57=1), obj(901, 300, 15, k51=1, k28=0, k29=-240, k10=0.5)]), [run('run', 300)], watch=[1])
test('C5-04', 'C5-04', 'Wave meets a floor ramp', level([obj(289, 600, 15)], **mode('wave')), [run('run', 470)])
test('C5-09', 'C5-09', 'F block: push after the flip', level([obj(2866, 450, 75, k128=20, k129=5)] + row(300, 600, 75)), [run('jump', 320, tap(280))])
test('C5-10', 'C5-10', 'Falling ceiling hits a falling cube', level([obj(1859, 345, 60, k128=10, k129=6)] + row(270, 420, 177, k57=1) + [obj(901, 240, 15, k51=1, k28=0, k29=-120, k10=0.5)]), [run('jump', 280, tap(200))], watch=[1])
test('U8-02', 'U8-02', 'World floor grace of a Free Mode wave', level([obj(660, 120, 45, k111=1), obj(11, 300, 45), obj(8, 296, 15), obj(8, 306, 15)]), [run('hold', 260, [[218, 1]])])

for rot in (0, 45, 90, 135):
    test(f'U6-05-{rot}', 'U6-05', f'Redirect Force in rotated gameplay, exit turned {rot}',
         level([RG(300), obj(2902, 301, 95, k51=1, k347=1, k350=1, k348=0, k349=0), obj(1007, 600, 300, k57=1, k6=rot)]), [run('run', 270)])

test('C2-02', 'C2-02', 'Leaving the wave mode', level([obj(660, 300, 45), obj(12, 450, 175)]), [run('hold', 350, [[207, 1], [340, 0]])])
test('C2-01', 'C2-01', 'Cap of the slope jump', level([obj(289, 600, 60, k128=4, k129=4)]), [run('jump', 460, tap(450), w=[[450, 450, 'vy', '0x400edd9f7b638137', 'set2']]), run('plain', 460, tap(450))])
test('C5-05', 'C5-05', 'Speed along a ramp', level([obj(289, 600, 15)]), [run('run', 470, raw=[439, 447])])

# ------------------------------------------------------------------------------------------------ reference recordings

# Every mode, size and speed on flat ground with one press pattern: a simulator must reproduce these bit for bit.
PAT = tap(40, 30) + tap(100) + tap(140, 60) + tap(230, 4) + tap(260, 110) + tap(380) + tap(384) + tap(388, 12) + tap(420, 40)
for m in MODES:
    for mini in (0, 1):
        for sp in SPEEDS:
            test(f'REC-{m}{"-mini" if mini else ""}-{sp}', 'REC', f'Reference run: {m}{" mini" if mini else ""}, speed {sp}', level(**mode(m, kA3=mini, kA4=SPEEDS[sp][0])), [run('pattern', 500, PAT)])

ORBS = [('yellow', 36), ('pink', 141), ('red', 1333), ('blue', 84), ('green', 1022), ('black', 1330), ('spider', 3004), ('dash', 1704), ('dash gravity', 1751)]
PADS = [('yellow', 35), ('pink', 140), ('red', 1332), ('blue', 67), ('spider', 3005)]
for m in MODES:
    for mini in (0, 1):
        s = '-mini' if mini else ''
        lo = level([obj(i, 600 * (n + 1), 30) for n, (_, i) in enumerate(ORBS)], end=(8000, 15), **mode(m, kA3=mini))
        k = first(600 - 10, 480.0)[0]
        test(f'REC-orbs-{m}{s}', 'REC', f'Reference: every orb, {m}{s}', lo, [run(name, 200, [[k, 1], [k + 30, 0]], x=600.0 * (n + 1) - 120) for n, (name, _) in enumerate(ORBS)])
        lp = level([obj(i, 600 * (n + 1), 2) for n, (_, i) in enumerate(PADS)], end=(8000, 15), **mode(m, kA3=mini))
        test(f'REC-pads-{m}{s}', 'REC', f'Reference: every pad, {m}{s}', lp, [run(name, 200, x=600.0 * (n + 1) - 120) for n, (name, _) in enumerate(PADS)])

# ------------------------------------------------------------------------------------------------ found while building the replica

# X1: Moves and Follows do not change the x of triggers and speed portals (shouldLockX is only known from 2.2081).
SHIFT = lambda *o: level([*o, obj(901, 60, 15, k51=1, k28=90, k29=0, k10=0.2)])
test('X1-speed', 'X1', 'Speed portal whose group is moved right', SHIFT(obj(202, 450, 45, k57=1)), [run('run', 460)], watch=[1])
test('X1-touch', 'X1', 'Touch trigger whose group is moved right', SHIFT(obj(1049, 450, 15, k57=1, k11=1, k51=2, k56=0), obj(1, 900, 195, k57=2)), [run('run', 460)], watch=[1, 2])
test('X1-orb', 'X1', 'Orb whose group is moved right (control)', SHIFT(obj(36, 450, 45, k57=1)), [run('press', 460, [[360, 1], [440, 0]])], watch=[1])
test('X1-follow', 'X1', 'Follow of a leader at a fractional place', level([obj(1, 300.3, 195.7, k57=1), obj(1, 450, 195, k57=2), obj(202, 600, 195, k57=2), obj(901, 60, 15, k51=1, k28=33.3, k29=21.7, k10=0.5), obj(1347, 60, 45, k51=2, k71=1, k72=0.7, k73=0.3, k10=1)]), [run('run', 400)], watch=[1, 2])

# X2: hit boxes and dash orbs with separate x (131) and y (132) rotation.
for tag, k in (('plain', {}), ('6', {'k6': 90}), ('131', {'k131': 90, 'k132': -270}), ('skew', {'k131': 90, 'k132': 0}), ('skew45', {'k131': 45, 'k132': 0})):
    test(f'X2-{tag}', 'X2', f'Gravity portal over the floor, rotation {tag}', level([obj(11, 450, 65, **k)]), [run('run', 420)], log=['obb'])
for tag, k in (('270', {'k131': 270, 'k132': -90}), ('plain270', {'k6': 270}), ('flip', {'k131': -270, 'k132': 90, 'k5': 1})):
    test(f'X2-dash-{tag}', 'C6-01', f'Tapped and held dash orb, rotation {tag}', level([obj(1704, 450, 30, **k)], **mode('wave')), [run('hold', 420, [[330, 1], [390, 0]]), run('tap', 420, tap(340, 2))])

# X3: an angled dash through a mode portal.
for m in MODES:
    test(f'X3-{m}', 'X3', f'Dash at 30 degrees into a {m} portal', level([obj(1704, 450, 45, k6=-30), obj(PORTAL[m], 600, 110), obj(1, 660, 195, k6=20, k57=3)], kA41=1), [run('hold', 540, [[330, 1], [520, 0]])], log=['obb'])

# X4: a size portal and a turned object right behind it: does the turned test in the same pass see the old or the new size?
for d in (13, 14, 14.5, 15, 16):
    test(f'X4-{d}', 'X4', f'Turned gravity portal {d} units behind a size portal', level([obj(101, 450, 45), obj(11, 450 + d, 45, k6=30)], kA41=1), [run('run', 420)], log=['obb'])

# X5: rotated gameplay in a dual.
test('X5', 'X5', 'Rotate Gameplay in a dual', level([obj(286, 300, 45), obj(2900, 450, 15, k166=3, k167=1)]), [run('run', 460, raw=[345, 349]), run('jump', 460, [[300, 1], [330, 0]])])
test('X5-2p', 'X5', 'The same with two players', level([obj(286, 300, 45), obj(2900, 450, 15, k166=3, k167=1)], kA10=1), [run('run', 460, [[300, 1], [310, 1, 2], [330, 0], [340, 0, 2]])])

# X6: a group locked to the player's height during a dash of more than 4 units a step, and what player 2 keeps from an earlier dual.
LOCK = [obj(1, 300, 600, k57=1), obj(901, 60, 15, k51=1, k59=1, k10=20)]
for w, kA4 in ((0.9, 0), (1.1, 2), (1.6, 4)):
    test(f'X6-{w}', 'C1-04', f'Locked group during a steep dash at speed {w}', level(LOCK + [obj(1704, 450, 45, k6=-90)], kA4=kA4), [run('hold', first(450, 0.0, w)[0] + 60, [[first(430, 0.0, w)[0], 1], [first(430, 0.0, w)[0] + 40, 0]])], watch=[1])
test('X6-orb', 'U7-01', 'Orb of an earlier dual', level([obj(286, 300, 45), obj(1751, 345, 60, k57=1, k6=30), obj(287, 360, 45), obj(1049, 400, 15, k51=1, k56=0), obj(286, 750, 45)], kA10=1), [run(f'press at {k}', 620, [[k, 1, 2], [k + 15, 0, 2]]) for k in range(546, 554)])

# X7: steps of 1/2000 s, which a Timewarp of 0.12 makes in the game itself.
SLOW = obj(1935, 0, 300, k120=0.12)
PRESSES = [i for a, b in ((150, 420), (700, 760), (1200, 1900), (2300, 2302), (2600, 3100)) for i in ([a, 1], [b, 0])]
for m in MODES:
    for mini in (0, 1):
        test(f'X7-{m}' + ('-mini' if mini else ''), 'X7', f'Steps of 1/2000 s: {m}' + (', mini' if mini else ''), level([SLOW], **mode(m, kA3=mini)), [run('presses', 3600, PRESSES)])
test('X7-dual', 'X7', 'Steps of 1/2000 s in a dual', level([SLOW, obj(286, 150, 45)], kA10=1), [run('presses', 3600, PRESSES + [[1000, 1, 2], [1500, 0, 2]])])
test('X7-slope', 'X7', 'Steps of 1/2000 s over ramps', level([SLOW, obj(289, 300, 15), obj(1, 330, 15), obj(291, 600, 15), obj(1, 660, 15)]), [run('run', 5200), run('jump', 5200, [[2100, 1], [2200, 0]])])
test('X7-things', 'X7', 'Steps of 1/2000 s: pads, orbs, moves', level([SLOW, obj(35, 200, 2), obj(36, 330, 75), obj(1704, 500, 60, k6=-20), obj(1, 800, 105, k57=1), obj(901, 100, 15, k51=1, k28=60, k29=30, k10=0.5)]), [run('presses', 6000, [[2050, 1], [2100, 0], [3150, 1], [3700, 0]])], watch=[1])

# X8: who takes numbers from the generator of the random triggers. The teleport at x 600 writes its state down; the state after the reset is there too.
PAIR = [obj(1, 900, 600, k57=5), obj(1, 960, 600, k57=5)]
FAR = [obj(1, 900, 700, k57=6), obj(1, 960, 700, k57=6)]
def draws(tag, title, things, **header): test(f'X8-{tag}', 'X8', 'Random numbers taken by ' + title, level(things + [obj(747, 600, 45, k54=0)], **header), [run(f'try {i}', 480) for i in range(2)], log=['rand'])
draws('nothing', 'nothing', PAIR)
draws('particles', 'Spawn Particles at a group of two', PAIR + [obj(3608, 150, 15, k51=9, k71=5)])
draws('particles-one', 'Spawn Particles at a single object', [PAIR[0], obj(3608, 150, 15, k51=9, k71=5)])
draws('particles-parent', 'Spawn Particles at a group with a parent', [obj(1, 900, 600, k57=5, k34=1), PAIR[1], obj(3608, 150, 15, k51=9, k71=5)])
draws('range', 'a Spawn with a range', [obj(1268, 150, 15, k51=9, k63=0.1, k556=0.05)])
for k40 in (0, 1): draws(f'move{k40}', f'a Move to a group, 2.2 Changes {k40}', PAIR + FAR + [obj(901, 150, 15, k51=5, k71=6, k100=1, k10=0)], **({'kA40': 1} if k40 else {}))
draws('follow', 'an Advanced Follow', PAIR + [obj(3016, 150, 15, k51=5, k138=1, k306=1)])
draws('follow-speed', 'an Advanced Follow with a start speed', PAIR + [obj(3016, 150, 15, k51=5, k138=1, k306=1, k300=1.0)])
draws('random', 'a Random trigger with a chance of 100', [obj(1912, 150, 15, k51=9, k71=8, k10=100)])

# X9: the camera's height, which a second Static Camera (without an end) keeps as it is when it begins. The ship's floor hangs on it.
TARGET, STAY = obj(1, 1500, 300, k57=5), lambda x: obj(1914, x, 300, k71=5, k10=1000)
HELD = [TARGET, obj(1914, 300, 300, k71=5, k10=0.5)]
for tag, k in (('jump', {}), ('2s', dict(k10=2)), ('eased', dict(k10=2, k30=1, k85=2)), ('smooth', dict(k10=2, k453=1, k454=0.5)), ('at-once', dict(k10=2, k465=1))):
    test(f'X9-exit-{tag}', 'X9', f'Leaving a Static Camera, {tag}', level(HELD + [obj(1914, 700, 300, k110=1, **k), STAY(800)], **mode('ship')), [run('fall', 1100), run('hold', 1100, [[560, 1]])])
UPSTAIRS = lambda y, **k: level([TARGET, obj(2902, 600, 15, k51=2, **k), obj(211, 630, y, k57=2), STAY(660), obj(13, 720, y - 20)])
# On the ground the screen shows world 0 to 320: at y 290 he is 60 above it, at 320 he is 90 above it, at 410 he is 180 above it.
for tag, y, k in (('far', 1500, {}), ('ease', 1500, dict(k55=1)), ('ease-400', 400, dict(k55=1)), ('ease-420', 420, dict(k55=1)), ('instant-250', 250, dict(k464=1)), ('250', 250, {}), ('280', 280, {}), ('300', 300, {}), ('315', 315, {}), ('330', 330, {})):
    test(f'X9-teleport-{tag}', 'X9', f'Camera after a teleport to y {y}, {tag}', UPSTAIRS(y, **k), [run('run', 800)])
test('X9-rotate', 'X9', 'Camera when rotated gameplay begins and ends', level([TARGET, obj(2902, 300, 15, k51=2), obj(211, 330, 620, k57=2)] + row(315, 615, 585) + [obj(1, 510, y) for y in range(645, 1100, 30)] + row(600, 2000, 885)
     + [obj(2900, 555, 15, k166=3, k167=1), obj(2900, 555, 945, k166=2, k167=4), obj(1914, 60000, 15, k71=5)], end=(61000, 15)), [run('run', 1100), run('jump', 1100, tap(500, 30))])

# X10: what a Stop trigger reaches, two Rotates of one pair in an old level, a Tap in Dual Mode.
for tag, slow in (('zoom', obj(1913, 300, 300, k371=0.5, k10=4, k57=5)), ('offset', obj(1916, 300, 300, k29=300, k10=4, k57=5))):
    for way, stops in (('none', []), ('stop', [(600, 0)]), ('pause', [(600, 1), (900, 2)])):
        test(f'X10-{tag}-{way}', 'X10', f'Stop trigger on a running {tag} trigger: {way}', level([slow] + [obj(1616, x, 300, k51=5, k580=m) for x, m in stops], **mode('ship')), [run('hold', 1300, [[0, 1]])])
for way, stops in (('none', []), ('stop', [(600, 0)]), ('pause', [(600, 1), (900, 2)])):
    test(f'X10-follow-{way}', 'X10', f'Stop trigger on an Advanced Follow: {way}', level([obj(1, 300, 135, k57=1), obj(3016, 150, 15, k51=1, k138=1, k306=1, k57=5)] + [obj(1616, x, 15, k51=5, k580=m) for x, m in stops]), [run('run', 900)], watch=[1])
for k27 in (0, 1):
    test(f'X10-rotate-{k27}', 'X10', f'A second Rotate of the same pair, Multi-Rotation {k27}', level([obj(1, 450, 195, k57=1), obj(1, 540, 195, k57=2), obj(1346, 150, 15, k51=1, k71=2, k68=360, k10=4), obj(1346, 450, 15, k51=1, k71=2, k68=90, k10=0.5)], **({'kA27': 1} if k27 else {})),
         [run('run', 1300)], watch=[1])
TAPS = lambda **k: level(row(15, 1800, 255) + [obj(211, 900, 300, k57=1), obj(1595, 60, 15, k51=1, k82=0, **k)], kA8=1, kA10=1)
for tag, k in (('both', {}), ('player1', dict(k198=1)), ('player2', dict(k198=2)), ('dual', dict(k89=1)), ('dual-player1', dict(k89=1, k198=1))):
    test(f'X10-tap-{tag}', 'X10', f'Whose press a Tap trigger hears: {tag}', TAPS(**k), [run('presses', 700, tap(200, 4) + tap(320, 4, 2) + tap(440, 4) + tap(440, 4, 2))], watch=[1])

# ------------------------------------------------------------------------------------------------ dumps that could crash go last

# Every object id the game knows, loaded like in any level (unknown ids are skipped by the game). 31 = Start Position.
for n in range(10):
    ids = [i for i in range(480 * n + 1, 480 * n + 481) if i != 31]
    test(f'HITBOX-{n}', 'DUMP', f'Hitboxes of the objects {ids[0]} to {ids[-1]}', level([obj(i, 2000 + 60 * (j % 60), 45 + 120 * (j // 60)) for j, i in enumerate(ids)]), [run('start', 2)])
test('U7-09', 'U7-09', 'Settings of a new level', None, [], special='defaults')


def macro_tests(level_file, edges_file):
    """A level with its macro at 2000 steps per second. LEVEL: the level string without decoration; EDGES: lines STEP DOWN PLAYER(0/1)."""
    text = open(level_file).read()
    edges = [[int(a), int(b), int(c) + 1] for a, b, c in (l.split() for l in open(edges_file))]
    windows = [(0, 4000), (19800, 20000), (39800, 40000), (59800, 60000), (79800, 80000), (99840, 99960), (114320, 114400), (139800, 140000), (152180, 152300), (165000, 165100), (176240, 176420), (199700, 199990)]
    runs = [run(f'to {b}', b, [e if e[2] == 2 else e[:2] for e in edges if e[0] <= b], fps=30, **({'from': a} if a else {})) for a, b in windows]
    return [{'id': 'MACRO', 'card': 'MACRO', 'title': 'Oxygen Shotgun with its macro, steps of 1/2000 s', 'level': text, 'runs': runs}]


def route_test(name, title, level_file, edges_file, watch_file, end):
    """A whole level with a known route at 240 steps per second. EDGES: lines edge=STEP,DOWN,PLAYER or input=STEP,MASK; WATCH: groups of objects to log."""
    edges, held = [], 0
    for line in open(edges_file):
        key, _, value = line.strip().partition('=')
        n = [int(v) for v in value.split(',')] if key in ('edge', 'input') else []
        if key == 'edge': edges.append([n[0], n[1]] + ([2] if n[2] == 2 else []))
        elif key == 'input' and (n[1] & 1) != held: held = n[1] & 1; edges.append([n[0], held])
    return [{'id': name, 'card': 'MACRO', 'title': title, 'level': open(level_file).read(), 'watch': [int(g) for g in open(watch_file).read().split()], 'runs': [run('whole', int(end), [e for e in edges if e[0] <= int(end)])]}]


def main():
    global TESTS
    for i, a in enumerate(sys.argv):
        if a == '--route': TESTS += route_test(*sys.argv[i + 1:i + 7])
    if '--macro' in sys.argv: TESTS += macro_tests(*sys.argv[sys.argv.index('--macro') + 1:][:2])
    seen = set()
    for t in TESTS:
        assert t['id'] not in seen, t['id']
        seen.add(t['id'])
        names = [r['n'] for r in t['runs']]
        assert len(set(names)) == len(names), (t['id'], names)
        for r in t['runs']:
            for i in r.get('in', []): assert 0 <= i[0] <= r['end'], (t['id'], r['n'], i)
            for w in r.get('w', []): assert 0 <= w[0] <= w[1] <= r['end'], (t['id'], r['n'], w)
            for q in r.get('q', []): assert q[0] % 4 == 0, (t['id'], r['n'], q)
    if '--list' in sys.argv:
        for t in TESTS: print(f"{t['id']:28} {t['card']:6} {len(t['runs']):3} runs  {t['title']}")
    out = sys.argv[sys.argv.index('--out') + 1] if '--out' in sys.argv else os.path.join(HERE, '..', 'resources', 'tests.json')
    with open(out, 'w', encoding='utf-8') as f:
        f.write('{"format":1,"tests":[\n' + ',\n'.join(json.dumps(t, separators=(',', ':'), ensure_ascii=False) for t in TESTS) + '\n]}\n')
    runs = sum(len(t['runs']) for t in TESTS)
    steps = sum(r['end'] + 1 for t in TESTS for r in t['runs'])
    print(f"{len(TESTS)} tests, {runs} attempts, {steps} steps, {os.path.getsize(out) // 1024} KB; cards: {len({t['card'] for t in TESTS} - {'SELF', 'DUMP', 'REC'})}")


if __name__ == '__main__': main()
