"""cityprep.py <CITY> [--stop]: new-city preflight in ONE call (skill quarantine-parity "New city"; built 11-25 after PCITY cost 3 fixes for missing per-city data).
Live DOSBox at <CITY> -> port/data/<CITY>_shade.bin (16x256, ptr u32 0x83890), <CITY>_ent_lut.bin (9 x 4096: ptrs 0x82750 + 4i x8, then 0x83890),
<CITY>_bsp.json (bspdump.py), re-export (cityexport.py), then prints fog bytes 0x83701/2/5, sprite shade divisor (s16 0x79418 = DAT_00079416 >> 16, port assumes 110),
object bank ptrs 0x7f360[0..9] + 0x7f384, and which files changed. Prints WARN lines for anything the port hard-codes that differs."""
import sys, os, json, struct, subprocess, hashlib
T = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(T); sys.path.insert(0, T)
def h(p): return hashlib.md5(open(p, 'rb').read()).hexdigest()[:8] if os.path.exists(p) else 'none'
def main(city, stop):
    import pp
    R, base, d = pp.dos_up(city); D = os.path.join(ROOT, 'port', 'data'); u32 = lambda a: struct.unpack('<I', R.rd(a, 4))[0]
    files = [os.path.join(D, city + s) for s in ('_shade.bin', '_ent_lut.bin', '_bsp.json', '_shade.png', '.json')]; before = [h(f) for f in files]
    sp = u32(0x83890); open(files[0], 'wb').write(R.p(sp, 4096))
    open(files[1], 'wb').write(b''.join(R.p(p, 4096) for p in [u32(0x82750 + 4 * i) for i in range(8)] + [sp]))
    fog = [R.rd(a, 1)[0] for a in (0x83701, 0x83702, 0x83705)]; div = struct.unpack('<h', R.rd(0x79418, 2))[0]
    json.dump({'rgb6': fog, 'idx': R.rd(0x83703, 1)[0], 'aflag': [list(R.rd(0x7f3a8 + (0xff - k) * 14, 12)) for k in range(30)]}, open(os.path.join(D, city + '_fog.json'), 'w'))  # sky rows 100+ fill (cityexport fogfill); aflag[k] = the 12 bytes DOS reads as wall flags for animated wall k (file byte 0xff-k indexes PAST table 0x7f3a8, decomp_q.c 40733 / 40925) -> cityexport wf2
    banks = [u32(0x7f360 + 4 * i) for i in range(10)]; one = u32(0x7f384)
    for cmd in (['bspdump.py', city], ['cityexport.py', os.path.join(ROOT, 'dos', 'Quarantine'), D]):
        r = subprocess.run([sys.executable, '-I', os.path.join(T, cmd[0]), *cmd[1:]], capture_output=True, text=True, cwd=ROOT)
        print(cmd[0], (r.stdout + r.stderr).strip().splitlines()[-1][:160] if (r.stdout + r.stderr).strip() else 'no output', 'rc', r.returncode)
    print(city, 'fog rgb6', fog, 'shade divisor', div, 'bank table', ['%x' % b for b in banks], 'single bank %x' % one)
    print('changed:', [os.path.basename(f) for f, b in zip(files, before) if h(f) != b] or 'nothing')
    if div != 110: print('WARN shade divisor', div, '!= 110 (sprite.gdshader shaded() hard-codes 110)')
    if len(set(banks)) > 2 and city != 'PCITY': print('WARN per-object bank table in use (port handles it for PCITY only: cityexport "sprbank")')
    if stop: subprocess.run([sys.executable, '-I', os.path.join(T, 'parity.py'), 'stop'], capture_output=True)
if __name__ == '__main__':
    a = [x for x in sys.argv[1:] if x != '--stop']
    if not a: print(__doc__); sys.exit(0)
    main(a[0], '--stop' in sys.argv)
