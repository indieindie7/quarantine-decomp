"""Check port/shopscr.gd against VM dumps: py -3.13 -I tools/shopscr_gd.py <dump stem> [more]  (prints bad px per stem; 0 = match). Env SHOP_NODAC=1: palette from ShopScr.palette(). Env SHOP_ENTER=1 (first dump after entering the shop): state from ShopScr.enter_state() = game files + player fields, prints "enter bad N" state fields."""
import sys, os, subprocess
from PIL import Image
T = os.path.dirname(os.path.abspath(__file__)); Q = os.path.dirname(T); sys.path.insert(0, T)
from paritylib import GODOT
tmp = os.environ.get('TEMP', '.'); tot = 0
for st in sys.argv[1:]:
    st = os.path.abspath(st); js = os.path.join(tmp, 'shopscr_state.json'); png = os.path.join(tmp, 'shopscr_out.png')
    open(js, 'w').write(subprocess.run([sys.executable, '-I', os.path.join(T, 'shopscr.py'), 'state', st], capture_output=True, text=True).stdout)
    if os.environ.get('SHOP_NODAC'):  # palette from ShopScr.palette(), not from the dump
        import json; j = json.load(open(js)); j.pop('dac', None); json.dump(j, open(js, 'w'))
    if os.path.exists(png): os.remove(png)
    try: r = subprocess.run([GODOT, '--headless', '-s', 'tests/shopscr_test.gd', '--', os.path.join(Q, 'dos', 'Quarantine'), js, png], cwd=os.path.join(Q, 'port'), creationflags=0x08000000, capture_output=True, text=True, errors='replace', timeout=60)
    except subprocess.TimeoutExpired as e: print(st[-8:], 'TIMEOUT', str(e.stdout or b'')[-900:], str(e.stderr or b'')[-900:]); tot += 1; continue
    if not os.path.exists(png): print(st[-8:], 'NO PNG', (r.stdout + r.stderr)[-1500:]); tot += 1; continue
    for l in r.stdout.splitlines():
        if l.startswith(('DIFF', 'enter bad', 'SCRIPT ERROR', 'ERROR')): print(' ', l[:260])
    a = Image.open(png).convert('RGB').tobytes(); d = open(st + '.ppm', 'rb').read()[-192000:]; nb = [0] * 4
    for i in range(64000):
        if any(a[i * 3 + k] >> 2 != d[i * 3 + k] >> 2 for k in range(3)): nb[i // 16000] += 1
    print(st[-8:], 'bad', sum(nb), nb); tot += sum(nb)
print('total', tot)
