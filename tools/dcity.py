"""dcity.py [idx]: DOSBox in game -> print the live city (index u16 0x836ca + name by matching the live map with port/data/*.json).
With idx: switch city through the map screen (set key flag 0x8123a, mapscr_Run 0x282a0 opens; write pick u16 0x7e64c; Esc; exit code
at decomp 17452 loads the city). Does not work FROM index 5 (the map key is refused there, decomp 23874). Found + tested 11-24."""
import sys, os, json, struct, time, subprocess
T = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, T)
from dosrd import Reader, DELTA
NAMES = 'CITY JCITY KCITY PCITY SCITY WCITY'.split(); PY = [sys.executable, '-I']
IDX = dict(CITY=0, KCITY=1, PCITY=2, JCITY=3, WCITY=4, SCITY=5)  # live-checked 11-24
def live():
    R = Reader(); base = R.u32(0x830a8) - DELTA; idx = struct.unpack('<H', R.rd(0x836ca, 2))[0]
    for c in NAMES:
        d = json.load(open(os.path.join(T, '..', 'port', 'data', c + '.json'))); W = d['w']; n = W * 4
        try:
            if R.u32(0x8356a) >> 16 == W and struct.unpack('<%dH' % n, R.rd(base + W * 40 * 2, n * 2)) == tuple(d['cells'][W * 40:W * 40 + n]): return idx, c
        except Exception: pass
    return idx, None
if __name__ == '__main__':
    if len(sys.argv) > 1:
        run = lambda *a: subprocess.run(PY + [os.path.join(T, a[0]), *a[1:]], capture_output=True, text=True)
        CALL = 0x294d7 + 0xF000; want = int(sys.argv[1])  # live code = Reader addr + 0xF000
        def mapexit(rel, pick=None, fake=None):
            """Open the map (key flag 0x8123a), set pick / fake city index, Esc: the exit code (decomp 17452) calls CALL when pick != city."""
            if Reader().rd(CALL, 1) != bytes([0xe8]): sys.exit('call site 0x294d7 not as expected')
            run('dosmem.py', 'wr', '%x' % (CALL + 1), struct.pack('<i', rel - (0x294d7 + 5)).hex())
            for t in range(4):
                run('dosmem.py', 'wr', '8123a', '01'); time.sleep(3)
                if struct.unpack('<H', Reader().rd(0x835bc, 2))[0] == 2: break
            else: sys.exit('map screen did not open')
            if pick is not None: run('dosmem.py', 'wr', '7e64c', struct.pack('<H', pick).hex())
            if fake is not None: run('dosmem.py', 'wr', '836ca', struct.pack('<H', fake).hex())
            run('dbox.py', 'key', 'esc'); time.sleep(8)
        # 11-26: city 5 SCITY has no vehicle type list (0x83410 holds 5 cities; row 5 = garbage 32,3,12,512.. -> level_LoadAll crashes DOSBox), so SCITY keeps level_LoadGfx
        if want == 5 and struct.unpack('<i', Reader().rd(CALL + 1, 4))[0] == 0x31a90 - (0x294d7 + 5):  # block already translated with the LoadAll target -> fresh DOSBox
            run('parity.py', 'stop'); run('parity.py', 'start')
        mapexit(0x31bfc if want == 5 else 0x31a90, pick=want)                    # level_LoadAll (11-26; was level_LoadGfx 0x31bfc, which skips enemy_LoadSprites 0x32754 -> vehicle banks of the new city stay NULL, DOS draws them from address 0 = stipple noise, w4138): enemy + weapon sprites, walls, map, city, floor + palette, radar, coll, sky
        # sky: a 2nd live call patch does nothing (DOSBox keeps the already translated code block; tested 11-24), so write the sky buffer
        # itself = what sky_Load 0x31e7c makes: [0x83108] = <pre>SKY.IMG rows 0..99 as 4 planes of 8000 (vga_BlitPartial, every 4th byte)
        import imgdec
        R = Reader(); nm = R.p(struct.unpack('<6I', R.rd(0x76e50, 24))[want], 16).split(bytes(1))[0].decode('latin1').upper()
        px = imgdec.load(os.path.join('C:/Games/QuarantinePlay/game', nm)).tobytes()
        buf = b''.join(px[p:32000:4] for p in range(4)); ad = R.u32(0x83108) - DELTA
        for i in range(0, 32000, 4000): run('dosmem.py', 'wr', '%x' % (ad + i), buf[i:i + 4000].hex())
        if Reader().p(R.u32(0x83108), 32000) != buf: sys.exit('sky write failed')
    print(*live())
