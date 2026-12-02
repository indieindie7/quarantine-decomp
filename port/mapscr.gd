class_name MapScr
extends RefCounted
# Fare / map screen (Q.EXE mapscr_Run 0x282a0). Port of tools/mapscr.py class Page (0 px vs VM on t29 map dumps).
# Facts: GAMEPLAY.md "11-28 MAP PAGE LAYOUT FIXED", "MAP SCREEN GEOMETRY + GLYPHS READ", "FARE PANEL 0 PX", "boda_ShowA 0x4b420 READ".
# State dict st (from tools/tas.py one 'mapscr'): sx sy kx[2] ky[2] ox oy bays[[t,x,y]] px py arrow state ans kind fare_on
# tgx tgy money dist fare time sel fromplay text calls boda[frame, bank numbers...] dac(hex, optional).
var px := PackedByteArray()
var pal := PackedByteArray()
var dos := ""
var bank := PackedByteArray()
var banks := {}
var st := {}
var cx := 0
var cy := 0
var e64e := 1
var e64a := 0
var e652 := 0
var tp := -1
var tx := 0
var tx0 := 0
var ty := 0
var tcol := 0
var txt := PackedByteArray()
var ans_over := -99   # -99 = use st.ans
var selv = null   # selected bay {x, y, kind, name} (0x7e618) or null
var box := []   # saved rect under the selection box [x0, y0, rows]

static func unlz(d: PackedByteArray, start: int) -> PackedByteArray:   # rle_PackRow 0x4b198 (an unpack)
	var o := PackedByteArray()
	var i := start
	var n := d.size()
	while i < n:
		var c := d[i]
		i += 1
		for b in 8:
			if i >= n:
				break
			if c & (0x80 >> b):
				var w := d[i] | (d[i + 1] << 8)
				i += 2
				var p := o.size() - (((w & 0x7ff) - 1) & 0x7ff) - 1
				for k in (w >> 11) + 3:
					o.append(o[p + k] if p + k >= 0 else 0)
			else:
				o.append(d[i])
				i += 1
	return o

func sprbank(name: String) -> PackedByteArray:   # .SPR file -> memory bank (u8 n, n x (w, h, u16 offset), frames)
	if banks.has(name):
		return banks[name]
	var d := FileAccess.get_file_as_bytes(dos.path_join(name))
	var n := d[0]
	var o := 1 + 4 * n
	var h := PackedByteArray([n])
	for k in n:
		var w := d[1 + 2 * k]
		var hh := d[2 + 2 * k]
		h.append_array(PackedByteArray([w, hh, o & 255, o >> 8]))
		o += w * hh
	h.append_array(d.slice(1 + 2 * n))
	banks[name] = h
	return h

func _init(dos_dir: String, state: Dictionary) -> void:
	dos = dos_dir
	st = state
	px.resize(640 * 400)
	for k in 4:      # KEMOMAP1..4 = 320x200 quadrants of the 640x400 page
		var d := FileAccess.get_file_as_bytes(dos.path_join("KEMOMAP%d.ZZZ" % (k + 1)))
		if k == 0:
			pal = d.slice(0, 768)
		var q := unlz(d, 768)
		for y in 200:
			var o := ((k >> 1) * 200 + y) * 640 + (k & 1) * 320
			for x in 320:
				px[o + x] = q[y * 320 + x]
	if st.has("dac"):
		pal = String(st.dac).hex_decode()
	bank = sprbank("MAPICONS.SPR")
	txt = String(st.get("text", "")).to_ascii_buffer()
	txt.append(0)

static func moni(dos_dir: String, m: Dictionary) -> PackedByteArray:   # cab monitor portrait bytes, 40x45 at screen 8,0: boda figure at 0,0 greyed by gfx_SaveRect4B (0x4f - min(sum of 6-bit map DAC / 6, 0x1f))
	var b: Array = m.boda
	var dac := String(m.dac).hex_decode()
	var fig := PackedByteArray()
	fig.resize(40 * 45)
	var f := int(b[0])
	for k in range(1, b.size()):
		var d := FileAccess.get_file_as_bytes(dos_dir.path_join("BODA%d.SPR" % int(b[k])))
		var w := d[1 + 2 * f]
		var h := d[2 + 2 * f]
		var o := 1 + 2 * d[0]
		for j in f:
			o += d[1 + 2 * j] * d[2 + 2 * j]
		var w4 := w >> 2
		for pl in 4:
			for row in mini(h, 45):
				for i in w4:
					var x := i * 4 + pl - 8
					var c := d[o + (pl * h + row) * w4 + i]
					if x >= 0 and x < 40 and c != 0:
						fig[row * 40 + x] = c
	for q in fig.size():
		var c := fig[q] * 3
		fig[q] = 0x4f - mini((dac[c] + dac[c + 1] + dac[c + 2]) / 6, 0x1f)
	return fig

static func s16(v: int) -> int:
	v &= 0xffff
	return v - 0x10000 if v & 0x8000 else v

func X(v: int) -> int:
	return s16(v * int(st.kx[0]) / int(st.kx[1]))

func Y(v: int) -> int:
	return s16(v * int(st.ky[0]) / int(st.ky[1]))

func glyph(x: int, y: int, f: int, opaque := false, b: PackedByteArray = bank) -> void:   # gfx_GlyphC 0x25cc1 / gfx_GlyphE 0x25eb2
	var w := b[f * 4 + 1]
	var h := b[f * 4 + 2]
	var o := b[f * 4 + 3] | (b[f * 4 + 4] << 8)
	var w4 := w >> 2
	for pl in 4:
		for row in h:
			for i in w4:
				var c := b[o + (pl * h + row) * w4 + i]
				if c != 0 or opaque:
					var q := (y + row) * 640 + x + i * 4 + pl
					if q >= 0 and q < 256000:
						px[q] = c

func text(t: String, flag := 0) -> void:   # text_DrawSmall 0x438e0
	var x0 := cx
	for ch in t.to_ascii_buffer():
		if ch == 0x23:
			cy += 7
			cx = x0
		else:
			glyph(cx, cy, flag * 0x3b + ch - 0x20)
			cx += 4

func at(x: int, y: int, t: String, flag := 0) -> void:
	cx = x
	cy = y
	text(t, flag)

func copy(sx: int, sy: int, w: int, h: int, dx: int, dy: int) -> void:   # gfx_SaveRect4 0x276e8 + gfx_PutRect4 0x2791c
	sx &= ~3
	dx &= ~3
	w = (w + 3) & ~3
	var t := []
	for j in h:
		t.append(px.slice((sy + j) * 640 + sx, (sy + j) * 640 + sx + w))
	for j in h:
		for i in w:
			px[(dy + j) * 640 + dx + i] = t[j][i]

func bays() -> void:   # bay_DrawAll 0x29ae0
	for b in st.bays:
		if int(b[0]) < 5:
			glyph(X(int(b[1])) + 2, Y(int(b[2])) + 2, int(b[0]) + 0x7f, true)

func info() -> void:   # mapscr_DrawInfo 0x2a41c (new fare branch, slides, timer)
	var ans := int(st.ans) if ans_over == -99 else ans_over
	var state := int(st.state)
	if e64e != 0:
		if e64e == 3:
			e64e = 0
		copy(528, 0, 0x18, 7, 8, 0x13)
		at(8, 0x14, "$%d" % int(st.money), 1)
	if e64e != 0:
		e64a = 0x8c
		copy(516, 0, 0x78, 0x20, 0x140, 4)
		copy(516, 0, 0x78, 0x20, 0x1c0, 0)
		if selv == null and int(st.fromplay) == 0 and int(st.fare_on) == 0:   # 18030-18033
			at(0x140, 5, "CURRENT LOCATION")
		elif state == 2 and ans >= 0:
			if e64e != 2:
				copy(516, 0, 0x78, 0x20, 0x34, 4)
			if ans != 0:
				copy(528, 0, 0x14, 0x1a, 0xbe, 9)
			if e64e != 2 and tp < 0:
				tp = 0
				tx = 0x34
				tx0 = 0x34
				ty = 5
				tcol = 0
			e64a = 0
			if ans != 8:
				var d := int(st.dist)
				at(0x1c0, 5, "%d.%dKM" % [d / 10, d % 10], 1)
				at(0x1c0, 0xc, "$%d" % int(st.fare), 1)
			e652 = 0x18
		elif (int(st.kind) in [5, 0xb] and state != 9) or state in [3, 6, 9, 4]:   # mapscr_DrawInfo decomp_q.c 18092-18198: parcel kinds, arrival 3 / late 6, state 9, state 4
			copy(516, 0, 0x78, 0x20, 0x34, 4)
			if e64e != 2 and tp < 0:
				tp = 0
				tx = 0x34
				tx0 = 0x34
				ty = 5
				tcol = 0
			e64a = 0
		elif int(st.fromplay) == 0:   # 18199-18223 (asm 0x2ac9a-0x2ade7): bay kind name, place name, distance (fsqrt, fmul [0x71a4f], chop)
			var dx := s16((int(selv.x) - int(st.ox) * 0x100) / 512 - int(st.px) / 512)
			var dy := s16((int(selv.y) - int(st.oy) * 0x100) / 512 - int(st.py) / 512)
			var d := s16(int(sqrt(float(dx * dx + dy * dy)) * float(st.dk)))
			at(0x140, 5, String(selv.kind))
			at(0x140, 0xd, String(selv.name))
			at(0x140, 0x15, "RELATIVE DISTANCE: %d.%d" % [d / 100, d % 100])
	if e64e == 2:
		e652 = 0
	if e64a != 0:
		e64a -= 4
		copy(320, 4, 0x8c - e64a, 0x20, e64a, 4)
		if e64a < 0x34:
			e64a = 0
	if e652 != 0 and e64a == 0:
		e652 -= 2
		copy(448, 4, 0x18, 0x18 - e652, 0xf6, e652 + 9)
	if ans != 8 and e652 == 0 and e64a == 0 and state != 4 and (selv != null or int(st.fromplay) != 0):
		var t := int(st.time)
		copy(480, 0, 0x14, 8, 0x1c0, 0x10)
		at(0x1c0, 0x10, "%d:%02d" % [abs(t / 60), abs(t % 60)], 1)
		copy(448, 16, 0x14, 5, 0xf6, 0x19)

func target() -> void:   # mapscr_DrawTarget 0x29da8
	var ax := s16(X(int(st.px)) + int(st.ox))
	var ay := s16(Y(int(st.py)) + int(st.oy))
	glyph(ax, ay, int(st.arrow))
	var bx := ax
	var by := ay
	if selv != null:   # decomp_q.c 17888-17897: sel pos has no table offset
		bx = s16(X(int(selv.x)))
		by = s16(Y(int(selv.y)))
	if e64e != 0:   # 17900-17910: restore the old box rect, save, box glyph 0x87
		if box.size() > 0:
			for j in 0x14:
				for i in 0x14:
					px[(int(box[1]) + j) * 640 + int(box[0]) + i] = box[2][j][i]
		var x0 := (bx - 3) & ~3
		var y0 := by - 3
		var rows := []
		for j in 0x14:
			rows.append(px.slice((y0 + j) * 640 + x0, (y0 + j) * 640 + x0 + 0x14))
		box = [x0, y0, rows]
		glyph(bx - 3, by - 3, 0x87)
	info()
	var state := int(st.state)
	if state != 3 and state != 6 and state != 9 and int(st.fare_on) != 0:
		var k := int(st.kind)
		var x := X(int(st.tgx)) + int(st.ox)
		var y := Y(int(st.tgy)) + int(st.oy)
		glyph(x - 0x10, y, 0x89)
		var dx := 0x44
		var t := "DROPOFF POINT"
		if k == 1 or k == 0xc or k == 5:
			dx = 0x4c
			t = "TARGET LOCATION"
		elif k == 3:
			dx = 0x4c
			t = "GROUP LOCATION"
		elif k == 4:
			dx = 100
			t = "HUMAN TARGET LOCATION"
		at(x - dx, y + 0x10, t)
	e64e = 0

func typechar() -> void:   # text_TypeChar 0x27e18
	if tp < 0:
		return
	var c := txt[tp]
	if c == 0:
		tp = -1
		return
	if c == 0x23 or c == 0x20:
		var n := 0
		var q := tp + 1
		while txt[q] != 0x20 and txt[q] != 0:
			n += 1
			q += 1
		if tcol + n > 0x1c:
			tp += 1
			tcol = 0
			ty += 7
			tx = tx0
		c = txt[tp]
	tcol += 1
	glyph(tx, ty, c - 0x20)
	tx += 4
	tp += 1

func boda(x: int, y: int) -> void:   # boda_ShowA 0x4b420
	var b: Array = st.boda
	for k in range(1, b.size()):
		glyph(x, y, int(b[0]), false, sprbank("BODA%d.SPR" % int(b[k])))

func fare() -> void:   # new-fare screen after st.calls DrawTarget calls
	bays()
	selv = st.get("seli")
	box = []
	if int(st.fromplay) == 0:   # map key mode (mapscr_Run(0)): no figure; slide word st.slide; st.prev = bay selected before (its text stays left of the slide)
		var cur = selv
		var g := 1
		if st.has("hasprev"):
			selv = st.get("prev")
			target()
			while e64a != 0 and g < 99:
				target()
				g += 1
			e64e = 2
		selv = cur
		target()
		while e64a != int(st.slide) and g < 199:
			target()
			g += 1
		for n in int(st.calls) - g:   # state 4 / 3 / 6 / 9 from the map key: text typed one char per loop pass
			typechar()
			target()
		return
	if int(st.state) == 2:
		at(0xbe, 9, "Y", 1)
		text("ES")
		at(0xbe, 0x13, "N", 1)
		text("O")
	if st.has("text0"):   # answered (mapscr_Input 0x295d4: ans 7 YES / 8 NO, 0x7e64e = 1): prompt screen first. ASSUMED fully typed + slid before the answer
		var reply := txt
		txt = String(st.text0).to_ascii_buffer()
		txt.append(0)
		ans_over = 0
		target()
		boda(int(st.sx) + 0xa0 + 0x5a, int(st.sy) + 100 - 0x5a)
		var g := 0
		while (tp >= 0 or e652 != 0) and g < 2000:
			typechar()
			target()
			g += 1
		ans_over = -99
		txt = reply
		e64e = 1
		for n in int(st.calls):
			typechar()
			target()
		return
	target()
	boda(int(st.sx) + 0xa0 + 0x5a, int(st.sy) + 100 - 0x5a)
	var pay := int(st.state) in [3, 6] and int(st.fare) > 0   # mapscr_Run decomp_q.c 17275-17288: a paying pass sets 0x7e64e = 3 (box redrawn over the arrow). ASSUMED: fare 0 at the dump = last paying pass is over
	for n in int(st.calls) - 1:
		typechar()
		if pay:
			e64e = 3
		target()

func frame() -> Image:   # rows 0-159 = page at (scroll x & ~3, scroll y); rows 160-199 = page rows 0-39
	var out := PackedByteArray()
	out.resize(320 * 200 * 4)
	var sx := int(st.sx) & ~3
	var sy := int(st.sy)
	for y in 200:
		var o := (sy + y) * 640 + sx if y < 160 else (y - 160) * 640
		for x in 320:
			var c := px[o + x] * 3
			var q := (y * 320 + x) * 4
			out[q] = (pal[c] << 2) | (pal[c] >> 4)
			out[q + 1] = (pal[c + 1] << 2) | (pal[c + 1] >> 4)
			out[q + 2] = (pal[c + 2] << 2) | (pal[c + 2] >> 4)
			out[q + 3] = 255
	return Image.create_from_data(320, 200, false, Image.FORMAT_RGBA8, out)
