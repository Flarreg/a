"""Compares the member offsets in src/game/Words.cpp with the PlayerObject layout computed from the 2.2091 bindings.
usage: check_offsets.py layout.txt   (lines: 0xoffset <tab> type <tab> member)"""
import re, sys
lay = {}
for l in open(sys.argv[1], encoding='utf-8'):
    p = l.rstrip('\n').split('\t')
    if len(p) >= 3 and p[0].startswith('0x'): lay[p[2]] = int(p[0], 16)
src = open('src/game/Words.cpp', encoding='utf-8').read()
bad = n = 0
for name, member, off in re.findall(r'\bW\((\w+), (m_\w+), (0x[0-9a-f]+)\)', src):
    n += 1
    if lay.get(member) != int(off, 16): bad += 1; print(f'{name}: {member} is at {hex(lay[member]) if member in lay else "?"}, table says {off}')
print(f'{n} members checked, {bad} wrong')
sys.exit(bad != 0)
