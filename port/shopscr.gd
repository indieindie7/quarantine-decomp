class_name ShopScr
extends RefCounted
# Bay shop screen (Q.EXE shop_EnterBays 0x102a4, shop_Frame 0x10788). Port of tools/shopscr.py class Shop (0 px vs VM on t36 / t37 / t38 dumps).
# Facts: GAMEPLAY.md "11-29 REPAIR SHOP SCREEN 0 px", "11-29 WEAPON SHOP + SLOT MOVES 0 px". Static tables: res://data/shop.json (tools/shopscr.py tables).
# State dict st (tools/shopscr.py state): kind slot item mode price money dm pend ab8 a b owned[6] ammo[6] rvals[4] busy confirm old dac(hex, optional).
var px := PackedByteArray()
var pal := PackedByteArray()
var base_pal := PackedByteArray()
var dos := ""
var banks := {}
var st := {}
var T := {}
const FONTS := ["BFONT1.SPR", "BFONT2.SPR", "BFONT3.SPR", "BFONT4.SPR"]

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
	T = JSON.parse_string(FileAccess.get_file_as_string("res://data/shop.json"))
	var d := FileAccess.get_file_as_bytes("res://data/boot/%s.bin" % ("weapking" if int(st.kind) == 3 else "repairma"))   # shop_EnterWeapKing 0x106c8 / shop_EnterRepairMan 0x10728
	pal = d.slice(0, 768)
	base_pal = pal
	px = d.slice(768, 64768)
	if st.has("dac"):
		pal = String(st.dac).hex_decode()

func glyph(x: int, y: int, f: int, name: String) -> void:   # gfx_GlyphA (opaque)
	var b := sprbank(name)
	var w := b[f * 4 + 1]
	var h := b[f * 4 + 2]
	var o := b[f * 4 + 3] | (b[f * 4 + 4] << 8)
	var w4 := w >> 2
	for pl in 4:
		for row in h:
			for i in w4:
				var q := (y + row) * 320 + x + i * 4 + pl
				if q >= 0 and q < 64000:
					px[q] = b[o + (pl * h + row) * w4 + i]

func digits(v: int, xs: Array, y: int, base: int, name: String) -> void:
	var n := xs.size()
	for i in n:
		glyph(int(xs[i]), y, (v / int(pow(10, n - 1 - i))) % 10 + base, name)

func style(idx: int) -> Array:   # table 0x7a600 = (colour, bank) pairs; index 0x7a61c[idx] weapons / 0x7a62c[idx] repair
	var k := int(T.widx[idx]) if int(st.kind) == 3 else int(T.ridx[idx])
	return [int(T.style[k * 2]) * 0x3b, FONTS[int(T.style[k * 2 + 1])]]

func text(t: String, idx: int, x: int, y: int) -> void:   # text_DrawSmallClip: '#' = next line (+7)
	var s := style(idx)
	var cx := x
	for c in t.to_ascii_buffer():
		if c == 0x23:
			y += 7
			cx = x
		else:
			glyph(cx, y, int(s[0]) + c - 0x20, s[1])
			cx += 4

func digit(i: int) -> void:   # hud_DrawDigit 0x43bc4
	var s := style(i)
	var weap := int(st.kind) == 3
	var v := int(st.ammo[i]) if weap else int(st.rvals[i])
	var y := (i if weap else i + 1) * 10 + 0x34
	glyph(0x45, y, v / 100 % 10 + 0x10 + int(s[0]), s[1])
	glyph(0x49, y, v / 10 % 10 + 0x10 + int(s[0]), s[1])
	glyph(0x4d, y, v % 10 + 0x10 + int(s[0]), s[1])

func price() -> void:   # shop_DrawPrice 0x10b10 (digits; value st.price)
	digits(int(st.price), [0x54, 0x5a, 0x60, 0x66, 0x6c], 0xaa, 0x3b, "BFONT4.SPR")

func counter() -> void:   # hud_DrawCounter 0x43b00
	digits(int(st.pend), [0x1c, 0x22, 0x28], 0xaa, 0x3b, "BFONT4.SPR")

func money() -> void:   # shop_DrawMoney 0x10d48
	digits(int(st.money), [0xae, 0xb4, 0xba, 0xc0, 0xc6], 0x5a, 0x3b, "BFONT4.SPR")
	var dm := int(st.dm)
	var v := dm + (int(st.pend) if int(st.kind) == 1 and int(st.slot) == 0 else 0)
	digits(v % 1000, [0xdd, 0xe1, 0xe5], 0x4e, 0x10, "BFONT1.SPR")
	for i in 13:
		glyph(i * 4 + 0xa4, 0x4e, 0x46, "BFONT4.SPR")
	var part := dm % 8 / 2
	var full := dm >> 3
	for i in full:
		glyph(i * 4 + 0xa4, 0x4e, 0x4a, "BFONT4.SPR")
	if part != 0:
		glyph(full * 4 + 0xa4, 0x4e, 0x46 + part, "BFONT4.SPR")
	var p := int(st.pend)
	if int(st.kind) == 1 and int(st.slot) == 0 and p >= 2:   # pending repair part of the bar (0x10d48 tail)
		if part != 0:
			var s5 := p % 8 / 2
			var s2 := p >> 3
			var g := 0x55
			if part == 1:
				if s2 == 0 and s5 == 1:
					g = 0x50
					p -= 2
				elif s2 == 0 and s5 == 2:
					g = 0x51
					p -= 4
				else:
					g = 0x52
					p -= 6
			elif part == 2:
				if s2 == 0 and s5 == 1:
					g = 0x53
					p -= 2
				else:
					g = 0x54
					p -= 4
			else:
				p -= 2
			glyph(full * 4 + 0xa4, 0x4e, g, "BFONT4.SPR")
			full += 1
		var p2 := p % 8 / 2   # GDScript int division and modulo truncate like C
		var f2 := p / 8
		for i in range(full, full + f2):
			glyph(i * 4 + 0xa4, 0x4e, 0x4f, "BFONT4.SPR")
		if p2 != 0:
			glyph((f2 + full) * 4 + 0xa4, 0x4e, 0x4b + p2, "BFONT4.SPR")

func rslots() -> void:   # shop_RepairDrawSlots 0x111dc
	var a := int(st.a)
	var b := int(st.b)
	if a == 0:
		glyph(0x16, 0x48, 0, "INAMES.SPR")
		glyph(0x44, 0x48, 0x2b, "INAMES.SPR")
	else:
		glyph(0x16, 0x48, int(T.rname_a[a]), "INAMES.SPR")
		glyph(0x44, 0x48, 0xc, "INAMES.SPR")
		digit(1)
	if b == 0:
		glyph(0x16, 0x52, 4, "INAMES.SPR")
	else:
		glyph(0x16, 0x52, int(T.rname_b[b]), "INAMES.SPR")
		glyph(0x44, 0x52, 0x2c, "INAMES.SPR")
		digit(2)
	glyph(0x16, 0x5c, 5, "INAMES.SPR")
	glyph(0x44, 0x5c, 7, "INAMES.SPR")
	digit(3)

func rdesc() -> void:   # shop_RepairDrawDescription 0x11334
	var slot := int(st.slot)
	var it := int(st.item)
	var mode := int(st.mode)
	glyph(0x1f, 0x83, int((T.ricon0 if mode == 0 else T.ricon1)[slot * 3 + it]), "RICONS.SPR")
	price()
	text(String(st.old), slot, 0x83, 0x84)   # text_DrawStatusLine 0x43a2c: old text then the new one
	text(String((T.rtext0 if mode == 0 else T.rtext1)[slot * 3 + it]), slot, 0x83, 0x84)
	if mode == 1:
		if slot == 0:
			glyph(0x2e, 0xaa, 0x45, "BFONT4.SPR")
		else:
			glyph(0x2b, 0xac, int(T.ramt[slot * 4 + it]), "INAMES.SPR")
		counter()

func wslots() -> void:   # shop_WeapDrawSlots 0x108f4
	for i in 6:
		var w := int(st.owned[i])
		var y := i * 10 + 0x34
		glyph(0x16, y, int(T.wname[i * 6 + w]), "INAMES.SPR")
		if w == 0:
			glyph(0x4e, y, 0x2a, "INAMES.SPR")
		else:
			glyph(0x4e, y, int(T.wstat[i * 6 + w]), "INAMES.SPR")
			digit(i)

func wdesc() -> void:   # shop_WeapDrawDescription 0x109ec
	var slot := int(st.slot)
	var it := int(st.item)
	var mode := int(st.mode)
	var k := slot * 5 + it
	glyph(0x1f, 0x83, int((T.wicon0 if mode == 0 else T.wicon1)[k]), String(T.wbank[k]) + ".SPR")
	price()
	text(String(st.old), slot, 0x83, 0x84)
	text(String((T.wtext0 if mode == 0 else T.wtext1)[k]), slot, 0x83, 0x84)
	if mode != 0:
		glyph(0x2b, 0xac, int(T.wamt[slot * 6 + it]), "INAMES.SPR")
		counter()

func status() -> void:   # shop_DrawStatusGlyph 0x11618
	var slot := int(st.slot)
	var f := 0x56
	if int(st.busy) != 0:
		f = 0x5c
	elif int(st.confirm) == 1:
		f = 0x57
	elif int(st.kind) == 3:
		if int(st.ab8) == 1:
			f = 0x5b
		elif int(st.owned[slot]) == int(st.item) + 1:
			f = 0x59
	elif slot == 0:
		f = 0x5a
	elif int(st.ab8) == 1:
		f = 0x5b
	elif slot == 3:
		f = 0x59
	glyph(0x87, 0x71, f, "BFONT4.SPR")

func draw() -> void:   # shop_Frame 0x10788 draw part + shop_DrawStatusGlyph
	glyph(0x10, 0x7f, 0x58, "BFONT4.SPR")
	if int(st.kind) == 3:
		wdesc()
		wslots()
	else:
		rslots()
		rdesc()
	money()
	status()

func palette() -> PackedByteArray:   # highlights = pal_CopyRange 0x3b3c4 (src -> dst); tables 0x73c70 weapon / 0x73ce0 repair (src, dst...); 0 px palette on 57 dumps
	var p := base_pal.duplicate()
	var cp := func(src: int, dst: int) -> void:
		for k in 3:
			p[dst * 3 + k] = p[src * 3 + k]
	for k in 3:
		p[k] = 0
	var weap := int(st.kind) == 3
	for d in [220, 221, 222, 223, 253, 254, 255]:   # shop_WeapUnhighlightAll 0x101c8 / shop_RepairUnhighlightAll 0x10260: colour 0x74
		cp.call(0x74, d)
	for d in range(240, 253 if weap else 244):
		cp.call(0x74, d)
	var slot := int(st.slot)
	if weap:
		var s: int = [192, 208, 232, 1, 128, 144][slot]
		cp.call(s, 240 + slot)
		cp.call(s, 247 + slot)
		cp.call(s, 253)
	else:
		var s: int = [75, 208, 232, 192][slot]
		cp.call(s, 240 + slot)
		cp.call(s, 253)
	if int(st.confirm) == 1:   # box 7
		cp.call(75, 254)
	if int(st.busy) != 0:   # box 9, shop_Frame turns it off when the counter ends
		cp.call(75, 223)
	return p

func frame() -> Image:
	if not st.has("dac"):
		pal = palette()
	var out := PackedByteArray()
	out.resize(320 * 200 * 4)
	for i in 64000:
		var c := px[i] * 3
		var q := i * 4
		out[q] = (pal[c] << 2) | (pal[c] >> 4)
		out[q + 1] = (pal[c + 1] << 2) | (pal[c + 1] >> 4)
		out[q + 2] = (pal[c + 2] << 2) | (pal[c + 2] >> 4)
		out[q + 3] = 255
	return Image.create_from_data(320, 200, false, Image.FORMAT_RGBA8, out)

# ---- entry: shop_EnterBays 0x102a4 start state, no dump needed. Stock (price, max, unit) = GAME.ENC words 5.. (30 weapon x 4, then 12 repair x 4; enc_LoadGame 0x4be1c),
# valid items = BSTOCK.ENC, 50 words per city (30 weapon + 20 repair; shop_LoadStock 0x12058, city = s16 0x836ca).
# pl = player: city money dm owned[6] ammo[6] rvals[4] rtype[4] (+ k478 k47a kf98 key repeat left over from the last visit).
static func enter_state(dos_dir: String, kind: int, pl: Dictionary) -> Dictionary:
	var g := FileAccess.get_file_as_bytes(dos_dir.path_join("GAME.ENC"))
	var b := FileAccess.get_file_as_bytes(dos_dir.path_join("BSTOCK.ENC"))
	var ws := []
	for i in 30:
		ws.append([g.decode_s16(10 + i * 8), g.decode_s16(14 + i * 8), g.decode_s16(16 + i * 8)])
	var rs := []
	for i in 12:
		rs.append([g.decode_s16(250 + i * 8), g.decode_s16(254 + i * 8), g.decode_s16(256 + i * 8)])
	var c := int(pl.city) * 100
	var wv := []
	for i in 30:
		wv.append(b.decode_s16(c + i * 2))
	var rv := []
	for i in 20:
		rv.append(b.decode_s16(c + 60 + i * 2))
	var rvals: Array = pl.rvals.duplicate()
	if int(pl.rtype[1]) != 0:   # slot 1 value back to the max of its owned item (0x82344 = [0x8131c + rtype1 * 8])
		rvals[1] = rs[2 + int(pl.rtype[1])][1]
	var item := 0
	var o0 := int(pl.owned[0])
	if kind == 3 and o0 >= 1 and int(wv[o0 - 1]) != 0:
		item = o0 - 1
	var s := {"city": int(pl.city), "kind": kind, "slot": 0, "item": item, "mode": 0, "price": 0, "money": int(pl.money), "dm": int(pl.dm), "pend": 0, "ab8": 0,
		"a": int(pl.rtype[1]), "b": int(pl.rtype[2]), "owned": pl.owned.duplicate(), "ammo": pl.ammo.duplicate(), "rvals": rvals, "busy": 0, "confirm": 0,
		"old": (" ".repeat(29) + "#").repeat(4) + " ".repeat(30), "rtype": pl.rtype.duplicate(), "run": 1, "k478": int(pl.get("k478", 0)), "k47a": int(pl.get("k47a", 0)), "kf98": int(pl.get("kf98", 0)),
		"wstock": ws, "rstock": rs, "wvalid": wv, "rvalid": rv}
	return s

# ---- input logic (shop_Frame 0x10788 -> shop_HandleInput 0x10800). keys = scancode -> held (DOS key table 0x81208 + scancode); the game clears a key to consume it.
# Extra state: rtype[4] run k478 k47a kf98 wstock[30] rstock[12] (price, max, unit) wvalid[30] rvalid[20]. snd = sound ids played this step. Palette highlights (pal_CopyRange) NOT ported.
var keys := {}
var snd: Array = []

func key(sc: int) -> bool:
	return keys.get(sc, false)

func take(sc: int) -> bool:
	if keys.get(sc, false):
		keys[sc] = false
		return true
	return false

func weap_select(n: int) -> void:   # shop_WeapSelectSlot 0x10010
	snd.append(5)
	st.slot = n
	st.item = int(st.owned[n]) - 1 if int(st.owned[n]) != 0 else 0
	st.mode = 0
	st.pend = 0

func repair_select(n: int) -> void:   # shop_KeyUp 0x11708 repair part / shop_RepairPollFKeys 0x11810 (ab8 = 0 on the F key path is UNVERIFIED: asm leaves bl)
	snd.append(5)
	st.slot = n
	st.item = 0
	st.ab8 = 0
	st.pend = 0

func key_updown() -> void:   # shop_KeyUp 0x11708
	var weap := int(st.kind) == 3
	if take(0x48) and int(st.slot) != 0:
		if weap:
			weap_select(int(st.slot) - 1)
		else:
			repair_select(int(st.slot) - 1)
	if take(0x50):
		if weap:
			if int(st.slot) < 5:
				weap_select(int(st.slot) + 1)
		elif int(st.slot) < 3:
			repair_select(int(st.slot) + 1)

func fkeys(n: int) -> void:   # shop_WeapPollFKeys 0x116c8 (F1..F6) / shop_RepairPollFKeys 0x11810 (F1..F4)
	for i in n:
		if take(0x3b + i):
			if n == 6:
				weap_select(i)
			else:
				repair_select(i)
			return

func confirm_purchase() -> void:   # shop_ConfirmPurchase 0x11cf0
	var weap := int(st.kind) == 3
	var slot := int(st.slot)
	if int(st.ab8) == 1 and int(st.confirm) == 0:
		snd.append(5)
		if int(st.price) != 0:
			st.confirm = 1
		else:
			st.ab8 = 0
			st.mode = 0
	elif int(st.confirm) == 0:
		snd.append(5)
		if weap:
			if int(st.owned[slot]) == int(st.item) + 1:
				st.pend = 0
				st.mode = 1
				st.ab8 = 1
				return
		elif slot == 0 or slot == 3:
			st.mode = 1
			st.pend = 0
			st.ab8 = 1
			return
		if int(st.price) <= int(st.money):
			st.confirm = 1   # shop_ShowConfirm 0x11f4c
	elif int(st.confirm) == 1:
		st.money = int(st.money) - int(st.price)
		snd.append(0xb)
		if weap:
			if int(st.mode) == 0:   # shop_WeapBuy 0x114b0
				st.owned[slot] = int(st.item) + 1
				st.ammo[slot] = int(st.wstock[slot * 5 + int(st.item)][1])
			else:
				st.ammo[slot] = int(st.ammo[slot]) + int(st.pend)
				st.pend = 0
		else:
			snd.append(0xb)
			if slot == 0:
				st.dm = int(st.dm) + int(st.pend)   # 0x836d0 += pend * 4 (dm = 0x836d0 >> 2)
				st.pend = 0
			elif int(st.mode) == 0:   # shop_RepairBuy 0x11504
				st.rtype[slot] = int(st.item) + 1
				st.rvals[slot] = int(st.rstock[slot * 3 + int(st.item)][1])
				st.a = int(st.rtype[1])
				st.b = int(st.rtype[2])
			else:
				st.rvals[slot] = int(st.rvals[slot]) + int(st.pend)
				st.pend = 0
		st.busy = 0x14
		st.confirm = 0
		st.ab8 = 0
		st.mode = 0

func keys_amount() -> void:   # shop_KeysAmount 0x1188c
	var weap := int(st.kind) == 3
	var slot := int(st.slot)
	var pend := int(st.pend)
	var moved := false
	if int(st.k47a) == 0:
		if key(0x4d):
			if weap:
				var w: Array = st.wstock[slot * 5 + int(st.item)]
				var stp := int(w[2]) if slot == 5 else 1
				var mx := int(w[1])
				var tot := pend + stp + int(st.ammo[slot])
				if mx < tot:
					stp -= tot - mx
					tot = int(st.ammo[slot]) + pend + stp
				if tot <= mx:
					var cost := 0
					if slot == 5:
						cost = (pend + stp) / int(w[2]) + (1 if (pend + stp) % int(w[2]) != 0 else 0)
					else:
						cost = int(w[2]) * (pend + stp)
					if cost <= int(st.money):
						moved = true
						pend += stp
			else:
				var r: Array = st.rstock[slot * 3 + int(st.item)]
				var l := pend + 1 + (int(st.dm) if slot == 0 else int(st.rvals[slot]))
				var mx := 100 if slot == 0 else int(r[1])
				var n := pend + (1 if l <= mx else 0)
				if int(r[2]) * n <= int(st.money):
					pend = n
					if l <= mx:
						moved = true
		if key(0x4b):
			if pend > 0:
				moved = true
				pend -= int(st.wstock[25 + int(st.item)][2]) if weap and slot == 5 else 1
			if pend < 0:
				pend = 0
	st.pend = pend
	if not key(0x4b) and not key(0x4d):
		st.k478 = 10
		st.k47a = 0
		st.kf98 = 0
	else:
		st.k47a = int(st.k47a) - 1
		if int(st.k47a) < 1:
			st.k478 = maxi(int(st.k478) - 2, 0)
			st.k47a = st.k478
			if int(st.k478) < 2:
				st.kf98 = int(st.kf98) + 1
				if int(st.kf98) > 2:
					st.kf98 = 0
					if moved:
						snd.append(0x21)
			elif moved:
				snd.append(0x21)

func keys_prevnext() -> void:   # shop_KeysPrevNext 0x11b94 + shop_PrevValidItem 0x11c7c / shop_NextValidItem 0x11c0c
	if int(st.confirm) != 0:
		return
	var v: Array = st.wvalid if int(st.kind) == 3 else st.rvalid
	var base := int(st.slot) * 5
	if take(0x4b):
		var i := int(st.item) - 1
		while i >= 0 and int(v[base + i]) == 0:
			i -= 1
		if i >= 0:
			snd.append(5)
			st.item = i
	if take(0x4d):
		var i := int(st.item) + 1
		while i <= 4 and int(v[base + i]) == 0:
			i += 1
		if i <= 4:
			snd.append(5)
			st.item = i

func calc_price() -> void:   # shop_DrawPrice 0x10b10 value part (the DOS game computes the price while drawing)
	var slot := int(st.slot)
	var pend := int(st.pend)
	if int(st.kind) == 3:
		var w: Array = st.wstock[slot * 5 + int(st.item)]
		if int(st.mode) == 0:
			st.price = int(w[0])
		elif slot == 5:
			st.price = pend / int(w[2]) + (1 if pend % int(w[2]) != 0 else 0)
		else:
			st.price = pend * int(w[2])
	else:
		var r: Array = st.rstock[slot * 3 + int(st.item)]
		if slot == 0:
			st.price = pend * int(st.rstock[0][2])
		elif int(st.mode) == 0:
			st.price = int(r[0])
		else:
			st.price = pend * int(r[2])

func step() -> void:   # one shop_Frame: input (or busy countdown), then the price as the draw computes it
	snd = []
	if int(st.busy) != 0:
		st.busy = int(st.busy) - 1
	else:
		if int(st.confirm) == 0:
			if int(st.kind) == 3:
				fkeys(6)
				if int(st.mode) == 0:
					key_updown()
			else:
				if int(st.mode) == 0:
					key_updown()
				fkeys(4)
		if not key(1):
			if key(0x39) or key(0x1c):
				keys[0x39] = false
				keys[0x1c] = false
				confirm_purchase()
		else:
			keys[1] = false
			if int(st.mode) == 0 and int(st.confirm) == 0:
				st.run = 0
			else:
				st.pend = 0
				st.ab8 = 0
				st.mode = 0
				st.confirm = 0
		if int(st.mode) == 1:
			keys_amount()
		else:
			keys_prevnext()
	if st.has("wstock"):
		calc_price()
