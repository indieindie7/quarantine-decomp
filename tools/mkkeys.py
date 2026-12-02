"""Seeded random key file for vsweep: py -3.13 -I tools/mkkeys.py <name> <seed> [wide]
Writes port/native/vmout/gd_keys_<name>.txt = long2's boot part (events before frame 2400) + random keys to f23800.
wide adds esc, tab, enter, P, M, alt, shift, 6-0, F4-F10 to the long2 set (arrows, ctrl, space, 1-5, F1-F3)."""
import random, sys, os
V = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'port', 'native', 'vmout')
BASE = ['48'] * 6 + ['50'] * 3 + ['4b'] * 4 + ['4d'] * 4 + ['39'] * 8 + ['1d'] * 4 + ['02', '03', '04', '05', '06', '3b', '3c', '3d']
WIDE = ['01', '0f', '1c', '19', '32', '38', '2a', '07', '08', '09', '0a', '0b', '3e', '3f', '40', '41', '42', '43', '44']
def main(a):
    r = random.Random(int(a[1])); keys = BASE + (WIDE if 'wide' in a[2:] else [])
    boot = [e for e in open(os.path.join(V, 'gd_keys_long2.txt')).read().strip().split(',') if int(e.split(':')[0]) < 2400]
    f = 2400; ev = []
    while f < 23800:
        ev.append('%d:%s' % (f, r.choice(keys))); f += r.choice([20, 30, 40, 50, 60, 70, 90, 120])
    open(os.path.join(V, 'gd_keys_%s.txt' % a[0]), 'w').write(','.join(boot + ev))
    print(a[0], len(ev), 'events')
main(sys.argv[1:])
