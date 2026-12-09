@tool
extends Node2D
## A character on the map (player or event), written by YaRXP.
## Moves on the 32x32 grid like in RPG Maker XP. The node position is the bottom
## centre of its tile (the feet), so y-sorting with the tiles works.
## Charsets have 4 columns (animation) and 4 rows (down, left, right, up).

const TILE := 32
const DIR_ROW := {2: 0, 4: 1, 6: 2, 8: 3}
const DIR_VEC := {2: Vector2i(0, 1), 4: Vector2i(-1, 0), 6: Vector2i(1, 0), 8: Vector2i(0, -1)}

## Tile position inside the parent (events: inside their map, player: in the world).
var tile := Vector2i.ZERO
## World tile of the parent's top-left corner (events: origin of their map).
var origin := Vector2i.ZERO
var direction := 2
var pattern := 0
var original_pattern := 0
var move_speed := 4
var walk_anime := true
var step_anime := false
var direction_fix := false
var through := false
var moving := false
var sprite: Sprite2D

var _tile_graphic := false
var _move_from := Vector2.ZERO
var _move_to := Vector2.ZERO
var _move_t := 0.0
var _anime_t := 0.0


func _init() -> void:
	sprite = Sprite2D.new()
	sprite.name = "Sprite"
	sprite.centered = false
	add_child(sprite)
	z_index = 1


func world_tile() -> Vector2i:
	return origin + tile


## Charset graphic (res:// path); empty path = invisible.
func set_charset(path: String) -> void:
	_tile_graphic = false
	var tex: Texture2D = null
	if not Engine.is_editor_hint():
		tex = Game.load_texture(path)
	elif path != "" and ResourceLoader.exists(path):
		tex = load(path) as Texture2D
	set_charset_texture(tex)


func set_charset_texture(tex: Texture2D) -> void:
	_tile_graphic = false
	sprite.texture = tex
	sprite.region_enabled = false
	sprite.hframes = 4
	sprite.vframes = 4
	if tex != null:
		sprite.position = Vector2(-tex.get_width() / 8.0, -tex.get_height() / 4.0)
	_update_frame()


## Tile of a tileset as graphic (events with a tile graphic).
func set_tile_graphic(tex: Texture2D, tile_id: int) -> void:
	_tile_graphic = true
	sprite.texture = tex
	sprite.hframes = 1
	sprite.vframes = 1
	sprite.frame = 0
	sprite.region_enabled = true
	var i := tile_id - 384
	sprite.region_rect = Rect2((i % 8) * TILE, (i / 8) * TILE, TILE, TILE)
	sprite.position = Vector2(-TILE / 2.0, -TILE)


func _update_frame() -> void:
	if _tile_graphic or sprite.texture == null:
		return
	sprite.frame = DIR_ROW.get(direction, 0) * 4 + (pattern % 4)


## Puts the character on a tile without moving.
func place(t: Vector2i) -> void:
	tile = t
	moving = false
	position = tile_position(t)


func tile_position(t: Vector2i) -> Vector2:
	return Vector2(t.x * TILE + TILE / 2.0, t.y * TILE + TILE)


func turn(d: int) -> void:
	if direction_fix or not DIR_ROW.has(d):
		return
	direction = d
	_update_frame()


func turn_toward(other_world_tile: Vector2i) -> void:
	var diff := other_world_tile - world_tile()
	if abs(diff.x) > abs(diff.y):
		turn(6 if diff.x > 0 else 4)
	elif diff.y != 0:
		turn(2 if diff.y > 0 else 8)


## Turns and moves one tile if possible; returns false if blocked.
func try_move(d: int) -> bool:
	turn(d)
	if not through and not Game.world.can_move(self, world_tile(), d):
		return false
	_move_from = position
	tile += DIR_VEC[d]
	_move_to = tile_position(tile)
	_move_t = 0.0
	moving = true
	return true


## Seconds per tile: RPG Maker XP moves 2^speed / 128 tiles per frame at 40 fps.
func move_duration() -> float:
	return 128.0 / pow(2.0, move_speed) / 40.0


func _process(delta: float) -> void:
	if Engine.is_editor_hint():
		return
	if moving:
		_move_t += delta / move_duration()
		if _move_t >= 1.0:
			position = _move_to
			moving = false
			_on_move_finished()
		else:
			position = _move_from.lerp(_move_to, _move_t)
	_think(delta)
	_animate(delta)


## Player input or autonomous movement; overridden by player.gd and event.gd.
func _think(_delta: float) -> void:
	pass


func _on_move_finished() -> void:
	pass


func _animate(delta: float) -> void:
	if (moving and walk_anime) or step_anime:
		_anime_t += delta
		var frame_time := move_duration() / 2.0
		if _anime_t >= frame_time:
			_anime_t -= frame_time
			pattern = (pattern + 1) % 4
			_update_frame()
	elif pattern != original_pattern:
		_anime_t = 0.0
		pattern = original_pattern
		_update_frame()
