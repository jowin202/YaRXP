extends Node2D
## Root of the game (main scene), written by YaRXP.
## Loads the current map and the maps connected to it (PBS/map_connections.txt), so
## the player can walk from one map into the next. Handles the camera, map music,
## the location sign (PBS/map_metadata.txt ShowArea), triggers and wild encounters.

const TILE := 32
const DIR_VEC := {2: Vector2i(0, 1), 4: Vector2i(-1, 0), 6: Vector2i(1, 0), 8: Vector2i(0, -1)}
const PlayerScript := preload("res://yarxp/player.gd")
const MessageScript := preload("res://yarxp/message.gd")

var player  # player.gd
var camera: Camera2D
var bgm: AudioStreamPlayer
var message  # message.gd
var fade: ColorRect
var sign_label: Label

var maps := {}  # map id -> map node (map.gd), all loaded maps
var current_map_id := 0
## True during transfers and messages: nothing moves.
var busy := false
var _bgm_path := ""


func _ready() -> void:
	y_sort_enabled = true
	Game.world = self
	Game.state_changed.connect(_on_state_changed)

	player = PlayerScript.new()
	player.name = "Player"
	add_child(player)
	camera = Camera2D.new()
	camera.position = Vector2(0, -TILE / 2.0)
	player.add_child(camera)
	bgm = AudioStreamPlayer.new()
	add_child(bgm)

	var ui := CanvasLayer.new()
	ui.layer = 10
	add_child(ui)
	sign_label = Label.new()
	sign_label.position = Vector2(8, 8)
	sign_label.add_theme_color_override("font_outline_color", Color.BLACK)
	sign_label.add_theme_constant_override("outline_size", 4)
	sign_label.visible = false
	ui.add_child(sign_label)
	fade = ColorRect.new()
	fade.color = Color.BLACK
	fade.set_anchors_preset(Control.PRESET_FULL_RECT)
	fade.mouse_filter = Control.MOUSE_FILTER_IGNORE
	ui.add_child(fade)
	message = MessageScript.new()
	add_child(message)

	var start: Dictionary = Game.system.get("start", {})
	await transfer(int(start.get("map", 1)), int(start.get("x", 0)), int(start.get("y", 0)), 2)


# ---------------------------------------------------------------------------
# maps

func map_scene_path(map_id: int) -> String:
	return "res://generated/maps/Map%03d.tscn" % map_id


## The loaded map which contains the world tile, null if none.
func map_at(world_tile: Vector2i) -> Node:
	for m in maps.values():
		if m.contains(world_tile - m.origin):
			return m
	return null


func current_map() -> Node:
	return maps.get(current_map_id)


func _load_map(map_id: int, origin: Vector2i) -> Node:
	var path := map_scene_path(map_id)
	if not ResourceLoader.exists(path):
		push_warning("Map %d does not exist (%s)" % [map_id, path])
		return null
	var m = (load(path) as PackedScene).instantiate()
	m.origin = origin
	m.position = Vector2(origin * TILE)
	add_child(m)
	maps[map_id] = m
	return m


## Makes map_id the current map: loads its connected maps, unloads all others.
func _set_current_map(map_id: int) -> void:
	var m = maps.get(map_id)
	if m == null:
		m = _load_map(map_id, Vector2i.ZERO)
	if m == null:
		return
	current_map_id = map_id
	var wanted := {map_id: m.origin}
	for c in connections_of(map_id):
		if not wanted.has(c.map):
			wanted[c.map] = m.origin + c.offset
	for id in maps.keys():
		if not wanted.has(id):
			maps[id].queue_free()
			maps.erase(id)
	for id in wanted:
		if not maps.has(id):
			_load_map(id, wanted[id])
	_update_camera_limits()
	_play_map_bgm(map_id)
	_show_location(map_id)
	Game.map_entered.emit(map_id)


## Neighbours of a map from PBS/map_connections.txt: [{ map, offset (tiles) }].
## "44,S,43,5,N,0": map 5 lies below map 44, column 43 of 44 meets column 0 of 5.
func connections_of(map_id: int) -> Array:
	var out := []
	for c in PBS.map_connections():
		var m1 := int(c.get("map1", 0))
		var m2 := int(c.get("map2", 0))
		if m1 == map_id:
			out.append({"map": m2, "offset": _neighbour_offset(m1, str(c.get("edge1", "")), int(c.get("offset1", 0)), m2, int(c.get("offset2", 0)))})
		elif m2 == map_id:
			out.append({"map": m1, "offset": _neighbour_offset(m2, str(c.get("edge2", "")), int(c.get("offset2", 0)), m1, int(c.get("offset1", 0)))})
	return out


func _map_size(map_id: int) -> Vector2i:
	var info: Dictionary = Game.map_info(map_id)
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


## Fades out, loads the map, places the player and fades in again.
func transfer(map_id: int, x: int, y: int, dir: int = 0) -> void:
	busy = true
	player.locked = true
	if fade.color.a < 1.0:
		await _fade_to(1.0)
	for m in maps.values():
		m.queue_free()
	maps.clear()
	current_map_id = 0
	if _load_map(map_id, Vector2i.ZERO) != null:
		_set_current_map(map_id)
	player.place(Vector2i(x, y))
	player.turn(dir)
	camera.reset_smoothing()
	await _fade_to(0.0)
	player.locked = false
	busy = false


func _fade_to(alpha: float) -> void:
	var tween := create_tween()
	tween.tween_property(fade, "color:a", alpha, 0.25)
	await tween.finished


func _update_camera_limits() -> void:
	var m = current_map()
	if m == null:
		return
	var screen := get_viewport_rect().size
	var top_left := Vector2(m.origin * TILE)
	var size := Vector2(m.map_size * TILE)
	# maps with neighbours scroll freely, like in Essentials
	if not connections_of(current_map_id).is_empty():
		camera.limit_left = -10000000
		camera.limit_top = -10000000
		camera.limit_right = 10000000
		camera.limit_bottom = 10000000
		return
	# smaller than the screen: centred
	var left := top_left.x - maxf(0.0, (screen.x - size.x) / 2.0)
	var top := top_left.y - maxf(0.0, (screen.y - size.y) / 2.0)
	camera.limit_left = int(left)
	camera.limit_top = int(top)
	camera.limit_right = int(maxf(left + screen.x, top_left.x + size.x))
	camera.limit_bottom = int(maxf(top + screen.y, top_left.y + size.y))


func _play_map_bgm(map_id: int) -> void:
	var m = maps.get(map_id)
	if m == null or not bool(m.data.get("autoplay_bgm", false)):
		return
	var audio: Dictionary = m.data.get("bgm", {})
	var path: String = Game.asset("Audio/BGM", str(audio.get("name", "")))
	if path == _bgm_path:
		return
	_bgm_path = path
	bgm.stop()
	if path == "" or not ResourceLoader.exists(path):
		return  # e.g. MIDI, which Godot cannot play
	var stream := load(path) as AudioStream
	if stream != null and "loop" in stream:
		stream.set("loop", true)
	bgm.stream = stream
	bgm.volume_db = linear_to_db(maxf(0.01, float(audio.get("volume", 100)) / 100.0))
	bgm.pitch_scale = maxf(0.1, float(audio.get("pitch", 100)) / 100.0)
	bgm.play()


## Location sign like in Essentials (map_metadata.txt: ShowArea = true).
func _show_location(map_id: int) -> void:
	if not bool(PBS.map_metadata(map_id).get("ShowArea", false)):
		return
	sign_label.text = Game.map_name(map_id)
	sign_label.visible = true
	get_tree().create_timer(2.0).timeout.connect(_hide_location.bind(sign_label.text))


func _hide_location(text: String) -> void:
	if sign_label.text == text:
		sign_label.visible = false


# ---------------------------------------------------------------------------
# movement and triggers

## RPG Maker XP passability, across map borders; also checks events and the player.
func can_move(character: Node, from: Vector2i, d: int) -> bool:
	var to: Vector2i = from + DIR_VEC[d]
	var map_from = map_at(from)
	var map_to = map_at(to)
	if map_to == null:
		return false
	if map_from != null and not map_from.passable(from - map_from.origin, d):
		return false
	if not map_to.passable(to - map_to.origin, 10 - d):
		return false
	for e in map_to.events_at(to - map_to.origin):
		if e != character and e.blocks():
			return false
	if character != player and player.world_tile() == to:
		return false
	return true


## Action button: events on the player's tile, then in front (across counters).
func action(p: Node) -> void:
	if busy:
		return
	if _trigger_at(p.world_tile(), [0], true):
		return
	var front: Vector2i = p.world_tile() + DIR_VEC[p.direction]
	if _trigger_at(front, [0], false):
		return
	var m = map_at(front)
	if m != null and m.is_counter(front - m.origin):
		_trigger_at(front + DIR_VEC[p.direction], [0], false)


## The player walked against something: touch events in front.
func bump(p: Node, d: int) -> void:
	if not busy:
		_trigger_at(p.world_tile() + DIR_VEC[d], [1, 2], false)


## After every step: touch events below the player, map connections, encounters.
func player_moved(p: Node) -> void:
	var m = map_at(p.world_tile())
	if m != null and m.map_id != current_map_id:
		_set_current_map(m.map_id)
	if _trigger_at(p.world_tile(), [1, 2], true):
		return
	m = current_map()
	if m == null:
		return
	var enc: Dictionary = Game.roll_encounter(current_map_id, m.terrain_tag(p.world_tile() - m.origin))
	if not enc.is_empty():
		_wild_encounter(enc)


func _trigger_at(world_tile: Vector2i, triggers: Array, over_only: bool) -> bool:
	var m = map_at(world_tile)
	if m == null:
		return false
	for e in m.events_at(world_tile - m.origin):
		if e.trigger in triggers and (not over_only or e.is_over_trigger()) and not e.page.is_empty():
			run_event(e)
			return true
	return false


## Runs an event: emits Game.event_triggered; without a connected interpreter the
## first message of the page is shown and "Transfer Player" is carried out.
func run_event(e: Node) -> void:
	if e.trigger in [0, 1, 2]:
		e.turn_toward(player.world_tile())
	Game.event_triggered.emit(e, e.page)
	var list: Array = e.page.get("list", [])
	if Game.event_triggered.get_connections().is_empty():
		var text := _first_message(list)
		if text != "":
			await show_message(text)
	if Game.builtin_transfer:
		for cmd in list:
			var params: Array = cmd.get("parameters", [])
			# 201 Transfer Player, designation 0 = direct
			if int(cmd.get("code", 0)) == 201 and params.size() >= 5 and int(params[0]) == 0:
				await transfer(int(params[1]), int(params[2]), int(params[3]), int(params[4]))
				return


## Text of the first "Show Text" (101 + 401 lines), Essentials control codes removed.
func _first_message(list: Array) -> String:
	var lines := []
	var found := false
	for cmd in list:
		var code := int(cmd.get("code", 0))
		var params: Array = cmd.get("parameters", [])
		if code == 101 and not found:
			found = true
			lines.append(str(params[0]) if params.size() > 0 else "")
		elif code == 401 and found:
			lines.append(str(params[0]) if params.size() > 0 else "")
		elif found:
			break
	var text := " ".join(lines).replace("\\PN", Game.player_name).replace("\\n", "\n")
	var codes := RegEx.create_from_string("\\\\[A-Za-z]+(\\[[^\\]]*\\])?|\\\\[.!|^<>]")
	return codes.sub(text, "", true).strip_edges()


func show_message(text: String, picture: Texture2D = null) -> void:
	busy = true
	player.locked = true
	await message.show_text(text, picture)
	player.locked = false
	busy = false


func _wild_encounter(enc: Dictionary) -> void:
	Game.wild_encounter.emit(enc.species, enc.level, enc.type)
	if Game.wild_encounter.get_connections().is_empty():
		var picture := Game.load_texture(PBS.pokemon_graphic(enc.species, "Front"))
		await show_message("A wild %s appeared! (Lv. %d)" % [PBS.species_name(enc.species), enc.level], picture)


func _on_state_changed() -> void:
	for m in maps.values():
		m.refresh_events()
