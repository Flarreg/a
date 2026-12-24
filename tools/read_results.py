#!/usr/bin/env python3
"""Turns the results of a Physics Lab run into answers.

    python3 tools/read_results.py physics-lab-results.zip                     every open item with its answer
    python3 tools/read_results.py physics-lab-results.zip C4-08 C4-01         these items with their numbers
    python3 tools/read_results.py physics-lab-results.zip --all               all items with their numbers
    python3 tools/read_results.py physics-lab-results.zip --table C4-08-ship "press at 208" 204 212 x y vy G
                                                                              values step by step, as CSV
    python3 tools/read_results.py physics-lab-results.zip --hitboxes          every object id with its hitbox, as CSV
    python3 tools/read_results.py physics-lab-results.zip --math              where this machine's sin, cos, atan2, pow ... give
                                                                              other bits than the ones the game uses
"""
import csv, ctypes, os, sys, traceback
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from lablog import Missing, Results
from verdicts import CARDS


def answer(lab, id):
    title, look = CARDS[id]
    try: verdict, why = look(lab.test)
    except Missing as e: verdict, why = 'missing', str(e)
    except Exception as e:       # a log that looks different than expected must not hide the other answers
        where = traceback.extract_tb(e.__traceback__)[-1]
        verdict, why = 'unread', f'{type(e).__name__}: {e} ({os.path.basename(where.filename)}:{where.lineno})'
    return title, verdict, why


def overview(lab):
    info = [l for l in lab.text('ENV').split('\n') if l.startswith(('info ', 'mod '))]
    for l in info:
        if l.startswith('info '): print(l[5:])
    print('mods on:', ', '.join(' '.join(l.split()[1:3]) for l in info if l.startswith('mod ') and l.endswith(' on')))
    bad = {k: v for k, v in lab.progress.items() if v != 'ok'}
    print(f'{len(lab.progress)} of {len(lab.suite)} tests done' + (f', not ok: {bad}' if bad else ''))
    print('self check:', lab.progress.get('SELF', 'not run'), '\n')


def table(lab, id, name, a, b, *words):
    run, out = lab.test(id).run(name), csv.writer(sys.stdout)
    words = words or ('x', 'y', 'vy', 'G', 'G2', 'H', 'mode', 'upside', 'size')
    out.writerow(['step', *words])
    for k in range(int(a), int(b) + 1): out.writerow([k, *(run.val(k, w) for w in words)])


def hitboxes(lab):
    out, seen = csv.writer(sys.stdout), {}
    for id in lab.suite:
        if not id.startswith('HITBOX'): continue
        try: found = lab.test(id).hit
        except Missing as e: print(e, file=sys.stderr); continue
        for o in found.values(): seen.setdefault(o['id'], o)
    keys = ('id', 'type', 'rw', 'rh', 'r', 'ox', 'oy', 'w', 'h', 'radius', 'passable', 'notouch', 'deco', 'deco2', 'outer')
    out.writerow(['id', 'type', 'width', 'height', 'radius', 'offset x', 'offset y', 'm_width', 'm_height', 'm_objectRadius', *keys[10:]])
    for i in sorted(seen): out.writerow([seen[i].get(k, '') for k in keys])


def math_bits(lab):
    """The same arguments as in src/core/MathBits.cpp, put into this machine's own library."""
    lib = ctypes.cdll.ucrtbase if os.name == 'nt' else ctypes.CDLL(None)
    F, D = ctypes.c_float, ctypes.c_double
    single = lambda v: ctypes.c_float(v).value                                   # rounds to float32
    rad, deg = (lambda k: single(k * single(0.01745329252))), (lambda k: k * 0.017453292519943295)
    grid = lambda k: ((k // 17 - 8) * 7.5, (k % 17 - 8) * 7.5)
    ARGS = {'sinf': (-360, lambda k: (rad(k),)), 'cosf': (-360, lambda k: (rad(k),)), 'tanf': (-89, lambda k: (rad(k),)), 'atanf': (-200, lambda k: (single(k * single(0.05)),)),
            'sin': (-360, lambda k: (deg(k),)), 'cos': (-360, lambda k: (deg(k),)), 'tan': (-89, lambda k: (deg(k),)), 'atan': (-200, lambda k: (k * 0.05,)),
            'atan2f': (0, grid), 'atan2': (0, grid), 'powf': (0, lambda k: (single((k % 21) * single(0.05)), 1 + (k // 21) * 0.25)), 'pow': (0, lambda k: ((k % 21) * 0.05, 1 + (k // 21) * 0.25)),
            'sqrtf': (0, lambda k: (single(k * single(1.7)),)), 'fmodf': (-50, lambda k: (single(k * single(33.3)), 360.0)), 'fmod': (-50, lambda k: (k * 33.3, 360.0))}
    for line in lab.text('ENV').split('\n'):
        if not line.startswith('math '): continue
        name, *values = line[5:].split(' ')
        first, args = ARGS[name]; kind = F if name.endswith('f') else D
        f = getattr(lib, name); f.restype = kind; f.argtypes = [kind] * len(args(first))
        size = 8 if kind is F else 16
        other = [k for k, v in enumerate(values, first) if bytes(kind(f(*args(k))))[::-1].hex() != v[:size]]
        print(f'{name:7} {len(values) - len(other)} of {len(values)} equal' + (f'; other bits at {args(other[0])}' + (f' and {len(other) - 1} more' if len(other) > 1 else '') if other else ''))


def main(args):
    if not args or args[0] in ('-h', '--help'): return print(__doc__)
    lab, args = Results(args[0]), args[1:]
    if args[:1] == ['--table']: return table(lab, *args[1:])
    if args[:1] == ['--hitboxes']: return hitboxes(lab)
    if args[:1] == ['--math']: return math_bits(lab)
    full = bool(args); ids = [a for a in args if a != '--all'] or list(CARDS)
    if ids == list(CARDS): overview(lab)
    for id in ids:
        title, verdict, why = answer(lab, id)
        print(f'{id}  {verdict:24} {title}')
        if full: print('    ' + why.replace('\n', '\n    '))


if __name__ == '__main__': main(sys.argv[1:])
