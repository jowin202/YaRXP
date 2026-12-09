@tool
extends "res://yarxp/character.gd"
## An RPG Maker XP event, written by YaRXP.
## The scene stores a preview graphic so the event is visible in the editor. In the
## game, the active page (Game.active_page_index) decides graphic and behaviour.
## The event data (all pages with their command lists) is in res://data/maps/MapNNN.json.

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
var tileset_id := 0
var data: Dictionary = {}  # event from the map json: id, name, x, y, pages
var page: Dictionary = {}  # active page, {} if none
var page_index := -2
var move_type := 0
var move_frequency := 3
var trigger := 0
var tile_id := 0
var _wait := 1.0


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
func setup(p_map_id: int, p_tileset_id: int, p_origin: Vector2i, p_data: Dictionary) -> void:
	map_id = p_map_id
	tileset_id = p_tileset_id
	origin = p_origin
	data = p_data
	place(Vector2i(int(data.get("x", 0)), int(data.get("y", 0))))
	refresh()


## Chooses the active page again (after switches/variables changed).
func refresh() -> void:
	var i: int = Game.active_page_index(map_id, data)
	if i == page_index:
		return
	page_index = i
	if i < 0:
		page = {}
		visible = false
		through = true
		trigger = -1
		tile_id = 0
		return
	page = data["pages"][i]
	visible = true
	var g: Dictionary = page.get("graphic", {})
	direction = int(g.get("direction", 2))
	pattern = int(g.get("pattern", 0))
	original_pattern = pattern
	tile_id = int(g.get("tile_id", 0))
	if tile_id >= 384:
		var ts: Dictionary = Game.tileset(tileset_id)
		set_tile_graphic(Game.load_texture(str(ts.get("image", ""))), tile_id)
	else:
		set_charset(str(g.get("character_path", "")))
	sprite.modulate.a = float(g.get("opacity", 255)) / 255.0
	move_speed = int(page.get("move_speed", 3))
	move_frequency = int(page.get("move_frequency", 3))
	move_type = int(page.get("move_type", 0))
	walk_anime = bool(page.get("walk_anime", true))
	step_anime = bool(page.get("step_anime", false))
	direction_fix = bool(page.get("direction_fix", false))
	through = bool(page.get("through", false))
	trigger = int(page.get("trigger", 0))
	z_index = 2 if bool(page.get("always_on_top", false)) else 1


## Blocks other characters (RPG Maker XP: only events with a charset graphic do).
func blocks() -> bool:
	return visible and not through and tile_id == 0 and sprite.texture != null


## "Below/same level as characters" in the RPG Maker sense: can be stepped on.
func is_over_trigger() -> bool:
	return through or sprite.texture == null


func _think(delta: float) -> void:
	if moving or move_type != 1 or Game.world == null or Game.world.busy:
		return
	# random movement, waits longer with a lower frequency (1-6)
	_wait -= delta
	if _wait > 0.0:
		return
	_wait = (6 - move_frequency) * 0.4 + randf() * 1.2 + 0.2
	try_move([2, 4, 6, 8][randi() % 4])
