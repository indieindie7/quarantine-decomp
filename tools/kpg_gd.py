import sys, os, subprocess
Q = r'C:\Games\Quarantine'; sys.path.insert(0, Q + r'\tools'); import kpg
from paritylib import GODOT
for n, b in (('BAYS.KPG', 'bays0001'), ('BAYR.KPG', 'bays0033')):
    out = os.path.join(os.environ['TEMP'], 'kpg_out.raw')
    if os.path.exists(out): os.remove(out)
    base = os.path.join(Q, 'port', 'data', 'boot', b + '.bin'); f = os.path.join(Q, 'dos', 'Quarantine', n)
    r = subprocess.run([GODOT, '--headless', '-s', 'tests/kpg_test.gd', '--', f, base, out], cwd=os.path.join(Q, 'port'), creationflags=0x08000000, capture_output=True, text=True, errors='replace', timeout=120)
    ref = b''.join(kpg.frames(f, open(base, 'rb').read()[768:64768], 3)); g = open(out, 'rb').read() if os.path.exists(out) else b''
    print(n, 'godot == reference', g == ref, len(g) // 64000, (r.stdout + r.stderr)[-300:] if g != ref else '')
