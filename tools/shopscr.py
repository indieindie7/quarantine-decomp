"""shopscr.py cmp <dump stem> [bad.png] : prototype of the DOS shop screen (shop_EnterBays 0x102a4 .. shop_DrawStatusGlyph) drawn from a VM dump, compared with its .ppm.
Repair shop (kind s16 0x73ab4 == 1) first. gfx_GlyphA(x, frame << 8 | y, page, bank)."""
import sys, os, struct
T = os.path.dirname(os.path.abspath(__file__)); Q = os.path.dirname(T); sys.path.insert(0, T)
import imgdec
D = os.path.join(Q, 'dos', 'Quarantine')
class Mem:
    def __init__(s, path): s.m = open(path, 'rb').read()
    def p(s, a, n): return s.m[a:a + n]
    def s16(s, a): return struct.unpack_from('<h', s.m, a)[0]
    def u32(s, a): return struct.unpack_from('<I', s.m, a)[0]
class Shop:
    def __init__(s, r):
        s.r = r; s.kind = r.s16(0x73ab4); s.px = bytearray(imgdec.load(os.path.join(D, 'REPAIRMA.IMG' if s.kind != 3 else 'WEAPKING.IMG')).tobytes()); s.log = []
    def glyph(s, x, y, f, bankp, opaque=1):   # gfx_GlyphA
        b = s.r.p(s.r.u32(bankp), 70000); w = b[f * 4 + 1]; h = b[f * 4 + 2]; o = b[f * 4 + 3] | b[f * 4 + 4] << 8; w4 = w >> 2; s.log.append((x, y, f, hex(bankp), w, h))
        for pl in range(4):
            for row in range(h):
                for i in range(w4):
                    c = b[o + (pl * h + row) * w4 + i]
                    if c or opaque:
                        q = (y + row) * 320 + x + i * 4 + pl
                        if 0 <= q < 64000: s.px[q] = c
    def digits(s, v, xs, y, base, bank):
        n = len(xs)
        for i, x in enumerate(xs): s.glyph(x, y, v // 10 ** (n - 1 - i) % 10 + base, bank)
    def style(s, idx):                      # table 0x7a600 = (colour, bank) pairs, index via 0x7a62c[idx] (repair) / 0x7a61c[idx] (weapons)
        r = s.r; k = r.s16((0x7a61c if s.kind == 3 else 0x7a62c) + idx * 2); return r.s16(0x7a600 + k * 4) * 0x3b, 0x7f398 + r.s16(0x7a602 + k * 4) * 4
    def text(s, ptr, idx, x, y):            # text_DrawSmallClip 0x439..: '#' = new line (+7)
        base, bank = s.style(idx); d = s.r.p(ptr, 600); cx = x
        for c in d[:d.index(0)]:
            if c == 0x23: y += 7; cx = x
            else: s.glyph(cx, y, base + c - 0x20, bank); cx += 4
    def digit(s, i):                        # hud_DrawDigit 0x43bc4
        r = s.r
        if s.kind == 3: base, bank = s.style(i); v = r.s16(0x8136c + i * 8); row = i
        else: base, bank = s.style(i); v = r.s16(0x8233c + i * 8); row = i + 1
        y = row * 10 + 0x34
        for n, x in enumerate((0x45, 0x49, 0x4d)): s.glyph(x, y, v // (100, 10, 1)[n] % 10 + 0x10 + base, bank)
    def price(s):                           # shop_DrawPrice 0x10bd0 (value as stored: s16 0x7e49c)
        s.digits(s.r.s16(0x7e49c), (0x54, 0x5a, 0x60, 0x66, 0x6c), 0xaa, 0x3b, 0x7f3a4)
    def money(s):                           # shop_DrawMoney 0x10d48
        r = s.r; s.digits(r.s16(0x836d6), (0xae, 0xb4, 0xba, 0xc0, 0xc6), 0x5a, 0x3b, 0x7f3a4)
        slot = r.s16(0x7e49e); pend = r.s16(0x73ab6); dm = r.s16(0x836d0) >> 2; v = dm + (pend if s.kind == 1 and slot == 0 else 0)
        s.digits(v % 1000, (0xdd, 0xe1, 0xe5), 0x4e, 0x10, 0x7f398)
        for i in range(13): s.glyph(i * 4 + 0xa4, 0x4e, 0x46, 0x7f3a4)
        part = dm % 8 // 2; full = dm >> 3
        for i in range(full): s.glyph(i * 4 + 0xa4, 0x4e, 0x4a, 0x7f3a4)
        if part: s.glyph(full * 4 + 0xa4, 0x4e, 0x46 + part, 0x7f3a4)
        if s.kind == 1 and slot == 0 and pend >= 2:   # pending repair part of the bar (0x10d48 tail)
            p = pend
            if part:
                s5 = p % 8 // 2; s2 = p >> 3
                if part == 1: g, p = (0x50, p - 2) if s2 == 0 and s5 == 1 else (0x51, p - 4) if s2 == 0 and s5 == 2 else (0x52, p - 6)
                elif part == 2: g, p = (0x53, p - 2) if s2 == 0 and s5 == 1 else (0x54, p - 4)
                else: g, p = 0x55, p - 2
                s.glyph(full * 4 + 0xa4, 0x4e, g, 0x7f3a4); full += 1
            p2 = int(abs(p) % 8 / 2) * (1 if p >= 0 else -1); f2 = int(p / 8)
            for i in range(full, full + f2): s.glyph(i * 4 + 0xa4, 0x4e, 0x4f, 0x7f3a4)
            if p2: s.glyph((f2 + full) * 4 + 0xa4, 0x4e, 0x4b + p2, 0x7f3a4)
    def rslots(s):                          # shop_RepairDrawSlots 0x111dc
        r = s.r; a = r.s16(0x82340); b = r.s16(0x82348); G = lambda x, y, f: s.glyph(x, y, f, 0x7e468)
        if a == 0: G(0x16, 0x48, 0); G(0x44, 0x48, 0x2b)
        else: G(0x16, 0x48, r.s16(0x73ec8 + a * 4)); G(0x44, 0x48, 0xc); s.digit(1)
        if b == 0: G(0x16, 0x52, 4)
        else: G(0x16, 0x52, r.s16(0x73ed8 + b * 4)); G(0x44, 0x52, 0x2c); s.digit(2)
        G(0x16, 0x5c, 5); G(0x44, 0x5c, 7); s.digit(3)
    def rdesc(s):                           # shop_RepairDrawDescription 0x11334
        r = s.r; slot = r.s16(0x7e49e); it = r.s16(0x7e48e); mode = r.s16(0x7e496)
        s.glyph(0x1f, 0x83, r.s16((0x73ef8 if mode == 0 else 0x73f68) + it * 4 + slot * 0xc), 0x83150); s.price()
        for tp in (r.u32(0x73abc), r.u32((0x73c14 if mode == 0 else 0x73c44) + (slot * 3 + it) * 4)): s.text(tp, slot, 0x83, 0x84)   # text_DrawStatusLine 0x43a2c: old text [0x73abc] then the new one
        if mode == 1:
            if slot == 0: s.glyph(0x2e, 0xaa, 0x45, 0x7f3a4)
            else: s.glyph(0x2b, 0xac, r.s16(0x73f2c + it * 4 + slot * 0x10), 0x7e468)
            s.counter()
    def counter(s): s.digits(s.r.s16(0x73ab6), (0x1c, 0x22, 0x28), 0xaa, 0x3b, 0x7f3a4)   # hud_DrawCounter 0x43b00
    def wslots(s):                          # shop_WeapDrawSlots 0x108f4
        r = s.r
        for i in range(6):
            w = r.s16(0x81368 + i * 8); k = i * 0xc + w * 2; y = i * 10 + 0x34
            s.glyph(0x16, y, r.s16(0x73d38 + k), 0x7e468)
            if w == 0: s.glyph(0x4e, y, 0x2a, 0x7e468)
            else: s.glyph(0x4e, y, r.s16(0x73d80 + k), 0x7e468); s.digit(i)
    def wdesc(s):                           # shop_WeapDrawDescription 0x109ec
        r = s.r; slot = r.s16(0x7e49e); it = r.s16(0x7e48e); mode = r.s16(0x7e496); k = slot * 5 + it
        s.glyph(0x1f, 0x83, r.s16((0x73dc8 if mode == 0 else 0x73dca) + k * 8), r.u32(0x73dcc + k * 8)); s.price()
        for tp in (r.u32(0x73abc), r.u32((0x73b24 if mode == 0 else 0x73b9c) + k * 4)): s.text(tp, slot, 0x83, 0x84)
        if mode: s.glyph(0x2b, 0xac, r.s16(0x73d82 + (slot * 6 + it) * 2), 0x7e468); s.counter()
    def status(s):                          # shop_DrawStatusGlyph 0x11618
        r = s.r; slot = r.s16(0x7e49e)
        if r.s16(0x7e492): f = 0x5c
        elif r.s16(0x7e4a8) == 1: f = 0x57
        elif s.kind == 3: f = 0x5b if r.s16(0x73ab8) == 1 else 0x59 if r.s16(0x81368 + slot * 8) == r.s16(0x7e48e) + 1 else 0x56
        else: f = 0x5a if slot == 0 else 0x5b if r.s16(0x73ab8) == 1 else 0x59 if slot == 3 else 0x56
        s.glyph(0x87, 0x71, f, 0x7f3a4)
    def frame(s):                           # shop_Frame 0x10788 (draw part) + status glyph
        s.glyph(0x10, 0x7f, 0x58, 0x7f3a4)
        if s.kind != 3: s.rslots(); s.rdesc()
        else: s.wdesc(); s.wslots()
        s.money(); s.status()
BANKV = {0x8314c: 'CWICON1', 0x83154: 'CWICON2', 0x83150: 'CWICON3', 0x83158: 'CWICON4'}
def tables(r):                              # static shop tables for port/data/shop.json
    W = lambda a, n, st=2: [r.s16(a + i * st) for i in range(n)]
    S = lambda a, n: [(lambda d: d[:d.index(0)].decode('latin1'))(r.p(r.u32(a + i * 4), 600)) for i in range(n)]
    return dict(style=W(0x7a600, 16), widx=W(0x7a61c, 6), ridx=W(0x7a62c, 4), rname_a=W(0x73ec8, 4, 4), rname_b=W(0x73ed8, 4, 4), ricon0=W(0x73ef8, 12, 4), ricon1=W(0x73f68, 12, 4),
                ramt=W(0x73f2c, 16, 4), wname=W(0x73d38, 36), wstat=W(0x73d80, 36), wamt=W(0x73d82, 36), wicon0=W(0x73dc8, 30, 8), wicon1=W(0x73dca, 30, 8),
                wbank=[BANKV.get(r.u32(0x73dcc + k * 8), '') for k in range(30)], wtext0=S(0x73b24, 30), wtext1=S(0x73b9c, 30), rtext0=S(0x73c14, 12), rtext1=S(0x73c44, 12))
def state(r, dac=None):                     # dynamic state for port/shopscr.gd
    v = r.s16; d = r.p(r.u32(0x73abc), 600)
    o = dict(city=v(0x836ca), kind=v(0x73ab4), slot=v(0x7e49e), item=v(0x7e48e), mode=v(0x7e496), price=v(0x7e49c), money=v(0x836d6), dm=v(0x836d0) >> 2, pend=v(0x73ab6), ab8=v(0x73ab8),
             a=v(0x82340), b=v(0x82348), owned=[v(0x81368 + i * 8) for i in range(6)], ammo=[v(0x8136c + i * 8) for i in range(6)], rvals=[v(0x8233c + i * 8) for i in range(4)],
             busy=v(0x7e492), confirm=v(0x7e4a8), old=d[:d.index(0)].decode('latin1'),
             rtype=[v(0x82338 + i * 8) for i in range(4)], run=v(0x7e4a6), k478=v(0x7e478), k47a=v(0x7e47a), kf98=v(0x73f98),   # input logic (ShopScr.step)
             wstock=[[v(0x82360 + i * 8), v(0x82364 + i * 8), v(0x82366 + i * 8)] for i in range(30)], rstock=[[v(0x81308 + i * 8), v(0x8130c + i * 8), v(0x8130e + i * 8)] for i in range(12)],   # price, max, unit
             wvalid=[v(0x73ac0 + i * 2) for i in range(30)], rvalid=[v(0x73afc + i * 2) for i in range(20)])
    if dac and os.path.exists(dac): o['dac'] = open(dac, 'rb').read()[:768].hex()
    return o
if __name__ == '__main__':
    import json
    if sys.argv[1] == 'tables': open(os.path.join(Q, 'port', 'data', 'shop.json'), 'w').write(json.dumps(tables(Mem(sys.argv[2] + '.mem')))); sys.exit()
    if sys.argv[1] == 'state': print(json.dumps(state(Mem(sys.argv[2] + '.mem'), sys.argv[2] + '.dac'))); sys.exit()
    from PIL import Image
    st = sys.argv[2]; sh = Shop(Mem(st + '.mem')); sh.frame(); dac = open(st + '.dac', 'rb').read()[:768]; d = open(st + '.ppm', 'rb').read()[-192000:]
    bad = []; o = Image.new('RGB', (320, 200))
    for i in range(64000):
        c = sh.px[i]
        if tuple(v >> 2 for v in d[i * 3:i * 3 + 3]) != tuple(dac[c * 3:c * 3 + 3]): bad.append(i); o.putpixel((i % 320, i // 320), tuple(d[i * 3:i * 3 + 3]))
    print(st[-8:], 'bad', len(bad))
    rows = {}
    for i in bad: rows.setdefault(i // 3200, []).append(i % 320)
    for k in sorted(rows): print(' y', k * 10, len(rows[k]), min(rows[k]), max(rows[k]))
    if os.environ.get('SHOP_LOG'):
        for l in sh.log: print(' ', l)
    if len(sys.argv) > 3: o.save(sys.argv[3])
