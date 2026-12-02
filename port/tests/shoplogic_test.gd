extends SceneTree
# Shop input logic replay: godot --headless -s tests/shoplogic_test.gd -- <dos dir> <stateA.json> <stateB.json> "<frame:scanhex[:hold frames]>,..." <tail frames>
# Starts ShopScr from state A, plays the key script (frame numbers from 0), steps to the end, prints the fields that differ from state B.
func same(x, y) -> bool:
	if typeof(x) == TYPE_ARRAY:
		for i in x.size():
			if not same(x[i], y[i]):
				return false
		return true
	return float(x) == float(y)

func _init() -> void:
	var a := OS.get_cmdline_user_args()
	var A: Dictionary = JSON.parse_string(FileAccess.get_file_as_string(a[1]))
	var B: Dictionary = JSON.parse_string(FileAccess.get_file_as_string(a[2]))
	A.erase("dac")
	var m = load("res://shopscr.gd").new(a[0], A)
	var ev := []
	var endf := int(a[4])
	for e in a[3].split(",", false):
		var p := e.split(":")
		ev.append([int(p[0]), p[1].hex_to_int(), int(p[2]) if p.size() > 2 else 1])
		endf = maxi(endf, ev[-1][0] + ev[-1][2] + int(a[4]))
	var snds := []
	for f in endf:
		for e in ev:
			if f == e[0]:
				m.keys[e[1]] = true
			if f == e[0] + e[2]:
				m.keys[e[1]] = false
		m.step()
		snds.append_array(m.snd)
	var bad := 0
	for k in ["slot", "item", "mode", "price", "money", "dm", "pend", "ab8", "a", "b", "owned", "ammo", "rvals", "rtype", "confirm", "run"]:
		if not same(m.st[k], B[k]):
			bad += 1
			print("DIFF ", k, " port ", m.st[k], " dos ", B[k])
	print("logic bad ", bad, " snd ", snds)
	quit()
