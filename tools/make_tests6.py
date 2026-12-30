#!/usr/bin/env python3
"""The sixth run, for mod 0.4.0: does a forced shake seed give the same floor in every attempt, and what does a used orb do under a Scale?

    python3 tools/make_tests6.py make WORK              candidates
    python3 tools/make_tests6.py pick WORK OLD OUT      OLD: a build folder of the replica without the orb rule; OUT: tests.json

K-*   Shake with a Static Camera near the ground, a flying player who comes down onto the floor and up again. Attempts: the same seed four times (the
      last one after the level was loaded again), another seed twice, Disable Shake once.
L-*   the same levels as the game plays them, three times: the floor has to differ, or the levels prove nothing
O-*   orbs used while, before or after a Scale changes them, at many frame and step rates; those where the orb rule decides are in, and as many others"""
import json, os, random, re, subprocess, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import random_tests as R
import make_tests4 as M4
from levels import obj, level, MODES

REPLICA = '/home/claude/replica'
ORBS = (36, 84, 141, 1022, 1330, 1333, 1704, 1751, 3004)


def shake_level(r):
    x = r.randint(150, 400); base = r.choice([60, 80, 100, 120, 150])
    things = [obj(211, x + 700, base, k57=124), obj(1914, x, 700, k71=124, k10=r.choice([0, 0.05, 0.3]), k101=r.choice([0, 2]))]
    for i in range(r.randint(1, 3)):
        things.append(obj(1520, x + r.choice([-30, 20, 60]) + 260 * i, 700, k75=r.choice([0.5, 1, 2, 3, 5, 10]), k10=r.choice([0.3, 1, 2.5]), k84=r.choice([0, 0.02, 0.05, 0.1])))
    if r.random() < 0.7: things.append(obj(1913, x + 30, 700, k371=r.choice([0.7, 1.2, 1.5, 2]), k10=r.choice([0, 0.5])))
    if r.random() < 0.3: things.append(obj(1, x + r.randint(200, 700), 45))
    mode = r.choice(['ship', 'ship', 'ufo', 'wave', 'swing'])
    return level(things, kA2=MODES[mode], kA3=int(r.random() < 0.25), kA4=r.choice([0, 0, 1, 2]))


def orb_level(r):
    """A cube jumps into an orb; a Scale of its group starts near the moment it is used"""
    x, up = r.randint(200, 420), r.choice([45, 60, 75, 90])
    group, centre = 101, 121
    things = [obj(r.choice(ORBS), x, up, k57=group, **({'k6': r.choice([45, 90, 30])} if r.random() < 0.3 else {}))]
    if r.random() < 0.5: things.append(obj(r.choice(ORBS + (1, 1)), x + r.choice([90, 150, 210]), r.choice([60, 90, 120]), k57=group))
    things.append(obj(211, x + r.choice([0, 0, 60, -45]), up, k57=centre))
    for _ in range(r.randint(1, 3)):
        things.append(obj(2067, max(5, x + r.randint(-90, 150)), 700, k51=group, k71=centre, k150=r.choice([2, 1.5, 0.5, 0.8, 1.2]), k151=r.choice([2, 1.5, 0.5, 0.8, 1.2]), k10=r.choice([0, 0, 0.05, 0.2, 0.5, 1])))
    if r.random() < 0.3: things.append(obj(901, max(5, x + r.randint(-60, 90)), 700, k51=group, k28=r.choice([0, 10]), k29=r.choice([10, -10]), k10=r.choice([0, 0.3])))
    if r.random() < 0.2: things.append(obj(1346, max(5, x + r.randint(-60, 90)), 700, k51=group, k71=centre, k68=r.choice([30, 90]), k10=r.choice([0, 0.3])))
    text = level(things, kA2=r.choice([0, 0, 0, 2, 5, 1]), kA4=0)
    # the button goes down before the orb and stays down on the way
    run = []
    k = max(3, int(x / 1.298) - r.randint(35, 70))
    for _ in range(3): run += [[k, 1], [k + r.randint(4, 30), 0]]; k = run[-1][0] + r.randint(6, 40)
    return text, run


def play(tests, out, build):
    os.makedirs(out, exist_ok=True)
    json.dump({'format': 1, 'suite': 3, 'tests': tests}, open(out + '/in.json', 'w'))
    subprocess.run([sys.executable, REPLICA + '/tools/run_tests.py', out + '/in.json', out], env={**os.environ, 'REPLICA_BUILD': build}, check=True, stderr=subprocess.DEVNULL)
    return {t['id']: open(f"{out}/{t['id']}.txt").read() for t in tests}


def floors(text):
    """attempt -> the floor after every step"""
    found, now, last = {}, None, None
    for line in text.splitlines():
        if line.startswith('run '): now = found.setdefault(line[4:], []); last = None
        elif now is not None and line.startswith('s '): now.append(last)
        elif now is not None and line.startswith(('lb', 'le')) and (m := re.search(r' minY=(\S+)', line)): last = m[1]
    return found


def make(work):
    os.makedirs(work, exist_ok=True)
    r = random.Random(60606)
    shakes, orbs = [], []
    for i in range(400):
        fps = r.choice([60, 60, 60, 144, 240, 30]); tps = r.choice([0, 0, 0, 480, 720, 1000])
        one = dict(end=int(900 * (tps or 240) / 240), fps=fps, y=float(r.choice([200, 260, 320])), **({'tps': tps, 'way': r.choice(['patch', 'call'])} if tps else {}))
        k, keys = r.randint(20, 60), []
        while k < one['end']: long = r.randint(20, 160); keys.append([k, 1]); keys.append([k + r.randint(4, 30), 0]); k = keys[-1][0] + long
        a, b = r.randint(0, 999999), r.randint(0, 999999)
        text = shake_level(r)
        run = lambda n, **k: dict(n=n, **one, **{'in': keys}, tseed=1, seed=1, **k)
        runs = [run(f'seed {a} try {n}', shake=a, **({'reload': 1} if n == 4 else {})) for n in (1, 2, 3, 4)] + [run(f'seed {b} try {n}', shake=b) for n in (1, 2)] + [run('no shake', shake='off')]
        shakes.append(dict(id=f'K-{i}', card='SHAKE', title=f'Forced shake seeds {a} and {b}', level=text, log=['sums', 'frames', 'shake'], every=1, runs=runs))
    for i in range(3000):
        text, keys = orb_level(r)
        tps = r.choice([0, 0, 0, 480, 712, 1200, 60]); f = (tps or 240) / 240
        run = dict(n='press', end=int(500 * f), fps=r.choice([30, 60, 60, 75, 144, 240]), tseed=1, seed=1, **{'in': [[int(k * f), d] for k, d in keys]}, **({'tps': tps, 'way': r.choice(['patch', 'call'])} if tps else {}))
        orbs.append(dict(id=f'O-{i}', card='ORB', title='A used orb under a Scale', level=text, watch=[101], log=['sums', 'frames'], every=1, runs=[run]))
    json.dump(dict(shakes=shakes, orbs=orbs), open(work + '/all.json', 'w'))


def pick(work, old, out):
    all_ = json.load(open(work + '/all.json'))
    new = REPLICA + '/build'
    logs = play(all_['shakes'], work + '/k', new)
    good, seen = [], []
    for t in all_['shakes']:
        f = floors(logs[t['id']]); names = [q['n'] for q in t['runs']]
        a, b, off = f[names[0]], f[names[4]], f[names[6]]
        assert all(f[n] == a for n in names[:4]) and f[names[5]] == b, t['id']
        # the floor differs in many steps, and the player feels it: his own lines differ
        feels = lambda n: re.findall(r'^e1 .*? y=\S+', re.search(rf'^run {re.escape(n)}$(.*?)(?=^run |\Z)', logs[t['id']], re.S | re.M)[1], re.M)
        moved = sum(x != y for x, y in zip(a, off))
        if moved > 40 and len(a) > 200: seen.append((feels(names[0]) != feels(names[4]), moved, t))
    seen.sort(key=lambda s: (-s[0], -s[1]))
    print(len(seen), 'levels with a moving floor,', sum(s[0] for s in seen), 'where the player feels it')
    good = [t for *_, t in seen[:50]]
    free = [dict(t, id='L' + t['id'][1:], title='The same with the shakes of the game', runs=[dict({k: v for k, v in t['runs'][0].items() if k not in ('shake', 'reload')}, n=f'free {n}', shake='free') for n in (1, 2, 3)]) for t in good[:12]]
    a, b = play(all_['orbs'], work + '/o', new), play(all_['orbs'], work + '/old', old)
    differ = [t for t in all_['orbs'] if a[t['id']] != b[t['id']]]
    used = [t for t in all_['orbs'] if a[t['id']] == b[t['id']]]
    print(len(differ), 'orb levels where the rule decides')
    r = random.Random(6)
    orbs = r.sample(differ, min(110, len(differ))) + r.sample(used, 50)
    chosen = [t for t in json.load(open(M4.SECOND))['tests'] if t.get('id') == 'ENV'] + good + free + orbs
    M4.expected(good + orbs)
    commit = subprocess.run(['git', '-C', REPLICA, 'rev-parse', '--short', 'HEAD'], capture_output=True, text=True).stdout.strip()
    json.dump({'format': 1, 'suite': 3, 'replica': commit, 'tests': chosen}, open(out, 'w'), separators=(',', ':'))
    print(len(chosen), 'tests,', sum(len(t.get('runs', [])) for t in chosen), 'attempts,', os.path.getsize(out) // 1000, 'kB')


if __name__ == '__main__': make(sys.argv[2]) if sys.argv[1] == 'make' else pick(*sys.argv[2:5])
