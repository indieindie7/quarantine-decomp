class_name ShopSeq
extends RefCounted
# Whole bay visit as a per-vsync sequencer (shop_EnterBays 0x102a4): fade out, bays0001 + fade in, BAYS.KPG, fade out, shop (ShopScr, one step per vsync),
# fade out, bays0033 + fade in, BAYR.KPG, fade out. Host: call tick() once per vsync (70.086 Hz), show pix (64000 indices) + pal (768 x 6-bit), feed keys, stop when done.
# Verified parts: GAMEPLAY.md 11-29 "SHOP ..." lines, "SHOP ENTER / EXIT ANIMATION (KPG)", "PALETTE FADE RULES". Fade pass = 2 vsyncs, KPG frame = 4 vsyncs (from code).
# snd = sound ids started this tick (0x11 at each bay picture, shop ids from ShopScr.snd).
const FADE := 9   # word 0x79416
const SS := preload("res://shopscr.gd")   # preloads: class_name lookups fail under godot -s before an editor import
const KP := preload("res://kpg.gd")
var pix := PackedByteArray()
var pal := PackedByteArray()
var keys := {}
var snd: Array = []
var done := false
var shop
var dos := ""
var kind := 0
var pl := {}
var q: Array = []   # queued shows: [pix or null, pal or null, vsyncs, sound id or -1]
var phase := 0
var hold := 0
var vs := 0
var ppal := PackedByteArray()   # palette on screen after everything queued so far

func _init(dos_dir: String, shop_kind: int, player: Dictionary, cur_pix: PackedByteArray, cur_pal: PackedByteArray) -> void:
	dos = dos_dir
	kind = shop_kind
	pl = player
	pix = cur_pix.duplicate()
	pal = cur_pal.duplicate()
	ppal = pal.duplicate()
	fade_out()
	bay("bays0001", "BAYS.KPG")

func fade_out() -> void:   # pal_Fade 0x3b850
	var w := ppal.duplicate()
	while true:
		var ch := false
		for i in 768:
			if w[i] >= FADE:
				w[i] -= FADE
				ch = true
			elif w[i] > 0:
				w[i] -= 1
				ch = true
		if not ch:
			ppal = w
			return
		q.append([null, w.duplicate(), 2, -1])

func fade_in(t: PackedByteArray, p: Variant) -> void:   # pal_Set 0x3b734 (from black)
	var w := PackedByteArray()
	w.resize(768)
	var first := true
	while true:
		var ch := false
		for i in 768:
			var d := (t[i] & 63) - w[i]
			if d > 0:
				w[i] += 1 if d < FADE else FADE
				ch = true
		if not ch:
			if first:
				q.append([p, w.duplicate(), 0, -1])
			ppal = w
			return
		q.append([p if first else null, w.duplicate(), 2, -1])
		first = false

func bay(img: String, kpg: String) -> void:   # floor_LoadImg + pal_Set + snd_Play(0x11) + pic_LoadShow(kpg, speed 15) + pal_Fade
	var b := FileAccess.get_file_as_bytes("res://data/boot/%s.bin" % img)
	var base := b.slice(768, 64768)
	fade_in(b.slice(0, 768), base)
	var fr: Array = KP.frames(dos.path_join(kpg), base, 3)
	q.append([null, null, 4, 0x11])
	for k in range(1, fr.size()):
		q.append([fr[k], null, 4, -1])
	q.append([null, null, 4, -1])
	fade_out()

func tick() -> void:
	snd = []
	vs += 1
	if hold > 0:
		hold -= 1
		return
	while q.size() > 0:
		var e: Array = q.pop_front()
		if e[0] != null:
			pix = e[0]
		if e[1] != null:
			pal = e[1]
		if int(e[3]) >= 0:
			snd.append(int(e[3]))
		if int(e[2]) > 0:
			hold = int(e[2]) - 1
			return
	match phase:
		0:   # shop start: picture drawn under a black palette, then pal_Set
			shop = SS.new(dos, SS.enter_state(dos, kind, pl))
			shop.keys = keys
			shop.calc_price()
			shop.draw()
			fade_in(shop.palette(), shop.px)
			phase = 1
			tick()
		1:   # shop_Frame + shop_DrawStatusGlyph + vsync, while run != 0
			shop.step()
			snd = shop.snd.duplicate()
			shop.draw()
			pix = shop.px
			pal = shop.palette()
			if int(shop.st.run) == 0:
				ppal = pal.duplicate()
				fade_out()
				bay("bays0033", "BAYR.KPG")
				phase = 2
		2:
			done = true
