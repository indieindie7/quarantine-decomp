"""tas.py run <name> <secs> "<keys>" [every:max:skip]  |  tas.py diff <name>  |  tas.py one <mem>
TAS parity: the DOS game in the VM (port/native/qvm_test.exe) plays a fixed key script; at chosen page flips while driving it dumps the frame + whole memory
(port/native/vmout/tas_<name>/tas_NNNN.ppm/.mem). diff: per dump, case state + entities are read from the memory file (dosrd DOSMEM_FILE), the port renders
that state (paritylib.port_shot) and the picture is compared with the VM frame. Prints px per frame (all / view rows 37-148). Keys: tenth:scanhex[:tenths held]."""
import sys, os, json, struct, subprocess, glob
T = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, T); PY = [sys.executable, '-I']
Q = os.path.dirname(T); NAT = os.path.join(Q, 'port', 'native'); a = sys.argv[1:]
BOOT = ','.join('%d:1c' % t for t in range(20, int(os.environ.get('TAS_BOOT', '360')), 20))  # env TAS_BOOT = tenth where the boot Enters stop  # Enter every 2 s: logos, title, menu, door -> driving (GAMEPLAY "QVM REACHES CITY")
def arrow_seed(png, city):  # HARNESS SEED: a TAS that starts mid-fare has no memory record of which dark arrows were drawn since the cab picture restore (screen history); read them off the first VM frame
    from PIL import Image
    try:
        v = Image.open(png).convert('RGB'); k = v.size[0] // 320; y = Image.open('port/data/%s_wayp.png' % city).convert('RGBA'); ys = json.load(open('port/data/wayp2.json'))
    except Exception: return set()
    ap = [[280, 157], [293, 163], [302, 171], [293, 184], [280, 190], [266, 184], [256, 171], [266, 163]]; out = set()
    for n in range(8):
        sx, sw, sh = ys[n + 8]
        if all(y.getpixel((sx + i, j))[3] == 0 or y.getpixel((sx + i, j))[:3] == v.getpixel(((ap[n][0] + i) * k, (ap[n][1] + j) * k)) for i in range(sw) for j in range(sh)): out.add(n)
    return out

def tdir(n): return os.path.join(NAT, 'vmout', 'tas_' + n)
if a[0] == 'run':
    d = tdir(a[1]); os.makedirs(d, exist_ok=True)
    for f in glob.glob(os.path.join(d, 'tas_*')) + glob.glob(os.path.join(d, 'vm_*.ppm')): os.remove(f)
    keys = BOOT + (',' + a[3] if len(a) > 3 and a[3] else ''); json.dump({'secs': int(a[2]), 'keys': keys, 'dump': a[4] if len(a) > 4 else '40:16:20'}, open(os.path.join(d, 'script.json'), 'w'))
    r = subprocess.run([os.path.join(NAT, 'qvm_test.exe'), os.path.join(Q, 'ghidra', 'bin', 'q.bin'), os.path.join(Q, 'dos', 'Quarantine'), a[2], keys, '-', a[4] if len(a) > 4 else '40:16:20'], cwd=d, capture_output=True, text=True)
    print(r.stdout.strip()[-200:], '| dumps', len(glob.glob(os.path.join(d, 'tas_*.mem'))))
elif a[0] == 'one':  # state + entities of one memory dump -> case.json + ents.json next to it (DOSMEM_FILE set by the caller)
    from dosrd import Reader
    import dcity
    R = Reader(); rd16 = lambda ad: struct.unpack('<H', R.rd(ad, 2))[0]
    x, y, z = struct.unpack('<3i', R.rd(0x83224, 12)); hd = R.s16(0x8362c); b = R.rd(0x7f3a8 + (0xff - 29) * 14, 29 * 14 + 12); rad = []
    for i in struct.unpack('<20h', R.rd(0x82ea8, 40)):
        if 0 <= i < 400:
            r = R.rd(0x7f9d8 + i * 0x7c, 0x44); rad.append([*struct.unpack_from('<ii', r, 0), struct.unpack_from('<h', r, 0x1c)[0], struct.unpack_from('<h', r, 0x20)[0], struct.unpack_from('<h', r, 0x40)[0]])
    st = {'city': dcity.live()[1] or 'KCITY', 'cam': {'x': x, 'y': y, 'z': z, 'head': hd, 'deg': hd / 16.0}, 'dmg': rd16(0x836d0), 'odo': rd16(0x81394), 'g2': rd16(0x82344), 'icon': rd16(0x82348), 'anim': list(R.rd(0x893b2, 30)),
          'aflag': b''.join(b[(29 - k) * 14:(29 - k) * 14 + 12] for k in range(30)).hex(), 'fscroll': rd16(0x83564), 'radar': rad, 'steer': R.s16(0x835ae)}  # same fields as parity.py state()
    cstr = lambda p: R.rd(p, 64).split(bytes(1))[0].decode('latin1') if 0 < p < 0x1f0000 else ''
    # dash caches = what DOS has on screen (dash_DrawFareInfo 0x34a44, msgline_Draw 0x36168)
    st['fare'] = [cstr(R.u32(0x778cc + 4 * R.s16(0x77910))) if 0 <= R.s16(0x77910) < 16 else '', R.s16(0x7ea10) if R.s16(0x77910) != 0 else -1, R.s16(0x7e9d4), R.s16(0x7e9d6), R.s16(0x7e9d8), R.s16(0x7e9da)]
    mi = R.s16(0x8355a); st['msg'] = [mi, R.s16(0x83556), R.s16(0x83552), cstr(R.u32(0x7791c + 4 * mi)) if 0 < mi < 64 else '', R.s16(0x836e4)]
    # dash caches 2 (decomp_q.c 25313-25860): money digits, clock glyphs, ammo glyphs, counter glyphs, glyph at 34,180, blink glyph, icon flash
    S = R.s16; fl = S(0x7ea14) == -1
    st['dash'] = {'money': [S(0x7e9b8 + 2 * k) for k in range(5)], 'clock': [S(0x7e9c8 + 2 * k) for k in range(4)], 'num': [S(0x7e9f6), S(0x7e9f2), S(0x7e9f4)], 'cnt': [S(0x7e9ec), S(0x7e9ee), S(0x7e9f0)],
                  'g34': S(0x7ea0c), 'blink': 0x21 + S(0x82354) + (1 if S(0x83588) != 0 and S(0x7ea06) == 0 else 0), 'iconf': 1 if fl and (S(0x7ea12) & 2) == 0 else 0,
                  'raw': {'money': S(0x836d6), 'fare_on': S(0x7940c), 'fare_pay': S(0x83698), 't0': S(0x832ae), 't1': S(0x832b0), 'wpn': S(0x83634), 'flash': S(0x7ea12), 'blink_on': S(0x83588)}}
    # windshield blood splats (msg_DrawAll 0x33684): 12 slots of 16 bytes at 0x7e880 = s32 x (-1 free), s32 y, u32 script ptr, s16 timer; raw = [x, y, ptr[0], ptr[-1], timer]
    sl = []
    for k in range(12):
        sx, sy, sp = struct.unpack('<iiI', R.rd(0x7e880 + 16 * k, 12)); pb = R.rd(sp - 1, 2) if 0 < sp < 0x1f0000 else b'cc'; sl.append([sx, sy, pb[1], pb[0], S(0x7e88c + 16 * k)])
    st['skyo'] = max(0, struct.unpack('<h', struct.pack('<i', struct.unpack('<i', R.rd(0x83238, 4))[0] >> 2)[:2])[0])  # sky_BlitModeX 0x3f85c
    # cockpit weapon art (GAMEPLAY 11-28 WEAPONS READ): idle glyph per owned slot from table 0x774b8 (dash_DrawWeapons 0x32aa8), slot 0 type 1 muzzle frames (dash_AnimWeapon1 0x13af8)
    wi = []; b1 = None; b2 = None; b4 = None
    for k in range(5):
        wp = struct.unpack('<I', R.rd(0x774b8 + k * 0x14 + S(0x81368 + k * 8) * 4, 4))[0] if 0 <= S(0x81368 + k * 8) < 5 else 0
        if wp:
            np_, wx, wy, wg = struct.unpack('<I3h', R.rd(wp, 10))
            if np_ and k == 4: b4 = R.rd(np_, 16).split(bytes(1))[0].decode().lower().replace('.spr', '')
            if np_ and k == 2: b2 = R.rd(np_, 16).split(bytes(1))[0].decode().lower().replace('.spr', '')
            if np_ and k == 1: b1 = R.rd(np_, 16).split(bytes(1))[0].decode().lower().replace('.spr', '')
            if np_ and wg >= 0: wi.append([R.rd(np_, 16).split(bytes(1))[0].decode().lower().replace('.spr', ''), wg, wx, wy])
    wd = [[S(0x7fa0c + i * 0x7c), S(0x7f9f6 + i * 0x7c)] for i in range(64) if struct.unpack('<I', R.rd(0x7f9d0 + i * 0x7c, 4))[0] == 0x30768]  # task of wpnD_Think 0x30768 (handler = first u32 of the 0x7c task row)
    st['wpn_raw'] = {'wd': wd[0] if wd else None, 'type1': S(0x81370), 'b1': b1, 'b2': b2, 'b4': b4, 'type4': S(0x81388), 'mc': S(0x8365e), 'ic': S(0x83664), 'r50': S(0x83650), 'i44': S(0x83646), 'e4': S(0x836e4), 's3a': S(0x8363a), 'a4': S(0x8138c), 'tg4': [[S(0x777d0 + 4 * k), S(0x777e0 + 4 * k)] for k in range(4)], 'x4': S(0x777c8 + 2 * (S(0x8138c) & 0x7f)), 'ma': S(0x83656), 'ia': S(0x83672), 'ta': list(struct.unpack('<8h', R.rd(0x7408e, 16))), 'g7': S(0x8362e), 'ch': S(0x83652), 'mb': S(0x8366e), 'ib': S(0x8366a), 'tb': list(struct.unpack('<7h', R.rd(0x7409e, 14))), 'tb2': list(struct.unpack('<8h', R.rd(0x740ac, 16))), 'idle': wi, 'f': S(0x83658), 'type0': S(0x81368), 't': list(struct.unpack('<28h', R.rd(0x7403e, 56))), 'c3': S(0x83662), 't3': list(struct.unpack('<3h', R.rd(0x74038, 6))), 'i2': S(0x8366c), 't2': list(struct.unpack('<12h', R.rd(0x74076, 24))), 'i4': S(0x83638), 'w40': S(0x83640), 'busy': S(0x83696), 't4': list(struct.unpack('<40h', R.rd(0x740be, 80)))}
    st['splat_raw'] = {'T': S(0x7f542), 'on': S(0x836d4) == 2, 's': sl}
    if os.path.exists(a[1][:-4] + '.dac') and open(a[1][:-4] + '.dac', 'rb').read() == bytes([0x3f]) * 768: st['flash'] = 1  # whole DAC at 0x3f = white flash (flash_WhiteStart 0x3b9e4), from the VM DAC dump, not from the picture
    if S(0x7940c) and S(0x835bc) != 2:  # fare on in play: portrait source from memory (palette 0x82870 = map screen palette, GAMEPLAY 11-29), for a TAS that starts mid-fare
        import mapscr; st['moni_raw'] = {'boda': mapscr.bodalist(R.s16), 'kind': S(0x836be), 'dac': R.rd(0x82870, 768).hex()}
    if S(0x835bc) == 2:  # mode word 0x835bc = 2: fare / map screen (mapscr_Run 0x282a0 loop); the port draws it with port/mapscr.gd
        import mapscr, re
        if S(0x7e654) == 0:  # map key mode: bay selected before this one (its text stays left of the slide) = first different 0x7e618 in the earlier map-key dumps, else 0
            W = lambda f, ad, n: (f.seek(ad), f.read(n))[1]; cur = struct.unpack('<I', R.rd(0x7e618, 4))[0]; pv = 0; mm = re.match(r'(.*tas_)(\d+)\.mem$', a[1]); k = int(mm.group(2)) - 1 if mm else -1
            while k >= 0:  # earlier dump: memory file, or its case.json once the memory file is gone (diff deletes it after reading; jobs run in parallel)
                fm = '%s%04d.mem' % (mm.group(1), k); fc = fm[:-4] + '.case.json'
                try:
                    with open(fm, 'rb') as f: ok = W(f, 0x835bc, 2) == bytes([2, 0]) and W(f, 0x7e654, 2) == bytes(2); s = struct.unpack('<I', W(f, 0x7e618, 4))[0]
                except OSError:
                    if not os.path.exists(fc): break
                    cm = json.load(open(fc)).get('mapscr'); ok = bool(cm) and cm['fromplay'] == 0; s = cm['sel'] if cm else 0
                if not ok: break
                if s != cur: pv = s; break
                k -= 1
            os.environ['MAPSCR_PREV'] = '%x' % pv
        st['mapscr'] = mapscr.state(R, a[1][:-4] + '.dac')
    json.dump(st, open(a[1][:-4] + '.case.json', 'w'))
    r = subprocess.run(PY + [os.path.join(T, 'entsync.py'), 'file', a[1][:-4] + '.ents.json'], capture_output=True, text=True)
    print(json.dumps({'cam': st['cam'], 'ents_err': (r.stdout + r.stderr)[-200:]}))
elif a[0] == 'diff':
    import paritylib as L
    from PIL import Image, ImageChops
    from concurrent.futures import ThreadPoolExecutor
    d = tdir(a[1]); mems = sorted(glob.glob(os.path.join(d, 'tas_*.mem')) or [f[:-10] + '.mem' for f in glob.glob(os.path.join(d, 'tas_*.case.json'))])
    def run(m):
        s = m[:-4]; n = os.path.basename(s)
        if os.path.exists(m):
            r = subprocess.run(PY + [os.path.abspath(__file__), 'one', m], capture_output=True, text=True, env=dict(os.environ, DOSMEM_FILE=m))
            if not os.path.exists(s + '.case.json'): return n, None, None, (r.stdout + r.stderr)[-300:]
            Image.open(s + '.ppm').save(s + '.png'); os.remove(m)  # 16 MB each: gone once read
        return n, 0, 0, ''
    def shot(m):
        s = m[:-4]; n = os.path.basename(s)
        if not os.path.exists(s + '.case.json'): return n, None, None, 'no case'
        c = json.load(open(s + '.case.json')); out = 'shots/%s_%s.png' % (a[1], n); os.makedirs(os.path.join(L.PORT, 'tests', 'tas', a[1]), exist_ok=True)
        ej = 'tests/tas/%s/%s.ents.json' % (a[1], n); open(os.path.join(L.PORT, ej), 'w').write(open(s + '.ents.json').read() if os.path.exists(s + '.ents.json') else '[]')
        err = L.port_shot(c, out, 'res://' + ej, os.environ.get('PORT_ARGS', ''))
        if not os.path.exists(os.path.join(L.PORT, out)): return n, None, None, str(err[:2])
        p, v = L.load_pair(os.path.join(L.PORT, out), s + '.png'); v = Image.merge('RGB', [ch.point(q) for ch, q in zip(v.split(), (L.q5, L.q6, L.q5))])  # VM frame quantised like the port side
        df = ImageChops.difference(p, v); sh = Image.new('RGB', (1920, 400)); sh.paste(p, (0, 0)); sh.paste(v, (640, 0)); sh.paste(df.point(lambda q: 255 if q else 0), (1280, 0)); sh.save(s + '_cmp.png')
        return n, L.px_differ(p, v), L.px_differ(p, v, (0, 37, 320, 149)), '%s %d,%d h%d ents %d %s' % (c['city'], c['cam']['x'], c['cam']['y'], c['cam']['head'], len(json.load(open(os.path.join(L.PORT, ej)))), err[:1] or '')
    with ThreadPoolExecutor(int(os.environ.get('JOBS', '4'))) as ex: pre = list(ex.map(run, mems))
    for r in pre:
        if r[1] is None: print('PREP FAIL', r[0], r[3])
    prev = None; pq = None; wh = [[], [], []]; wmv = False; fa = None; mo = None; mr = False
    for m in mems:  # serial pass: drawn splats per frame. Dump is taken after the slot update: drawn frame = ptr[-1] when the timer was just reloaded (seen against the previous dump), else ptr[0]; a slot freed this frame was drawn with ptr[-1] at the x,y of the previous dump
        cp = m[:-4] + '.case.json'
        if not os.path.exists(cp): prev = None; pq = None; continue
        c = json.load(open(cp)); w = c.get('splat_raw')
        # after the map screen (GAMEPLAY 11-28 CAB MONITOR PORTRAIT PROTOTYPE): cab picture restored, dash_ResetCacheB -> only the arrows lit since are drawn (history, ASSUMED no arrow missed between dumps); passenger portrait greyed with the map DAC
        dz = m[:-4] + '.dac'
        if os.path.exists(dz) and not any(open(dz, 'rb').read()) and not c.get('flash'): c['flash'] = 2; json.dump(c, open(cp, 'w'))  # whole DAC 0 = black frame
        if c.get('msg') and c['msg'][0] != 0: mr = False
        if c.get('mapscr'): mr = True
        if fa is None and not c.get('mapscr') and c.get('moni_raw') and c['fare'][0] != 'FOR HIRE': fa = arrow_seed(m[:-4] + '.png', c['city']); mo = c['moni_raw']; mr = c['msg'][0] == 0  # TAS starts mid-fare: portrait from memory; arrows lit before the first dump are unknown (screen history)
        if mr and not c.get('mapscr') and c['msg'][2] > 0: c['msg'][2] = 0; json.dump(c, open(cp, 'w'))  # msgline_Draw 0x36168 draws nothing while id 0x8355a == 0: the old blank cells went with the cab picture restore
        if c.get('mapscr'): fa = set(); mo = {'boda': c['mapscr']['boda'], 'kind': c['mapscr']['kind'], 'dac': c['mapscr'].get('dac') or open(m[:-4] + '.dac', 'rb').read().hex()}
        elif fa is not None:
            if c['fare'][0] == 'FOR HIRE': fa = None; mo = None; c.pop('fare_arrows', None); c.pop('moni', None)  # dash_DrawText8 0x3508c (all 8 dark) runs only with fare off, no hail (0x8355e == 0) and text cache 0x77910 != 0, then the text is FOR HIRE
            else:
                if c['fare'][1] >= 0: fa.add(c['fare'][1])
                c['fare_arrows'] = sorted(fa)
                c.pop('moni', None)
                if c['dash']['raw']['fare_on'] and mo['kind'] not in (5, 7, 0xb): c['moni'] = dict(mo, pal=open(m[:-4] + '.dac', 'rb').read()[0x90:0xf0].hex())
            json.dump(c, open(cp, 'w'))
        if w:
            o = []
            for k, (sx, sy, f0, f1, t) in enumerate(w['s']):
                if sx != -1: o.append([f1 if (t != prev['s'][k][4] - 1 if prev and prev['s'][k][0] != -1 else t == w['T'] and prev is None) else f0, sx, sy])  # timer not prev - 1 = reloaded = script advanced after the draw (reload value 0x7f542 changes over time)
                elif f0 == 99 and prev and prev['s'][k][0] != -1: o.append([f1, prev['s'][k][0], prev['s'][k][1]])
            c['splat'] = o if w['on'] else []; json.dump(c, open(cp, 'w'))
        prev = w
        q = c.get('wpn_raw')
        if q:  # hood gun draws of this flip, read from state deltas (0x8365c is cleared by the draw); needs a dump at every flip. dash_DrawWeaponFx 0x13930: B = gfx_GlyphB, masked, draw page only (drawn after the view); F = gfx_GlyphF, masked, all 3 pages
            o = [list(v) for v in q['idle']]; cur = []; allp = []; pg = mems.index(m) % 3  # 3 video pages in rotation (vga_SetStartAddr 0x7528d rotates 0x75130 <- 0x75134 <- 0x75138 each flip)
            ty = q['type0']; bk = o[0][0] if o else None
            if pq and bk and ty in (1, 3):
                mv = q['f'] != pq['f'] or (ty == 3 and q.get('c3') != pq.get('c3'))
                if mv and ty == 1:  # dash_AnimWeapon1 0x13af8
                    cur.append([bk, q['t'][q['f'] * 2], 0x8a, 0x28])
                    if q['t'][q['f'] * 2 + 1]: cur.append([bk, q['t'][q['f'] * 2 + 1], 0x94, 0x39])
                elif mv:  # dash_AnimWeapon3 0x13a14
                    cur += [[bk, q['f'], 0x7e, 0x28], [bk, q['t3'][q['f']], 0x85, 0x3d]]
                elif wmv: allp.append([bk, 0, 0x8a if ty == 1 else 0x7e, 0x28])  # first flip without a step = state 99
                wmv = mv
            elif pq and bk and ty == 2 and q['i2'] != pq['i2']:  # dash_AnimWeapon2 0x13bc8
                allp.append([bk, 0, 0x7e, 0x29] if q['i2'] == 99 else [bk, q['i2'], 0x7e + q['t2'][q['i2'] * 2], 0x29 + q['t2'][q['i2'] * 2 + 1]])
            elif pq and bk and ty == 4 and (q['i4'] != pq['i4'] or (q.get('w40') and q.get('busy'))) and q['t4'][q['i4']] != -1: cur.append([bk, q['t4'][q['i4']], 0x7f, 0x28])  # wpnC_Think 0x2fc2c sets 0x8365c every tick; after glyph 7 (0x83640 = 1) the index waits on 0x836e4 but the glyph is still drawn each flip
            if pq and q.get('b1') and q.get('mb') and q['ib'] != pq.get('ib') and q['ib'] > 0:  # slot 1 dash_AnimStripB 0x13cf8: mode s16 0x8366e (1 = table 0x7409e at 0xf4,0x76; else 0x740ac at 0x118,0x6c), index s16 0x8366a ++ after the draw, B
                cur.append([q['b1'], (q['tb'] if q['mb'] == 1 else q['tb2'])[q['ib'] - 1]] + ([0xf4, 0x76] if q['mb'] == 1 else [0x118, 0x6c]))
            if pq and q.get('b2') and q['ia'] != pq.get('ia') and q['ia'] > 0: cur.append([q['b2'], q['ta'][q['ia'] - 1], 0, 0x77])  # slot 2 dash_AnimStripA 0x13c3c: active s16 0x83656 (set 1 + index 0 by pshot_InitCommon 0x2e4d0), table 0x7408e, index s16 0x83672 ++ after the draw, B, ends on 99
            if pq is None and q.get('b4') and q.get('mc') and q.get('ic'):  # first dump: the strip runs all the time, so seed the 3 page histories with the 15 flips before it
                for j in range(15, 0, -1):
                    e = [q['b4'], (q['ic'] - 1 - j) % 5 + 1, 0x5f, 0x68]; k = (pg - j) % 3; wh[k] = [v for v in wh[k] if v != e] + [e]
                cur.append([q['b4'], q['ic'], 0x5f, 0x68])
            if pq and q.get('b4') and 'ic' in pq:  # slot 4 dash_AnimStripC 0x13d90: active s16 0x8365e > 0: frame s16 0x83664 ++ (1..5) glyph at 0x5f,0x68 B, 0x8365e negated; when s16 0x83650 != 0 glyph 6 (or 8 when negative) + s16 0x83646 at 0x38,0x40 B; 0x8365e < 0: glyph 0 at 0x31,0x69 F
                if q['ic'] != pq['ic']:
                    cur.append([q['b4'], q['ic'], 0x5f, 0x68])
                    r5 = q['r50'] or pq['r50']
                    if q['r50'] or pq['r50']: cur.append([q['b4'], (8 if r5 < 0 else 6) + q['i44'], 0x38, 0x40])  # code read (decomp_q.c 2715-2728): drawn when 0x83650 != 0 BEFORE the call = previous dump's value (or this one's after a fresh hit); negative -> 8, positive -> 6
                elif q['mc'] == 0 and pq['mc'] != 0: allp.append([q['b4'], 0, 0x31, 0x69])
            if q.get('b4') and q.get('type4') == 2 and 'a4' in q:  # slot 4 type 2. weapon_ShowEmpty 0x34410 (fire key): glyph 4 / 5 toggled by s16 0x8363a at x = s16 [0x777c8 + ammo * 2] (run-time table), y 0x81, F. Trigger 0x3448c (key-3 car touches the player ahead while armed): 0x8363a = 0, glyph s16 [0x777e0 + ammo * 4] at x s16 [0x777d0 + ammo * 4], y 0x7c, F, then ammo - 1. GAP: two events between dumps are missed
                if not pq:
                    if q['s3a'] == 1 and q['x4']: allp.append([q['b4'], 4, q['x4'], 0x81])  # armed before the first dump
                elif 'a4' in pq and q['a4'] < pq['a4']:  # trigger runs in the touch dispatch = BEFORE the view render of this flip, so it is a clipped leftover on all 3 pages at once (t27 tas_0033: 30 px of world over the glyph in DOS)
                    e4 = [q['b4'], pq['tg4'][pq['a4'] & 3][1], pq['tg4'][pq['a4'] & 3][0], 0x7c]
                    for k in (0, 1, 2): wh[k] = [v for v in wh[k] if v != e4] + [e4]
                elif 's3a' in pq and q['s3a'] != pq['s3a'] and q['x4']: allp.append([q['b4'], 4 if q['s3a'] == 1 else 5, q['x4'], 0x81])
            wd, pwd = q.get('wd'), (pq or {}).get('wd')  # slot 1 type 2 wpnD_Think 0x30768: firing (end timer +0x26 = 0) glyph s16 [+0x3c] + 1 at 0x114,0x6a B each tick; the tick that sets the timer to 3 draws nothing; then glyph 0 B until the task ends
            if q.get('b1') and (wd or pwd) and not (wd and wd[1] == 3 and pwd and pwd[1] == 0):  # drawn in the task tick = BEFORE the view render, so the view covers it where cab + idle glyph are clear (t12: 23 px) = same clip as a page leftover
                e7 = [q['b1'], wd[0] + 1 if wd and wd[1] == 0 else 0, 0x114, 0x6a]; wh[pg] = [v for v in wh[pg] if v != e7] + [e7]
            if pq and q.get('b1') and q.get('type1') == 4 and q.get('ch'): cur.append([q['b1'], q['g7'] + 1, 0x114, 0x7a])  # slot 1 types 2, 4 dash_DrawGlyph7a 0x13c90: charge level s16 0x8362e, B, each tick while 0x83652 = 1
            elif pq and q.get('b1') and q.get('type1') == 4 and pq.get('ch'): allp.append([q['b1'], 0, 0x114, 0x7a])  # release: 0x8362e = 99 -> glyph 0, F
            # page leftovers (GAMEPLAY 11-28 t6 AT 0 PX): the view is not drawn over the cab (gun body), glyph draws are masked, so earlier glyphs stay over the gun body of a page until covered; 5th field 1 = clip to cab picture + idle glyph
            c['wpn'] = o + [e + [1] for e in wh[pg]] + allp + cur; json.dump(c, open(cp, 'w'))
            for e, pp in [(e, (0, 1, 2)) for e in allp] + [(e, (pg,)) for e in cur]:
                for k in pp: wh[k] = [v for v in wh[k] if v != e] + [e]  # never cleared: px outside the idle glyph stay too where the cab picture is (t8: 28 px of glyphs 2, 3 after the shot)
        pq = q
    with ThreadPoolExecutor(int(os.environ.get('JOBS', '4'))) as ex: res = list(ex.map(shot, mems))
    tot = 0
    for n, px, vw, info in res:
        print('%-9s %6s %6s  %s' % (n, 'FAIL' if px is None else px, '' if vw is None else vw, info)); tot += px or 0
    print('TAS', a[1], 'frames', len(res), 'px total', tot, 'zero', sum(1 for r in res if r[1] == 0), 'failed', sum(1 for r in res if r[1] is None))
