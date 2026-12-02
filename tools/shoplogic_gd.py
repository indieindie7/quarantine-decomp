"""Shop input logic replay check (port/shopscr.gd step()): py -3.13 -I tools/shoplogic_gd.py <stem A> <stem B> "<frame:scanhex[:hold frames]>,..." [tail frames=30]
ShopScr starts from dump A's state, gets the keys, and its state must equal dump B's ('logic bad 0')."""
import sys, os, subprocess
T = os.path.dirname(os.path.abspath(__file__)); Q = os.path.dirname(T); sys.path.insert(0, T)
from paritylib import GODOT
tmp = os.environ.get('TEMP', '.'); js = []
for i, st in enumerate(sys.argv[1:3]):
    js.append(os.path.join(tmp, 'shoplogic_%d.json' % i))
    open(js[-1], 'w').write(subprocess.run([sys.executable, '-I', os.path.join(T, 'shopscr.py'), 'state', os.path.abspath(st)], capture_output=True, text=True).stdout)
try:
    r = subprocess.run([GODOT, '--headless', '-s', 'tests/shoplogic_test.gd', '--', os.path.join(Q, 'dos', 'Quarantine'), js[0], js[1], sys.argv[3], sys.argv[4] if len(sys.argv) > 4 else '30'],
                       cwd=os.path.join(Q, 'port'), creationflags=0x08000000, capture_output=True, text=True, errors='replace', timeout=60)
except subprocess.TimeoutExpired:
    print('TIMEOUT'); sys.exit(1)
print('\n'.join(l for l in (r.stdout + r.stderr).splitlines() if 'DIFF' in l or 'logic bad' in l or 'rror' in l)[:1500])
