extends CanvasLayer
## DOS boot (Q.EXE game_Main 0x364d0, decomp_q.c 26054): intro_GametekLogo 0x3155c, intro_IeLogo 0x315ec, intro_PlayTitle 0x31664.
## Data: tools/bootexport.py -> res://data/boot. Addresses + open parts: port/GAMEPLAY.md (11-27 BOOT).
## Main menu: options_Open 0x30ffc (option.img + optionc.spr cursor glyphs).
## pic_ShowDrakess 0x3137c and pic_ShowWait 0x32710 are in. intro_Play 0x4f740 is in. NOT ported yet: copyprot_Run 0x51b80, savescr_Run (menu row 2 load), snd_Play(5), pic_ShowWait.
signal done
const TICK := 1.0 / 18.2065  # PIT tick (word 0x83584 counts these)
const VS := 1.0 / 70.086  # mode 13h vsync
const FADE := 9  # word 0x79416
var tr: TextureRect; var smat: ShaderMaterial; var snd: AudioStreamPlayer
var pal := PackedByteArray(); var pix := PackedByteArray()  # 768 x 6-bit DAC, 64000 indices
const MENU_Y: Array[int] = [8, 48, 82, 122, 163]  # words at 0x76c68 (options_DrawCursor 0x31128), x = 0x58
var keyhit := false; var fixed := 0.0; var log := false
var k_up := false; var k_dn := false; var k_ok := false  # key bytes 0x81250 (0x48), 0x81258 (0x50), 0x81241 / 0x81224 (space / enter)
var k_esc := false; var k_y := false; var k_n := false  # key bytes 0x81209 (esc), 0x8121d (Y), 0x81239 (N)
var sfx: AudioStreamPlayer
var t_end := false; var skeys := {}; var fcount := 0  # test: --bootkeys=frame:any|up|down|ok,...
func _ready() -> void:
	layer = 100
	var bg := ColorRect.new(); bg.color = Color.BLACK; bg.set_anchors_preset(Control.PRESET_FULL_RECT); add_child(bg)
	tr = TextureRect.new(); tr.set_anchors_preset(Control.PRESET_FULL_RECT); tr.stretch_mode = TextureRect.STRETCH_SCALE; tr.expand_mode = TextureRect.EXPAND_IGNORE_SIZE; tr.texture_filter = CanvasItem.TEXTURE_FILTER_NEAREST
	var sh := Shader.new(); sh.code = "shader_type canvas_item;\nuniform sampler2D idx : filter_nearest;\nuniform sampler2D palt : filter_nearest;\nvoid fragment() { float i = floor(texture(idx, UV).r * 255.0 + 0.5); COLOR = vec4(texture(palt, vec2((i + 0.5) / 256.0, 0.5)).rgb, 1.0); }"
	smat = ShaderMaterial.new(); smat.shader = sh; tr.material = smat; tr.texture = ImageTexture.create_from_image(Image.create(320, 200, false, Image.FORMAT_R8)); add_child(tr)
	snd = AudioStreamPlayer.new(); add_child(snd); sfx = AudioStreamPlayer.new(); add_child(sfx)
	pal.resize(768); pix.resize(64000); push()
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--bootkeys="):
			for kv in a.substr(11).split(","): skeys[int(kv.get_slice(":", 0))] = kv.get_slice(":", 1)
	run()
func _process(_d: float) -> void:
	fcount += 1
	if skeys.has(fcount): key(skeys[fcount])
func key(k: String) -> void:
	keyhit = true
	match k:
		"up": k_up = true
		"down": k_dn = true
		"ok": k_ok = true
		"esc": k_esc = true
		"y": k_y = true
		"n": k_n = true
		"end": keyhit = false; t_end = true  # test only: the title film ends with no key
func _unhandled_input(e: InputEvent) -> void:
	if not e.is_pressed(): return
	if e is InputEventKey:
		match e.keycode:  # typematic repeats count, as the DOS key ISR sets the byte on every make code
			KEY_UP: k_up = true
			KEY_DOWN: k_dn = true
			KEY_SPACE, KEY_ENTER: k_ok = true
			KEY_ESCAPE: k_esc = true
			KEY_Y: k_y = true
			KEY_N: k_n = true
	if (e is InputEventKey or e is InputEventJoypadButton) and not e.is_echo(): keyhit = true
func push() -> void:
	var p8 := PackedByteArray(); p8.resize(768)
	for i in 768: p8[i] = (pal[i] << 2) | (pal[i] >> 4)  # 6-bit DAC -> 8 bit, same as tools/cityexport.py
	smat.set_shader_parameter("idx", ImageTexture.create_from_image(Image.create_from_data(320, 200, false, Image.FORMAT_R8, pix)))
	smat.set_shader_parameter("palt", ImageTexture.create_from_image(Image.create_from_data(256, 1, false, Image.FORMAT_RGB8, p8)))
func wait(sec: float) -> void:
	if fixed > 0.0:  # test runs (--shot): count process frames, no wall clock
		var n := maxi(1, roundi(sec / fixed))
		for i in n: await get_tree().process_frame
	else: await get_tree().create_timer(sec).timeout
## snd_Play 0x52686(5): clicker.voc (sample table 0x7c39c entry 5) on its own voice.
func click() -> void:
	var w := AudioStreamWAV.load_from_file("res://data/boot/clicker.wav")
	if w != null: sfx.stream = w; sfx.play()
	if log: print("BOOT click")
func play(name: String) -> float:
	var w := AudioStreamWAV.load_from_file("res://data/boot/%s.wav" % name)
	if w == null: return 0.0
	snd.stream = w; snd.play(); return w.get_length()
func run() -> void:
	# copyprot_Run 0x51b80 (DOS: first call of game_Main) dropped on purpose (user 11-27); this exe NOPs its check anyway.
	await logo("gametek", "explo1")
	await logo("ieglow", "hypno")
	while await title():
		if await drakess(): await intro()
	await fade()  # pal_Fade(0x82870) before options_Open
	if await menu(false) == 4: get_tree().quit(); return  # row 4: byte 0x83706 = 0, game_Main shuts down
	var w := FileAccess.get_file_as_bytes("res://data/boot/wait.bin")  # row 0 new game: 0x83706 = 3 -> door_Load, pic_ShowWait 0x32710 (wait.img while level_LoadAll runs)
	if w.size() >= 64768: pal = w.slice(0, 768); pix = w.slice(768, 64768); push(); await wait(VS)
	if log: print("BOOT wait")
	done.emit(); queue_free()
## intro_Play 0x4f740(0): intro.fli once (fli_PlayKeys 0x506bf, a key ends the film only), then text scrolled over its last frame.
## Every 4 ticks: restore frame, intro_DrawText 0x4f634 (13 lines, 8 px apart, scroll++), ends 0x6e steps after the text end shows or on a key; pal_Fade.
## UNVERIFIED: film frame delay taken from fli_FramesSound (fli_FramesKeys unread).
func intro() -> void:
	var f := FileAccess.get_file_as_bytes("res://data/boot/intro.fli"); var font := FileAccess.get_file_as_bytes("res://data/boot/font.spr"); var txt := FileAccess.get_file_as_bytes("res://data/boot/intro.txt")
	if f.size() < 128 or font.size() < 3 or txt.is_empty(): print("BOOT no intro data"); return
	pix.fill(0); push(); keyhit = false
	var nf := f.decode_u16(6); var ticks: int = maxi(1, (f.decode_u16(0x10) * 0x12) / 0x3c); var p := 128
	if log: print("BOOT intro film frames ", nf, " ticks ", ticks)
	for fi in nf:
		p = fli_frame(f, p); push()
		await wait(ticks * TICK)
		if keyhit: break
	keyhit = false
	var bg := pix.duplicate(); var tabs := shade_tables()
	var goff := PackedInt32Array(); var o := 1 + 2 * font[0]
	for i in font[0]: goff.append(o); o += font[1 + 2 * i] * font[2 + 2 * i]
	var scroll := 0; var si := 0
	if log: print("BOOT intro text")
	while si <= 0x6e:
		await wait(4.0 * TICK)
		pix = bg.duplicate()
		if intro_text(font, goff, txt, scroll, tabs): si += 1
		scroll += 1; push()
		if keyhit: break
	await fade()
func intro_text(font: PackedByteArray, goff: PackedInt32Array, t: PackedByteArray, scroll: int, tabs: PackedByteArray) -> bool:
	var p := 0; var n := goff.size()
	for i in scroll >> 3:
		while true:
			if p >= t.size() or t[p] == 0: return true
			p += 1
			if t[p - 1] == 10: break
	var y := 10 - (scroll & 7)
	for ln in 13:
		var w := 0; var q := p
		while q < t.size() and t[q] != 10 and t[q] != 0:
			if t[q] > 0x1f and t[q] - 0x20 < n: w += font[1 + 2 * (t[q] - 0x20)]
			q += 1
		var x := 0xa0 - (w >> 1)
		while true:
			if p >= t.size() or t[p] == 0: return true
			var c := t[p]
			if c == 10: break
			if c > 0x1f and c - 0x20 < n: glyph_shade(font, goff[c - 0x20], font[1 + 2 * (c - 0x20)], font[2 + 2 * (c - 0x20)], x, y, tabs); x += font[1 + 2 * (c - 0x20)]
			p += 1
		p += 1; y += 8
	return false
## intro_DrawGlyph 0x4f500: font pixel 0x23 -> screen = shade[k][screen]; rows 6..0x72 only; k by row (3 at the edges .. 0 in the middle).
func glyph_shade(font: PackedByteArray, o: int, w: int, h: int, x: int, y: int, tabs: PackedByteArray) -> void:
	for r in h:
		var iy := y + r
		if iy < 6 or iy > 0x72: continue
		var k := 0
		if iy < 10 or iy > 0x6e: k = 3
		elif iy < 14 or iy > 0x6a: k = 2
		elif iy < 0x12 or iy > 0x66: k = 1
		for c in w:
			if font[o + r * w + c] == 0x23 and x + c >= 0 and x + c < 320:
				var d := iy * 320 + x + c
				pix[d] = tabs[k * 256 + pix[d]]
## 4 tables: index -> cq_NearestColour 0x3c12c(min(rgb + 0x28 - k * 0xb, 0x3f), 10). Tree = cq_AddColour 0x3be80 + cq_InsertNode 0x3bfe0:
## nodes [g, r, b], header node 0 (root = its right link), palette order m, m-1 .. 0, m+1 .. 255 (m = nearest to 0x1f grey, cq_ScanTable 0x3c340).
func shade_tables() -> PackedByteArray:
	const NIL := 257
	var best := 0x200; var m := 0
	for i in 256:
		var a := pal[3 * i] - 0x1f; var b := pal[3 * i + 1] - 0x1f; var c := pal[3 * i + 2] - 0x1f; var d := a * a + b * b + c * c
		if d < best: best = d; m = i
	var col := PackedByteArray(); col.resize(258 * 3); var idx := PackedInt32Array(); idx.resize(258); idx.fill(-1)
	var nl := PackedInt32Array(); nl.resize(258); nl.fill(NIL); var nr := PackedInt32Array(); nr.resize(258); nr.fill(NIL)
	var order := PackedInt32Array()
	for i in range(m, -1, -1): order.append(i)
	for i in range(m + 1, 256): order.append(i)
	for k in 256:
		var node := k + 1; var pi := order[k]
		col[node * 3] = pal[pi * 3 + 1]; col[node * 3 + 1] = pal[pi * 3]; col[node * 3 + 2] = pal[pi * 3 + 2]; idx[node] = pi
		var cur := nr[0]; var par := 0; var ax := -1; var right := true
		while cur != NIL:
			ax = 0 if ax == 2 else ax + 1; par = cur
			if col[node * 3 + ax] < col[cur * 3 + ax]: right = false; cur = nl[cur]
			else: right = true; cur = nr[cur]
		if right: nr[par] = node
		else: nl[par] = node
	var out := PackedByteArray(); out.resize(1024)
	for k in 4:
		var add := 0x28 - k * 0xb
		for i in 256:
			var q: Array[int] = [mini(pal[i * 3 + 1] + add, 0x3f), mini(pal[i * 3] + add, 0x3f), mini(pal[i * 3 + 2] + add, 0x3f)]
			var bd := 0x2e83; var bn := NIL; var st: Array[int] = [-1, 0]
			while st.size() > 0 and bd != 0:
				var cur: int = nr[st.pop_back()]; var ax: int = st.pop_back()
				while cur != NIL and bd != 0:
					ax = 0 if ax == 2 else ax + 1
					var v := col[cur * 3 + ax]
					if q[ax] - 10 < v:
						if v <= q[ax] + 10:
							st.append(ax); st.append(cur)
							var d0 := col[cur * 3] - q[0]; var d1 := col[cur * 3 + 1] - q[1]; var d2 := col[cur * 3 + 2] - q[2]; var d := d0 * d0 + d1 * d1 + d2 * d2
							if d < bd: bd = d; bn = cur
						cur = nl[cur]
					else: cur = nr[cur]
			out[k * 256 + i] = idx[bn] & 0xff
	return out
## pic_ShowDrakess 0x3137c(0): fade, then drakess4, 2, 3, 6 (table 0x76c74, words 0x76c90 = 0, 4): each stays 2 x 19 ticks of word 0x8357e, then pal_Fade.
## Any key: fade and return false (DOS goes back to the title film). UNVERIFIED: 0x8357e taken as the 18.2 Hz PIT tick.
func drakess() -> bool:
	await fade()
	for n: String in ["drakess4", "drakess2", "drakess3", "drakess6"]:
		var d := FileAccess.get_file_as_bytes("res://data/boot/%s.bin" % n)
		if d.size() < 64768: print("BOOT no ", n); continue
		pal = d.slice(0, 768); pix = d.slice(768, 64768); push()
		if log: print("BOOT ", n)
		for i in 38:
			await wait(TICK)
			if keyhit: await fade(); return false
		await fade()
	return true
## options_Open 0x30ffc(resume): rows 0 new, 1 resume, 2 load, 3 save, 4 quit; rows 1 and 3 only when resume != 0 (words 0x7e670..).
## Loop: blit option.img, options_DrawCursor (glyph = row at x 0x58, y MENU_Y[row]), options_Input 0x31180. Returns the chosen row.
func menu(resume: bool) -> int:
	var d := FileAccess.get_file_as_bytes("res://data/boot/option.bin"); var bank := FileAccess.get_file_as_bytes("res://data/boot/optionc.spr")
	if d.size() < 64768 or bank.size() < 11: print("BOOT no option menu data"); return 0
	var en: Array[int] = [1, int(resume), 1, int(resume), 1]; var row := int(resume)
	var img := d.slice(768, 64768); pal = d.slice(0, 768); k_up = false; k_dn = false; k_ok = false
	while true:
		pix = img.duplicate(); glyph(bank, row, 0x58, MENU_Y[row]); push()
		if log: print("BOOT menu row ", row)
		await wait(VS)
		if k_up:
			k_up = false; var r0 := row; row = maxi(row - 1, 0)
			while en[row] != 1: row = maxi(row - 1, 0)
			if row != r0: click()  # options_Input 0x31180: snd_Play(5) only when the row changed
		elif k_dn:
			k_dn = false; var r1 := row; row = mini(row + 1, 4)
			while en[row] != 1: row = mini(row + 1, 4)
			if row != r1: click()
		elif k_ok:  # options_Select 0x31284
			k_ok = false
			match row:
				0: await fade(); return 0
				2:
					await loadscr()  # savescr_Run(1); DOS: a loaded game returns 1 and starts play (save_Load not ported)
					pal = d.slice(0, 768); k_up = false; k_dn = false; k_ok = false
				4: return 4
	return 0
## savescr_Run 0x50efc(1) = load screen (loadscr.img, savefont.spr bank 0, askfont.spr bank 1); load mode handler savescr_Input 0x510f0.
## Slots: bar glyph 0x76 / 0x77 (selected) at x 12, y 0x2d + 23 * i; name (save%d.gam bytes 1..40) at x 0x1e, y 0x2c + 23 * i, glyph = hilite * 59 + ch - 0x20.
## Prompt (savescr_DrawPrompt 0x516d8): blank line 0 at y 0xaa and 0xb4, then lines (1, 2), (3) on confirm, (7, 8) for an empty slot. All glyphs opaque (gfx_GlyphA 0x25e1c).
## NOT ported: save_Load 0x51988 (Y on a saved game only logs), save mode (savescr_Confirm 0x51244).
## UNVERIFIED: missing save file taken as empty slot (DOS reads an unset stack byte); N taken as confirm = 0; kbd_AnyKey needs a new key press.
func loadscr() -> bool:
	var d := FileAccess.get_file_as_bytes("res://data/boot/loadscr.bin"); var b0 := FileAccess.get_file_as_bytes("res://data/boot/savefont.spr")
	var b1 := FileAccess.get_file_as_bytes("res://data/boot/askfont.spr"); var wt := FileAccess.get_file_as_bytes("res://data/boot/savew.bin")
	var msg := FileAccess.get_file_as_bytes("res://data/boot/savemsg.txt").get_string_from_ascii().split(char(10))
	if d.size() < 64768 or b0.size() < 3 or b1.size() < 3 or wt.size() < 384 or msg.size() < 11: print("BOOT no load screen data"); return false
	await fade()
	var names: Array[PackedByteArray] = []; var has: Array[bool] = []
	for i in 5:
		var nm := PackedByteArray(); nm.resize(40); nm.fill(32)
		var f := FileAccess.get_file_as_bytes("user://save%d.gam" % i)
		for j in mini(40, f.size() - 1): nm[j] = f[1 + j] if f[1 + j] >= 32 and f[1 + j] <= 90 else 32
		names.append(nm); has.append(f.size() > 0 and f[0] != 48)
	var sel := 0; var confirm := false; var note := 0; var quit := false; var loaded := false
	pal = d.slice(0, 768); pix = d.slice(768, 64768); k_up = false; k_dn = false; k_ok = false; k_esc = false; k_y = false; k_n = false
	while true:
		for i in 5:
			glyph(b0, 0x77 if i == sel else 0x76, 12, 0x2d + 23 * i, true)
			menu_text(b0, wt, 0, names[i], int(i == sel), 0x1e, 0x2c + 23 * i)
		var a := -1; var c := -1
		if not loaded:
			if note != 0: a = note; c = 8
			elif not confirm: a = 1; c = 2
			else: a = 3
		for r: Array in [[0, 0xaa], [0, 0xb4], [a, 0xaa], [c, 0xb4]]:
			if r[0] < 0 or (r[0] == 0 and r != [0, 0xaa] and r != [0, 0xb4]): continue
			var t: PackedByteArray = msg[r[0]].to_ascii_buffer(); var w := 0
			for ch in t: w += wt.decode_u16(192 + 2 * (ch - 32))
			menu_text(b1, wt, 1, t, 0, (320 - w) / 2, r[1])  # text_CentreX 0x51b0c
		push()
		if log: print("BOOT loadscr sel ", sel, " confirm ", confirm, " note ", note)
		await wait(VS)
		if loaded: print("BOOT save_Load 0x51988 not ported"); await fade(); return false
		if quit: await fade(); return false
		if note != 0:
			if keyhit: note = 0
		elif not confirm:
			if k_ok:
				k_ok = false; click()
				if has[sel]: confirm = true
				else: note = 7; keyhit = false
			if k_esc: k_esc = false; quit = true
			if k_up:
				k_up = false
				if sel > 0: click(); sel -= 1
			if k_dn:
				k_dn = false
				if sel < 4: click(); sel += 1
		else:
			if k_y: k_y = false; click(); loaded = true; confirm = false
			if k_n: k_n = false; click(); confirm = false
	return false
## text_DrawMenu 0x51408: opaque glyphs, x advances by the width word, stops once x > 300.
func menu_text(b: PackedByteArray, wt: PackedByteArray, bank: int, t: PackedByteArray, hi: int, x: int, y: int) -> void:
	for ch in t:
		if ch == 0: return
		glyph(b, hi * 59 + ch - 32, x, y, true)
		x += wt.decode_u16(bank * 192 + 2 * (ch - 32))
		if x > 300: return
## gfx_GlyphB 0x25c2c on a spr_LoadBank 0x3925c bank: glyph g = w x h, stored as 4 planes of (w / 4) x h; 0 = transparent.
func glyph(b: PackedByteArray, g: int, x: int, y: int, opaque := false) -> void:
	var o := 1 + 2 * b[0]
	for i in g: o += b[1 + 2 * i] * b[2 + 2 * i]
	var bw := b[1 + 2 * g] >> 2; var h := b[2 + 2 * g]
	for p in 4:
		for r in h:
			for c in bw:
				if opaque or b[o] != 0: pix[(y + r) * 320 + x + p + 4 * c] = b[o]
				o += 1
## intro_GametekLogo / intro_IeLogo: image, palette, sound to its end (no sound: 0xb4 vsyncs), pal_Fade.
func logo(img: String, voc: String) -> void:
	var d := FileAccess.get_file_as_bytes("res://data/boot/%s.bin" % img)
	if d.size() < 64768: print("BOOT no ", img); return
	pal = d.slice(0, 768); pix = d.slice(768, 64768); push()
	if log: print("BOOT logo ", img)
	var len := play(voc)
	await wait(len if len > 0.0 else 180.0 * VS)
	await fade()
## pal_Fade 0x3b850: each step every DAC byte -= 9 (below 9: -= 1) until all are 0; a step = 2 vsyncs.
func fade() -> void:
	while true:
		var ch := false
		for i in 768:
			var v := pal[i]
			if v >= FADE: pal[i] = v - FADE; ch = true
			elif v > 0: pal[i] = v - 1; ch = true
		if not ch: return
		push(); await wait(2.0 * VS)
## fli_PlaySound 0x5076e(title.fli, qtitle.voc, 4): screen cleared, 4 passes of the file; any key ends it (returns false).
## Frame delay (fli_FramesSound 0x50975): until tick word >= speed * 0x12 / 0x3c.
func title() -> bool:
	var f := FileAccess.get_file_as_bytes("res://data/boot/title.fli")
	if f.size() < 128: print("BOOT no title.fli"); return false
	pix.fill(0); push(); keyhit = false
	play("qtitle")
	for pass_i in 4:
		var nf := f.decode_u16(6); var ticks: int = (f.decode_u16(0x10) * 0x12) / 0x3c; var p := 128
		for fi in nf:
			p = fli_frame(f, p)
			if t_end: t_end = false; snd.stop(); return true
			if keyhit: snd.stop(); return false
			push()
			if log: print("BOOT title pass ", pass_i, " frame ", fi)
			await wait(maxi(1, ticks) * TICK)
	snd.stop()
	return true
## fli_Frame 0x50a25 + fli_Chunk 0x50a8d: 11 colour, 12 LC, 13 black, 15 BRUN, 16 copy.
func fli_frame(f: PackedByteArray, p: int) -> int:
	var end := p + f.decode_u32(p); var nc := f.decode_u16(p + 6); var c := p + 16
	for ci in nc:
		var cs := f.decode_u32(c); var ct := f.decode_u16(c + 4); var q := c + 6
		match ct:
			11:
				var np := f.decode_u16(q); q += 2; var ix := 0
				for k in np:
					ix += f[q]; var cn: int = f[q + 1]; q += 2
					if cn == 0: cn = 256
					for j in cn * 3: pal[ix * 3 + j] = f[q + j] & 63
					q += cn * 3; ix += cn
			12:
				var y := f.decode_u16(q); var nl := f.decode_u16(q + 2); q += 4
				for l in nl:
					var x := (y + l) * 320; var np := f[q]; q += 1
					for k in np:
						x += f[q]; var s: int = f.decode_s8(q + 1); q += 2
						if s >= 0:
							for j in s: pix[x + j] = f[q + j]
							q += s; x += s
						else:
							for j in -s: pix[x + j] = f[q]
							q += 1; x -= s
			13: pix.fill(0)
			15:
				for y in 200:
					var x := y * 320; var xe := x + 320; q += 1
					while x < xe:
						var s: int = f.decode_s8(q); q += 1
						if s >= 0:
							for j in s: pix[x + j] = f[q]
							q += 1; x += s
						else:
							for j in -s: pix[x + j] = f[q + j]
							q -= s; x -= s
			16:
				for j in 64000: pix[j] = f[q + j]
		c += cs
	return end
