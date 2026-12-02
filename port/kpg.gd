class_name Kpg
# KPG animation player data (pic_LoadShow 0x2b4bc): shop bay enter / exit (BAYS.KPG on bays0001.img, BAYR.KPG on bays0033.img), exit link (BAYLINK / BAYLKREV).
# File: u16 ?, u16 frames; frames - 1 records: u16 size + LZ data (rle_PackRow 0x4b198). Unpacked record = ops over 16000 planar bytes:
# s16 v; v >= 0 skip v; v < 0: n = -v, then n bytes for each of the 4 mode X planes. The DOS game draws each record into ONE of 3 video pages in turn
# (all 3 start as the base picture), so a shown frame keeps pixels from 3 records back: pages = 3 is the DOS look (0 px vs dumps), tools/kpg.py is the reference.
# Timing: each frame stays 60 / speed vsyncs (speed = 3rd argument, 15 at the bay calls = 4 vsyncs at 70 Hz; from the code, not checked against a dump).

static func unlz(d: PackedByteArray) -> PackedByteArray:
	var o := PackedByteArray()
	var i := 0
	var n := d.size()
	while true:
		var c := d[i]
		i += 1
		for b in 8:
			if c & (0x80 >> b):
				var w := d[i] | (d[i + 1] << 8)
				i += 2
				var p := o.size() - ((((w & 0x7ff) - 1) & 0x7ff) + 1)
				for k in (w >> 11) + 3:
					o.append(o[p + k] if p + k >= 0 else 0)
			else:
				o.append(d[i])
				i += 1
			if i >= n:
				return o
	return o

static func frames(path: String, base: PackedByteArray, pages: int = 3) -> Array:   # -> Array of 64000-byte index frames; frame 0 = base
	var d := FileAccess.get_file_as_bytes(path)
	var nf := d.decode_u16(2)
	var pos := 4
	var pg := []
	for k in pages:
		pg.append(base.duplicate())
	var out := [base.duplicate()]
	for f in nf - 1:
		var px: PackedByteArray = pg[f % pages]
		var sz := d.decode_u16(pos)
		var u := unlz(d.slice(pos + 2, pos + 2 + sz))
		pos += 2 + sz
		var i := 0
		var p := 0
		while p < 16000:
			var v := u.decode_s16(i)
			i += 2
			if v < 0:
				var n := -v
				for pl in 4:
					for k in n:
						px[(p + k) * 4 + pl] = u[i + k]
					i += n
				p += n
			else:
				p += v
		pg[f % pages] = px
		out.append(px.duplicate())
	return out
