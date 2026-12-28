#!/usr/bin/env python3
"""The fourth, small run: fresh random levels (nobody has compared them), and the few things the third run left open.

    python3 tools/make_tests4.py OUT/tests.json        (needs the lists and results of the earlier runs in /home/claude, and is not part of the mod)

F-*  random levels that were in no earlier list
R-*  teleport portals that a Rotate or a Scale changes before or while the player is near (exit of a 747 turned twice? offset of the box settled when?)
P-*  six levels in which the box of the first teleport portal lies 1.2 times as far off its middle: with parts taken out, to see which part does it
E4-* what is still different, every object at every step

Needs mod 0.3.0: every first attempt carries the replica's checksums ("expect"), and the mod plays a test again, with everything logged, where
the game went another way. The replica's build is the one in /home/claude/replica (its commit is in the list as "replica")."""
import json, os, random, re, subprocess, sys, tempfile

SECOND, THIRD, RANDOM = '/home/claude/results2/run/tests.json', '/home/claude/results3/raw/tests.json', '/home/claude/lab2'
TESTS = []
HEAD = ('kS38,1_40_2_125_3_255_11_255_12_255_13_255_4_-1_6_1000_7_1_15_1_18_0_8_1|1_0_2_102_3_255_11_255_12_255_13_255_4_-1_6_1001_7_1_15_1_18_0_8_1,'
        'kA13,0,kA15,0,kA16,0,kA14,,kA6,1,kA7,1,kA17,0,kA18,0,kA2,%d,kA3,0,kA4,0,kA8,0,kA10,0,kA9,0,kA11,0')


def thing(id, x, y, **k): return ','.join([f'1,{id},2,{x},3,{y}'] + [f'{a[1:]},{b}' for a, b in k.items()])
def fields(o): q = o.split(','); return dict(zip(q[::2], q[1::2]))
def add(id, title, level, runs, **more): TESTS.append({**dict(id=id, card='RAND', title=title, level=level, log=['sums', 'frames', 'rand'], every=8), **more, 'runs': runs})


def turned():
    forces = {'plain': {}, 'static': dict(k345=1, k346=6, k443=0), 'redirect': dict(k347=1, k350=1, k348=4, k349=9)}
    for id in (747, 2902):
        for mode, name in ((0, 'cube'), (1, 'ship')):
            for force, keys in forces.items():
                for what, trigger in [(f'turn{a}', dict(id=1346, k68=a, k71=1)) for a in (10, 30, 45, 90, -30, 180, 360)] + [('grow', dict(id=2067, k150=1.5, k151=1.5, k71=1))]:
                    if force != 'redirect' and what not in ('turn30', 'turn-30', 'grow'): continue
                    for when, x in (('far', 60), ('near', 620)):
                        if when == 'near' and what not in ('turn30', 'grow'): continue
                        trig = dict(trigger); kind = trig.pop('id')
                        objects = [thing(id, 750, 45, k57='1', k54=75, k51=2, **keys), thing(kind, x, 900, k51=1, k10=0.1, **trig), thing(1, 6000, 15)]
                        if id == 2902: objects.append(thing(749, 960, 195, k57='2'))
                        add(f'R-{id}-{name}-{force}-{what}-{when}', 'Portal in a group that is turned or scaled', HEAD % mode + ';' + ';'.join(objects) + ';', [dict(n='walk', end=760)], every=4)
    # the exit turned by itself, and entry and exit together
    for a in (30, -60, 90):
        for targets in ((2,), (1, 2)):
            objects = [thing(2902, 750, 45, k57='1', k51=2, k347=1, k350=1, k348=4, k349=9), thing(749, 960, 195, k57='2'), thing(1, 6000, 15)]
            objects += [thing(1346, 60 + 5 * g, 900, k51=g, k71=g, k68=a, k10=0.1) for g in targets]
            add(f'R-exit-{a}-{len(targets)}', 'Exit turned', HEAD % 0 + ';' + ';'.join(objects) + ';', [dict(n='walk', end=760)], every=4)


def portal(third):
    for id, portal, end in (('1431', 12, 80), ('2375', 12, 768), ('3601', 16, 340), ('4729', 16, 420), ('5888', 46, 2300), ('4346', 47, 440)):
        t = third['Y-m-' + id]
        head, *objects = [x for x in t['level'].split(';') if x]
        real = [i for i, o in enumerate(objects) if fields(o)['1'] != '38']
        me = real[portal - 1]
        kinds = [int(fields(o)['1']) for o in objects]
        mine = set(fields(objects[me]).get('57', '').split('.')) - {''}
        inside = lambda o: bool(set(fields(o).get('57', '').split('.')) & mine)
        aimed = lambda o: int(fields(o)['1']) > 899 and (fields(o).get('51') in mine or fields(o).get('71') in mine)
        run = {**t['runs'][0], 'end': end}
        def without(tag, keep, head=head, run=run, order=None):
            chosen = [o for i, o in enumerate(objects) if i == me or keep(i, o)] if order is None else order
            add(f'P-{id}-{tag}', f'Random level m-{id} with parts taken out', ';'.join([head] + chosen) + ';', [run], every=1, **({'watch': t['watch']} if t.get('watch') else {}))
        without('all', lambda i, o: True)
        n = len(objects)
        for c in range(12): without(f'cut{c}', lambda i, o: not n * c // 12 <= i < n * (c + 1) // 12)
        for k in sorted({k for k in kinds if k > 899}): without(f'no{k}', lambda i, o: kinds[i] != k)
        without('group', lambda i, o: inside(o) or aimed(o))
        without('aimed', lambda i, o: aimed(o))
        without('alone', lambda i, o: False)
        without('blocks', lambda i, o: kinds[i] < 900)
        without('triggers', lambda i, o: kinds[i] > 899)
        without('noportals', lambda i, o: kinds[i] not in (747, 2902, 749, 2064))
        without('last', None, order=[o for i, o in enumerate(objects) if i != me] + [objects[me]])
        without('twice', None, order=[objects[me]] + objects)
        without('240', lambda i, o: True, run={k: v for k, v in run.items() if k not in ('tps', 'way')})
        without('60fps', lambda i, o: True, run={**run, 'fps': 60})


def expected(tests):
    """What the replica says before the game has played: for every step the lower halves of both checksums"""
    replica = '/home/claude/replica'
    with tempfile.TemporaryDirectory() as folder:
        json.dump({'format': 1, 'suite': 3, 'tests': tests}, open(folder + '/tests.json', 'w'))
        subprocess.run([sys.executable, replica + '/tools/run_tests.py', folder + '/tests.json', folder + '/out'], env={**os.environ, 'REPLICA_EXPECT': '1'}, check=True, stderr=subprocess.DEVNULL)
        for t in tests:
            sums, now = {}, None
            path = f"{folder}/out/{re.sub(r'[^A-Za-z0-9.-]', '_', t['id'])}.txt"
            if not os.path.exists(path): continue
            for line in open(path):
                if line.startswith('run '): now = sums.setdefault(line[4:-1], [[], []])
                elif line.startswith('h '): now[0].append(line[6:10])
                elif line.startswith('hw '): now[1].append(line[7:11])
            for r in t['runs'][:2 if t['id'].startswith('W4-') else 1]:
                a, b = sums[r['n']]
                assert len(a) == len(b), t['id']
                r['expect'] = ''.join(x + y for x, y in zip(a, b))


def main(out):
    second = {t['id']: t for t in json.load(open(SECOND))['tests'] if t.get('id')}
    third = {t['id']: t for t in json.load(open(THIRD))['tests'] if t.get('id')}
    TESTS.extend(t for t in json.load(open(SECOND))['tests'] if t.get('id') == 'ENV')
    turned()
    portal(third)
    for id in ['Y-m-' + n for n in '1524 2186 3605 5700 3901 167 786 5546 4641 2783 3548 4771 5024 4551 1333 4720 3254 2659 3750 850 951 536 5019 5887'.split()] \
            + 'X-m-916 X-s-1003 X-m-3844 X-m-2319 X-m-959 X-m-3424 X-m-5176 X-m-1900 X-m-2265'.split():
        t = third.get(id) or second[id]
        TESTS.append({**t, 'id': 'E4-' + id, 'every': 1, 'runs': t['runs'][:1]})
    # The attempt after a win: what does the game keep?
    for id in 'X-d-77 X-m-1937 X-m-3990 X-m-4964 X-m-749 X-s-2155 X-s-3051 X-s-3275'.split(): TESTS.append({**second[id], 'id': 'W4-' + id, 'every': 1})
    r = random.Random(4)
    for source, kinds in (('rand', dict(m=800, s=250, t=150)), ('rand2', dict(v=100, d=80, j=50))):
        all_ = json.load(open(f'{RANDOM}/{source}/all.json'))['tests']
        for kind, count in kinds.items():
            fresh = [t for t in all_ if t['id'].startswith(kind + '-') and 'X-' + t['id'] not in second and 'Y-' + t['id'] not in third]
            for t in sorted(r.sample(fresh, min(count, len(fresh))), key=lambda t: int(t['id'].split('-')[1])):
                TESTS.append({**t, 'id': 'F-' + t['id'], 'runs': t['runs'] if r.random() < 0.15 else t['runs'][:1]})
    for t in TESTS:
        for i, run in enumerate(t.get('runs', [])): run.setdefault('tseed', 1 + i); run.setdefault('seed', 1 + i)
    expected([t for t in TESTS if 'sums' in t.get('log', []) and t.get('each', 1) == 1])
    commit = subprocess.run(['git', '-C', '/home/claude/replica', 'rev-parse', '--short', 'HEAD'], capture_output=True, text=True).stdout.strip()
    json.dump({'format': 1, 'suite': 3, 'replica': commit, 'tests': TESTS}, open(out, 'w'), separators=(',', ':'))
    print(len(TESTS), 'tests,', sum(len(t.get('runs', [])) for t in TESTS), 'attempts,', os.path.getsize(out) // 1000, 'kB')


if __name__ == '__main__': main(sys.argv[1])
