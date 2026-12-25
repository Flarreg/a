#!/usr/bin/env python3
"""Writes the second suite (tests2.json, format of tools/make_tests.py): what the first run on the real game left open.

    python3 tools/make_tests2.py OUT.json [--levels FOLDER] [--random FILE] [--only PREFIX] [--list]

New in this suite: presses of step 0 come behind the release the game itself makes there ("suite": 2 says so to the replica).
Test:  log     ends = only the values at the end of every step; sums = a checksum of them, and the values every 32 steps;
               frames = how every frame was cut into steps
       blocks  every so many steps checksums of the places of all grouped objects
Run:   tps     steps a second (any number), way = patch | call: how a TPS bypass makes the game do that (src/core/Tests.hpp)
       tseed, seed   the generators of the random triggers and of the random teleport exits at the start
FOLDER holds the whole levels as NAME.gdlvl and their macros as NAME.gdr2. They are nobody's to publish: they never go into the repository."""
import base64, glob, json, os, re, sys, zlib
import make_tests as old
from levels import *
from make_tests import run, tap, mode, first as _first

OLD = {t['id']: t for t in old.TESTS}
TESTS = []


def test(id, card, title, lvl, runs, **opt):
    TESTS.append({k: v for k, v in dict(id=id, card=card, title=title, level=lvl, **opt, runs=runs).items() if v is not None})


# ------------------------------------------------------------------------------------------------ whole levels

def packed(path):
    """The level string of a .gdlvl or .gmd file as the game packs it."""
    data = open(path, 'rb').read().strip()
    if not data.startswith(b'<'): data = zlib.decompressobj(47).decompress(base64.urlsafe_b64decode(data + b'=' * (-len(data) % 4)))
    inner = re.search(rb'<k>k4</k>\s*<s>([^<]*)</s>', data)
    if inner: return inner[1].decode()
    z = zlib.compressobj(9, zlib.DEFLATED, 31)
    return base64.urlsafe_b64encode(z.compress(data) + z.flush()).decode()


def edges_of(path, end=10**9):
    sys.path.insert(0, '/home/claude/replica/tools')
    import macro
    rate, list_ = macro.read_macro(open(path, 'rb').read())
    return rate, [[k, down] + ([2] if player == 2 else []) for k, down, player in list_ if k <= end]


def wild(seed, end, rate=1 / 32, players=2):
    """Random buttons: at every step each player changes his with this chance."""
    s, out, held = (seed * 0x9e3779b97f4a7c15 | 1) & (1 << 64) - 1, [], [0, 0]
    for k in range(end):
        for p in range(players):
            s ^= s << 13 & (1 << 64) - 1; s ^= s >> 7; s ^= s << 17 & (1 << 64) - 1
            if (s >> 32) % round(1 / rate): continue
            held[p] ^= 1
            out.append([k, held[p]] + ([2] if p else []))
    return out


def whole(id, title, level, runs, **opt): test(id, 'WHOLE', title, level, runs, **{**dict(log=['sums', 'frames'] + ['vary'] * id.startswith('OXYGEN'), blocks=60), **opt})


def whole_levels(folder):
    up = lambda name: glob.glob(os.path.join(folder, '*' + name))[0]
    level = {n: packed(up(f)) for n, f in (('carmine', 'Carmine_Bullet.gdlvl'), ('cortex', 'CORTEX_BREAK.gdlvl'), ('oxygen', 'Oxygen_Shotgun.gdlvl'))}
    _, carmine = edges_of(up('Carmine_Bullet.gdr2'))
    _, oxygen = edges_of(up('Oxygen_Shotgun.gdr2'))
    # The coin flip at x 16,815 falls on the layout the macro was made for with the first seed, on the other one with the second (tools/amounts and route say so).
    good, other = LAYOUTS
    whole('CARMINE', 'Carmine Bullet with its macro, both layouts, twice each', level['carmine'],
          [run(f'{n}, attempt {i + 1}', 24900, carmine, tseed=s, death='pass') for n, s in (('its layout', good), ('the other layout', other)) for i in range(2)])
    whole('CARMINE-WILD', 'Carmine Bullet with random buttons', level['carmine'], [run(f'buttons {i}', 24900, wild(i, 24900), tseed=100 + i, death='pass') for i in (1, 2)], each=2)
    whole('OXYGEN', 'Oxygen Shotgun with its macro at 2000 steps a second', level['oxygen'], [run(f'attempt {i + 1}', 240400, oxygen, tps=2000, death='pass') for i in range(2)], blocks=2000, every=240, each=8)
    whole('OXYGEN-CALL', 'The same start, one step per frame', level['oxygen'], [run('first 12 seconds', 24000, [e for e in oxygen if e[0] <= 24000], tps=2000, way='call', death='pass')], blocks=500, every=240, each=8)
    whole('CORTEX', 'Cortex Break with random buttons', level['cortex'], [run(f'buttons {i}', 15800, wild(i, 15800), tseed=200 + i, death='pass') for i in (1, 2)], each=2)
    whole('CORTEX-6000', 'Cortex Break with random buttons at 6000 steps a second', level['cortex'], [run('buttons', CORTEX_END, wild(9, CORTEX_END, 1 / 600), tps=6000, tseed=300, death='pass')], blocks=6000, every=600, each=20)
    whole('CORTEX-CALL', 'Its start, one step per frame', level['cortex'], [run('first 4 seconds', 24000, wild(5, 24000, 1 / 600), tps=6000, way='call', tseed=301, death='pass')], blocks=1000, every=240, each=8)


TOO_FAR = {'X-m-4424', 'X-m-5998'}
LAYOUTS = (2, 1)            # found with build/route and seed=N: the macro wins with even seeds and dies at step 10,575 with odd ones
CORTEX_END = 394000         # the replica completes the level at step 15,716 at 240, whatever is pressed

# ------------------------------------------------------------------------------------------------ what the first suite left open

FRAMES = lambda t: {**t, 'log': [*t.get('log', []), *(['frames'] if 'frames' not in t.get('log', []) else [])]}
at = lambda x, x0=0.0, speed=0.9: _first(x, x0, speed)[0]          # the first pass at or behind x


def voided():
    """A press in step 0 was let go at once in the first suite."""
    for t in old.TESTS:
        if any(i[0] == 0 for r in t['runs'] for i in r.get('in', [])): TESTS.append(FRAMES(t))
    for t in old.TESTS:
        if t['id'].startswith('U3-02'): TESTS.append(FRAMES(t))         # later queued inputs of one attempt were lost: the releases


def misses():
    """Tests that could not show what they were made for"""
    A = lambda **k: obj(3016, 150, 15, k51=1, k57=3, k361=20, **k)
    new, block = obj(3661, 450, 15, k51=3, k71=2), obj(1, 900, 300, k57=2)
    for tag, things in (('x', [obj(1, 300, 435, k57=1), A(k138=1, k306=1)]), ('group', [obj(1, 300, 435, k57=1), obj(1, 700, 500, k57=4), A(k71=4)]),
                        ('speed', [obj(1, 300, 435, k57=1), obj(1, 700, 500, k57=4), A(k71=4, k367=1, k334=1.0)]), ('id', [obj(1, 300, 435, k57=1), obj(1, 700, 500, k57=4), A(k71=4, k534=7)])):
        change = obj(3661, 450, 15, k51=7, k71=2, k535=1) if tag == 'id' else new
        test(f'U7-06-retarget-{tag}', 'U7-06', f'Change Advanced Follow target, {tag}', level(things + [block, change]), [run('run', 600)], watch=[1, 2], log=['frames', 'rand'])
    S = [obj(8, 450, 135, k57=1), obj(8, 540, 165, k57=1, k6=30), obj(211, 480, 165, k57=2, k6=45)]
    for tag, k in (('relative', dict(k452=1)), ('relative-uneven', dict(k452=1, k151=0.5)), ('uneven', dict(k151=0.5)), ('skew-x', dict(k450=30)), ('skew-y', dict(k451=30)), ('skew-both', dict(k450=30, k451=20, k151=0.5)), ('relative-scale', dict(k577=1, k151=0.5))):
        test(f'U7-07-scale-{tag}', 'U7-07', f'Scale by 2 about a turned centre, {tag}', level(S + [obj(2067, 150, 15, **{**dict(k51=1, k71=2, k150=2, k151=2, k10=0.5), **k})]), [run('run', 260)], watch=[1, 2], log=['frames'])
        test(f'U7-07-scale-{tag}-once', 'U7-07', f'The same at once, {tag}', level(S + [obj(2067, 150, 15, **{**dict(k51=1, k71=2, k150=2, k151=2, k10=0), **k})]), [run('run', 160)], watch=[1, 2], log=['frames'])
    # Turned things that are scaled by two different numbers, and the main objects of groups in Areas that turn or scale
    for tag, k in (('turn', dict(k1=3007, k270=90)), ('scale', dict(k1=3008, k233=2, k235=0.5))):
        body = [obj(8, 450, 135, k57=1, k34=1, k274=1), obj(8, 480, 165, k57=1), obj(1, 510, 135, k57=1)]
        k = dict(k); oid = k.pop('k1')
        test(f'T7-119-{tag}-parent', 'T7-119', f'Area {tag} of a group with a main object', level(body + [obj(oid, 150, 15, k51=1, k225=5, k538=-1, k222=300, k262=1, k263=1, k264=1, k283=1, **k)]), [run('run', 500, death='pass')], watch=[1], log=['frames'])
        for var, more in (('own', dict(k271=45) if tag == 'turn' else dict(k234=0.5, k236=0.5)), ('length', dict(k223=100)), ('offset', dict(k221=60))):
            test(f'T7-118-{tag}-{var}', 'T7-118', f'Area {tag} with a random amount: {var}', level([obj(8, 450 + 45 * i, 200, k57=1) for i in range(8)] + [obj(oid, 150, 15, k51=1, k225=5, k538=-1, k222=300, k262=1, k263=1, k264=1, k283=1, **{**k, **more})]),
                 [run('run', 500), run('again', 500)], watch=[1], log=['frames', 'vary', 'ends'], every=2)
    AREA = dict(k51=1, k225=5, k538=-1, k222=300, k263=1, k264=1, k283=1)
    for tag, k in (('length', dict(k262=1, k218=90, k231=90, k223=100)), ('offset', dict(k262=1, k218=90, k221=60)), ('distance', dict(k262=1, k218=90, k219=45, k231=45)), ('angle', dict(k262=1, k218=90, k231=30, k232=90)), ('xy', dict(k262=1, k241=1, k237=30, k238=20, k239=60, k240=50)),
                   ('circle', dict(k262=0, k218=60, k223=100, k221=40, k253=40)), ('away', dict(k262=0, k287=1, k218=90, k219=45)), ('y', dict(k262=2, k218=90, k221=30, k223=50))):
        test(f'T7-118-move-{tag}', 'T7-118', f'Area Move with random amounts: {tag}', level([obj(8, 450 + 45 * i, 200 + 15 * (i % 3), k57=1) for i in range(8)] + [obj(3006, 150, 15, **{**AREA, **k})]), [run('run', 500), run('again', 500)], watch=[1], log=['frames', 'vary', 'ends'], every=2)
    for special in range(-13, -1):
        test(f'T7-90-area{special}', 'T7-90', f'Area around point {special} (player 2, places of the screen)', level([obj(8, 450 + 45 * i, 200 + 30 * (i % 3), k57=1) for i in range(8)] + [obj(3006, 150, 15, **{**AREA, 'k262': 0, 'k218': 60, 'k538': special})], kA8=1), [run('run', 400, death='pass')], watch=[1], log=['frames', 'ends'], every=4)


def portals():
    """C4-09: the flight band of a portal at a height where the rounding is a tie, C5-15 and U4-02 come with the voided ones"""
    ys = [232.5, 240, 247.5, 255, 262.5, 270, 277.5, 285, 292.5, 300, 307.5, 315, 254.99, 255.01, 105, 90, 75, 60]
    for m in ('ship', 'ball', 'ufo', 'wave', 'spider', 'swing'):
        for mini in (0, 1):
            places = [(300 + 240 * i, y) for i, y in enumerate(ys)]
            put = [[at(x - 40), at(x - 40), w, v, 'cmd'] for x, y in places for w, v in (('y', y + 90.0), ('vy', 0.0))]
            test(f'C4-09-heights-{m}{"-mini" if mini else ""}', 'C4-09', f'{m} portals at eighteen heights', level([obj(PORTAL[m], x, y) for x, y in places], **mode('ship' if m != 'ship' else 'wave', kA3=mini)), [run('fall', at(places[-1][0] + 60), w=put, death='pass')], log=['frames', 'sums'], every=6)


def second_attempts():
    """An object remembers the number of the step in which it was last moved, also over a reset: what does its box do in the next attempt?"""
    for tag, body, trigger in (('move-once', obj(1, 450, 15, k57=1), obj(901, 400, 15, k51=1, k28=0, k29=90, k10=0)), ('move', obj(1, 450, 15, k57=1), obj(901, 380, 15, k51=1, k28=0, k29=90, k10=0.1)),
                               ('move-far', obj(1, 450, 105, k57=1), obj(901, 400, 15, k51=1, k28=0, k29=-90, k10=0)), ('turn-once', obj(8, 450, 45, k57=1), obj(1346, 400, 15, k51=1, k68=90, k10=0)),
                               ('scale-once', obj(1, 480, 60, k57=1), obj(2067, 400, 15, k51=1, k150=3, k151=3, k10=0)), ('ramp-once', obj(289, 450, 15, k57=1), obj(901, 400, 15, k51=1, k28=30, k29=0, k10=0)),
                               ('orb-once', obj(36, 450, 105, k57=1), obj(901, 400, 15, k51=1, k28=0, k29=-60, k10=0)), ('spike-once', obj(8, 450, 15, k57=1), obj(901, 400, 15, k51=1, k28=0, k29=120, k10=0))):
        k = at(400)
        press = tap(at(430), 4) if tag == 'orb-once' else ()
        ends = [('first', 420), ('second', 420), ('third', 420), ('stops with the move', k + 1), ('after that', 420), ('stops one step later', k + 2), ('after it', 420), ('stops before', k - 5), ('after this', 420)]
        test(f'S-{tag}', 'S', f'Several attempts in a row: {tag}', level([body, trigger]), [run(n, e, [i for i in press if i[0] <= e], death='pass') for n, e in ends] + [run('loaded anew', 420, press, death='pass', reload=1)], watch=[1], log=['frames', 'ends'], every=1)
    for fps in (60, 240, 144):
        test(f'S-follow-{fps}', 'S', f'Several attempts of an Advanced Follow, {fps} frames a second', level([obj(1, 300, 135, k57=1), obj(3016, 150, 15, k51=1, k138=1, k307=1)]), [run(f'{n}', e, tap(200), fps=fps) for n, e in (('first', 600), ('second', 600), ('third', 300), ('fourth', 600))], watch=[1], log=['frames', 'ends'], every=1)
    # Everything that a first attempt can leave behind
    for m in MODES:
        test(f'S-left-{m}', 'S', f'What {m} leaves to the next attempt', level([obj(35, 450, 2), obj(36, 700, 45), obj(11, 900, 105), obj(289, 1100, 15), obj(286, 1300, 45)], **mode(m)), [run(f'attempt {i + 1}', e, [k for k in tap(300, 20) + tap(530, 30) + tap(700, 60) if k[0] <= e], death='pass') for i, e in enumerate((1200, 640, 1200, 333, 1200))], log=['frames', 'sums'], every=8)


# ------------------------------------------------------------------------------------------------ other step rates, and the curves of moves

RATES = [(240, 'call')] + [(t, w) for t in (712, 1616, 2000, 2021, 2400, 6000, 7220, 13.567, 1234.5) for w in ('patch', 'call')]


def rates():
    # one step from a chosen state, bit by bit, like U2-01
    for tps, way in ((6000, 'patch'), (6000, 'call'), (2400, 'patch'), (2000, 'patch'), (2000, 'call'), (2021, 'call'), (712, 'patch'), (1234.5, 'patch'), (13.567, 'patch')):
        for t in old.TESTS:
            if t['id'].startswith('U2-01-'): TESTS.append(FRAMES({**t, 'id': f"R-{tps}-{way}-{t['id'][6:]}", 'card': 'RATE', 'title': f"{t['title']}, {tps} steps a second ({way})", 'runs': [{**r, 'tps': tps, 'way': way} for r in t['runs']]}))
    # each mode at every rate: presses at the same times
    beat = [(0.05, 0.12), (0.2, 0.2042), (0.25, 0.4), (0.43, 0.46), (0.5, 0.504), (0.52, 0.6)]
    for n, m in enumerate(MODES):
        for mini, speed in ((n % 2, (0.9, 1.3, 1.6, 0.7)[n % 4]),):
            runs = []
            for tps, way in RATES:
                keys = [i for a, b in beat for i in ([round(a * tps), 1], [max(round(b * tps), round(a * tps) + 1), 0])]
                runs.append(run(f'{tps} {way}', round(0.7 * tps), [k for k in keys if k[0] <= round(0.7 * tps)], tps=tps, way=way, death='pass'))
            test(f'R-{m}{"-mini" if mini else ""}', 'RATE', f'{m}, speed {speed}, at every step rate', level([obj(289, 300, 15), obj(36, 260, 75)], **mode(m, kA3=mini, kA4=SPEEDS[speed][0])), runs, log=['sums', 'frames'], every=32, each=2)
    # with a time warp both ways differ: the step gets shorter in one and stays in the other
    warps = [obj(1935, 60, 15, k120=0.5), obj(1935, 120, 15, k120=0.3), obj(1935, 160, 15, k120=1.5), obj(1935, 260, 15, k120=1), obj(1, 400, 300, k57=1), obj(901, 30, 15, k51=1, k28=60, k29=90, k10=1)]
    for fps in (60, 240, 144):
        test(f'R-warp-{fps}', 'RATE', f'Time warps at other step rates, {fps} frames a second', level(warps), [run(f'{tps} {way}', max(20, round(1.2 * tps)), tap(round(0.5 * tps), max(1, round(0.05 * tps))), tps=tps, way=way, fps=fps, death='pass')
             for tps, way in RATES + [(240, 'patch')] if not (way == 'call' and fps != 60)], log=['sums', 'frames'], every=32, each=4, watch=[1])
    # frames of every length
    import random
    r = random.Random(7)
    for tps in (240, 6000, 2400, 2000, 1234.5, 13.567):
        n = max(200, min(6000, int(4 * tps)))
        times = [[k, round(r.choice([1 / 60, 1 / 144, 0.001, 0.0021, 0.03]) * r.uniform(0.3, 1.8), 7)] for k in range(n)]
        test(f'R-frames-{tps}', 'RATE', f'Frames of random length at {tps} steps a second', level([obj(1935, 300, 15, k120=0.7), obj(1935, 700, 15, k120=1.2)]), [run('run', n, tps=tps, dt=times)], log=['sums', 'frames'])


def curves():
    """All 18 easings of Moves, Rotates, Scales, Areas and Keyframes, with four exponents"""
    things = lambda oid, i: obj(oid, 300 + 45 * (i % 24), 600 + 60 * (i // 24), k57=i + 1)
    cases = [(e, r, d) for e in range(1, 19) for r, d in ((2, 0.5), (1.3, 0.7), (0.5, 1), (3, 0.25))]
    for tag, oid, trigger in (('move', 1, dict(k1=901, k28=100, k29=-37.5)), ('turn', 8, dict(k1=1346, k68=90)), ('scale', 1, dict(k1=2067, k150=2, k151=1.5))):
        kind = trigger.pop('k1')
        body = [things(oid, i) for i in range(len(cases))] + [obj(kind, 30, 900, k51=i + 1, k10=d, k30=e, k85=r, **trigger) for i, (e, r, d) in enumerate(cases)]
        for tps, way, every in ((0, None, 2), (6000, 'patch', 50)):
            end = round(1.2 * (tps or 240))
            test(f'E-{tag}{f"-{tps}" if tps else ""}', 'EASE', f'All easings of a {tag}{f" at {tps} steps a second" if tps else ""}', level(body), [run('run', end, **(dict(tps=tps, way=way) if tps else {}))], watch=list(range(1, len(cases) + 1)), log=['frames', 'sums'], every=every, each=10)
    area = [things(8, i) for i in range(36)] + [obj(3006, 30, 900, k51=i + 1, k225=50 + i, k538=-1, k222=300, k262=1, k263=1, k264=1, k283=1, k218=90, k242=i % 18 + 1, k243=(2, 1.3)[i // 18], k249=2) for i in range(36)]
    test('E-area', 'EASE', 'All easings of an Area Move', level(area), [run('run', 700)], watch=list(range(1, 37)), log=['frames', 'sums'], every=3, each=3)


def rules():
    """What Carmine Bullet and Cortex Break use and the first suite did not show, alone and with their own settings"""
    row_ = [obj(1, 330 + 30 * i, 300, k57=1) for i in range(20)]
    for tag, k in (('plain', dict(k10=999, k90=1)), ('late', dict(k10=10, k90=1, k91=0.0981482)), ('soft', dict(k10=5, k90=0.1)), ('offset', dict(k10=5, k90=0.5, k92=30)), ('slow', dict(k10=5, k90=1, k105=2)), ('all', dict(k10=2, k90=0.3, k91=0.25, k92=-45, k105=1.5)), ('short', dict(k10=0.5, k90=0.5))):
        for m in ('cube', 'ship'):
            test(f'N-followY-{tag}-{m}', 'NEW', f'Follow Player Y, {tag}, {m}', level(row_ + [obj(1814, 150, 15, k51=1, **k)], **mode(m)), [run('buttons', 700, tap(150, 40) + tap(260, 5) + tap(330, 60) + tap(480, 90)), run('again', 700, tap(150, 40) + tap(260, 5))], watch=[1], log=['frames', 'sums'], every=4)
        test(f'N-followY-{tag}-6000', 'NEW', f'Follow Player Y, {tag}, at 6000 steps a second', level(row_[:3] + [obj(1814, 150, 15, k51=1, **k)], **mode('ship')), [run('buttons', 9000, tap(4000, 1000) + tap(6500, 200), tps=6000)], watch=[1], log=['frames', 'sums'], every=60)
    goal = [obj(1764, 600, 200, k57=2), obj(1, 700, 200, k57=3), obj(1, 760, 260, k57=3)]
    for tag, k in (('plain', dict(k51=2, k350=1)), ('still', dict(k51=2, k350=1, k352=1)), ('group', dict(k51=3, k350=1)), ('nowhere', dict(k350=1)), ('force', dict(k51=2, k347=1, k350=1, k348=5)), ('gravity', dict(k51=2, k350=1, k354=1)), ('gravity-up', dict(k51=2, k350=1, k354=2)), ('toggle', dict(k51=2, k350=1, k354=3)), ('snap', dict(k51=2, k350=1, k510=1)), ('camera', dict(k51=2, k350=1, k464=1))):
        for how, more in (('crossed', {}), ('touched', dict(k11=1)), ('spawned', dict(k62=1, k57=9))):
            for dual in (0, 1):
                things = goal + [obj(3022, 300, 15, **k, **more)] + ([obj(1268, 280, 300, k51=9)] if how == 'spawned' else [])
                test(f'N-teleport-{tag}-{how}{"-dual" if dual else ""}', 'NEW', f'Teleport trigger, {tag}, {how}{", in a dual" if dual else ""}', level(things, **mode('ship', kA8=dual)), [run('press', 330, tap(200, 25), death='pass')], log=['frames', 'rand', 'sums'], every=4, **{'watch': [2]})
        for where in (45, 75):
            test(f'N-orb-{tag}-{where}', 'NEW', f'Teleport orb at {where}, {tag}', level(goal + [obj(3027, 300, where, **k)]), [run('press', 330, tap(215, 15), death='pass'), run('hold', 330, [[190, 1], [260, 0]], death='pass'), run('late', 330, tap(236, 3), death='pass')] if where == 45 else [run('in the air', 330, tap(185, 4) + tap(222, 8), death='pass'), run('later', 330, tap(185, 4) + tap(238, 4), death='pass'), run('on the way up', 330, tap(200, 3) + tap(212, 30), death='pass')], log=['frames', 'rand', 'sums'], every=4)
    for oid in (35, 67, 140, 1332, 3005):
        for turn in (0, 90, 180, 270):
            for m in ('cube', 'ball', 'wave'):
                if turn and m != 'cube': continue
                test(f'N-reverse-{oid}-{turn}-{m}', 'NEW', f'Pad {oid} with Reverse, turned {turn}, {m}', level([obj(oid, 450, 15 if turn else 2, k117=1, k6=turn)] + ([obj(287, 60, 400)]), **mode(m)), [run('run', 520, tap(400, 6), death='pass')], log=['frames', 'sums'], every=4)
    for oid in (36, 84, 141, 1022, 1330, 1333, 1704, 1751, 3004):
        test(f'N-reverse-{oid}', 'NEW', f'Orb {oid} with Reverse', level([obj(oid, 450, 45, k117=1)]), [run('press', 520, tap(330, 12), death='pass')], log=['frames', 'sums'], every=4)
    for tag, k in (('free', dict(k111=1)), ('back', dict(k111=0)), ('free-settings', dict(k111=1, k112=1, k113=20, k114=0.2)), ('settings', dict(k112=1, k113=5, k114=1)), ('grid', dict(k111=1, k370=1)), ('no-grid', dict(k370=1))):
        for m in ('ship', 'wave', 'ball'):
            things = [obj(2925, 600, 15, **k), obj(PORTAL[m], 1000, 285), obj(2925, 1300, 15, k111=0)] + ([obj(2925, 300, 15, k111=1)] if tag == 'back' else [])
            test(f'N-camera-{tag}-{m}', 'NEW', f'Edit Camera Mode {tag}, {m}', level(things, **mode(m)), [run('hold', 1200, [[250, 1], [420, 0], [700, 1], [820, 0]], death='pass')], log=['frames', 'sums'], every=4)
    for tag, k in (('equal', dict(k77=3, k88=0)), ('larger', dict(k77=2, k88=1)), ('smaller', dict(k77=2, k88=2))):
        things = [obj(1, 900, 195, k57=1)] + [obj(1817, 120 + 60 * i, 15, k80=1, k77=1) for i in range(5)] + [obj(1811, 150 + 60 * i, 300, k80=1, k51=1, k56=i % 2, **k) for i in range(5)]
        test(f'N-instant-{tag}', 'NEW', f'Instant Count, {tag}', level(things), [run('run', 400)], watch=[1], log=['frames', 'sums'], every=4)
    for tag, k in (('p2', dict(k200=1)), ('p2-x', dict(k200=1, k306=1)), ('p2-speed', dict(k200=1, k367=1, k334=1)), ('p2-alone', dict(k200=1))):
        test(f'N-advanced-{tag}', 'NEW', f'Advanced Follow of player 2, {tag}', level([obj(1, 300, 400, k57=1), obj(3016, 150, 15, k51=1, **k)] + row(0, 1500, 255), **mode('cube', kA8=0 if tag == 'p2-alone' else 1)), [run('run', 600, tap(200, 20))], watch=[1], log=['frames', 'rand', 'sums'], every=4)
    lots = [obj(1, 900 + 60 * i, 400, k57=11 + i) for i in range(4)] + [obj(1049, 0, 700 + 30 * i, k51=11 + i, k56=0, k62=1, k57=21 + i) for i in range(4)]
    for tag, text in (('equal', '21.100.22.100.23.100'), ('uneven', '21.1.22.7.23.0.24.3'), ('one', '21.5'), ('zero', '21.0.22.0'), ('two', '21.50.22.50')):
        test(f'N-random-{tag}', 'NEW', f'Advanced Random, {tag}', level(lots + [obj(2068, 150, 15, k152=text), obj(2068, 210, 15, k152=text), obj(747, 400, 45, k54=0)]), [run(f'try {i}', 340, tseed=1000 + 7919 * i, seed=5) for i in range(12)], watch=[11, 12, 13, 14], log=['frames', 'sums', 'rand'], every=16)
    for chance in (0, 1, 50, 99, 100):
        test(f'N-chance-{chance}', 'NEW', f'Random trigger, chance {chance}', level(lots + [obj(1912, 150, 15, k51=21, k71=22, k10=chance), obj(1912, 210, 15, k51=23, k71=24, k10=chance), obj(747, 400, 45, k54=0)]), [run(f'try {i}', 340, tseed=2000 + 7919 * i, seed=5) for i in range(12)], watch=[11, 12, 13, 14], log=['frames', 'sums', 'rand'], every=16)
    for oid in (45, 46):
        test(f'N-mirror-{oid}', 'NEW', f'Mirror portal {oid} in a dual', level([obj(oid, 450, 45, k57=1), obj(oid, 600, 255, k57=1), obj(oid, 750, 150, k57=1, k128=1, k129=6)] + row(0, 1800, 315), kA8=1), [run('run', 800, tap(300, 10), death='pass')], watch=[1], log=['frames', 'sums'], every=4)
    for oid in (200, 201, 202, 203, 1334, 10, 11, 2926, 13, 99, 101, 286, 287, 2064):
        test(f'N-both-{oid}', 'NEW', f'Portal {oid} that both players touch, one after the other', level([obj(oid, 450, 150, k57=1, k128=1, k129=6), obj(oid, 900, 150, k57=1, k128=1, k129=6, k99=1)] + row(0, 1800, 315), kA8=1), [run('run', 900, tap(300, 10), death='pass')], watch=[1], log=['frames', 'sums'], every=4)
    for tag, k in (('p1-off', dict(k165=1)), ('p2-off', dict(k199=1)), ('both-off', dict(k165=1, k199=1)), ('unlink', dict(k160=1))):
        test(f'N-options-{tag}', 'NEW', f'Options trigger, {tag}', level([obj(2899, 300, 15, **k), obj(2899, 900, 15, **{a: -1 for a in k}), obj(11, 600, 45)] + row(0, 1800, 315), kA8=1, kA10=1), [run('buttons', 900, tap(150, 100) + tap(300, 20) + tap(400, 30, 2) + tap(560, 200) + tap(760, 10, 2), death='pass')], log=['frames', 'sums'], every=4)
    # Objects of a UI trigger are said to leave the level's collision. Carmine Bullet has a hundred spikes (458) in such a group around its first 460 units.
    body = [obj(1, 450 + 30 * i, 15, k57=1) for i in range(3)] + [obj(8, 660, 15, k57=1), obj(458, 720, 30, k57=1), obj(36, 780, 45, k57=1), obj(289, 900, 15, k57=1), obj(211, 0, 0, k57=3)]
    ui = lambda x: obj(3613, x, 1005, k51=1, k71=3, k385=2, k386=5)
    for tag, things in (('plain', body + [ui(-165)]), ('late', body + [ui(600)]), ('first', [ui(-165)] + body), ('moved', body + [ui(-165), obj(901, 300, 700, k51=1, k28=30, k29=0, k10=0.3)]), ('switched', body + [ui(-165), obj(1049, 200, 700, k51=1, k56=0), obj(1049, 300, 700, k51=1, k56=1)]),
                        ('turned', body + [ui(-165), obj(1346, 300, 700, k51=1, k68=90, k10=0.3)]), ('none', body)):
        for m in ('cube', 'ship'):
            test(f'N-ui-{tag}-{m}', 'NEW', f'Objects of a UI trigger, {tag}, {m}', level(things, **mode(m)), [run('run', 800, tap(570, 12), death='pass')], watch=[1], log=['frames', 'ends'], every=2)
    for tag, k in (('jump', dict(k540=1)), ('move', dict(k541=1)), ('turn', dict(k542=1)), ('slide', dict(k543=1)), ('all', dict(k540=1, k541=1, k542=1, k543=1))):
        for m in ('cube', 'ship', 'robot'):
            test(f'N-control-{tag}-{m}', 'NEW', f'Player Control stop {tag}, {m}', level([obj(1932, 450, 15, **k), obj(1932, 700, 15, k540=0)], **mode(m)), [run('hold', 700, [[330, 1], [420, 0], [500, 1], [510, 0]], death='pass')], log=['frames', 'sums'], every=4)


def rare():
    """What none of the levels here uses, but other top levels may. Logged in full, so that the rule can be read off."""
    B = lambda g, i=0, y=400: obj(1, 700 + 45 * i, y, k57=g)
    line_ = row(0, 1500, 255)
    # Instant Collision, state blocks, toggle blocks
    for tag, y in (('apart', 200), ('touching', 60)):
        test(f'Z-instant-{tag}', 'RARE', f'Instant Collision, blocks {tag}', level([obj(1816, 450, 45, k80=1, k94=1), obj(1816, 450, y, k80=2), B(11), B(12, 1), obj(3609, 300, 15, k80=1, k95=2, k51=11, k71=12), obj(3609, 360, 15, k80=3, k95=2, k51=11, k71=12, k138=1), obj(3609, 420, 15, k80=1, k95=2, k51=11, k71=12, k138=1)]), [run('run', 400)], watch=[11, 12], log=['frames', 'ends'])
    for tag, k in (('both', dict(k51=11, k71=12)), ('on', dict(k51=11)), ('off', dict(k71=12))):
        test(f'Z-state-{tag}', 'RARE', f'State block, {tag}', level([obj(3640, 450, 45, k128=3, k129=3, **k), B(11), B(12, 1), obj(1049, 0, 700, k51=99), obj(3640, 750, 45, **k)] + line_, kA8=1), [run('run', 640, tap(300, 10))], watch=[11, 12], log=['frames', 'ends'])
    for tag, k in (('on', dict(k56=1)), ('off', dict(k56=0)), ('claim', dict(k445=1)), ('spawn', dict(k504=1)), ('multi', dict(k99=1))):
        test(f'Z-toggle-{tag}', 'RARE', f'Toggle block, {tag}', level([obj(3643, 450, 45, k51=11, **k), obj(3643, 600, 45, k51=12, **k), obj(36, 615, 60), B(11), B(12, 1)]), [run('press inside', 560, tap(340, 4) + tap(455, 4)), run('press before', 560, [[300, 1], [420, 0], [440, 1], [500, 0]]), run('no press', 560)], watch=[11, 12], log=['frames', 'ends'])
    # clocks
    T = [obj(3614, 60, 700, k80=1, k473=2, k474=1, k470=1, k51=21), obj(1049, 0, 800, k51=11, k62=1, k57=21, k56=0), B(11), B(12, 1), B(13, 2)]
    test('Z-time-event', 'RARE', 'Time Events', level(T + [obj(3615, 60, 730, k80=1, k473=0.5, k51=22), obj(1049, 0, 830, k51=12, k62=1, k57=22, k56=0), obj(3615, 60, 760, k80=1, k473=0.75, k51=23, k475=1), obj(1049, 0, 860, k51=13, k62=1, k57=23, k56=0)]), [run('run', 640), run('again', 640)], watch=[11, 12, 13], log=['frames', 'ends'])
    for mode_ in (0, 1): test(f'Z-time-control-{mode_}', 'RARE', f'Time Control {mode_}', level(T + [obj(3617, 300, 700, k80=1, k472=mode_), obj(3617, 500, 700, k80=1, k472=1 - mode_)]), [run('run', 900), run('again', 900)], watch=[11], log=['frames', 'ends'])
    for tag, k in (('timer', dict(k491=1, k492=0, k494=1, k80=1)), ('item', dict(k491=1, k80=1)), ('all', dict(k491=1, k492=1)), ('reset', dict(k493=1, k80=1))):
        test(f'Z-persist-{tag}', 'RARE', f'Item Persist, {tag}', level(T + [obj(3641, 45, 700, **k), obj(1817, 200, 15, k80=1, k77=1), obj(1811, 260, 300, k80=1, k77=2, k88=0, k51=12, k56=0)]), [run(f'attempt {i}', 420) for i in range(1, 4)], watch=[11, 12], log=['frames', 'ends'])
    test('Z-reset', 'RARE', 'Reset trigger', level([obj(1049, 150, 700, k51=11, k56=0, k57=31), B(11), B(12, 1), obj(1817, 210, 700, k80=1, k77=1, k57=32), obj(1811, 240, 700, k80=1, k77=2, k88=0, k51=12, k56=0), obj(3618, 180, 700, k51=31), obj(3618, 225, 700, k51=32)]), [run('run', 400)], watch=[11, 12], log=['frames', 'ends'])
    for tag, k in (('plain', {}), ('no-effects', dict(k460=1)), ('instant', dict(k461=1)), ('group', dict(k51=9))):
        test(f'Z-end-{tag}', 'RARE', f'End trigger 1931, {tag}', level([obj(1931, 450, 15, **k), obj(1, 900, 195, k57=9), obj(8, 520, 15)]), [run('run', 640, death='real')], log=['frames', 'ends'])
    # the view: where a motion starts under a Static Camera, camera locks, edges
    goal = [obj(1, 1500, 300, k57=5), obj(1, 450, 135, k57=1), obj(1, 540, 135, k57=1)]
    for tag, more in (('offset', [obj(2901, 600, 15, k28=60, k29=60)]), ('offset-x', [obj(2901, 600, 15, k28=60, k101=1)]), ('offset-y', [obj(2901, 600, 15, k29=60, k101=2)]), ('lock', [obj(901, 150, 15, k51=1, k10=2, k141=1, k142=1, k143=1, k144=1)]), ('edges', [obj(2062, 150, 15, k164=1, k51=5), obj(2062, 300, 15, k164=3, k51=5), obj(901, 60, 15, k51=1, k10=2, k141=1, k143=1)])):
        for static in (0, 1):
            things = goal + more + ([obj(1914, 300, 15, k71=5, k10=0.5), obj(1914, 900, 15, k110=1, k10=0.5)] if static else [])
            test(f'Z-view-{tag}{"-static" if static else ""}', 'RARE', f'The view: {tag}{" under a Static Camera" if static else ""}', level(things, **mode('ship')), [run('hold', 900, [[300, 1], [380, 0]], death='pass')], watch=[1], log=['frames', 'ends'])
    for v in (0.01, 0.05, 0.1, 0.09, 5, 1.7):
        test(f'Z-gravity-{v}', 'RARE', f'Gravity trigger {v}', level([obj(2066, 300, 15, k148=v)]), [run('jump', 330, tap(260, 20))], log=['frames', 'ends'])
    turn = lambda x, y=45, **k: obj(2900, x, y, k166=3, k167=1, **k)
    test('Z-turn-touch-dual', 'RARE', 'Rotate Gameplay by touch in a dual', level([turn(450, k11=1)] + line_, kA8=1), [run('run', 480, tap(300, 10), death='pass')], log=['frames', 'ends'])
    test('Z-turn-touch-dual-2', 'RARE', 'The same touched by player 2', level([turn(450, 240, k11=1)] + line_, kA8=1), [run('run', 480, tap(300, 10), death='pass')], log=['frames', 'ends'])
    for rot in (0, -30, 45): test(f'Z-turn-dash{rot}', 'RARE', f'Rotate Gameplay during a dash of {rot} degrees', level([obj(1704, 300, 45, k6=rot), turn(420, 700)]), [run('hold', 420, [[215, 1], [400, 0]], death='pass')], log=['frames', 'ends'])
    test('Z-balls', 'RARE', 'Two balls that meet on the ground', level([obj(2899, 60, 15, k160=1), obj(286, 300, 45), obj(11, 420, 45), obj(10, 480, 45)] + row(330, 1500, 75), **mode('ball')), [run('run', 640, tap(300, 3) + tap(420, 3), death='pass'), run('no press', 640, death='pass')], log=['frames', 'ends'])
    for tag, k in (('both', dict(k68=90, k71=2)), ('small', dict(k68=30, k71=2)), ('own', dict(k68=90))):
        things = [obj(1049, 600, 700, k51=11, k56=0, k57=5), obj(211, 540, 700, k57=2), B(11), obj(901, 60, 15, k51=5, k28=-45, k29=30, k10=0.5), obj(1346, 60, 45, k51=5, k10=0.5, **k), obj(1, 600, 760, k57=5)]
        test(f'Z-crossing-{tag}', 'RARE', f'When a trigger is crossed that a Move and a Rotate carry along, {tag}', level(things), [run('run', 520)], watch=[5, 11], log=['frames', 'ends'])
    for oid in (1275, 1587, 1614, 3601, 4401):
        for tag, k in (('group', dict(k382=1, k51=11, k56=0)), ('item', dict(k381=1, k80=1)), ('old', dict(k79=2, k51=11)), ('both', dict(k381=1, k382=1, k80=1, k51=11, k56=0))):
            test(f'Z-item-{oid}-{tag}', 'RARE', f'Collectible {oid}, {tag}', level([obj(oid, 300, 15, **k), obj(oid, 420, 15, **k), B(11), B(12, 1), obj(1811, 500, 300, k80=1, k77=2, k88=0, k51=12, k56=0)] + line_, kA8=1), [run('run', 420), run('again', 420)], watch=[11, 12], log=['frames', 'ends'])
    for tag, k in (('y', dict(k496=1)), ('x', dict(k509=1)), ('no-x-boost', dict(k495=1))):
        for ramp in (dict(), dict(k4=1), dict(k5=1), dict(k4=1, k5=1)):
            place = 60 if ramp.get('k5') else 15
            test(f'Z-ramp-{tag}-{"".join(ramp)}', 'RARE', f'Ramp with option {tag}, {ramp}', level([obj(289, 450, place, **k, **ramp), obj(291, 750, place, **k, **ramp), obj(1, 480, place, **k)]), [run('run', 640, death='pass'), run('jump', 640, tap(330, 4) + tap(560, 4), death='pass')], log=['frames', 'ends'])
    for oid in (2069, 3645):
        for tag, k in (('push', dict(k149=1)), ('turned', dict(k149=2, k6=45)), ('range', dict(k149=1, k529=1, k526=0.2, k527=1.5)), ('relative', dict(k149=1, k528=1)), ('id', dict(k149=1, k534=3))):
            test(f'Z-force-{oid}-{tag}', 'RARE', f'Force block {oid}, {tag}', level([obj(oid, 450, 75, k128=4, k129=3, **k)], **mode('ship')), [run('hold', 560, [[200, 1], [260, 0], [330, 1], [380, 0]], death='pass')], log=['frames', 'ends'])
    # Advanced Follow, one option at a time
    PLAY = [obj(1, 300, 435, k57=1), obj(1, 700, 520, k57=4), obj(901, 200, 15, k51=4, k28=90, k29=60, k10=1.5)]
    for mode_, base in ((0, dict(k361=10)), (1, dict(k334=1, k298=4)), (2, dict(k298=4, k316=1))):
        for key, value in ((298, 2), (300, 3), (305, 45), (308, 200), (316, 2), (318, 1), (320, 2), (322, 1), (324, 3), (326, 0.5), (328, 45), (330, 1), (332, 2), (334, 2), (336, 1), (337, 1), (338, 1), (339, 1), (340, 1), (357, 0.5), (359, 90), (361, 3), (365, 1), (366, 1), (558, 1), (561, 0.5), (563, 90), (564, 1), (565, 1), (571, 1)):
            if mode_ == 0 and key in (316, 318, 320, 326, 328, 330, 332, 334, 357, 558, 561): continue
            test(f'Z-advanced-{mode_}-{key}', 'RARE', f'Advanced Follow mode {mode_}, option {key} = {value}', level(PLAY + [obj(3016, 150, 15, **{**dict(k51=1, k71=4, k367=mode_), **base, f'k{key}': value})]), [run('run', 480)], watch=[1, 4], log=['frames', 'ends', 'rand', 'vary'], every=2)
    for key, value in ((299, 1), (301, 2), (309, 100), (317, 1), (335, 1), (362, 3)):
        for mode_, base in ((1, dict(k334=1, k298=4, k300=1, k308=400)), (2, dict(k298=4, k316=1, k300=1))):
            test(f'Z-advanced-{mode_}-{key}', 'RARE', f'Advanced Follow mode {mode_} with a random amount {key}', level(PLAY + [obj(3016, 150, 15, **{**dict(k51=1, k71=4, k367=mode_), **base, f'k{key}': value})]), [run('run', 480), run('again', 480)], watch=[1, 4], log=['frames', 'ends', 'rand', 'vary'], every=2)
    for tag, k in (('0', dict(k300=3, k563=0)), ('45', dict(k300=3, k563=45)), ('180', dict(k300=3, k563=180)), ('-90', dict(k300=3, k563=-90)), ('x', dict(k566=0.5, k568=0.5, k306=1)), ('y', dict(k566=0.5, k568=0.5, k307=1)), ('var', dict(k300=3, k563=90, k564=30)), ('other', dict(k300=3, k563=90, k565=1)),
                   ('mod', dict(k566=0.5, k567=0.2, k568=1, k569=0.1)), ('570', dict(k300=3, k563=90, k570=1)), ('560', dict(k300=3, k563=90, k560=1)), ('301', dict(k300=3, k301=1, k563=90))):
        test(f'Z-edit-follow-{tag}', 'RARE', f'Edit Advanced Follow, {tag}', level(PLAY + [obj(3016, 150, 15, k51=1, k71=4, k367=1, k334=1), obj(3660, 400, 15, k51=1, **k)]), [run('run', 480), run('again', 480)], watch=[1, 4], log=['frames', 'ends', 'rand', 'vary'], every=2)
    # Keyframes
    KF = lambda points, **t: old.KF(points, **t)
    line4 = [(450, 300, {}), (510, 330, {}), (570, 270, {}), (600, 360, {})]
    each = lambda **k: [(x, y, dict(o, **k)) for x, y, o in line4]
    turns = lambda *a: [(x, y, dict(k6=v)) for (x, y, _), v in zip(line4, a)]
    for tag, points, t in (('turn-far', turns(0, 270, -90, 720), {}), ('turn-mods', turns(0, 90, 45, 10), dict(k522=2, k523=0.5)), ('turn-curve', [(x, y, dict(k6=v, k378=1)) for (x, y, _), v in zip(line4, (0, 90, 45, 10))], {}), 
                           ('reference-0', [(x, y, dict(k10=0.5, k379=0, **({'k375': 1} if i in (1, 2) else {}))) for i, (x, y, _) in enumerate(line4)], {}), ('reference-2', [(x, y, dict(k10=0.5, k379=2, **({'k375': 1} if i in (1, 2) else {}))) for i, (x, y, _) in enumerate(line4)], {}),
                           ('spawn', [(x, y, dict(k71=9, k557=0.1) if i == 2 else {}) for i, (x, y, _) in enumerate(line4)], {}), ('back', each(k536=1), {}), ('swing', each(k377=1, k378=1), {})):
        test(f'Z-keyframes-{tag}', 'RARE', f'Keyframes, {tag}', KF(points, **t)[:-1] + ';' + obj(1049, 0, 700, k51=11, k62=1, k57=9, k56=0) + ';' + obj(1, 900, 400, k57=11) + ';', [run('run', 760)], watch=[1, 11], log=['frames', 'ends'])
    # Events: which moment raises which number
    numbers = [n for n in range(1, 80) if n != 14]
    for m in MODES:
        things = [t for i, n in enumerate(numbers) for t in (obj(3604, 0, 900 + 5 * i, k51=200 + n, k430=n), obj(1049, 0, 1500 + 5 * i, k51=400 + n, k56=0, k62=1, k57=200 + n), obj(1, 3000 + 40 * i, 2000, k57=400 + n))]
        world = row(300, 420, 45) + [obj(289, 600, 15), obj(36, 800, 45), obj(35, 950, 2), obj(1, 1150, 105), obj(11, 1250, 45), obj(10, 1300, 200), obj(1704, 1420, 45), obj(99, 1600, 45), obj(101, 1500, 45)] + row(0, 1700, 345)
        test(f'Z-events-{m}', 'RARE', f'Which events {m} raises', level(things + world, **mode(m)), [run('buttons', 1200, tap(150, 30) + tap(228, 3) + tap(400, 40) + tap(600, 30) + tap(745, 4) + tap(880, 60) + tap(1080, 50), death='pass'), run('few', 1200, tap(300, 100), death='pass')], watch=[400 + n for n in numbers], log=['frames', 'ends'])
    for m in ('ball', 'spider', 'wave', 'ufo'):
        test(f'Z-linked-{m}', 'RARE', f'Linked objects and visible links, {m}', level([obj(1, 450, 105, k57=1, k108=4), obj(1, 480, 105, k57=2, k108=4), obj(8, 510, 105, k57=1), obj(3662, 60, 700, k51=1), obj(901, 200, 15, k51=1, k28=30, k29=-30, k10=0.5), obj(1346, 260, 15, k51=2, k68=90, k71=1, k10=0.5)], **mode(m)), [run('run', 520, tap(250, 20), death='pass')], watch=[1, 2], log=['frames', 'ends'])


def gaps():
    """Places in the replica's code that neither the first suite nor the random levels reach"""
    row_ = row(0, 1800, 315)
    # one touch for both players
    for k87 in (0, 1):
        for k284 in (0, 1):
            things = [obj(1049, 450, 150, k11=1, k51=11, k56=0, k128=1, k129=11, k87=k87, k284=k284), obj(1817, 600, 150, k11=1, k80=1, k77=1, k128=2, k129=11, k87=k87, k284=k284), obj(1817, 760, 15, k11=1, k80=1, k77=1, k87=k87, k284=k284), obj(1, 900, 500, k57=11), obj(1811, 800, 300, k80=1, k77=2, k88=0, k51=11, k56=1)]
            test(f'G-touch-{k87}{k284}', 'GAP', f'Touch triggers in a dual, multi {k87}, single touch {k284}', level(things + row_, kA8=1), [run('run', 700, tap(320, 12) + tap(440, 40), death='pass')], watch=[11], log=['frames', 'ends'])
    # a channel of its own
    for ch in (0, 1, 2):
        things = [obj(1049, 450, 45, k11=1, k51=11, k56=0, k170=ch), obj(2900, 300, 700, k171=1, k172=1, k173=1, k166=1, k167=4), obj(1049, 600, 45, k11=1, k51=12, k56=0, k170=ch), obj(1, 900, 500, k57=11), obj(1, 960, 500, k57=12), obj(1049, 700, 700, k51=11, k56=1, k170=ch), obj(1049, 760, 700, k51=12, k56=1, k170=ch)]
        test(f'G-channel-{ch}', 'GAP', f'Touch and crossed triggers of channel {ch}', level(things), [run('run', 700, death='pass')], watch=[11, 12], log=['frames', 'ends'])
    # controls that go off and on again
    for m in ('cube', 'ship', 'wave', 'robot', 'ufo'):
        for how in ('hold', 'press-while-off', 'release-while-off'):
            keys = {'hold': [[210, 1], [520, 0]], 'press-while-off': [[330, 1], [520, 0]], 'release-while-off': [[210, 1], [330, 0]]}[how]
            test(f'G-off-{m}-{how}', 'GAP', f'Options trigger takes the controls away and gives them back, {m}, {how}', level([obj(1704, 300, 45, k6=-20), obj(2899, 390, 700, k165=1), obj(2899, 480, 700, k165=-1), obj(36, 560, 75)], **mode(m)), [run('run', 560, keys, death='pass')], log=['frames', 'ends'])
    # upside-down on the floor of the band while it moves
    for m in ('ship', 'swing', 'ufo', 'wave', 'ball'):
        for up in (0, 1):
            for tag, things in (('zoom', [obj(1913, 400, 700, k371=0.6, k10=1.5), obj(1913, 900, 700, k371=1.3, k10=1)]), ('static', [obj(1, 1500, 420, k57=5), obj(1914, 400, 700, k71=5, k101=2, k10=1), obj(1914, 900, 700, k71=5, k110=1, k10=1)]), ('offset', [obj(1916, 400, 700, k29=120, k10=1), obj(1916, 900, 700, k29=-80, k10=1)])):
                portal = [obj(PORTAL[m], 200, 285 if m != 'ship' else 315)] if m != 'ship' else [obj(13, 200, 315)]
                test(f'G-band-{m}{"-up" if up else ""}-{tag}', 'GAP', f'{m}{" upside-down" if up else ""} at the edges of a band that moves: {tag}', level(portal + things, **mode(m, kA11=up)), [run('hold', 1000, [[180, 1], [1000, 0]], death='pass'), run('let go', 1000, death='pass'), run('both', 1000, [i for k in range(200, 990, 90) for i in ([k, 1], [k + 45, 0])], death='pass')], log=['frames', 'sums'], every=8)
    # pushed through floors and ceilings that move
    for speed in (0.9, 1.6):
        for tag, dy, d in (('down', -90, 0.5), ('up', 90, 0.5), ('down-fast', -90, 0.1), ('up-fast', 90, 0.1)):
            for m in ('cube', 'ship', 'ball', 'spider'):
                things = row(450, 900, 75, k57=1) + row(450, 900, 15 if m == 'cube' else 165, k57=2) + [obj(901, 380, 700, k51=1, k28=0, k29=dy, k10=d)]
                test(f'G-squeeze-{m}-{tag}-{speed}', 'GAP', f'{m} between a still and a moving row, {tag}, speed {speed}', level(things, **mode(m, kA4=SPEEDS[speed][0], kA31=int(speed > 1))), [run('run', at(900, 0.0, speed), tap(at(400, 0.0, speed), 20), death='pass')], watch=[1], log=['frames', 'ends'], every=4)
    # T9-31: he rides a block that sinks and walks on over one that only slides, a little below his feet: is that one ground as well?
    for m in ('cube', 'robot', 'ball', 'spider'):
        for below in (-0.3, 0.2, 0.7, 1.1, 1.6):
            for slide in (20, -20):
                if m != 'cube' and (slide < 0 or below not in (0.2, 0.7, 1.1)): continue
                things = row(0, 270, 45) + row(300, 390, 45, k57=1) + row(420, 540, 45 - 3.85 - below, k57=2) + [obj(901, 300, 700, k51=1, k28=0, k29=-10, k10=1), obj(901, 270, 700, k51=2, k28=slide, k29=0, k10=1)]
                test(f'G-aside-{m}-{below}-{"right" if slide > 0 else "left"}', 'T9-31', f'{m}: from a block that sinks to one that slides {"right" if slide > 0 else "left"}, {below} below', level(things, **mode(m)), [run('walk', 460, y=165.0, death='pass')], watch=[1, 2], log=['frames', 'ends'], every=4)
    # an End that is not at the end, and what a player who wins looks like
    test('G-end', 'GAP', 'The end of a short level, by itself and in a dual', level(end=(700, 300)), [run('run', 900), run('jumping', 900, tap(300, 40) + tap(600, 60)), run('once more', 900)], log=['frames', 'ends'])
    test('G-end-dual', 'GAP', 'The same in a dual', level(row(0, 600, 315), end=(700, 600), kA8=1), [run('run', 900, death='pass'), run('once more', 900, death='pass')], log=['frames', 'ends'])
    # a spider and a cube on slabs that carry them
    for m in MODES:
        test(f'G-lift-{m}', 'GAP', f'{m} on a platform that goes up, down and aside', level([obj(1, 300, 15, k57=1, k128=60, k129=1), obj(901, 200, 700, k51=1, k29=60, k28=0, k10=0.7, k30=2, k85=2), obj(901, 500, 700, k51=1, k29=-90, k28=0, k10=0.4), obj(901, 700, 700, k51=1, k28=120, k29=0, k10=0.5), obj(1346, 850, 700, k51=1, k68=90, k10=0.5)], **mode(m)),
             [run('ride', 760, y=150.0, death='pass'), run('jump', 760, tap(200, 6) + tap(400, 30) + tap(600, 4), y=150.0, death='pass')], watch=[1], log=['frames', 'ends'], every=4)


def every_rate(last=20000, group=100):
    """Every whole step rate from 1 to 20,000, with both kinds of bypass: how frames are cut, and what a player does in the first steps. These are
    short. A whole jump at every 500th rate shows what adds up. At the very end of the suite: the rest is safe if somebody stops here."""
    def body(m): return level([obj(289, 300, 15), obj(36, 45, 45)], **mode(m))
    # Steps behind the last one are written in full, so attempts of whole frames end where a frame does.
    def whole(end, tps): return next(k for k in (round((int(end * 60 / tps) + n) * tps / 60) - 2 for n in range(9)) if k >= end) if tps >= 120 else end
    for n, tps in enumerate(range(500, last + 1, 500)):
        m, keys = list(MODES)[n % 8], [i for a, b in ((0.05, 0.12), (0.2, 0.2042), (0.25, 0.4), (0.5, 0.504)) for i in ([round(a * tps), 1], [max(round(b * tps), round(a * tps) + 1), 0])]
        test(f'V-long-{tps}', 'RATE', f'{m} for 0.7 s at {tps} steps a second', body(m), [run(way, whole(round(0.7 * tps), tps) if way == 'patch' else round(0.7 * tps), keys, tps=tps, way=way, death='pass') for way in ('patch', 'call')], log=['sums', 'frames'], every=2000, each=40)
    # Patch runs whole frames of 1/60 s, at least three of them, so that what is left of one frame reaches the next.
    for first in range(1, last, group):
        m = list(MODES)[first // group % 8]
        runs = []
        for tps in range(first, min(first + group, last + 1)):
            short = min(120, max(4, 3 * tps))
            keys = [k for k in ([2, 1], [short // 2, 0], [short // 2 + 10, 1]) if k[0] < short]
            for way in ('patch', 'call'): runs.append(run(f'{tps} {way}', whole(max(short, int(2.5 * tps / 60)), tps) if way == 'patch' else short, keys, tps=tps, way=way, death='pass'))
        test(f'V-{first}', 'RATE', f'{m} at every rate from {first} to {first + group - 1}', body(m), runs, log=['sums', 'frames'], every=100000, each=40)
    # The same 0.7 s at every single rate: hours of running, so it comes last. Every test holds rates from all over the range, so stopping early leaves no hole.
    for k in range(1, 401):
        m, runs = list(MODES)[k % 8], {'patch': [], 'call': []}
        for tps in range(k, last + 1, 400):
            end = max(4, round(0.7 * tps))
            keys = [i for a, b in ((0.05, 0.12), (0.2, 0.2042), (0.25, 0.4), (0.5, 0.504)) for i in ([round(a * tps), 1], [max(round(b * tps), round(a * tps) + 1), 0]) if i[0] < end]
            for way in runs: runs[way].append(run(f'{tps} {way}', whole(end, tps) if way == 'patch' else end, keys, tps=tps, way=way, death='pass'))
        # One step per frame: a line for every frame would make 9 GB. V- has those lines at every rate.
        for way, list_ in runs.items():
            test(f'W-{k}-{way}', 'RATE', f'{m} for 0.7 s at every 400th rate from {k} ({way})', body(m), list_, log=['sums'] + ['frames'] * (way == 'patch'), every=1000000, each=400)


# ------------------------------------------------------------------------------------------------ all of it

def main():
    args = sys.argv[1:]
    def option(name):
        if name in args: i = args.index(name); v = args[i + 1]; del args[i:i + 2]; return v
    levels, chosen, only = option('--levels'), option('--random'), option('--only')
    out = args[0]
    test('SELF', 'SELF', 'Self check: normal speed, 4 steps per frame, a plain jump', OLD['SELF']['level'], OLD['SELF']['runs'], log=['frames'])
    test('ENV', 'DUMP', 'System, game settings, math functions', None, [], special='env')
    for part in (voided, misses, portals, second_attempts, rules, gaps, curves, rates): part()
    if levels: whole_levels(levels)
    # Left out: levels in which something is thrown billions of units away or nowhere at all; the real game would ask for a list that long.
    if chosen: TESTS.extend(t for t in json.load(open(chosen)) if t['id'] not in TOO_FAR)
    rare()
    every_rate()
    picked = [t for t in TESTS if not only or t['id'].startswith(only)]
    seen = set()
    for t in picked:
        name = re.sub(r'[^A-Za-z0-9.-]', '_', t['id']).lower()        # the name of its log
        assert name not in seen, t['id']
        seen.add(name)
        names = [r['n'] for r in t['runs']]
        assert len(set(names)) == len(names), (t['id'], names)
        for r in t['runs']:
            for i in r.get('in', []): assert 0 <= i[0] <= r['end'], (t['id'], r['n'], i, r['end'])
            for w in r.get('w', []): assert 0 <= w[0] <= w[1] <= r['end'], (t['id'], r['n'], w)
            for q in r.get('q', []): assert q[0] % 4 == 0, (t['id'], r['n'], q)
    if '--list' in args:
        for t in picked: print(f"{t['id']:36} {t['card']:6} {len(t['runs']):3} runs  {t['title']}")
    with open(out, 'w', encoding='utf-8') as f:
        f.write('{"format":1,"suite":2,"tests":[\n' + ',\n'.join(json.dumps(t, separators=(',', ':'), ensure_ascii=False) for t in picked) + '\n]}\n')
    print(f"{len(picked)} tests, {sum(len(t['runs']) for t in picked)} attempts, {sum(r['end'] + 1 for t in picked for r in t['runs'])} steps, {os.path.getsize(out) // 1024} KB")


if __name__ == '__main__': main()
