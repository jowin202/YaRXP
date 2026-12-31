extends RefCounted
## Event interpreter, written by YaRXP after the Interpreter of RPG Maker XP.
## Runs a command list (event page or common event) once per game tick until a
## command waits: text, a wait time, movement, a transfer or a script.
## Command codes are those of RPG Maker XP (101 Show Text, 111 Conditional Branch,
## 201 Transfer Player, 355 Script, ...). Scripts are the Ruby snippets of Pokémon
## Essentials; they are run by the world (ruby.gd and bridge.gd).

const Ruby := preload("res://yarxp/ruby.gd")

enum { ADVANCE, STAY, JUMPED }

var list: Array = []
var index := 0
var event_id := 0
var map_id := 0
var depth := 0
## Called once when the list has been run to its end.
var on_finish := Callable()

var _branch := {}
var _wait_count := 0
var _pending := false
var _wait_for_move := false
var _wait_for_transfer := false
var _child = null
var _loop_guard := 0
var _run_id := 0
var _own_list := false
## Result that triggers the "When Cancel" branch (403).
var _choice_branch_index := 4
## Essentials hide_choice / rename_choice, for the next "Show Choices": index -> value.
var hidden_choices := {}
var renamed_choices := {}


func _init(p_list: Array = [], p_event_id: int = 0, p_map_id: int = 0, p_depth: int = 0) -> void:
	list = p_list
	event_id = p_event_id
	map_id = p_map_id
	depth = p_depth


func setup(p_list: Array, p_event_id: int, p_map_id: int) -> void:
	list = p_list
	event_id = p_event_id
	map_id = p_map_id
	index = 0
	_branch = {}
	_child = null
	_wait_count = 0
	_pending = false
	_wait_for_move = false
	_wait_for_transfer = false
	_own_list = false
	_run_id += 1
	on_finish = Callable()


func is_running() -> bool:
	return index < list.size()


func clear() -> void:
	list = []
	index = 0
	_child = null
	_pending = false
	_run_id += 1


## One game tick. Returns true while the interpreter is busy.
func update() -> bool:
	var w = Game.world
	_loop_guard = 0
	while true:
		if _child != null:
			_child.update()
			if _child.is_running():
				return true
			_child = null
		if _pending:
			return true
		if _wait_count > 0:
			_wait_count -= 1
			return true
		if _wait_for_transfer:
			if w.transferring:
				return true
			_wait_for_transfer = false
		if _wait_for_move:
			if w.any_move_route_forcing():
				return true
			_wait_for_move = false
		if index >= list.size():
			# parallel events (trigger 4) start over
			if event_id > 0 and _is_parallel():
				index = 0
				return false
			if on_finish.is_valid():
				var f := on_finish
				on_finish = Callable()
				f.call()
			return false
		_loop_guard += 1
		if _loop_guard > 500:
			return true  # guard against endless loops within one tick
		# like RGSS Interpreter#update: switch changes reach the event pages at once
		if Game.need_refresh:
			w.refresh_events()
		var cmd: Dictionary = list[index]
		var result := _execute(cmd)
		if result == STAY:
			return true
		if result == ADVANCE:
			index += 1
	return false


func _is_parallel() -> bool:
	var ev = Game.world.event(event_id)
	return ev != null and ev.trigger == 4 and ev.parallel == self


## Waits for a coroutine (message box, script). then(result) runs when it is done.
func _wait_for(co: Callable, then: Callable = Callable()) -> void:
	_pending = true
	_run_coroutine(co, then, _run_id)


func _run_coroutine(co: Callable, then: Callable, run_id: int) -> void:
	var v: Variant = await co.call()
	if run_id != _run_id:
		return  # the interpreter was set up for something else meanwhile
	_pending = false
	if then.is_valid():
		then.call(v)


static func _p(p: Array, i: int) -> Variant:
	return p[i] if i < p.size() else null


static func _i(p: Array, i: int) -> int:
	if i < p.size() and (p[i] is int or p[i] is float):
		return int(p[i])
	return 0


func _code_at(i: int) -> int:
	if i < 0 or i >= list.size():
		return -1
	return int(list[i].get("code", 0))


func _indent_at(i: int) -> int:
	return int(list[i].get("indent", 0))


## Essentials: "Show Choices" commands that directly follow each other are one long
## list (this is how Essentials gets around the limit of four choices).
func _setup_choices(at: int) -> Dictionary:
	if not _own_list:
		list = list.duplicate(true)
		_own_list = true
	var first: Dictionary = list[at]
	var indent := _indent_at(at)
	var fp: Array = first.get("parameters", [])
	var choices: Array = (fp[0] as Array).duplicate() if fp.size() > 0 and fp[0] is Array else []
	var cancel := _i(fp, 1)
	_choice_branch_index = 4
	var i := at + 1
	while true:
		while i < list.size() and not (_indent_at(i) == indent and not (_code_at(i) in [402, 403, 404])):
			i += 1
		if i >= list.size() or _code_at(i) != 102:
			break
		var np: Array = list[i].get("parameters", [])
		var old_length := choices.size()
		if np.size() > 0 and np[0] is Array:
			choices.append_array(np[0])
		var nc := _i(np, 1)
		if nc == 5:
			cancel = choices.size() + 1
			_choice_branch_index = cancel - 1
		elif nc > 0:
			cancel = old_length + nc
			_choice_branch_index = -1
		# renumber the "When" branches of this choice, then remove the choice line
		for k in range(i + 1, list.size()):
			var c: Dictionary = list[k]
			var code := int(c.get("code", 0))
			if _indent_at(k) == indent and not (code in [402, 403, 404]):
				break
			if code == 402 and _indent_at(k) == indent:
				var cp: Array = c.get("parameters", [])
				if cp.size() > 0:
					cp[0] = _i(cp, 0) + old_length
		list.remove_at(i)
	first["parameters"] = [choices, cancel]
	# Essentials: hide_choice and rename_choice change the choices that are shown;
	# the branches keep the numbers of the event
	var items: Array = []
	var shown: Array = []
	for n in choices.size():
		if hidden_choices.get(n, false) == true:
			continue
		shown.append(n)
		items.append(str(renamed_choices.get(n, choices[n])))
	var shown_cancel := cancel
	if cancel > choices.size():
		shown_cancel = items.size() + 1
	elif cancel > 0:
		shown_cancel = shown.find(cancel - 1) + 1
	hidden_choices = {}
	renamed_choices = {}
	return {"items": items, "cancel": shown_cancel, "shown": shown, "count": choices.size()}


## The number of a chosen item in the event (items can be hidden).
static func _choice_number(r: Variant, ch: Dictionary) -> Variant:
	if not (r is int):
		return r
	var shown: Array = ch["shown"]
	if int(r) >= 0 and int(r) < shown.size():
		return shown[int(r)]
	return int(ch["count"]) if int(r) >= shown.size() else r


## Moves to the last command of the block that starts here (deeper indent).
func _skip() -> void:
	var indent := _indent_at(index)
	while true:
		if index + 1 >= list.size():
			index = list.size() - 1
			return
		if _indent_at(index + 1) <= indent:
			return
		index += 1


## The character of a command: -1 player, 0 this event, else the event with that id.
func character(id: int):
	var w = Game.world
	if id < 0:
		return w.player
	if id == 0:
		return w.event(event_id)
	return w.event(id)


func _execute(c: Dictionary) -> int:
	var p: Array = c.get("parameters", [])
	var code := int(c.get("code", 0))
	var indent := int(c.get("indent", 0))
	var w = Game.world
	match code:
		0, 108, 408, 118, 412, 404, 401, 655, 509:
			# block end, comments, label, branch end, continuation lines
			return ADVANCE
		104:  # Change Text Options: position (0 top, 1 middle, 2 bottom), window (0 shown, 1 hidden)
			Game.message_position = _i(p, 0)
			Game.message_frame = _i(p, 1)
		101:  # Show Text (+ 401 continuation lines)
			var text := str(_p(p, 0))
			while _code_at(index + 1) == 401:
				index += 1
				var lp: Array = list[index].get("parameters", [])
				var more := str(lp[0]) if lp.size() > 0 else ""
				if more != "" and not text.ends_with(" "):
					text += " "
				text += more
			var next := _code_at(index + 1)
			if next == 102:
				index += 1
				var ch := _setup_choices(index)
				var ci := _indent_at(index)
				_wait_for(func() -> Variant: return await w.message.show(text, {"items": ch["items"], "cancel": ch["cancel"]}),
					func(r: Variant) -> void: _branch[ci] = _choice_number(r, ch))
			elif next == 103:
				# RPG Maker XP: the number input appears together with the text
				index += 1
				var np: Array = list[index].get("parameters", [])
				var v := _i(np, 0)
				_wait_for(func() -> Variant: return await w.message.show(text, {"digits": _i(np, 1), "initial": Game.variable_int(v)}),
					func(n: Variant) -> void: Game.set_variable(v, n if (n is int or n is float) else 0))
			else:
				_wait_for(func() -> Variant: return await w.message.show(text))
		102:  # Show Choices
			var ch := _setup_choices(index)
			_wait_for(func() -> Variant: return await w.message.choose(ch["items"], ch["cancel"]),
				func(r: Variant) -> void: _branch[indent] = _choice_number(r, ch))
		402:  # When [choice n]
			if _branch.get(indent) is int and int(_branch[indent]) == _i(p, 0):
				_branch.erase(indent)
			else:
				_skip()
		403:  # When Cancel
			if _branch.get(indent) is int and int(_branch[indent]) == _choice_branch_index:
				_branch.erase(indent)
			else:
				_skip()
		103:  # Input Number: variable, digits
			var v := _i(p, 0)
			_wait_for(func() -> Variant: return await w.message.choose_number(_i(p, 1), Game.variable_int(v)),
				func(n: Variant) -> void: Game.set_variable(v, n if (n is int or n is float) else 0))
		106:  # Wait
			_wait_count = _i(p, 0) * 2
		111:  # Conditional Branch
			if _i(p, 0) == 12:
				var src := str(_p(p, 1))
				_wait_for(func() -> Variant: return await w.run_script(src, event_id, map_id, self),
					func(v: Variant) -> void:
						var ok := Ruby.truthy(v)
						_branch[indent] = ok
						if not ok:
							_skip()
						index += 1)
				# the callback moves on; if the script finished at once, go on in this tick
				return JUMPED if not _pending else STAY
			var result := _condition(p)
			_branch[indent] = result
			if not result:
				_skip()
		411:  # Else
			if _branch.get(indent) is bool and _branch[indent] == false:
				_branch.erase(indent)
			else:
				_skip()
		112:  # Loop
			pass
		413:  # Repeat Above
			for i in range(index - 1, -1, -1):
				if _code_at(i) == 112 and _indent_at(i) == indent:
					index = i
					break
		113:  # Break Loop
			for i in range(index + 1, list.size()):
				if _code_at(i) == 413 and _indent_at(i) < indent:
					index = i
					break
		115:  # Exit Event Processing
			index = list.size()
			return JUMPED
		116:  # Erase Event
			if event_id > 0:
				var ev = w.event(event_id)
				if ev != null:
					ev.erase()
		117:  # Call Common Event
			var ce: Dictionary = Game.common_event(_i(p, 0))
			if not ce.is_empty() and depth < 50:
				_child = get_script().new(ce.get("list", []), event_id, map_id, depth + 1)
		119:  # Jump to Label
			var label := str(_p(p, 0))
			for i in list.size():
				if _code_at(i) == 118:
					var lp: Array = list[i].get("parameters", [])
					if lp.size() > 0 and str(lp[0]) == label:
						index = i
						break
		121:  # Control Switches
			for i in range(_i(p, 0), _i(p, 1) + 1):
				Game.set_switch(i, _i(p, 2) == 0)
		122:  # Control Variables
			var value := _operand(p)
			for i in range(_i(p, 0), _i(p, 1) + 1):
				var cur := Game.variable_int(i)
				var v := value
				match _i(p, 2):
					1: v = cur + value
					2: v = cur - value
					3: v = cur * value
					4: v = (cur / value) if value != 0 else cur
					5: v = (cur % value) if value != 0 else cur
				Game.set_variable(i, clampi(v, -99999999, 99999999))
		123:  # Control Self Switch
			if event_id > 0:
				Game.set_self_switch(map_id, event_id, str(_p(p, 0)), _i(p, 1) == 0)
		124:  # Control Timer
			pass
		125:  # Change Gold
			var v := _i(p, 2) if _i(p, 1) == 0 else Game.variable_int(_i(p, 2))
			Game.money = maxi(0, Game.money + (v if _i(p, 0) == 0 else -v))
		126, 127, 128, 129:  # items, weapons, armour, party of the RPG Maker database (unused by Essentials)
			pass
		132, 133:  # Change Battle BGM / ME
			pass
		134, 135, 136:  # Change save / menu / encounter access
			if code == 135:
				Game.menu_disabled = _i(p, 0) == 0
			if code == 136:
				Game.encounters_enabled = _i(p, 0) != 0
		201:  # Transfer Player
			var m := _i(p, 1)
			var tx := _i(p, 2)
			var ty := _i(p, 3)
			if _i(p, 0) != 0:
				m = Game.variable_int(_i(p, 1))
				tx = Game.variable_int(_i(p, 2))
				ty = Game.variable_int(_i(p, 3))
			w.reserve_transfer(m, tx, ty, _i(p, 4), _i(p, 5) == 0)
			_wait_for_transfer = true
			index += 1
			return STAY
		202:  # Set Event Location
			var ch = character(_i(p, 0))
			if ch != null:
				if _i(p, 1) == 0:
					ch.moveto(_i(p, 2), _i(p, 3))
				elif _i(p, 1) == 1:
					ch.moveto(Game.variable_int(_i(p, 2)), Game.variable_int(_i(p, 3)))
				else:
					var other = character(_i(p, 2))
					if other != null:
						var ox: int = ch.x
						var oy: int = ch.y
						ch.moveto(other.x, other.y)
						other.moveto(ox, oy)
				if _i(p, 4) != 0:
					ch.direction = _i(p, 4)
		203:  # Scroll Map (like RPG Maker XP: wait until a running scroll has finished)
			if w.is_scrolling():
				return STAY
			w.scroll_map(_i(p, 0), _i(p, 1), _i(p, 2))
		204, 205, 206:  # Change Map Settings, fog
			pass
		207:  # Show Animation
			Game.unsupported("event command 207 (Show Animation)")
		208:  # Change Transparent Flag
			w.player.transparent = _i(p, 0) == 0
		209:  # Set Move Route
			var ch = character(_i(p, 0))
			if ch != null:
				ch.force_move_route(_p(p, 1))
		210:  # Wait for Move's Completion
			_wait_for_move = true
			index += 1
			return STAY
		221, 222:  # Prepare / Execute Transition
			pass
		223:  # Change Screen Color Tone
			var t: Array = w.screen.components(_p(p, 0))
			w.screen.start_tone(t[0], t[1], t[2], t[3], _i(p, 1) * 2)
		224:  # Screen Flash
			var col: Array = w.screen.components(_p(p, 0), 255.0)
			w.screen.start_flash(col[0], col[1], col[2], col[3], _i(p, 1) * 2)
		225:  # Screen Shake
			w.screen.start_shake(_i(p, 0), _i(p, 1), _i(p, 2) * 2)
		231, 232, 233, 234, 235:  # pictures
			w.screen.picture_command(code, p)
		236:  # Set Weather Effects: type, power (0-9), duration
			w.set_weather(_p(p, 0), _i(p, 1), _i(p, 2) * 2)
		241: Game.audio.play_bgm(_p(p, 0))
		242: Game.audio.fade_bgm(_i(p, 0))
		245: Game.audio.play_bgs(_p(p, 0))
		246: Game.audio.fade_bgs(_i(p, 0))
		247: Game.audio.memorize()
		248: Game.audio.restore()
		249: Game.audio.play_me(_p(p, 0))
		250: Game.audio.play_se(_p(p, 0))
		251: Game.audio.stop_se()
		301, 601, 602, 603:  # Battle Processing (Essentials starts battles from scripts)
			pass
		302, 605:  # Shop Processing
			pass
		303:  # Name Input Processing
			pass
		314:  # Recover All
			Game.heal_party()
		311, 312, 313, 315, 316, 317, 318, 319, 320, 321, 322:
			pass
		351, 352:  # Call Menu / Save Screen
			pass
		353:  # Game Over
			w.game_over()
		354:  # Return to Title Screen
			w.to_title()
		355:  # Script (+ 655 continuation lines)
			# Essentials joins Script commands that follow each other to one script
			# (the box of RPG Maker XP only holds 12 lines), so their variables are shared
			var src := str(_p(p, 0))
			while _code_at(index + 1) == 655 or _code_at(index + 1) == 355:
				index += 1
				var lp: Array = list[index].get("parameters", [])
				src += "\n" + (str(lp[0]) if lp.size() > 0 else "")
			_wait_for(func() -> Variant: return await w.run_script(src, event_id, map_id, self))
		_:
			Game.unsupported("event command %d" % code)
	return ADVANCE


func _condition(p: Array) -> bool:
	var w = Game.world
	match _i(p, 0):
		0:
			return Game.switch(_i(p, 1), event_id, map_id) == (_i(p, 2) == 0)
		1:
			var a := Game.variable_int(_i(p, 1))
			var b := _i(p, 3) if _i(p, 2) == 0 else Game.variable_int(_i(p, 3))
			match _i(p, 4):
				0: return a == b
				1: return a >= b
				2: return a <= b
				3: return a > b
				4: return a < b
				5: return a != b
			return false
		2:
			return event_id > 0 and Game.self_switch(map_id, event_id, str(_p(p, 1))) == (_i(p, 2) == 0)
		3:
			return false
		6:
			var ch = character(_i(p, 1))
			return ch != null and ch.direction == _i(p, 2)
		7:
			return Game.money >= _i(p, 1) if _i(p, 2) == 0 else Game.money <= _i(p, 1)
		11:
			var names := {2: "DOWN", 4: "LEFT", 6: "RIGHT", 8: "UP", 11: "ACTION", 12: "BACK", 13: "USE"}
			return Game.input.press(names.get(_i(p, 1), "USE"))
	Game.unsupported("conditional branch type %d" % _i(p, 0))
	return false


func _operand(p: Array) -> int:
	var w = Game.world
	match _i(p, 3):
		0:
			return _i(p, 4)
		1:
			return Game.variable_int(_i(p, 4))
		2:
			return _i(p, 4) + randi() % maxi(1, _i(p, 5) - _i(p, 4) + 1)
		6:
			var ch = character(_i(p, 4))
			if ch == null:
				return 0
			match _i(p, 5):
				0: return ch.x
				1: return ch.y
				2: return ch.direction
				3: return ch.screen_x()
				4: return ch.screen_y()
				5: return w.terrain_tag(ch.x, ch.y)
			return 0
		7:
			match _i(p, 4):
				0: return w.map_id
				1: return Game.party.size()
				2: return Game.money
				3: return w.player.steps
				4: return Game.play_time_ticks / 40
			return 0
	return 0
