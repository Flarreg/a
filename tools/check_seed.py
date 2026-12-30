#!/usr/bin/env python3
"""Did the forced shake seed do its work in the real game?   python3 tools/check_seed.py RESULTS_FOLDER   (the unpacked results, with tests.json)

K-*: the floor (getMinPortalY after every step) and every throw have to be the same in all attempts with one seed, and the throws those of ShakeSeed.hpp.
L-*: the floor has to differ between attempts, or the check says nothing. Whether the floor is the replica's is for strict to say.  Exit code 0: all right"""
import json, re, struct, sys
import os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from make_tests6 import floors

M = 0xffffffff
def mixed(v):
    v ^= v >> 16; v = v * 0x7feb352d & M; v ^= v >> 15; v = v * 0x846ca68b & M; return v ^ v >> 16
f32 = lambda v: struct.unpack('<f', struct.pack('<f', v))[0]
def way(seed, n, which):
    r = f32((mixed(mixed(seed + 0x9e3779b9 & M) + n * 2 + which & M) & 32767) / 32767); return f32(f32(r + r) - 1)
real = lambda s: struct.unpack('>f', bytes.fromhex(s))[0] if re.fullmatch('[0-9a-f]{8}', s) else float(s)


def throws(text):
    """attempt -> the places the picture was thrown to, one after the other"""
    found, now = {}, None
    for line in text.splitlines():
        if line.startswith('run '): now = found.setdefault(line[4:], [])
        elif now is not None and line.startswith('shk '):
            p = tuple(line.split()[1:3])
            if not now or now[-1] != p: now.append(p)
    return found


def main(folder):
    bad = []; same = free = 0; checked = 0
    for t in json.load(open(folder + '/tests.json'))['tests']:
        if t['id'][:2] not in ('K-', 'L-'): continue
        path = f"{folder}/{t['id']}.txt"
        if not os.path.exists(path): bad.append(t['id'] + ': no log'); continue
        text = open(path).read(); f, th = floors(text), throws(text)
        if t['id'][0] == 'L':
            if len({tuple(v) for v in f.values()}) > 1: free += 1
            continue
        by = {}
        for r in t['runs']: by.setdefault(r['shake'], []).append(r['n'])
        for seed, names in by.items():
            if any(not f.get(n) for n in names): bad.append(f"{t['id']} {seed}: an attempt is missing"); continue
            if any(f[n] != f[names[0]] for n in names): bad.append(f"{t['id']} {seed}: the floor differs between attempts")
            elif any(th.get(n) != th.get(names[0]) for n in names): bad.append(f"{t['id']} {seed}: the throws differ between attempts")
            else: same += 1
            if seed == 'off':
                if th.get(names[0]): bad.append(f"{t['id']}: thrown although shakes are off")
                continue
            strengths = [float(m) for m in re.findall(r'1,1520,[^;]*?,75,([\d.]+)', t['level'])]
            for n, (x, y) in enumerate(th.get(names[0], [])):
                checked += 1
                if not any(f32(s * way(seed, n, 0)) == real(x) and f32(s * way(seed, n, 1)) == real(y) for s in strengths): bad.append(f"{t['id']} {seed}: throw {n} is {real(x)}, {real(y)}"); break
    print(f'{same} seeds and levels with the same floor in every attempt; {checked} throws compared with the formula; {free} levels where the free floor differs')
    for b in bad: print('  ', b)
    if not free: print('   the free floor never differs: nothing is proven')
    if not checked: print('   no throws in the logs')
    return bool(bad) or not free or not checked


if __name__ == '__main__': sys.exit(main(sys.argv[1]))
