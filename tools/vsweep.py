"""VM / GPU mode gate (11-30): the 6 cities in parallel, GPU frame vs the translated game's own DOS frame every <step> frames.
  py -3.13 -I tools/vsweep.py [step=25] [frames=1500] [cities=0,1,2,3,4,5] [poke=525] [xpoke=<frame>:<hexaddr>:<size>:<value>,...] [keys=ctrl] [out=<dir>]
keys = key script port/native/vmout/gd_keys_<keys>.txt (ctrl, fire, view, drive_3b, ...).
One summary line: compares, bad frames, px, then the worst frames. Exit 1 when a frame differs or a city gave no compare.
Bad frames are saved by main.gd as <out>/c<city>/sw_<f>.png + sw_<f>_dos.png. ~1 min at step 25; use before the slow `pp.py gate`
for changes that touch only vmg_* code.
poke = frame the city word 0x836ca is set: 500-550 only (before: new game resets it; 570+: the car banks of city 0 are already loaded -> NULL banks,
DOS draws garbage sprites, false diffs; found 11-30 on JCITY f1450)."""
import sys, os, re, subprocess, tempfile
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); PORT = os.path.join(ROOT, 'port')
GODOT = os.environ.get('GODOT', r'C:\Games\Tools\godot\Godot_v4.7.2-stable_win64_console.exe')
def opts(argv):
    o = {'step': '25', 'frames': '1500', 'cities': '0,1,2,3,4,5', 'poke': '525', 'keys': 'ctrl', 'xpoke': '', 'out': os.path.join(tempfile.gettempdir(), 'vsweep')}
    pos = [a for a in argv if '=' not in a]
    o.update(dict(a.split('=', 1) for a in argv if '=' in a)); o.update(zip(('step', 'frames'), pos))
    return o
def start(c, o, keys):
    d = os.path.join(o['out'], 'c' + c); os.makedirs(d, exist_ok=True)
    for f in os.listdir(d):
        if f.startswith('sw_'): os.remove(os.path.join(d, f))
    cmd = [GODOT, '--path', '.', '--', '--vmgpu', '--nofps', '--bg', '--frames=' + o['frames'], '--vmsweep=' + o['step'],
           '--vmpoke=' + o['poke'] + ':836ca:2:' + c + (',' + o['xpoke'] if o['xpoke'] else ''), '--vmkeys=' + keys, '--shot=' + os.path.join(d, 'swp.png').replace('\\', '/')] + os.environ.get('VSW_ARGS', '').split()  # TEST VSW_ARGS='--idv' etc: extra game args
    log = open(os.path.join(d, 'run.log'), 'w')
    return subprocess.Popen(cmd, cwd=PORT, stdout=log, stderr=subprocess.STDOUT, env=dict(os.environ, QVM_WPN='1,2,1,1,1'), creationflags=0x08000000), log, d
def rows(c, d):
    t = open(os.path.join(d, 'run.log'), errors='replace').read()
    return [(int(px), c, int(f)) for f, px in re.findall(r'SWEEP f(\d+) px (\d+)', t)]
def main(argv):
    o = opts(argv); keys = open(os.path.join(PORT, 'native', 'vmout', 'gd_keys_%s.txt' % o['keys'])).read().strip()
    jobs = [(c, start(c, o, keys)) for c in o['cities'].split(',')]; res = []; dead = []
    for c, (p, log, d) in jobs:
        p.wait(); log.close(); r = rows(c, d); res += r
        if not r: dead.append(c)
    return report(o, res, dead)
def report(o, res, dead):
    bad = sorted((r for r in res if r[0]), reverse=True)
    miss = ' | NO COMPARE city ' + ','.join(dead) if dead else ''
    worst = ''.join(' | c%s f%d %d' % (c, f, px) for px, c, f in bad[:8])
    print('vsweep step %s frames %s: compares %d bad %d px %d%s%s | %s' % (o['step'], o['frames'], len(res), len(bad), sum(r[0] for r in bad), miss, worst, o['out']))
    return 1 if bad or dead else 0
if __name__ == '__main__': sys.exit(main(sys.argv[1:]))
