"""KPG animation (pic_LoadShow 0x2b4bc): py -3.13 -I tools/kpg.py info <file.kpg>
   py -3.13 -I tools/kpg.py cmp <file.kpg> <base .bin (768 pal + 64000 px)> <dump stem> [more]   -> best frame + bad px per dump (ppm vs frame through the dump dac)
Format: u16 ?, u16 frames; then frames - 1 records: u16 size, LZ data (rle_PackRow 0x4b198: control byte, MSB first; 0 = literal, 1 = u16 w: copy (w >> 11) + 3 bytes from
((w & 0x7ff) - 1 & 0x7ff) + 1 back). Unpacked = ops until 16000 planar bytes: s16 v; v >= 0: skip v; v < 0: n = -v, then n bytes for each of the 4 mode X planes (pixel = offset * 4 + plane).
Frame 0 = the picture already in the buffer. Each frame is shown for 60 / speed vsync pairs (speed = 3rd argument, clamp 1..60)."""
import sys, struct


def unlz(d):
    o = bytearray(); i = 0; n = len(d)
    while True:
        c = d[i]; i += 1
        for b in range(8):
            if c & (0x80 >> b):
                w = d[i] | d[i + 1] << 8; i += 2
                p = len(o) - (((w & 0x7ff) - 1 & 0x7ff) + 1)
                for k in range((w >> 11) + 3): o.append(o[p + k] if p + k >= 0 else 0)
            else:
                o.append(d[i]); i += 1
            if i >= n: return bytes(o)


def frames(path, base, pages=1):
    """yield 64000-byte frames (frame 0 = base)"""
    d = open(path, 'rb').read(); h, nf = struct.unpack_from('<HH', d, 0); pos = 4; pg = [bytearray(base) for k in range(pages)]; yield bytes(base)
    for f in range(nf - 1):
        px = pg[f % pages]; sz = struct.unpack_from('<H', d, pos)[0]; u = unlz(d[pos + 2:pos + 2 + sz]); pos += 2 + sz; i = 0; p = 0
        while p < 16000:
            v = struct.unpack_from('<h', u, i)[0]; i += 2
            if v < 0:
                n = -v
                for pl in range(4):
                    px[p * 4 + pl:(p + n) * 4 + pl:4] = u[i:i + n]; i += n
                p += n
            else: p += v
        yield bytes(px)


if __name__ == '__main__':
    if sys.argv[1] == 'info':
        d = open(sys.argv[2], 'rb').read(); print('head', struct.unpack_from('<HH', d, 0), 'bytes', len(d)); pos = 4; k = 0
        while pos < len(d): pos += 2 + struct.unpack_from('<H', d, pos)[0]; k += 1
        print('records', k, 'end', pos)
    else:
        b = open(sys.argv[3], 'rb').read(); import os; fr = list(frames(sys.argv[2], b[768:64768], int(os.environ.get('KPG_PAGES', '1')))); print('frames', len(fr))
        for st in sys.argv[4:]:
            dac = open(st + '.dac', 'rb').read()[:768]; d = bytes(x >> 2 for x in open(st + '.ppm', 'rb').read()[-192000:]); best = None
            tab = [bytes(dac[i * 3 + c] & 63 for i in range(256)) for c in range(3)]; ch = [d[c::3] for c in range(3)]
            for k, f in enumerate(fr):
                t = [f.translate(tab[c]) for c in range(3)]
                bad = 0 if t == ch else sum(1 for i in range(64000) if t[0][i] != ch[0][i] or t[1][i] != ch[1][i] or t[2][i] != ch[2][i])
                if best is None or bad < best[1]: best = (k, bad)
                if bad == 0: break
            print(st[-8:], 'frame', best[0], 'bad', best[1], 'dac==base', dac == b[:768], 'dac0', dac[3:6].hex())
