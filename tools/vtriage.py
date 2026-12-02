"""One-command triage of a bad vsweep frame (12-01, from the long3 / long4 hunts: 6 hand runs -> 1 command).
  py -3.13 -I tools/vtriage.py <city> <frame> keys=<k> [out=<dir>] [skip=1]
Step 1 (2 runs in parallel, each replays the city to <frame>):
  run A: frame pair, VM memory dump, GPU order print, entity list.   run B: --idv2 owner view.
  report: bad px, GPU / DOS colour, owner class (wall oid + cell offset, or SPRITE/2D), DOS draw list rows with
  entity slots next to the GPU row order (same order = coverage bug, different = order bug).
Step 2 (skip=1): one run per view row that holds entities with those entities not drawn (VMG_ORDX);
  a bad px that goes away or changes names the row of its owner sprite.
SPRITE/2D px with entity order SAME and no skip run removing them = a 2D layer bug (splat, text): check key events just before the frame.
Traps: sw_<f>_dos.png is the VM game's own software page of that tick (main.gd vmi); the dump of frame N holds the camera of shown frame N + 1.
"""
import os, re, struct, subprocess, sys, tempfile
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
VPY = r'C:\Games\Tools\Hunyuan3D-2\venv\Scripts\python.exe'  # has PIL

def run(city, frame, keys, out, env):
    cmd = [sys.executable, '-I', os.path.join(ROOT, 'tools', 'vsweep.py'), '1', str(frame + 1), 'keys=' + keys, 'cities=' + city, 'out=' + out]
    return subprocess.Popen(cmd, cwd=ROOT, env=dict(os.environ, VMG_SWF=str(frame), **env), stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, creationflags=0x08000000)

PXCODE = r'''
import sys, json
from PIL import Image
def px(p):
    im = Image.open(p).convert("RGB"); s = im.size[0] // 320
    return [im.getpixel((x * s, y * s)) for y in range(200) for x in range(320)]
print(json.dumps([px(p) for p in sys.argv[1:]]))
'''
def pixels(paths):
    import json
    r = subprocess.run([VPY, '-I', '-c', PXCODE] + paths, capture_output=True, text=True)
    return json.loads(r.stdout) if r.returncode == 0 else None

def bad_px(d, frame):
    p = pixels([os.path.join(d, 'sw_%d.png' % frame), os.path.join(d, 'sw_%d_dos.png' % frame)])
    if not p: return None, []
    return p, [i for i in range(64000) if p[0][i] != p[1][i]]

def owner(rgb, real):  # idv2: value = round(srgb^-1 * 63); R - 8 = oid, G - 16 = cell dx, B - 16 = cell dy
    if tuple(rgb) == tuple(real): return 'SPRITE/2D'
    v = [round(((c / 255 + 0.055) / 1.055) ** 2.4 * 63) if c > 10 else round(c / 255 / 12.92 * 63) for c in rgb]
    return 'wall oid %d cell %+d,%+d' % (v[0] - 8, v[1] - 16, v[2] - 16)

def dos_rows(dump):
    m = open(dump, 'rb').read(); nc = struct.unpack_from('<H', m, 0x91418)[0]; e0 = 0; out = []
    for k in range(min(nc, 49)):
        e1 = struct.unpack_from('<h', m, 0x913ac + 2 * k)[0]; row = []
        for i in range(e0, max(e0, min(e1, 600))):
            p, t = struct.unpack_from('<II', m, 0x8e440 + 20 * i)
            row.append('E%d' % ((p - 0x7ef10) // 24) if t == 1 else '.')
        out.append(row); e0 = e1
    return out

def gpu_rows(log, frame):
    for l in open(log, errors='replace'):
        if l.startswith('ORD f%d ' % frame):
            rows = {}
            for r, s in re.findall(r' (\d+):(\d+)', l.split(']', 1)[1]): rows.setdefault(int(r), []).append(int(s))
            return list(rows.items())
    return []

def same_order(row, gs, nb):  # GPU entity slot = nb + index in the cell's slots sorted high to low (ent_cell is reverse slot order)
    desc = sorted((int(e[1:]) for e in row if e != '.'), reverse=True)
    if len(row) != len(gs): return False
    want = [nb + desc.index(int(e[1:])) if e != '.' else -1 for e in row]
    return want == [s if s >= nb else -1 for s in gs]

def order_report(dos, gpu):
    ent_rows = []
    for k, row in enumerate(dos[:len(gpu)]):
        ne = sum(1 for x in row if x != '.')
        if not ne: continue
        gr, gs = gpu[k]; nb = len(gs) - ne
        print('row %d (GPU row %d) DOS %s | ents %s' % (k, gr, ' '.join(row), 'ORDER SAME' if same_order(row, gs, nb) else 'ORDER DIFFERS gpu %s' % gs))
        ent_rows.append((gr, nb, len(gs) - 1))
    return ent_rows

def step1(city, frame, keys, out):
    a, b = os.path.join(out, 'a'), os.path.join(out, 'i'); md = os.path.join(out, 'md'); os.makedirs(md, exist_ok=True)
    ja = run(city, frame, keys, a, {'VMG_MEMDUMP': '%s:%d,%d' % (md.replace('\\', '/'), frame - 1, frame), 'VMG_ORD': str(frame), 'VMG_ENTS': os.path.join(out, 'splat.png')})
    jb = run(city, frame, keys, b, {'VSW_ARGS': '--idv2'}); ja.wait(); jb.wait()
    da = os.path.join(a, 'c' + city); p, bad = bad_px(da, frame)
    if p is None: print('no frame pair in', da); return []
    pi = pixels([os.path.join(b, 'c' + city, 'sw_%d.png' % frame)])
    print('f%d bad px %d' % (frame, len(bad)))
    for i in bad[:40]:
        print('  (%d,%d) gpu %02x%02x%02x dos %02x%02x%02x  %s' % ((i % 320, i // 320) + tuple(p[0][i]) + tuple(p[1][i]) + (owner(pi[0][i], p[0][i]) if pi else '?',)))
    dump = os.path.join(md, 'mem_%d.bin' % (frame - 1))
    if not os.path.exists(dump): print('no dump', dump); return []
    return order_report(dos_rows(dump), gpu_rows(os.path.join(da, 'run.log'), frame))

def step2(city, frame, keys, out, ent_rows, base):
    jobs = []
    for gr, lo, hi in ent_rows:
        d = os.path.join(out, 'x%d' % gr); jobs.append((gr, d, run(city, frame, keys, d, {'VMG_ORDX': '%d:%d:%d' % (gr, lo, hi)})))
        if len(jobs) % 4 == 0: [j.wait() for _, _, j in jobs]
    for gr, d, j in jobs:
        j.wait(); _, bad = bad_px(os.path.join(d, 'c' + city), frame)
        gone = sorted(set(base) - set(bad))
        print('skip ents of GPU row %d: bad %d, base px gone %s' % (gr, len(bad), [(i % 320, i // 320) for i in gone][:12]))

def main(argv):
    o = dict(a.split('=', 1) for a in argv[2:]); city, frame = argv[0], int(argv[1])
    out = o.get('out', os.path.join(tempfile.gettempdir(), 'vsi', 'tri_c%s_%d' % (city, frame)))
    ent_rows = step1(city, frame, o.get('keys', 'ctrl'), out)
    if o.get('skip') and ent_rows:
        _, base = bad_px(os.path.join(out, 'a', 'c' + city), frame)
        step2(city, frame, o.get('keys', 'ctrl'), out, ent_rows, base)
    print('files:', out)

if __name__ == '__main__':
    main(sys.argv[1:])
