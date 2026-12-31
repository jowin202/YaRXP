@tool
extends "res://yarxp/character.gd"
## An RPG Maker XP event, written by YaRXP after Game_Event.
## The scene stores a preview graphic so the event is visible in the editor. In the
## game the active page (the last one whose conditions are met) decides graphic,
## movement, trigger and commands. The event data (all pages with their command
## lists) is in res://data/maps/MapNNN.json.

const Interpreter := preload("res://yarxp/interpreter.gd")

## RPG Maker XP triggers
enum Trigger { ACTION, PLAYER_TOUCH, EVENT_TOUCH, AUTORUN, PARALLEL }

@export var event_id := 0
@export var preview_texture: Texture2D:
	set(value):
		preview_texture = value
		_apply_preview()
@export var preview_direction := 2:
	set(value):
		preview_direction = value
		_apply_preview()
@export var preview_pattern := 0:
	set(value):
		preview_pattern = value
		_apply_preview()
## > 0: preview_texture is the tileset, this tile is shown.
@export var preview_tile_id := 0:
	set(value):
		preview_tile_id = value
		_apply_preview()

var map_id := 0
var data: Dictionary = {}  # event from the map json: id, name, x, y, pages
var page: Dictionary = {}  # active page, {} if none
var page_index := -2
var list: Array = []       # commands of the active page
var trigger := -1
var move_type := 0
var starting := false
var erased := false
## Interpreter of a page with the trigger "Parallel Process", else null.
var parallel = null
## Essentials: "Trainer(n)" in the name or a comment = sight range in tiles, -1 = none.
var trainer_range := -1
var event_name := ""


func _apply_preview() -> void:
	if not Engine.is_editor_hint() or sprite == null:
		return
	direction = preview_direction
	pattern = preview_pattern
	if preview_tile_id >= 384:
		set_tile_graphic(preview_texture, preview_tile_id)
	else:
		set_charset_texture(preview_texture)


func _ready() -> void:
	if Engine.is_editor_hint():
		_apply_preview()


## Called by the map: event data and position.
func setup(p_map_id: int, p_tileset_id: int, p_data: Dictionary) -> void:
	map_id = p_map_id
	tileset_id = p_tileset_id
	data = p_data
	id = event_id
	event_name = str(data.get("name", ""))
	moveto(int(data.get("x", 0)), int(data.get("y", 0)))
	var size := Game._regex("(?i)size\\((\\d+),\\s*(\\d+)\\)").search(event_name)
	if size != null:
		width = maxi(1, size.get_string(1).to_int())
		height = maxi(1, size.get_string(2).to_int())
	refresh()
	render(1.0)


func _conditions_met(p: Dictionary) -> bool:
	var c: Dictionary = p.get("condition", {})
	if c.get("switch1_valid", false) and not Game.switch(int(c.get("switch1_id", 0)), id, map_id):
		return false
	if c.get("switch2_valid", false) and not Game.switch(int(c.get("switch2_id", 0)), id, map_id):
		return false
	if c.get("variable_valid", false) and Game.variable_int(int(c.get("variable_id", 0))) < int(c.get("variable_value", 0)):
		return false
	if c.get("self_switch_valid", false) and not Game.self_switch(map_id, id, str(c.get("self_switch_ch", "A"))):
		return false
	return true


## Chooses the active page again (after switches/variables changed).
func refresh() -> void:
	var pages: Array = data.get("pages", [])
	var i := -1
	if not erased:
		for k in range(pages.size() - 1, -1, -1):
			if _conditions_met(pages[k]):
				i = k
				break
	if i == page_index:
		return
	page_index = i
	starting = false
	if i < 0:
		page = {}
		tile_id = 0
		character_name = ""
		through = true
		trigger = -1
		list = []
		parallel = null
		return
	page = pages[i]
	var g: Dictionary = page.get("graphic", {})
	tile_id = int(g.get("tile_id", 0))
	character_name = str(g.get("character_name", ""))
	direction = int(g.get("direction", 2))
	pattern = int(g.get("pattern", 0))
	original_pattern = pattern
	opacity = int(g.get("opacity", 255))
	blend_type = int(g.get("blend_type", 0))
	move_type = int(page.get("move_type", 0))
	move_speed = float(page.get("move_speed", 3))
	move_frequency = int(page.get("move_frequency", 3))
	move_route = page.get("move_route")
	move_route_index = 0
	move_route_forcing = false
	_has_original_route = false
	walk_anime = bool(page.get("walk_anime", true))
	step_anime = bool(page.get("step_anime", false))
	direction_fix = bool(page.get("direction_fix", false))
	through = bool(page.get("through", false))
	always_on_top = bool(page.get("always_on_top", false))
	trigger = int(page.get("trigger", 0))
	list = page.get("list", [])
	trainer_range = -1
	var by_name := Game._regex("(?i)Trainer\\((\\d+)\\)").search(event_name)
	if by_name != null:
		trainer_range = by_name.get_string(1).to_int()
	for c in list:
		var code := int(c.get("code", 0))
		if code != 108 and code != 408:
			continue
		var params: Array = c.get("parameters", [])
		if params.is_empty():
			continue
		var m := Game._regex("(?i)^Trainer\\((\\d+)\\)").search(str(params[0]))
		if m != null:
			trainer_range = m.get_string(1).to_int()
	parallel = Interpreter.new(list, id, map_id) if trigger == Trigger.PARALLEL else null
	check_event_trigger_auto()


## Marks the event to be run by the world's interpreter.
func start() -> void:
	if list.size() > 1 or (list.size() == 1 and int(list[0].get("code", 0)) != 0):
		starting = true


## "Erase Event": gone until the map is loaded again.
func erase() -> void:
	erased = true
	refresh()


func check_event_trigger_auto() -> void:
	if trigger == Trigger.AUTORUN:
		start()


func check_event_trigger_touch(tx: int, ty: int) -> bool:
	var w = Game.world
	if w.interpreter_running():
		return false
	var p = w.player
	if trigger == Trigger.EVENT_TOUCH and p.x == tx and p.y == ty and not is_jumping() and not is_over_trigger():
		start()
		return true
	return false


## RGSS over_trigger?: is the event "below" characters (no charset, or "Through")?
func is_over_trigger() -> bool:
	return not (character_name != "" and not through)


func _update_self_movement() -> void:
	var w = Game.world
	if w.interpreter_running() and w.main_event_id() == id:
		return
	if is_moving() or is_jumping():
		return
	var f := move_frequency
	if _stop_count <= (40 - f * 2) * (6 - f):
		return
	match move_type:
		1:
			move(DIRS[randi() % 4])
		2:
			var p = w.player
			if absi(x - p.x) + absi(y - p.y) >= 20:
				move(DIRS[randi() % 4])
			elif randf() < 0.8:
				move_toward_character(p)
			else:
				move(DIRS[randi() % 4])
		3:
			move_type_custom()


func update() -> void:
	super.update()
	check_event_trigger_auto()
	if parallel != null:
		parallel.update()
