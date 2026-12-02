extends Node3D
## Quarantine city viewer. Args after `--`: --city=CITY --shot=<png> --frames=N --top --bg --pos=x,y,z --yaw=deg --rotdir=-1
## Data: res://data/<CITY>.json + _walls.png from Quarantine/tools/cityexport.py. Game x -> X, y -> Z, z (down) -> -Y. 1 game unit = 1/16 m.
const S := 1.0 / 16.0
var city := "CITY"
var shot := ""
var frames := 30
var top := false
var nofps := false
var rotdir := 1
var fov := 75.0
var voff := 1.0
var anc := Vector2.ZERO
var cab_on := true
var rotate := 0  ## Q.EXE 0x4736c: blocks are never rotated; cell bits 8-9 pick 1 of 4 texture sets
var cam: Camera3D
var yaw := 0.0
var pitch := 0.0
var n := 0

func _ready() -> void:
	var pos := Vector3.ZERO
	var has_pos := false
	if OS.get_cmdline_user_args().is_empty() or "--vm" in OS.get_cmdline_user_args(): vm_start(); return  # plain run = the DOS game itself in the interpreter (vm.gd); the Godot render below stays for parity + the later function swaps
	if false: boot = true; play = true; city = "KCITY"  # old plain run: plain run = the DOS game from boot (game_Main 0x364d0: level word 0x836ca = 1)
	if vmg_city != "": city = vmg_city; gframe = vmg_keep[0]; n = vmg_keep[1]
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--city="): city = a.substr(7)
		elif a.begins_with("--shot="): shot = a.substr(7)
		elif a.begins_with("--frames="): frames = int(a.substr(9))
		elif a.begins_with("--vmsweep="): sweep = int(a.substr(10))  # TEST, see sweep_cmp
		elif a.begins_with("--dmg="): dmg_raw = int(a.substr(6))
		elif a.begins_with("--odo="): odom = int(a.substr(6))
		elif a.begins_with("--g2="): gauge2 = int(a.substr(5))
		elif a.begins_with("--icon="): car_icon = int(a.substr(7))
		elif a.begins_with("--steer="): steer = int(a.substr(8))
		elif a.begins_with("--fare="): fare_st = JSON.parse_string(a.substr(7))
		elif a.begins_with("--msg="): msg_st = JSON.parse_string(a.substr(6))
		elif a.begins_with("--farrows="):
			farrows_on = true
			for v in JSON.parse_string(a.substr(10)): farrows.append(int(v))
		elif a.begins_with("--moni="): moni_st = JSON.parse_string(FileAccess.get_file_as_string(a.substr(7)))
		elif a.begins_with("--dash="): dash_st = JSON.parse_string(a.substr(7))
		elif a.begins_with("--skyo="): sky_off = int(a.substr(7))
		elif a.begins_with("--splat="): splat_st = JSON.parse_string(a.substr(8))
		elif a.begins_with("--mapscr="):  # fare / map screen (mapscr_Run 0x282a0, mode word 0x835bc = 2): whole 320x200 picture from port/mapscr.gd, over everything but the flash
			var ms = load("res://mapscr.gd").new(ProjectSettings.globalize_path("res://").path_join("../dos/Quarantine").simplify_path(), JSON.parse_string(FileAccess.get_file_as_string(a.substr(9)))); ms.fare()
			var ml := CanvasLayer.new(); ml.layer = 119; add_child(ml); var mr := TextureRect.new(); mr.texture = ImageTexture.create_from_image(ms.frame()); mr.texture_filter = CanvasItem.TEXTURE_FILTER_NEAREST; mr.set_anchors_preset(Control.PRESET_FULL_RECT); mr.stretch_mode = TextureRect.STRETCH_SCALE; ml.add_child(mr)
		elif a.begins_with("--wpn="): wpn_st = JSON.parse_string(a.substr(6))
		elif a.begins_with("--flash="):  # DOS flash_WhiteStart 0x3b9e4: whole DAC = 0x3f, every pixel white (tas.py st['flash'])
			var fl := CanvasLayer.new(); fl.layer = 120; add_child(fl); var fr := ColorRect.new(); fr.color = Color.BLACK if a.substr(8) == "2" else Color.WHITE;  # 2 = whole DAC 0 (black frame at the map screen exit, t30 tas_0028)
			fr.set_anchors_preset(Control.PRESET_FULL_RECT); fl.add_child(fr)
		elif a.begins_with("--blips="):
			for b in a.substr(8).split(","): var v := b.split(":"); blips.append([int(v[0]), int(v[1]), int(v[2])])
		elif a == "--top": top = true
		elif a == "--nofps": nofps = true
		elif a == "--rotate": rotate = 1
		elif a.begins_with("--fov="): fov = float(a.substr(6))
		elif a == "--nocab": cab_on = false
		elif a.begins_with("--anc="): anc = Vector2(float(a.substr(6).split(",")[0]), float(a.substr(6).split(",")[1]))
		elif a.begins_with("--voff="): voff = float(a.substr(7))
		elif a.begins_with("--res="): var rs := a.substr(6).split("x"); get_window().size = Vector2i(int(rs[0]), int(rs[1]))
		elif a == "--play": play = true
		elif a == "--vmgpu": play = true; vmg = true
		elif a.begins_with("--vmkeys="):
			for vk in a.substr(9).split(","): vmk.append([int(vk.split(":")[0]), vk.split(":")[1].hex_to_int()])
		elif a == "--boot": boot = true
		elif a.begins_with("--gfps="): gfps = float(a.substr(7))
		elif a.begins_with("--playkeys="):
			for pk in a.substr(11).split(","): gkeys.append([int(pk.split("@")[0]), int(pk.split("@")[1].split("-")[0]), int(pk.split("@")[1].split("-")[1])])
		elif a == "--bg": DisplayServer.window_set_mode(DisplayServer.WINDOW_MODE_MINIMIZED)
		elif a.begins_with("--rotdir="): rotdir = int(a.substr(9))
		elif a.begins_with("--yaw="): yaw = deg_to_rad(float(a.substr(6)))
		elif a.begins_with("--pos="):
			var p := a.substr(6).split(","); pos = Vector3(float(p[0]), float(p[1]), float(p[2])); has_pos = true
	if not ("--bg" in OS.get_cmdline_user_args()):  # project starts minimized + no_focus (test renders never take focus); normal play restores
		get_window().set_flag(Window.FLAG_NO_FOCUS, false); DisplayServer.window_set_mode(DisplayServer.WINDOW_MODE_WINDOWED); get_window().grab_focus()
	for a2 in OS.get_cmdline_user_args():
		if a2.begins_with("--frot="): floor_rot = int(a2.substr(7))
		if a2.begins_with("--frow="): frow = int(a2.substr(7))
		if a2 == "--nodosfloor": dosfloor = false
		if a2 == "--nodoswall": doswall = false
		if a2 == "--nowtab": wtab = false
		if a2.begins_with("--fshift="): floor_shift = int(a2.substr(9))
		if a2 == "--fswap": floor_swap = true
		if a2 == "--fmir": floor_mir = true
		if a2 == "--nocull": far_cull = false
		if a2.begins_with("--ents="): ents_path = a2.substr(7)
		if a2 == "--cullflip": cullflip = false
		if a2.begins_with("--bridge="): br_steps = JSON.parse_string(FileAccess.get_file_as_string(a2.substr(9)))  # agent bridge (tools/bridge.py): batch of steps in, JSON results out
		if a2.begins_with("--bridgeout="): br_out = a2.substr(12)
	var d: Dictionary = JSON.parse_string(FileAccess.get_file_as_string("res://data/%s.json" % city))
	for a3 in OS.get_cmdline_user_args():  # --aflag=<720 hex>: the case's own flag bytes of the 30 animated walls (parity.py aflag) replace the city-wide wf2
		if a3.begins_with("--aflag=") and d.has("wf") and a3.length() == 728:
			var hx: PackedByteArray = a3.substr(8).hex_decode(); var w2: Array = d["wf"].duplicate(true); var ak := 0
			for af in range(15):
				for at in range(12):
					if (int(d["wf"][af][at]) & 4) != 0 and ak < 30: w2[af][at] = hx[ak * 12 + at]; ak += 1
			d["wf2"] = w2
	if FileAccess.file_exists("res://areas/%s.txt" % city) and not ("--noarea" in OS.get_cmdline_user_args() or "--noarea" in OS.get_cmdline_args()):  # editable area file (tools/areas.py) wins over the JSON cells
		var ac: Array = []; var aw := 0; var ah := 0
		for al in FileAccess.get_file_as_string("res://areas/%s.txt" % city).split(String.chr(10)):
			var at := al.strip_edges().split(" ", false)
			if at.size() == 0 or at[0].begins_with("#"): continue
			if at[0] == "area": aw = int(at[2]); ah = int(at[3]); continue
			for ax in at: ac.append(0 if ax == "...." else ax.hex_to_int())
		if aw > 0 and ac.size() == aw * ah: d["w"] = aw; d["h"] = ah; d["cells"] = ac; print("area file loaded: ", city, " ", aw, "x", ah)
		else: push_error("area file %s.txt bad size, JSON cells used" % city)
	var only_area := ""
	for a3 in OS.get_cmdline_user_args():
		if a3.begins_with("--area="): only_area = a3.substr(7)
	if ResourceLoader.exists("res://areas/%s.tscn" % city) and not "--noarea" in OS.get_cmdline_user_args():  # map scene = one instanced scene per area (tools/areas.py split); wins over the whole-map txt
		area_map = load("res://areas/%s.tscn" % city).instantiate(); var full: Array = []; full.resize(int(d["w"]) * int(d["h"])); full.fill(0)
		for an in area_map.get_children():
			if not an.has_method("read_cells"): continue
			if only_area != "" and an.name != only_area: an.visible = false; continue  # baked preview meshes of the other areas must not show (found by tools/sceneparity.py 11-23)
			var ar: Dictionary = an.read_cells(); var part: Array = []; part.resize(full.size()); part.fill(0)
			if ar["cells"].size() != int(ar["w"]) * int(ar["h"]): push_error("area %s bad size" % an.name); continue
			for ay in int(ar["h"]):
				for ax2 in int(ar["w"]):
					var gi: int = (int(ar["oy"]) + ay) * int(d["w"]) + int(ar["ox"]) + ax2; part[gi] = ar["cells"][ay * int(ar["w"]) + ax2]; full[gi] = part[gi]
			area_cells[an] = part
		d["cells"] = full; print("area scenes loaded: ", city, " ", area_cells.size())
	g_cells = d["cells"]; g_blocks = d["blocks"]; g_w = int(d["w"]); g_h = int(d["h"]); g_wf = d.get("wf", []); g_d = d
	if FileAccess.file_exists("res://data/%s_bsp.json" % city) and not "--nopainter" in OS.get_cmdline_user_args(): bsp = JSON.parse_string(FileAccess.get_file_as_string("res://data/%s_bsp.json" % city))
	if "--test" in OS.get_cmdline_user_args(): run_tests(); return
	for ac in OS.get_cmdline_user_args():  # --chk=<file>: per-pose painter order for tools/chkparity.py (checksum parity, NOTES "CHECKSUM PARITY")
		if ac.begins_with("--chk="): run_chk(ac.substr(6)); return
	painter = not bsp.is_empty() and not top
	var img := Image.load_from_file(ProjectSettings.globalize_path("res://data/%s_walls_idx.png" % city))
	var palt := ImageTexture.create_from_image(Image.load_from_file(ProjectSettings.globalize_path("res://data/%s_pal.png" % city)))
	var shdt := ImageTexture.create_from_image(Image.load_from_file(ProjectSettings.globalize_path("res://data/%s_shade.png" % city)))
	# UV = repeat coords, UV2 = atlas cell (tile, file); floors repeat in world space (Q.EXE 0x4a6e4: tile = 64 << flag units)
	var wsh := Shader.new()
	# palette-index atlas -> distance shade LUT (Q.EXE 0x82770, level = min(63, depth * 4 / 110)) -> 6-bit DAC palette
	# DOS shade (table 0x98430, value = depth * 256 / 110, row = value >> 6): wall 0x425ec = linear in screen x between the first and last point of the WHOLE wall (ends clipped at depth 12, int step); floor polygon 0x4a6e4 = linear in screen y between top and bottom vertex (clipped at depth 15). CUSTOM0/1 = wall ends / quad corners xz
	wsh.code = FileAccess.get_file_as_string("res://shaders/wall.gdshader")  # shaders live in port/shaders/*.gdshader, one statement per line (split 11-23, tools/shfmt.py)
	mat = ShaderMaterial.new(); mat.shader = wsh; mat.set_shader_parameter("tex", ImageTexture.create_from_image(img)); mat.set_shader_parameter("pal", palt); mat.set_shader_parameter("cullflip", cullflip); mat.set_shader_parameter("doswall", doswall); mat.set_shader_parameter("shade", shdt)
	if wtl_tex != null: mat.set_shader_parameter("wtl", wtl_tex)
	if d.has("wf"):
		var wk: PackedInt32Array = []
		for r in d["wf"]:
			for v in r: wk.append(int(v))
		mat.set_shader_parameter("wkey", wk)
		anim_fl(d)
	set_anim(mat)
	var fsf: Array = []  # floor scroll (Q.EXE 0x83564 + FLOORn.DAT flags): --fscroll=<u16> from the parity snap
	for k in 15: fsf.append(int(d["fsf"][k]) if d.has("fsf") else 0)
	mat.set_shader_parameter("fsf", fsf)
	for x in OS.get_cmdline_user_args():
		if x.begins_with("--fscroll="): mat.set_shader_parameter("fscroll", int(x.substr(10)))
	if area_map != null:
		add_child(area_map)
		for an in area_cells:
			var dd: Dictionary = d.duplicate(); dd["cells"] = area_cells[an]; var ami: MeshInstance3D = an.get_node_or_null("walls"); if ami == null: ami = MeshInstance3D.new(); ami.name = "walls"; an.add_child(ami)
			ami.mesh = build(dd); g_wam.append([ami, dd]); ami.material_override = mat; ami.extra_cull_margin = 16384.0
	else:
		var mi := MeshInstance3D.new(); mi.mesh = build(d); mi.material_override = mat; add_child(mi); g_wmi = mi; g_d = d
	var oimg := Image.load_from_file(ProjectSettings.globalize_path("res://data/%s_objs_idx.png" % city))
	if oimg != null and d.has("spr"):
		var sh := Shader.new()
		# DOS sprite scaler (Q.EXE 0x48c90): scale = (size << 10) / depth, w = (sw * scale) >> 8, h = (sh * scale) >> 8, x0 = px - w / 2, y0 = py - h, skipped when depth <= 12; drawn on the 320x200 pixel grid
		sh.code = FileAccess.get_file_as_string("res://shaders/sprite.gdshader")
		sm = ShaderMaterial.new(); sm.shader = sh; sm.set_shader_parameter("tex", ImageTexture.create_from_image(oimg)); sm.set_shader_parameter("pal", palt); sm.set_shader_parameter("shade", shdt); sm.set_shader_parameter("grid", not top); sm.set_shader_parameter("anc", anc)
		if ents_path != "" and not top: setup_ents()
		if area_map != null:
			for an in area_cells:
				var dd: Dictionary = d.duplicate(); dd["cells"] = area_cells[an]; var aom: MeshInstance3D = an.get_node_or_null("objs"); if aom == null: aom = MeshInstance3D.new(); aom.name = "objs"; an.add_child(aom)
				aom.mesh = build_objs(dd); aom.material_override = sm; aom.extra_cull_margin = 16384.0
		else:
			var om := MeshInstance3D.new(); om.mesh = build_objs(d); om.material_override = sm; om.extra_cull_margin = 16384.0; add_child(om)
	var w: int = d["w"]; var h: int = d["h"]
	# no ground plane: DOS shows the sky image rows 100-199 where a cell has no block (PCITY gray idx 84; KCITY black), NOTES "AGENT BRIDGE" FOUND
	var env := Environment.new(); env.background_mode = Environment.BG_COLOR; env.background_color = Color(0, 0, 0)
	var skyp := ProjectSettings.globalize_path("res://data/%s_sky.png" % city); var simg: Image = Image.load_from_file(skyp) if FileAccess.file_exists(skyp) else null  # SCITY has no SSKY.IMG
	if simg != null and not top:
		# DOS sky: <pre>SKY.IMG 320x200, row = screen row, column = (x + dx) % 320, dx = 3 - head * 2 / 9 (fit on q_018 + q_020, NOTES 11-22 SKY FIT)
		env.background_mode = Environment.BG_CANVAS; env.background_canvas_max_layer = -1
		var sl := CanvasLayer.new(); sl.layer = -1; add_child(sl)
		var tr := TextureRect.new(); tr.texture = ImageTexture.create_from_image(simg); tr.stretch_mode = TextureRect.STRETCH_SCALE; tr.set_anchors_preset(Control.PRESET_FULL_RECT)
		var ssh := Shader.new(); ssh.code = FileAccess.get_file_as_string("res://shaders/sky.gdshader")
		skym = ShaderMaterial.new(); skym.shader = ssh; skym.set_shader_parameter("sky", tr.texture); skym.set_shader_parameter("dy", float(sky_off)); tr.material = skym; sl.add_child(tr)
	var cimg := Image.load_from_file(ProjectSettings.globalize_path("res://data/%s_cab.png" % city))
	if splat_st.size() > 0 and not top:  # DOS 0x33684: spr_Draw(bank [0x7f740], frame, x, y, 0x100, 0), left = x - (w >> 1), top = y - (h >> 1) (0x4350c); over the 3D view, under the cab
		var spl_simg := Image.load_from_file(ProjectSettings.globalize_path("res://data/%s_damage.png" % city))
		if spl_simg != null:
			spl_simg.convert(Image.FORMAT_RGBA8); var spl_sj: Array = JSON.parse_string(FileAccess.get_file_as_string("res://data/damage.json")); var spl_so := Image.create(320, 200, false, Image.FORMAT_RGBA8)
			for spl_sp in splat_st:
				var e: Array = spl_sj[int(spl_sp[0])]; spl_so.blend_rect(spl_simg, Rect2i(int(e[0]), 0, int(e[1]), int(e[2]) + 1), Vector2i(int(spl_sp[1]) - (int(e[1]) >> 1), int(spl_sp[2]) - (int(e[2]) >> 1)))
			var spl_sl := CanvasLayer.new(); spl_sl.layer = 0; add_child(spl_sl)
			var spl_sr := TextureRect.new(); spl_sr.texture = ImageTexture.create_from_image(spl_so); spl_sr.texture_filter = CanvasItem.TEXTURE_FILTER_NEAREST; spl_sr.set_anchors_preset(Control.PRESET_FULL_RECT); spl_sr.stretch_mode = TextureRect.STRETCH_SCALE; spl_sr.mouse_filter = Control.MOUSE_FILTER_IGNORE; spl_sl.add_child(spl_sr)
	if cimg != null and not top and cab_on:  # CAB.IMG cockpit frame over the view (index 0 = window)
		var cl := CanvasLayer.new(); cl.layer = 1; add_child(cl)
		var ct := TextureRect.new(); ct.texture = ImageTexture.create_from_image(cimg); ct.texture_filter = CanvasItem.TEXTURE_FILTER_NEAREST; ct.set_anchors_preset(Control.PRESET_FULL_RECT); ct.stretch_mode = TextureRect.STRETCH_SCALE; ct.mouse_filter = Control.MOUSE_FILTER_IGNORE; cl.add_child(ct)
		cab_img = cimg; cab_cl = cl; cab_draw()
	var we := WorldEnvironment.new(); we.environment = env; add_child(we)
	cam = Camera3D.new(); cam.far = 4000.0; cam.fov = fov; cam.keep_aspect = Camera3D.KEEP_WIDTH; add_child(cam); cam.current = true
	if not top and voff != 0.0:  # DOS 3D view sits 1 px lower than a centred frustum (NOTES 11-22 SHIFT FIT)
		var fs := 2.0 * cam.near * tan(deg_to_rad(fov) * 0.5); cam.set_frustum(fs, Vector2(0, voff * fs / 320.0), cam.near, cam.far); cam.keep_aspect = Camera3D.KEEP_WIDTH
	if top:
		cam.projection = Camera3D.PROJECTION_ORTHOGONAL; cam.size = h * 32.0 if not has_pos else pos.y
		cam.position = Vector3(w * 16.0, 500.0, h * 16.0) if not has_pos else Vector3(pos.x, 500.0, pos.z)
		cam.rotation = Vector3(-PI / 2.0, 0, 0)
	else:
		cam.position = pos if has_pos else Vector3(w * 16.0, 0.5, h * 16.0)
		cam.rotation = Vector3(0, yaw, 0)
	var cl := CanvasLayer.new(); add_child(cl)
	if not nofps: cl.add_child(load("res://view/fps_graph.gd").new())  ## --nofps only for parity shots
	if shot == "": Input.mouse_mode = Input.MOUSE_MODE_CAPTURED

## Cab overlay (wheel + hands, monitor, weapons, radar, dash text, fare panel) from the state vars; drawn once in _ready, again by --vmgpu when the state changes.
var cab_img: Image = null; var cab_cl: CanvasLayer = null; var cab_wt: TextureRect = null
func cab_draw() -> void:
	var cimg: Image = cab_img; var cl: CanvasLayer = cab_cl
	var wimg := Image.load_from_file(ProjectSettings.globalize_path("res://data/%s_wheel.png" % city))
	if wimg != null:  # WHEELSPR.SPR steering wheel + hands: 7 frames 140x47, frame 3 = straight, at 89,153
		var ov := Image.create(320, 200, false, Image.FORMAT_RGBA8); wimg.convert(Image.FORMAT_RGBA8); ov.blit_rect(wimg, Rect2i(0, wheel_frame(steer) * 47, 140, 47), Vector2i(89, 153))
		if moni_st.size() > 0:  # passenger in the round monitor (mapscr_Run exit: gfx_SaveRect4B greys the figure, gfx_SwapRect4 0x279d0 writes it where the screen is the key 0x4f); rect 8,0 40x45
			var mg: PackedByteArray = load("res://mapscr.gd").moni(ProjectSettings.globalize_path("res://").path_join("../dos/Quarantine").simplify_path(), moni_st); var mp := String(moni_st.pal).hex_decode()
			var mc := []
			for v in 32: mc.append(Color8((mp[v * 3] << 2) | (mp[v * 3] >> 4), (mp[v * 3 + 1] << 2) | (mp[v * 3 + 1] >> 4), (mp[v * 3 + 2] << 2) | (mp[v * 3 + 2] >> 4)))
			for y in 45:
				for x in 40:
					var kp := cimg.get_pixel(8 + x, y)
					if kp.a8 == 255 and kp.r8 == mc[31].r8 and kp.g8 == mc[31].g8 and kp.b8 == mc[31].b8: ov.set_pixel(8 + x, y, mc[mg[y * 40 + x] - 0x30])  # key = cab px of colour index 0x4f (by colour: EMPIRICAL, cab png has no indices)
		var wcab := Image.create(320, 200, false, Image.FORMAT_RGBA8); var wc0: Image = cimg.duplicate(); wc0.convert(Image.FORMAT_RGBA8); wcab.blit_rect(wc0, Rect2i(0, 0, 320, 200), Vector2i(0, 0))  # where the view is not drawn: cab picture + glyphs drawn so far
		for wg in wpn_st:  # DOS 0x32aa8 / 0x13af8: glyph top-left at x,y over the cab
			var wgi := Image.load_from_file(ProjectSettings.globalize_path("res://data/%s_%s.png" % [city, str(wg[0])]))
			if wgi != null:
				wgi.convert(Image.FORMAT_RGBA8); var wgj: Array = JSON.parse_string(FileAccess.get_file_as_string("res://data/%s.json" % str(wg[0]))); var wge: Array = wgj[int(wg[1])]; var wgh := mini(int(wge[2]), 150 - int(wg[3]))  # EMPIRICAL (t12 ow22 276,106 h 48): DOS shows the cab on rows 150-153, glyph rows from 150 down are not seen; code not read (lower dash repaint?)
				if wg.size() > 4 and int(wg[4]) == 1:  # leftover of an earlier masked draw on this page: stays only where the view is not drawn = where the cab picture is not clear (GAMEPLAY 11-28 t8)
					var wm := Image.create(wgi.get_width(), wgi.get_height(), false, Image.FORMAT_RGBA8)
					wm.blit_rect(wcab, Rect2i(int(wg[2]), int(wg[3]), int(wge[1]), wgh), Vector2i(int(wge[0]), 0))
					ov.blend_rect_mask(wgi, wm, Rect2i(int(wge[0]), 0, int(wge[1]), wgh), Vector2i(int(wg[2]), int(wg[3])))
				else: ov.blend_rect(wgi, Rect2i(int(wge[0]), 0, int(wge[1]), wgh), Vector2i(int(wg[2]), int(wg[3]))); wcab.blend_rect(wgi, Rect2i(int(wge[0]), 0, int(wge[1]), wgh), Vector2i(int(wg[2]), int(wg[3])))
		var rimg := Image.load_from_file(ProjectSettings.globalize_path("res://data/%s_radar.png" % city))
		if rimg != null:  # RADAR2.SPR [0x830f8]: radar frame glyph 0xb at 176,3 + centre dot 0xa at 197,16 (0x35150), car icon glyph [0x82348] at 240,5 (0x35f0c)
			rimg.convert(Image.FORMAT_RGBA8); var rs: Array = JSON.parse_string(FileAccess.get_file_as_string("res://data/radar2.json"))
			ov.blit_rect(rimg, Rect2i(int(rs[0xb][0]), 0, int(rs[0xb][1]), int(rs[0xb][2])), Vector2i(176, 3))
			for g in blips: ov.blend_rect(rimg, Rect2i(int(rs[g[0]][0]), 0, int(rs[g[0]][1]), int(rs[g[0]][2])), Vector2i(g[1], g[2]))  # radar blips (0x35150, masked blit 0x25c2c), --blips=glyph:x:y,..
			for g in [[0xa, 197, 16], [car_icon + (4 if int(dash_st.get("iconf", 0)) != 0 else 0), 240, 5]]: ov.blit_rect(rimg, Rect2i(int(rs[g[0]][0]), 0, int(rs[g[0]][1]), int(rs[g[0]][2])), Vector2i(g[1], g[2]))
		var fimg := Image.load_from_file(ProjectSettings.globalize_path("res://data/%s_font.png" % city))
		if fimg != null:  # CABFONT.SPR dash text, positions matched on DOS shot q_048 (start state): $ money at 10,160 (digits 17 + 6n, 161), clock mm:ss at 16 + 6n,169, counters
			fimg.convert(Image.FORMAT_RGBA8); var fs: Array = JSON.parse_string(FileAccess.get_file_as_string("res://data/cabfont.json")); var gl: Array = [[11, 10, 160]]
			var ms := "%05d" % money; for n in 5: gl.append([ms.unicode_at(n) - 48, 17 + 6 * n, 161])
			var cs := "%02d:%02d" % [clock_s / 60, clock_s % 60]; for n in 5: gl.append([10 if n == 2 else cs.unicode_at(n) - 48, 16 + 6 * n, 169])
			if dash_st.has("money"):  # DOS state: 0x35904 money + fare clock, 0x352d4 ammo, 0x35f0c counter
				gl = [[11, 10, 160], [10, 28, 169]]; var dm: Array = dash_st["money"]; var dc: Array = dash_st["clock"]
				for n in 5: gl.append([maxi(int(dm[n]), 0), 17 + 6 * n, 161])
				for n in 4: gl.append([maxi(int(dc[n]), 0), [16, 22, 34, 40][n], 169])
			var dn: Array = dash_st.get("num", [13, 13, 13]); var dk: Array = dash_st.get("cnt", [0, 0, 0])
			gl.append_array([[maxi(int(dash_st.get("g34", 0)), 0), 34, 180], [maxi(int(dn[0]), 0), 104, 11], [maxi(int(dn[1]), 0), 108, 11], [maxi(int(dn[2]), 0), 112, 11], [0x80 + ((16 - int(fposmod(rad_to_deg(yaw) - 180.0 + 0.01, 360.0)) * 4 / 45) & 31), 138, 11], [maxi(int(dk[0]), 0), 272, 28], [maxi(int(dk[1]), 0), 276, 28], [maxi(int(dk[2]), 0), 280, 28]])
			var dp := dmg_raw >> 2; var db := 0x4a if dmg_raw < 0x78 else (0x40 if dmg_raw < 0xf0 else 0x36)  # damage percent, Q.EXE 0x3547c
			if dp / 100 == 0: gl.append_array([[0x54, 265, 6], [db + dp % 100 / 10, 273, 6], [db + dp % 10, 282, 6]])
			else: gl.append_array([[0x36, 273, 6], [0x36, 282, 6], [0x37, 265, 6]])
			gl.append_array([[0x22 + odom / 100 % 10, 178, 144], [0x22 + odom % 100 / 10, 186, 144], [0x22 + odom % 10, 194, 144], [0x17 + gauge2 / 10 % 10, 126, 142], [0x17 + gauge2 % 10, 134, 142]])  # odometer 0x35744, gauge 0x35c9c
			for g in gl: ov.blit_rect(fimg, Rect2i(int(g[0]) % 16 * 24, int(g[0]) / 16 * 16, int(fs[int(g[0])][0]), int(fs[int(g[0])][1])), Vector2i(int(g[1]), int(g[2])))
		var yimg := Image.load_from_file(ProjectSettings.globalize_path("res://data/%s_wayp.png" % city)); var timg := Image.load_from_file(ProjectSettings.globalize_path("res://data/%s_font2.png" % city))
		if yimg != null and timg != null:  # fare panel, Q.EXE 0x34a44 (screen y = draw y + 150): WAYP2.SPR [0x7f388] arrows 0-7 lit / 8-15 dark at table 0x7786a, '.' glyph 0x15 at 278,178, km digits 0x16 + d at 270/274/282/286,178; status text = FONT2 glyphs (ASCII - 32) at 270,172, 4 px pitch. 'KM' is part of the cab picture
			yimg.convert(Image.FORMAT_RGBA8); timg.convert(Image.FORMAT_RGBA8); var ys: Array = JSON.parse_string(FileAccess.get_file_as_string("res://data/wayp2.json")); var yl: Array = [[0x15, 278, 178]]
			if dash_st.has("blink"): yl.append([int(dash_st["blink"]), 66, 181])  # 0x34988
			var ap := [[280, 157], [293, 163], [302, 171], [293, 184], [280, 190], [266, 184], [256, 171], [266, 163]]
			if fare_st.size() == 6: fare_arrow = int(fare_st[1])
			for n in 8:
				if not farrows_on or farrows.has(n): yl.append([n if n == fare_arrow else n + 8, ap[n][0], ap[n][1]])
			var km := int(fare_km * 100.0)
			if fare_st.size() == 6: km = maxi(int(fare_st[2]), 0) * 1000 + maxi(int(fare_st[3]), 0) * 100 + maxi(int(fare_st[4]), 0) * 10 + maxi(int(fare_st[5]), 0)
			yl.append_array([[0x16 + km / 1000 % 10, 270, 178], [0x16 + km / 100 % 10, 274, 178], [0x16 + km / 10 % 10, 282, 178], [0x16 + km % 10, 286, 178]])
			for g in yl: ov.blit_rect(yimg, Rect2i(int(ys[g[0]][0]), 0, int(ys[g[0]][1]), int(ys[g[0]][2])), Vector2i(g[1], g[2]))
			var ft := "FOR HIRE" if fare_st.size() != 6 else str(fare_st[0]); for n in ft.length(): ov.blit_rect(timg, Rect2i((ft.unicode_at(n) - 32) * 4, 0, 4, 5), Vector2i(270 + 4 * n, 172))
			# pos steps only when word 0x836e4 == 0: stepped -> shown pos - 1, held -> shown pos
			if msg_st.size() == 5 and (int(msg_st[0]) != 0 or int(msg_st[2]) > 0):  # message line 0x36168: 19 cells at 4 + 4n,192; shown pos = pos - 1 (draw, then step); ended -> blank cells stay
				var mt := str(msg_st[3]); var mp := maxi(int(msg_st[1]) - (1 if int(msg_st[4]) == 0 else 0), 0); var lead := maxi(0x12 - mp, 0); var mo := maxi(mp - 0x12, 0)
				ov.fill_rect(Rect2i(4, 192, 76, 5), Color(0, 0, 0, 1))
				for n in 0x13:
					var ch := 32
					if int(msg_st[0]) != 0 and n >= lead and mo + n - lead < mt.length(): ch = mt.unicode_at(mo + n - lead)
					ov.blend_rect(timg, Rect2i((ch - 32) * 4, 0, 4, 5), Vector2i(4 + 4 * n, 192))
		if cab_wt == null: cab_wt = TextureRect.new(); cab_wt.texture_filter = CanvasItem.TEXTURE_FILTER_NEAREST; cab_wt.set_anchors_preset(Control.PRESET_FULL_RECT); cab_wt.stretch_mode = TextureRect.STRETCH_SCALE; cab_wt.mouse_filter = Control.MOUSE_FILTER_IGNORE; cl.add_child(cab_wt)
		if vmg and vmi != null and vmi.get_width() == 320 and ov.get_width() == 320 and ov.get_format() == vmi.get_format():
			var pm: Image = cimg.duplicate(); pm.convert(Image.FORMAT_RGBA8); ov.blit_rect_mask(vmi, pm, Rect2i(0, 0, 320, 200), Vector2i.ZERO)  # ed_page.py: game page where the cab is opaque
			var d2 := vmg_op(30, 0, PackedInt32Array())  # ed_page2.py: 2D over the view (page != view draw buffer)
			if d2.size() <= 64000 and not OS.has_environment("VMG_NOFILL"):  # TEST VMG_NOFILL=1: no hole fill, the GPU world shows as drawn
				for q in d2:
					if pm.get_pixel(q % 320, q / 320).a8 == 0: ov.set_pixel(q % 320, q / 320, vmi.get_pixel(q % 320, q / 320)); pg_nc += 1
			if vms_so != null and vms_sr.size.x > 0:  # 12-01 FIX 19: where the game drew over a splat with the world colour under it (GAME PAUSED text, long4 c2 f7813) the page pixel is not seen as 2D: the page wins on every opaque splat texel
				for sy in range(vms_sr.position.y, vms_sr.end.y):
					for sx in range(vms_sr.position.x, vms_sr.end.x):
						if vms_so.get_pixel(sx, sy).a8 != 0 and pm.get_pixel(sx, sy).a8 == 0: ov.set_pixel(sx, sy, vmi.get_pixel(sx, sy))
			if OS.get_environment("VMG_P2DBG") != "": print("P2D f%d diff %d copied %d" % [gframe, d2.size(), pg_nc])  # GUARD: copied near the whole view = buffer mismatch, capture would hide GPU errors
			pg_nc = 0
		if cab_wt.texture is ImageTexture: (cab_wt.texture as ImageTexture).update(ov)  # same texture: a new one drawn the frame it is made showed white
		else: cab_wt.texture = ImageTexture.create_from_image(ov)

var mat: ShaderMaterial
var skym: ShaderMaterial
var sm: ShaderMaterial
var far_cull: bool = true
## Animated wall textures (Q.EXE 0x89100 table, state bytes 0x893b2, tools/animexport.py): --anim=s0,s1,.. = frame per anim (parity snaps carry the DOS states); the shader swaps the atlas cell.
func set_anim(m: ShaderMaterial) -> void:
	var f := "res://data/%s_anim.json" % city
	if not FileAccess.file_exists(f): return
	var a: Dictionary = JSON.parse_string(FileAccess.get_file_as_string(f)); var st: PackedStringArray = []
	for x in OS.get_cmdline_user_args():
		if x.begins_with("--anim="): st = x.substr(7).split(",")
	anim_a = a; anim_set(m, Array(st))
var anim_a: Dictionary = {}
var anim_v := PackedInt32Array()
func vmg_anim() -> void:  # GPU mode, all live: one read 0x89100..0x893d0 = frames (file, tile) [k * 20 + s * 2], from list 0x89358 + 2k, speed 0x89394, state byte 0x893b2 + k (0xff unused; stepped by DOS timer callback 0x3c5cc)
	if mat == null: return
	var v := vmg_op(34, 0, PackedInt32Array())  # table as city_Render saw it (qgame.c hp_cityr)
	if v.size() != 0x2d0: v = vmg_op(28, 0, PackedInt32Array([0x89100, 0x2d0]))
	if v.size() != 0x2d0 or v == anim_v: return
	anim_v = v; var fr: Array = []; var to: Array = []
	for k in 30:
		var s := v[0x2b2 + k]
		if s == 0xff or k * 20 + s * 2 + 1 >= 0x258 or v[k * 20 + s * 2] >= 15 or v[0x258 + 2 * k] >= 15: continue
		fr.append(Vector2i(v[0x259 + 2 * k], v[0x258 + 2 * k])); to.append(Vector2i(v[k * 20 + s * 2 + 1], v[k * 20 + s * 2]))  # atlas cell = (tile, file); memory = (file, tile)
	var na := fr.size()
	if OS.has_environment("VMG_ANIMDBG"): print("VMG anim f ", gframe, " ", fr, " -> ", to)
	while fr.size() < 30: fr.append(Vector2i(-1, -1)); to.append(Vector2i(-1, -1))
	mat.set_shader_parameter("anim_from", fr); mat.set_shader_parameter("anim_to", to); mat.set_shader_parameter("anim_n", na)
func anim_set(m: ShaderMaterial, st: Array) -> void:
	var a := anim_a; var fr: Array = []; var to: Array = []
	for k in a["from"].size():
		var s: int = int(st[k]) if k < st.size() else 0; var fs: Array = a["frames"][k]
		if s < 0 or s >= fs.size(): s = 0
		fr.append(Vector2i(int(a["from"][k][0]), int(a["from"][k][1]))); to.append(Vector2i(int(fs[s][0]), int(fs[s][1])))
	while fr.size() < 30: fr.append(Vector2i(-1, -1)); to.append(Vector2i(-1, -1))
	m.set_shader_parameter("anim_from", fr); m.set_shader_parameter("anim_to", to); m.set_shader_parameter("anim_n", a["from"].size())
var area_map: Node = null
var area_cells: Dictionary = {}
var cullflip: bool = true  # viewed par_rf: this winding keeps the walls DOS draws
var floor_rot: int = 0
var money: int = 10
var fare_km: float = 0.0
var clock_s: int = 0
var sweep := 0; var sw_dos: Image = null; var sw_bad := 0
func sweep_cmp() -> void:  # TEST --vmsweep=N: GPU frame vs DOS frame of the same tick (same timing as --shot / _dos.png)
	var hid: Array = []
	if OS.has_environment("VMG_WORLD"):  # TEST: 3D world only
		for ch in get_children():
			if ch is CanvasLayer and ch.visible and ch.layer >= 0: ch.visible = false; hid.append(ch)  # sky layer (< 0) stays: DOS city_Render draws the sky too
	RenderingServer.force_draw(false)  # minimized window: the viewport is stale mid-run without this
	var a := get_viewport().get_texture().get_image(); a.convert(Image.FORMAT_RGB8); var b := sw_dos; sw_dos = null; b.convert(Image.FORMAT_RGB8)
	for ch in hid: ch.visible = true
	if a.get_size() != b.get_size(): a.resize(b.get_width(), b.get_height(), Image.INTERPOLATE_NEAREST)
	var da := a.get_data(); var db := b.get_data(); var c := 0
	var wr := OS.get_environment("VMG_WORLD").split(",")
	if wr.size() == 2 and a.get_width() == 320: da = da.slice(int(wr[0]) * 960, (int(wr[1]) + 1) * 960); db = db.slice(int(wr[0]) * 960, (int(wr[1]) + 1) * 960)
	if da != db:
		for i in range(0, mini(da.size(), db.size()), 3):
			if da[i] != db[i] or da[i + 1] != db[i + 1] or da[i + 2] != db[i + 2]: c += 1
	print("SWEEP f%d px %d" % [n, c])
	if c > 0 and (sw_bad < 12 or str(n) == OS.get_environment("VMG_SWF")): sw_bad += 1; a.save_png(shot.get_base_dir() + "/sw_%d.png" % n); b.save_png(shot.get_base_dir() + "/sw_%d_dos.png" % n)  # TEST VMG_SWF=<frame>: always save that frame
var pg_nc := 0; var dmg_raw: int = 400  # DOS [0x836d0] short; percent = raw >> 2 (dash 0x3547c)
var odom: int = 0  # DOS [0x81394] short, odometer (0x35744)
var gauge2: int = 0  # DOS [0x82344] short, 2-digit gauge at 126,142 (0x35c9c)
var blips: Array = []  # radar blips [glyph, x, y] (tools/paritylib.py blips(); live list 0x82ea8 not ported)
var farrows: Array = []  # arrows drawn since the map screen restored the cab picture (dash_ResetCacheB: only the lit arrow is redrawn, decomp_q.c 25154); off = all 8 drawn (dash_DrawText8 0x3508c)
var farrows_on := false
var moni_st: Dictionary = {}  # cab monitor passenger portrait: boda [frame, banks..], dac = map DAC hex, pal = play DAC 0x30..0x4f hex
var fare_st: Array = []  # DOS dash caches: [text shown (table 0x778cc[word 0x77910]), lit arrow s16 0x7ea10, km digits 0x7e9d4 / d6 / d8 / da] (0x34a44)
var sky_off := 0  # sky row offset max(0, s16(0x83238 >> 2)), Q.EXE 0x3f85c (cab bump)
var wpn_st: Array = []  # cockpit weapon art [bank, glyph, x, y] (tas.py st['wpn']): idle glyph from table 0x774b8 (dash_DrawWeapons 0x32aa8) + muzzle frames (dash_AnimWeapon1 0x13af8), OWsn.SPR, index 0 clear
var splat_st: Array = []  # windshield blood splats [frame, x, y] (tas.py st['splat'], msg_DrawAll 0x33684 slots 0x7e880, DAMAGE.SPR)
var dash_st: Dictionary = {}  # DOS dash caches 2 (tas.py st['dash']): money digits 0x7e9b8.., clock glyphs 0x7e9c8.., ammo glyphs, counter glyphs, glyph at 34,180, blink glyph, icon flash (0x35904, 0x352d4, 0x35f0c, 0x34988)
var msg_st: Array = []  # message line (0x36168): [index word 0x8355a, pos word 0x83556, count word 0x83552, string of table 0x7791c]
var steer: int = 0  # DOS s16 [0x835ae] steering value
## DOS 0x35d8c (wheel + hands, WHEELSPR.SPR glyph at 89,3 of the split page): frame from the steering value
func wheel_frame(v: int) -> int:
	if v < -0x15e: return 0
	if v < -0xd2: return 1
	if v < -0x46: return 2
	if v < 0x15f: return (4 if v > 0x46 else 3) if v < 0xd3 else 5
	return 6
var car_icon: int = 0  # DOS [0x82348] short, RADAR2 glyph of the car icon at 240,5 (0x35f0c)
var fare_arrow: int = -1  # DOS short [0x7ea10]: lit direction arrow 0-7, -1 none (0x34a44)
var frow: int = 0
var ents: Array = []  # live DOS entities (tools/entdump.py), drawn by Q.EXE 0x33fb8 rules
var ents_path: String = ""
var ent_mi: MeshInstance3D
var return_tex: bool = false
var em: ShaderMaterial
var ent_cell: Dictionary = {}
func setup_ents() -> void:  # again by --vmgpu when the entity list changes (ents filled by vmg_ents)
	if ents_path != "": ents = JSON.parse_string(FileAccess.get_file_as_string(ents_path))
	ent_cell.clear(); qdos_ec.clear(); qdos_eb = PackedInt32Array(); ord_key = Vector3i(-1, -1, -99999)
	if em != null: ent_mesh(); return
	var atl: Dictionary = JSON.parse_string(FileAccess.get_file_as_string("res://data/ents_atlas.json"))
	var sh := Shader.new(); sh.code = FileAccess.get_file_as_string("res://shaders/ent.gdshader")  # = sprite.gdshader + entity scaler 0x33fb8 changes (was patched in at run time until 11-23)
	em = ShaderMaterial.new(); em.shader = sh
	if not return_tex: em.set_shader_parameter("tex", ImageTexture.create_from_image(Image.load_from_file(ProjectSettings.globalize_path("res://data/ents_idx.png"))))
	em.set_shader_parameter("elut", ImageTexture.create_from_image(Image.create_from_data(256, 144, false, Image.FORMAT_L8, FileAccess.get_file_as_bytes(("res://data/%s_ent_lut.bin" % city) if FileAccess.file_exists("res://data/%s_ent_lut.bin" % city) else "res://data/ent_lut.bin"))))
	ent_mesh()
var ent_atl: Dictionary = {}
func ent_mesh() -> void:
	if ent_atl.is_empty(): ent_atl = JSON.parse_string(FileAccess.get_file_as_string("res://data/ents_atlas.json"))
	var atl: Dictionary = ent_atl
	var st := SurfaceTool.new(); st.begin(Mesh.PRIMITIVE_TRIANGLES); st.set_custom_format(0, SurfaceTool.CUSTOM_RGBA_FLOAT)
	var ents_rev: Array = ents.duplicate(); ents_rev.reverse()  # EMPIRICAL 11-26 (p690_93_4680): equal-distance entities of one leaf draw in reverse slot order in DOS; DOS insert order unread
	for e in ents_rev:
		var cx: int = int(e["x"]) >> 9; var cy: int = int(e["y"]) >> 9
		if cx < 0 or cy < 0 or cx >= g_w or cy >= g_h: continue
		if int(e["size"]) <= 0: continue  # DOS spr_DrawWorld 0x33fb8: scale = (s16 size << 7) / depth must be > 0x14, so a negative size never draws (JCITY j3_40_360)
		var bi: int = (int(g_cells[cy * g_w + cx]) & 0x7f) - 1
		if bi < 0: continue
		var key: int = cy * g_w + cx
		if not ent_cell.has(key): ent_cell[key] = []
		var k: int = ent_cell[key].size(); var b: Dictionary = g_blocks[bi]
		ent_cell[key].append([k, int(e["x"]) & 0x1ff, int(e["y"]) & 0x1ff, int(e["z"])])
		var c := Vector3(float(e["x"]), -float(e["z"]), float(e["y"])) * S
		for pt in e["parts"]:
			if not atl.has(pt[0]) or int(pt[1]) < 0 or int(pt[1]) >= atl[pt[0]].size(): continue
			var r: Array = atl[pt[0]][int(pt[1])]
			if int(r[2]) == 0: continue
			for q in [[-1, 1], [1, 1], [1, 0], [-1, 1], [1, 0], [-1, 0]]:
				st.set_custom(0, Color(float(b["q"].size() + b["w"].size() + b["o"].size() + k), float(pt[2]), float(pt[3]), float(int(e["mirror"]) * 100 + int(e["shade"]) + 1)))
				st.set_color(Color(cx / 255.0, cy / 255.0, float(r[2]) / 255.0, float(r[3]) / 255.0)); st.set_uv(Vector2(float(r[0]), float(r[1]))); st.set_uv2(Vector2(float(e["size"]) * q[0], float(q[1]) + 2.0 * float(int(pt[4]) if pt.size() > 4 else 0))); st.add_vertex(c)
	if ent_mi != null: ent_mi.mesh = st.commit(); return
	var mi := MeshInstance3D.new(); mi.mesh = st.commit(); mi.material_override = em; mi.extra_cull_margin = 16384.0; add_child(mi); ent_mi = mi;
var bsp: Array = []  # per-block BSP trees dumped live by tools/bspdump.py (Q.EXE 0x4668c painter order)
var painter: bool = true
var g_cells: Array = []
var g_wf: Array = []
var g_blocks: Array = []
var g_w: int = 0
var g_h: int = 0
var ordtex: ImageTexture
var ord_key := Vector3i(-1, -1, -99999)
var ord_buf: PackedFloat32Array
func run_chk(path: String) -> void:  # one tick per stored pose: keys (cell row * ORD_W + item column) the port draws, in the port's draw order
	var out: Array = []
	for po in JSON.parse_string(FileAccess.get_file_as_string("res://tests/vectors/draworder.json")):
		var c: Array = po["cam"]; var h: int = posmod(int(c[3]), 5760); bsp_order(int(c[0]), int(c[1]), int(c[2]), -dsin(h), dsin(h + 1440))
		var it: Array = []
		for k in ord_buf.size():
			if ord_buf[k] >= 0.0: it.append([ord_buf[k], k])
		it.sort_custom(func(a, b): return a[0] < b[0] or (a[0] == b[0] and a[1] < b[1]))
		var keys: Array = []; var ties := 0
		for i in it.size():
			keys.append(int(it[i][1]))
			if i > 0 and it[i][0] == it[i - 1][0]: ties += 1
		out.append({"name": po["name"], "order": keys, "ties": ties, "sin": [dsin(h), dsin(h + 1440)]})
	var f := FileAccess.open(path, FileAccess.WRITE); f.store_string(JSON.stringify(out)); f.close()
	print("CHK wrote %d poses" % out.size()); set_process(false); get_tree().quit(0)
func run_tests() -> void:  # --test: expected values from the DOS side (tools/mkvectors.py -> tests/vectors) against this file's own code
	var bad := 0; var V := "res://tests/vectors/"
	var ds: Array = JSON.parse_string(FileAccess.get_file_as_string(V + "dsin.json")); var nb := 0
	for r in ds:
		if dsin(int(r[0])) != int(r[1]):
			nb += 1
			if nb <= 5: print("TEST dsin FAIL h=%d port=%d dos=%d" % [int(r[0]), dsin(int(r[0])), int(r[1])])
	print("TEST dsin %s %d/%d" % ["ok" if nb == 0 else "FAIL", ds.size() - nb, ds.size()]); bad += nb
	for po in JSON.parse_string(FileAccess.get_file_as_string(V + "draworder.json")):
		var c: Array = po["cam"]; var h: int = posmod(int(c[3]), 5760); bsp_order(int(c[0]), int(c[1]), int(c[2]), -dsin(h), dsin(h + 1440))
		var last := -1.0; var seen := 0; var inv := 0; var exp: Dictionary = {}
		for it in po["seq"]:
			var k: int = int(it[0]) * ORD_W + int(it[1]); exp[k] = true
			if int(it[1]) >= ORD_W: continue
			var v: float = ord_buf[k]
			if v < 0.0: continue  # cell culled by the port (0x4736c view cull): only the relative order of what is drawn counts
			seen += 1
			if v <= last:
				inv += 1
				if inv <= 3: print("TEST draworder FAIL %s row=%d col=%d port=%d after %d" % [po["name"], int(it[0]), int(it[1]), int(v), int(last)])
			last = v
		var extra := 0
		for k2 in ord_buf.size():
			if ord_buf[k2] >= 0.0 and not exp.has(k2): extra += 1
		if extra > 0: print("TEST draworder FAIL %s: %d items drawn by the port that DOS does not list" % [po["name"], extra])
		print("TEST draworder %s %s drawn %d of %d" % [po["name"], "ok" if inv + extra == 0 else "FAIL", seen, po["seq"].size()]); bad += inv + extra
	print("TEST RESULT %s (%d bad)" % ["PASS" if bad == 0 else "FAIL", bad])
	set_process(false); get_tree().quit(1 if bad > 0 else 0)
const ORD_W := 128
const CELL_ORD: Array[int] = [-3,-3,3,-3,3,3,-3,3,-2,-3,2,-3,3,-2,3,2,2,3,-2,3,-3,2,-3,-2,-1,-3,1,-3,3,-1,3,1,1,3,-1,3,-3,1,-3,-1,0,-3,3,0,0,3,-3,0,-2,-2,2,-2,2,2,-2,2,-1,-2,1,-2,2,-1,2,1,1,2,-1,2,-2,1,-2,-1,0,-2,2,0,0,2,-2,0,-1,-1,1,-1,1,1,-1,1,0,-1,1,0,0,1,-1,0,0,0]  # Q.EXE table 0x7acca
var qdos: Object = null; var qdos_tried := false; var qdos_nc: Dictionary = {}; var qdos_ec: Dictionary = {}
func qdos_get() -> Object:  # DOS code as a C GDExtension (port/qdos.gdextension, built by tools/qdos_build.bat); null = GDScript fallback
	if qdos_tried: return qdos
	qdos_tried = true
	if OS.get_environment("QDOS") == "0" or not FileAccess.file_exists("res://bin/qdos.dll"): return null
	GDExtensionManager.load_extension("res://qdos.gdextension")
	if ClassDB.class_exists("QDos"): qdos = ClassDB.instantiate("QDos")
	print("QDOS ", "on" if qdos != null else "off")
	return qdos
func qdos_nodes(bi: int) -> PackedInt32Array:  # block BSP as ints: 10 per node [kind, +0xc, +0x10, +0x14, +0x18, +0x1c, +0x20, obj start, obj count, item], then objects [id, x, y, z - 1]
	if qdos_nc.has(bi): return qdos_nc[bi]
	var a := PackedInt32Array(); var o := PackedInt32Array(); var ob: Array = g_blocks[bi]["o"]
	for nd in bsp[bi]["nodes"]:
		var lf: bool = int(nd[0]) == 1
		a.append_array(PackedInt32Array([int(nd[0]), int(nd[3]), int(nd[4]), int(nd[5]), int(nd[6]), int(nd[7]), int(nd[8]), o.size() >> 2, nd[1].size() if lf else 0, 0 if lf else int(nd[1])]))
		if lf:
			for oi in nd[1]: o.append_array(PackedInt32Array([int(oi), int(ob[int(oi)][0]), int(ob[int(oi)][1]), int(ob[int(oi)][2]) - 1]))
	a.append_array(o); qdos_nc[bi] = a
	return a
func qdos_ents(key: int, no: int) -> PackedInt32Array:  # cell entities in DOS slot order (ent_cell is reverse slot order): [draw id, x & 0x1ff, y & 0x1ff, z - 2] = copy record 0x8dd00
	if qdos_ec.has(key): return qdos_ec[key]
	var a := PackedInt32Array(); var l: Array = ent_cell.get(key, [])
	for i in range(l.size() - 1, -1, -1): a.append_array(PackedInt32Array([no + int(l[i][0]), int(l[i][1]), int(l[i][2]), int(l[i][3]) - 2]))
	qdos_ec[key] = a
	return a
func bsp_order(camx: int, camy: int, camz: int, sn: int, cs: int) -> void:  # Q.EXE 0x4736c cell loop + 0x4668c tree walk + 0x464d0 leaf sort -> draw-list index per (cell row, item)
	var k := Vector3i(camx, camy, camz * 8192 + sn + 2048 + (cs + 2048) * 4096 * 8192)
	if k == ord_key and not (OS.has_environment("VMG_ORD") and absi(gframe - int(OS.get_environment("VMG_ORD"))) <= 2): return
	ord_key = k
	var buf := PackedFloat32Array(); buf.resize(ORD_W * 49); buf.fill(-1.0)
	var n_ord: int = 0; var ccx: int = camx >> 9; var ccy: int = camy >> 9
	if qdos_get() != null and OS.get_environment("QDOS") != "1" and gh_w.size() != 49:  # 12-01 FIX 14: window outside the map -> GDScript cell loop below (reads gh_word); 11-26: city_Render 0x4736c cell loop + cull runs as DOS C (qdos.c qdos_frame); QDOS=1 = C per block with the GDScript cell loop below, QDOS=0 = all GDScript
		var fr: PackedInt32Array = qdos.call("order", qdos_city(), qdos_all_ents(), PackedInt32Array([camx, camy, camz, -2, 0, sn, cs]))
		var fwc := PackedInt32Array(); fwc.resize(49); fwc.fill(100000)  # FIX 10c: draw order of the first wall per view row (sprite.gdshader: objects of a cell on both sides of the first wall)
		for i in fr.size():
			var sl: int = fr[i] & 0xffff
			var fr_r: int = fr[i] >> 16; var fcx: int = ccx + fr_r % 7 - 3; var fcy: int = ccy + fr_r / 7 - 3
			if fr_r < 49 and fcx >= 0 and fcy >= 0 and fcx < g_w and fcy < g_h:
				var fbi: int = (int(g_cells[fcy * g_w + fcx]) & 0x7f) - 1
				if fbi >= 0 and fbi < bsp.size() and sl >= int(bsp[fbi]["nQ"]) and sl < int(bsp[fbi]["nQ"]) + int(bsp[fbi]["nW"]): fwc[fr_r] = mini(fwc[fr_r], i)
				if OS.get_environment("VMG_ORDB") == "%d:%d" % [fr_r, sl]: print("ORDB f", gframe, " blk ", fbi, " nQ ", bsp[fbi]["nQ"], " nW ", bsp[fbi]["nW"], " cell ", [fcx, fcy], " i ", i, " keys ", bsp[fbi].keys())  # TEST VMG_ORDB=<row>:<item>
			if OS.has_environment("VMG_ORDX"):  # TEST VMG_ORDX=<row>:<lo>:<hi> : items lo..hi of that view row are not drawn (bisect a wrong quad)
				var ox := OS.get_environment("VMG_ORDX").split(":")
				if ox.size() == 3 and fr_r == int(ox[0]) and sl >= int(ox[1]) and sl <= int(ox[2]): continue
			if sl < ORD_W: buf[(fr[i] >> 16) * ORD_W + sl] = float(i)
		if OS.has_environment("VMG_ORD") and absi(gframe - int(OS.get_environment("VMG_ORD"))) <= 2:  # TEST
			var ds := ""
			for x in fr: ds += " %d:%d" % [x >> 16, x & 0xffff]
			print("ORD f", gframe, " cam ", [camx, camy, camz, sn, cs], ds)
		if sm != null: sm.set_shader_parameter("fwc", fwc)
		ord_buf = buf; ord_upload(buf)
		return
	for e in 49:
		var dx: int = CELL_ORD[e * 2]; var dy: int = CELL_ORD[e * 2 + 1]; var cx: int = ccx + dx; var cy: int = ccy + dy
		if n_ord >= 600 or gh_word(cx, cy) == 0: continue
		var rx: int = cx * 512 + 256 - camx; var ry: int = cy * 512 + 256 - camy  # Q.EXE 0x4736c cell cull: view x / depth of the cell centre
		var vx: int = (-cs * rx - sn * ry) >> 11; var vd: int = ((-sn * rx + cs * ry) >> 11) + 0x101
		if vd <= 0 or (maxi(absi(vx) - 0x100, 0) << 8) / vd >= 0xa0: continue
		var bi: int = (gh_word(cx, cy) & 0x7f) - 1
		if bi < 0 or bi >= bsp.size(): continue
		var nodes: Array = bsp[bi]["nodes"]
		if nodes.is_empty(): continue
		var nq: int = int(bsp[bi]["nQ"]); var nw: int = int(bsp[bi]["nW"]); var ob: Array = g_blocks[bi]["o"]
		var lx: int = (camx & 0x1ff) - dx * 512; var ly: int = (camy & 0x1ff) - dy * 512; var row: int = ((dy + 3) * 7 + dx + 3) * ORD_W
		var eleaf: Dictionary = {}; var no: int = ob.size()
		var nat: Dictionary = {}
		if qdos_get() != null:  # PILOT 11-26: DOS draw-order C (port/native/qdos.c = city_ListBlockWallsObjs 0x45720 + bsp_LeafSortObjects 0x464d0 + qsort 0x5490d) replaces the GDScript push-down and leaf sort below; QDOS=0 turns it off
			var ef: PackedInt32Array = qdos_ents(cy * g_w + cx, no)
			for qid in qdos.call("order", qdos_nodes(bi), ef, PackedInt32Array([lx, ly, camz, nodes.size(), ef.size() >> 2, camz, nq, nw])):  # 11-26: + bsp_Walk 0x4668c in C: the result is the block's slot ids in DOS draw-list order
				if qid < ORD_W: buf[row + qid] = float(n_ord)
				n_ord += 1
			continue
		for ee in (ent_cell.get(cy * g_w + cx, []) if qdos == null else []):
			var en: int = 0
			while true:
				var eq: Array = nodes[en]; var ekd: int = int(eq[0])
				if ekd == 1: break
				var et: bool = ((ee[2] - int(eq[6])) * int(eq[4]) + int(eq[3]) * (ee[1] - int(eq[5])) < 0) if ekd == 0 else (int(eq[6]) < ee[3])
				var enx: int = int(eq[8]) if et else int(eq[7])
				if enx < 0: break
				en = enx
			if not eleaf.has(en): eleaf[en] = []
			eleaf[en].append(ee)
		var stack: Array[int] = [0]
		while not stack.is_empty():
			var v: int = stack.pop_back(); var nd: Array = nodes[v >> 1]; var kind: int = int(nd[0])
			if v & 1:
				var it: int = int(nd[1]) + (nq if kind == 0 else 0)
				if it < ORD_W: buf[row + it] = float(n_ord)
				n_ord += 1
				for qid in nat.get(v >> 1, []):
					if nq + nw + qid < ORD_W: buf[row + nq + nw + qid] = float(n_ord)
					n_ord += 1
				for ee in eleaf.get(v >> 1, []):
					if nq + nw + no + ee[0] < ORD_W: buf[row + nq + nw + no + ee[0]] = float(n_ord)
					n_ord += 1
				continue
			if kind == 1 and qdos != null:
				for qid in nat.get(v >> 1, []):
					if nq + nw + qid < ORD_W: buf[row + nq + nw + qid] = float(n_ord)
					n_ord += 1
				continue
			if kind == 1:
				var ol: Array = []
				for oi in nd[1]:
					var o: Array = ob[int(oi)]; var ax: int = lx - int(o[0]); var ay: int = ly - int(o[1]); var az: int = camz - (int(o[2]) - 1)
					ol.append([ax * ax + ay * ay + az * az, int(oi)])
				for ee in eleaf.get(v >> 1, []):
					var ex: int = lx - ee[1]; var ey: int = ly - ee[2]; var ez: int = camz - ee[3]
					ol.append([ex * ex + ey * ey + ez * ez, no + ee[0]])
				for gap in [3, 1]:  # DOS leaf sort 0x464d0 = Watcom qsort 0x5490d small path (n < 16): gap 3 over items 3, 6, 9.. then gap 1 insertion, far first; this fixes the order of equal distances
					var sp: int = gap
					while sp < ol.size():
						var sq: int = sp
						while sq > 0 and ol[sq][0] > ol[sq - gap][0]:
							var st: Array = ol[sq]; ol[sq] = ol[sq - gap]; ol[sq - gap] = st; sq -= gap
						sp += gap
				for oe in ol:
					if nq + nw + oe[1] < ORD_W: buf[row + nq + nw + oe[1]] = float(n_ord)
					n_ord += 1
				continue
			var a_first: bool = ((ly - int(nd[6])) * int(nd[4]) + int(nd[3]) * (lx - int(nd[5])) < 0) if kind == 0 else (int(nd[6]) < camz)
			var f: int = int(nd[7]) if a_first else int(nd[8]); var g: int = int(nd[8]) if a_first else int(nd[7])
			if g >= 0: stack.push_back(g * 2)
			stack.push_back((v >> 1) * 2 + 1)
			if f >= 0: stack.push_back(f * 2)
	ord_buf = buf; ord_upload(buf)
func ord_upload(buf: PackedFloat32Array) -> void:
	var im := Image.create_from_data(ORD_W, 49, false, Image.FORMAT_RF, buf.to_byte_array())
	if ordtex == null: ordtex = ImageTexture.create_from_image(im)
	else: ordtex.update(im)
	if mat != null: mat.set_shader_parameter("ordt", ordtex)
	if sm != null: sm.set_shader_parameter("ordt", ordtex)
var qdos_cb := PackedInt32Array(); var qdos_eb := PackedInt32Array()
func qdos_city() -> PackedInt32Array:  # whole city for qdos_frame: [w, h, nb, 98 cell offsets, cells, nb * (offset, nn, nQ, nW), block data]
	if not qdos_cb.is_empty(): return qdos_cb
	var a := PackedInt32Array([g_w, g_h, bsp.size()]); a.append_array(PackedInt32Array(CELL_ORD))
	for c in g_cells: a.append(int(c))
	var off: int = a.size() + bsp.size() * 4; var tb := PackedInt32Array(); var body := PackedInt32Array()
	for bi in bsp.size():
		var nn: int = bsp[bi]["nodes"].size()
		tb.append_array(PackedInt32Array([off + body.size(), nn, int(bsp[bi]["nQ"]) if nn > 0 else 0, int(bsp[bi]["nW"]) if nn > 0 else 0]))
		if nn > 0: body.append_array(qdos_nodes(bi))
	a.append_array(tb); a.append_array(body); qdos_cb = a
	return a
func qdos_all_ents() -> PackedInt32Array:  # [ncells, then per cell: key, count, count * (id, x, y, z - 2)]
	if not qdos_eb.is_empty(): return qdos_eb
	var a := PackedInt32Array([ent_cell.size()])
	for key in ent_cell:
		var bi: int = (int(g_cells[key]) & 0x7f) - 1; var no: int = g_blocks[bi]["o"].size() if bi >= 0 and bi < g_blocks.size() else 0
		a.append(key); a.append(ent_cell[key].size()); a.append_array(qdos_ents(key, no))
	qdos_eb = a
	return a
var wtab := true  # DOS table view transform for wall points (0x372c0 + 0x37368 + 0x373e0)
var doswall := true  # DOS integer wall rasteriser emulation (0x482fc + 0x425ec), NOTES 11-22 WALL COLUMN MATH
var dosfloor := true  # DOS integer floor filler (0x47d10 + 0x4a6e4 + 0x3c664), proven by tools/floorref.py; --nodosfloor = float floor
var floor_shift: int = 0
var floor_swap: bool = false
var floor_mir: bool = false
var sintab: PackedByteArray
func dsin(h: int) -> int:  # Q.EXE 0x36f14: quarter table 0x77964, 1441 shorts, sin * 2048, heading unit 1/16 deg
	if sintab.is_empty(): sintab = FileAccess.get_file_as_bytes("res://data/sintab.bin")
	h = posmod(h, 5760); var q: int = h / 1440; var r: int = h % 1440
	match q:
		0: return sintab.decode_s16(r * 2)
		1: return sintab.decode_s16((1440 - r) * 2)
		2: return -sintab.decode_s16(r * 2)
	return -sintab.decode_s16((1440 - r) * 2)
func rot(p: Vector2, r: int) -> Vector2:
	for i in posmod(r * rotdir, 4) * rotate: p = Vector2(512.0 - p.y, p.x)
	return p

func uv(f: int, t: int, u: float, v: float) -> Vector2:
	return Vector2(clampf(u, 0.001, 0.999), clampf(v, 0.001, 0.999))

## Block objects (12-byte recs x,y,z,0,type,size): Q.EXE 0x48c90 screen-aligned sprite, world size = sprite px * size / 64, anchor bottom centre.
func build_objs(d: Dictionary) -> ArrayMesh:
	var st := SurfaceTool.new(); st.begin(Mesh.PRIMITIVE_TRIANGLES); st.set_custom_format(0, SurfaceTool.CUSTOM_RGBA_FLOAT)
	var w: int = d["w"]; var h: int = d["h"]
	var cells: Array = d["cells"]; var blocks: Array = d["blocks"]; var spr: Array = d["spr"]; var sb: Array = d.get("sprbank", [0])
	for cy in h:
		for cx in w:
			var bi: int = (int(cells[cy * w + cx]) & 0x7f) - 1  # cell block N = file block N-1, 0 = empty (live table 0x7aeb8)
			if bi < 0: continue
			var b: Dictionary = blocks[bi]
			for oi in b["o"].size():
				var o: Array = b["o"][oi]
				var t: int = (int(o[4]) & 0xff) + (int(sb[int(o[3])]) if sb.size() > 1 and int(o[3]) >= 0 and int(o[3]) < sb.size() else 0)  # PCITY: sprite bank = record field 3 (Q.EXE table 0x7f360, decomp_q.c 39938)
				if t >= spr.size(): continue
				var r: Array = spr[t]
				if int(r[2]) == 0 or int(r[2]) > 127 or int(r[3]) > 127: continue  # Q.EXE 0x48c90 reads the bank entry h, w as SIGNED chars (decomp_q.c 41056-41058): a side over 127 goes negative, DOS draws nothing
				var k: float = float(o[5]) / 64.0 * S
				var hw: float = float(r[2]) * k * 0.5; var hh: float = float(r[3]) * k
				var c := Vector3(cx * 512.0 + float(o[0]), -float(o[2]), cy * 512.0 + float(o[1])) * S
				var u0: float = (float(r[0]) + 0.01) / 1024.0; var u1: float = (float(r[0]) + float(r[2]) - 0.01) / 1024.0
				var v0: float = (float(r[1]) + 0.01) / 1024.0; var v1: float = (float(r[1]) + float(r[3]) - 0.01) / 1024.0
				var Q := [[-hw, hh, u0, v0], [hw, hh, u1, v0], [hw, 0.0, u1, v1], [-hw, 0.0, u0, v1]]
				for i in [0, 1, 2, 0, 2, 3]: st.set_custom(0, Color(float(b["q"].size() + b["w"].size() + oi), float(spr[t + 1][0]) if t + 1 < spr.size() and int(spr[t + 1][2]) > 0 else -1.0, float(spr[t + 1][1]) if t + 1 < spr.size() else 0.0, 0)); st.set_color(Color(cx / 255.0, cy / 255.0, float(r[2]) / 255.0, float(r[3]) / 255.0)); st.set_uv(Vector2(float(r[0]), float(r[1]))); st.set_uv2(Vector2(float(o[5]) * signf(Q[i][0]), 1.0 if Q[i][1] > 0.0 else 0.0)); st.add_vertex(c)  # COLOR.ba = sprite w,h px; UV = atlas origin px; UV2 = (+-size, top)
	return st.commit()

var wtl_tex: ImageTexture = null; var wtl_map: Dictionary = {}; var wtl_rows: Array = []  # members: build() runs once per area, rows must stay valid for every mesh
func build(d: Dictionary) -> ArrayMesh:
	var st := SurfaceTool.new(); st.begin(Mesh.PRIMITIVE_TRIANGLES); st.set_custom_format(0, SurfaceTool.CUSTOM_RGBA_FLOAT); st.set_custom_format(1, SurfaceTool.CUSTOM_RGBA_FLOAT); st.set_custom_format(2, SurfaceTool.CUSTOM_RGBA_FLOAT); st.set_custom_format(3, SurfaceTool.CUSTOM_RGBA_FLOAT); st.set_custom(3, Color(0, 0, 0, 0))
	var w: int = d["w"]; var h: int = d["h"]
	var cells: Array = d["cells"]; var blocks: Array = d["blocks"]
	var cu := [Vector2(0, 0), Vector2(1, 0), Vector2(1, 1), Vector2(0, 1)]
	for cy in h:
		for cx in w:
			var c: int = int(cells[cy * w + cx])
			if (c & 0x7f) == 0: continue
			var b: Dictionary = blocks[(c & 0x7f) - 1]
			var r: int = (c >> 8) & 3
			var o := Vector2(cx * 512.0, cy * 512.0)
			for qi in b["q"].size():
				var q: Array = b["q"][qi]
				var P: Array = []
				for v in 4:
					var p: Vector2 = rot(Vector2(q[5 + v * 2], q[6 + v * 2]), r) + o
					P.append(Vector3(p.x, -float(q[3]), p.y) * S)
				var U: Array = []
				var ts: float = 64.0 * pow(2.0, float(int(q[4]) + floor_shift))
				var cell2 := Vector2(int(q[1][r]), int(q[0]))
				for v in 4:
					var wp := Vector2(P[v].x, P[v].z) / S / ts
					match (int(q[2]) + floor_rot) & 3:
						0: U.append(wp)
						1: U.append(Vector2(wp.y, -wp.x))
						2: U.append(-wp)
						3: U.append(Vector2(-wp.y, wp.x))
					if floor_mir: U[v].x = -U[v].x
					if floor_swap: U[v] = Vector2(U[v].y, U[v].x)
				for i in [0, 1, 2, 0, 2, 3]: st.set_custom(2, Color(float(qi), 0, 0, 0)); st.set_custom(0, Color(P[0].x, P[0].z, P[1].x, P[1].z)); st.set_custom(1, Color(P[2].x, P[2].z, P[3].x, P[3].z)); st.set_color(Color(cx / 255.0, cy / 255.0, 0, float(((int(q[2]) + floor_rot) & 3) + 4 * (int(q[4]) + floor_shift)) / 255.0)); st.set_uv(U[i]); st.set_uv2(cell2); st.add_vertex(P[i])
			for wi in b["w"].size():
				var wl: Array = b["w"][wi]
				var nseg: int = int(wl[0])
				var tx: Array = wl[8][r]
				var tkey := str(tx)  # wall.gdshader wtl: one row per unique texture list (0x42a44 texture lag)
				if not wtl_map.has(tkey): wtl_map[tkey] = wtl_rows.size(); wtl_rows.append(tx)
				var trow: float = float(wtl_map[tkey])
				var w0: Vector2 = (rot(Vector2(wl[4], wl[5]), r) + o) * S; var w1: Vector2 = (rot(Vector2(wl[4] + wl[1] * nseg, wl[5] + wl[2] * nseg), r) + o) * S
				for i in nseg:
					var a: Vector2 = rot(Vector2(wl[4] + wl[1] * i, wl[5] + wl[2] * i), r) + o
					var e: Vector2 = rot(Vector2(wl[4] + wl[1] * (i + 1), wl[5] + wl[2] * (i + 1)), r) + o
					var zb: float = -float(wl[6]); var zt: float = zb + float(wl[3])
					var f: int = 0; var t: int = 0
					var ti: int = nseg - 1 - i  # Q.EXE 0x487b8 stores wall points end -> start, tex k = k-th segment from the END, U runs end -> start
					if ti < tx.size(): f = int(tx[ti][0]); t = int(tx[ti][1])
					var rf: int = f; var rt: int = t  # wall seen from behind (two-sided): 0x487b8 swaps the point table, texture list stays -> tex k = k-th segment from the START
					if i < tx.size(): rf = int(tx[i][0]); rt = int(tx[i][1])
					var vt: float = 1.0 - float(wl[3]) / 64.0
					var P2 := [Vector3(a.x, zt, a.y) * S, Vector3(e.x, zt, e.y) * S, Vector3(e.x, zb, e.y) * S, Vector3(a.x, zb, a.y) * S]
					var U2 := [uv(f, t, 1, vt), uv(f, t, 0, vt), uv(f, t, 0, 1), uv(f, t, 1, 1)]
					# Q.EXE 0x482fc: wall skipped when its last point is left of its first on screen, unless flags[file*14+tile] & 2 (first tex entry); COLOR.b 0.5 = one-sided, 1 = two-sided
					var two: bool = false
					if tx.size() > 0 and d.has("wf") and int(tx[0][0]) < 15 and int(tx[0][1]) < 12: two = (int(d.get("wf2", d["wf"])[int(tx[0][0])][int(tx[0][1])]) & 2) != 0  # wf2: animated tiles read their flag past the table (cityexport.py)
					for k in [0, 1, 2, 0, 2, 3]: st.set_custom(3, Color(trow, (c & 0x7f) - 1, wi, 0)); st.set_custom(2, Color(float(b["q"].size() + wi), 1.0 if wl.size() > 9 and int(wl[9]) < 0 else 0.0, rt, rf)); st.set_custom(0, Color(w0.x, w0.y, w1.x, w1.y)); st.set_custom(1, Color(nseg, ti, wl[6] - wl[3], wl[6])); st.set_color(Color(cx / 255.0, cy / 255.0, ((ak_of.get(int(tx[0][0]) * 12 + int(tx[0][1]), -1) + 1) * 3 / 255.0) if tx.size() > 0 and ak_of.has(int(tx[0][0]) * 12 + int(tx[0][1])) else (1.0 if two else 0.5), k / 255.0)); st.set_uv(U2[k]); st.set_uv2(Vector2(t, f)); st.add_vertex(P2[k])
	var wim := Image.create(16, max(wtl_rows.size(), 1), false, Image.FORMAT_RGB8)
	for wr in wtl_rows.size():
		for wk2 in min(wtl_rows[wr].size(), 16): wim.set_pixel(wk2, wr, Color8(int(wtl_rows[wr][wk2][1]), int(wtl_rows[wr][wk2][0]), 0))
	wtl_tex = ImageTexture.create_from_image(wim)
	if mat != null: mat.set_shader_parameter("wtl", wtl_tex)
	return st.commit()

func _unhandled_input(e: InputEvent) -> void:
	if vmn != null: return
	if e is InputEventMouseMotion and Input.mouse_mode == Input.MOUSE_MODE_CAPTURED:
		yaw -= e.relative.x * 0.003; pitch = clampf(pitch - e.relative.y * 0.003, -1.5, 1.5)
		cam.rotation = Vector3(pitch, yaw, 0)
	elif e is InputEventKey and e.pressed and e.keycode == KEY_ESCAPE: get_tree().quit()

## --bake: save every area's meshes + editor preview materials (no DOS screen emulation, no distance shade) next to the area scenes; tools/areas.py bake wires them into the .tscn so the world shows in the Godot editor.
func bake_areas() -> void:
	var bd := "res://areas/%s/" % city; var n := 0
	var pm: ShaderMaterial = mat.duplicate(); pm.set_shader_parameter("prev", true); pm.set_shader_parameter("doswall", false); pm.set_shader_parameter("dosfloor", false); pm.set_shader_parameter("cam_cell", Vector2(-99.0, -99.0)); ResourceSaver.save(pm, bd + "_walls_preview.res")
	if sm != null:
		var ps: ShaderMaterial = sm.duplicate(); ps.set_shader_parameter("prev", true); ps.set_shader_parameter("grid", false); ps.set_shader_parameter("cam_cell", Vector2(-99.0, -99.0)); ResourceSaver.save(ps, bd + "_objs_preview.res")
	for an in area_cells:
		for nm in ["walls", "objs"]:
			var m: MeshInstance3D = an.get_node_or_null(nm)
			if m != null and m.mesh != null and m.mesh.get_surface_count() > 0: ResourceSaver.save(m.mesh, bd + "%s_%s.res" % [an.name, nm]); n += 1
	print("baked ", city, " meshes ", n)
var bake_pending: bool = "--bake" in OS.get_cmdline_user_args()
var vmn: Node = null
func vm_start() -> void:  # --vm [--shot=png --frames=N --vmkeys=frame:scanhex,... --vmseq=prefix --bg]
	vmn = load("res://vm.gd").new(); vmn.qdos = qdos_get()
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--shot="): vmn.shot = a.substr(7)
		elif a.begins_with("--frames="): vmn.frames = int(a.substr(9))
		elif a.begins_with("--vmseq="): vmn.seq = a.substr(8)
		elif a.begins_with("--vmkeys="):
			for k in a.substr(9).split(","): vmn.keys.append([int(k.split(":")[0]), k.split(":")[1].hex_to_int()])
		elif a == "--bg": DisplayServer.window_set_mode(DisplayServer.WINDOW_MODE_MINIMIZED)
	if not ("--bg" in OS.get_cmdline_user_args()): get_window().set_flag(Window.FLAG_NO_FOCUS, false); DisplayServer.window_set_mode(DisplayServer.WINDOW_MODE_WINDOWED); get_window().grab_focus()
	add_child(vmn)
func _process(dt: float) -> void:
	if vmn != null: return
	if bake_pending and area_map != null: bake_pending = false; bake_areas()
	if sw_dos != null: sweep_cmp()  # before this tick steps: the last tick is fully drawn only now (new 2D nodes show after the frame-end redraw flush)
	if play and not boot: play_tick(dt)  # before the uniforms below: they are made from the camera this tick sets
	if mat != null and cam != null:  # DOS floor filler inputs (Q.EXE 0x4a6e4): 0x7eabc = cos h * 2048, 0x7eab8 = -sin h * 2048 (h = yaw - 180 deg), 0x83224/8 = cam x,y, camz
		var hh := cam.rotation.y - PI; var hd16: int = posmod(int(round(rad_to_deg(hh) * 16.0)), 5760); var fcv := Vector4i(-dsin(hd16), dsin(hd16 + 1440), int(floor(cam.position.x / S)), int(floor(cam.position.z / S))); mat.set_shader_parameter("fcam", fcv); if sm != null: sm.set_shader_parameter("fcam", fcv); sm.set_shader_parameter("fcamz", int(round(-cam.position.y / S)))
		mat.set_shader_parameter("hdeg", hd16 >> 4); mat.set_shader_parameter("fcamz", int(round(-cam.position.y / S))); mat.set_shader_parameter("frow", frow); mat.set_shader_parameter("dosfloor", dosfloor); mat.set_shader_parameter("wtab", wtab)
	if far_cull and cam != null and cam.projection != Camera3D.PROJECTION_ORTHOGONAL:
		var cc := Vector2(floorf(cam.position.x / S / 512.0), floorf(cam.position.z / S / 512.0))
		if mat != null: mat.set_shader_parameter("cam_cell", cc)
		if painter and mat != null:
			vmg_ghost()
			bsp_order(int(floor(cam.position.x / S)), int(floor(cam.position.z / S)), int(round(-cam.position.y / S)), -dsin(posmod(int(round(rad_to_deg(cam.rotation.y - PI) * 16.0)), 5760)), dsin(posmod(int(round(rad_to_deg(cam.rotation.y - PI) * 16.0)), 5760) + 1440)); mat.set_shader_parameter("painter", true)
			if sm != null: sm.set_shader_parameter("painter", true)
			for ka in OS.get_cmdline_user_args():
				if ka.begins_with("--kil="): mat.set_shader_parameter("kil", Vector2i(int(ka.substr(6).split(",")[0]), int(ka.substr(6).split(",")[1])))
			if "--idv2" in OS.get_cmdline_user_args(): mat.set_shader_parameter("idv2", true)
			for kb in OS.get_cmdline_user_args():
				if kb.begins_with("--dbgk="): mat.set_shader_parameter("dbgk", int(kb.substr(7)))  # TEST
			if "--idv" in OS.get_cmdline_user_args():
				mat.set_shader_parameter("idv", true)
				if sm != null: sm.set_shader_parameter("idv", true)
		if sm != null: sm.set_shader_parameter("cam_cell", cc)
	if boot:  # DOS logos + title film first (boot.gd)
		if bootn == null: bootn = load("res://boot.gd").new(); bootn.fixed = (1.0 / 60.0) if shot != "" else 0.0; bootn.log = shot != ""; bootn.done.connect(func() -> void: boot = false); add_child(bootn)
	elif play: pass
	elif not top and shot == "":
		var v := Vector3(Input.get_axis(&"ui_left", &"ui_right"), 0, Input.get_axis(&"ui_up", &"ui_down"))
		if Input.is_physical_key_pressed(KEY_W): v.z -= 1
		if Input.is_physical_key_pressed(KEY_S): v.z += 1
		if Input.is_physical_key_pressed(KEY_A): v.x -= 1
		if Input.is_physical_key_pressed(KEY_D): v.x += 1
		cam.position += cam.global_transform.basis * v * dt * (60.0 if Input.is_physical_key_pressed(KEY_SHIFT) else 15.0)
	if skym != null: skym.set_shader_parameter("dx", float(4 * ((6000 - (posmod(roundi((rad_to_deg(cam.rotation.y) - 180.0) * 16.0), 5760) & 0xfff0) / 18) % 80)))  # Q.EXE 0x3f85c: Mode X sky, 4 px steps
	if em != null and sm != null:
		for u in ["pal", "shade", "grid", "anc", "fcam", "fcamz", "cam_cell", "ordt", "painter", "idv", "ws", "prev"]:
			var uv = sm.get_shader_parameter(u)
			if uv != null: em.set_shader_parameter(u, uv)
	if br_out != "": br_tick()
	n += 1
	if shot != "" and n == frames:
		if play: print("PLAY ", gst); RenderingServer.force_draw(false)  # a minimized window stops drawing after the first frames; force the current one
		get_viewport().get_texture().get_image().save_png(shot); get_tree().quit()

## --vmgpu: the translated DOS game (qdos.dll VM, ops 20-23) runs the logic; the GPU city renderer draws it from the game's own memory
## (camera x, y, z = dwords 0x83224 / 0x83228 / 0x8322c (VM peek 11-29: 0x83230 / 0x83234 are NOT the world position there), heading word 0x8362c, state word 0x836ea, banner word 0x836da). Outside driving
## (state != 2 or byte 0x83706 != 1) the DOS frame is shown. Tests: --vmkeys as --vm; with --shot the DOS frame of the same tick goes to <shot>_dos.png.
var vmg := false; var vmk: Array = []; var vmt: TextureRect = null; var vmi: Image = null; var vmx: ImageTexture = null; var vme := PackedInt32Array()
var vmkd: Dictionary = {}
const VSC := {KEY_ESCAPE: 0x01, KEY_ENTER: 0x1c, KEY_KP_ENTER: 0x1c, KEY_SPACE: 0x39, KEY_CTRL: 0x1d, KEY_ALT: 0x38, KEY_SHIFT: 0x2a, KEY_TAB: 0x0f, KEY_BACKSPACE: 0x0e, KEY_UP: 0x48, KEY_DOWN: 0x50, KEY_LEFT: 0x4b, KEY_RIGHT: 0x4d, KEY_0: 0x0b, KEY_MINUS: 0x0c, KEY_EQUAL: 0x0d, KEY_1: 0x02, KEY_2: 0x03, KEY_3: 0x04, KEY_4: 0x05, KEY_5: 0x06, KEY_6: 0x07, KEY_7: 0x08, KEY_8: 0x09, KEY_9: 0x0a, KEY_F1: 0x3b, KEY_F2: 0x3c, KEY_F3: 0x3d, KEY_F4: 0x3e, KEY_F5: 0x3f, KEY_F6: 0x40, KEY_F7: 0x41, KEY_F8: 0x42, KEY_F9: 0x43, KEY_F10: 0x44, KEY_Q: 0x10, KEY_W: 0x11, KEY_E: 0x12, KEY_R: 0x13, KEY_T: 0x14, KEY_Y: 0x15, KEY_U: 0x16, KEY_I: 0x17, KEY_O: 0x18, KEY_P: 0x19, KEY_A: 0x1e, KEY_S: 0x1f, KEY_D: 0x20, KEY_F: 0x21, KEY_G: 0x22, KEY_H: 0x23, KEY_J: 0x24, KEY_K: 0x25, KEY_L: 0x26, KEY_Z: 0x2c, KEY_X: 0x2d, KEY_C: 0x2e, KEY_V: 0x2f, KEY_B: 0x30, KEY_N: 0x31, KEY_M: 0x32}
static var vmg_city := ""; static var vmg_live := false; static var vmg_keep: Array = []  # city the VM asked for, VM already loaded, [gframe, n] across the scene reload
const VMCITY := ["CITY", "KCITY", "PCITY", "JCITY", "WCITY", "SCITY"]
const VMP := [0x83224, 4, 0x83228, 4, 0x8362c, -2, 0x8322c, 4, 0x836ea, -2, 0x836da, -2, 0x835cc, -2, 0x836d0, -2, 0x83706, 1, 0x836ca, -2]
func vmg_op(o: int, a: int, d: PackedInt32Array) -> PackedInt32Array:
	return qdos.call("order", PackedInt32Array(), d, PackedInt32Array([o, a, 0, -3, d.size(), 0, 0]))
func vmg_start() -> bool:
	var root := ProjectSettings.globalize_path("res://")
	var b := FileAccess.get_file_as_bytes(root.path_join("../ghidra/bin/q.bin")); var nb := b.size()
	if qdos_get() == null or nb == 0: print("VMG no qdos.dll or no q.bin"); return false
	while b.size() & 3: b.append(0)
	var dc := PackedInt32Array()
	for ch in root.path_join("../dos/Quarantine").simplify_path().to_utf8_buffer(): dc.append(ch)
	if not vmg_live:
		vmg_op(21, 0, dc)
		if vmg_op(20, nb, b.to_int32_array()).is_empty(): return false
		vmg_live = true
	var cl := CanvasLayer.new(); cl.layer = 60; add_child(cl)
	if vmg:  # banner layer (play_start makes it in the old play mode)
		var bl := CanvasLayer.new(); bl.layer = 2; add_child(bl); glab = TextureRect.new(); glab.texture_filter = CanvasItem.TEXTURE_FILTER_NEAREST; glab.set_anchors_preset(Control.PRESET_FULL_RECT); glab.stretch_mode = TextureRect.STRETCH_SCALE; glab.mouse_filter = Control.MOUSE_FILTER_IGNORE; bl.add_child(glab)
		gfont = FileAccess.get_file_as_bytes("res://data/boot/font.spr"); gpal = Image.load_from_file(ProjectSettings.globalize_path("res://data/%s_pal.png" % city))
	vmi =Image.create(320, 200, false, Image.FORMAT_RGBA8); vmx = ImageTexture.create_from_image(vmi)
	vmt = TextureRect.new(); vmt.texture = vmx; vmt.texture_filter = CanvasItem.TEXTURE_FILTER_NEAREST; vmt.stretch_mode = TextureRect.STRETCH_SCALE; vmt.expand_mode = TextureRect.EXPAND_IGNORE_SIZE; vmt.set_anchors_preset(Control.PRESET_FULL_RECT); vmt.mouse_filter = Control.MOUSE_FILTER_IGNORE; cl.add_child(vmt)
	return true
func vmg_tick(dt: float) -> bool:
	if vmt == null and not vmg_start(): play = false; vmg = false; return false
	gframe += 1
	for k in vmk:
		if int(k[0]) == gframe: vme.append(int(k[1])); vme.append(1)
		if int(k[0]) + 6 == gframe: vme.append(int(k[1])); vme.append(0)
	if shot == "":  # window keys -> scancode press / release events (set 1, same codes as --vmkeys); not used in shot runs
		for k in VSC:
			var kd := Input.is_physical_key_pressed(k)
			if kd != vmkd.get(k, false): vmkd[k] = kd; vme.append(VSC[k]); vme.append(1 if kd else 0)
	var o := vmg_op(22, 16 if shot != "" else clampi(int(round(dt * 1000.0)), 1, 100), vme); vme = PackedInt32Array()
	if o.size() < 64005: return false
	vmi.set_data(320, 200, false, Image.FORMAT_RGBA8, o.slice(0, 64000).to_byte_array())
	gst = vmg_op(23, 0, PackedInt32Array(VMP))
	if gst.size() > 9 and gst[8] == 1 and gst[9] >= 0 and gst[9] < 6 and VMCITY[gst[9]] != city and FileAccess.file_exists("res://data/%s.json" % VMCITY[gst[9]]):
		print("VMG city ", city, " -> ", VMCITY[gst[9]], " f ", gframe); vmg_city = VMCITY[gst[9]]; vmg_keep = [gframe, n + 1]; get_tree().reload_current_scene(); return false
	var drive: bool = gst.size() > 8 and (gst[4] == 2 or (gst[4] == 0 and gst[5] != 0)) and gst[8] == 1  # state word 0x836ea 2 = play; 0 with banner word 0x836da set = the frame loop draws the city under the banner
	vmt.self_modulate.a = 1.0 if (not drive or "--vmdos" in OS.get_cmdline_user_args()) else 0.0  # alpha, not visible: the first visible frame drew white (sweep f961)
	vmx.update(vmi)  # every tick, also hidden: a texture first updated the frame it is shown drew white (sweep f961)
	if OS.has_environment("VMG_MEMDUMP"):  # TEST VMG_MEMDUMP=<dir>:f1,f2 : first 4 MB of VM memory to <dir>/mem_<f>.bin (op 28)
		var md := OS.get_environment("VMG_MEMDUMP").rsplit(":", true, 1)
		if md.size() == 2 and str(gframe) in md[1].split(","):
			var mf := FileAccess.open(md[0] + "/mem_%d.bin" % gframe, FileAccess.WRITE)
			for mc in 64: mf.store_buffer(PackedByteArray(Array(vmg_op(28, 0, PackedInt32Array([mc * 65536, 65536])))))
			mf.close()
	for pa in OS.get_cmdline_user_args():  # TEST --vmpoke=frame:hexaddr:kind:value,... : write VM memory at that frame (kind 1 byte, 2 word, 4 dword)
		if pa.begins_with("--vmpoke="):
			for pk in pa.substr(9).split(","):
				var pf := pk.split(":")
				if pf.size() == 4 and int(pf[0]) == gframe: vmg_op(27, 0, PackedInt32Array([pf[1].hex_to_int(), int(pf[2]), int(pf[3])]))
	for pa in OS.get_cmdline_user_args():  # --vmpeek=hexaddr,... : s32 at each address, printed every 200 frames (address hunting)
		if pa.begins_with("--vmpeek=") and (gframe % maxi(1, int(OS.get_environment("VMPEEKN")) if OS.has_environment("VMPEEKN") else 200) == 0 or n + 1 == frames):
			var pq := PackedInt32Array()
			for px in pa.substr(9).split(","): pq.append(px.hex_to_int()); pq.append(4)
			print("VMPEEK ", gframe, " ", vmg_op(23, 0, pq))
	if sweep > 0 and (n + 1) % sweep == 0 and vmi != null:
		sw_dos = vmi.duplicate()
		if OS.has_environment("VMG_WORLD"):  # TEST: compare against the DOS world-only buffer instead of the page
			var wb := vmg_op(31, 0, PackedInt32Array())
			sw_dos = Image.create_from_data(320, 200, false, Image.FORMAT_RGBA8, wb.to_byte_array().slice(0, 256000)) if wb.size() == 64001 and wb[64000] != 0 else null
	if shot != "" and n + 1 == frames: print("VMG ", gst, " flips ", o[64004], " drive ", drive); vmi.save_png(shot.get_basename() + "_dos.png")
	if o[64000] != 0 and shot == "": get_tree().quit()
	return true

## --vmgpu dash: same fields as tools/tas.py 'one' (st['dash'], radar, steer, skyo) + tools/paritylib.py blips(), read live from VM memory; cab_draw() again when one changed.
const VMD := [0x81394, 2, 0x82344, 2, 0x82348, 2, 0x835ae, -2, 0x83238, 4, 0x7e9b8, -2, 0x7e9ba, -2, 0x7e9bc, -2, 0x7e9be, -2, 0x7e9c0, -2, 0x7e9c8, -2, 0x7e9ca, -2, 0x7e9cc, -2, 0x7e9ce, -2,
	0x7e9f6, -2, 0x7e9f2, -2, 0x7e9f4, -2, 0x7e9ec, -2, 0x7e9ee, -2, 0x7e9f0, -2, 0x7ea0c, -2, 0x82354, -2, 0x83588, -2, 0x7ea06, -2, 0x7ea14, -2, 0x7ea12, -2]
var vmh := 0
func vmg_blips() -> Array:
	var ix := PackedInt32Array(); var rq := PackedInt32Array(); var out: Array = []
	for k in 20: ix.append(0x82ea8 + 2 * k); ix.append(-2)
	for i in vmg_op(23, 0, ix):
		if i >= 0 and i < 400:
			var r: int = 0x7f9d8 + i * 0x7c; rq.append_array(PackedInt32Array([r, 4, r + 4, 4, r + 0x1c, -2, r + 0x20, -2, r + 0x40, -2]))
	var rr := vmg_op(23, 0, rq); var hd := posmod(gst[2], 5760); var f0 := -dsin(hd); var f1 := dsin(hd + 1440)
	for k in range(0, rr.size() - 4, 5):
		var ty := rr[k + 2]; var es := rr[k + 4]
		if es == 0 or es == 3 or not (ty == 3 or (ty == 4 and es == 2)): continue
		var rx := rr[k] - gst[0]; var ry := rr[k + 1] - gst[1]
		var dx: int = (-((f1 * rx + f0 * ry) >> 11)) / 64; var dy: int = (-((-f0 * rx + f1 * ry) >> 11)) / 64
		if dx > -12 and dx < 12 and dy > -11 and dy < 11: out.append([10 if ty == 4 else (8 + (1 if rr[k + 3] != 11 else 0)), dx + 0xc5, dy + 0x10])
	return out
func vmg_state() -> void:
	var v := vmg_op(23, 0, PackedInt32Array(VMD))
	if v.size() < 26 or cab_cl == null: return
	dmg_raw = gst[7] & 0xffff; odom = v[0]; gauge2 = v[1]; car_icon = v[2]; steer = v[3]
	var so := (v[4] >> 2) & 0xffff
	sky_off = maxi(0, so - 0x10000 if so >= 0x8000 else so)
	if skym != null: skym.set_shader_parameter("dy", float(sky_off))
	dash_st = {"money": [v[5], v[6], v[7], v[8], v[9]], "clock": [v[10], v[11], v[12], v[13]], "num": [v[14], v[15], v[16]], "cnt": [v[17], v[18], v[19]], "g34": v[20],
		"blink": 0x21 + v[21] + (1 if v[22] != 0 and v[23] == 0 else 0), "iconf": 1 if v[24] == -1 and (v[25] & 2) == 0 else 0}
	blips = vmg_blips()
	vmg_side()
	vmg_fare()
	var hh := hash(str([dmg_raw, hash(vmi.get_data()) if vmi != null and vmi.get_width() == 320 else 0, odom, gauge2, car_icon, wheel_frame(steer), dash_st, blips, fare_st, msg_st, wpn_st, int(fposmod(rad_to_deg(yaw) - 180.0 + 0.01, 360.0)) * 4 / 45]))
	var dbg_c := hh != vmh
	if hh != vmh: vmh = hh; cab_draw()
	if OS.has_environment("VMG_CABDBG") and absi(gframe - int(OS.get_environment("VMG_CABDBG"))) <= 2 and vmi != null: print("CABDBG f", gframe, " redraw ", dbg_c, " page ", vmi.get_pixel(260, 35), " cab a ", cab_img.get_pixel(260, 35).a8 if cab_img != null else -1, " ov ", (cab_wt.texture.get_image().get_pixel(260, 35) if cab_wt != null and cab_wt.texture != null else Color.MAGENTA), " vis ", cab_cl.visible if cab_cl != null else false, " vmt ", vmt.visible if vmt != null else false)  # TEST VMG_CABDBG=<frame>
	vmg_wallz(); vmg_ftile(); vmg_ents(); vmg_splats(); vmg_pal(); vmg_anim(); vmg_shade(); vmg_div(); vmg_sky(); vmg_stale(); vmg_walls(); vmg_fscroll(); vmg_bigw(); vmg_aflag(); vmg_ghost_u()
var vmqb := PackedByteArray()
func vmg_str(p: int) -> String:  # C string of the static q.bin image (file offset = address - 0x10000)
	if vmqb.is_empty(): vmqb = FileAccess.get_file_as_bytes(ProjectSettings.globalize_path("res://").path_join("../ghidra/bin/q.bin"))
	var o := p - 0x10000; var e := o
	if o < 0 or o >= vmqb.size(): return ""
	while e < vmqb.size() and vmqb[e] != 0: e += 1
	return vmqb.slice(o, e).get_string_from_ascii()
func vmg_fare() -> void:  # fare panel + message line from VM memory, same words as tools/tas.py st["fare"] / st["msg"]
	var v := vmg_op(23, 0, PackedInt32Array([0x77910, -2, 0x7ea10, -2, 0x7e9d4, -2, 0x7e9d6, -2, 0x7e9d8, -2, 0x7e9da, -2, 0x8355a, -2, 0x83556, -2, 0x83552, -2, 0x836e4, -2]))
	if v.size() < 10: return
	var q := vmg_op(23, 0, PackedInt32Array([0x778cc + 4 * clampi(v[0], 0, 15), 4, 0x7791c + 4 * clampi(v[6], 0, 63), 4]))
	if q.size() < 2: return
	fare_st = [vmg_str(q[0]) if v[0] >= 0 and v[0] < 16 else "", v[1] if v[0] != 0 else -1, v[2], v[3], v[4], v[5]]
	msg_st = [v[6], v[7], v[8], vmg_str(q[1]) if v[6] > 0 and v[6] < 64 else "", 1 if v[9] != 0 else 0]  # word 0x836e4 counts down every frame: only zero / not zero is drawn
var side_cl: CanvasLayer = null; var side_wt: TextureRect = null; var side_h := 0; var side_vb := Vector2i(37, 149)
var side2_cl: CanvasLayer = null; var side2_wt: TextureRect = null
func vmg_side2d(side: bool, pic: int = 0) -> void:  # 12-01: 2D drawn on the page in side view (pause text; the cab layer that carries it in front view is hidden): op 30 pixels from the game page, over the door picture
	if side2_cl != null: side2_cl.visible = side
	if not side or vmi == null: return
	var d2 := vmg_op(30, 0, PackedInt32Array([pic])); var pb := vmi.get_data(); var b := PackedByteArray(); b.resize(256000)
	if pb.size() != 256000: return
	for q in d2:
		b[q * 4] = pb[q * 4]; b[q * 4 + 1] = pb[q * 4 + 1]; b[q * 4 + 2] = pb[q * 4 + 2]; b[q * 4 + 3] = 255
	var im := Image.create_from_data(320, 200, false, Image.FORMAT_RGBA8, b)
	if side2_wt == null:
		side2_cl = CanvasLayer.new(); side2_cl.layer = cab_cl.layer + 1; add_child(side2_cl); side2_wt = TextureRect.new(); side2_wt.texture_filter = CanvasItem.TEXTURE_FILTER_NEAREST; side2_wt.set_anchors_preset(Control.PRESET_FULL_RECT); side2_wt.stretch_mode = TextureRect.STRETCH_SCALE; side2_wt.expand_mode = TextureRect.EXPAND_IGNORE_SIZE; side2_wt.mouse_filter = Control.MOUSE_FILTER_IGNORE; side2_wt.texture = ImageTexture.create_from_image(im); side2_cl.add_child(side2_wt)
	else: (side2_wt.texture as ImageTexture).update(im)
func vmg_side() -> void:  # view word 0x836d4: 0 / 1 = side view (keys F1 / F3, 0x3347c), 2 = front. Side: DOS copies the 64000 byte door picture [0x830f0] / [0x830f4] to the page (vga_BlitView 0x3b0a6), the view is drawn where it holds the key index
	var vw := vmg_op(23, 0, PackedInt32Array([0x836d4, -2, 0x830f0, 4, 0x830f4, 4, 0x7947e, -2, 0x79480, -2]))  # + view rows (view_SyncSize 0x3f4b0)
	var side: bool = vw.size() == 5 and (vw[0] == 0 or vw[0] == 1) and vw[1 + vw[0]] != 0
	cab_cl.visible = not side
	vmg_side2d(side, vw[1 + vw[0]] if side else 0)
	if str(gframe) == OS.get_environment("VMG_SWF"):  # TEST
		var tp := vmg_op(28, 0, PackedInt32Array([vw[1 + clampi(vw[0], 0, 1)], 64000])); var t2 := vmg_op(30, 0, PackedInt32Array()); var tc := 0
		for q in t2:
			if q % 320 >= 223 and q % 320 <= 242 and q / 320 >= 54 and q / 320 <= 97: tc += 1
		print("SIDET f", gframe, " vw ", vw, " door px (230,70) ", tp[70 * 320 + 230] if tp.size() == 64000 else -1, " (100,70) ", tp[70 * 320 + 100] if tp.size() == 64000 else -1, " 2d n ", t2.size(), " in box ", tc, " so ", sky_off)
		var tc2 := 0
		for q in t2:
			if q % 320 >= 240 and q % 320 <= 287 and q / 320 >= 29 and q / 320 <= 41: tc2 += 1
		print("SIDET2 side ", side, " pic (260,35) ", tp[35 * 320 + 260] if tp.size() == 64000 else -1, " 2d in cab box ", tc2, " live vw ", vmg_op(28, 0, PackedInt32Array([0x836d4, 2])), " cab z ", cab_cl.layer, " side_cl ", side_cl.layer if side_cl != null else -99, " side2 ", side2_cl.layer if side2_cl != null else -99, " ", side2_cl.visible if side2_cl != null else false)
	var vb := Vector2i(vw[3], vw[4]) if vw.size() == 5 and vw[4] > vw[3] else Vector2i(37, 149)
	if vb != side_vb:
		side_vb = vb
		if mat != null: mat.set_shader_parameter("vbot", vb.y); mat.set_shader_parameter("vtop", vb.x)
		if sm != null: sm.set_shader_parameter("vbot", vb.y)
		if em != null: em.set_shader_parameter("vbot", vb.y)
	if side_cl != null: side_cl.visible = side
	if not side: return
	var px := vmg_op(28, 0, PackedInt32Array([vw[1 + vw[0]], 64000])); var dac := vmg_op(26, 0, PackedInt32Array()); var tn: int = vb.x * 80; var bp := vmg_op(23, 0, PackedInt32Array([0x83120, 4])); var st := PackedInt32Array()
	if tn > 0 and bp.size() == 1 and bp[0] != 0:
		for p in 4: st.append_array(vmg_op(28, 0, PackedInt32Array([bp[0] + p * 16000, tn])))
	var b0: int = clampi(vb.y, 0, 200) * 80; var bn: int = 16000 - b0; var sb := PackedInt32Array()  # 12-01: rows from the view bottom down show the stale draw buffer too (c5 side view 242,199)
	if bn > 0 and bp.size() == 1 and bp[0] != 0:
		for p in 4: sb.append_array(vmg_op(28, 0, PackedInt32Array([bp[0] + p * 16000 + b0, bn])))
	if px.size() != 64000 or dac.size() != 768: return
	var h := hash(px) ^ hash(dac) ^ vb.x ^ hash(st) ^ hash(sb) ^ (vb.y << 9)
	if h == side_h and side_wt != null: return
	side_h = h; var key := int(OS.get_environment("VMSIDEKEY")) if OS.has_environment("VMSIDEKEY") else 0; var b := PackedByteArray(); b.resize(256000)
	if OS.has_environment("VMSIDEKEY"): var sf := FileAccess.open("res://native/vmout/gpu/side.bin", FileAccess.WRITE); sf.store_buffer(px.to_byte_array()); sf.store_buffer(dac.to_byte_array()); sf.close()
	for i in 64000:
		var c := px[i]; var lo: bool = bn > 0 and i >= b0 * 4 and sb.size() == bn * 4; var op := c != key or i < tn * 4 or lo
		if c == key and lo: c = sb[(i & 3) * bn + (i >> 2) - b0]
		elif c == key and op and st.size() == tn * 4: c = st[(i & 3) * tn + (i >> 2)]  # DOS shows the draw buffer wherever the door picture holds the key; above the view top that buffer is stale (pixel 319,29 = index 64)
		b[i * 4] = dac[c * 3]; b[i * 4 + 1] = dac[c * 3 + 1]; b[i * 4 + 2] = dac[c * 3 + 2]; b[i * 4 + 3] = 255 if op else 0
	var im := Image.create_from_data(320, 200, false, Image.FORMAT_RGBA8, b)
	if side_wt == null:
		side_cl = CanvasLayer.new(); side_cl.layer = cab_cl.layer; add_child(side_cl); side_wt = TextureRect.new(); side_wt.texture_filter = CanvasItem.TEXTURE_FILTER_NEAREST; side_wt.set_anchors_preset(Control.PRESET_FULL_RECT); side_wt.stretch_mode = TextureRect.STRETCH_SCALE; side_wt.mouse_filter = Control.MOUSE_FILTER_IGNORE; side_cl.add_child(side_wt); side_wt.texture = ImageTexture.create_from_image(im)
	else: (side_wt.texture as ImageTexture).update(im)
var vmph := 0
const SHMAP := [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2, 2, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 5, 5, 5, 6, 6, 7, 7, 7, 7, 8, 8, 9, 9, 10, 11, 12, 13, 13, 14, 14, 15, 15, 15]  # Q.EXE 0x7943a
var vmshser := -1; var vmshh := 0; var vmskh := 0
func vmg_bytes(v: PackedInt32Array) -> PackedByteArray:
	var by := PackedByteArray(); by.resize(v.size())
	for k in v.size(): by[k] = v[k]
	return by
var g_d: Dictionary = {}
var g_wmi: MeshInstance3D = null
var g_wam: Array = []
func vmg_wallz() -> void:  # wall z of the shown frame (WCITY door walls move): qgame.c op 32 = per block 1..127 [n, (z, word +16) * n], captured at the end of city_Render; R = z - built z (g_blocks wall [6], static), G = 1 when word +16 < 0 (wall_DrawMultiTex; the door script flips it) -> wall.gdshader wdz (x = wall, y = block), no mesh rebuild
	var nb := g_blocks.size(); var k := 0
	if nb == 0 or mat == null: return
	var v := vmg_op(32, 0, PackedInt32Array())
	if v.is_empty(): return
	var buf := PackedFloat32Array(); buf.resize(64 * 128 * 2)
	for n in mini(nb, 127):
		if k >= v.size(): break
		var c: int = v[k]; var ws: Array = g_blocks[n]["w"]; var live: bool = c == ws.size()
		if n == 64 and OS.has_environment("VMG_WZDBG") and absi(gframe - int(OS.get_environment("VMG_WZDBG"))) <= 3: print("WZDBG f", gframe, " c ", c, " ws ", ws.size(), " v ", v.slice(k + 1, k + 1 + c * 2), " built ", ws.map(func(x): return x[6]))  # TEST VMG_WZDBG
		for w in mini(ws.size(), 64):
			var i := (n * 64 + w) * 2; buf[i] = float(v[k + 1 + w * 2] - int(ws[w][6])) if live else 0.0; buf[i + 1] = 1.0 if (v[k + 2 + w * 2] < 0 if live else (ws[w].size() > 9 and int(ws[w][9]) < 0)) else 0.0
		k += 1 + c * 2
	if buf == wdzb: return
	wdzb = buf; var im := Image.create_from_data(64, 128, false, Image.FORMAT_RGF, buf.to_byte_array())
	if wdzt == null: wdzt = ImageTexture.create_from_image(im)
	else: wdzt.update(im)
	mat.set_shader_parameter("wdz", wdzt); mat.set_shader_parameter("wdzon", true)
func vmg_ftile() -> void:  # floor / roof tile of the shown frame from the DOS draw list: qgame.c op 33 = 49 view rows x 32 quads (tile + 1, 0 = none; stale rotation word 0x91416 of animated blocks) -> wall.gdshader ftl
	if mat == null: return
	var v := vmg_op(33, 0, PackedInt32Array())
	if v.size() != 49 * 32 or v == ftlv: return
	ftlv = v; var by := PackedByteArray(); by.resize(49 * 32)
	for k in 49 * 32: by[k] = v[k]
	var im := Image.create_from_data(32, 49, false, Image.FORMAT_R8, by)
	if ftlt == null: ftlt = ImageTexture.create_from_image(im)
	else: ftlt.update(im)
	mat.set_shader_parameter("ftl", ftlt); mat.set_shader_parameter("ftlon", true)
var ftlv := PackedInt32Array(); var ftlt: ImageTexture = null
var wdzb := PackedFloat32Array(); var wdzt: ImageTexture = null
var bigt: ImageTexture = null
var bigon := false
func vmg_bigw() -> void:  # frame with a wall column >= 1200 px: VM memory of that render (qgame.c op 35) -> wall.gdshader memt (4096 x 4096 R8, texel = address), bigw
	if mat == null: return
	var v := vmg_op(35, 0, PackedInt32Array())
	if v.size() != 0x400000:
		if bigon: mat.set_shader_parameter("bigw", false); bigon = false
		return
	var im := Image.create_from_data(4096, 4096, false, Image.FORMAT_R8, v.to_byte_array())
	if bigt == null: bigt = ImageTexture.create_from_image(im); mat.set_shader_parameter("memt", bigt)
	else: bigt.update(im)
	mat.set_shader_parameter("bigw", true); bigon = true
var ak_of := {}; var ak_ft: Array = []  # 12-01 FIX 12: animated wall tile (wf & 4), key file * 12 + tile -> anim id k (scan order, first 30; block loader file byte 0xff - k)
func anim_fl(d: Dictionary) -> void:  # back-face flag of an animated first tile = live byte past the table, 0x7f3a8 + (0xff - k) * 14 + tile (decomp_q.c 40733, 40925): wall COLOR.b = (k + 1) * 3 / 255 -> wall.gdshader atwo[k]; start value = wf2
	ak_of = {}; ak_ft = []; var fl := PackedInt32Array(); fl.resize(30); fl.fill(0)
	for f in 15:
		for t in 12:
			if (int(d["wf"][f][t]) & 4) != 0 and ak_ft.size() < 30: ak_of[f * 12 + t] = ak_ft.size(); fl[ak_ft.size()] = int(d.get("wf2", d["wf"])[f][t]); ak_ft.append(t)
	mat.set_shader_parameter("atwo", fl)
func vmg_aflag() -> void:  # live flag bytes of the animated tiles (JCITY (0,9) changes while driving: ctrl_3b c3 f5441-5520 wall 23 of block 43)
	if mat == null or ak_ft.is_empty(): return
	var q := PackedInt32Array()
	for k in ak_ft.size(): q.append(0x7f3a8 + (0xff - k) * 14 + int(ak_ft[k])); q.append(1)
	var v := vmg_op(23, 0, q)
	if v.size() != ak_ft.size(): return
	var fl := PackedInt32Array(); fl.resize(30); fl.fill(0)
	for k in v.size(): fl[k] = v[k] & 0xff
	mat.set_shader_parameter("atwo", fl)
func vmg_fscroll() -> void:  # live floor scroll: counter u16 0x83564, flag byte per floor tile 0x836ee (bit 1 u, bit 2 v)
	if mat == null: return
	var q := PackedInt32Array([0x83564, 2])
	for k in 15: q.append(0x836ee + k); q.append(1)
	var v := vmg_op(23, 0, q)
	if v.size() != 16: return
	mat.set_shader_parameter("fscroll", v[0] & 0xffff); mat.set_shader_parameter("fsf", Array(v.slice(1)))
var vmwlh := 0
func vmg_walls() -> void:  # live wall tiles: bank ptr u32 0x7f348 + 4f (15 files), bank + 1 + 4t = (w, h, u16 offset), pixels column-major (spr_LoadBankTransposed, wall draw decomp_q.c 40806) -> mat "tex" rows 0-14 (row 15 floor stays)
	if mat == null: return
	var q := PackedInt32Array()
	for f in 15: q.append(0x7f348 + 4 * f); q.append(4)
	var bp := vmg_op(23, 0, q); var hd: Array = []; var all := PackedInt32Array(bp)
	if bp.size() != 15: return
	for f in 15:
		var h := vmg_op(28, 0, PackedInt32Array([bp[f], 65]))
		if bp[f] == 0 or h.size() != 65: return
		hd.append(h); all.append_array(h); all.append_array(vmg_op(23, 0, PackedInt32Array([bp[f] + 2000, 4, bp[f] + 30000, 4])))
	if hash(all) == vmwlh and not OS.has_environment("VMG_WALLALL"): return
	vmwlh = hash(all)
	var at := (mat.get_shader_parameter("tex") as ImageTexture).get_image(); var nt := 0
	for f in 15:
		var hf: PackedInt32Array = hd[f]
		for k in 12:
			var w := hf[1 + 4 * k]; var hh := hf[2 + 4 * k]; var off := hf[3 + 4 * k] | (hf[4 + 4 * k] << 8)
			if w != 64 or hh != 64: continue
			var px := vmg_op(28, 0, PackedInt32Array([bp[f] + off, 4096]))
			if px.size() != 4096: continue
			var o := PackedByteArray(); o.resize(4096)
			for i in 4096: o[(i & 63) * 64 + (i >> 6)] = px[i]
			var ti := Image.create_from_data(64, 64, false, Image.FORMAT_L8, o)
			if ti.get_format() != at.get_format(): ti.convert(at.get_format())
			at.blit_rect(ti, Rect2i(0, 0, 64, 64), Vector2i(k * 64, f * 64)); nt += 1
	mat.set_shader_parameter("tex", ImageTexture.create_from_image(at))
	if OS.has_environment("VMG_ENTS"): print("VMG walls f ", gframe, " tiles ", nt)
func vmg_shade() -> void:  # live shade tables: world 16 x 256 at ptr u32 0x83890 (rows through SHMAP -> "shade" 256 x 64), entity sets ptr u32 0x82750 + 4i x8 + world -> "elut" 256 x 144
	if sm == null or mat == null: return
	var bl := vmg_op(36, vmshser, PackedInt32Array())  # FIX 10: tables as the shown frame's city_Render used them (qgame.c vm_shcap), not live
	if bl.size() != 1 + 74 + 36864 + 16384: return
	vmshser = bl[0]; var pt := bl.slice(1, 10); var rp := bl.slice(10, 75); var all := bl.slice(75, 75 + 36864); var rows := bl.slice(75 + 36864)
	var hh := hash([all, rp])
	if hh == vmshh: return
	vmshh = hh; var by := vmg_bytes(all); var sh := PackedByteArray()
	for r in SHMAP: sh.append_array(by.slice(32768 + r * 256, 32768 + r * 256 + 256))
	var st := ImageTexture.create_from_image(Image.create_from_data(256, 64, false, Image.FORMAT_L8, sh))
	mat.set_shader_parameter("shade", st); var so := PackedByteArray()
	for i in 64:  # object rows: live pointers 0x82770 (rows of the world table, or elsewhere)
		so.append_array(vmg_bytes(rows.slice(i * 256, i * 256 + 256)))
	sm.set_shader_parameter("shade", ImageTexture.create_from_image(Image.create_from_data(256, 64, false, Image.FORMAT_L8, so)) if so.size() == 16384 else st)
	if em != null: em.set_shader_parameter("elut", ImageTexture.create_from_image(Image.create_from_data(256, 144, false, Image.FORMAT_L8, by)))
	if OS.has_environment("VMG_ENTS"): print("VMG shade f ", gframe, " new tables div ", rp[0])
var vmdvv := PackedInt32Array()
func vmg_div() -> void:  # FIX 10c: shade divisor of the shown frame (qgame.c vm_dvcap, op 37): entry value, exit value, view cells whose objects drew after the first wall
	var v := vmg_op(37, 0, PackedInt32Array())
	if v.size() != 52 or v == vmdvv or v[0] <= 0 or v[1] <= 0: return
	vmdvv = v
	for m in [mat, sm]:
		if m != null: m.set_shader_parameter("sdiv", v[0]); m.set_shader_parameter("sdiv2", v[1])
	var dvx := OS.get_environment("VMG_DIVX")  # TEST: "mat" / "sm" = that material ignores the entry divisor
	if dvx == "mat" and mat != null: mat.set_shader_parameter("sdiv", v[1])
	if dvx == "sm" and sm != null: sm.set_shader_parameter("sdiv", v[1])
	if sm != null: sm.set_shader_parameter("dvc", v.slice(3))
	if OS.has_environment("VMG_ENTS"): print("VMG div f ", gframe, " ", v[0], " ", v[1], " mixed ", v[2])
var stl_t: ImageTexture
var stl_on := false
func vmg_stale() -> void:  # 12-01 FIX 13: sky_BlitModeX 0x3f85c writes sky rows only while row < 100 - max(0, s16(0x83238 >> 2)); rows from there to 99 keep the old draw buffer = op 31 picture of the shown frame, sky.gdshader "stl"
	if skym == null: return
	if sky_off <= 0:
		if stl_on: stl_on = false; skym.set_shader_parameter("stlon", false)
		return
	var wb := vmg_op(31, 0, PackedInt32Array())
	if wb.size() != 64001: return
	var im := Image.create_from_data(320, 200, false, Image.FORMAT_RGBA8, wb.slice(0, 64000).to_byte_array())
	if stl_t == null:
		stl_t = ImageTexture.create_from_image(im); skym.set_shader_parameter("stl", stl_t)
	else: stl_t.update(im)
	if not stl_on: stl_on = true; skym.set_shader_parameter("stlon", true)
var gh_mi: MeshInstance3D
var gh_mat: ShaderMaterial
var gh_h := 0
var gh_w := PackedInt32Array()
var gh_o := Vector2i(-9999, -9999)
func gh_word(cx: int, cy: int) -> int:  # cell word; outside the map = the word DOS reads there (vmg_ghost), 0 when none
	if cx >= 0 and cy >= 0 and cx < g_w and cy < g_h: return int(g_cells[cy * g_w + cx])
	var lx: int = cx - gh_o.x; var ly: int = cy - gh_o.y
	return gh_w[ly * 7 + lx] if gh_w.size() == 49 and lx >= 0 and ly >= 0 and lx < 7 and ly < 7 else 0
func vmg_ghost() -> void:  # 12-01 FIX 14: city_Render 0x4736c reads cell words at grid [0x830a8] + (x + w * y) * 2 with no range check; a camera window that leaves the map draws the blocks those memory words name -> ghost mesh of the 7 x 7 window (in-map cells 0), cells local 0..6
	if str(gframe) == OS.get_environment("VMG_SWF"): print("GHOST0 f", gframe, " mat ", mat != null, " cam ", cam != null, " vmg ", vmg, " gd ", g_d.size())  # TEST
	if mat == null or cam == null or not vmg or g_d.is_empty(): return
	var ccx: int = int(floor(cam.position.x / S / 512.0)); var ccy: int = int(floor(cam.position.z / S / 512.0))
	if ccx >= 3 and ccy >= 3 and ccx + 3 < g_w and ccy + 3 < g_h:
		if gh_mi != null: gh_mi.visible = false
		gh_w = PackedInt32Array()
		return
	var gp := vmg_op(23, 0, PackedInt32Array([0x830a8, 4])); var ws := PackedInt32Array(); ws.resize(49)
	if gp.size() != 1 or gp[0] == 0: return
	for ly in 7:
		var ga: int = gp[0] + ((ccx - 3) + g_w * (ccy - 3 + ly)) * 2
		if ga < 0x10000 or ga > 0x3f0000: continue
		var rb := vmg_op(28, 0, PackedInt32Array([ga, 14]))
		if rb.size() != 14: continue
		for lx in 7:
			var wv: int = rb[lx * 2] | (rb[lx * 2 + 1] << 8); var ox: int = ccx - 3 + lx; var oy: int = ccy - 3 + ly
			if (ox < 0 or oy < 0 or ox >= g_w or oy >= g_h) and (wv & 0x7f) - 1 < g_blocks.size(): ws[ly * 7 + lx] = wv
	var o := Vector2i(ccx - 3, ccy - 3); var h: int = hash(ws) ^ hash(o)
	gh_w = ws; gh_o = o
	if gh_mi == null:
		gh_mi = MeshInstance3D.new(); gh_mat = mat.duplicate(); gh_mi.material_override = gh_mat; gh_mi.extra_cull_margin = 16384.0; add_child(gh_mi); gh_h = h + 1
	if h != gh_h:
		gh_h = h; var d2: Dictionary = g_d.duplicate(); d2["w"] = 7; d2["h"] = 7; d2["cells"] = Array(ws); gh_mi.mesh = build(d2)
	gh_mi.visible = true; gh_mi.position = Vector3(o.x * 512.0 * S, 0.0, o.y * 512.0 * S)
	if str(gframe) == OS.get_environment("VMG_SWF"): print("GHOST f", gframe, " o ", o, " words ", ws, " surf ", gh_mi.mesh.get_surface_count() if gh_mi.mesh != null else -1, " aabb ", gh_mi.mesh.get_aabb() if gh_mi.mesh != null else AABB(), " pos ", gh_mi.position, " cam ", cam.position, " fcam ", mat.get_shader_parameter("fcam"), " cc ", mat.get_shader_parameter("cam_cell"), " nb ", g_blocks.size())  # TEST
	vmg_ghost_u()
func vmg_ghost_u() -> void:  # ghost material = this frame's wall material with the camera moved into window cells
	if gh_mi == null or not gh_mi.visible or mat == null: return
	for u in mat.shader.get_shader_uniform_list(): gh_mat.set_shader_parameter(u["name"], mat.get_shader_parameter(u["name"]))
	var fc = mat.get_shader_parameter("fcam")
	if fc is Vector4i: gh_mat.set_shader_parameter("fcam", Vector4i(fc.x, fc.y, fc.z - gh_o.x * 512, fc.w - gh_o.y * 512))
	gh_mat.set_shader_parameter("cam_cell", Vector2(3.0, 3.0))
func vmg_sky() -> void:  # live sky: ptr u32 0x83108 = rows 0..99 as 4 planes of 8000 bytes, rows 100..199 = fill index byte 0x83703; sky.gdshader looks the index up in the live "pal"
	if skym == null or sm == null: return
	var p := vmg_op(23, 0, PackedInt32Array([0x83108, 4, 0x83703, 1]))
	if p.size() != 2 or p[0] == 0: return
	var b := vmg_op(28, 0, PackedInt32Array([p[0], 32000]))
	if b.size() != 32000 or hash(b) + p[1] == vmskh: return
	vmskh = hash(b) + p[1]; var by := PackedByteArray(); by.resize(64000); by.fill(p[1])
	for pl in 4:
		for k in 8000: by[(k / 80) * 320 + (k % 80) * 4 + pl] = b[pl * 8000 + k]
	skym.set_shader_parameter("skyi", ImageTexture.create_from_image(Image.create_from_data(320, 200, false, Image.FORMAT_L8, by)))
	skym.set_shader_parameter("pal", sm.get_shader_parameter("pal")); skym.set_shader_parameter("live", true)
	if OS.has_environment("VMG_ENTS"): print("VMG sky f ", gframe, " new sky fill ", p[1])
func vmg_pal() -> void:  # qgame.c op 26: live DAC (colour cycling, flashes, fades) into the "pal" texture all world materials share. NOT covered: cab / dash / sky / splat pictures (colours baked into their PNGs)
	var v := vmg_op(26, 0, PackedInt32Array())
	if v.size() != 768 or hash(v) == vmph or sm == null: return
	var pt := sm.get_shader_parameter("pal") as ImageTexture
	if pt == null: return
	var im := pt.get_image(); var w := im.get_width(); var first := vmph == 0; var nd := 0
	for i in mini(256, w):
		var c := Color8(v[i * 3], v[i * 3 + 1], v[i * 3 + 2])
		if not im.get_pixel(i, 0).is_equal_approx(c): nd += 1; im.set_pixel(i, 0, c)
	vmph = hash(v)
	if first or OS.has_environment("VMG_ENTS"): print("VMG pal f ", n, " size ", im.get_size(), " fmt ", im.get_format(), " changed ", nd)
	if nd > 0: pt.update(im)
var vmsh := 0; var vms_img: Image; var vms_j: Array = []; var vms_tr: TextureRect
func vmg_splats() -> void:  # qgame.c op 25 -> DAMAGE.SPR frames over the 3D view, under the cab (same blit as the --splat= path in _ready)
	var v := vmg_op(25, 0, PackedInt32Array())
	if v.size() < 1 or (hash(v) == vmsh and vms_tr != null): return
	vmsh = hash(v)
	if OS.has_environment("VMG_ENTS"): print("VMG splat f ", n, " ", v)
	if vms_tr == null:
		vms_img = Image.load_from_file(ProjectSettings.globalize_path("res://data/%s_damage.png" % city))
		if vms_img == null: return
		vms_img.convert(Image.FORMAT_RGBA8); vms_j = JSON.parse_string(FileAccess.get_file_as_string("res://data/damage.json"))
		var l := CanvasLayer.new(); l.layer = 0; add_child(l)
		vms_tr = TextureRect.new(); vms_tr.texture_filter = CanvasItem.TEXTURE_FILTER_NEAREST; vms_tr.set_anchors_preset(Control.PRESET_FULL_RECT); vms_tr.stretch_mode = TextureRect.STRETCH_SCALE; vms_tr.mouse_filter = Control.MOUSE_FILTER_IGNORE; l.add_child(vms_tr)
	var so := Image.create(320, 200, false, Image.FORMAT_RGBA8)
	for k in v[0]:
		var f: int = v[1 + k * 3]
		if f < 0 or f >= vms_j.size(): continue
		var e: Array = vms_j[f]; so.blend_rect(vms_img, Rect2i(int(e[0]), 0, int(e[1]), int(e[2]) + 1), Vector2i(v[2 + k * 3] - (int(e[1]) >> 1), v[3 + k * 3] - (int(e[2]) >> 1)))
	vms_so = so; vms_sr = so.get_used_rect()  # FIX 19
	if vms_tr.texture == null: vms_tr.texture = ImageTexture.create_from_image(so)
	else: (vms_tr.texture as ImageTexture).update(so)
	if OS.has_environment("VMG_ENTS") and v[0] > 0: so.save_png(OS.get_environment("VMG_ENTS")); print("VMG splat img ", so.get_format(), " ", vms_img.get_format(), " ", vms_img.get_size(), " used ", so.get_used_rect())
var vms_so: Image = null
var vms_sr := Rect2i()
var vmeh := 0
func vmg_ents() -> void:  # qgame.c op 24 -> ents (same dicts as tools/entsync.py ents()), mesh again when the list changed
	var v := vmg_op(24, 0, PackedInt32Array())
	if OS.has_environment("VMG_ENTS") and n % 500 == 0: print("VMG op24 f ", n, " size ", v.size(), " sm ", sm != null, " head ", v.slice(0, 2))
	if v.size() < 2 or hash(v) == vmeh or sm == null: return
	vmeh = hash(v); ents = []; var i := 2
	for e in v[0]:
		var ps: Array = []
		for k in v[i + 6]:
			var o := i + 7 + k * 12; var nm := ""
			for c in 8:
				if v[o + c] != 0: nm += char(v[o + c])
			ps.append([nm, v[o + 8], v[o + 9], v[o + 10], v[o + 11]])
		ents.append({"x": v[i], "y": v[i + 1], "z": v[i + 2], "size": v[i + 3], "shade": v[i + 4], "mirror": v[i + 5], "parts": ps}); i += 7 + v[i + 6] * 12
	if OS.has_environment("VMG_ENTS"): print("VMG ents f ", n, " ", v[0], " unknown banks ", v[1], " ", ents)
	setup_ents()

## --play: DOS gameplay (port/native/qgame.c = Q.EXE player task; plan + addresses port/GAMEPLAY.md). Logic runs at --gfps (default 30), DOS frame divisor word 0x83580 = 0.77 * fps.
## --playkeys=<scancode>@<from>-<to>,... holds keys by logic frame (tests). With --shot: one logic tick per rendered frame.
var boot := false; var bootn: Node = null
var play := false; var gfps := 30.0; var gacc := 0.0; var gst := PackedInt32Array(); var gframe := 0; var gkeys: Array = []; var glab: TextureRect = null; var gbs := -1; var gfont := PackedByteArray(); var gpal: Image = null
const GSC := {KEY_UP: 0x48, KEY_DOWN: 0x50, KEY_LEFT: 0x4b, KEY_RIGHT: 0x4d, KEY_ALT: 0x38, KEY_W: 0x48, KEY_S: 0x50, KEY_A: 0x4b, KEY_D: 0x4d}
func play_start() -> bool:
	if qdos_get() == null: return false
	var img := FileAccess.get_file_as_bytes(ProjectSettings.globalize_path("res://") + "../ghidra/bin/q.bin")  # DOS image (data tables); TODO: read the user's Q.EXE instead
	if img.is_empty(): print("PLAY no q.bin"); return false
	var nb := img.size(); img.resize((nb + 3) & ~3); var ia := img.to_int32_array()
	var ok: PackedInt32Array = qdos.call("order", PackedInt32Array(), ia, PackedInt32Array([0, nb, 0, -3, ia.size(), 0, 0]))
	if ok.is_empty() or ok[0] != 1: print("PLAY image load failed"); return false
	var cw := PackedInt32Array([g_w, g_h, g_blocks.size()])  # qgame.c qc_set layout: walls for move_Collide
	for fr in range(15):
		for ft in range(12): cw.append(int(g_wf[fr][ft]) if fr < g_wf.size() and ft < g_wf[fr].size() else 0)
	for cv in g_cells: cw.append(int(cv))
	for bl in g_blocks:
		var ws: Array = bl["w"]; cw.append(ws.size())
		for wl in ws:
			for wi in [0, 1, 2, 3, 4, 5, 6, 9]: cw.append(int(wl[wi]))
			for si in 4:
				var te: Array = wl[8][si] if si < wl[8].size() else []
				if te.size() > 0: cw.append(int(te[0][0])); cw.append(int(te[0][1]))
				else: cw.append(0); cw.append(0)
	var nwall: PackedInt32Array = qdos.call("order", PackedInt32Array(), cw, PackedInt32Array([4, 0, 0, -3, cw.size(), 0, 0]))
	print("PLAY walls ", nwall)
	var h16: int = posmod(int(round(rad_to_deg(cam.rotation.y - PI) * 16.0)), 5760)
	var sx := int(floor(cam.position.x / S)); var sy := int(floor(cam.position.z / S)); var haspos := false
	for ua in OS.get_cmdline_user_args():
		if ua.begins_with("--pos="): haspos = true
	if not haspos: sx = -1; sy = max(0, ["CITY", "KCITY", "PCITY", "JCITY", "WCITY", "SCITY"].find(city))  # DOS player_SetStart 0x3761c: level table 0x792e0; city order = .blk name table 0x72ee8
	qdos.call("order", PackedInt32Array(), PackedInt32Array([0]), PackedInt32Array([1, sx, sy, -3, 1, h16, 0]))
	var oda := PackedInt32Array()  # G2 object hit: OBJn.DAT (obj_LoadDat 0x32190), city blob and object (x, y, page, frame) table for city_ObjRecords in qgame.c
	for ob8 in FileAccess.get_file_as_bytes(ProjectSettings.globalize_path("res://data/OBJ%d.DAT" % max(0, ["CITY", "KCITY", "PCITY", "JCITY", "WCITY", "SCITY"].find(city)))): oda.append(int(ob8))
	if oda.size() > 0: qdos.call("order", PackedInt32Array(), oda, PackedInt32Array([5, 0, 0, -3, oda.size(), 0, 0]))
	var qcb := qdos_city(); qdos.call("order", PackedInt32Array(), qcb, PackedInt32Array([6, 0, 0, -3, qcb.size(), 0, 0]))
	var ot := PackedInt32Array([g_blocks.size()]); var ot2 := PackedInt32Array()
	for bl in g_blocks:
		ot.append(1 + g_blocks.size() + ot2.size()); ot2.append(bl["o"].size())
		for oo in bl["o"]: ot2.append_array(PackedInt32Array([int(oo[0]), int(oo[1]), int(oo[3]), int(oo[4])]))
	ot.append_array(ot2); qdos.call("order", PackedInt32Array(), ot, PackedInt32Array([7, 0, 0, -3, ot.size(), 0, 0]))
	print("PLAY objs ", oda.size(), " ", ot.size())
	var cl := CanvasLayer.new(); cl.layer = 2; add_child(cl); glab = TextureRect.new(); glab.texture_filter = CanvasItem.TEXTURE_FILTER_NEAREST; glab.set_anchors_preset(Control.PRESET_FULL_RECT); glab.stretch_mode = TextureRect.STRETCH_SCALE; glab.mouse_filter = Control.MOUSE_FILTER_IGNORE; cl.add_child(glab)
	gfont = FileAccess.get_file_as_bytes("res://data/boot/font.spr"); gpal = Image.load_from_file(ProjectSettings.globalize_path("res://data/%s_pal.png" % city))
	return true
func play_step() -> void:
	gframe += 1
	var held := PackedInt32Array()
	for k in GSC:
		if Input.is_physical_key_pressed(k): held.append(GSC[k])
	if held.is_empty() and Input.is_anything_pressed(): held.append(0x1c)
	for pk in gkeys:
		if gframe >= pk[1] and gframe <= pk[2]: held.append(pk[0])
	if held.is_empty(): held.append(0)
	gst = qdos.call("order", PackedInt32Array(), held, PackedInt32Array([2, maxi(1, roundi(gfps * 0.77)), 0, -3, held.size(), 0, 0]))
	if gst.size() > 10 and gst[8] > 0 and gframe % 5 == 0: print("PLAY objrec f ", gframe, " ", gst)
func play_tick(dt: float) -> void:
	if vmg:
		if not vmg_tick(dt): return
	elif glab == null:
		if not play_start(): play = false; return
		play_step()
	elif shot != "": play_step()
	else:
		gacc = minf(gacc + dt, 0.25)
		while gacc >= 1.0 / gfps: gacc -= 1.0 / gfps; play_step()
	if gst.size() < 8: return
	if vmg and shot != "" and n + 1 == frames: print("VMG cam ", cam.position / S, " yaw16 ", gst[2])
	cam.position = Vector3((gst[0] + 0.5) * S, -gst[3] * S, (gst[1] + 0.5) * S); yaw = deg_to_rad(gst[2] / 16.0 + 180.0); pitch = 0.0; cam.rotation = Vector3(0, yaw, 0)
	if gst[5] != gbs and glab != null: gbs = gst[5]; banner(gbs)
	if vmg: vmg_state()
## DOS frame loop 0x364d0 (decomp 26204): banner word 0x836da 1 / 3 -> text_ShowWelcome 0x436a0, 2 -> text_ShowGameOver 0x43720 (after dash_DrawAll). Cursor (0x60, 0x58), second line (0x60, 0x60).
## text_DrawBig 0x437f8 -> 0x43484 -> spr_BlitScaled: font.spr glyph ch - 0x20, top-left at the cursor, 1:1 (scale word 0x7947a = 0x100), shade row 0 (word 0x7947c = 0: identity on the font colours in all 9 tables), pixel 0 keyed; x += glyph w; x > 0x140 (word 0x7a5d2) -> x = 0 (word 0x7a5d0), y += 8; y > 0xc7 -> y -= 8.
## UNVERIFIED: state 3 city line index (word 0x836ca) taken as the city order; clip words 0x7a5d0 / 0x7a5d2 taken as 0 / 0x140 (text_DrawSmallFull values); no DOS snap of the banner.
func banner(st: int) -> void:
	var img := Image.create(320, 200, false, Image.FORMAT_RGBA8); var ls: Array = []
	if st == 1: ls = [["WELCOME TO QUARANTINE", 0x58], ["PRESS ANY KEY TO START", 0x60]]
	elif st == 2: ls = [["                  GAME OVER", 0x58]]
	elif st == 3: ls = [[["WELCOME TO OLD KEMO", "WELCOME TO THE CORE", "WELCOME TO THE PARK", "WELCOME TO THE PROJECTS", "WELCOME TO THE WHARF", "                  GAME PAUSED"][clampi(gst[9] if vmg and gst.size() > 9 else ["CITY", "KCITY", "PCITY", "JCITY", "WCITY", "SCITY"].find(city), 0, 5)], 0x58], ["PRESS ANY KEY TO CONTINUE", 0x60]]
	if gfont.size() > 2 and gpal != null:
		var n := gfont[0]; var goff := PackedInt32Array(); var o := 1 + 2 * n
		for i in n: goff.append(o); o += gfont[1 + 2 * i] * gfont[2 + 2 * i]
		for l in ls:
			var x := 0x60; var y: int = l[1]
			for ch in (l[0] as String).to_ascii_buffer():
				if x > 0x140: x = 0; y += 8
				if y > 0xc7: y -= 8
				if ch == 10: x = 0; y += 8
				if ch < 0x20 or ch - 0x20 >= n: continue
				var g: int = ch - 0x20; var w := gfont[1 + 2 * g]; var h := gfont[2 + 2 * g]
				for r in h:
					for c in w:
						var v := gfont[goff[g] + r * w + c]
						if v != 0 and x + c >= 0 and x + c < 320 and y + r >= 0 and y + r < 200: img.set_pixel(x + c, y + r, gpal.get_pixel(v, 0))
				x += w
	glab.texture = ImageTexture.create_from_image(img)

## Agent bridge (NOTES "AGENT BRIDGE"): --bridge=<steps.json> --bridgeout=<out.json>. State questions answered as short JSON instead of frames; all units are DOS units.
## Steps: {op:pose,x,y,z,head} {op:move,fwd,right} {op:turn,head} {op:wait,frames} {op:set,dmg,odo,g2} {op:shot,path} {op:snapshot} {op:query,what:objs|ents|cells|walls,r,spr,max,cx,cy}
var br_steps: Array = []
var br_out := ""
var br_i := 0
var br_wait := 0
var br_res: Array = []
func br_pose() -> Array:
	return [int(floor(cam.position.x / S)), int(floor(cam.position.z / S)), int(round(-cam.position.y / S)), posmod(int(round(rad_to_deg(cam.rotation.y - PI) * 16.0)), 5760)]
func br_cell(cx: int, cy: int) -> int:
	return int(g_cells[cy * g_w + cx]) if cx >= 0 and cy >= 0 and cx < g_w and cy < g_h else -1
func br_objs(cx0: int, cy0: int, r: int, spr: int, mx: int) -> Array:
	var out: Array = []
	for cy in range(cy0 - r, cy0 + r + 1):
		for cx in range(cx0 - r, cx0 + r + 1):
			var c := br_cell(cx, cy)
			if c < 0 or (c & 0x7f) == 0: continue
			for o in g_blocks[(c & 0x7f) - 1]["o"]:
				if (spr < 0 or (int(o[4]) & 0xff) == spr) and out.size() < mx: out.append([cx, cy, int(o[0]), int(o[1]), int(o[2]), int(o[3]), int(o[4]), int(o[5])])
	return out
func br_snap() -> Dictionary:
	var p := br_pose(); var cx: int = p[0] >> 9; var cy: int = p[1] >> 9; var c := br_cell(cx, cy); var kinds: Dictionary = {}
	for o in br_objs(cx, cy, 3, -1, 9999): kinds[int(o[6]) & 0xff] = int(kinds.get(int(o[6]) & 0xff, 0)) + 1
	return {"city": city, "map": [g_w, g_h], "cam": {"x": p[0], "y": p[1], "z": p[2], "head": p[3]}, "cell": [cx, cy], "word": "%04x" % (c & 0xffff), "block": (c & 0x7f) - 1, "texset": (c >> 8) & 3, "dmg": dmg_raw, "odo": odom, "g2": gauge2, "ents": ents.size(), "objs7x7": kinds}
func br_query(q: Dictionary) -> Variant:
	var p := br_pose(); var cx: int = int(q.get("cx", p[0] >> 9)); var cy: int = int(q.get("cy", p[1] >> 9)); var r: int = int(q.get("r", 3)); var mx: int = int(q.get("max", 40))
	match String(q.get("what", "")):
		"objs": return br_objs(cx, cy, r, int(q.get("spr", -1)), mx)  # [cx, cy, x, y, z, flag, sprite, size] per static object
		"cells":
			var rows: Array = []
			for y in range(cy - r, cy + r + 1):
				var row := ""
				for x in range(cx - r, cx + r + 1): row += ("%04x " % (br_cell(x, y) & 0xffff)) if br_cell(x, y) >= 0 else "---- "
				rows.append(row.strip_edges())
			return rows
		"walls":
			var c := br_cell(cx, cy); var out: Array = []
			if c > 0 and (c & 0x7f) != 0:
				for wl in g_blocks[(c & 0x7f) - 1]["w"]: out.append([wl[0], wl[1], wl[2], wl[3], wl[4], wl[5], wl[6], wl[8][(c >> 8) & 3] if wl[8] else []])
			return out  # [n, dx, dy, height, x0, y0, z, textures of the cell's set]
		"ents":
			var out2: Array = []
			for e in ents:
				if absi((int(e["x"]) >> 9) - cx) <= r and absi((int(e["y"]) >> 9) - cy) <= r and out2.size() < mx: out2.append([int(e["x"]), int(e["y"]), int(e["z"]), int(e["size"]), e["parts"][0] if e["parts"] else []])
			return out2
	return "unknown what"
func br_tick() -> void:
	if br_wait > 0: br_wait -= 1; return
	while br_i < br_steps.size():
		var st: Dictionary = br_steps[br_i]; br_i += 1
		match String(st.get("op", "")):
			"pose": cam.position = Vector3(float(st["x"]) * S, -float(st.get("z", -20)) * S, float(st["y"]) * S); yaw = deg_to_rad(float(st.get("head", 0)) / 16.0 + 180.0); cam.rotation = Vector3(0, yaw, 0)
			"move": cam.position += cam.global_transform.basis * Vector3(float(st.get("right", 0)), 0, -float(st.get("fwd", 0))) * S
			"turn": yaw += deg_to_rad(float(st.get("head", 0)) / 16.0); cam.rotation = Vector3(0, yaw, 0)
			"wait": br_wait = int(st.get("frames", 1)); return
			"set":
				dmg_raw = int(st.get("dmg", dmg_raw)); odom = int(st.get("odo", odom)); gauge2 = int(st.get("g2", gauge2))
			"shot":
				if not st.has("_w"): st["_w"] = 1; br_i -= 1; br_wait = 12; return
				get_viewport().get_texture().get_image().save_png(String(st["path"])); br_res.append({"shot": st["path"]})
			"snapshot": br_res.append(br_snap())
			"query": br_res.append(br_query(st))
			_: br_res.append({"error": "unknown op", "step": st})
	var f := FileAccess.open(br_out, FileAccess.WRITE); f.store_string(JSON.stringify({"results": br_res, "end": br_snap()})); f.close(); br_out = ""; get_tree().quit()
