"""gp.py: gameplay parity harness (11-25). Same input script on live DOS and on the port, state compared per segment.
  gp.py rec <name> CITY x y head <seg> [<seg> ..] [--stop]   DOS: teleport, play the segments, save port/tests/gp/<name>.json (the reference trace)
  gp.py cmp <name>                                            port: same pose + segments through bridge.py, one line per segment: same / the delta
  gp.py list
  seg = keys:seconds, keys joined by + (tools/dbox.py key names) or `none`:  up:1.0  up+left:0.5  none:0.5
State per sample: [ms, x, y, head, dmg, odo]. LIMIT: DOS is sampled on wall-clock time (about 30 Hz), not on a game tick (no tick counter address
known yet), so cmp judges the END of each segment inside a tolerance (TOL). The port has no drive model yet: its bridge answers "unknown op" for
{"op":"key"} and cmp says so (PORT SIDE MISSING) instead of a verdict."""
import sys, os, json, time, struct
T = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(T); GP = os.path.join(ROOT, 'port', 'tests', 'gp'); sys.path.insert(0, T)
TOL = {'x': 24, 'y': 24, 'head': 48}  # world units / heading units (5760 = 360 deg): about 1 frame of drift at 30 Hz sampling
def segs(a):
    out = []
    for s in a:
        k, sec = s.split(':'); out.append({'keys': [] if k == 'none' else k.split('+'), 'sec': float(sec)})
    return out
R = None
def sample(t0):
    """One state row straight from game memory (tools/dostp.py addresses: car x*8 0x830a4, y*8 0x830a0, heading 0x7eae0; dmg 0x836d0, odo 0x81394)."""
    global R
    if R is None: from dosrd import Reader; R = Reader()  # one process handle + base scan (dosmem.cam() per sample took 12 s)
    y8, x8 = struct.unpack('<ii', R.rd(0x830a0, 8))
    return [int((time.time() - t0) * 1000), x8 >> 3, y8 >> 3, R.s16(0x7eae0) % 5760, R.s16(0x836d0), R.s16(0x81394)]
def play(h, seg, t0, tr):
    """Hold the segment's keys, sample until its time is up -> index of the segment's last sample."""
    import dbox
    for k in seg['keys']: dbox.post(h, k, True)
    end = time.time() + seg['sec']
    while time.time() < end: tr.append(sample(t0)); time.sleep(1 / 30)
    for k in seg['keys']: dbox.post(h, k, False)
    tr.append(sample(t0)); return len(tr) - 1
def rec(name, city, pose, sg, stop):
    import pp, dbox, subprocess
    pp.dos_up(city); subprocess.run([sys.executable, '-I', os.path.join(T, 'dostp.py'), *map(str, pose)], capture_output=True); time.sleep(0.5)
    h = dbox.hwnd(); t0 = time.time(); tr = [sample(t0)]; ends = [play(h, s, t0, tr) for s in sg]
    if stop: pp.run([os.path.join(T, 'parity.py'), 'stop'])
    os.makedirs(GP, exist_ok=True); json.dump({'city': city, 'pose': pose, 'segs': sg, 'ends': ends, 'trace': tr}, open(os.path.join(GP, name + '.json'), 'w'))
    print('rec', name, 'samples', len(tr)); print('start', tr[0][1:4])
    for s, e in zip(sg, ends): print('+'.join(s['keys']) or 'none', s['sec'], 's ->', tr[e][1:4], 'dmg', tr[e][4], 'odo', tr[e][5], 'at ms', tr[e][0])
def seg_diff(g, s, e, p):
    """One segment: port end state against the DOS end sample -> 1 when outside TOL (prints the line)."""
    d = dict(zip(('x', 'y', 'head'), g['trace'][e][1:4])); dl = {k: p['cam'][k] - d[k] for k in TOL}; dl['head'] = (dl['head'] + 2880) % 5760 - 2880
    off = {k: v for k, v in dl.items() if abs(v) > TOL[k]}; print('+'.join(s['keys']) or 'none', s['sec'], 'same' if not off else 'DIFF port-dos %s' % off); return int(bool(off))
def cmp(name):
    import bridge
    g = json.load(open(os.path.join(GP, name + '.json'))); x, y, hd = g['pose']; steps = [{'op': 'pose', 'x': x, 'y': y, 'head': hd}]
    for s in g['segs']: steps += [{'op': 'key', 'keys': s['keys'], 'frames': round(s['sec'] * 60)}, {'op': 'snapshot'}]
    r = bridge.port(g['city'], steps).get('results', [])
    if any(isinstance(o, dict) and o.get('error') == 'unknown op' for o in r): print('PORT SIDE MISSING: main.gd br_tick has no op "key" (no drive model). DOS reference:', [g['trace'][e][1:4] for e in g['ends']]); return 2
    snaps = [o for o in r if isinstance(o, dict) and 'cam' in o]; bad = sum(seg_diff(g, s, e, p) for s, e, p in zip(g['segs'], g['ends'], snaps))
    print('gp', name, 'segments', len(snaps), 'diff', bad); return 1 if bad else 0
if __name__ == '__main__':
    a = [x for x in sys.argv[1:] if x != '--stop']; c = a[0] if a else ''
    if c == 'rec': rec(a[1], a[2], [int(v) for v in a[3:6]], segs(a[6:]), '--stop' in sys.argv)
    elif c == 'cmp': sys.exit(cmp(a[1]))
    elif c == 'list': print(' '.join(sorted(f[:-5] for f in os.listdir(GP))) if os.path.isdir(GP) else 'none')
    else: print(__doc__)
