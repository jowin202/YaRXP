extends "res://yarxp/character.gd"
## The player, written by YaRXP after Game_Player of Pokémon Essentials.
## Graphics from PBS/metadata.txt (section of Game.player_id: WalkCharset and
## RunCharset), falling back to the first party member of RPG Maker XP.
## x and y are tiles of the current map.

var steps := 0
var walk_charset := ""
var run_charset := ""
## Walks through everything (for tests and debugging).
var debug_through := false

var _last_dir := 0
var _last_dir_tick := 0


## Reads the charsets of the current player character (Essentials pbChangePlayer).
func apply_charset() -> void:
	# As in Essentials: a new game has no player character yet (Game.player_id 0). The
	# intro chooses one with pbChangePlayer; until then, or until the first step, the
	# player has no graphic.
	var meta: Dictionary = PBS.player_metadata(maxi(1, Game.player_id))
	if meta.is_empty():
		meta = PBS.player_metadata(1)
	walk_charset = str(meta.get("WalkCharset", ""))
	run_charset = str(meta.get("RunCharset", ""))
	if walk_charset == "" or Game.asset("Graphics/Characters", walk_charset) == "":
		walk_charset = str(Game.system.get("player_charset", ""))
	if run_charset != "" and Game.asset("Graphics/Characters", run_charset) == "":
		run_charset = ""
	character_name = walk_charset if Game.player_id > 0 else ""


func _map_offset() -> Vector2:
	return Game.world.current_offset()


func passable(tx: int, ty: int, d: int) -> bool:
	if debug_through:
		return Game.world.valid(tx + DIR_DX[d], ty + DIR_DY[d])
	return super.passable(tx, ty, d)


func check_event_trigger_touch(tx: int, ty: int) -> bool:
	var w = Game.world
	if w.interpreter_running():
		return false
	var started := false
	for e in w.events_at(tx, ty):
		if (e.trigger == 1 or e.trigger == 2) and not e.through:
			e.start()
			started = true
	return started


## Essentials bump_into_object: the bump sound and a quarter second of walking on the spot.
func bump() -> void:
	Game.audio.play_se({"name": "Player bump"})
	move_speed = 3.0
	bump_ticks = roundi(move_time() * TPS)


func check_event_trigger_here(triggers: Array) -> bool:
	var started := false
	for e in Game.world.events_at(x, y):
		if e.trigger in triggers and (e.through or e.character_name == "") and not e.is_jumping():
			e.start()
			started = true
	return started


func check_event_trigger_there(triggers: Array) -> bool:
	var w = Game.world
	var nx: int = x + DIR_DX[direction]
	var ny: int = y + DIR_DY[direction]
	for e in w.events_at(nx, ny):
		if e.trigger in triggers and not e.through and not e.is_jumping():
			e.start()
			return true
	# across counters (passage flag "Counter")
	if w.is_counter(nx, ny):
		nx += DIR_DX[direction]
		ny += DIR_DY[direction]
		for e in w.events_at(nx, ny):
			if e.trigger in triggers and not e.through:
				e.start()
				return true
	return false


func increase_steps() -> void:
	super.increase_steps()
	steps += 1


func _on_step_finished() -> void:
	var w = Game.world
	w.on_player_step()
	if not w.interpreter_running():
		check_event_trigger_here([1, 2])


## Reads the input: turning, walking, running, ledges, talking, the menu button.
func update_input() -> void:
	var w = Game.world
	if is_moving() or is_jumping() or bump_ticks > 0 or w.interpreter_running() or w.message.busy or move_route_forcing:
		return
	if Game.player_id <= 0:
		# no intro chose a character: the first one
		Game.player_id = 1
		apply_charset()
	var input = Game.input
	var running: bool = input.press("BACK") and run_charset != "" and Game.has_running_shoes
	# Essentials: walking 3, running 4
	move_speed = 4.0 if running else 3.0
	var want := run_charset if running else walk_charset
	if want != "" and character_name != want and (character_name == walk_charset or character_name == run_charset):
		character_name = want
	var d: int = input.dir4()
	# After Essentials Game_Player#update_command_new: a short tap in a new direction
	# only turns on the spot; walking starts once the direction is held for 0.075 s,
	# or at once if the player was already walking or faces that way.
	var now: int = w.tick_count
	var walk := _moved_this or (d > 0 and d == _last_dir and now - _last_dir_tick >= 3) or (d > 0 and d != _last_dir and d == direction)
	var turn_only := not walk and d != _last_dir
	if d != _last_dir:
		_last_dir_tick = now
	_last_dir = d
	if turn_only and d != 0:
		turn(d)
		return
	if d != 0 and walk:
		turn(d)
		var fx: int = x + DIR_DX[d]
		var fy: int = y + DIR_DY[d]
		# Essentials: a ledge (terrain tag 1) is jumped over if walking towards it is allowed
		if w.terrain_tag(fx, fy) == 1 and w.valid(fx, fy) and w.passable(x, y, d, self) and w.passable(fx, fy, 10 - d, self):
			var lx: int = fx + DIR_DX[d]
			var ly: int = fy + DIR_DY[d]
			if w.valid(lx, ly) and w.passable(lx, ly, 0, self) and not w.character_blocks(lx, ly, self):
				jump(DIR_DX[d] * 2, DIR_DY[d] * 2)
				Game.audio.play_se({"name": "Player jump"})
				return
		if passable(x, y, d):
			move(d)
		elif not check_event_trigger_touch(fx, fy):
			bump()
		return
	if d != 0:
		return
	if input.trigger("USE"):
		if not check_event_trigger_here([0]):
			check_event_trigger_there([0, 1, 2])
	elif input.trigger("ACTION") and not Game.menu_disabled:
		w.open_menu()
