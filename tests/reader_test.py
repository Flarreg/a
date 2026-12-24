#!/usr/bin/env python3
"""Offline tests of the log reader: a hand-made results zip goes in, values and answers come out."""
import io, json, os, sys, tempfile, zipfile
sys.dont_write_bytecode = True
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'tools'))
import read_results
from lablog import Missing, Results, bits32, bits64

F, D = bits32, bits64
WORDS = 'words player x:f32 y:f32 vy:f64 mode:int G:int upside:int\nwords layer minY:f32 maxY:f32 zoom:f32\nwords object x:f64 y:f64 act:int\n'


def portal(vy):     # a mode portal in step 2, vy in the step after it
    return (f'test T\nobj 7 13 5 {D(300.0)} {D(135.0)} at {F(300)} {F(135)} {F(0)} {F(0)} {F(1)} {F(1)} 0 0 size {F(34)} {F(86)} {F(0)} outer 0 flags 0 0 0 0 0 0 cell 3 0 0 rect {F(283)} {F(92)} {F(34)} {F(86)} 0\n'
            f'run no press\nb1 x={F(0)} y={F(105)} vy={D(0.0)} mode=0 G=0 upside=0\nlb minY={F(90)} maxY={F(390)} zoom={F(1)}\nf {F(1 / 60)}\n'
            f's 0 0 {F(0.25)}\nu1 x={F(1.25)}\ns 1 0\nu1 x={F(2.5)}\nc1 G=1\ns 2 0\nu1 x={F(3.75)}\nc1 mode=1\ns 3 2\nvy 1 {D(vy)} 0\nu1 x={F(5)} vy={D(-0.069)}\nc1 vy={D(vy)}\nle zoom={F(0.5)}\nend ok\n')


files = {'ENV.txt': WORDS + 'info gd 2.2091\nmod a.b v1.0.0 on\nmod c.d v1.0.0 off\n', 'progress.json': json.dumps({'running': '', 'done': {'SELF': 'ok', 'C4-08-ship': 'ok', 'C5-04': 'crashed'}}),
         'tests.json': json.dumps({'format': 1, 'tests': [{'id': 'C4-08-ship', 'runs': []}]}), 'C4-08-zoom.txt': 'test Z\nrun rest\nend ok\n'}
for m, v in (('ship', 0.0), ('ufo', 0.0), ('ball', 0.0), ('swing', 0.0)): files[f'C4-08-{m}.txt'] = portal(v)

# The game's answers to frame times: one that rounds, with the rest carried on
files['U1-01.txt'] = ('test U1-01\nrun calls\n' + ''.join(f'delta {F(dt)} {D(n / 240)} {D(dt - n / 240)}\n' for dt, n in ((0.001, 0), (0.0021, 1), (0.0021, 0)))
                      + f'f {F(1 / 60)}\ndelta {F(1 / 60)} {D(4 / 240)} {D(0.0)}\ns 0 2 {F(0.25)}\nend ok\n')
# A step cut in two: its first half is announced with the flag 1
files['U1-03.txt'] = (f'test U1-03\nrun press at 1.75, release at 3.25\ns 0 0 {F(0.25)}\nph update 1 {F(0.25)} {D(0.0)}\ns 0 1 {F(0.125)}\nph queue {F(0.125)} 0 1 {D(0.0)}\nbtn 1 1 1\n'
                      f's 1 2\nph update 1 {F(0.125)} {D(0.0)}\ns 2 2 {F(0.25)}\nend ok\nrun release late in the step\ns 0 2 {F(0.25)}\nend ok\n')

with tempfile.TemporaryDirectory() as d:
    path = os.path.join(d, 'results.zip')
    with zipfile.ZipFile(path, 'w') as z:
        for n, t in files.items(): z.writestr(n, t)
    lab = Results(path)
    t = lab.test('C4-08-ship'); r = t.run('no press')
    assert r.last == 3 and r.end == 'ok' and r.death is None
    assert r.val(-1, 'y') == 105 and r.val(1, 'x') == 2.5 and r.val(1, 'G', at='u') == 0 and r.val(1, 'G', at='c') == 1 and r.val(2, 'G') == 1
    assert r.val(3, 'vy', at='u') == -0.069 and r.val(3, 'vy') == 0 and r.val(3, 'mode') == 1 and r.val(1, 'mode') == 0
    assert r.layer(2, 'zoom') == 1 and r.layer(3, 'zoom') == 0.5 and r.layer(3, 'minY') == 90
    assert [e.k for e in r.ev('vy', 1)] == [3] and r.ev('s')[0].f == [0, 0, 0.25]
    o = t.objs[7]; assert o['id'] == 13 and o['x'] == 300 and o['rw'] == 34 and o['cx'] == 3 and t.uid(13) == 7
    for wrong in (lambda: t.run('nope'), lambda: lab.test('U1-02'), lambda: t.uid(99)):
        try: wrong(); raise AssertionError('no error')
        except Missing: pass

    assert read_results.answer(lab, 'C4-08')[1] == 'A'
    _, kind, text = read_results.answer(lab, 'U1-01')
    assert kind == 'rounding' and '0.0021: returns 1, 0 steps, carry -0.496, 0.504\n' in text, (kind, text)
    _, kind, text = read_results.answer(lab, 'U1-03')
    assert kind == 'data' and 'step 0, half tick: s 1 0.125; ph queue 0.125 0 1 0; btn 1 1 1\n' in text and 'split steps: [0]; with a release in the second half: []' in text, (kind, text)
    assert read_results.answer(lab, 'C5-04')[1:] == ('missing', 'C5-04: not in the results (crashed)')
    out, sys.stdout = sys.stdout, io.StringIO()
    try: read_results.main([path]); read_results.main([path, '--table', 'C4-08-ship', 'no press', '2', '3', 'x', 'vy']); text = sys.stdout.getvalue()
    finally: sys.stdout = out
    assert 'mods on: a.b v1.0.0\n' in text and '3 of 1 tests done' in text and 'step,x,vy' in text and '3,5.0,0.0' in text, text
print('reader: all passed')
