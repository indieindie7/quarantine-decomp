"""mapscr.py planes <out.png> : Quarantine map / fare screen prototype (GAMEPLAY.md "11-28 MAP PICTURE FORMAT READ").
KEMOMAP1..4.ZZZ = 768 B palette + LZ stream (Q.EXE 0x4b198): control byte MSB first, 0 = literal, 1 = u16 w: len (w >> 11) + 3 from out - (((w & 0x7ff) - 1) & 0x7ff) - 1.
Each file = one 320x200 quadrant of the 640x400 map page (1 2 / 3 4). View = page at (scroll x & ~3, scroll y).
cmp <dump stem> [out.png] : bare map vs VM ppm (rows 0-149), prints mismatch px."""
import sys, os, struct
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from PIL import Image
Q = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); D = os.path.join(Q, 'dos', 'Quarantine')
def unlz(d):
    o = bytearray(); i = 0; n = len(d)
    while i < n:
        c = d[i]; i += 1
        for b in range(8):
            if i >= n: break
            if c & (0x80 >> b):
                w = d[i] | d[i + 1] << 8; i += 2; p = len(o) - (((w & 0x7ff) - 1) & 0x7ff) - 1
                for k in range((w >> 11) + 3): o.append(o[p + k] if p + k >= 0 else 0)
            else: o.append(d[i]); i += 1
    return bytes(o)
def page():
    pl = []; pal = None
    for k in range(4):
        d = open(os.path.join(D, 'KEMOMAP%d.ZZZ' % (k + 1)), 'rb').read(); pal = pal or d[:768]; pl.append(unlz(d[768:]))
    return pl, pal
def img():
    pl, pal = page(); px = bytearray(640 * 400)
    for k in range(4):
        for y in range(200): o = ((k // 2) * 200 + y) * 640 + (k % 2) * 320; px[o:o + 320] = pl[k][y * 320:y * 320 + 320]
    return px, pal
def sprbank(name):                          # .SPR file (u8 n, n x (w, h), frames) -> memory bank (u8 n, n x (w, h, u16 offset), frames)
    d = open(os.path.join(D, name), 'rb').read(); n = d[0]; o = 1 + 4 * n; h = bytearray([n])
    for k in range(n): w, hh = d[1 + 2 * k], d[2 + 2 * k]; h += bytes([w, hh, o & 255, o >> 8]); o += w * hh
    return bytes(h) + d[1 + 2 * n:]
def s16(v): v &= 0xffff; return v - 0x10000 if v & 0x8000 else v
class Page:
    """640x400 mode-X page; glyph bank = u8 n, then 4 B per frame at 1 + 4f: w, h, u16 data offset; data = 4 planes x h rows x w/4 B."""
    def __init__(s, r):
        s.r = r; s.px, s.pal = img(); s.bank = r.p(r.u32(0x8314c), 40000); s.cx = s.cy = 0; s.ans = None
        s.sx = [r.u32(0x76424), r.u32(0x7642c)]; s.sy = [r.u32(0x76428), r.u32(0x76430)]; c = r.s16(0x7e64c); s.ox = r.s16(0x76434 + c * 4); s.oy = r.s16(0x76436 + c * 4)
    def X(s, v): return s16(v * s.sx[0] // s.sx[1])
    def Y(s, v): return s16(v * s.sy[0] // s.sy[1])
    def glyph(s, x, y, f, opaque=0, bank=None):      # gfx_GlyphC 0x25cc1 (0 = clear) / gfx_GlyphE 0x25eb2 (opaque)
        b = bank or s.bank; w = b[f * 4 + 1]; h = b[f * 4 + 2]; o = b[f * 4 + 3] | b[f * 4 + 4] << 8; w4 = w >> 2
        for pl in range(4):
            for row in range(h):
                for i in range(w4):
                    c = b[o + (pl * h + row) * w4 + i]
                    if c or opaque:
                        q = (y + row) * 640 + x + i * 4 + pl
                        if 0 <= q < 256000: s.px[q] = c
    def text(s, t, flag=0):                 # text_DrawSmall 0x438e0
        x0 = s.cx
        for ch in t:
            if ch == '#': s.cy += 7; s.cx = x0
            else: s.glyph(s.cx, s.cy, flag * 0x3b + ord(ch) - 0x20); s.cx += 4
    def bays(s):                            # bay_DrawAll 0x29ae0
        r = s.r; n = r.s16(0x7644a); d = r.p(r.u32(0x830cc), n * 0x28)
        for k in range(n):
            t, x, y = struct.unpack_from('<h2xii', d, k * 0x28)
            if t < 5: s.glyph(s.X(x) + 2, s.Y(y) + 2, t + 0x7f, 1)
    def target(s):                          # mapscr_DrawTarget 0x29da8 (glyph part)
        r = s.r; px = r.u32(0x83230); py = r.u32(0x83234); hd = ((r.u32(0x7eade) >> 0x14) + 0x16) % 0x167 // 0x2d
        s.glyph(s16(s.X(px) + s.ox), s16(s.Y(py) + s.oy), r.s16(0x7648c + hd * 2) + 0x78)
        sel = s.cursel()
        bx, by = (s16(s.X(r.u32(sel + 4))), s16(s.Y(r.u32(sel + 8)))) if sel else (s16(s.X(px) + s.ox), s16(s.Y(py) + s.oy))   # 17888-17897: sel pos has no table offset
        if s.e64e:                              # 17900-17910: restore old box rect, save, box glyph 0x87
            if getattr(s, 'box', None):
                x0, y0, sv = s.box
                for j in range(0x14): s.px[(y0 + j) * 640 + x0:(y0 + j) * 640 + x0 + 0x14] = sv[j]
            x0 = (bx - 3) & ~3; y0 = by - 3; s.box = (x0, y0, [s.px[(y0 + j) * 640 + x0:(y0 + j) * 640 + x0 + 0x14] for j in range(0x14)])
            s.glyph(bx - 3, by - 3, 0x87)
        s.info(); st = r.s16(0x83686)
        if st not in (3, 6, 9) and r.s16(0x7940c):
            k = r.s16(0x836be); e = r.s16(0x836c2) if k == 1 else -1
            if e == -1: x = s.X(r.u32(0x83240)) + s.ox; y = s.Y(r.u32(0x8323c)) + s.oy
            else: x = s.X(r.u32(0x7f9d8 + e * 0x7c)) + s.ox; y = s.Y(r.u32(0x7f9dc + e * 0x7c)) + s.oy
            s.glyph(x - 0x10, y, 0x89)
            dx, t = {1: (0x4c, 'TARGET LOCATION'), 0xc: (0x4c, 'TARGET LOCATION'), 5: (0x4c, 'TARGET LOCATION'), 3: (0x4c, 'GROUP LOCATION'), 4: (100, 'HUMAN TARGET LOCATION')}.get(k, (0x44, 'DROPOFF POINT'))
            s.cx = x - dx; s.cy = y + 0x10; s.text(t)
        s.e64e = 0
    def copy(s, sx, sy, w, h, dx, dy):     # gfx_SaveRect4 0x276e8 + gfx_PutRect4 0x2791c (4 px columns)
        sx &= ~3; dx &= ~3; w = (w + 3) & ~3; t = [s.px[(sy + j) * 640 + sx:(sy + j) * 640 + sx + w] for j in range(h)]
        for j in range(h): s.px[(dy + j) * 640 + dx:(dy + j) * 640 + dx + w] = t[j]
    def at(s, x, y, t, flag=0): s.cx = x; s.cy = y; s.text(t, flag)
    def cstr(s, ptr): d = s.r.p(ptr, 400); return d[:d.index(0)].decode('latin1') if 0 in d else ''
    def cursel(s): return s.r.u32(0x7e618) if getattr(s, 'sel', None) is None else s.sel
    def info(s):                            # mapscr_DrawInfo 0x2a41c (new fare branch + slides + timer)
        r = s.r; ans = r.s16(0x8367c) if s.ans is None else s.ans; st = r.s16(0x83686)
        if s.e64e:
            if s.e64e == 3: s.e64e = 0
            s.copy(528, 0, 0x18, 7, 8, 0x13); s.at(8, 0x14, '$%d' % r.s16(0x836d6), 1)
        if s.e64e:
            s.e64a = 0x8c; s.copy(516, 0, 0x78, 0x20, 0x140, 4); s.copy(516, 0, 0x78, 0x20, 0x1c0, 0)
            sel = s.cursel(); fp = r.s16(0x7e654)
            if not sel and not fp and not r.s16(0x7940c): s.at(0x140, 5, 'CURRENT LOCATION')   # 18030-18033
            elif st == 2 and ans >= 0:
                if s.e64e != 2: s.copy(516, 0, 0x78, 0x20, 0x34, 4)
                if ans:
                    s.copy(528, 0, 0x14, 0x1a, 0xbe, 9); tp = r.u32(0x7e5a8 if ans == 7 else 0x7e5a4)
                else: tp = r.u32(0x7e5a0) + (2 if r.s16(0x836be) else 0)
                if s.e64e != 2 and tp != s.tp: s.tp = tp; s.tx = s.tx0 = 0x34; s.ty = 5; s.tcol = 0
                s.e64a = 0
                if ans != 8:
                    d = r.s16(0x8367e); s.at(0x1c0, 5, '%d.%dKM' % (d // 10, d % 10), 1); s.at(0x1c0, 0xc, '$%d' % r.s16(0x83698), 1)
                s.e652 = 0x18
            elif (r.s16(0x836be) in (5, 0xb) and st != 9) or st in (3, 6, 9, 4):   # mapscr_DrawInfo 18092-18198: parcel kinds, arrival 3 / late 6, state 9, state 4
                s.copy(516, 0, 0x78, 0x20, 0x34, 4); tp = otp(r)
                if s.e64e != 2 and tp != s.tp: s.tp = tp; s.tx = s.tx0 = 0x34; s.ty = 5; s.tcol = 0
                s.e64a = 0
            elif not fp:                         # 18199-18223 (asm 0x2ac9a-0x2ade7): bay kind name, place name, distance
                T = lambda v: int(v / 512); dx = s16(T(r.u32(sel + 4) - s.ox * 0x100) - T(r.u32(0x83230))); dy = s16(T(r.u32(sel + 8) - s.oy * 0x100) - T(r.u32(0x83234)))
                d = s16(int((dx * dx + dy * dy) ** 0.5 * struct.unpack('<d', r.p(0x71a4f, 8))[0]))   # fsqrt, fmul [0x71a4f], __CHP = chop; os.environ.get('MAPSCR_DBG') and print('dist', hex(sel), r.u32(sel + 4), r.u32(sel + 8), s.ox, s.oy, r.u32(0x83230), r.u32(0x83234), dx, dy, d, file=sys.stderr)
                s.at(0x140, 5, s.cstr(r.u32(0x764d8 + r.s16(sel) * 4))); s.at(0x140, 0xd, s.cstr(r.u32(0x76500 + r.s16(sel + 2) * 4))); s.at(0x140, 0x15, 'RELATIVE DISTANCE: %d.%d' % (int(d / 100), d % 100))
        if s.e64e == 2: s.e652 = 0
        if s.e64a:
            s.e64a -= 4; s.copy(320, 4, 0x8c - s.e64a, 0x20, s.e64a, 4)
            if s.e64a < 0x34: s.e64a = 0
        if s.e652 and not s.e64a: s.e652 -= 2; s.copy(448, 4, 0x18, 0x18 - s.e652, 0xf6, s.e652 + 9)
        if ans != 8 and not s.e652 and not s.e64a and st != 4 and (s.cursel() or r.s16(0x7e654)):
            t = s16(r.s16(0x832b0) - r.s16(0x832ae)); m = abs(int(t / 60)); sec = abs(t - int(t / 60) * 60)
            s.copy(480, 0, 0x14, 8, 0x1c0, 0x10); s.at(0x1c0, 0x10, '%d:%02d' % (m, sec), 1); s.copy(448, 16, 0x14, 5, 0xf6, 0x19)
    def typechar(s):                        # text_TypeChar 0x27e18
        if not s.tp: return
        r = s.r; c = r.p(s.tp, 1)[0]
        if c == 0: s.tp = 0; return
        if c in (0x23, 0x20):
            n = 0; q = s.tp + 1
            while r.p(q, 1)[0] not in (0x20, 0): n += 1; q += 1
            if s.tcol + n > 0x1c: s.tp += 1; s.tcol = 0; s.ty += 7; s.tx = s.tx0
            c = r.p(s.tp, 1)[0]
        s.tcol += 1; s.glyph(s.tx, s.ty, c - 0x20); s.tx += 4; s.tp += 1
    def boda(s, x, y):                      # boda_ShowA 0x4b420: 7 layers, frame s16 0x98f0e
        r = s.r; v = lambda a: r.s16(a); L = [1, v(0x98f08) + 2, v(0x98f0c) + 0x12]
        if v(0x98f0a) >= 0: L.append(v(0x98f0a) + 0x3f)
        if v(0x98f04) >= 0: L.append(v(0x98f04) + 0x4d)
        if v(0x98f02) >= 0: L.append(v(0x98f02) + 0x53)
        L.append(v(0x98f06) + 0x60)
        for n in L: s.glyph(x, y, v(0x98f0e), 0, sprbank('BODA%d.SPR' % n))
    def fare(s, calls=None):                # mapscr_Run 0x282a0 new-fare screen: calls = DrawTarget calls so far
        r = s.r; s.e64e = 1; s.e64a = s.e652 = 0; s.tp = 0; s.box = None; s.sel = None; s.bays()
        if not r.s16(0x7e654):                  # map key mode (mapscr_Run(0)): no figure; slide state from 0x7e64a; MAPSCR_PREV = sel of the dump before (stale text left of the slide)
            cur = r.u32(0x7e618); want = r.s16(0x7e64a); n = 1; prev = int(os.environ['MAPSCR_PREV'], 16) if 'MAPSCR_PREV' in os.environ else None
            if prev is not None and prev != cur:
                s.sel = prev; s.target()
                while s.e64a and n < 99: s.target(); n += 1
                s.e64e = 2
            s.sel = cur; s.target()
            while s.e64a != want and n < 199: s.target(); n += 1
            end = r.u32(0x7e614)                 # state 4 / 3 / 6 / 9 from the map key: text typed one char per loop pass (text_TypeChar), no flips
            while s.tp and s.tp != end and n < 2000: s.typechar(); s.target(); n += 1
            return n
        if r.s16(0x83686) == 2:
            s.at(0xbe, 9, 'Y', 1); s.text('ES'); s.at(0xbe, 0x13, 'N', 1); s.text('O')
        end = r.u32(0x7e614); n = 0
        if r.s16(0x83686) == 2 and r.s16(0x8367c) in (7, 8):   # answered (mapscr_Input 0x295d4: ans = 7 YES / 8 NO, 0x7e64e = 1): the prompt screen is still on the page. ASSUMED: prompt was fully typed + slid before the answer
            s.ans = 0; s.target(); s.boda(r.s16(0x7e658) + 0xa0 + 0x5a, r.s16(0x7e656) + 100 - 0x5a)
            while (s.tp or s.e652) and n < 2000: s.typechar(); s.target(); n += 1
            s.ans = None; s.e64e = 1; n = 0
            while n == 0 or ((s.tp != end or s.e652 != r.s16(0x7e652)) and n < 2000 if calls is None else n < calls): s.typechar(); s.target(); n += 1
            return n
        s.target(); s.boda(r.s16(0x7e658) + 0xa0 + 0x5a, r.s16(0x7e656) + 100 - 0x5a)
        pay = r.s16(0x83686) in (3, 6) and r.s16(0x83698) > 0   # mapscr_Run 17275-17288: a paying pass sets 0x7e64e = 3 (box redrawn over the arrow). ASSUMED: fare 0 at the dump = last paying pass is over
        while (calls is None and s.tp != end and n < 2000) or (calls is not None and n < calls - 1):
            s.typechar(); s.e64e = 3 if pay else s.e64e; s.target(); n += 1
        return n + 1
    def view(s):
        r = s.r; sx = r.s16(0x7e658) & ~3; sy = r.s16(0x7e656); px = s.px
        return [px[(sy + y) * 640 + sx:(sy + y) * 640 + sx + 320] for y in range(160)] + [px[y * 640:y * 640 + 320] for y in range(40)], sx, sy
def view(mem):
    os.environ['DOSMEM_FILE'] = mem
    from dosrd import Reader
    pg = Page(Reader()); print('calls', pg.fare()); return pg.view()
def otp(r):                                 # typed text pointer of the non-prompt branches (mapscr_DrawInfo 18092-18198)
    st = r.s16(0x83686)
    if r.s16(0x836be) in (5, 0xb) and st != 9: return 0x71a10 if not r.s16(0x7e654) else r.u32(0x7e5b0 if r.s16(0x82f68) == 2 else 0x7e5b4)
    return r.u32({3: 0x7e5b0, 6: 0x7e5b4, 9: 0x7e610, 4: 0x7e5ac}[st])
def bodalist(v):                           # passenger figure parts (boda_ShowA 0x4b420): frame, BODAn.SPR numbers
    L = [v(0x98f0e), 1, v(0x98f08) + 2, v(0x98f0c) + 0x12]
    if v(0x98f0a) >= 0: L.append(v(0x98f0a) + 0x3f)
    if v(0x98f04) >= 0: L.append(v(0x98f04) + 0x4d)
    if v(0x98f02) >= 0: L.append(v(0x98f02) + 0x53)
    L.append(v(0x98f06) + 0x60); return L
def state(r, dac=None):                    # state dict for port/mapscr.gd MapScr (mode word 0x835bc == 2 = map screen)
    pg = Page(r); v = r.s16; n = v(0x7644a); d = r.p(r.u32(0x830cc), n * 0x28); k = v(0x836be); ans = v(0x8367c)
    e = v(0x836c2) if k == 1 else -1; tg = (0x83240, 0x8323c) if e == -1 else (0x7f9d8 + e * 0x7c, 0x7f9dc + e * 0x7c)
    hd = ((r.u32(0x7eade) >> 0x14) + 0x16) % 0x167 // 0x2d
    tp = r.u32(0x7e5a8 if ans == 7 else 0x7e5a4) if ans > 0 else r.u32(0x7e5a0) + (2 if k else 0)
    if not (v(0x83686) == 2 and ans >= 0) and ((k in (5, 0xb) and v(0x83686) != 9) or v(0x83686) in (3, 6, 9, 4)): tp = otp(r)
    L = bodalist(v)
    o = dict(sx=v(0x7e658), sy=v(0x7e656), kx=pg.sx, ky=pg.sy, ox=pg.ox, oy=pg.oy, bays=[list(struct.unpack_from('<h2xii', d, i * 0x28)) for i in range(n)],
             px=r.u32(0x83230), py=r.u32(0x83234), arrow=v(0x7648c + hd * 2) + 0x78, state=v(0x83686), ans=ans, kind=k, fare_on=r.s16(0x7940c),
             tgx=r.u32(tg[0]), tgy=r.u32(tg[1]), money=v(0x836d6), dist=v(0x8367e), fare=v(0x83698), time=s16(v(0x832b0) - v(0x832ae)),
             sel=r.u32(0x7e618), fromplay=v(0x7e654), text=pg.cstr(tp) if tp else '', calls=pg.fare(), boda=L)
    si = lambda a: dict(x=r.u32(a + 4), y=r.u32(a + 8), kind=pg.cstr(r.u32(0x764d8 + r.s16(a) * 4)), name=pg.cstr(r.u32(0x76500 + r.s16(a + 2) * 4))) if a else None
    o['seli'] = si(o['sel']); o['slide'] = v(0x7e64a); o['dk'] = struct.unpack('<d', r.p(0x71a4f, 8))[0]   # map key mode: selected bay, slide word, distance factor
    if 'MAPSCR_PREV' in os.environ and int(os.environ['MAPSCR_PREV'], 16) != o['sel']: o['hasprev'] = 1; o['prev'] = si(int(os.environ['MAPSCR_PREV'], 16))
    if o['state'] == 2 and ans in (7, 8): o['text0'] = pg.cstr(r.u32(0x7e5a0) + (2 if k else 0))
    if dac and os.path.exists(dac): o['dac'] = open(dac, 'rb').read()[:768].hex()
    return o
if __name__ == '__main__':
    if sys.argv[1] == 'planes':
        px, pal = img(); im = Image.new('P', (640, 400)); im.putdata(bytes(px)); im.putpalette([min(255, v * 4) for v in pal]); im.save(sys.argv[2])
    if sys.argv[1] == 'state':               # json state for port/mapscr.gd MapScr
        import json; st = sys.argv[2]; os.environ['DOSMEM_FILE'] = st + '.mem'
        from dosrd import Reader
        print(json.dumps(state(Reader(), st + '.dac')))
    if sys.argv[1] == 'cmp':
        st = sys.argv[2]; rows, sx, sy = view(st + '.mem'); dac = open(st + '.dac', 'rb').read()[:768]; d = open(st + '.ppm', 'rb').read()[-192000:]
        bad = 0; o = Image.new('RGB', (320, 200)); nb = [0] * 4
        for y in range(200):
            for x in range(320):
                c = rows[y][x]; i = (y * 320 + x) * 3
                if tuple(v >> 2 for v in d[i:i + 3]) != tuple(dac[c * 3:c * 3 + 3]): bad += 1; nb[y // 50] += 1; o.putpixel((x, y), tuple(d[i:i + 3]))
        print(st[-8:], 'scroll', sx, sy, 'bad', bad, nb)
        if len(sys.argv) > 3: o.save(sys.argv[3])
