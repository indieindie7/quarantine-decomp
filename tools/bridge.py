"""bridge.py: agent bridge to the Godot port and to live DOS (NOTES "AGENT BRIDGE"). State as short JSON, not frames; frames stay the proof for looks.
  bridge.py port CITY <step> [<step> ...]   one hidden port run: every step in ONE call, prints the results of snapshot/query steps + the end snapshot
       short steps: snap | objs[:r[:spr]] | cells[:r] | walls[:cx:cy] | ents[:r] | pose:x:y:head[:z] | move:fwd[:right] | turn:head | wait:frames | shot:path
       or a JSON object (DOS units): {"op":"pose","x":,"y":,"z":-20,"head":} {"op":"move","fwd":,"right":} {"op":"turn","head":} {"op":"wait","frames":}
       {"op":"set","dmg":,"odo":,"g2":} {"op":"shot","path":} {"op":"snapshot"} {"op":"query","what":"objs|ents|cells|walls","r":3,"spr":,"max":40,"cx":,"cy":}
       --ents=<res path>  entity list for the run (default none)
  bridge.py dos CITY [steps] [--stop]       the same steps on live DOSBox (starts it / switches city): snap, cells, objs (live block table), pose, wait, shot,
                                            key:<k>[:k..] (tools/dbox.py key names); set / move / turn / walls / ents are port only. --stop = stop DOSBox after
  bridge.py diff CITY|<case> [steps] [--stop]  the steps on both sides, one line per result: same, or only the rows / keys that differ ([port, dos])
  bridge.py case <case> [steps]             port run posed at a stored parity case with its ents (default step: snap)
"""
import sys, os, json, subprocess, tempfile, struct
T = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, T)
def _q(k, n): return dict({'op': 'query', 'what': k}, **({'r': n[0]} if n else {}), **({'spr': n[1]} if k == 'objs' and len(n) > 1 else {}))
SHORT = {'snap': lambda n: {'op': 'snapshot'}, 'objs': lambda n: _q('objs', n), 'cells': lambda n: _q('cells', n), 'ents': lambda n: _q('ents', n),
         'walls': lambda n: dict({'op': 'query', 'what': 'walls'}, **({'cx': n[0], 'cy': n[1]} if len(n) > 1 else {})),
         'pose': lambda n: {'op': 'pose', 'x': n[0], 'y': n[1], 'head': n[2], 'z': n[3] if len(n) > 3 else -20},
         'move': lambda n: {'op': 'move', 'fwd': n[0], 'right': n[1] if len(n) > 1 else 0}, 'turn': lambda n: {'op': 'turn', 'head': n[0]}, 'wait': lambda n: {'op': 'wait', 'frames': n[0]}}
def _key(s): return {'op': 'key', 'keys': s.split(':')[1:]}
def step(s):
    if s.lstrip().startswith('{'): return json.loads(s)
    if s.startswith('shot:'): return {'op': 'shot', 'path': s[5:]}
    if s.startswith('key:'): return _key(s)
    a = s.split(':')
    if a[0] not in SHORT: raise SystemExit('unknown step ' + s)
    return SHORT[a[0]]([int(v) for v in a[1:]])
def port(city, steps, ents=None):
    import paritylib as L
    d = tempfile.mkdtemp(prefix='qbr'); fi = os.path.join(d, 'in.json'); fo = os.path.join(d, 'out.json'); json.dump(steps, open(fi, 'w'))
    args = ['--path', '.', '--', '--city=' + city, '--bg', '--res=640x400', '--fov=64', '--nofps', '--bridge=' + fi, '--bridgeout=' + fo] + (['--ents=' + ents] if ents else [])
    si = subprocess.STARTUPINFO(); si.dwFlags = 1; si.wShowWindow = 7
    r = subprocess.run([L.GODOT, *args], cwd=L.PORT, startupinfo=si, creationflags=0x08000000, capture_output=True, text=True, errors='replace', timeout=120)
    if not os.path.exists(fo): raise SystemExit('no bridge output\n' + '\n'.join((r.stdout + r.stderr).splitlines()[-8:]))
    return json.load(open(fo))
class Dos:
    """Live DOSBox behind the port's step set (same result shapes). Starts DOSBox / switches city through pp.dos_up."""
    def __init__(s, city):
        import pp; s.R, s.base, s.d = pp.dos_up(city); s.W, s.H = s.d['w'], s.d['h']; s.res = []
    def cam(s): import dosmem; return dosmem.cam()
    def word(s, x, y): return struct.unpack('<H', s.R.rd(s.base + (x + s.W * y) * 2, 2))[0] if 0 <= x < s.W and 0 <= y < s.H else -1
    def objs(s, cx0, cy0, r, spr=-1, mx=40):
        """Static objects from the live block table 0x97020 + blk * 40 (+0x14 nObj, +0x18 pObjs, 12-byte recs = 6 shorts x, y, z, flag, sprite, size)."""
        out = []
        for cy in range(cy0 - r, cy0 + r + 1):
            for cx in range(cx0 - r, cx0 + r + 1):
                c = s.word(cx, cy)
                if c < 0 or not c & 0x7f: continue
                n, po = struct.unpack('<II', s.R.rd(0x97020 + ((c & 0x7f) - 1) * 40 + 0x14, 8)); raw = s.R.p(po, n * 12) if 0 < n < 200 else b''
                out += [[cx, cy, *o] for o in struct.iter_unpack('<6h', raw) if spr < 0 or o[4] & 0xff == spr]
        return out[:mx]
    def snap(s):
        import parity
        c = s.cam(); st = parity.state(c); cx, cy = c['x'] >> 9, c['y'] >> 9; w = s.word(cx, cy); kinds = {}
        for o in s.objs(cx, cy, 3, -1, 9999): kinds[str(o[6] & 0xff)] = kinds.get(str(o[6] & 0xff), 0) + 1
        try: n = len(json.loads(subprocess.run([sys.executable, '-I', os.path.join(T, 'entdump.py')], capture_output=True, text=True).stdout or '[]'))
        except Exception: n = None
        return {'city': st['city'], 'map': [s.W, s.H], 'cam': {k: c[k] for k in ('x', 'y', 'z', 'head')}, 'cell': [cx, cy], 'word': '%04x' % (w & 0xffff), 'block': (w & 0x7f) - 1, 'texset': (w >> 8) & 3,
                'dmg': st['dmg'], 'odo': st['odo'], 'g2': st['g2'], 'ents': n, 'objs7x7': kinds}
    def query(s, q):
        c = s.cam(); cx, cy, r = q.get('cx', c['x'] >> 9), q.get('cy', c['y'] >> 9), q.get('r', 3)
        if q['what'] == 'objs': return s.objs(cx, cy, r, q.get('spr', -1), q.get('max', 40))
        if q['what'] == 'cells': return [' '.join('%04x' % s.word(x, y) if s.word(x, y) >= 0 else '----' for x in range(cx - r, cx + r + 1)) for y in range(cy - r, cy + r + 1)]
        return 'not on the DOS side: ' + q['what']
    def tool(s, name, *a): return subprocess.run([sys.executable, '-I', os.path.join(T, name), *map(str, a)], capture_output=True, text=True).stdout.strip()
    def shot(s, path):
        import shutil
        f = s.tool('dbox.py', 'shot').splitlines()[-1]; shutil.copy(f, path); return {'shot': path}
    def run(s, steps):
        import time
        act = {'pose': lambda t: (s.tool('dostp.py', t['x'], t['y'], t['head']), None)[1], 'wait': lambda t: time.sleep(t['frames'] / 60), 'key': lambda t: (s.tool('dbox.py', 'key', *t['keys']), None)[1],
               'shot': lambda t: s.shot(t['path']), 'set': lambda t: None, 'snapshot': lambda t: s.snap(), 'query': s.query}
        for t in steps:
            r = act[t['op']](t) if t['op'] in act else {'error': 'not on the DOS side', 'step': t}
            if r is not None: s.res.append(r)
        return {'results': s.res, 'end': s.snap()}
def stop_dos(): subprocess.run([sys.executable, '-I', os.path.join(T, 'parity.py'), 'stop'], capture_output=True)
def rows(a, b):
    """Rows only on one side (lists), or keys whose values differ (dicts)."""
    if isinstance(a, dict) and isinstance(b, dict): return {k: [a.get(k), b.get(k)] for k in sorted(set(a) | set(b)) if a.get(k) != b.get(k) and k != 'ents'}
    if isinstance(a, list) and isinstance(b, list):
        if a and isinstance(a[0], str): return [[y, x, pa, da] for y, (ra, rb) in enumerate(zip(a, b)) for x, (pa, da) in enumerate(zip(ra.split(), rb.split())) if pa != da]
        A, B = {json.dumps(v) for v in a}, {json.dumps(v) for v in b}; return {'port_only': [json.loads(v) for v in sorted(A - B)], 'dos_only': [json.loads(v) for v in sorted(B - A)]}
    return [] if a == b else [a, b]
def diff(city, steps, ents=None):
    """Same steps on the port and on live DOS; prints one line per result: 'same' or what differs ([port, dos])."""
    P = port(city, steps, ents); D = Dos(city).run(steps)
    for k, (a, b) in enumerate(zip(P['results'] + [P['end']], D['results'] + [D['end']])):
        if isinstance(a, dict) and 'shot' in a: continue
        r = rows(a, b); print('result', k, 'same' if not r or r == {'port_only': [], 'dos_only': []} else json.dumps(r, separators=(',', ':')))
CITIES = ('CITY', 'KCITY', 'PCITY', 'JCITY', 'WCITY', 'SCITY')
def case(n):
    """Stored parity case -> city, pose + state steps, ents path."""
    import paritylib as L
    c = json.load(open(os.path.join(L.CASES, n, 'case.json'))); m = c['cam']
    return c.get('city', 'KCITY'), [{'op': 'pose', 'x': m['x'], 'y': m['y'], 'z': m['z'], 'head': m['head']}, {'op': 'set', 'dmg': c['dmg'], 'odo': c['odo'], 'g2': c['g2']}], 'res://tests/cases/%s/ents.json' % n
def show(o):
    for r in o.get('results', []): print(json.dumps(r, separators=(',', ':')))
    if 'end' in o: print('end', json.dumps(o['end'], separators=(',', ':')))
if __name__ == '__main__':
    a = sys.argv[1:]
    if not a: print(__doc__); sys.exit(0)
    stop = '--stop' in a; a = [x for x in a if x != '--stop']
    ents = next((x[7:] for x in a if x.startswith('--ents=')), None); a = [x for x in a if not x.startswith('--ents=')]
    if a[0] == 'port': show(port(a[1], [step(s) for s in a[2:]] or [{'op': 'snapshot'}], ents))
    elif a[0] == 'dos': show(Dos(a[1]).run([step(x) for x in a[2:]]))
    elif a[0] == 'diff':
        c = case(a[1]) if a[1] not in CITIES else None
        diff(c[0] if c else a[1], (c[1] if c else []) + [step(x) for x in a[2:]], c[2] if c else ents)
    elif a[0] == 'case': c = case(a[1]); show(port(c[0], c[1] + [step(x) for x in a[2:]], c[2]))
    if stop: stop_dos()
