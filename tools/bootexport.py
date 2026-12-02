"""bootexport.py : DOS boot screens -> port/data/boot (game_Main 0x364d0 order, port/GAMEPLAY.md 11-27).
  <name>.bin = 768 bytes 6-bit DAC palette + 64000 bytes pixel indices (IMG via imgdec.py)
  <name>.wav = VOC block type 1 (8-bit unsigned PCM, rate 1000000 / (256 - sr byte))
  <name>.fli = copy of the DOS file (decoded at run time by port/boot.gd)"""
import os, sys, struct, shutil, wave
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import imgdec
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
G = os.path.join(R, 'dos', 'Quarantine'); O = os.path.join(R, 'port', 'data', 'boot')
IMGS = ['GAMETEK', 'IEGLOW', 'OPTION', 'WAIT', 'TITLE', 'COPY', 'DRAKESS2', 'DRAKESS3', 'DRAKESS4', 'DRAKESS6', 'QCREDIT2', 'LOADSCR', 'SAVESCR', 'REPAIRMA', 'WEAPKING', 'BAYS0001', 'BAYS0033']
VOCS = ['EXPLO1', 'HYPNO', 'QTITLE', 'CLICKER']  # clicker.voc = sample 5 of table 0x7c39c (snd_Play 0x52686)
FLIS = ['TITLE', 'INTRO', 'END']
SPRS = ['OPTIONC', 'FONT', 'SAVEFONT', 'ASKFONT']
TEXTS = [('intro', 0x7b1b8), ('ending', 0x7b9ad)]  # intro_Play 0x4f740 text, 0-terminated, in ghidra/bin/q.bin (file off = addr - 0x10000)
def voc(path, out):
    d = open(path, 'rb').read(); p = struct.unpack_from('<H', d, 20)[0]; pcm = b''; rate = 11111
    while p < len(d) and d[p] != 0:
        t = d[p]; n = d[p + 1] | d[p + 2] << 8 | d[p + 3] << 16; b = d[p + 4:p + 4 + n]
        if t == 1: assert b[1] == 0, 'codec %d' % b[1]; rate = 1000000 // (256 - b[0]); pcm += b[2:]
        elif t == 2: pcm += b
        p += 4 + n
    w = wave.open(out, 'wb'); w.setnchannels(1); w.setsampwidth(1); w.setframerate(rate); w.writeframes(pcm); w.close()
    return rate, len(pcm)
if __name__ == '__main__':
    os.makedirs(O, exist_ok=True)
    for n in IMGS:
        im = imgdec.load(os.path.join(G, n + '.IMG')); pal = bytes(v >> 2 for v in im.getpalette()[:768]).ljust(768, b'\0'); px = im.tobytes()
        if im.size != (320, 200): print(n, 'size', im.size, 'SKIPPED'); continue
        open(os.path.join(O, n.lower() + '.bin'), 'wb').write(pal + px)
    for n in VOCS: print(n, voc(os.path.join(G, n + '.VOC'), os.path.join(O, n.lower() + '.wav')))
    for n in FLIS: shutil.copyfile(os.path.join(G, n + '.FLI'), os.path.join(O, n.lower() + '.fli'))
    for n in SPRS: shutil.copyfile(os.path.join(G, n + '.SPR'), os.path.join(O, n.lower() + '.spr'))  # raw: u8 n, n x (w, h), frames (4 planes of w/4 x h)
    q = open(os.path.join(R, 'ghidra', 'bin', 'q.bin'), 'rb').read()
    for n, a in TEXTS: open(os.path.join(O, n + '.txt'), 'wb').write(q[a - 0x10000:q.index(bytes(1), a - 0x10000) + 1])
    open(os.path.join(O, 'savew.bin'), 'wb').write(q[0x6bd30 + 0x40:0x6bd30 + 0x100] + q[0x6bda8 + 0x40:0x6bda8 + 0x100])  # text_DrawMenu 0x51408 widths: 2 banks x 96 words, chars 0x20..0x7f (0x7bd30 + bank * 0x78 + ch * 2)
    open(os.path.join(O, 'savemsg.txt'), 'wb').write(bytes([10]).join(q[a - 0x10000:q.index(bytes(1), a - 0x10000)] for a in struct.unpack_from('<22I', q, 0x6bd18)))  # 22 prompt strings, pointer table 0x7bd18
    print('cq limit 0x3be60 =', struct.unpack_from('<i', q, 0x2be60)[0])
    print('boot export ->', O, len(os.listdir(O)), 'files')
