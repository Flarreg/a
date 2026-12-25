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
