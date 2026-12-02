"""Split build of the static recompile: compiles native/rec/*.c (written by tools/recomp.py) in parallel, only the
units whose text or dependencies changed, then packs them into native/rec/qrec.a.
usage: py -3.13 -I tools/recbuild.py [exe] [dll]    (exe = native/qrec_test.exe, dll = bin/qdos.dll; none = objects only)"""
import os, sys, hashlib, subprocess, time
from concurrent.futures import ThreadPoolExecutor
P = os.path.dirname(os.path.abspath(__file__)); N = os.path.normpath(os.path.join(P, '..', 'native')); R = os.path.join(N, 'rec'); O = os.path.join(R, 'obj')
ZIG = r'C:\Games\Tools\zig\zig.exe'; CF = ['-O2', '-w', '-target', 'x86_64-windows-gnu']
def sha(*paths):
    h = hashlib.sha1(' '.join(CF).encode())
    for p in paths: h.update(open(p, 'rb').read())
    return h.hexdigest()
def stale(u, dep):
    """(unit, key) when the object is missing or was built from other text"""
    deps = [os.path.join(N, 'x86i.c')] + ([os.path.join(N, 'x86k.h')] if u.startswith('s_') else []) + ([os.path.join(R, 'qrec_tab.h')] if u == 't_tab' else [])
    key = sha(os.path.join(R, u + '.c'), *deps); kp = os.path.join(O, u + '.key')
    ok = os.path.exists(os.path.join(O, u + '.o')) and os.path.exists(kp) and open(kp).read() == key
    return None if ok else (u, key)
def cc(job):
    u, key = job
    r = subprocess.run([ZIG, 'cc', '-c'] + CF + [os.path.join(R, u + '.c'), '-o', os.path.join(O, u + '.o')], capture_output=True, text=True, cwd=R)
    if r.returncode == 0: open(os.path.join(O, u + '.key'), 'w').write(key)
    return u, r.returncode, r.stderr[-1500:]
def link(what, objs):
    t = time.time()
    if what == 'exe': cmd = [ZIG, 'cc'] + CF + ['-DQREC_SPLIT', 'qrecn.c'] + objs + ['-o', 'qrec_test.exe']
    else: cmd = [ZIG, 'cc'] + CF + ['-DQREC', '-DQREC_SPLIT', '-shared', 'qdos.c'] + objs + ['-o', os.path.join('..', 'bin', 'qdos.dll')]
    r = subprocess.run(cmd, capture_output=True, text=True, cwd=N)
    print(what, 'rc', r.returncode, 'sec %d' % (time.time() - t), r.stderr[-1500:])
    return r.returncode
def main():
    os.makedirs(O, exist_ok=True); t = time.time()
    units = open(os.path.join(R, 'units.txt')).read().split()
    jobs = [j for j in (stale(u, None) for u in units) if j]
    with ThreadPoolExecutor(int(os.environ.get('REC_JOBS', '12'))) as ex: res = list(ex.map(cc, jobs))
    bad = [(u, e) for u, rc, e in res if rc]
    print('units', len(units), 'compiled', len(jobs), 'failed', len(bad), 'sec %d' % (time.time() - t))
    for u, e in bad[:3]: print(u, e)
    if bad: return 1
    objs = [os.path.join('rec', 'obj', u + '.o') for u in units]
    return max([link(w, objs) for w in sys.argv[1:]] + [0])
if __name__ == '__main__': sys.exit(main())
