"""Check port/shopseq.gd (whole bay visit, per vsync) against a TAS dump folder: py -3.13 -I tools/shopseq_gd.py <dump dir> <first shop dump no> "<vsync:scanhex[:hold]>,..."
Runs the sequencer from a black screen with the player fields of the first shop dump, writes every vsync (768 pal + 64000 px), then finds for each dump the first vsync at or after
the previous match that equals it (0 bad px through the palette). Prints dump -> vsync (or best bad count)."""
import sys, os, subprocess, glob
T = os.path.dirname(os.path.abspath(__file__)); Q = os.path.dirname(T); sys.path.insert(0, T)
from paritylib import GODOT
tmp = os.environ.get('TEMP', '.'); d = os.path.abspath(sys.argv[1]); js = os.path.join(tmp, 'shopseq_state.json'); out = os.path.join(tmp, 'shopseq_out'); os.makedirs(out, exist_ok=True)
open(js, 'w').write(subprocess.run([sys.executable, '-I', os.path.join(T, 'shopscr.py'), 'state', os.path.join(d, 'tas_%04d' % int(sys.argv[2]))], capture_output=True, text=True).stdout)
if not os.environ.get('SHOPSEQ_REUSE'):
  r = subprocess.run([GODOT, '--headless', '-s', 'tests/shopseq_test.gd', '--', os.path.join(Q, 'dos', 'Quarantine'), js, out, sys.argv[3], 'all'], cwd=os.path.join(Q, 'port'), creationflags=0x08000000, capture_output=True, text=True, errors='replace', timeout=300)
  for l in (r.stdout + r.stderr).splitlines():
    if l.startswith(('seq', 'SCRIPT ERROR', 'ERROR', '   at')): print(l[:400])
a = open(os.path.join(out, 'seq_all.raw'), 'rb').read(); n = len(a) // 64768; print('vsyncs', n)
def chans(k):
    p = a[k * 64768:k * 64768 + 768]; x = a[k * 64768 + 768:(k + 1) * 64768]
    return [x.translate(bytes(p[i * 3 + c] & 63 for i in range(256))) for c in range(3)]
cache = {}
def get(k):
    if k not in cache: cache[k] = chans(k)
    return cache[k]
last = 0; res = []
for st in sorted(glob.glob(os.path.join(d, 'tas_*.ppm'))):
    p = bytes(x >> 2 for x in open(st, 'rb').read()[-192000:]); ch = [p[c::3] for c in range(3)]; hit = None
    if not any(p): res.append('%s:black' % st[-8:-4]); continue
    for k in range(last, n):
        if get(k) == ch: hit = k; break
    if hit is None:
        best = min(((sum(1 for i in range(0, 64000) if any(get(k)[c][i] != ch[c][i] for c in range(3))), k) for k in range(max(0, last - 2), min(n, last + 40))), default=(-1, -1))
        res.append('%s:BAD%d@%d' % (st[-8:-4], best[0], best[1]))
    else: res.append('%s:%d' % (st[-8:-4], hit)); last = hit
print(' '.join(res))
