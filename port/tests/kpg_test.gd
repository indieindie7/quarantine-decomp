extends SceneTree
# godot --headless -s tests/kpg_test.gd -- <file.kpg> <base .bin> <out.raw>   (all frames, 64000 index bytes each; tools/kpg.py gd compares with the reference decoder)
func _init() -> void:
	var a := OS.get_cmdline_user_args()
	var b := FileAccess.get_file_as_bytes(a[1])
	var fr: Array = load("res://kpg.gd").frames(a[0], b.slice(768, 64768), 3)
	var f := FileAccess.open(a[2], FileAccess.WRITE)
	for x in fr:
		f.store_buffer(x)
	f.close()
	print("frames ", fr.size())
	quit()
