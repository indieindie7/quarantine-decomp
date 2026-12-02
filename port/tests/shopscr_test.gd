extends SceneTree
# headless check of port/shopscr.gd: godot --headless -s tests/shopscr_test.gd -- <dos dir> <state.json> <out.png>
# env SHOP_ENTER=1: the state is rebuilt by ShopScr.enter_state() from the game files + the dump's player fields; prints "enter bad N" (fields that differ from the dump).
func same(x, y) -> bool:
	if typeof(x) == TYPE_ARRAY:
		if x.size() != y.size():
			return false
		for i in x.size():
			if not same(x[i], y[i]):
				return false
		return true
	if typeof(x) == TYPE_STRING:
		return x == y
	return float(x) == float(y)

func _init() -> void:
	var a := OS.get_cmdline_user_args()
	var st: Dictionary = JSON.parse_string(FileAccess.get_file_as_string(a[1]))
	var S = load("res://shopscr.gd")
	var m
	if OS.get_environment("SHOP_ENTER") != "":
		var e: Dictionary = S.enter_state(a[0], int(st.kind), st)
		m = S.new(a[0], e)
		m.calc_price()
		var bad := 0
		for k in st:
			if k == "dac":
				continue
			if not e.has(k) or not same(e[k], st[k]):
				bad += 1
				print("DIFF ", k, " port ", str(e.get(k)).left(80), " dos ", str(st[k]).left(80))
		print("enter bad ", bad)
	else:
		m = S.new(a[0], st)
	m.draw()
	m.frame().save_png(a[2])
	quit()
