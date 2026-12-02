"""entexport.py: entity sprite banks (dos/Quarantine/*.SPR: u8 n, n x (w,h), row-major 8bpp) -> port/data/ents_idx.png (L, 1024 wide shelf atlas) + ents_atlas.json {FILE: [[x,y,w,h],..]}."""
import os, json
from PIL import Image
D = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'); G = os.path.join(D, 'dos', 'Quarantine'); O = os.path.join(D, 'port', 'data')
F = ['EXPLO', 'SHAD8DK', 'FIRE', 'ETRACERS', 'PUMTFR1', 'CYCTSPR', 'CYCTWIN', 'CAB1SPR', 'COMPSPR', 'PEDH1', 'PEDH2', 'PEDH3', 'PEDH4', 'CITYOBJ', 'CITYGUN', 'FALCSPR', 'BLAMMOG', 'EMINES', '4X4SPR1', 'BTANKER1', 'BTANKER2', 'CUBVSPR1', 'CUBVSPR2', 'JITNSPR', 'MONSTSPR', 'NOMTSPR', 'RMBKSPR', 'YZBKSPR', 'EMISSILE', 'EPLASMA', 'MFLASH', 'EFFECTS', 'TARGSPR1', 'TARGSPR2', 'BOSSGUY1', 'BOSSGUY2', 'MAKOCAM', 'OFF2', 'SPINSPR1', 'SPINSPR2', 'BLIMSPR1', 'BLIMSPR2', 'CHOPSPR1', 'PEDK1', 'PEDK2', 'PEDK3', 'PEDL1', 'PEDL2', 'PEDL3', 'HOVRSET', 'SLUMLORD', 'CANNON1', 'CANNON4', 'PLASMA1', 'PLASMA2', 'PLASMA3', 'PLASMA4', 'MISSILE1', 'MISSILE2', 'MISSILE3', 'MINE1', 'MINE2', 'MINE3', 'MINE4', 'GUN1', 'MINEWALK', 'SPIKE', 'UZISPR', 'DAMAGE']  # 11-28: player shot banks (weapon table 0x774b8, dest 0x7f4e8 / 0x7f4ec), appended last so older atlas places stay  # 11-26: all 30 vehicle banks of table 0x77000  # new names: entdump.py finds them by header match
at = Image.new('L', (1024, 4096)); x = y = rowh = 0; J = {}
for f in F:
    p = os.path.join(G, f + '.SPR')
    if not os.path.exists(p): print('missing', f); continue
    b = open(p, 'rb').read(); n = b[0]; o = 1 + n * 2; J[f] = []
    for i in range(n):
        w, h = b[1 + i * 2], b[2 + i * 2]
        if x + w > 1024: x = 0; y += rowh; rowh = 0
        if w and h: at.paste(Image.frombytes('L', (w, h), b[o:o + w * h]), (x, y))
        J[f].append([x, y, w, h]); o += w * h; x += w; rowh = max(rowh, h)
    assert o == len(b), (f, o, len(b))
H = y + rowh; at.crop((0, 0, 1024, 1024 if H <= 1024 else (2048 if H <= 2048 else 4096))).save(os.path.join(O, 'ents_idx.png')); json.dump(J, open(os.path.join(O, 'ents_atlas.json'), 'w')); print('ok height', H, {k: len(v) for k, v in J.items()})
