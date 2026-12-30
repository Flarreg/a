#!/usr/bin/env python3
"""The fifth run: the last proof. Levels nobody has compared, among them many with what was copied from the game's code without a test.

    python3 tools/make_tests5.py make WORK [SCALE]      candidates with buttons that survive for a while
    python3 tools/make_tests5.py pick WORK OUT/tests.json

G-s, G-t, G-v, G-j, G-d   as in the runs before, new seeds
G-m   the same, and half of them get more: Advanced Follow with all its options (delay, parents, steering, turning, edits), Shake with a Static
      Camera near the ground, UI triggers
C-*   Click Between Steps and Click On Steps with presses at any moment

For mod 0.3.0: a tests.json next to its results replaces the built-in list, nothing has to be installed."""
import json, os, random, re, subprocess, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import random_tests as R
import make_tests4 as M4

num = R.num


def follow_options(r, t, G):
    def opt(p, **k):
        if r.random() < p:
            for a, v in k.items(): t[a[1:]] = v if isinstance(v, str) else num(v)
    pick = r.choice
    mode = int(t.get('367', 0))
    opt(0.35, k292=pick([0.05, 0.1, 0.25, 0.5, 1, 0.33, 0.004, 1.7]))
    opt(0.3, k300=pick([1, 3, 6]), k563=pick([0, 45, 90, -30, 200]), k572=r.randint(0, 2))
    opt(0.15, k560=pick(G + [121, 122])); opt(0.15, k565=pick(G + [121, 122]))
    opt(0.25, k365=r.randint(-2, 5)); opt(0.1, k366=r.randint(0, 3)); opt(0.2, k571=1); opt(0.2, k336=1)
    opt(0.35, k339=1, k340=pick([0, 90, -45]), k363=pick([1, 5, 10]), k364=pick([0, 0, 30]))
    if mode == 1:
        opt(0.4, k359=pick([60, 150, 300]), k357=pick([0.5, 2, 4]), k561=pick([0, 5, 20])); opt(0.4, k558=pick([1, 5, 10, 30]))
    if mode == 2:
        opt(0.9, k334=pick([5, 20, 60])); opt(0.3, k305=1)
        opt(0.4, k337=1, k318=pick([1, 5]), k322=pick([1, 3])); opt(0.4, k338=1, k320=pick([1, 5]), k324=pick([2, 5]))
        opt(0.4, k326=pick([5, 20]), k328=pick([30, 60, 90]), k330=pick([1, 5]), k332=pick([0, 1, 3]))
    opt(0.1, k280=1); opt(0.1, k281=1)


def enrich(r, text, groups):
    head, things = R.parse(text)
    G = [g for g in groups if g < 121] or [101]
    far = num(r.randint(-60, 500))
    def put(x=None, **k): things.append({'1': '0', '2': num(x) if x is not None else num(r.randint(-60, 900)), '3': num(r.randint(700, 900)), **{a[1:]: v if isinstance(v, str) else num(v) for a, v in k.items()}})
    solid = [t for t in things if '57' in t and t['1'] in ('1', '2', '8', '36', '39', '40', '62', '289', '291')]
    for t in things:
        if t['1'] == '3016': follow_options(r, t, G)
    what = r.random()
    if what < 0.6:
        for _ in range(r.randint(1, 3)):
            t = {'1': '3016', '2': num(r.randint(-60, 500)), '3': num(r.randint(700, 900)), '51': str(r.choice(G)), '367': str(r.randint(0, 2))}
            w = r.random()
            if w < 0.55: t['138'] = '1'
            elif w < 0.7: t['201'] = '1'
            else: t['71'] = str(r.choice([121, 122, 123]))
            if t['367'] == '0': t['361'] = num(r.choice([1, 5, 20, 60])); t['298'] = num(r.choice([0, 1, 3]))
            if t['367'] == '1': t['334'] = num(r.choice([0.5, 1, 3])); t['298'] = num(r.choice([1, 3, 6]))
            if t['367'] == '2': t['298'] = num(r.choice([1, 2, 4])); t['316'] = num(r.choice([0.5, 1, 5]))
            if r.random() < 0.3: t[r.choice(['306', '307'])] = '1'
            if r.random() < 0.2: t['534'] = '7'
            follow_options(r, t, G)
            things.append(t)
        if r.random() < 0.35 and solid:
            # one object is the parent of a group of its own or of another one, and takes it along
            t = r.choice(solid); t['274'] = r.choice([t['57'].split('.')[0], str(r.choice(G))])
        if r.random() < 0.25: put(k1=3660, k51=r.choice(G), k566=r.choice([0.5, 0, 2, -1]), k568=r.choice([0.5, 1, 2]), k300=r.choice([0, 0, 3]), k563=r.choice([0, 90, 180]))
        if r.random() < 0.25: put(k1=3661, k51=r.choice(G), k71=r.choice([121, 122, 123]), **({'k138': 1} if r.random() < 0.4 else {}))
    elif what < 0.85:
        x = r.randint(0, 600)
        things.append({'1': '211', '2': num(r.randint(200, 900)), '3': num(r.choice([60, 100, 150, 240])), '57': '124'})
        if r.random() < 0.7: put(x=max(0, x - 40), k1=1520, k75=r.choice([0.5, 1, 3]), k10=r.choice([0.2, 1, 4]), k84=r.choice([0, 0.02, 0.1]))
        put(x=x, k1=1914, k71=124, k10=r.choice([0, 0.05, 0.5]), k101=r.choice([0, 0, 2]))
        put(x=x + 30, k1=1913, k371=r.choice([0.7, 1.2, 1.5, 2]), k10=r.choice([0, 0.5]))
        if r.random() < 0.6: things.append({'1': r.choice(['13', '47', '111', '660', '1933']), '2': num(x + r.randint(-100, 200)), '3': num(r.choice([60, 105, 150]))})
    else:
        put(k1=3613, k51=r.choice(G), k71=r.choice([121, 122]), k385=r.randint(1, 4), k386=r.randint(5, 8), k387=r.randint(0, 1), k388=r.randint(0, 1))
    return R.join(head, things), groups + ([124] if what >= 0.6 else [])


def base(settle, n, everything):
    for seed, x, y, text in R.dump('fuzz', 51000001, n(2500), '--only', everything): settle(random.Random(seed), f's-{seed - 1000000}', x, y, text, [], 800)
    for seed, x, y, text in R.dump('fuzz', 52000001, n(5000), '--only', everything.replace('R', '') + 'R'):
        r = random.Random(seed)
        text, groups = R.add_triggers(r, text)
        if r.random() < 0.6: text, groups = enrich(r, text, groups)
        settle(r, f'm-{seed - 2000000}', x, y, text, groups, 900)
    for seed, x, y, text in R.dump('trig', 500001, n(700)): settle(random.Random(seed + 77), f't-{seed}', 0.0, 105.0, text, list(range(1, 19)), 1300)
    for kind, make_one, count, steps in (('v', R.view_level, 700, 1000), ('j', R.stair_level, 400, 700), ('d', R.dash_level, 700, 900)):
        for i in range(500001, 500001 + n(count)):
            r = random.Random(f'{kind}{i}')
            text, watch = make_one(r)
            settle(r, f'{kind}-{i}', 1500.0 if 'kA20,1' in text.split(';')[0] else 0.0, 105.0 if kind != 'v' else 105.0 + r.choice([0, 60, 150]), text, watch, steps)


def pick(work, out):
    r = random.Random(5)
    tests = json.load(open(f'{work}/all.json'))['tests']
    kinds = {}
    for t in tests: kinds.setdefault(t['id'][0], []).append(t)
    chosen = [t for t in json.load(open(M4.SECOND))['tests'] if t.get('id') == 'ENV']
    for kind, count in dict(m=1700, s=350, t=200, v=300, d=150, j=100).items():
        some = kinds.get(kind, [])
        for t in sorted(r.sample(some, min(count, len(some))), key=lambda t: int(t['id'].split('-')[1])):
            t = {**t, 'id': 'G-' + t['id'], 'every': 8, 'runs': t['runs'] if r.random() < 0.15 else t['runs'][:1]}
            if kind != 't' and 'rand' not in t['log']: t['log'] = t['log'] + ['rand']
            chosen.append(t)
    # presses at any moment of a step
    some = [t for t in kinds['s'] + kinds['d'] if not t['runs'][0].get('tps') and len(t['runs'][0].get('in', [])) >= 3 and t['runs'][0]['end'] > 200 and 'kA10,1' not in t['level'].split(';')[0]]
    for t in r.sample(some, min(150, len(some))):
        run = dict(t['runs'][0]); presses = run.pop('in')
        frame = max(1, round(240 / run.get('fps', 60)))
        q, last = [], -1
        for k, down, *_ in presses:
            at = k + r.choice([0.05, 0.3, 0.45, 0.5, 0.55, 0.7, 0.95]); head = k // frame * frame
            if at <= last: at = last + 0.1
            last = at
            q.append([int(at // frame) * frame, round(at % frame, 3), down])
        run['q'] = q; run[r.choice(['cbs', 'cbs', 'cbs', 'cos'])] = 1; run['n'] = 'any moment'
        chosen.append({**t, 'id': 'C-' + t['id'], 'log': ['queue', 'frames'], 'every': 8, 'runs': [run]})
    for t in chosen:
        for i, run in enumerate(t.get('runs', [])): run.setdefault('tseed', 1 + i); run.setdefault('seed', 1 + i)
    M4.expected([t for t in chosen if 'sums' in t.get('log', []) and t.get('each', 1) == 1])
    commit = subprocess.run(['git', '-C', R.REPLICA, 'rev-parse', '--short', 'HEAD'], capture_output=True, text=True).stdout.strip()
    json.dump({'format': 1, 'suite': 3, 'replica': commit, 'tests': chosen}, open(out, 'w'), separators=(',', ':'))
    print(len(chosen), 'tests,', sum(len(t.get('runs', [])) for t in chosen), 'attempts,', os.path.getsize(out) // 1000, 'kB')


if __name__ == '__main__':
    if sys.argv[1] == 'make':
        R.base = base
        R.make(sys.argv[2], float(sys.argv[3]) if len(sys.argv) > 3 else 1.0)
        R.cover_all(sys.argv[2])
    else: pick(sys.argv[2], sys.argv[3])
