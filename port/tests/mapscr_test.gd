extends SceneTree
# headless check of port/mapscr.gd: godot --headless -s tests/mapscr_test.gd -- <dos dir> <state.json> <out.png>
func _init() -> void:
	var a := OS.get_cmdline_user_args()
	var st: Dictionary = JSON.parse_string(FileAccess.get_file_as_string(a[1]))
	var m = load("res://mapscr.gd").new(a[0], st)
	m.fare()
	m.frame().save_png(a[2])
	quit()
