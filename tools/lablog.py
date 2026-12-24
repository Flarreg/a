"""Reads Physics Lab logs: the results zip (or its unpacked folder) and recordings.

    lab = Results('physics-lab-results.zip')
    run = lab.test('C4-08-ship').run('press at 208')
    run.val(208, 'vy')              player 1's vy at the end of step 208
    run.val(208, 'vy', at='u')      after PlayerObject::update; b = after the buttons, q / p = before / after postCollision,
                                    c = after checkCollisions, e = end of the step
    run.val(208, 'vy', who=2)       player 2
    run.layer(208, 'minY')          the layer;   run.object(uid, 208, 'y')   a watched object
    run.ev('flp')                   every call of that kind: [Event(k, half, f)], f = decoded fields
The line formats are described in src/game/Lab.hpp and src/game/Hooks.cpp.
"""
import bisect, json, os, re, struct, zipfile
from collections import namedtuple

Event = namedtuple('Event', 'k half tag f')
RANK = {'b': 0, 'u': 1, 'q': 2, 'p': 3, 'c': 4, 'rep': 5, 'e': 6}
SAMPLE = re.compile(r'(b|u|q|p|c|rep|e)([12])$')

f32 = lambda h: struct.unpack('>f', bytes.fromhex(h))[0]
f64 = lambda h: struct.unpack('>d', bytes.fromhex(h))[0]
bits32 = lambda v: '%08x' % struct.unpack('<I', struct.pack('<f', v))[0]
bits64 = lambda v: '%016x' % struct.unpack('<Q', struct.pack('<d', v))[0]


def decode(t):
    """A field of a log line: 8 hex digits = float, 16 = double, else a whole number or a word."""
    if len(t) in (8, 16) and re.fullmatch('[0-9a-f]+', t): return f32(t) if len(t) == 8 else f64(t)
    try: return int(t)
    except ValueError: return t


class Track:
    """Values of one thing over time, rebuilt from 'only what changed' lines."""
    def __init__(self): self.keys, self.vals = [], []

    def add(self, key, changes):
        self.vals.append({**self.vals[-1], **changes} if self.vals else changes)
        self.keys.append(key)

    def get(self, key):
        i = bisect.bisect_right(self.keys, key)
        return self.vals[i - 1] if i else {}


class Run:
    def __init__(self, name):
        self.name, self.events, self.end, self.last = name, [], None, -1
        self.players, self.lay, self.objects = {1: Track(), 2: Track()}, Track(), {}

    def ev(self, tag, p=None, a=-2, b=1 << 30):
        return [e for e in self.events if e.tag == tag and a <= e.k <= b and (p is None or e.f and e.f[0] == p)]

    def val(self, k, word, who=1, at='e'): return self.players[who].get((k, RANK[at])).get(word)
    def series(self, word, a, b, who=1, at='e'): return [self.val(k, word, who, at) for k in range(a, b + 1)]
    def layer(self, k, word, at='e'): return self.lay.get((k, RANK[at])).get(word)
    def object(self, uid, k, word, at='e'): return self.objects[uid].get((k, RANK[at])).get(word) if uid in self.objects else None

    def first(self, test, a=0, b=None):
        """First step from a to b for which test(k) is true."""
        return next((k for k in range(a, (self.last if b is None else b) + 1) if test(k)), None)

    @property
    def death(self): return next((e.k for e in self.events if e.tag == 'die'), None)


def describe_object(f):
    """An obj or hitbox line as a dict."""
    o = {'uid': f[0], 'id': f[1], 'type': f[2], 'x': f[3], 'y': f[4]}
    names = {'at': 'nx ny rx ry sx sy flipx flipy', 'size': 'w h radius', 'outer': 'outer', 'flags': 'passable notouch off deco deco2 activated',
             'cell': 'cx cy ci', 'rect': 'rx0 ry0 rw rh stale', 'offset': 'ox oy', 'radius': 'r', 'box': 'x0 y0 x1 y1 x2 y2 x3 y3'}
    i, part = 5, None
    while i < len(f):
        if isinstance(f[i], str) and f[i] in names: part = names[f[i]].split(); i += 1; continue
        if part: o[part.pop(0)] = f[i]
        i += 1
    return o


class Test:
    def __init__(self, id, text, kinds):
        self.id, self.runs, self.objs, self.hit, self.notes = id, {}, {}, {}, []
        run, k, half, kind = None, -1, 0, kinds
        for line in text.split('\n'):
            t = line.split(' ')
            tag = t[0]
            if not tag: continue
            if tag == 'run': run = self.runs[line[4:]] = Run(line[4:]); k, half = -1, 0; continue
            if tag in ('obj', 'hitbox'): o = describe_object([decode(v) for v in t[1:]]); (self.objs if tag == 'obj' else self.hit)[o['uid']] = o; continue
            if tag == 'test': run = None; continue
            if run is None: self.notes.append(line); continue
            if tag == 's':
                k, half = int(t[1]), int(t[2]) & 1
                run.last = max(run.last, k)
                run.events.append(Event(k, half, 's', [decode(v) for v in t[1:]])); continue
            if tag == 'end': run.end = line[4:]; continue
            m = SAMPLE.fullmatch(tag)
            if m and len(t) > 1 and '=' in t[1]:
                run.players[int(m[2])].add((k, RANK[m[1]]), self.words(t[1:], kind['player'])); continue
            if tag in ('lb', 'le'): run.lay.add((k, RANK[tag[1]]), self.words(t[1:], kind['layer'])); continue
            if tag in ('ob', 'oe'):
                run.objects.setdefault(int(t[1]), Track()).add((k, RANK[tag[1]]), self.words(t[2:], kind['object'])); continue
            run.events.append(Event(k, half, tag, t[1:] if tag in ('seeds', 'M1', 'M2', 'm1', 'm2') else [decode(v) for v in t[1:]]))

    @staticmethod
    def words(items, kinds):
        out = {}
        for item in items:
            name, v = item.split('=')
            kind = kinds.get(name)
            out[name] = f32(v) if kind == 'f32' else f64(v) if kind == 'f64' else int(v)
        return out

    def run(self, name):
        if name not in self.runs: raise Missing(f'{self.id}: no attempt "{name}"')
        return self.runs[name]

    def uid(self, id, n=0):
        """Unique id of the n-th object with this object id."""
        found = [u for u, o in self.objs.items() if o['id'] == id]
        if n >= len(found): raise Missing(f'{self.id}: object {id} is not in the level')
        return found[n]


class Missing(Exception): pass


class Results:
    def __init__(self, path):
        if os.path.isdir(path):
            def read(n):
                with open(os.path.join(path, n), encoding='utf-8', errors='replace') as f: return f.read()
            names = os.listdir(path)
        else:
            z = zipfile.ZipFile(path); names = z.namelist()
            read = lambda n: z.read(n).decode('utf-8', 'replace')
        self.files = {n: (lambda n=n: read(n)) for n in names}
        self.cache = {}
        self.suite = {t['id']: t for t in json.loads(self.files['tests.json']())['tests']} if 'tests.json' in self.files else {}
        self.progress = json.loads(self.files['progress.json']()).get('done', {}) if 'progress.json' in self.files else {}
        self.kinds = {'player': {}, 'layer': {}, 'object': {}}
        for line in self.text('ENV').split('\n'):
            t = line.split(' ')
            if t[0] == 'words': self.kinds[t[1]] = dict(w.split(':') for w in t[2:])

    def text(self, id):
        name = re.sub(r'[^A-Za-z0-9.-]', '_', id) + '.txt'
        if name not in self.files: raise Missing(f'{id}: not in the results' + (f' ({self.progress[id]})' if id in self.progress else ''))
        return self.files[name]()

    def test(self, id):
        if id not in self.cache:
            self.cache[id] = Test(id, self.text(id), self.kinds)
            self.cache[id].suite = self.suite.get(id)
        return self.cache[id]
