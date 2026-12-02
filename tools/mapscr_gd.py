"""Check port/mapscr.gd against VM dumps: py -3.13 -I tools/mapscr_gd.py <dump stem> [more]  (prints bad px per stem; 0 = match)"""
import sys, os, subprocess
from PIL import Image
T = os.path.dirname(os.path.abspath(__file__)); Q = os.path.dirname(T); sys.path.insert(0, T)
from paritylib import GODOT
tmp = os.environ.get('TEMP', '.'); tot = 0
for st in sys.argv[1:]:
    st = os.path.abspath(st); js = os.path.join(tmp, 'mapscr_state.json'); png = os.path.join(tmp, 'mapscr_out.png')
    open(js, 'w').write(subprocess.run([sys.executable, '-I', os.path.join(T, 'mapscr.py'), 'state', st], capture_output=True, text=True).stdout)
    if os.path.exists(png): os.remove(png)
    try: r = subprocess.run([GODOT, '--headless', '-s', 'tests/mapscr_test.gd', '--', os.path.join(Q, 'dos', 'Quarantine'), js, png], cwd=os.path.join(Q, 'port'), creationflags=0x08000000, capture_output=True, text=True, errors='replace', timeout=90)
    except subprocess.TimeoutExpired as e: print(st[-8:], 'TIMEOUT', str(e.stdout or b'')[-900:], str(e.stderr or b'')[-900:]); tot += 1; continue
    if not os.path.exists(png): print(st[-8:], 'NO PNG', (r.stdout + r.stderr)[-1500:]); tot += 1; continue
    a = Image.open(png).convert('RGB').tobytes(); d = open(st + '.ppm', 'rb').read()[-192000:]; nb = [0] * 4
    for i in range(64000):
        if any(a[i * 3 + k] >> 2 != d[i * 3 + k] >> 2 for k in range(3)): nb[i // 16000] += 1
    print(st[-8:], 'bad', sum(nb), nb); tot += sum(nb)
print('total', tot)
