"""Level strings, step numbers and small helpers for make_tests.py (Python standard library only).

Coordinates are editor coordinates (ground = 0); world y = editor y + 90. Step k is the k-th whole physics step of an
attempt, the first one is 0. In pass k a player who started at x0 stands at xs(x0, speed)[k].
"""
import struct

f32 = lambda v: struct.unpack('<f', struct.pack('<f', v))[0]
bits32 = lambda v: '0x%08x' % struct.unpack('<I', struct.pack('<f', v))[0]
bits64 = lambda v: '0x%016x' % struct.unpack('<Q', struct.pack('<d', v))[0]

# speed word -> (kA4 value, m_speedMultiplier)
SPEEDS = {0.9: (0, 5.7700018882751465), 0.7: (1, 5.980002), 1.1: (2, 5.870002), 1.3: (3, 6.000002), 1.6: (4, 6.000002)}
MODES = {'cube': 0, 'ship': 1, 'ball': 2, 'ufo': 3, 'wave': 4, 'robot': 5, 'spider': 6, 'swing': 7}
PORTAL = {'cube': 12, 'ship': 13, 'ball': 47, 'ufo': 111, 'wave': 660, 'robot': 745, 'spider': 1331, 'swing': 1933}

# The header gdsolver's own test levels use on 2.2091 (they load there); every start value is a separate key behind it.
_COLORS = ('kS38,1_40_2_125_3_255_11_255_12_255_13_255_4_-1_6_1000_7_1_15_1_18_0_8_1'
           '|1_0_2_102_3_255_11_255_12_255_13_255_4_-1_6_1001_7_1_15_1_18_0_8_1')
_HEAD = 'kA13,0,kA15,0,kA16,0,kA14,,kA6,1,kA7,1,kA17,0,kA18,0'
_BASE = {'kA2': 0, 'kA3': 0, 'kA4': 0, 'kA8': 0, 'kA10': 0, 'kA9': 0, 'kA11': 0}


def num(v):
    if isinstance(v, bool): return str(int(v))
    if isinstance(v, str): return v
    s = repr(round(float(v), 6))
    return s[:-2] if s.endswith('.0') else s


def obj(oid, x, y, keys=None, **kw):
    """One object. Property numbers go in `keys` (a dict) or as k51=1."""
    t = ['1', str(oid), '2', num(x), '3', num(y)]
    for k, v in {**(keys or {}), **{a[1:]: b for a, b in kw.items()}}.items(): t += [str(k), num(v)]
    return ','.join(t)


def level(objects=(), end=(6000, 15), start=None, **kA):
    """Raw level string: header, objects in the given order (unique ids rise in that order), one block far away."""
    keys = {**_BASE, **kA}
    objs = list(objects)
    if end: objs.append(obj(1, *end))
    return ','.join([_COLORS, _HEAD] + [f'{k},{num(v)}' for k, v in keys.items()]) + ';' + ''.join(o + ';' for o in objs)


def row(x0, x1, y, oid=1, step=30, **kw):
    out, x = [], x0
    while x <= x1 + 1e-9:
        out.append(obj(oid, x, y, **kw)); x += step
    return out


def xs(x0=0.0, speed=0.9, n=6000, warp=1.0):
    d = f32((f32(speed) * SPEEDS[speed][1]) * f32(0.25 * warp)); x = f32(x0); out = []
    for _ in range(n):
        x = f32(x + d); out.append(x)
    return out


def first(limit, x0=0.0, speed=0.9):
    """(k, x) of the first pass with x >= limit."""
    for k, x in enumerate(xs(x0, speed, 60000)):
        if x >= limit: return k, x
    raise ValueError(limit)


def touch(objx, width, half=15.0, x0=0.0, speed=0.9):
    """First pass in which a player with that half width overlaps a box of this width around objx."""
    return first(objx - width / 2 - half, x0, speed)[0]
