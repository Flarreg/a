"""One function per open item of the physics reference (part 5): looks at the logs and says which version the game follows.

A, B, C are the versions of the item's card; "holds" / "fails" for a derived claim; "data" where the numbers themselves are
the answer; "?" when the log fits none of them. Heights in the log are world heights (editor height + 90).
"""
import struct
from lablog import Missing, bits32, bits64, f32, f64

CARDS = {}


def card(id, title):
    def keep(f): CARDS[id] = (title, f); return f
    return keep


near = lambda a, b, e=0.002: a is not None and b is not None and abs(a - b) <= e
num = lambda v: '-' if v is None else f'{v:.4g}' if isinstance(v, float) and abs(v) < 1000 else f'{v:.2f}' if isinstance(v, float) else str(v)
nums = lambda vs: ', '.join(num(v) for v in vs)
pick = lambda a, b, other='?': 'A' if a and not b else 'B' if b and not a else other
band = lambda r, k: (r.layer(k, 'minY'), r.layer(k, 'maxY'))
changed = lambda r, word, a=1, who=1: r.first(lambda k: r.val(k, word, who) != r.val(k - 1, word, who), a)
after = lambda e: e.f[3] if len(e.f) > 3 else e.f[1]          # a vy event: what the speed really became


def moves(e, key):
    """OLD NEW of x, y or v in a line that ends in such pairs."""
    return e.f[e.f.index(key) + 1:e.f.index(key) + 3] if key in e.f else None


# ---------------------------------------------------------------------------------------------- numbers, steps, frames

@card('U2-01', 'Order of operations and rounding: the 38 single steps bit by bit')
def u2_01(T):
    bad, n = [], 0
    for (tid, i), (vy, y) in VECTORS.items():
        r = T(tid).run(f'row {i}')
        gv, gy = bits64(r.val(40, 'vy', at='u')), bits32(r.val(40, 'y', at='u')); n += 1
        if (gv, gy) != (vy, y): bad.append(f'row {i}: vy {r.val(40, "vy", at="u")!r} for {f64(vy)!r}, y {r.val(40, "y", at="u")!r} for {f32(y)!r}')
    return 'holds' if not bad else 'fails', f'{n - len(bad)} of {n} rows equal in every bit' + ''.join('\n' + b for b in bad)


@card('C1-02', 'Rounding of the step count per frame')
def c1_02(T):
    off, total = [], 0
    for r in T('C1-02').runs.values():
        steps = [e.f[0] for e in r.ev('n')]; got = [e.f[1] for e in r.ev('delta')]
        for d, n in zip(got, steps):
            total += 1
            if n != round(d * 240): off.append((r.name, d, n))
    return pick(total and not off, any(n < round(d * 240) for _, d, n in off)), f'{total} frames, {len(off)} with another count than round(D * 240)' + (f', first {off[0]}' if off else '')


@card('U1-01', 'How getModifiedDelta rounds and carries')
def u1_01(T):
    out, r = [], T('U1-01').run('calls')
    calls = [e.f for e in r.events if e.tag == 'delta' and e.k < 0]
    for dt in dict.fromkeys(f[0] for f in calls):
        rows = [f for f in calls if f[0] == dt]
        out.append(f'{dt:.6g}: returns {nums([f[1] * 240 for f in rows[:5]])} steps, carry {nums([f[2] * 240 for f in rows[:5]])}')
    small = next((f for f in calls if near(f[0], 0.0021, 1e-6)), None)
    kind = '?' if small is None else 'rounding' if small[1] > 0 else 'floor'
    return kind, '\n'.join(out)


@card('U1-02', 'Largest frame time')
def u1_02(T):
    out = [(r.name, max((e.f[0] for e in r.ev('n')), default=0)) for r in T('U1-02').runs.values()]
    whole = all(abs(n - float(name.split()[0]) * 240) <= 1 for name, n in out)
    return 'no clamp' if whole else 'clamped', ', '.join(f'{a}: {n} steps' for a, n in out)


@card('C1-01', 'Time step at timewarps above 1')
def c1_01(T):
    vals = {}
    for r in T('C1-01').runs.values():
        kx = r.first(lambda k: r.val(k, 'x') >= 300)
        vals[r.name] = sorted({e.f[1] for e in r.ev('dt', 1, kx, r.last)}) or [0.25]
    low = {r.name: nums(sorted({e.f[1] for e in r.ev('dt', 1, 200)})) for r in T('C1-01-low').runs.values()}
    every = [v for vs in vals.values() for v in vs]
    return pick(any(near(v, 0.1875) for v in every), all(near(v, 0.25) for v in every)), f'dt60 behind the trigger (1.5): {({k: nums(v) for k, v in vals.items()})}; with 0.3: {low}'


@card('U1-04', 'When a timewarp trigger acts')
def u1_04(T):
    rows = []
    for r in T('U1-04').runs.values():
        kx = r.first(lambda k: r.val(k, 'x') >= 300); kd = next((e.k for e in r.ev('dt', 1, 100) if near(e.f[1], 0.125)), None)
        rows.append((r.name, kx, kd))
    done = [b - a for _, a, b in rows if b is not None]
    verdict = 'next step' if len(done) == 4 and set(done) == {1} else 'frame end' if len(done) == 4 and all(b % 4 == 0 for _, _, b in rows) else '?'
    return verdict, '; '.join(f'{n}: crossed in step {a}, half speed from step {b}' for n, a, b in rows)


@card('C1-03', 'checkForEnd: per step or per frame')
def c1_03(T):
    r = T('C1-03').run('60 fps')
    frames = r.ev('f'); calls = [e for e in r.ev('ph') if e.f[0] == 'end?']
    per = len(calls) / max(1, len(frames))
    return pick(3 < per <= 4.5, 0.5 < per < 1.5), f'{len(calls)} calls in {len(frames)} frames at 60 fps; steps {[e.k for e in calls[:6]]}'


@card('U7-05', 'End trigger 3600')
def u7_05(T):
    out = []
    for tid in ('U7-05', 'U7-05-instant'):
        r = T(tid).run('run')
        out.append(f'{tid}: ' + ', '.join(f'{e.tag} in step {e.k}' for e in r.events if e.tag in ('win', 'complete', 'die')) + f', last step {r.last}')
    r = T('U7-05').run('run')
    return ('dies' if r.death is not None else 'won at the crossing'), '\n'.join(out)


# ---------------------------------------------------------------------------------------------- inputs

@card('U3-01', 'Which step a queued input reaches')
def u3_01(T):
    out = {r.name: [e.k for e in r.ev('btn', a=230)] for r in T('U3-01').runs.values()}
    first = len(set(out.get('both off', [0, 1]))) == 1; each = out.get('Click On Steps') == [240, 241, 242, 243]
    return 'holds' if first and each else 'other', '; '.join(f'{n}: steps {k}' for n, k in out.items())


@card('U1-03', 'What a half step runs')
def u1_03(T):
    r = T('U1-03').run('press at 1.75, release at 3.25'); out, parts = [], []
    for e in r.events:          # the parts of a step in the order they ran; a split step has two
        if e.tag == 's': parts.append((e.k, e.half, []))
        if parts and e.tag in ('s', 'ph', 'btn', 'dt'): parts[-1][2].append(' '.join([e.tag] + [num(v) for v in e.f[(1 if e.tag == 's' else 0):]]))
    split = sorted({k for k, half, _ in parts if half})
    for k, half, calls in parts:
        if k in split or k + 1 in split: out.append(f'step {k}{", half tick" if half else ""}: ' + '; '.join(calls))
    late = [e.k for e in T('U1-03').run('release late in the step').ev('s') if e.half]
    return ('data' if split else 'no split'), '\n'.join(out) + f'\nsplit steps: {split}; with a release in the second half: {late}'


@card('U3-02', 'Which presses split a step')
def u3_02(T):
    out = []
    for m in ('cube', 'ship', 'ball', 'ufo', 'wave', 'robot', 'spider', 'swing'):
        t = T(f'U3-02-{m}'); suite = {x['n']: x for x in t.suite['runs']}
        for r in t.runs.values():
            halves = {e.k for e in r.ev('s') if e.half}
            row = []
            for step, off, down in (q[:3] for q in suite[r.name]['q']):
                k = step + int(off); f = off % 1
                rel = [e.f[0] for e in r.ev('rlv', a=k - 1, b=k) if e.f[2] == down]
                row.append(f'{"press" if down else "release"} at {f:.2f}: {"split" if k in halves else "whole"}{" (relevant " + str(rel[-1]) + ")" if rel else ""}')
            out.append(f'{m}, {r.name}: ' + ', '.join(row))
    return 'data', '\n'.join(out)


@card('U3-03', 'Order of edges with one timestamp')
def u3_03(T):
    out = {}
    for r in T('U3-03').runs.values(): out[r.name] = ('' .join('P' if e.tag == 'push' else 'R' for e in r.events if e.tag in ('push', 'rel') and 58 <= e.k <= 66), r.val(66, 'H'), max(r.series('vy', 58, 66)))
    first = out.get('P R P R', ('',))[0]
    return 'first in, first out' if first == 'PRPR' else 'other', '; '.join(f'{n}: {a or "nothing"}, held after it {h}, highest vy {num(v)}' for n, (a, h, v) in out.items())


@card('U3-04', 'First step of an attempt and a held button')
def u3_04(T):
    t, out = T('U3-04'), []
    for r in t.runs.values():
        b = [f'step {e.k}: {"press" if e.f[0] else "release"}' for e in r.ev('btn', b=3)]
        out.append(f'{r.name}: ' + (', '.join(b) or 'no button call') + f'; vy {nums(r.series("vy", 0, 3))}; held {nums(r.series("H", 0, 2))}')
    r = t.run('held')
    return 'holds' if any(e.k == 0 and e.f[0] for e in r.ev('btn')) and r.val(1, 'vy') > 10 else 'other', '\n'.join(out)


@card('U3-05', 'Two input devices at once')
def u3_05(T):
    out = []
    for m in ('ufo', 'ship'):
        for r in T(f'U3-05-{m}').runs.values():
            out.append(f'{m}, {r.name}: ' + ', '.join(f'step {e.k} {"press" if e.f[0] else "release"}' for e in r.ev('btn', a=90)))
    double = [e.k for e in T('U3-05-ufo').run('key held, click').ev('btn', a=125, b=150) if e.f[0]]
    return 'second press counts' if double else 'second press is dropped', '\n'.join(out)


# ---------------------------------------------------------------------------------------------- gamemodes, bands

@card('C4-08', 'Band after a mode portal or a zoom: does it count as moved')
def c4_08(T):
    out, votes = [], set()
    for m in ('ship', 'ufo', 'ball', 'swing'):
        r = T(f'C4-08-{m}').run('no press'); k = changed(r, 'mode')
        v = r.val(k + 1, 'vy'); votes.add(v == 0); out.append(f'{m}: portal in step {k}, vy next step {num(v)}')
    r = T('C4-08-zoom').run('rest'); k = r.first(lambda k: r.layer(k, 'zoom') != r.layer(k - 1, 'zoom'), 600)
    v = None if k is None else r.val(k + 1, 'vy')
    out.append(f'zoom in step {k}, vy next step {num(v)}: ' + ('A' if v == 0 else 'B' if v is not None else '?'))
    return ('A' if votes == {True} else 'B' if votes == {False} else 'mixed'), '\n'.join(out)


@card('C4-01', 'Falling test of an upside-down player 2, old physics')
def c4_01(T):
    out, at = [], {}
    for tag in ('old', 'kA32'):
        for m in ('ship', 'ufo', 'cube', 'robot', 'ball'):
            r = T(f'C4-01-{m}-{tag}').run('fall'); k = next((e.k for e in r.ev('fal', 2) if e.f[1]), None)
            v = None if k is None else r.val(k - 1, 'vy', 2); at[m, tag] = v
            out.append(f'{m} {tag}: falling from step {k}, vy before it {num(v)}; vy {nums(r.series("vy", 0, 4, 2))}')
    old = [v for (m, t), v in at.items() if t == 'old' and v is not None]
    return pick(old and all(v > 1.5 for v in old), old and all(v < 1 for v in old)), '\n'.join(out)


@card('C4-05', 'Second portal of the same mode')
def c4_05(T):
    out, new = [], []
    for tid in ('C4-05', 'C4-05-wave'):
        r = T(tid).run('hold'); k = r.first(lambda k: band(r, k) != band(r, k - 1), 600)
        new.append(k is not None); out.append(f'{tid}: band {band(r, 660)}' + (f' becomes {band(r, r.last)} in step {k}, vy {num(r.val(k - 1, "vy"))} to {num(r.val(k, "vy"))}' if k else ' stays'))
    return pick(all(new), not any(new)), '\n'.join(out)


@card('C4-07', 'Height of a moved portal')
def c4_07(T):
    r = T('C4-07').run('run'); k = changed(r, 'mode', 500); b = band(r, k + 1) if k else None
    d = T('C4-07-dual').run('run'); kd = next((e.k for e in d.ev('dual>', a=500)), None)
    return pick(b == (270, 570), b == (90, 390)), f'ship portal in step {k}: band {b}; dual portal in step {kd}: band {band(d, kd + 1) if kd else None}'


@card('C4-09', 'Rounding of the band of a spider portal')
def c4_09(T):
    r = T('C4-09').run('hold'); k = changed(r, 'mode', 300); b = band(r, k + 1) if k else None; rest = []
    for m in ('ship', 'ball', 'ufo', 'wave', 'swing'):
        q = T(f'C4-09-{m}').run('hold'); rest.append(f'{m} {band(q, q.last)}')
    return pick(b == (210, 480), b == (180, 450)), f'spider portal at editor y 255: band {b}; the others: ' + ', '.join(rest)


@card('U4-01', 'Bands under a Static Camera')
def u4_01(T):
    out = []
    for tag in 'abc':
        r = T(f'U4-01-{tag}').run('hold'); last, row = None, []
        for k in range(r.last + 1):
            if band(r, k) != last: last = band(r, k); row.append((k, last))
        shown = row if len(row) <= 14 else row[:8] + row[-6:]
        out.append(f'{tag}: {len(row)} different bands; ' + '; '.join(f'step {k}: {num(a)} to {num(b)}' for k, (a, b) in shown))
    return 'data', '\n'.join(out)


@card('U4-02', 'The extra 1.0 on the band floor during a zoom')
def u4_02(T):
    out, r = [], T('U4-02').run('hold')
    busy = [k for k in range(690, r.last + 1) if r.layer(k, 'zoom') != r.layer(k, 'zoomTo')]
    ys = sorted({r.val(k, 'y') for k in busy}); rest = sorted({r.val(k, 'y') for k in range(600, 690)})
    s = T('U4-02-ship').run('rest'); sy = sorted({s.val(k, 'y') for k in range(690, s.last + 1)})
    verdict = 'holds' if busy and ys == [101] else 'fails' if ys == [100] else '?'
    return verdict, f'wave: zoom runs in steps {busy[0] if busy else None} to {busy[-1] if busy else None}, y there {nums(ys[:6])}, before {nums(rest)}; ship at rest: y {nums(sy[:6])}'


@card('U4-03', 'Flight band after a Start Position')
def u4_03(T):
    out = {m: band(T(f'U4-03-{m}').run('start'), 3) for m in ('ship', 'ball', 'spider', 'wave')}
    return ('floor band' if out['ship'] == (90, 390) else "Start Position's y"), ', '.join(f'{m} {b}' for m, b in out.items()) + ' (Start Position at world y 795)'


@card('U7-12', 'Flight band of a level that starts in a cube dual')
def u7_12(T):
    out = {m: band(T(f'U7-12-{m}').run('run'), 5) for m in ('cube', 'robot')}
    return 'holds' if out['cube'] == (90, 360) else 'other', f'{out}'


@card('C4-02', 'Held button on the ground during a dash')
def c4_02(T):
    r = T('C4-02').run('hold'); ks = [k for k in range(488, 516) if r.val(k, 'dash') == 1]; g = [r.val(k, 'G', at='u') for k in ks]
    return pick(g and not any(g), g and all(g)), f'dash since step {changed(r, "dash")}; G behind the last block while dashing: {sorted(set(g))} ({len(g)} steps)'


@card('C4-03', 'Slope-jump bonus in the first 0.1 s')
def c4_03(T):
    out, fits = [], {}
    for m in ('cube', 'robot', 'ball'):
        t = T(f'C4-03-{m}'); a = b = n = 0; row = []
        for r in t.runs.values():
            if not r.name.startswith('press'): continue
            k = int(r.name.split()[1]); sv, start = r.val(k - 1, 'slopeVel'), r.val(k - 1, 'slopeStart'); jumps = r.ev('vy', 1, k, k)
            if not r.val(k - 1, 'onSlope') or not sv or len(jumps) < 2: continue
            ks = r.first(lambda s: r.val(s, 'onSlope') == 1); age = (k - ks) / 240
            share = (jumps[1].f[1] - after(jumps[0])) / (0.25 * sv)
            if age >= 0.1: continue
            n += 1; a += near(share, max(0.4, 10 * age), 0.06); b += near(share, 1, 0.01); row.append(f'{share:.2f}')
        fits[m] = (a, b, n); out.append(f'{m}: share of the bonus on the first steps: {", ".join(row) or "no slope jump seen"}')
    a, b, n = fits['cube']
    return pick(n and a > b, n and b > a), '\n'.join(out)


@card('C4-04', 'World ceiling')
def c4_04(T):
    t = T('C4-04'); r = t.run('y 2795'); top = r.layer(10, 'levelTop')
    return pick(r.death is not None, r.death is None), f'm_maxGameplayY {num(top)}; from y 2795: death in step {r.death}; from y 2805: death in step {t.run("y 2805").death}'


@card('C4-06', 'Cube spin after a ramp launch')
def c4_06(T):
    v = []
    for m in (0, 1):
        r = T(f'C4-06-{m}').run('run'); k = next((e.k for e in r.ev('bst', 1)), None); v.append(None if k is None else r.val(k, 'spin'))
    n, m = v
    return ('A' if near(n, -207.692, 0.1) and near(m, -270, 0.1) else 'B' if near(n, -270, 0.1) else 'C' if n and n > 0 else '?'), f'normal {num(n)}, mini {num(m)}'


@card('C7-02', "Does a pad always end the robot's boost")
def c7_02(T):
    out, flat = [], []
    for q in (0, 1):
        r = T(f'C7-02-{q}').run('hold'); k = next((e.k for e in r.events if e.tag in ('prp', 'bmp') and e.f[0] == 1), None)
        v = [r.val(k + i, 'vy') for i in (0, 1, 10, 40)] if k else []; flat.append(bool(v) and near(v[1], v[2], 0.01))
        out.append(f'Fix Robot Jump {q}: pad in step {k}, vy after 0, 1, 10, 40 steps {nums(v)}, boost forbidden {r.val(k + 1, "Hb") if k else None}')
    return pick(flat[0] and not flat[1], not flat[0] and not flat[1]), '\n'.join(out)


@card('C2-01', 'Cap of the slope jump: float or double')
def c2_01(T):
    v = [(e.f[2], e.f[1], after(e)) for e in T('C2-01').run('jump').ev('vy', 1, 450, 450)]
    last = v[-1][2] if v else None
    return ('float' if near(last, 5.402, 1e-9) else 'double' if near(last, 5.401, 1e-9) else '?'), f'setYVelocity in step 450 (type, value, result): {v}'


@card('C2-02', "Rounding of the wave's speed")
def c2_02(T):
    r = T('C2-02').run('hold'); k = r.first(lambda k: r.val(k, 'mode') != 8 and r.val(k - 1, 'mode') == 8, 250); v = r.val(k, 'vy') if k else None
    return ('rounded' if v == 2.5965 else 'unrounded' if near(v, 2.5965, 1e-6) else '?'), f'vy after the cube portal in step {k}: {v!r}'


# ---------------------------------------------------------------------------------------------- collision

@card('C5-15', 'Flip grace of a wave without a D block')
def c5_15(T):
    out, age = [], {}
    for tag in 'abc':
        r = T(f'C5-15-{tag}').run('hold'); k = changed(r, 'upside', 300); d = r.death; age[tag] = None if d is None or k is None else d - k
        out.append(f'{tag}: turned in step {k}, death ' + (f'{age[tag]} steps later at y {num(r.val(d, "y", at="u"))}' if d is not None else 'none') + f', y 15 and 30 steps after the turn {nums([r.val(k + 15, "y"), r.val(k + 30, "y")]) if k else ""}')
    quick = [age[t] is not None and age[t] < 23 for t in 'ab']
    return pick(all(quick), not any(quick)), '\n'.join(out) + f'\ncontrol with D blocks: {"seated" if age["c"] is None else "dies, so the D block rule is wrong"}'


@card('C5-11', 'Crush rule: only with Enable Player Squeeze')
def c5_11(T):
    d = {n: T(f'C5-11-ball-{n}').run('roll').death for n in ('20.5-0', '20.5-1', '21.5-0', '21.5-1')}
    r = T('C5-11-ball-20.5-1').run('roll'); k = d['20.5-1'] or 440
    return pick(d['20.5-0'] is None and d['20.5-1'] is not None, d['20.5-0'] is not None and d['20.5-1'] is not None), f'death steps {d}; head and foot line in step {k}: {nums([r.val(k, "head", at="p"), r.val(k, "foot", at="p")])}'


@card('U5-05', 'Corridors lower than the player')
def u5_05(T):
    out, fine = [], []
    for m, n in (('ship', 'hold'), ('cube', 'run')):
        dead = {g: T(f'U5-05-{m}-{g}').run(n).death for g in ('30', '26', '24', '23', '20', '19.6', '19.4', '19')}
        fine.append(all((d is None) == (float(g) >= 19.5) for g, d in dead.items())); out.append(f'{m}: alive at ' + ', '.join(g for g, d in dead.items() if d is None) + '; dead at ' + ', '.join(f'{g} (step {d})' for g, d in dead.items() if d is not None))
    return 'holds' if all(fine) else 'fails', '\n'.join(out)


@card('U5-07', 'Offset hitboxes of eight hazards')
def u5_07(T):
    t, out, names = T('U5-07'), [], ('0', '90', '180', 'flip x', 'scale 2')
    boxes = [o for o in t.hit.values() if o['id'] in (243, 244, 422, 447, 1720, 1721, 1726, 1729)]
    died = {e.f[1]: e.k for e in reversed(t.run('through all').ev('die'))}
    for n in range(0, len(boxes), 5):
        out.append(f"{boxes[n]['id']}: " + ', '.join(f"{names[i]} ({num(o['rx0'] + o['rw'] / 2 - o['x'])}, {num(o['ry0'] + o['rh'] / 2 - o['y'])}) {num(o['rw'])} x {num(o['rh'])}" + (f" dies {num(o['x'] - t.run('through all').val(died[o['uid']], 'x', at='u'))} before" if o['uid'] in died else '') for i, o in enumerate(boxes[n:n + 5])))
    return 'data', 'box centre minus position, size:\n' + '\n'.join(out)


@card('U5-08', 'Solids that do nothing')
def u5_08(T):
    out, calls = [], 0
    for tid, n in (('U5-08-side', 'run'), ('U5-08-top', 'jumps')):
        t = T(tid); r = t.run(n)
        for id in (506, 520, 902, 1024, 1529):
            us = {u for u, o in t.objs.items() if o['id'] == id}
            if not us: out.append(f'{tid} {id}: not in the level'); continue
            o = t.objs[min(us)]; c = [e for e in r.ev('sol', 1) if e.f[1] in us]; calls += len(c)
            out.append(f"{tid} {id}: type {o['type']}, passable {o['passable']}, no touch {o['notouch']}, decoration {o['deco']} {o['deco2']}, {len(c)} collision calls, {sum(e.f[2] for e in c)} hits, y raised {any(moves(e, 'y') for e in c)}")
    return 'never collide' if not calls else 'collide', '\n'.join(out)


@card('U5-10', 'Box after a size portal in the same pass')
def u5_10(T):
    out, same, alive = [], 0, 0
    for x in ('286', '287', '287.5', '288', '289'):
        r = T(f'U5-10-{x}').run('run'); k = r.first(lambda k: near(r.val(k, 'size', at='c'), 0.6)); d = r.death
        same += d is not None and d == k; alive += d is None; out.append(f'spike at {x}: mini in step {k}, death in step {d}')
    return 'holds' if same else 'fails' if alive else '?', '; '.join(out)


@card('U5-02', 'High Detail objects in Low Detail mode')
def u5_02(T):
    d = {f'{n} {l}': T(f'U5-02-{n}-{l}').run('run').death for n in ('spike', 'block') for l in (0, 1)}
    there = {f'{n} {l}': any(o['id'] == i for o in T(f'U5-02-{n}-{l}').objs.values()) for n, i in (('spike', 8), ('block', 1)) for l in (0, 1)}
    gone = d['spike 1'] is None
    return ('removed' if gone else 'stay'), f'death step (0 = Low Detail off): {d}; in the level: {there}'


@card('U5-03', 'Solids turned by a free angle')
def u5_03(T):
    out, y = [], {}
    for tag in 'abc':
        t = T(f'U5-03-{tag}'); r = t.run('fall'); u = t.uid(1); y[tag] = r.val(80, 'y'); b = t.hit.get(u, {})
        w, h, turn = (r.object(u, 80, n) for n in ('rw', 'rh', 'rot'))          # as it is during the attempt, if the block is watched
        out.append(f"{tag}: rests at y {num(y[tag])}, box {num(w or b.get('rw'))} x {num(h or b.get('rh'))}, turned by {num(turn if turn is not None else t.objs[u]['rx'])}")
    v = y['a']
    return ('bounding box' if near(v, 171.2, 0.3) else 'rotation ignored' if near(v, 165, 0.3) else '?'), '\n'.join(out)


@card('U5-06', 'Negative scale without kA33')
def u5_06(T):
    out, w = [], None
    for tag in ('-1', '-1-kA33', '-0.5'):
        t = T(f'U5-06{tag}'); u = t.uid(1); b = t.hit[u]; w = b['rw'] if w is None else w
        out.append(f"scale {tag}: box {num(b['rw'])} x {num(b['rh'])}; " + ', '.join(f'{r.name}: {len([e for e in r.ev("sol", 1) if e.f[1] == u])} collision calls' for r in t.runs.values()))
    return 'holds' if w is not None and w < 0 else 'fails', '\n'.join(out)


@card('U5-09', 'Section cells of big and moved objects')
def u5_09(T):
    t = T('U5-09-big'); u = t.uid(1); xs = [r.val(e.k, 'x', at='u') for r in t.runs.values() for e in r.ev('sol', 1) if e.f[1] == u]
    t2 = T('U5-09-moved'); u2 = t2.uid(1); rows = []
    for r in t2.runs.values():
        km = r.first(lambda k: r.object(u2, k, 'x') is not None and r.object(u2, k, 'x') < 700); ks = next((e.k for e in r.ev('sol', 1) if e.f[1] == u2), None)
        rows.append((r.name, km, ks))
    inside = xs and min(xs) >= 900 and max(xs) < 1200
    late = {n: b - a for n, a, b in rows if a is not None and b is not None}
    return ('holds' if inside else 'fails') + (', refiled at once' if late and set(late.values()) == {1} else ', refiled later' if late else ''), f'block 600 wide at x 1000: collision calls from x {num(min(xs)) if xs else None} to {num(max(xs)) if xs else None}\nsteps from the move to the first call: {late}'


@card('C5-07', 'Turned round hazards')
def c5_07(T):
    out, top = [], {}
    for tag in ('still', 'turned-45', 'turned-360'):
        t = T(f'C5-07-{tag}'); r = t.run('through all'); hit = {e.f[1]: e.f[3] for e in r.ev('die')}
        top[tag] = max((t.objs[u]['y'] - 90 for u in hit if u in t.objs), default=None)
        out.append(f'{tag}: highest deadly saw {num(top[tag])}, tested as a turned box {sum(1 for v in hit.values() if v)} of {len(hit)}, box tests {len(r.ev("obb"))}')
    return pick(top['still'] == top['turned-360'], top['still'] is not None and top['turned-360'] is not None and top['turned-360'] < top['still']), '\n'.join(out)


@card('C5-10', 'Head hit by a solid that moves into a falling player')
def c5_10(T):
    r = T('C5-10').run('jump'); c = [e for e in r.ev('sol', 1, 240) if e.f[2]]
    v = moves(c[0], 'v') if c else None
    return pick(v and near(v[1], -1.0, 0.01), bool(c) and v is None), f'first contact in step {c[0].k if c else None}: vy {num(v[0]) if v else "unchanged"}{" to " + num(v[1]) if v else ""}, ground speed {num(r.val(c[0].k, "gvNow", at="c")) if c else None}'


@card('C5-12', 'Contact half of a mini player at a size portal')
def c5_12(T):
    out, far = [], []
    for r in T('C5-12').runs.values():
        k = r.first(lambda k: r.val(k, 'size', at='c') == 1.0); d = 300 - r.val(k, 'x', at='u') if k else None; far.append(d); out.append(f'{r.name}: step {k}, {num(d)} before the portal')
    ok = [d for d in far if d is not None]
    return pick(ok and max(ok) > 24.5 - 0.35 and all(24.5 - 1.2983 < d <= 24.5 for d in ok), ok and all(d <= 24.5 - 1.2983 for d in ok)), '; '.join(out)


@card('C5-14', 'The 0.1 s limits: 0.1 or 0.1f')
def c5_14(T):
    out, verdicts = [], []
    for tid, safe in (('C5-14', lambda r, k: any(near(after(e), -2.0, 1e-9) for e in r.ev('vy', 1, k, k))), ('C5-14-block', lambda r, k: r.death is None or r.death > k + 1)):
        row = {}
        for r in T(tid).runs.values():
            k = int(r.name.split()[1]); row[k] = safe(r, k)
        rule = {k: 70 <= k <= 480 for k in row}
        verdicts.append('A' if row == rule else 'B' if all(row.values()) else '?'); out.append(f'{tid}: grace in steps {[k for k, v in row.items() if v]}, none in {[k for k, v in row.items() if not v]}: ' + {'A': '0.1', 'B': '0.1f', '?': 'neither'}[verdicts[-1]])
    return verdicts[0], '\n'.join(out)


@card('U8-02', 'World floor grace of a Free Mode wave')
def u8_02(T):
    r = T('U8-02').run('hold'); d = next(iter(r.ev('die')), None); k = changed(r, 'upside', 150)
    return ('holds' if d and d.f[1] == 0 and d.k - (k or 0) >= 23 else 'fails'), f'turned in step {k}, death in step {d.k if d else None} by {"nothing (out of bounds)" if d and d.f[1] == 0 else f"object {d.f[2]}" if d else None}'


@card('U8-03', 'Mini wave through a thin slab')
def u8_03(T):
    d = {y: T(f'U8-03-{y}').run('hold').death for y in ('56.4', '57.0', '56.0', '55.4')}
    return ('holds' if d['56.4'] is None and d['55.4'] is not None else 'fails'), f'death steps by slab height: {d}'


@card('U8-04', 'Lift chain and the order of solids')
def u8_04(T):
    a, b = (T(f'U8-04-{t}').run('run').series('y', 205, 211) for t in ('down', 'up'))
    return ('holds' if a[2] == 135 and b[2:5] == [115, 125, 135] else 'fails'), f'y in steps 205 to 211: {nums(a)} and {nums(b)}'


@card('U8-07', 'Grounded placement by the flip grace')
def u8_07(T):
    t = T('U8-07'); r = t.run('none'); k = r.first(lambda k: r.val(k, 'y') - r.val(k - 1, 'y') > 8, 200)
    back = [int(q.name.split()[1]) for q in t.runs.values() if q.name.startswith('press') and q.first(lambda s: r.val(s, 'upside') == 1 and q.val(s, 'upside') == 0, int(q.name.split()[1]), int(q.name.split()[1])) is not None]
    return ('holds' if k and r.val(k, 'G') and k + 1 in back else 'fails'), f'placed in step {k} at y {num(r.val(k, "y")) if k else None}, vy {num(r.val(k, "vy")) if k else None}, G {r.val(k, "G") if k else None}; death {r.death}; a press turns him back in steps {back}'


# ---------------------------------------------------------------------------------------------- slopes, moving solids

@card('C5-01', 'Slope surface when a side strip is not touched')
def c5_01(T):
    r = T('C5-01').run('run'); c = [(e.k, r.val(e.k, 'x', at='u'), r.val(e.k, 'y', at='u'), e.f[2]) for e in r.ev('pre', 1)]
    out = [(k, x, y, v) for k, x, y, v in c if x < 285 and y - 15 > 121]
    return ('?' if not out else pick(any(v for *_, v in out), not any(v for *_, v in out))), f'{len(c)} calls of preSlopeCollision, {len(out)} with the centre before the wall and above it; answers there {[v for *_, v in out][:12]}'


@card('C5-02', "Height of a slope's wall strip")
def c5_02(T):
    c = [e.f for e in T('C5-02').run('start').ev('sol', 1) if 'r' in e.f]; box = c[0][c[0].index('r') + 1:] if c else None
    return ('?' if not box else pick(near(box[3], 28), near(box[3], 30))), f'strip: {nums(box) if box else None} (x, y, width, height)'


@card('C5-03', 'Which touched slope is kept')
def c5_03(T):
    got = []
    for tag in 'ab':
        t = T(f'C5-03-{tag}'); u = t.run('start').val(0, 'potSlope'); got.append(t.objs[u]['x'] if u in t.objs else None)
    return ('A' if got == [330, 300] else 'B' if got == [300, 330] else '?'), f'kept slope at x: two uphill ramps {num(got[0])}, two ceiling ramps {num(got[1])}'


@card('C5-04', 'Wave on a floor ramp')
def c5_04(T):
    r = T('C5-04').run('run')
    return pick(r.death is not None, r.death is None), f'death in step {r.death}'


@card('C5-05', 'Vertical speed along a slope')
def c5_05(T):
    r = T('C5-05').run('run'); k = r.first(lambda k: r.val(k, 'onSlope') == 1); v = r.val(k, 'slopeRatio') if k else None
    return pick(near(v, 5.193, 0.01), near(v, 0.193, 0.01)), f'on the ramp from step {k}, ratio {num(v)}'


@card('C5-06', 'Riding a ramp that sinks')
def c5_06(T):
    r = T('C5-06').run('run'); seat = {0: 0, 1: 0}
    for e in r.ev('slp', 1, 232, 262): seat[e.f[2]] += 1 if moves(e, 'y') else 0
    return pick(seat[0] > 3 and seat[0] >= seat[1], seat[0] <= 1), f'calls that move the player in steps 232 to 262: {seat[0]} normal, {seat[1]} forced; on the ramp until step {max((k for k in range(232, r.last + 1) if r.val(k, "onSlope")), default=None)}'


@card('C5-08', 'Fall coordinate in rotated gameplay')
def c5_08(T):
    r = T('C5-08').run('fall'); hit = near(r.val(360, 'x', at='c'), 330, 0.01)
    return pick(hit, not hit and r.death is not None), f'x and vy after step 360: {nums([r.val(360, "x", at="c"), r.val(360, "vy", at="c")])}; death in step {r.death}'


@card('C5-09', 'F block: push after the flip')
def c5_09(T):
    r = T('C5-09').run('jump'); h = next((e for e in r.ev('vy', 1, 280) if e.f[2] == 42), None); k = changed(r, 'upside', 280)
    v = after(h) if h else None
    return pick(near(v, 2.0, 1e-6), near(v, -2.0, 1e-6)), f'turned in step {k}, hard flip sets vy {num(v)}'


@card('C5-13', 'Ramp launch under a timewarp')
def c5_13(T):
    v = [next((e.f[1] for e in T(i).run('run').ev('bst', 1)), None) for i in ('C5-13', 'C5-13-1')]
    return pick(near(v[0], v[1], 0.01), v[0] is not None and v[1] is not None and near(v[0], v[1] / 2, 0.01)), f'launch {num(v[0])} at warp 0.5, {num(v[1])} without'


@card('U5-01', 'Solids scaled by a trigger')
def u5_01(T):
    out = []
    for tag in ('shrink', 'grow', 'shrink-356', 'grow-356', 'up', 'up-grow'):
        t = T(f'U5-01-{tag}'); r = t.run('ride'); u = t.uid(1)
        ks = [k for k in range(195, 440) if r.object(u, k, 'rh') != r.object(u, k - 1, 'rh')]
        dh = [r.object(u, k, 'rh') - r.object(u, k - 1, 'rh') for k in ks[:4]]
        out.append(f'{tag}: height changes in steps {ks[0] if ks else None} to {ks[-1] if ks else None} by {nums(dh)}; ground speed there {nums(r.series("gvNow", ks[0], ks[0] + 5)) if ks else ""}; vy {nums(r.series("vy", ks[0], ks[0] + 5)) if ks else ""}; y {nums(r.series("y", ks[0], ks[0] + 5)) if ks else ""}; G {sorted(set(r.series("G", ks[0], ks[-1]))) if ks else ""}; death {r.death}')
    r = T('U5-01-grow').run('ride'); moving = any(abs(v or 0) > 1e-6 for v in r.series('gvNow', 195, 440))
    return ('size change counts as motion' if moving else 'only the snap lifts'), '\n'.join(out)


@card('U5-04', 'Limit of the forced slope contact')
def u5_04(T):
    out = []
    for d in (0.5, 0.25, 0.1, 0.05, 0.01):
        t = T(f'U5-04-{d}'); r = t.run('run'); u = t.uid(291); f = [e for e in r.ev('slp', 1) if e.f[2]]
        ys = [r.object(u, k, 'y') for k in range(215, 300)]; sink = max((a - b for a, b in zip(ys, ys[1:]) if a is not None and b is not None), default=None)
        out.append(f'{d} s: sinks {num(sink)} per step, forced calls {len(f)} (steps {f[0].k if f else None} to {f[-1].k if f else None}), {sum(1 for e in f if moves(e, "y"))} of them move the player')
    return 'data', '\n'.join(out)


# ---------------------------------------------------------------------------------------------- orbs, dashes, teleports

@card('C3-01', 'Press window after an orb is left')
def c3_01(T):
    t = T('C3-01'); b = max((e.k for e in t.run('none').ev('tch', 1)), default=255)
    hit = sorted(int(r.name.split()[1]) for r in t.runs.values() if r.name.startswith('press') and any(near(after(e), 8.05, 0.01) for e in r.ev('vy', 1, int(r.name.split()[1]), int(r.name.split()[1]))))
    return (pick(hit[-1] == b + 2, hit[-1] == b + 1) if hit else '?'), f'last overlap in step {b}; orb jumps with presses in {hit[0] if hit else None} to {hit[-1] if hit else None}'


@card('U8-01', 'Two orbs in one step')
def u8_01(T):
    r = T('U8-01').run('two'); f = r.ev('flp', 1, 215, 215); rings = {e.f[1] for e in r.ev('ring', 1, 215, 215)}
    return ('holds' if len(f) == 2 else 'fails'), f'{len(f)} gravity flips and orbs {sorted(rings)} in step 215, upside-down after it: {r.val(215, "upside")}'


@card('U8-06', 'Jump at a teleport exit')
def u8_06(T):
    t = T('U8-06'); c = next((e.k for e in t.run('none').ev('tp', 1)), None)
    if c is None: return '?', 'no teleport'
    r = t.run(f'press {c + 1}'); v = r.val(c + 1, 'vy', at='u')
    return ('holds' if v > 5 else 'fails'), f'teleport in step {c}, press in {c + 1}: vy {num(v)}, y {num(r.val(c + 1, "y"))}; G after the teleport {t.run("none").val(c, "G")}'


@card('U6-01', 'Random teleport exits')
def u6_01(T):
    t = T('U6-01'); rows, fit, n = [], 0, 0
    for r in t.runs.values():
        c = next(iter(r.ev('tp', 1)), None); s = {e.f[0]: int(e.f[-1]) for e in r.ev('seeds')}
        if c is None or 'teleport' not in s: continue
        y = r.val(c.k, 'y', at='c'); x = (s['teleport'] * 214013 + 2531011) & 0xffffffffffffffff; q = ((x >> 16) & 32767) / 32767; i = int((0 if q == 1 else q) * 5)
        got = min(range(5), key=lambda j: abs(y - (290 + 100 * j))); n += 1; fit += got == i; rows.append((r.name, got, i, s['teleport']))
    seen = [(r.name, [int(e.f[-1]) for e in r.ev('seeds')]) for r in t.runs.values()]; jumps = 0
    for (_, a), (name, b) in zip(seen, seen[1:]): jumps += bool(a and b and a[-1] != b[0] and not name.startswith('seed'))     # does a reset change the state
    return ('formula holds' if n and fit == n else 'formula fails'), (f'{fit} of {n} exits as the generator says; the state changed between attempts {jumps} times of {len(seen) - 1}'
        '\nexits: ' + ' '.join(str(g) for _, g, _, _ in rows) + f'\nstate before the teleport, first three: {[s for *_, s in rows[:3]]}')


@card('U6-03', 'Spider search and switched-off blocks')
def u6_03(T):
    t = T('U6-03'); out, block = [], []
    for r in t.runs.values():
        k = int(r.name.split()[1].rstrip(',')); y = r.val(k + 2, 'y'); on = near(y, 256.5, 2); act = {o.get((k, 9)).get('act') for o in r.objects.values()}
        if k > 308 and on: block.append(r.name)
        out.append(f'{r.name}: lands at {num(y)}, blocks activated {sorted(v for v in act if v is not None)}')
    return ('disabled blocks found' if block else 'disabled blocks ignored'), '\n'.join(out)


@card('U6-04', 'Teleport and the cells of the same pass')
def u6_04(T):
    s = []
    for q in (0, 1):
        r = T(f'U6-04-{q}').run('run'); s.append((next((e.k for e in r.ev('tp', 1)), None), next((e.k for e in r.ev('flp', 1)), None)))
    ok = None not in s[0] + s[1]
    return ('holds' if ok and s[0][0] == s[0][1] and s[1][1] > s[1][0] else 'fails' if ok else '?'), f'teleport and flip: steps {s[0]} with one row of cells, {s[1]} with Dynamic Level Height'


@card('C6-01', 'Dash orbs mirrored by rotation')
def c6_01(T):
    v = []
    for tag in 'abc':
        r = T(f'C6-01-{tag}').run('hold'); k = r.first(lambda k: r.val(k, 'dash') == 1); v.append(r.val(k, 'dashY') if k else None)
    a, b, c = v
    return pick(a is not None and near(a, b, 0.01), a is not None and b is not None and near(a, -b, 0.01)), f'dash slope: x -30 and y 150: {num(a)}; plain -30: {num(b)}; -30 and flipped: {num(c)}'


@card('C6-02', 'Angle after Redirect Dash')
def c6_02(T):
    v = []
    for tid in ('C6-02', 'C6-02-neg', 'U8-08'):
        r = T(tid).run('hold'); k = next((e.k for e in r.ev('tp', 1)), None); v.append(r.val(k, 'dashAngle', at='c') if k else None)
    a = v[0]
    return pick(a is not None and near(a % 360, 30, 1), a in (0, -90)), f'dash angle behind exits of 30, -30 and 80 degrees: {nums(v)}'


@card('U8-08', 'Redirected dash steeper than 70 degrees')
def u8_08(T):
    r = T('U8-08').run('hold'); k = next((e.k for e in r.ev('tp', 1)), None); d = r.val(k + 3, 'y') - r.val(k + 2, 'y') if k else None
    return ('holds' if near(d, 7.363, 0.05) else 'limited' if near(d, 3.567, 0.05) else '?'), f'teleport in step {k}, {num(d)} up per step after it'


@card('U6-05', 'Redirect Force in sideways sections')
def u6_05(T):
    import math
    out, fit = [], {'cos': 0, 'sin': 0}
    for rot in (0, 45, 90, 135):
        r = T(f'U6-05-{rot}').run('run'); e = next(iter(r.ev('frc', 1)), None); m = next(iter(r.ev('frc>', 1)), None); a = math.radians(90 - rot)
        old = r.val(e.k, 'vy', at='u') if e else None; new = moves(m, 'v')[1] if m and moves(m, 'v') else old
        if e: fit['cos'] += near(abs(new), abs(old * math.cos(a)), 0.01); fit['sin'] += near(abs(new), abs(old * math.sin(a)), 0.01)
        out.append(f'exit {rot}: vy {num(old)} to {num(new)}' + (f', arguments {nums(e.f[1:])}' if e else ', no call'))
    return ('port rule' if fit['cos'] == 4 else 'parts not swapped' if fit['sin'] == 4 else '?'), '\n'.join(out)


@card('U6-02', 'Who reads the landing time')
def u6_02(T):
    lines = [n.split() for n in T('CONST').notes if n.startswith('m ')]; at = [l[1] for l in lines if l[-1] == '0a18']
    return ('data', f'{len(at)} places use +0xa18: ' + ', '.join('0x' + a for a in at[:40]))


# ---------------------------------------------------------------------------------------------- duals

@card('C7-01', 'Repel rule: which ball flips')
def c7_01(T):
    r = T('C7-01').run('run'); f = [(e.k, e.f[0]) for e in r.events if e.tag == 'flp' and e.k >= 200]; k = f[0][0] if f else None
    return (pick(f and f[0][1] == 2, not f)), f'gravity flips (step, player): {f[:4]}; vy of player 2 after it {num(r.val(k, "vy", 2)) if k else None}; both on the ground before it: {r.val((k or 205) - 1, "G2")} {r.val((k or 205) - 1, "G2", 2)}'


@card('C7-05', 'Gravity trigger in a dual')
def c7_05(T):
    g = {}
    for tag in ('touch', 'plain', 'p1', 'p2', 'both'):
        r = T(f'C7-05-{tag}').run('run'); g[tag] = (r.val(r.last, 'gravMod'), r.val(r.last, 'gravMod', 2))
    a = g['touch']
    return pick(a == (0.5, 1.0), a == (0.5, 0.5)), 'gravity factors of player 1 and 2: ' + ', '.join(f'{t} {v}' for t, v in g.items()) + ' (touch = 201, p1 = 138, p2 = 200)'


@card('U7-01', 'What player 2 keeps from an earlier dual')
def u7_01(T):
    t = T('U7-01'); r = t.run('run'); born = [e.k for e in r.ev('dual') if e.f[0]]; rst = [(e.k, e.f[0]) for e in r.ev('rst', a=0)]
    j = t.run('jumping')
    keep = {w: [j.val(k, w, 2) for k in (300, 436)] for w in ('flipT', 'charge', 'landT', 'Hb')}
    return ('starts fresh' if any(p == 2 for _, p in rst) else 'keeps the old values'), f'duals begin in steps {born}, resetObject calls (step, player) {rst}; player 2 in the first and second dual: ' + ', '.join(f'{w} {nums(v)}' for w, v in keep.items())


@card('U7-02', 'Mode portal in an unlinked dual')
def u7_02(T):
    v = {}
    for tid in ('U7-02', 'U7-02-linked'):
        r = T(tid).run('run'); v[tid] = [(k, r.val(k, 'upside'), r.val(k, 'upside', 2)) for k in (205, 215, 235, 260)]
    up = v['U7-02'][-1][1]
    return ('no flip (port)' if up == 1 else 'flips'), '; '.join(f'{t}: ' + ', '.join(f'step {k}: {a} {b}' for k, a, b in x) for t, x in v.items()) + ' (upside-down: player 1, player 2)'


@card('U7-03', 'Two-player levels')
def u7_03(T):
    out = [f'{tid}: ' + (', '.join(f'player {e.f[0]} dies in step {e.k}' for e in T(tid).run('run').ev('die')) or 'no death') + f', last step {T(tid).run("run").last}, {T(tid).run("run").end}' for tid in ('U7-03-death1', 'U7-03-death2')]
    h = T('U7-03-hold').run('holds')
    for p in (1, 2): out.append(f'held jumps of player {p}: ' + ', '.join(str(k) for k in range(1, h.last + 1) if h.val(k - 1, 'G', p) and abs(h.val(k, 'vy', p) or 0) > 5 and near(h.val(k - 1, 'vy', p), 0, 0.01)))
    o = T('U7-03-orb').run('presses'); out.append('orbs fired (step, player): ' + str([(e.k, e.f[0]) for e in o.events if e.tag == 'ring' and e.f[1]][:12]))
    return 'data', '\n'.join(out)


@card('U8-05', 'Survivor of a solo portal')
def u8_05(T):
    r = T('U8-05').run('run'); k = next((e.k for e in r.ev('dual') if not e.f[0]), None)
    if k is None: return '?', 'no solo portal'
    y = [r.val(k - 1, 'y', 2), r.val(k, 'y'), r.val(k + 1, 'y'), r.val(k + 2, 'y')]
    return ('holds' if 0.01 < abs(y[1] - 300) < 0.1 and near(y[2], 300, 0.001) else 'solids applied' if y[1] == 300 else '?'), f'solo portal in step {k}: y of player 2 before it {num(y[0])}, survivor {", ".join(f"{v:.4f}" for v in y[1:])} (the face is at 300)'


# ---------------------------------------------------------------------------------------------- triggers, moving groups

@card('C1-04', 'The y limit of player-locked Move triggers')
def c1_04(T):
    t = T('C1-04'); r = t.run('jump'); u = t.uid(1); dy = lambda f, k: f(k) - f(k - 1)
    py, by = (lambda k: r.val(k, 'y')), (lambda k: r.object(u, k, 'y')); n = 0; ok = 0
    for k in range(102, 160):
        if by(k) is None or by(k - 1) is None: continue
        n += 1; ok += near(dy(by, k), dy(py, k - 1), 0.001) or near(dy(by, k), dy(py, k), 0.001)
    fast = {}
    for q in T('C1-04-fast').runs.values(): fast[q.name] = (num(max(q.val(k, 'y') - q.val(k - 1, 'y') for k in range(100, 106))), num(max((q.object(u, k, 'y') or 0) - (q.object(u, k - 1, 'y') or 0) for k in range(100, 108))))
    still = all(near(by(k), by(k - 1), 1e-6) for k in range(102, 110) if by(k) is not None)
    return pick(n and ok >= n - 2, still), f'the block copies {ok} of {n} steps of the jump; fast starts (player per step, block per step): {fast}'


def compare_groups(T, tid, a, b):
    t = T(tid); ra, rb = t.run(a), t.run(b); out = {}
    for u in ra.objects:
        diff = [k for k in range(min(ra.last, rb.last)) if any(ra.object(u, k, w) != rb.object(u, k, w) for w in ('x', 'y', 'rot', 'sx', 'sy'))]
        out[t.objs[u]['x'], t.objs[u]['y'] - 90] = diff
    return out


@card('U1-05', 'The last-step flag and moving objects')
def u1_05(T):
    d = compare_groups(T, 'U1-05', '60 fps', '240 fps')
    names = {900: 'Move', 960: 'Rotate', 1020: 'Transform', 1080: 'Area Move'}
    return ('visual only' if not any(d.values()) else 'depends on the frame'), ', '.join(f'{names.get(x, x)}: {"same" if not v else f"{len(v)} steps differ, first {v[0]}"}' for (x, _), v in d.items())


@card('C7-03', 'Order of rotation and scale')
def c7_03(T):
    r = T('C7-03').run('run'); o = [e.f[0] for e in r.ev('ph', a=60, b=60) if e.f[0] in ('rotate', 'scale', 'move')]
    return (pick('rotate' in o and 'scale' in o and o.index('rotate') < o.index('scale'), 'rotate' in o and 'scale' in o and o.index('rotate') > o.index('scale'))), f'calls in step 60: {o}'


@card('U7-06', 'Advanced Follow')
def u7_06(T):
    out = []
    for tag in ('mode0', 'mode1', 'mode2', 'mode0-speed', 'mode1-limits', 'mode2-steer', 'mode0-xonly', 'mode0-yonly'):
        t = T(f'U7-06-{tag}'); r = t.run('no jump'); u = t.uid(1)
        out.append(f'{tag}: ' + ', '.join(f'step {k} ({num(r.object(u, k, "x"))}, {num((r.object(u, k, "y") or 0) - 90)})' for k in (114, 116, 118, 120, 140, 200, 300, 600)))
    return 'data', '\n'.join(out)


@card('U7-07', 'Direction Moves, dynamic Moves, Area Rotate')
def u7_07(T):
    out = []
    for tag in ('a', 'b', 'b2'):
        t = T(f'U7-07-{tag}'); r = t.run('run'); u = next(v for v, o in t.objs.items() if o['x'] == 450)
        out.append(f'{tag}: moved by ({num(r.object(u, 500, "x") - 450)}, {num(r.object(u, 500, "y") - 195)}), after a quarter ({num(r.object(u, 176, "x") - 450)}, {num(r.object(u, 176, "y") - 195)})')
    t = T('U7-07-c'); r = t.run('run')
    for u in r.objects: out.append(f"c: object {t.objs[u]['id']} turned by {nums([r.object(u, k, 'rot') for k in (120, 200, 250, 300, 350)])} in steps 120 to 350")
    r = T('U7-07-a').run('run'); u = next(v for v, o in T('U7-07-a').objs.items() if o['x'] == 450)
    return ('direction as the lead says' if near(r.object(u, 500, 'x') - 450, 77.17, 0.05) else 'data'), '\n'.join(out)


@card('U7-11', 'Move to a group without a parent')
def u7_11(T):
    out = {}
    for q in (0, 1):
        t = T(f'U7-11-{q}'); u = next(v for v, o in t.objs.items() if o['x'] == 450)
        out[q] = [(num(r.object(u, 130, 'x')), num(r.object(u, 130, 'y') - 90)) for r in t.runs.values()]
    stay = all(p == ('450', '300') for p in out[0])
    return ('without 2.2 Changes it stays' if stay else 'moves without 2.2 Changes too'), f'block ends at (six attempts): off {out[0]}, on {out[1]}'


@card('U7-08', 'Gravity trigger with 0 or a negative value')
def u7_08(T):
    out = []
    for v in ('0', '-1', '0.5', '2'):
        r = T(f'U7-08-{v}').run('jump'); out.append(f'value {v}: vy {nums(r.series("vy", 200, 203))}, later {nums([r.val(k, "vy") for k in (250, 300, 400, 600)])}, rising {nums([r.val(k, "rising") for k in (250, 400, 600)])}, y {nums([r.val(k, "y") for k in (250, 400, 600)])}, death {r.death}')
    r = T('U7-08-0').run('jump')
    return ('no limit' if near(r.val(300, 'vy'), r.val(210, 'vy'), 0.01) and (r.val(300, 'vy') or 0) > 5 else 'other'), '\n'.join(out)


@card('U7-10', 'Toggles inside one collision pass')
def u7_10(T):
    d = {tag: T(f'U7-10-{tag}').run('run').death for tag in 'ab'}
    return ('holds' if d['a'] is None and d['b'] is None else 'byte read when queued' if d['a'] is not None and d['b'] is None else 'fails'), f'death: spike placed first {d["a"]}, toggle placed first {d["b"]}'


@card('C7-04', 'Rotate Gameplay with Edit Velocity')
def c7_04(T):
    out, v = [], None
    for tid in ('C7-04', 'C7-04-plain'):
        r = T(tid).run('run'); e = next(iter(r.ev('rg', 1)), None)
        if not e: out.append(f'{tid}: no rotation'); continue
        n = r.val(e.k, 'vy'); v = n if v is None else v; out.append(f'{tid}: rotated in step {e.k}, vy {num(r.val(e.k, "vy", at="c"))} to {num(n)}')
    return pick(near(v, 10.386, 0.01), v == 0), '; '.join(out)


@card('U7-04', 'New start keys kA49, kA51, kA52, kA54')
def u7_04(T):
    out = []
    for k in ('51', '52', '49', '54', '36', 'sp51', 'sp52', 'sp49', 'sp54'):
        r = T(f'U7-04-{k}').run('start')
        out.append(f'{k}: player 1 at ({num(r.val(-1, "x"))}, {num(r.val(-1, "y"))}) vy {num(r.val(-1, "vy"))}, first steps {nums(r.series("vy", 0, 2))}' + (f'; player 2 at ({num(r.val(-1, "x", 2))}, {num(r.val(-1, "y", 2))})' if r.layer(-1, 'dual') else '') + f'; free mode {r.layer(-1, "freeMode")}, band {band(r, 1)}')
    return 'data', '\n'.join(out)


@card('U7-09', 'Defaults of a new level')
def u7_09(T):
    line = next((n for n in T('U7-09').notes if n.startswith('editor ')), '')[7:].split(';')[0].split(',')
    keys = dict(zip(line[::2], line[1::2])); on = [k for k, v in keys.items() if k.startswith('kA') and v == '1']
    return ('data' if keys else '?'), f'on in a new level: {", ".join(on)}\nall: ' + ','.join(f'{k}={v}' for k, v in keys.items() if k != 'kS38')


VECTORS = {
    ('U2-01-cube-0.7', 1): ('bfcb22d0e5604189', '4395f9e5'),
    ('U2-01-cube-0.9', 2): ('bfcba5e353f7ced9', '4395f9c7'),
    ('U2-01-cube-0.9', 6): ('c02e000000000000', '43945000'),
    ('U2-01-cube-0.9', 7): ('401322d0e5604189', '439689c7'),
    ('U2-01-cube-0.9', 8): ('4025ed916872b021', '42d6ef0e'),
    ('U2-01-cube-0.9', 9): ('40265c28f5c28f5c', '42d707f0'),
    ('U2-01-cube-0.9', 12): ('bfbba5e353f7ced9', '4395fce4'),
    ('U2-01-cube-1.1', 3): ('bfcb851eb851eb85', '4395f9cf'),
    ('U2-01-cube-1.3', 4): ('bfcba5e353f7ced9', '4395f9c7'),
    ('U2-01-cube-1.6', 5): ('bfcba5e353f7ced9', '4395f9c7'),
    ('U2-01-cube-mini-1.1', 10): ('4021d78d4fdf3b64', '42ca03b3'),
    ('U2-01-cube-0.9-up', 11): ('4009ba5e353f7cee', '43965c9f'),
    ('U2-01-ship-0.9', 13): ('3fbba5e353f7ced9', '4396031c'),
    ('U2-01-ship-0.9', 14): ('40000624dd2f1aa0', '439639b0'),
    ('U2-01-ship-0.9', 15): ('3ffd8d4fdf3b645a', '43963532'),
    ('U2-01-ship-0.9', 16): ('3ffd0624dd2f1aa0', '4396343e'),
    ('U2-01-ship-0.9', 17): ('4020000000000000', '4396e666'),
    ('U2-01-ship-0.9', 18): ('c01999999999999a', '439547ae'),
    ('U2-01-ship-0.9', 19): ('c027d3f7ced91687', '4394a8e0'),
    ('U2-01-ship-mini-0.9', 20): ('c01e1db22d0e5604', '4395272a'),
    ('U2-01-ship-mini-0.9', 21): ('4022d2f1a9fbe76d', '43970f11'),
    ('U2-01-ship-0.7-up', 22): ('bfff89374bc6a7f0', '4395c73c'),
    ('U2-01-ufo-0.9', 23): ('401b7be76c8b4396', '4396c5e3'),
    ('U2-01-ufo-0.9', 25): ('401c48b439581062', '4396cba5'),
    ('U2-01-ufo-mini-0.9', 24): ('3ffd916872b020c4', '43963539'),
    ('U2-01-swing-0.9', 26): ('400604189374bc6a', '43964f42'),
    ('U2-01-swing-mini-0.9-up', 27): ('3fc083126e978d50', '439603b7'),
    ('U2-01-wave-0.7', 28): ('4010be76c8b43958', '439685f4'),
    ('U2-01-wave-0.9', 29): ('4014c5a1cac08312', '4396a62d'),
    ('U2-01-wave-1.1', 30): ('4019d3f7ced91687', '4396cea0'),
    ('U2-01-wave-1.3', 31): ('401f333333333333', '4396f99a'),
    ('U2-01-wave-1.6', 32): ('4023333333333333', '43973333'),
    ('U2-01-wave-mini-0.9', 33): ('c014c5a1cac08312', '4394b3a6'),
    ('U2-01-ball-0.9', 34): ('400bdd2f1a9fbe77', '42d3913e'),
    ('U2-01-ball-mini-0.9', 35): ('4006810624dd2f1a', '42c7440f'),
    ('U2-01-robot-0.9', 36): ('40165c28f5c28f5c', '42d483f8'),
    ('U2-01-robot-1.3', 37): ('401675c28f5c28f6', '4396a1b6'),
    ('U2-01-spider-0.9', 38): ('c02e000000000000', '43945000'),
}
