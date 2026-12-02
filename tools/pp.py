"""pp.py: token-cheap parity pipeline. One call per step, short stdout, full detail in port/tests/triage.md.
  pp.py triage [N=6] [case ...]   gate (regress.py) -> worst N cases -> fresh port frame -> px grouped by owning item (idp.py)
                                  -> auto verdict per top group: sprite = best (dx, dy) shift; wall = wallref.py model lines of that cell.
                                  Prints 1 line per case. Read triage.md only for the case being fixed.
  pp.py gate                      gate only: total, worse list (1-3 lines). Accepts the baseline when nothing is worse.
  pp.py resnap [case ...]         DOSBox start -> re-snap the cases (default: all s*) at their stored pose -> stop. Prints totals only.
  pp.py fn <addr> [out]           cut one function out of ghidra/decomp_q.c -> file (default %TEMP%/fn_<addr>.c), prints path + line count.
  pp.py ask <addr> "<question>"   local model (Sage, localread.py) answers ONE single-step question about that function; Claude then reads
                                  only the cited lines. Set LOCALREAD_GPU=<idx> first (hoggate.py status --gpu auto --gb N).
  pp.py try "<what + DOS line>"   ONE call per render edit: gate once; any case worse -> port/shaders + main.gd restored from the last kept
                                  state (port/tests/.keep), prints REVERTED; else keeps the edit (new .keep), accepts regress + chkparity,
                                  logs one line to port/tests/trylog.md. Takes up to 10 min: run it in the background. No hand backups.
  pp.py poke <case> <cx> <cy> <hexword> [cx cy hexword ...] [--at x y ...] [--keep-dos]
                                  DOS side test in one call: DOSBox start if needed -> live map checked against the city json -> cells
                                  written -> snap at the case pose -> diff vs the case's dos.png (count, box, colours at --at px)
                                  -> cells restored, temp case deleted, DOSBox stopped. hexword = cell value, e.g. 9003, 0 = empty.
  pp.py grow [N=8] [prefix=g] [city=KCITY]  new cases without asking: N random road cells (>= 3 cells from every stored case), 4 headings
                                  cycled, snap each (invalid / refused poses skipped), then gate. Prints saved cases + their px.
  pp.py keep                      store the current port/shaders + main.gd as the kept state without testing (after a hand revert).
Rule: Claude reads decomp text itself only after `ask` named the lines."""
import sys, os, re, json, subprocess
T = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, T)
ROOT = os.path.dirname(T); PY = [sys.executable, '-I']; TMP = os.environ.get('TEMP', '.')
REP = os.path.join(ROOT, 'port', 'tests', 'triage.md'); DEC = os.path.join(ROOT, 'ghidra', 'decomp_q.c')
def run(args, **kw): return subprocess.run(PY + args, capture_output=True, text=True, cwd=ROOT, **kw)
def gate(extra=()):
    env = dict(os.environ, JOBS=os.environ.get('JOBS', '6')); r = run([os.path.join(T, 'regress.py'), *extra], env=env); rows = {}
    for l in r.stdout.splitlines():
        m = re.match(r'^(\S+)\s+(\d+)\s+(\d+)\s+(\d+)\s*(.*)$', l)
        if m: rows[m.group(1)] = (int(m.group(2)), int(m.group(4)), m.group(5).strip())
    tot = next((l for l in reversed(r.stdout.splitlines()) if l.startswith('total')), 'NO TOTAL ' + r.stderr[-200:])
    return rows, tot
def pair(n):
    """Port and DOS frame of case n as 320x200 RGB pixel maps."""
    import paritylib as L
    p, d = L.load_pair(os.path.join(L.PORT, 'shots', 'par_%s_port.png' % n), os.path.join(L.CASES, n, 'dos.png'))
    return p.convert('RGB').resize((320, 200), 0).load(), d.convert('RGB').resize((320, 200), 0).load()
def tags(n, box):
    """Cheap hints for a diff group (11-25, hints only, each ends in '?'): one shade step off / stale DOS px."""
    p, d = pair(n); x0, x1, y0, y1 = box; df = [(y, p[x, y], d[x, y]) for y in range(y0, y1 + 1) for x in range(x0, x1 + 1) if p[x, y] != d[x, y]]; t = []
    if not df: return ''
    mx = max(abs(a - b) for _, P, D in df for a, b in zip(P, D)); sg = {sum(P) > sum(D) for _, P, D in df}
    if mx <= 12 and len(sg) == 1: t.append('ONE SHADE STEP? port %s, max channel diff %d' % ('lighter' if True in sg else 'darker', mx))
    if len(df) <= 8 and all(y == 149 for y, _, _ in df): t.append('STALE DOS PX? %d px, row 149 only' % len(df))
    return ''.join(' | ' + x for x in t)
def shift(n, box):
    """Best (dx, dy) of the port frame against DOS inside the group's box -> (px at 0,0, best px, dx, dy)."""
    p, d = pair(n); x0, x1, y0, y1 = box; res = []
    for dy in range(-2, 3):
        for dx in range(-3, 4):
            res.append((sum(1 for y in range(y0, y1 + 1) for x in range(x0, x1 + 1) if p[min(max(x - dx, 0), 319), min(max(y - dy, 0), 199)] != d[x, y]), abs(dx) + abs(dy), dx, dy))
    z = next(r[0] for r in res if r[2] == 0 and r[3] == 0); b = min(res)
    return z, b[0], b[2], b[3]
def judge(L, n, c, g, out):
    """Auto verdict for the top differing group of one case -> one stdout line."""
    m = re.search(r'(\d+) px\s+cell (\d+),(\d+) \(d (-?\d+),(-?\d+)\) (\w+)\s+item (-?\d+)\s+x (\d+)-(\d+) rows (\d+)-(\d+)', g[1]) if len(g) > 1 else None
    if not m: return 'no group'
    px, cx, cy, dx, dy, kind, item, x0, x1, y0, y1 = m.groups(); v = ''
    if kind == 'spr': v = judge_spr(L, n, (int(x0), int(x1), int(y0), int(y1)), out)
    elif kind == 'wall':
        cam = c['cam']; w = [l for l in run([os.path.join(T, 'wallref.py'), str(cam['x']), str(cam['y']), str(cam['z']), str(cam['head']), cx, cy, c.get('city', 'KCITY'), c.get('aflag', '')]).stdout.splitlines() if 'KILL' not in l]
        out += ['wallref drawn walls of cell %s,%s:' % (cx, cy)] + w; v = '%d model walls drawn in cell' % len(w)
    v += tags(n, (int(x0), int(x1), int(y0), int(y1))) + auto(L, n, c, int(cx), int(cy), kind, int(px), out); p, d = pair(n)
    import triagex as X; out += X.pxmap(p, d, (int(x0), int(x1), int(y0), int(y1))); out.append('verdict: ' + v + chr(10))
    return '%s px %s cell %s,%s item %s x %s-%s rows %s-%s | %s' % (px, kind, cx, cy, item, x0, x1, y0, y1, v)
def auto(L, n, c, cx, cy, kind, px, out):
    """Known causes named without a manual hunt (tools/triagex.py): capture defect, animated-wall flag, anim frame race."""
    import triagex as X
    d = json.load(open(os.path.join(ROOT, 'port', 'data', c.get('city', 'KCITY') + '.json'))); t = []
    rm = X.radar_missing(c, json.load(open(os.path.join(L.CASES, n, 'ents.json'))))
    if rm: t.append('CAPTURE DEFECT? radar entity not in ents.json %s -> pp.py resnap %s' % (rm[:3], n))
    if kind == 'wall':
        wf = X.wf_check(d, cx, cy); sw = X.anim_sweep(L, n, c, d, cx, cy, px)
        if wf: t.append('ANIM WALL FLAG? ' + '; '.join(wf[:4]))
        if sw: t.append('ANIM FRAME? ' + '; '.join(sw[:3]))
    return ''.join(' | ' + x for x in t)
def judge_spr(L, n, box, out):
    z, b, sx, sy = shift(n, box); out.append('ents: ' + json.dumps(json.load(open(os.path.join(L.CASES, n, 'ents.json'))))[:1500])
    return 'shift %+d,%+d gives %d (now %d)' % (sx, sy, b, z) if b < z * 0.6 else 'no shift helps (frame/shade/missing?)'
def triage(a):
    import paritylib as L
    N = next((int(x) for x in a if x.isdigit()), 6); names = [x for x in a if not x.isdigit()]
    rows, tot = gate(); pick = names or [k for k, v in sorted(rows.items(), key=lambda kv: -kv[1][0])[:N]]
    out = ['# triage (pp.py)', tot, '']; print(tot)
    for n in pick:
        c = json.load(open(os.path.join(L.CASES, n, 'case.json')))
        L.port_shot(c, 'shots/par_%s_port.png' % n, 'res://tests/cases/%s/ents.json' % n)  # idp.py compares this frame: keep it fresh
        g = run([os.path.join(T, 'idp.py'), n]).stdout.splitlines(); out += ['## %s px %s' % (n, rows.get(n, ('?',))[0])] + g
        print(n, rows.get(n, ('?',))[0], judge(L, n, c, g, out))
    open(REP, 'w').write('\n'.join(out)); print('detail', REP)
KEEP = os.path.join(ROOT, 'port', 'tests', '.keep')
def tracked():
    import glob
    return sorted(glob.glob(os.path.join(ROOT, 'port', 'shaders', '*.gdshader'))) + [os.path.join(ROOT, 'port', 'main.gd'), os.path.join(ROOT, 'tools', 'paritylib.py')]
def keep():
    import shutil
    os.makedirs(KEEP, exist_ok=True); open(os.path.join(KEEP, '.gdignore'), 'w').close()
    for f in tracked(): shutil.copy2(f, os.path.join(KEEP, os.path.basename(f)))
def tryedit(note):
    import shutil, time, filecmp
    if not os.path.isdir(KEEP): print('no kept state: run `pp.py keep` on a known-good tree first'); return 2
    ch = [os.path.basename(f) for f in tracked() if not filecmp.cmp(f, os.path.join(KEEP, os.path.basename(f)), False)]
    if not ch: print('nothing changed since the kept state'); return 0
    rows, tot = gate(); bad = [k + ' ' + v[2] for k, v in rows.items() if 'WORSE' in v[2] or 'FAIL' in v[2]]
    log = lambda v: open(os.path.join(ROOT, 'port', 'tests', 'trylog.md'), 'a', encoding='utf-8').write('- %s %s | %s | %s | %s' % (time.strftime('%m-%d %H:%M'), v, tot, ','.join(ch), note) + chr(10))
    if bad or not tot.startswith('total'):
        rej = os.path.join(TMP, 'pp_rejected'); os.makedirs(rej, exist_ok=True)
        for f in tracked(): shutil.copy2(f, os.path.join(rej, os.path.basename(f))); shutil.copy2(os.path.join(KEEP, os.path.basename(f)), f)
        log('REVERTED'); print('REVERTED', tot, '| worse:', '; '.join(bad[:8]), '| rejected files in', rej); return 1
    r1 = run([os.path.join(T, 'regress.py'), '--accept', '--force'], env=dict(os.environ, JOBS=os.environ.get('JOBS', '6'))).stdout.strip().splitlines()[-1:]
    r2 = [l for l in run([os.path.join(T, 'chkparity.py'), '--accept']).stdout.splitlines() if l.startswith('ticks')]
    keep(); log('KEPT'); print('KEPT', tot, '|', (r1 or ['regress: no output'])[0][:90], '|', (r2 or ['chkparity: no output'])[0][:170]); return 0
CASES = os.path.join(ROOT, 'port', 'tests', 'cases')
def dos_up(city='KCITY'):
    """DOSBox in game with `city` loaded -> (Reader, map base, city dict); starts DOSBox / switches city (tools/dcity.py) when needed."""
    from dosrd import Reader, DELTA
    import dcity
    d = json.load(open(os.path.join(ROOT, 'port', 'data', city + '.json'))); want = dcity.IDX[city]
    cause = 'not tried'; restarted = False; fails = 0  # 11-25: one stop+start, then the real cause (was up to 6 silent restarts)
    for t in range(6):
        try:
            idx, nm = dcity.live()
            if nm == city: R = Reader(); return R, R.u32(0x830a8) - DELTA, d
            if nm and idx != 5:
                r = run([os.path.join(T, 'dcity.py'), str(want)]); cause = 'dcity.py %d from %s: %s' % (want, nm, (r.stdout + r.stderr).strip()[-200:] or 'no output')
                if dcity.live()[1] == city: continue
            else: cause = 'live city %s idx %s: no switch from there' % (nm, idx)
        except Exception as e: cause = 'DOS memory read failed: %r' % (e,)
        fails += 1
        if restarted and fails >= 3: break
        if not restarted: restarted = True; run([os.path.join(T, 'parity.py'), 'stop']); r = run([os.path.join(T, 'parity.py'), 'start']); print('DOS restart once | before:', cause[:160], '| start:', (r.stdout + r.stderr).strip()[-120:])
    sys.exit('DOS: could not load %s after one restart | cause: %s' % (city, cause))
def snap_miss(name):
    import triagex as X; cd = os.path.join(CASES, name)
    return X.radar_missing(json.load(open(os.path.join(cd, 'case.json'))), json.load(open(os.path.join(cd, 'ents.json'))))
def snap(name, pose, check=True):
    """One DOS snap. Self-check (11-25, c51 defect): a radar entity in view but missing from ents.json -> one re-snap; j['resnap'] says what happened."""
    r = run([os.path.join(T, 'parity.py'), 'snap', name, '--pose', *map(str, pose)])
    try: j = json.loads(r.stdout.strip().splitlines()[-1])
    except Exception: return {'valid': False, 'err': (r.stdout + r.stderr).strip()[-160:]}
    if check and j.get('case_saved'):
        m = snap_miss(name); px0 = j.get('px') or 0; note = []
        for t in range(2):  # 11-26: up to two re-snaps (c552, c550 were STILL DEFECT after one)
            if not m: break
            j2 = snap(name, pose, False); j = j2 if j2.get('case_saved') else j; m2 = snap_miss(name)
            note.append('radar entity missing from ents: %d -> %d%s' % (len(m), len(m2), ' STILL DEFECT' if m2 else '')); m = m2
        if not note and px0 > 5000:  # 11-26: whole-frame diff on the first compare (c564) -> one re-snap
            j2 = snap(name, pose, False); j = j2 if j2.get('case_saved') else j; note.append('whole-frame diff %d -> %s px' % (px0, j.get('px')))
        if note: j['resnap'] = ' | '.join(note)
    return j
def case_city(name):
    try: return json.load(open(os.path.join(CASES, name, 'case.json'))).get('city', 'KCITY')
    except Exception: return None
def poke(a):
    import shutil, struct, paritylib as L
    stop = '--keep-dos' not in a; a = [v for v in a if v != '--keep-dos']; at = []
    if '--at' in a: k = a.index('--at'); at = [int(v) for v in a[k + 1:]]; a = a[:k]
    n = a[0]; c = json.load(open(os.path.join(CASES, n, 'case.json')))['cam']; R, base, d = dos_up(); old = []
    wr = lambda ad, v: run([os.path.join(T, 'dosmem.py'), 'wr', '%x' % ad, struct.pack('<H', v).hex()])
    try:
        for i in range(1, len(a) - 2, 3):
            ad = base + (int(a[i]) + d['w'] * int(a[i + 1])) * 2; old.append((ad, struct.unpack('<H', R.rd(ad, 2))[0])); wr(ad, int(a[i + 2], 16))
        j = snap('zz_poke', [c['x'], c['y'], c['head']], False)
    finally:
        for ad, v in old: wr(ad, v)
        bad = [hex(ad) for ad, v in old if struct.unpack('<H', R.rd(ad, 2))[0] != v]
        if stop: run([os.path.join(T, 'parity.py'), 'stop'])
    f = os.path.join(CASES, 'zz_poke', 'dos.png')
    if not j.get('valid') or not os.path.exists(f): print('POKE snap invalid:', str(j)[:200], '| restore failed at' if bad else '', *bad); shutil.rmtree(os.path.join(CASES, 'zz_poke'), True); return 1
    x, y0 = L.load_pair(f, os.path.join(CASES, n, 'dos.png')); x = x.convert('RGB').resize((320, 200), 0).load(); y = y0.convert('RGB').resize((320, 200), 0).load()
    df = [(i, k) for k in range(37, 149) for i in range(320) if x[i, k] != y[i, k]]; shutil.copy(f, os.path.join(TMP, 'pp_poke.png')); shutil.rmtree(os.path.join(CASES, 'zz_poke'), True)
    print('POKE', n, 'cells', [(hex(ad), '%04x' % v) for ad, v in old], '| DOS px changed vs case (rows 37-148):', len(df), ('box x %d-%d rows %d-%d' % (min(i for i, k in df), max(i for i, k in df), min(k for i, k in df), max(k for i, k in df))) if df else '',
          '|', ' '.join('(%d,%d) poked %02x%02x%02x case %02x%02x%02x' % (at[i], at[i + 1], *x[at[i], at[i + 1]], *y[at[i], at[i + 1]]) for i in range(0, len(at) - 1, 2)), '| frame', os.path.join(TMP, 'pp_poke.png'), '| RESTORE FAILED ' + ' '.join(bad) if bad else '| restored')
    return 0
def road(d, lo):
    """Street cells (empty, next to a block) at least `lo` cells from the map border."""
    W, H, C = d['w'], d['h'], d['cells']; r = [(i % W, i // W) for i, v in enumerate(C) if v & 0x7f == 0 and lo <= i % W < W - lo and lo <= i // W < H - lo]
    return [c for c in r if any(C[(c[1] + dy) * W + c[0] + dx] & 0x7f for dx in (-1, 0, 1) for dy in (-1, 0, 1))]
def aimed(d, city, aim, rnd):
    """Grow poses [(x, y, head, far)] (11-25). ent: 55*m units in front of an entity of an old case of this city, cardinal heading
    (sprite level = D*4/110 steps at D = 27.5k, so D = 55m sits on a level edge; forward = (sin, cos) of head/16 deg, from main.gd pose, no frame seen);
    edge: street cells 1-3 from the map border; rand: any street cell. far = keep 3 cells from old cases."""
    import glob
    W, H = d['w'], d['h']; out = []; hs = (360, 1800, 3240, 4680)
    if aim == 'ent':
        ok = set(road(d, 1)); F = {0: (0, 1), 1440: (1, 0), 2880: (0, -1), 4320: (-1, 0)}
        for f in glob.glob(os.path.join(CASES, '*', 'case.json')):
            if json.load(open(f)).get('city', 'KCITY') != city: continue
            for e in json.load(open(os.path.join(os.path.dirname(f), 'ents.json'))):
                out += [(e['x'] - 55 * m * fx, e['y'] - 55 * m * fy, h, False) for m in range(2, 9) for h, (fx, fy) in F.items() if ((e['x'] - 55 * m * fx) >> 9, (e['y'] - 55 * m * fy) >> 9) in ok]
    else:
        cells = road(d, 3)  # 11-25: ring 1-2 is void outside the city wall (CITY c2_46_3240, c41_61_360, c71_6_1800: DOS draws almost nothing there, port draws the city; unreachable, cases removed)
        if aim == 'edge': cells = [c for c in cells if min(c[0], c[1], W - 1 - c[0], H - 1 - c[1]) < 4]
        out = [(cx * 512 + 256, cy * 512 + 256, hs[k % 4], True) for k, (cx, cy) in enumerate(cells)]
    out = sorted(set(out)); rnd.shuffle(out); return out
def grow(a):
    """grow [N] [prefix] [CITY] [mix|ent|edge|rand]: snap N new DOS cases; mix (default) takes ent, edge, rand in turn."""
    import random, glob, itertools
    N = int(a[0]) if a else 8; pre = a[1] if len(a) > 1 else 'g'; city = a[2] if len(a) > 2 else 'KCITY'; aim = a[3] if len(a) > 3 else 'mix'
    old = [j for j in (json.load(open(f)) for f in glob.glob(os.path.join(CASES, '*', 'case.json'))) if j.get('city', 'KCITY') == city]
    import paritylib as PL; pre_c = old[0] if old else {'city': city, 'cam': {'x': 8448, 'y': 8448, 'z': -20, 'head': 0, 'deg': 0.0}, 'dmg': 0, 'odo': 0, 'g2': 0, 'icon': 0}
    pf = os.path.join(PL.PORT, 'shots', 'pre_%s.png' % city); os.path.exists(pf) and os.remove(pf); perr = PL.port_shot(pre_c, 'shots/pre_%s.png' % city)
    if perr or not os.path.exists(pf): print('GROW STOPPED before DOS: port cannot render %s |' % city, (perr or ['no shot written'])[0][:200]); return 2  # 11-25: one port render per city first (a broken city used to fail every snap)
    R, base, d = dos_up(city); have = [(j['cam']['x'] >> 9, j['cam']['y'] >> 9) for j in old]
    rnd = random.Random(len(have)); L = [aimed(d, city, m, rnd) for m in (('ent', 'edge', 'rand') if aim == 'mix' else (aim,))]
    cand = [p for t in itertools.zip_longest(*L) for p in t if p]; got = []; tried = 0; switched = 0
    for x, y, h, far in cand:
        if len(got) >= N or tried >= N * 4: break
        cx, cy = x >> 9, y >> 9; nm = '%s%d_%d_%d' % (pre, cx, cy, h) + ('' if far else 'e%d_%d' % (x & 511, y & 511))
        if os.path.isdir(os.path.join(CASES, nm)) or (far and any(abs(cx - hx) < 3 and abs(cy - hy) < 3 for hx, hy in have)): continue
        tried += 1; j = snap(nm, [x, y, h])
        if j.get('case_saved') and case_city(nm) != city:  # 11-26: DOS left the city mid-grow (24 "WCITY" w* cases were KCITY captures): drop the case, reload the city, go on
            import shutil; print('CITY SWITCH', nm, 'captured in', case_city(nm), '-> case dropped, reload', city); shutil.rmtree(os.path.join(CASES, nm), True); switched += 1
            if switched > 3: print('GROW STOPPED: DOS left %s %d times' % (city, switched)); break
            R, base, d = dos_up(city); continue
        if j.get('case_saved'): got.append((nm, j.get('px'))); have.append((cx, cy))
        if j.get('resnap'): print('SELF-CHECK', nm, j['resnap'])
    run([os.path.join(T, 'parity.py'), 'stop']); rows, tot = gate(['--accept', '--force'])
    print('GROW', aim, 'tried', tried, 'saved', len(got), '|', tot); print(' '.join('%s %s' % (n, rows[n][0] if n in rows else px) for n, px in got) or 'no case saved (poses refused: see parity.py snap output by hand)')
    return 0
def fn(addr, out=None):
    addr = '%08x' % int(addr, 16); L = open(DEC, errors='replace').read().split('\n')
    s = next((i for i, l in enumerate(L) if l.startswith('// ====') and '@ ' + addr in l), None)
    if s is None: sys.exit('no function at ' + addr)
    e = next((i for i in range(s + 1, len(L)) if L[i].startswith('// ====')), len(L)); out = out or os.path.join(TMP, 'fn_%s.c' % addr)
    open(out, 'w').write('\n'.join('%d: %s' % (i + 1, L[i]) for i in range(s, e))); return out, s + 1, e
if __name__ == '__main__':
    a = sys.argv[1:]; cmd = a[0] if a else ''
    if cmd == 'triage': triage(a[1:])
    elif cmd == 'gate':
        rows, tot = gate(); bad = [k + ' ' + v[2] for k, v in rows.items() if 'WORSE' in v[2] or 'FAIL' in v[2]]; print(tot); print('worse:', '; '.join(bad[:8]) or 'none')
        if not bad: print(gate(['--accept'])[1], '(accepted)')
    elif cmd == 'resnap':
        import paritylib as L
        N = a[1:] or sorted(n for n in os.listdir(L.CASES) if n.startswith('s')); ok = 0; log = open(os.path.join(TMP, 'pp_resnap.txt'), 'w')
        cj = {n: json.load(open(os.path.join(L.CASES, n, 'case.json'))) for n in N}; N = sorted(N, key=lambda n: (cj[n].get('city', 'KCITY'), n)); cur = None  # 11-25: per-case city (was KCITY only)
        for n in N:
            c = cj[n]['cam']
            if cj[n].get('city', 'KCITY') != cur: cur = cj[n].get('city', 'KCITY'); dos_up(cur); print('city', cur)
            for t in range(2):
                r = run([os.path.join(T, 'parity.py'), 'snap', n, '--pose', str(c['x']), str(c['y']), str(c['head'])]); o = (r.stdout + r.stderr).strip().split('\n')[-1]
                good = '"case_saved": true' in o
                if good and case_city(n) != cur: print('CITY SWITCH', n, 'captured in', case_city(n), 'wanted', cur, '-> reload, retry'); good = False; dos_up(cur); continue  # 11-26
                if good: break
            ok += good; log.write('%s %s %s\n' % (n, 'OK' if good else 'REFUSED', o[:200])); log.flush()
        run([os.path.join(T, 'parity.py'), 'stop']); print('snaps', ok, 'of', len(N), 'log', log.name)
    elif cmd == 'fn': o, s, e = fn(a[1], a[2] if len(a) > 2 else None); print(o, 'decomp_q.c lines', s, '-', e)
    elif cmd == 'ask':
        o, s, e = fn(a[1]); r = subprocess.run([sys.executable, r'C:\Games\Tools\llm\localread.py', o, a[2] + ' Cite the line numbers shown at the start of the lines.'], capture_output=True, text=True)
        print('fn lines', s, '-', e); print((r.stdout or r.stderr)[-1500:])
    elif cmd == 'try': sys.exit(tryedit(' '.join(a[1:])))
    elif cmd == 'poke': sys.exit(poke(a[1:]))
    elif cmd == 'grow': sys.exit(grow(a[1:]))
    elif cmd == 'keep': keep(); print('kept', len(tracked()), 'files in', KEEP)
    else: print(__doc__)
