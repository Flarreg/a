#!/usr/bin/env python3
"""The third, small run: does what the replica learned from the second one hold on levels it has never seen, and do the macros and
known routes win in the real game too?

    python3 tools/make_tests3.py OUT/tests.json        (needs the second run's tests and results in /home/claude, and is not part of the mod)

The file goes into the game's geode/physics-lab folder, where it takes the place of the mod's own tests."""
import json, os, random, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, '/home/claude/replica/tools')
from make_tests2 import packed, edges_of

U, SECOND = '/mnt/user-data/uploads', '/home/claude/results2'
TESTS = []


def whole(id, title, level, runs, **more): TESTS.append({**dict(id=id, card='WHOLE', title=title, level=level, log=['sums', 'frames'], blocks=60), **more, 'runs': runs})


def route(path):
    """gdsolver's routes: at which step which buttons are held (bit 0 player 1, bit 1 player 2)"""
    out, held = [], 0
    for line in open(path):
        if not (m := re.match(r'input=(\d+),(\d+)', line)): continue
        k, now = int(m[1]), int(m[2])
        for bit, player in ((1, 1), (2, 2)):
            if (held ^ now) & bit: out.append([k, int(bool(now & bit))] + ([2] if player == 2 else []))
        held = now
    return out


def main(out):
    old = {t['id']: t for t in json.load(open(f'{SECOND}/run/tests.json'))['tests'] if 'id' in t}
    # 1. Macros and routes, with real deaths: an attempt that ends with "complete" has won.
    carmine = old['CARMINE']
    presses = carmine['runs'][0]['in']
    whole('WIN-CARMINE', 'Carmine Bullet with its macro in the layout it was made for', carmine['level'],
          [dict(n=f'attempt {i + 1}', end=24900, tseed=s, death='real', **{'in': presses}) for i, s in enumerate((3, 0))])
    rate, keys = edges_of(f'{U}/cdf37d18-LiGHtmArE.gdr2')
    moved = [[max(0, e[0] - 1), *e[1:]] for e in keys]
    whole('WIN-LIGHTMARE', 'LiGHtmArE with its macro', packed(f'{U}/f246559b-LiGHtmArE.gdlvl'), [dict(n='attempt 1', end=41800, tseed=1, death='real', **{'in': moved})])
    names = {16: 'Hexagon Force', 19: 'Geometrical Dominator', 20: 'Deadlocked', 21: 'Fingerdash', 22: 'Dash'}
    for number, name in names.items():
        # Without its Start Positions, else the game begins at the last of them.
        level = ';'.join(o for o in open(f'/tmp/mainlevels/{number}.txt').read().strip().split(';') if not o.startswith('1,31,'))
        for kind in ('coins', 'dp'):
            path = f'/home/claude/repos/gdsolver/data/solution_lv{number}_{kind}.txt'
            keys = route(path)
            whole(f'WIN-{number}-{kind}', f'{name}: a known route', level, [dict(n='attempt 1', end=keys[-1][0] + 1500, tseed=1, death='real', **{'in': keys})])
    # 2. What was not equal, now with every object at every step
    left = sorted({m[1] for m in (re.match(r'^(\S+) "', l) for l in open(f'{SECOND}/w/x.txt')) if m})
    for id in left:
        if id[:2] not in ('X-', 'Z-', 'N-') or id.startswith('Z-view'): continue
        t = old[id]
        TESTS.append({**t, 'id': 'E-' + id, 'every': 1, 'runs': t['runs'][:2]})
    # 3. Random levels nobody has looked at
    r = random.Random(3)
    for source, kinds in (('rand', dict(m=800, s=300, t=150)), ('rand2', dict(v=60, d=60, j=30))):
        all_ = json.load(open(f'/home/claude/lab2/{source}/all.json'))['tests']
        for kind, count in kinds.items():
            fresh = [t for t in all_ if t['id'].startswith(kind + '-') and 'X-' + t['id'] not in old]
            for t in sorted(r.sample(fresh, min(count, len(fresh))), key=lambda t: int(t['id'].split('-')[1])):
                TESTS.append({**t, 'id': 'Y-' + t['id'], 'runs': t['runs'] if r.random() < 0.15 else t['runs'][:1]})
    json.dump({'format': 1, 'suite': 3, 'tests': TESTS}, open(out, 'w'), separators=(',', ':'))
    print(len(TESTS), 'tests,', sum(len(t['runs']) for t in TESTS), 'attempts,', os.path.getsize(out) // 1000, 'kB;', len(left), 'were left')


if __name__ == '__main__': main(sys.argv[1])
