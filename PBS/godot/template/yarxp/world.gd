extends Node2D
## Root of the game (main scene), written by YaRXP for a Pokémon Essentials game.
##
## The logic runs like RPG Maker XP in game ticks, 40 per second (tick()): input,
## the event interpreter, common events, characters, camera and screen effects.
## Between two ticks the picture is interpolated, so it is smooth at any frame rate.
## The current map and the maps connected to it (PBS/map_connections.txt) are loaded
## next to each other; coordinates (x, y) are always tiles of the current map.

signal ticked

const TILE := 32
const TICK := 1.0 / 40.0
const DIR_DX := {2: 0, 4: -1, 6: 1, 8: 0}
const DIR_DY := {2: 1, 4: 0, 6: 0, 8: -1}
const TERRAIN_NEUTRAL := 13
const TERRAIN_BRIDGE := 15

const PlayerScript := preload("res://yarxp/player.gd")
const MessageScript := preload("res://yarxp/message.gd")
const ScreenScript := preload("res://yarxp/screen.gd")
const UIScript := preload("res://yarxp/ui.gd")
const Interpreter := preload("res://yarxp/interpreter.gd")
const Bridge := preload("res://yarxp/bridge.gd")
const Ruby := preload("res://yarxp/ruby.gd")
const Pkmn := preload("res://yarxp/pokemon.gd")

var player  # player.gd
var camera: Camera2D
var screen  # screen.gd
var message  # message.gd
var ui  # ui.gd, the canvas for messages and signs
var interpreter  # the main interpreter (events started by the player, autorun)
var bridge  # bridge.gd, the functions event scripts can call

## The open screens (scene.gd: menus, a battle), the last one gets the input. While one
## is open the map stands still.
var scenes: Array = []

var maps := {}  # map id -> map node (map.gd), all loaded maps
var map_id := 0
var events: Array = []  # events of the current map
var tick_count := 0
## Position between the last two ticks (0-1), for drawing.
var alpha := 1.0
var transferring := false
## false: tick() is only called by hand (tests).
var auto_tick := true
## Camera position in real units (1 tile = 128) relative to the current map.
var display_x := 0.0
var display_y := 0.0
var screen_size := Vector2(512, 384)
## "!" above characters (a trainer notices the player): character node -> ticks left.
var exclaim := {}
var map_name_timer := 0
## Common event to run as soon as nothing else runs.
var reserved_common_event := 0
## Called instead of the name entry (tests): Callable(label, initial) -> String.
var text_entry_override := Callable()

## false: a save game is ignored at the start (tests).
var ask_to_continue := true
## Notes at the top of the screen about what the export does not support yet.
var show_unsupported := true

const TEXT := {
	"continue": "Continue",
	"new_game": "New Game",
	"save": "Save",
	"close": "Close",
	"saved": "\\PN saved the game.",
	"not_saved": "The game could not be saved.",
	"repel_off": "The repellent's effect wore off!",
	"wild": "A wild %s appeared! (Lv. %d)\\nThe battle system (yarxp/battles.gd) is missing.",
}

var _cursor_se := Callable()
var _decision_se := Callable()
var _cancel_se := Callable()
var _starting := false
var _toasts: Array = []
var _acc := 0.0
var _prev_display := Vector2.ZERO
var _scroll: Variant = null  # { dir, rest, speed }
var _scroll_off := Vector2.ZERO
var _transfer: Variant = null  # { map, x, y, dir, fade }
var _common_parallel: Array = []
var _busy := 0
var _entry_layer: CanvasLayer


func _ready() -> void:
	y_sort_enabled = true
	Game.world = self
	screen_size = Vector2(
		float(ProjectSettings.get_setting("display/window/size/viewport_width", 512)),
		float(ProjectSettings.get_setting("display/window/size/viewport_height", 384)))

	player = PlayerScript.new()
	player.name = "Player"
	add_child(player)
	camera = Camera2D.new()
	camera.anchor_mode = Camera2D.ANCHOR_MODE_FIXED_TOP_LEFT
	add_child(camera)
	camera.make_current()

	screen = ScreenScript.new()
	screen.name = "Screen"
	add_child(screen)
	var layer := CanvasLayer.new()
	layer.layer = 10
	add_child(layer)
	ui = UIScript.new()
	ui.name = "UI"
	layer.add_child(ui)
	message = MessageScript.new(int(screen_size.x), int(screen_size.y))
	ui.painters.append(_draw_overlays)
	ui.painters.append(_draw_scenes)
	ui.painters.append(message.draw)
	_entry_layer = CanvasLayer.new()
	_entry_layer.layer = 11
	add_child(_entry_layer)

	_cursor_se = Game.system_se.bind("cursor_se")
	_decision_se = Game.system_se.bind("decision_se")
	_cancel_se = Game.system_se.bind("cancel_se")
	interpreter = Interpreter.new()
	bridge = Bridge.new(self)
	Game.unsupported_found.connect(_on_unsupported)
	if Game.has_save() and ask_to_continue:
		screen.set_fade(1.0)
		_ask_continue()
	else:
		start_game()


## With a save game: continue or start again.
func _ask_continue() -> void:
	_starting = true
	var r: Variant = await message.choose([TEXT["continue"], TEXT["new_game"]], 0)
	_starting = false
	if r is int and int(r) == 0 and continue_game():
		return
	start_game()


## Starts a new game at the start position of the RPG Maker project.
func start_game() -> void:
	Game.new_game()
	_reset_world()
	var start := _start_position()
	screen.set_fade(1.0)
	_setup_map(start[0])
	player.moveto(start[1], start[2])
	player.direction = 2
	center_camera(true)
	_prev_display = Vector2(display_x, display_y)
	screen.fade_in(8)


## [map, x, y]: the start position of the project. If its map does not exist: "Home" of
## PBS/metadata.txt, else the first map.
func _start_position() -> Array:
	var start: Dictionary = Game.system.get("start", {})
	var id := int(start.get("map", 0))
	if ResourceLoader.exists(map_scene_path(id)):
		return [id, int(start.get("x", 0)), int(start.get("y", 0))]
	Game.unsupported("start position (map %d does not exist)" % id)
	var home: Variant = PBS.metadata_value("Home")
	if home is String:
		home = Array(str(home).split(","))
	if home is Array and home.size() >= 3 and ResourceLoader.exists(map_scene_path(int(str(home[0]).to_float()))):
		return [int(str(home[0]).to_float()), int(str(home[1]).to_float()), int(str(home[2]).to_float())]
	var ids: Array = []
	for key in Game.mapinfos:
		ids.append(int(key))
	ids.sort()
	for first in ids:
		if ResourceLoader.exists(map_scene_path(first)):
			return [first, 0, 0]
	return [id, 0, 0]


## Continues from the save game. Returns false if there is none.
func continue_game() -> bool:
	var saved: Dictionary = Game.load_game()
	if saved.is_empty():
		return false
	var pos: Dictionary = saved["position"]
	_reset_world()
	screen.set_fade(1.0)
	if not _setup_map(int(pos.get("map", 0))):
		return false
	player.moveto(int(pos.get("x", 0)), int(pos.get("y", 0)))
	player.direction = int(pos.get("direction", 2))
	player.steps = int(pos.get("steps", 0))
	player.transparent = bool(pos.get("transparent", false))
	if saved.get("bgm") != null:
		Game.audio.play_bgm(saved["bgm"])
	center_camera(true)
	_prev_display = Vector2(display_x, display_y)
	screen.fade_in(8)
	return true


func _reset_world() -> void:
	interpreter.clear()
	message.reset()
	screen.erase_all_pictures()
	screen.start_tone(0, 0, 0, 0, 0)
	Game.audio.stop_bgm()
	_free_maps()
	_transfer = null
	transferring = false
	_scroll = null
	exclaim.clear()
	player.apply_charset()
	player.transparent = false
	player.through = false
	player.move_route_forcing = false
	player.locked = false


func _process(delta: float) -> void:
	if auto_tick:
		_acc += minf(delta, 0.25)
		while _acc >= TICK:
			_acc -= TICK
			tick()
		alpha = clampf(_acc / TICK, 0.0, 1.0)
	else:
		alpha = 1.0
	var m = current_map()
	var base: Vector2 = m.position if m != null else Vector2.ZERO
	var d := _prev_display.lerp(Vector2(display_x, display_y), alpha)
	camera.position = base + Vector2(roundf(d.x / 4.0) + roundf(screen.shake_x), roundf(d.y / 4.0))


# ---------------------------------------------------------------------------
# one game tick

func tick() -> void:
	tick_count += 1
	Game.play_time_ticks += 1
	Game.input.update()
	ticked.emit()
	for ch in exclaim.keys():
		if int(exclaim[ch]) <= 1 or not is_instance_valid(ch):
			exclaim.erase(ch)
		else:
			exclaim[ch] = int(exclaim[ch]) - 1
	for t in _toasts:
		t["ticks"] = int(t["ticks"]) - 1
	_toasts = _toasts.filter(func(t: Dictionary) -> bool: return int(t["ticks"]) > 0)
	if current_map() == null:
		# before the game starts: only the question "Continue / New Game"
		if _starting:
			message.update(Game.input, _cursor_se, _decision_se, _cancel_se)
		return
	_prev_display = Vector2(display_x, display_y)

	if Game.need_refresh:
		refresh_events()
	# A button that closes a message belongs to the message: the player does not act on it
	# in the same tick (else the last "confirm" of a talk would start the talk again).
	var message_was_open: bool = message.busy
	message.update(Game.input, _cursor_se, _decision_se, _cancel_se)

	# a screen (menu, battle) is open: the map stands still
	if not scenes.is_empty():
		var open_scenes := scenes.duplicate()
		for sc in open_scenes:
			sc.tick_scene(sc == open_scenes[-1], not message_was_open)
		screen.update()
		if map_name_timer > 0:
			map_name_timer -= 1
		return

	# the main interpreter runs, or the next event starts
	if not transferring:
		if interpreter.is_running():
			interpreter.update()
		if not interpreter.is_running() and _transfer == null:
			_start_next_event()
	if _transfer != null and not message.busy:
		_perform_transfer()
	for c in _common_parallel:
		var ce: Dictionary = Game.common_event(c["id"])
		if not ce.is_empty() and Game.switch(int(ce.get("switch_id", 0))):
			if not c["interp"].is_running():
				c["interp"].setup(ce.get("list", []), 0, map_id)
			c["interp"].update()

	if not transferring and not message_was_open:
		player.update_input()
	player.update()
	for e in events:
		e.update()
	if not transferring and not player.is_moving():
		_check_map_crossing()
	_update_camera()
	screen.update()
	if map_name_timer > 0:
		map_name_timer -= 1


func _start_next_event() -> void:
	# like RGSS: refresh the pages first, so a switch that was just flipped counts
	if Game.need_refresh:
		refresh_events()
	if reserved_common_event > 0:
		var ce: Dictionary = Game.common_event(reserved_common_event)
		reserved_common_event = 0
		if not ce.is_empty():
			interpreter.setup(ce.get("list", []), 0, map_id)
			return
	# autorun common events
	for ce in Game.common_events:
		if ce is Dictionary and int(ce.get("trigger", 0)) == 1 and Game.switch(int(ce.get("switch_id", 0))) and (ce.get("list", []) as Array).size() > 1:
			interpreter.setup(ce["list"], 0, map_id)
			return
	for e in events:
		if not e.starting:
			continue
		e.starting = false
		if e.trigger < 3:
			e.lock()
		interpreter.setup(e.list, e.id, map_id)
		interpreter.on_finish = e.unlock
		return


## Waits a number of game ticks: await Game.world.wait(20)
func wait(ticks: int) -> void:
	for i in maxi(0, ticks):
		await ticked


## Runs something that blocks the player like an event does (a prompt, a menu).
func run_busy(co: Callable) -> Variant:
	_busy += 1
	var v: Variant = await co.call()
	_busy -= 1
	return v


func interpreter_running() -> bool:
	return interpreter.is_running() or transferring or _busy > 0 or not scenes.is_empty()


# ---------------------------------------------------------------------------
# screens (menus, battles) and the parts of the engine in their own scripts

## Puts a screen (scene.gd) on top; scene.open() does this.
func push_scene(sc) -> void:
	scenes.append(sc)


func pop_scene(sc) -> void:
	scenes.erase(sc)


func _draw_scenes(canvas) -> void:
	for sc in scenes:
		if not sc.show_map:
			canvas.fill(Rect2(0, 0, screen_size.x, screen_size.y), Color.BLACK)
		sc.draw(canvas)


## A part of the engine that has its own script in res://yarxp/, loaded when it is first
## needed: "pause", "party", "bag", "summary", "pokedex", "mart", "pc", "battles" (and
## the scripts they use themselves: "field_items", "battle", "battle_scene").
## null if the script is not there (or does not load), e.g. because you removed it to
## use your own.
func part(part_name: String) -> GDScript:
	var path := "res://yarxp/%s.gd" % part_name
	if not ResourceLoader.exists(path):
		return null
	var script := load(path) as GDScript
	return script if script != null and script.can_instantiate() else null


## Id of the event the main interpreter runs, -1 if none.
func main_event_id() -> int:
	return interpreter.event_id if interpreter.is_running() else -1


func any_move_route_forcing() -> bool:
	if player.move_route_forcing:
		return true
	for e in events:
		if e.move_route_forcing:
			return true
	return false


func refresh_events() -> void:
	Game.need_refresh = false
	for m in maps.values():
		m.refresh_events()


# ---------------------------------------------------------------------------
# scripts

## Runs a Ruby snippet of an event (see ruby.gd, bridge.gd). Never fails.
func run_script(src: String, event_id: int, script_map_id: int, from_interpreter = null) -> Variant:
	return await Ruby.run(bridge.context(event_id, script_map_id, null, from_interpreter), src)


## A script inside a move route.
func run_route_script(ch, src: String) -> void:
	var ev_id: int = ch.id if ch != player else -1
	Ruby.run(bridge.context(ev_id, map_id, ch), src)


# ---------------------------------------------------------------------------
# maps

func map_scene_path(id: int) -> String:
	return "res://generated/maps/Map%03d.tscn" % id


func current_map() -> Node:
	return maps.get(map_id)


## Pixel position of the current map's corner.
func current_offset() -> Vector2:
	var m = current_map()
	return m.position if m != null else Vector2.ZERO


func _load_map(id: int, origin: Vector2i) -> Node:
	var path := map_scene_path(id)
	if not ResourceLoader.exists(path):
		Game.unsupported("map %d does not exist" % id)
		return null
	var scene := load(path) as PackedScene
	if scene == null:
		Game.unsupported("map %d could not be loaded" % id)
		return null
	var m = scene.instantiate()
	m.origin = origin
	m.position = Vector2(origin * TILE)
	add_child(m)
	maps[id] = m
	return m


func _free_maps() -> void:
	for m in maps.values():
		remove_child(m)
		m.queue_free()
	maps.clear()
	events = []
	map_id = 0


## Makes a map the current one and loads its neighbours. keep = the player walked
## over a map edge: the maps that stay visible keep their events as they are.
func _setup_map(id: int, keep: bool = false) -> bool:
	var old_id := map_id
	if not keep or not maps.has(id):
		# a transfer to a map that does not exist: stay where we are
		if not ResourceLoader.exists(map_scene_path(id)):
			Game.unsupported("map %d does not exist" % id)
			return false
		_free_maps()
		if _load_map(id, Vector2i.ZERO) == null:
			return false
	var m = maps[id]
	map_id = id
	var wanted := {id: m.origin}
	for c in connections_of(id):
		if not wanted.has(c["map"]):
			wanted[c["map"]] = m.origin + c["offset"]
	for other in maps.keys():
		if not wanted.has(other):
			remove_child(maps[other])
			maps[other].queue_free()
			maps.erase(other)
	for other in wanted:
		if not maps.has(other):
			_load_map(other, wanted[other])
	events = m.events
	var visited: Dictionary = Game.flags.get("visited_maps", {})
	visited[str(id)] = true
	Game.flags["visited_maps"] = visited
	# temporary self switches (Essentials) only last until the map changes
	Game.temp_switches.clear()
	# like RGSS: a running event goes on after a transfer but belongs to no event any more
	if interpreter.is_running() and old_id != id:
		interpreter.event_id = 0
	if bool(m.data.get("autoplay_bgm", false)):
		Game.audio.play_bgm(m.data.get("bgm"))
	if bool(m.data.get("autoplay_bgs", false)):
		Game.audio.play_bgs(m.data.get("bgs"))
	_common_parallel = []
	for ce in Game.common_events:
		if ce is Dictionary and int(ce.get("trigger", 0)) == 2:
			_common_parallel.append({"id": int(ce.get("id", 0)), "interp": Interpreter.new(ce.get("list", []))})
	Game.need_refresh = true
	if old_id != id:
		if bool(PBS.map_metadata(id).get("ShowArea", false)) and Game.map_name(id) != Game.map_name(old_id):
			show_map_name()
		Game.map_entered.emit(id)
	return true


## Neighbours of a map from PBS/map_connections.txt: [{ map, offset (tiles) }].
## "44,S,43,5,N,0": map 5 lies below map 44, column 43 of 44 meets column 0 of 5.
func connections_of(id: int) -> Array:
	var out := []
	for c in PBS.map_connections():
		var m1 := int(c.get("map1", 0))
		var m2 := int(c.get("map2", 0))
		var other := 0
		var offset := Vector2i.ZERO
		if m1 == id:
			other = m2
			offset = _neighbour_offset(m1, str(c.get("edge1", "")), int(c.get("offset1", 0)), m2, int(c.get("offset2", 0)))
		elif m2 == id:
			other = m1
			offset = _neighbour_offset(m2, str(c.get("edge2", "")), int(c.get("offset2", 0)), m1, int(c.get("offset1", 0)))
		if other > 0 and ResourceLoader.exists(map_scene_path(other)):
			out.append({"map": other, "offset": offset})
	return out


func _map_size(id: int) -> Vector2i:
	var info: Dictionary = Game.map_info(id)
	return Vector2i(int(info.get("width", 0)), int(info.get("height", 0)))


## Position of map b relative to map a, which touches b with its edge (N, S, E, W).
func _neighbour_offset(a: int, edge: String, offset_a: int, b: int, offset_b: int) -> Vector2i:
	var size_a := _map_size(a)
	var size_b := _map_size(b)
	match edge.substr(0, 1).to_upper():
		"N":
			return Vector2i(offset_a - offset_b, -size_b.y)
		"S":
			return Vector2i(offset_a - offset_b, size_a.y)
		"W":
			return Vector2i(-size_b.x, offset_a - offset_b)
		"E":
			return Vector2i(size_a.x, offset_a - offset_b)
	return Vector2i(size_a.x, 0)


## The loaded map that contains the tile (coordinates of the current map), null if none.
func instance_at(x: int, y: int) -> Node:
	var cur = current_map()
	if cur == null:
		return null
	if cur.contains(x, y):
		return cur
	for m in maps.values():
		if m != cur and m.contains(x - (m.origin.x - cur.origin.x), y - (m.origin.y - cur.origin.y)):
			return m
	return null


func valid(x: int, y: int) -> bool:
	return instance_at(x, y) != null


## RPG Maker XP passability of a tile in direction d (2, 4, 6, 8; 0 = any).
func passable(x: int, y: int, d: int, who = null) -> bool:
	var cur = current_map()
	var inst = instance_at(x, y)
	if inst == null:
		return false
	var lx: int = x - (inst.origin.x - cur.origin.x)
	var ly: int = y - (inst.origin.y - cur.origin.y)
	var bit: int = {2: 1, 4: 2, 6: 4, 8: 8}.get(d, 0)
	# events with a tile graphic block like tiles
	if inst == cur:
		for e in events:
			if e == who or e.tile_id <= 0 or e.through or not e.at(lx, ly):
				continue
			var pass_bits: int = inst.tile_passage(e.tile_id)
			if (pass_bits & bit) != 0 or (pass_bits & 0x0f) == 0x0f:
				return false
			if inst.tile_priority(e.tile_id) == 0:
				return true
	var is_player: bool = who != null and who == player
	var on_bridge := int(Game.flags.get("bridge", 0)) > 0
	for z in range(2, -1, -1):
		var td: TileData = inst.tile_data(lx, ly, z)
		if td == null:
			continue
		var pass_bits := int(td.get_custom_data("passage"))
		if is_player:
			# Essentials Game_Map#playerPassable?: bridges only count while on a bridge
			var tag := int(td.get_custom_data("terrain_tag"))
			if tag == TERRAIN_BRIDGE:
				if not on_bridge:
					continue
				return (pass_bits & bit) == 0 and (pass_bits & 0x0f) != 0x0f
			if tag == TERRAIN_NEUTRAL:
				continue
		if (pass_bits & bit) != 0 or (pass_bits & 0x0f) == 0x0f:
			return false
		if int(td.get_custom_data("priority")) == 0:
			return true
	return true


func _tile_flag(x: int, y: int, flag: int) -> bool:
	var cur = current_map()
	var inst = instance_at(x, y)
	if inst == null:
		return false
	var lx: int = x - (inst.origin.x - cur.origin.x)
	var ly: int = y - (inst.origin.y - cur.origin.y)
	for z in range(2, -1, -1):
		var td: TileData = inst.tile_data(lx, ly, z)
		if td != null and (int(td.get_custom_data("passage")) & flag) != 0:
			return true
	return false


## Counter tiles (passage bit 0x80): talking across them reaches the tile behind.
func is_counter(x: int, y: int) -> bool:
	return _tile_flag(x, y, 0x80)


## Bush tiles (passage bit 0x40), e.g. tall grass.
func is_bush(x: int, y: int) -> bool:
	return _tile_flag(x, y, 0x40)


## Terrain tag of the top layer that has one (Essentials: 1 Ledge, 2 Grass, 5-9 water, ...).
func terrain_tag(x: int, y: int) -> int:
	var cur = current_map()
	var inst = instance_at(x, y)
	if inst == null:
		return 0
	var lx: int = x - (inst.origin.x - cur.origin.x)
	var ly: int = y - (inst.origin.y - cur.origin.y)
	for z in range(2, -1, -1):
		var td: TileData = inst.tile_data(lx, ly, z)
		if td != null and int(td.get_custom_data("terrain_tag")) > 0:
			return int(td.get_custom_data("terrain_tag"))
	return 0


## Does a character on the tile block the way?
func character_blocks(x: int, y: int, who) -> bool:
	for e in events:
		if e == who or e.through or not e.at(x, y):
			continue
		# events with a tile graphic are checked by passable()
		if e.character_name != "" and e.tile_id <= 0:
			return true
	if who != player and not player.through and player.x == x and player.y == y and player.character_name != "":
		return true
	return false


func events_at(x: int, y: int) -> Array:
	var out := []
	for e in events:
		if not e.page.is_empty() and e.at(x, y):
			out.append(e)
	return out


func event(id: int):
	var m = current_map()
	return m.event(id) if m != null else null


# ---------------------------------------------------------------------------
# transfers

## "Transfer Player": carried out by the next tick, with a short fade.
func reserve_transfer(target_map: int, x: int, y: int, dir: int, fade: bool) -> void:
	_transfer = {"map": target_map, "x": x, "y": y, "dir": dir, "fade": fade}
	transferring = true


func _perform_transfer() -> void:
	Game.reset_encounter_steps()
	var t: Dictionary = _transfer
	_transfer = null
	if t["fade"]:
		for i in range(1, 9):
			screen.set_fade(i / 8.0)
			await ticked
	# Essentials Scene_Map#transfer_player calls pbBridgeOff on every transfer
	Game.flags["bridge"] = 0
	if int(t["map"]) == map_id or _setup_map(int(t["map"])):
		player.moveto(int(t["x"]), int(t["y"]))
		if int(t["dir"]) != 0:
			player.direction = int(t["dir"])
		center_camera(true)
		_prev_display = Vector2(display_x, display_y)
		refresh_events()
	if t["fade"]:
		for i in range(7, -1, -1):
			screen.set_fade(i / 8.0)
			await ticked
	screen.set_fade(0.0)
	transferring = false


## The player walked over the map edge into a neighbour map: that map becomes the current one.
func _check_map_crossing() -> void:
	var cur = current_map()
	if cur == null or cur.contains(player.x, player.y):
		return
	var inst = instance_at(player.x, player.y)
	if inst == null or inst == cur:
		return
	var d: Vector2i = inst.origin - cur.origin
	player.x -= d.x
	player.y -= d.y
	player.real_x -= d.x * 128.0
	player.real_y -= d.y * 128.0
	player._prev_real -= Vector2(d * 128)
	display_x -= d.x * 128.0
	display_y -= d.y * 128.0
	_prev_display -= Vector2(d * 128)
	_setup_map(inst.map_id, true)


# ---------------------------------------------------------------------------
# camera

## Centres the camera on the player (plus the "Scroll Map" offset). reset drops the offset.
func center_camera(reset: bool = false) -> void:
	if reset:
		_scroll = null
		_scroll_off = Vector2.ZERO
	display_x = player.real_x - (screen_size.x / 2.0 - 16.0) * 4.0 + _scroll_off.x
	display_y = player.real_y - (screen_size.y / 2.0 - 16.0) * 4.0 + _scroll_off.y
	_clamp_camera()


func _has_neighbour(edge: int) -> bool:
	var cur = current_map()
	for m in maps.values():
		if m == cur:
			continue
		var o: Vector2i = m.origin - cur.origin
		if (edge == 4 and o.x < 0) or (edge == 6 and o.x >= cur.map_size.x) or (edge == 8 and o.y < 0) or (edge == 2 and o.y >= cur.map_size.y):
			return true
	return false


func _clamp_camera() -> void:
	var cur = current_map()
	if cur == null:
		return
	var max_x: float = (cur.map_size.x * TILE - screen_size.x) * 4.0
	var max_y: float = (cur.map_size.y * TILE - screen_size.y) * 4.0
	if max_x < 0.0:
		display_x = max_x / 2.0
	else:
		if not _has_neighbour(4):
			display_x = maxf(0.0, display_x)
		if not _has_neighbour(6):
			display_x = minf(max_x, display_x)
	if max_y < 0.0:
		display_y = max_y / 2.0
	else:
		if not _has_neighbour(8):
			display_y = maxf(0.0, display_y)
		if not _has_neighbour(2):
			display_y = minf(max_y, display_y)


func _update_camera() -> void:
	if _scroll is Dictionary:
		var d := minf(float(_scroll["rest"]), pow(2.0, float(_scroll["speed"])))
		_scroll_off.x += DIR_DX.get(int(_scroll["dir"]), 0) * d
		_scroll_off.y += DIR_DY.get(int(_scroll["dir"]), 0) * d
		_scroll["rest"] = float(_scroll["rest"]) - d
		if float(_scroll["rest"]) <= 0.0:
			_scroll = null
		center_camera()
		# like RPG Maker XP: scrolling stops at the map edge, keep only what applied
		_scroll_off.x = display_x - (player.real_x - (screen_size.x / 2.0 - 16.0) * 4.0)
		_scroll_off.y = display_y - (player.real_y - (screen_size.y / 2.0 - 16.0) * 4.0)
		return
	center_camera()


## RPG Maker XP "Scroll Map": the camera moves and stays until it is scrolled back.
func scroll_map(dir: int, distance: int, speed: int) -> void:
	_scroll = {"dir": dir, "rest": distance * 128.0, "speed": speed}


func is_scrolling() -> bool:
	return _scroll != null


# ---------------------------------------------------------------------------
# steps, trainers, encounters

## A character finished a step or a jump.
func on_step_taken(_ch) -> void:
	pass


func on_player_step() -> void:
	var blocked: bool = interpreter.is_running() or transferring or _busy > 0
	# a Repel lasts a number of steps (field_items.gd sets Game.flags["repel"])
	var repel := int(Game.flags.get("repel", 0))
	if repel > 0:
		Game.flags["repel"] = repel - 1
		if repel == 1 and not blocked and not message.busy:
			run_busy(func() -> void: await message.show(TEXT["repel_off"]))
			return
	if blocked or player.debug_through:
		return
	if check_trainers():
		return
	var enc: Dictionary = Game.roll_encounter(map_id, terrain_tag(player.x, player.y))
	if not enc.is_empty():
		run_busy(_wild_encounter.bind(enc))


## Trainers with "Trainer(n)" in their name or a comment spot the player in their line of sight.
func check_trainers() -> bool:
	var p = player
	for e in events:
		if e.page.is_empty() or e.trigger != 2 or e.trainer_range < 0 or e.starting:
			continue
		var dx: int = signi(p.x - e.x)
		var dy: int = signi(p.y - e.y)
		var dist: int = absi(p.x - e.x) + absi(p.y - e.y)
		if dist == 0 or dist > e.trainer_range:
			continue
		var dir := 0
		if dx == 0:
			dir = 2 if dy > 0 else 8
		elif dy == 0:
			dir = 6 if dx > 0 else 4
		if dir == 0 or dir != e.direction:
			continue
		# a clear line of sight: every tile in between is passable
		var ok := true
		for k in range(1, dist):
			var tx: int = e.x + dx * k
			var ty: int = e.y + dy * k
			if not passable(tx, ty, dir, e) or character_blocks(tx, ty, e):
				ok = false
				break
		if not ok:
			continue
		e.start()
		return true
	return false


## Essentials pbNoticePlayer: shows "!" and walks up to the player.
func notice_player(event_id: int) -> void:
	var e = event(event_id)
	if e == null:
		return
	Game.audio.play_se({"name": "Exclaim"})
	exclaim[e] = 30
	await wait(30)
	var p = player
	for guard in 20:
		if absi(p.x - e.x) + absi(p.y - e.y) <= 1:
			break
		e.move_toward_character(p)
		if not e.is_moving():
			break
		while e.is_moving():
			await ticked
	e.turn_toward(p)


## A wild Pokémon appears: the battle starts (battles.gd). Connect to Game.wild_encounter
## to start a battle of your own instead. Without a Pokémon that can fight nothing happens.
func _wild_encounter(enc: Dictionary) -> void:
	Game.wild_encounter.emit(enc["species"], enc["level"], enc["type"])
	if not Game.wild_encounter.get_connections().is_empty() or Pkmn.first_able(Game.party) < 0:
		return
	var battles := part("battles")
	if battles == null:
		Game.register_seen(enc["species"])
		await message.show(TEXT["wild"] % [PBS.species_name(enc["species"]), enc["level"]])
		return
	await battles.wild_battle(self, str(enc["species"]), int(enc["level"]))


func set_weather(type: Variant, power: int, _ticks: int) -> void:
	var weather_name := str(type) if type != null else "None"
	if weather_name == "0" or weather_name == "":
		weather_name = "None"
	Game.flags["weather"] = {"type": weather_name, "power": power}
	if weather_name != "None":
		Game.unsupported("weather (%s)" % weather_name)


## The menu button: the pause menu (pause.gd). Without that script a small menu to save.
func open_menu() -> void:
	run_busy(_menu)


func _menu() -> void:
	Game.system_se("decision_se")
	var pause := part("pause")
	if pause != null:
		await pause.open_menu(self)
		return
	var r: Variant = await message.choose([TEXT["save"], TEXT["close"]], 2)
	if r is int and int(r) == 0:
		if Game.save_game():
			Game.audio.play_jingle("GUI save game")
			await message.show(TEXT["saved"])
		else:
			await message.show(TEXT["not_saved"])


func _on_unsupported(what: String) -> void:
	if show_unsupported:
		_toasts.append({"text": what, "ticks": 160})
		if _toasts.size() > 3:
			_toasts.pop_front()


func game_over() -> void:
	Game.unsupported("game over (the game starts again)")
	start_game()


func to_title() -> void:
	start_game()


# ---------------------------------------------------------------------------
# text entry, signs

## Asks for a text (player name ...). Returns the text; an empty entry gives initial.
func enter_text(label: String, initial: String = "", max_length: int = 12) -> String:
	if text_entry_override.is_valid():
		return str(text_entry_override.call(label, initial))
	var panel := PanelContainer.new()
	panel.set_anchors_preset(Control.PRESET_CENTER)
	panel.grow_horizontal = Control.GROW_DIRECTION_BOTH
	panel.grow_vertical = Control.GROW_DIRECTION_BOTH
	var box := VBoxContainer.new()
	panel.add_child(box)
	var caption := Label.new()
	caption.text = label
	box.add_child(caption)
	var edit := LineEdit.new()
	edit.text = initial
	edit.max_length = maxi(1, max_length)
	edit.custom_minimum_size = Vector2(220, 0)
	box.add_child(edit)
	var hint := Label.new()
	hint.text = "Enter = OK"
	hint.modulate.a = 0.6
	box.add_child(hint)
	_entry_layer.add_child(panel)
	Game.input.text_entry = true
	edit.grab_focus()
	edit.select_all()
	var text: String = await edit.text_submitted
	Game.input.text_entry = false
	panel.queue_free()
	# the Enter that closed the field must not also confirm the next message
	await wait(2)
	text = text.strip_edges()
	return text if text != "" else initial


## Location sign like in Essentials (map_metadata.txt: ShowArea = true).
func show_map_name() -> void:
	map_name_timer = 120


func _draw_overlays(canvas) -> void:
	if map_name_timer > 0:
		var t := map_name_timer
		var y := 0.0
		if t > 100:
			y = -(t - 100) * 3.0
		elif t < 20:
			y = -(20 - t) * 3.0
		canvas.fill(Rect2(0, y, 260, 44), Color(248 / 255.0, 248 / 255.0, 248 / 255.0, 0.92))
		canvas.text(Game.map_name(map_id), 16, y + 8, {"shadow": null})
	for e in exclaim:
		if not is_instance_valid(e):
			continue
		var pos: Vector2 = e.get_global_transform_with_canvas().origin
		var top := pos.y - 32.0
		if e.sprite.texture != null and e.tile_id <= 0:
			top = pos.y - e.sprite.texture.get_height() / 4.0
		canvas.fill(Rect2(pos.x - 9, top - 30, 18, 26), Color(248 / 255.0, 248 / 255.0, 248 / 255.0))
		canvas.text("!", pos.x, top - 31, {"align": "center", "color": Color(232 / 255.0, 32 / 255.0, 16 / 255.0), "shadow": null})
	var ty := 52.0 if map_name_timer > 0 else 4.0
	for t in _toasts:
		var label := "Not supported yet: " + str(t["text"])
		canvas.fill(Rect2(4, ty, minf(screen_size.x - 8, canvas.text_width(label, {"small": true}) + 12), 24), Color(0, 0, 0, 0.6))
		canvas.text(label, 10, ty + 2, {"small": true, "color": Color.WHITE, "shadow": null, "max_w": screen_size.x - 20})
		ty += 26.0
