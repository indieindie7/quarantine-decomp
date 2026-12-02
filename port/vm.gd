extends Node
## The DOS game itself (Q.EXE image, game_Main 0x364d0) in the x86 interpreter inside qdos.dll (native/qvm.c): boot, logos, menus, play.
## qdos ops (qgame.c qg_op): 21 = game folder, 20 = load image, 22 = run N ms + keys -> 320x200 RGBA + state.
## Tests: shot = png path, frames = N, keys = [[frame, scancode], ...] (each held 6 frames), fixed 16 ms per frame.
var qdos: Object = null
var shot := ""; var frames := 0; var keys: Array = []; var seq := ""
var img: Image; var tex: ImageTexture; var tr: TextureRect; var n := 0; var ok := false; var ev := PackedInt32Array()
const SC := {KEY_ESCAPE: 1, KEY_1: 2, KEY_2: 3, KEY_3: 4, KEY_4: 5, KEY_5: 6, KEY_6: 7, KEY_7: 8, KEY_8: 9, KEY_9: 10, KEY_0: 11, KEY_MINUS: 12, KEY_EQUAL: 13, KEY_BACKSPACE: 14, KEY_TAB: 15,
	KEY_Q: 16, KEY_W: 17, KEY_E: 18, KEY_R: 19, KEY_T: 20, KEY_Y: 21, KEY_U: 22, KEY_I: 23, KEY_O: 24, KEY_P: 25, KEY_BRACKETLEFT: 26, KEY_BRACKETRIGHT: 27, KEY_ENTER: 28, KEY_KP_ENTER: 28, KEY_CTRL: 29,
	KEY_A: 30, KEY_S: 31, KEY_D: 32, KEY_F: 33, KEY_G: 34, KEY_H: 35, KEY_J: 36, KEY_K: 37, KEY_L: 38, KEY_SEMICOLON: 39, KEY_APOSTROPHE: 40, KEY_QUOTELEFT: 41, KEY_SHIFT: 42, KEY_BACKSLASH: 43,
	KEY_Z: 44, KEY_X: 45, KEY_C: 46, KEY_V: 47, KEY_B: 48, KEY_N: 49, KEY_M: 50, KEY_COMMA: 51, KEY_PERIOD: 52, KEY_SLASH: 53, KEY_KP_MULTIPLY: 55, KEY_ALT: 56, KEY_SPACE: 57, KEY_CAPSLOCK: 58,
	KEY_F1: 59, KEY_F2: 60, KEY_F3: 61, KEY_F4: 62, KEY_F5: 63, KEY_F6: 64, KEY_F7: 65, KEY_F8: 66, KEY_F9: 67, KEY_F10: 68,
	KEY_HOME: 71, KEY_UP: 72, KEY_PAGEUP: 73, KEY_KP_SUBTRACT: 74, KEY_LEFT: 75, KEY_KP_5: 76, KEY_RIGHT: 77, KEY_KP_ADD: 78, KEY_END: 79, KEY_DOWN: 80, KEY_PAGEDOWN: 81, KEY_INSERT: 82, KEY_DELETE: 83,
	KEY_KP_7: 71, KEY_KP_8: 72, KEY_KP_9: 73, KEY_KP_4: 75, KEY_KP_6: 77, KEY_KP_1: 79, KEY_KP_2: 80, KEY_KP_3: 81, KEY_KP_0: 82, KEY_KP_PERIOD: 83}

func op(o: int, a: int, d: PackedInt32Array) -> PackedInt32Array:
	return qdos.call("order", PackedInt32Array(), d, PackedInt32Array([o, a, 0, -3, d.size(), 0, 0]))

func _ready() -> void:
	var root := ProjectSettings.globalize_path("res://")
	var b := FileAccess.get_file_as_bytes(root.path_join("../ghidra/bin/q.bin")); var nb := b.size()
	var dir := root.path_join("../dos/Quarantine").simplify_path()
	if qdos == null or nb == 0: push_error("VM: no qdos.dll or no q.bin"); return
	while b.size() & 3: b.append(0)
	var dc := PackedInt32Array(); for ch in dir.to_utf8_buffer(): dc.append(ch)
	op(21, 0, dc); var r := op(20, nb, b.to_int32_array()); ok = r.size() > 0
	print("VM load ", nb, " dir ", dir, " r ", r)
	var cl := CanvasLayer.new(); cl.layer = 50; add_child(cl)
	var bg := ColorRect.new(); bg.color = Color.BLACK; bg.set_anchors_preset(Control.PRESET_FULL_RECT); cl.add_child(bg)
	img = Image.create(320, 200, false, Image.FORMAT_RGBA8); tex = ImageTexture.create_from_image(img)
	tr = TextureRect.new(); tr.texture = tex; tr.texture_filter = CanvasItem.TEXTURE_FILTER_NEAREST; tr.stretch_mode = TextureRect.STRETCH_SCALE; tr.expand_mode = TextureRect.EXPAND_IGNORE_SIZE; cl.add_child(tr)
	if shot == "": cl.add_child(load("res://view/fps_graph.gd").new())

func _input(e: InputEvent) -> void:
	if e is InputEventKey and not e.echo and SC.has(e.physical_keycode): ev.append(SC[e.physical_keycode]); ev.append(1 if e.pressed else 0)

func _process(dt: float) -> void:
	if not ok: return
	n += 1
	for k in keys:
		if int(k[0]) == n: ev.append(int(k[1])); ev.append(1)
		if int(k[0]) + 6 == n: ev.append(int(k[1])); ev.append(0)
	var o := op(22, 16 if shot != "" else clampi(int(round(dt * 1000.0)), 1, 100), ev); ev = PackedInt32Array()
	if o.size() < 64005: return
	img.set_data(320, 200, false, Image.FORMAT_RGBA8, o.slice(0, 64000).to_byte_array()); tex.update(img)
	var vs := Vector2(get_viewport().get_visible_rect().size); var h := minf(vs.y, vs.x * 0.75); tr.size = Vector2(h / 0.75, h); tr.position = (vs - tr.size) * 0.5  # 320x200 on a 4:3 screen
	if o[64000] != 0 and shot == "": print("VM end r ", o[64000], " ip ", "%x" % o[64003]); get_tree().quit()
	if shot != "":
		if seq != "" and n % 60 == 0: img.save_png("%s_%03d.png" % [seq, n / 60])
		if n == frames or o[64000] != 0:
			print("VM n ", n, " r ", o[64000], " state ", o[64001], "/", o[64002], " ip ", "%x" % o[64003], " flips ", o[64004]); img.save_png(shot); get_tree().quit()
