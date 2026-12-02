"""triagex.py: cheap auto checks for pp.py triage (11-25, built after s291 / j30 / c51 each cost a manual hunt). Hints only, each ends in '?'.
  radar_missing  a radar entity inside the view cone that ents.json lacks = capture defect -> `pp.py resnap <case>` (c51 11-25)
  wf_check       walls of the cell whose first tile is animated and whose back-face flag differs wf vs wf2 (s291, j30 11-25)
  anim_sweep     re-render with every other frame of the anims used by the cell's block; a better frame = DOS state race
  pxmap          port | DOS letter map of the group's box (found both wall bugs 11-25)"""
import os, json, sys
T = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, T)
D = os.path.join(os.path.dirname(T), 'port', 'data')
def radar_missing(case, ents, far=2048):
    import wallref as W
    c = case['cam']; f0, f1 = -W.dsin(c['head']), W.dsin(c['head'] + 1440); out = []
    for x, y, ty, sub, st in case.get('radar', []):
        if ty not in (3, 4) or st in (0, 3) or (ty == 4 and st != 2): continue  # 11-26: same live-state filter as the radar blips (paritylib radar)
        if max(abs((x >> 9) - (c['x'] >> 9)), abs((y >> 9) - (c['y'] >> 9))) > 3: continue  # 11-26: DOS draws only the 7x7 cells of visit table 0x6acca (486 cases: 1564 drawn entities, 0 outside; 674 of 697 'missing' were outside)
        rx, ry = x - c['x'], y - c['y']; dep = (-f0 * rx + f1 * ry) >> 11; lat = (f1 * rx + f0 * ry) >> 11
        if 64 < dep < far and abs(lat) < dep * 0.65 and not any(abs(e['x'] - x) <= 48 and abs(e['y'] - y) <= 48 for e in ents): out.append([x, y, ty, sub, dep])
    return out
def cell_block(d, cx, cy):
    if not (0 <= cx < d['w'] and 0 <= cy < d['h']): return None, 0
    c = d['cells'][cy * d['w'] + cx]
    return (d['blocks'][(c & 0x7f) - 1] if c & 0x7f else None), (c >> 8) & 3
def wf_check(d, cx, cy):
    b, s = cell_block(d, cx, cy); out = []
    for wi, wl in enumerate(b['w'] if b and 'wf2' in d else []):
        tx = wl[8][s] if wl[8] else []
        if tx and tx[0][0] < 15 and tx[0][1] < 12 and (d['wf'][tx[0][0]][tx[0][1]] ^ d['wf2'][tx[0][0]][tx[0][1]]) & 2: out.append('w%d tile %s wf %d wf2 %d' % (wi, tx[0], d['wf'][tx[0][0]][tx[0][1]], d['wf2'][tx[0][0]][tx[0][1]]))
    return out
def anim_sweep(L, n, case, d, cx, cy, px_now):
    """-> 'anim k frame f gives N px (now M)' lines for frames that beat the stored state. At most 12 renders."""
    f = os.path.join(D, case.get('city', 'KCITY') + '_anim.json'); b, s = cell_block(d, cx, cy)
    if not (b and os.path.exists(f) and case.get('anim')): return []
    a = json.load(open(f)); used = {(t[1], t[0]) for wl in b['w'] if wl[8] for t in wl[8][s]}; out = []; left = 12  # anim json = [tile, file], block tex = [file, tile]
    for k, fr in enumerate(a['from']):
        if tuple(fr) not in used or k >= len(case['anim']): continue
        for fi in range(len(a['frames'][k])):
            if fi == case['anim'][k] or left <= 0: continue
            left -= 1; c2 = dict(case, anim=case['anim'][:k] + [fi] + case['anim'][k + 1:]); o = 'shots/sweep_%s.png' % n
            L.port_shot(c2, o, 'res://tests/cases/%s/ents.json' % n); p, dd = L.load_pair(os.path.join(L.PORT, o), os.path.join(L.CASES, n, 'dos.png')); v = L.px_differ(p, dd)
            if v < px_now: out.append('anim %d frame %d gives %d px (now %d)' % (k, fi, v, px_now))
    return out
def pxmap(p, d, box, pad=3, maxw=56, maxh=24):
    x0, x1, y0, y1 = box; x0 = max(x0 - pad, 0); y0 = max(y0 - pad, 0); x1 = min(x1 + pad, 319, x0 + maxw - 1); y1 = min(y1 + pad, 199, y0 + maxh - 1); cols = {}
    sym = lambda c: cols.setdefault(c, chr(97 + len(cols)) if len(cols) < 26 else '#')
    rows = ['%3d %s | %s' % (y, ''.join(sym(p[x, y]) for x in range(x0, x1 + 1)), ''.join(sym(d[x, y]) for x in range(x0, x1 + 1))) for y in range(y0, y1 + 1)]
    return ['pxmap x %d-%d (port | DOS):' % (x0, x1)] + rows + [' '.join('%s=%02x%02x%02x' % ((v,) + k) for k, v in cols.items())]
