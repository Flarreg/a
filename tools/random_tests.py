#!/usr/bin/env python3
"""Random levels for the second suite, picked so that as few as possible go through as much of the replica's code as possible.

    python3 tools/random_tests.py make WORK      candidates: levels, buttons that survive, which code each uses (needs the replica's build/)
    python3 tools/random_tests.py pick WORK OUT  the choice, as a list of tests

Three kinds:  s-N  the level maker of the replica's comparison with gdsolver's port (oracle/fuzz.cpp): things a player touches
              m-N  the same, and a part of the things is moved, turned, scaled, switched … by triggers
              v-N j-N d-N  flight bands under a moving view, stairs, dashes: made for code that few of the others reach
              t-N  its other level maker (oracle/trig.cpp): many triggers on objects far away from the player, whose places are logged"""
import json, os, random, subprocess, sys
REPLICA = '/home/claude/replica'
sys.path.insert(0, REPLICA + '/tools')
RATES = [6000, 6000, 6000, 2400, 2000, 2000, 1616, 1234.5, 712, 13.567, 7220, 2021, 480, 360]
FPS = [60, 60, 60, 60, 240, 144, 75, 30, 165, 120]


def parse(text):
    head, *things = text.strip(';').split(';')
    out = []
    for t in things:
        f = t.split(',')
        out.append(dict(zip(f[::2], f[1::2])))
    return head, out


def join(head, things): return head + ';' + ''.join(','.join(f'{k},{v}' for k, v in t.items()) + ';' for t in things)


num = lambda v: repr(v) if isinstance(v, int) else ('%.6g' % v)


def add_triggers(r, text):
    """Groups for a part of the objects, and triggers that act on them while the player goes by"""
    head, things = parse(text)
    G = list(range(101, 101 + r.randint(2, 6)))
    share = r.choice([0.2, 0.4, 0.7, 1.0])
    moving = [t for t in things if t['1'] not in ('749', '1764', '38')]
    for t in moving:
        if r.random() > share: continue
        g = [r.choice(G)] + ([r.choice(G)] if r.random() < 0.15 else [])
        t['57'] = '.'.join(sorted({*(t['57'].split('.') if '57' in t else []), *map(str, g)}, key=int))
        if r.random() < 0.05: t['274'] = str(g[0])
        if r.random() < 0.08 and t['1'] in ('1', '2', '40', '62'): t['356'] = '1'
        if r.random() < 0.05: t['372'] = '1'
    ys = [float(t['3']) for t in things] or [100]
    height = max(ys)
    for g in (121, 122, 123):
        things.append({'1': r.choice(['1', '211', '8']), '2': num(r.randint(0, 1500)), '3': num(r.randint(0, int(height) + 60) if r.random() < 0.7 else 600), '57': str(g)})
    spawned = [131, 132, 133, 134]
    turned = []
    kinds = r.choices(['move', 'moveTo', 'lock', 'rotate', 'aim', 'scale', 'toggle', 'follow', 'followY', 'advanced', 'area', 'spawn', 'stop', 'warp', 'gravity', 'reverse', 'rotated', 'teleport',
                       'camera', 'mode', 'count', 'tap', 'random', 'unlink', 'block', 'force'],
                      [12, 3, 4, 6, 2, 4, 6, 3, 2, 4, 4, 6, 2, 1.5, 1, 0.7, 0.4, 1, 2.5, 0.7, 2, 1.5, 1.5, 0.5, 1, 0.3], k=r.randint(3, 16))
    dual = 'kA8,1' in head or any(t['1'] == '286' for t in things)
    for kind in kinds:
        x = r.choice([r.randint(-60, 1300), r.randint(0, 600)]) + r.choice([0, 0, 0.5, 0.25])
        t = {'1': '901', '2': num(x), '3': num(r.randint(700, 900))}
        def set_(**k):
            for a, v in k.items(): t[a[1:]] = v if isinstance(v, str) else num(v)
        if r.random() < 0.4 and kind not in ('camera', 'mode', 'rotated'):
            set_(k62=1, k57=str(r.choice(spawned)))
            if r.random() < 0.7: set_(k87=1)
        elif r.random() < 0.15: set_(k11=1, k3=r.randint(0, int(height) + 30), k87=int(r.random() < 0.3))       # started by touch
        def time():
            set_(k10=r.choice([0, 0, 0.05, 0.1, 0.25, 0.5, 1, 1.5, 2, 0.33, 0.7]))
            if r.random() < 0.6: set_(k30=r.randint(1, 18), k85=r.choice([2, 2, 1, 3, 0.5, 1.7]))
        far = lambda: r.choice([-1, 1]) * r.choice([3, 7.5, 10, 15, 30, 45, 60, 90, 120, 200])
        if kind in ('move', 'moveTo', 'lock'):
            set_(k51=r.choice(G), k28=far() if r.random() < 0.6 else 0, k29=far() if r.random() < 0.8 else 0); time()
            if r.random() < 0.2: set_(k544=1)
            if kind == 'lock':
                w = r.random()
                if w < 0.6: set_(k59=1)
                elif w < 0.8: set_(k58=1)
                else: set_(k58=1, k59=1)
                if r.random() < 0.5: set_(k28=0, k29=0, k10=r.choice([-1, 3, 5]))
                if r.random() < 0.3: set_(k143=r.choice([0.5, 1.5, -1]), k144=r.choice([0.5, 1.5, -1]))
            if kind == 'moveTo':
                set_(k100=1, k71=r.choice([121, 122, 123]), k395=r.choice([121, 122, 123]) if r.random() < 0.5 else 0)
                if r.random() < 0.3: set_(k101=r.randint(1, 2))
                if r.random() < 0.3: set_(k138=1)
                if r.random() < 0.3: set_(k397=1, k10=r.choice([1, 2, -1]))
                if r.random() < 0.2: set_(k394=1, k100=0, k396=r.choice([30, 60, 100]))
        elif kind in ('rotate', 'aim'):
            set_(k1=1346, k51=r.choice(G), k71=r.choice([121, 122, 123, 0, r.choice(G)]), k68=r.choice([90, 45, 180, -30, 360, 7, -90, 720]))
            if turned and r.random() < 0.4: a, b = r.choice(turned); set_(k51=a, k71=b)
            turned.append((t['51'], t['71']))
            if r.random() < 0.3: set_(k70=1)
            time()
            if kind == 'aim':
                set_(k100=1, k401=r.choice([121, 122, 123]), k402=r.choice([0, 0, 45, 90]))
                if r.random() < 0.4: set_(k138=1, k401=0)
                if r.random() < 0.3: set_(k397=1, k10=r.choice([1, 2, -1]), k403=r.choice([0, 5, 10]))
        elif kind == 'scale':
            set_(k1=2067, k51=r.choice(G), k71=r.choice([121, 122, 0, r.choice(G)]), k150=r.choice([2, 0.5, 1.5, 1, 0.8, 3]), k151=r.choice([2, 0.5, 1.5, 1, 0.8, 3]))
            for k in ('153', '154', '577', '133'):
                if r.random() < 0.15: t[k] = '1'
            time()
        elif kind == 'toggle': set_(k1=1049, k51=r.choice(G + spawned), k56=int(r.random() < 0.4))
        elif kind == 'follow': set_(k1=1347, k51=r.choice(G), k71=r.choice([121, 122, r.choice(G)]), k72=r.choice([1, 1, 0.5, -1, 0]), k73=r.choice([1, 1, 0.7, -0.5]), k10=r.choice([-1, 1, 3, 0.5]))
        elif kind == 'followY': set_(k1=1814, k51=r.choice(G), k90=r.choice([1, 0.5, 2, 0.1]), k91=r.choice([0, 0, 0.1, 0.5]), k92=r.choice([0, 0, 30, -45]), k105=r.choice([0, 0, 2, 10]), k10=r.choice([3, 5, 1]))
        elif kind == 'advanced':
            set_(k1=3016, k51=r.choice([121, 122, 123]), k367=r.randint(0, 2))
            if r.random() < 0.7 or not dual: set_(k138=1)
            else: set_(k200=1)
            if t['367'] == '0': set_(k361=r.choice([1, 5, 10, 20]), k298=r.choice([0, 2, 5]))
            if t['367'] == '1': set_(k334=r.choice([0.5, 1, 3]), k298=r.choice([0, 3, 8]))
            if t['367'] == '2': set_(k298=r.choice([2, 4]), k316=r.choice([0.5, 1]))
            if r.random() < 0.3: set_(k308=r.choice([150, 400]))
            if r.random() < 0.3: t[r.choice(['306', '307'])] = '1'
        elif kind == 'area':
            which = r.choice([3006, 3006, 3007, 3008])
            set_(k1=which, k51=r.choice(G), k225=200 + len(things), k262=r.choice([1, 1, 0, 2]), k222=r.choice([90, 300, 450, 1000]), k263=r.choice([1, 1, 0.5]), k264=r.choice([1, 1, 0.5]), k242=r.randint(0, 18), k243=2, k249=2)
            t.pop('87', None)
            if r.random() < 0.7: set_(k538=-1)
            else: set_(k71=r.choice([121, 122, 123]))
            for k, p in (('283', 0.5), ('276', 0.5), ('261', 0.3)):
                if r.random() < p: t[k] = '1'
            if r.random() < 0.3: set_(k220=r.randint(-150, 150))
            if r.random() < 0.3: set_(k282=r.choice([0.2, 0.5]))
            if which == 3006:
                if r.random() < 0.6: set_(k241=1, k237=r.randint(-60, 60), k239=r.randint(-60, 60))
                else: set_(k218=r.randint(-100, 100), k231=r.choice([0, 90, 45, 17]))
            elif which == 3007: set_(k270=r.choice([90, 45, 180]))
            else: set_(k233=r.choice([2, 0.5, 1.5]), k235=r.choice([2, 0.5, 1.5]))
        elif kind == 'spawn':
            set_(k1=1268, k51=r.choice(spawned), k63=r.choice([0, 0, 0.1, 0.5, 0.004, 1, 0.25]))
            if r.random() < 0.2: set_(k441=1)
            if r.random() < 0.2: set_(k556=r.choice([0.1, 0.5]))
            if r.random() < 0.25: set_(k442=f'{r.choice(spawned)}.{r.choice(spawned)}.{r.choice(G)}.{r.choice(G)}')
        elif kind == 'stop': set_(k1=1616, k51=r.choice(spawned + G), k580=r.randint(0, 2))
        elif kind == 'warp': set_(k1=1935, k120=r.choice([0.5, 1, 0.8, 0.25, 1.5, 0.12, 2]))
        elif kind == 'gravity':
            set_(k1=2066, k148=r.choice([0.5, 2, 1, 0.3]))
            if r.random() < 0.3: t[r.choice(['138', '200'])] = '1'
        elif kind == 'reverse': set_(k1=1917)
        elif kind == 'unlink': set_(k1=2899, k160=r.randint(-1, 1), k165=r.choice([0, 0, 1, -1]), k199=r.choice([0, 0, 1, -1]))
        elif kind == 'rotated' and not dual: set_(k1=2900, k166=r.randint(1, 4), k167=r.randint(1, 4), k169=int(r.random() < 0.3), k582=1, k583=r.choice([0.5, 1, 2]))
        elif kind == 'teleport': set_(k1=3022, k51=r.choice([121, 122, 123]), k347=int(r.random() < 0.3), k350=1, k348=0, k349=r.choice([0, 9]), k591=int(r.random() < 0.2), k353=int(r.random() < 0.3))
        elif kind == 'camera':
            c = r.random()
            if c < 0.4: set_(k1=1913, k371=r.choice([0.5, 0.7, 1.5, 1, 0.8]), k10=r.choice([0, 0.5, 2]), k30=r.choice([0, 1]), k85=2)
            elif c < 0.7: set_(k1=1914, k71=r.choice([121, 122, 123]), k101=r.randint(0, 2), k10=r.choice([0, 0.5, 1]), k110=int(r.random() < 0.3), k212=int(r.random() < 0.2))
            else: set_(k1=1916, k28=r.choice([0, 50]), k29=r.choice([100, -60, 200]), k10=r.choice([0, 0.5, 1]))
        elif kind == 'mode': set_(k1=2925, k111=r.randint(0, 1), k112=r.randint(0, 1), k113=r.choice([10, 20, 1]), k114=r.choice([0.5, 0, 1]), k370=r.randint(0, 1))
        elif kind == 'count':
            which = r.choice(['1611', '1811', '1817', '1817'])
            set_(k1=which, k80=r.randint(1, 2), k77=r.randint(0, 3), k51=r.choice(G + spawned), k56=r.randint(0, 1), k104=r.randint(0, 1), k88=r.randint(0, 2))
        elif kind == 'tap': set_(k1=1595, k51=r.choice(G + spawned), k82=r.randint(0, 2), k81=r.randint(0, 1), k89=r.randint(0, 1) if dual else 0, k198=r.choice([0, 0, 1, 2]) if dual else 0)
        elif kind == 'random':
            if r.random() < 0.5: set_(k1=1912, k10=r.choice([50, 20, 100, 0]), k51=r.choice(spawned + G), k71=r.choice(spawned + G))
            else: set_(k1=2068, k152='.'.join(f'{r.choice(spawned)}.{r.randint(0, 9)}' for _ in range(r.randint(2, 4))))
        elif kind == 'block':
            n = r.randint(1, 2)
            for g in (1, 2): things.append({'1': '1816', '2': num(r.randint(100, 1200)), '3': num(r.randint(0, int(height) + 30)), '80': str(g), '32': r.choice(['1', '2', '5']), '57': str(r.choice(G)), '94': str(r.randint(0, 1))})
            set_(k1=1815, k80=n, k95=3 - n, k51=r.choice(G + spawned), k56=r.randint(0, 1), k93=int(r.random() < 0.2))
            if r.random() < 0.3: set_(k138=1)
        else: continue
        if t.get('62') != '1' and kind != 'spawn' and r.random() < 0.08: t['57'] = str(r.choice(G))
        things.append({k: v for k, v in t.items() if v not in ('0',) or k in ('2', '3', '56', '580', '71', '111', '370', '112', '114')})
    # at least one spawn, so that the spawned ones do something
    things.append({'1': '1268', '2': num(r.randint(0, 400)), '3': '900', '51': str(r.choice(spawned)), '63': r.choice(['0', '0.2'])})
    return join(head, things), G + [121, 122, 123]


def head(r, mode, **more):
    keys = {'kA2': mode, 'kA3': int(r.random() < 0.35), 'kA4': r.randint(0, 4), 'kA11': int(r.random() < 0.4), **more}
    for k in ('kA31', 'kA32', 'kA34', 'kA37', 'kA39', 'kA40', 'kA42', 'kA48'): keys[k] = int(r.random() < 0.3)
    return ','.join(f'{k},{v}' for k, v in keys.items())


def view_level(r):
    """Flight bands while the view zooms, stands still or shifts: ships, waves and the rest at the edge of their band"""
    things = []
    add = lambda oid, x, y, **k: things.append({'1': str(oid), '2': num(x), '3': num(y), **{a[1:]: num(v) if not isinstance(v, str) else v for a, v in k.items()}})
    for i, g in enumerate((121, 122, 123)): add(211, r.randint(200, 1400), r.choice([60, 150, 300, 420, 600]), k57=str(g))
    for _ in range(r.randint(4, 12)):
        x = r.randint(30, 1300); c = r.random()
        if c < 0.45: add(1913, x, 900, k371=r.choice([0.5, 0.6, 0.7, 0.85, 1.2, 1.5, 1, 2]), k10=r.choice([0, 0.25, 0.5, 1, 2]), **({'k30': r.randint(1, 18), 'k85': 2} if r.random() < 0.5 else {}))
        elif c < 0.7: add(1914, x, 900, k71=r.choice([121, 122, 123]), k101=r.randint(0, 2), k10=r.choice([0, 0.25, 0.5, 1]), k110=int(r.random() < 0.35), k212=int(r.random() < 0.2), **({'k30': r.randint(1, 6), 'k85': 2} if r.random() < 0.4 else {}))
        elif c < 0.85: add(1916, x, 900, k28=r.choice([0, 40]), k29=r.choice([60, -60, 120, 200]), k10=r.choice([0, 0.5, 1]))
        elif c < 0.95: add(2925, x, 900, k111=r.randint(0, 1), k112=r.randint(0, 1), k113=r.choice([5, 10, 20, 40]), k114=r.choice([0, 0.3, 0.5, 1]), k370=r.randint(0, 1))
        else: add(2062, x, 900, k164=r.randint(1, 4), k51=r.choice([121, 122]))
    for _ in range(r.randint(1, 7)):
        oid = r.choice([13, 47, 111, 660, 1331, 1933, 13, 660, 12, 745, 10, 11, 99, 101, 2926])
        add(oid, r.randint(100, 1300), r.choice([15, 45, 75, 150, 165, 240, 255, 285, 300, 400]), **({'k111': 1} if oid in (13, 47, 111, 660) and r.random() < 0.1 else {}))
    for _ in range(r.randint(0, 6)): add(r.choice([1, 1, 40, 289, 8, 36]), r.randint(100, 1300) // 30 * 30 + 15, r.randint(0, 14) * 30 + 15)
    if r.random() < 0.2: add(286, r.randint(200, 900), 150, k128=1, k129=6)
    if r.random() < 0.2: add(1935, r.randint(100, 900), 900, k120=r.choice([0.5, 1.5, 0.3]))
    return join(head(r, r.choice([1, 1, 1, 7, 3, 4, 2, 6])), things), []


def stair_level(r):
    """Stairs of single blocks, from which a cube snaps to the next one, some of them moving"""
    things, speed, mini = [], r.randint(0, 4), int(r.random() < 0.35)
    reach = {0: (120, 150, 90), 1: (90, 120, 60), 2: (150, 195, 120), 3: (180, 225, 135), 4: (180, 225, 135)}[speed]
    x, y, moving = 285, 15, r.random() < 0.4
    for i in range(r.randint(5, 9)):
        step = r.choice([(reach[0], 30), (reach[1], -30), (reach[2], 60), (90, 30), (reach[0], 30)])
        for k in range(r.choice([1, 1, 1, 2])): things.append({'1': r.choice(['1', '1', '40', '62']), '2': num(x + 30 * k), '3': num(y), **({'57': str(101 + i % 3)} if moving and r.random() < 0.5 else {})})
        x += step[0] + r.choice([0, 0, 0, 1, -1, 1.5, 2, -2, 0.5]); y = max(15, y + step[1])
    if moving:
        for i in range(r.randint(1, 4)): things.append({'1': '901', '2': num(r.randint(0, 700)), '3': '900', '51': str(101 + r.randint(0, 2)), '28': num(r.choice([0, 0, 15, -20, 7.5])), '29': num(r.choice([0, 15, -15, 40, 3])), '10': num(r.choice([0, 0.2, 0.5, 1, 2]))})
    keys = {'kA2': 0, 'kA3': mini, 'kA4': speed, 'kA11': 0, 'kA32': int(r.random() < 0.3), 'kA40': int(r.random() < 0.3), 'kA37': int(r.random() < 0.2)}
    return ','.join(f'{k},{v}' for k, v in keys.items()) + ';' + join('', things)[1:], [101, 102, 103] if moving else []


def dash_level(r):
    """Dashes of every angle through whatever ends or bends them"""
    things = []
    add = lambda oid, x, y, **k: things.append({'1': str(oid), '2': num(x), '3': num(y), **{a[1:]: num(v) if not isinstance(v, str) else v for a, v in k.items()}})
    x = 200
    for i in range(r.randint(2, 5)):
        add(r.choice([1704, 1704, 1751]), x, r.choice([45, 60, 75, 105]), k6=r.choice([0, -30, 30, -45, 45, -60, 10, 90, 180, -120, 150]), **({'k4': 1} if r.random() < 0.2 else {}), **({'k5': 1} if r.random() < 0.2 else {}))
        for _ in range(r.randint(1, 3)):
            px, py, c = x + r.randint(30, 170), r.randint(15, 260), r.random()
            if c < 0.2: add(2900, px, 900, k166=r.randint(1, 4), k167=r.randint(1, 4), k169=int(r.random() < 0.3), k582=1, k583=r.choice([0.5, 1, 2]))
            elif c < 0.4: add(2902, px, py, k51=130 + i, k591=1, k353=int(r.random() < 0.3), k128=2, k129=4); add(1007, px + 60, r.randint(60, 300), k57=str(130 + i), k6=r.choice([0, 45, 90, -30, 200, 100]), **({'k4': 1} if r.random() < 0.3 else {}))
            elif c < 0.5: add(2899, px, 900, k165=r.choice([1, -1, 1]), k199=r.choice([0, 1])); add(2899, px + r.randint(20, 80), 900, k165=-1, k199=-1)
            elif c < 0.6: add(1917, px, 900)
            elif c < 0.8: add(r.choice([12, 13, 47, 111, 660, 745, 1331, 1933, 10, 11, 99, 101, 2926, 200, 203]), px, py, k128=1, k129=4)
            elif c < 0.9: add(r.choice([35, 140, 36, 84, 143, 1755, 1829, 289]), px, py)
            else: add(1935, px, 900, k120=r.choice([0.5, 1.5]))
        x += r.randint(150, 330)
    more = {'kA41': 1} if r.random() < 0.5 else {}
    if r.random() < 0.15: more['kA8'] = 1
    if r.random() < 0.15: more['kA20'] = 1
    return join(head(r, r.choice([0, 0, 1, 2, 3, 4, 5, 6, 7]), **{**more, 'kA11': int(r.random() < 0.2)}), things), []


def dump(tool, first, count, *more):
    out = subprocess.run([f'{REPLICA}/build/{tool}', '--dump', '--seeds', str(first), str(count), *more], capture_output=True, text=True, check=True).stdout
    for line in out.splitlines():
        seed, x, y, text = line.split('\t')
        yield int(seed), float(x), float(y), text


def base(settle, n, everything):
    for seed, x, y, text in dump('fuzz', 1000001, n(3500), '--only', everything): settle(random.Random(seed), f's-{seed - 1000000}', x, y, text, [], 800)
    for seed, x, y, text in dump('fuzz', 2000001, n(6000), '--only', everything.replace('R', '') + 'R'):
        r = random.Random(seed)
        text, groups = add_triggers(r, text)
        settle(r, f'm-{seed - 2000000}', x, y, text, groups, 900)
    for seed, x, y, text in dump('trig', 1, n(1500)): settle(random.Random(seed + 77), f't-{seed}', 0.0, 105.0, text, list(range(1, 19)), 1300)


def make(work, scale=1.0, extra=False):
    os.makedirs(work, exist_ok=True)
    everything = 'slhopgmzvtbxfrceRLSOiukD2T'
    cands = []
    def settle(r, name, x, y, text, watch, steps):
        c = dict(name=name, x=x, y=y, level=text, watch=watch, tps=0, way='patch', fps=r.choice(FPS), steps=steps)
        if r.random() < 0.4:
            c['tps'] = r.choice(RATES); c['way'] = 'call' if r.random() < 0.4 else 'patch'
            c['steps'] = int(min(4500, max(120, 1.6 * c['tps'])))
            if name[0] in 'sm' and c['tps'] > 1000 and 'kA29,1' not in text.split(';')[0]: c['x'] = float(r.randint(0, 900)) if x < 100 else x - r.randint(0, 600)
        cands.append(c)
    n = lambda k: int(k * scale)
    if extra:
        for kind, make_one, count, steps in (('v', view_level, 1500, 1000), ('j', stair_level, 900, 700), ('d', dash_level, 1500, 900)):
            for i in range(1, n(count) + 1):
                r = random.Random(f'{kind}{i}')
                text, watch = make_one(r)
                left = 'kA20,1' in text.split(';')[0]
                settle(r, f'{kind}-{i}', 1500.0 if left else 0.0, 105.0 if kind != 'v' else 105.0 + r.choice([0, 60, 150]), text, watch, steps)
    else:
        base(settle, n, everything)
    # buttons
    rows = '\n'.join('\t'.join(map(str, (c['name'], c['x'], c['y'], c['tps'] or 240, c['way'], c['fps'], c['steps'], 2 if 'kA10,1' in c['level'].split(';')[0] else 1, c['level']))) for c in cands)
    half = rows.split('\n'); parts = [half[0::2], half[1::2]]
    jobs = [subprocess.Popen([f'{REPLICA}/build/wild', '30', '2'], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True) for _ in parts]
    import threading
    said = [None, None]
    def feed(i): said[i] = jobs[i].communicate('\n'.join(parts[i]) + '\n')[0]
    threads = [threading.Thread(target=feed, args=(i,)) for i in range(2)]
    for t in threads: t.start()
    for t in threads: t.join()
    found = {}
    for line in '\n'.join(said).splitlines():
        if not line.strip(): continue
        name, got, inputs = (line.split('\t') + [''])[:3]
        found.setdefault(name, []).append((int(got), [[int(v) for v in i.split(',')] for i in inputs.split(';') if i]))
    for c in cands: c['runs'] = found.get(c['name'], [])
    json.dump(cands, open(f'{work}/cands.json', 'w'))
    print(len(cands), 'candidates; steps survived', sum(r[0] for c in cands for r in c['runs']))


def as_test(c, id=None):
    runs = []
    for i, (got, inputs) in enumerate(c['runs']):
        if i and got < 0.5 * c['runs'][0][0]: continue
        r = dict(n=f'buttons {i + 1}', end=min(c['steps'], got + 3), x=c['x'], y=c['y'], fps=c['fps'])
        r['in'] = [[k, d] + ([2] if p == 2 else []) for k, d, p in inputs if k <= r['end']]
        if not r['in']: del r['in']
        if c['tps']: r['tps'] = c['tps']; r['way'] = c['way']
        r['tseed'] = 1000 + i; r['seed'] = 2000 + i
        runs.append(r)
    t = dict(id=id or c['name'], card='RAND', title='Random level ' + c['name'], level=c['level'], log=['sums', 'frames'] + (['rand'] if c['name'][0] != 't' and any(',3022,' in ',' + o or ',2902,' in ',' + o for o in c['level'].split(';')) else []), every=8, runs=runs)
    if c['watch']: t['watch'] = c['watch']; t['every'] = 16 if c['name'][0] == 't' else 8
    return t


def cover_all(work):
    cands = json.load(open(f'{work}/cands.json'))
    json.dump({'format': 1, 'suite': 2, 'tests': [as_test(c) for c in cands if c['runs']]}, open(f'{work}/all.json', 'w'))


if __name__ == '__main__':
    if sys.argv[1] == 'make': make(sys.argv[2], float(sys.argv[3]) if len(sys.argv) > 3 else 1.0, 'extra' in sys.argv); cover_all(sys.argv[2])
