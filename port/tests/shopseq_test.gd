extends SceneTree
# godot --headless -s tests/shopseq_test.gd -- <dos dir> <state.json (player fields)> <out dir> "<vsync:scanhex[:hold]>,..." <dump vsyncs a,b,c>
# Runs a whole bay visit (ShopSeq); writes <out dir>/seq_<vsync>.raw = 768 pal bytes (6-bit) + 64000 indices at each listed vsync; prints the phase log.
func _init() -> void:
	var a := OS.get_cmdline_user_args()
	var st: Dictionary = JSON.parse_string(FileAccess.get_file_as_string(a[1]))
	var blank := PackedByteArray()
	blank.resize(64000)
	var p0 := PackedByteArray()
	p0.resize(768)
	var s = load("res://shopseq.gd").new(a[0], int(st.kind), st, blank, p0)
	var ev := []
	for e in a[3].split(",", false):
		var p := e.split(":")
		ev.append([int(p[0]), p[1].hex_to_int(), int(p[2]) if p.size() > 2 else 1])
	var dumps := {}
	var all: FileAccess = null
	if a[4] == "all":   # every vsync into one file (tools/shopseq_gd.py)
		all = FileAccess.open(a[2].path_join("seq_all.raw"), FileAccess.WRITE)
	else:
		for d in a[4].split(",", false):
			dumps[int(d)] = true
	var v := 0
	var shop_at := -1
	var snds := []
	while not s.done and v < 5000:
		for e in ev:
			if v == e[0]:
				s.keys[e[1]] = true
			if v == e[0] + e[2]:
				s.keys[e[1]] = false
		s.tick()
		v += 1
		for x in s.snd:
			snds.append([v, x])
		if s.phase == 1 and shop_at < 0:
			shop_at = v
		if all != null:
			all.store_buffer(s.pal)
			all.store_buffer(s.pix)
		if dumps.has(v):
			var f := FileAccess.open(a[2].path_join("seq_%d.raw" % v), FileAccess.WRITE)
			f.store_buffer(s.pal)
			f.store_buffer(s.pix)
			f.close()
	print("seq done ", s.done, " vsyncs ", v, " shop at ", shop_at, " snd ", snds, " money ", s.shop.st.money if s.shop != null else -1)
	quit()
