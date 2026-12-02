# tas_scan.py <name>: per dump one line: player x,y, speed, hail xy, pickup flag 0x8368a, fare 0x7940c, mode 0x835bc, hailer ents (obj_Think 0x1ac5c with s16 +0x48 == 3 is not it; hailers = entries whose x,y == hail xy)
import glob, struct, sys
for m in sorted(glob.glob('port/native/vmout/tas_%s/tas_*.mem' % sys.argv[1])):
    b = open(m, 'rb').read(); u = lambda a, f='<I': struct.unpack_from(f, b, a)[0]
    print(m[-8:-4], 'pl', u(0x83230, '<i'), u(0x83234, '<i'), 'spd', u(0x835ca, '<i') >> 16, 'tile', hex(u(0x830c0)), 'hail', u(0x83240, '<i'), u(0x8323c, '<i'), 'pick', u(0x8368a, '<h'), 'fare', u(0x7940c, '<h'), 'mode', u(0x835bc, '<h'), 'who', u(0x8367a, '<h'))
