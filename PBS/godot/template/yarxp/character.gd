@tool
extends Node2D
## A character on the map (player or event), written by YaRXP after Game_Character
## of RPG Maker XP / Pokémon Essentials.
## The logic runs in game ticks (40 per second, update()); positions are tiles (x, y)
## and "real" units (real_x, real_y; 1 tile = 128) for the movement in between.
## The node position is the bottom centre of the tile (the feet), so y-sorting with
## the tiles works. Charsets have 4 columns (animation) and 4 rows (down, left, right, up).

const TILE := 32
## Rows per block of an exported tileset image (the same number as in the exporter).
const TILESET_BLOCK_ROWS := 64
const TPS := 40.0
const DIR_ROW := {2: 0, 4: 1, 6: 2, 8: 3}
const DIR_DX := {2: 0, 4: -1, 6: 1, 8: 0}
const DIR_DY := {2: 1, 4: 0, 6: 0, 8: -1}
const REVERSE := {2: 8, 4: 6, 6: 4, 8: 2}
const TURN_RIGHT := {2: 4, 4: 8, 6: 2, 8: 6}
const TURN_LEFT := {2: 6, 4: 2, 6: 8, 8: 4}
const DIRS := [2, 4, 6, 8]

var id := 0
var x := 0
var y := 0
var real_x := 0.0
var real_y := 0.0
var direction := 2
var pattern := 0
var original_pattern := 0
## Charset name in Graphics/Characters (or a res:// path); "" = no graphic.
var character_name := ""
## > 0: a tile of the tileset is the graphic.
var tile_id := 0
var tileset_id := 0
var opacity := 255
var blend_type := 0
## Movement speed as in RPG Maker XP (1-6); fractions are allowed.
var move_speed := 4.0
var move_frequency := 6
var walk_anime := true
var step_anime := false
var direction_fix := false
var through := false
var always_on_top := false
var transparent := false
## Size in tiles (Essentials: "Size(w,h)" in the event name).
var width := 1
var height := 1
var jump_count := 0
var jump_peak := 0
var move_route: Variant = null  # { list: [{ code, parameters }], repeat, skippable }
var move_route_index := 0
var move_route_forcing := false
var locked := false
## Walking into an obstacle: walking animation on the spot for this many ticks.
var bump_ticks := 0
var sprite: Sprite2D

var _anime_count := 0.0
var _stop_count := 0
var _wait_count := 0
var _original_move_route: Variant = null
var _original_move_route_index := 0
var _has_original_route := false
var _prelock_direction := 0
var _moved_last := false
var _moved_this := false
var _prev_real := Vector2.ZERO
var _shown_name := "\n"
var _shown_tile := -1
var _tile_graphic := false
var _materials := {}


func _init() -> void:
	sprite = Sprite2D.new()
	sprite.name = "Sprite"
	sprite.centered = false
	add_child(sprite)
	z_index = 1


# ---------------------------------------------------------------------------
# position

## Puts the character on a tile without moving.
func moveto(tx: int, ty: int) -> void:
	x = tx
	y = ty
	real_x = tx * 128.0
	real_y = ty * 128.0
	_prev_real = Vector2(real_x, real_y)


func is_moving() -> bool:
	return real_x != x * 128.0 or real_y != y * 128.0


func is_jumping() -> bool:
	return jump_count > 0


## Pixel position (bottom centre) relative to the corner of the character's map.
func screen_x() -> int:
	return roundi(real_x / 4.0) + 16


func screen_y() -> int:
	return roundi(real_y / 4.0) + 32 - _jump_height()


func _jump_height() -> int:
	if jump_count <= 0:
		return 0
	var n := jump_count - jump_peak
	return roundi((jump_peak * jump_peak - n * n) / 2.0)


## Does the character (including its size) cover the tile?
func at(tx: int, ty: int) -> bool:
	return tx >= x and tx < x + width and ty <= y and ty > y - height


func passable(tx: int, ty: int, d: int) -> bool:
	var nx: int = tx + DIR_DX[d]
	var ny: int = ty + DIR_DY[d]
	var w = Game.world
	if not w.valid(nx, ny):
		return false
	if through:
		return true
	if not w.passable(tx, ty, d, self):
		return false
	if not w.passable(nx, ny, REVERSE[d], self):
		return false
	if w.character_blocks(nx, ny, self):
		return false
	return true


# ---------------------------------------------------------------------------
# moving and turning

func turn(d: int) -> void:
	if not direction_fix and DIR_ROW.has(d):
		direction = d
		_stop_count = 0


## One step in direction d; returns false if blocked.
func move(d: int, turn_enabled: bool = true) -> bool:
	if not DIR_ROW.has(d):
		return false
	if turn_enabled:
		turn(d)
	if passable(x, y, d):
		if turn_enabled:
			turn(d)
		x += DIR_DX[d]
		y += DIR_DY[d]
		increase_steps()
		return true
	check_event_trigger_touch(x + DIR_DX[d], y + DIR_DY[d])
	return false


func move_diagonal(dx: int, dy: int) -> void:
	var hd := 4 if dx < 0 else 6
	var vd := 8 if dy < 0 else 2
	if (passable(x, y, vd) and passable(x, y + dy, hd)) or (passable(x, y, hd) and passable(x + dx, y, vd)):
		x += dx
		y += dy
		increase_steps()


func jump(dx: int, dy: int) -> void:
	if dx != 0 or dy != 0:
		if absi(dx) > absi(dy):
			turn(4 if dx < 0 else 6)
		else:
			turn(8 if dy < 0 else 2)
	var nx := x + dx
	var ny := y + dy
	var w = Game.world
	if (dx == 0 and dy == 0) or through or (w.valid(nx, ny) and not w.character_blocks(nx, ny, self)):
		x = nx
		y = ny
		var dist := roundi(sqrt(float(dx * dx + dy * dy)))
		jump_peak = maxi(1, 10 + dist - int(move_speed))
		jump_count = jump_peak * 2
		_stop_count = 0


func increase_steps() -> void:
	_stop_count = 0


## Overridden: events start when they walk into the player, the player starts events.
func check_event_trigger_touch(_tx: int, _ty: int) -> bool:
	return false


func move_toward_character(c) -> void:
	var sx: int = x - c.x
	var sy: int = y - c.y
	if sx == 0 and sy == 0:
		return
	if absi(sx) > absi(sy):
		if not move(4 if sx > 0 else 6) and sy != 0:
			move(8 if sy > 0 else 2)
	elif not move(8 if sy > 0 else 2) and sx != 0:
		move(4 if sx > 0 else 6)


func move_away_from_character(c) -> void:
	var sx: int = x - c.x
	var sy: int = y - c.y
	if sx == 0 and sy == 0:
		return
	if absi(sx) > absi(sy):
		if not move(6 if sx > 0 else 4) and sy != 0:
			move(2 if sy > 0 else 8)
	elif not move(2 if sy > 0 else 8) and sx != 0:
		move(6 if sx > 0 else 4)


func turn_toward(c) -> void:
	var sx: int = x - c.x
	var sy: int = y - c.y
	if absi(sx) > absi(sy):
		turn(4 if sx > 0 else 6)
	elif sy != 0:
		turn(8 if sy > 0 else 2)


func turn_away_from(c) -> void:
	var sx: int = x - c.x
	var sy: int = y - c.y
	if absi(sx) > absi(sy):
		turn(6 if sx > 0 else 4)
	elif sy != 0:
		turn(2 if sy > 0 else 8)


## An event that is being talked to faces the player and stops moving on its own.
func lock() -> void:
	if locked:
		return
	_prelock_direction = direction
	turn_toward(Game.world.player)
	locked = true


func unlock() -> void:
	if not locked:
		return
	locked = false
	if not direction_fix and _prelock_direction != 0:
		direction = _prelock_direction


## "Set Move Route": the route replaces the character's own movement until it ends.
func force_move_route(route: Variant) -> void:
	if not (route is Dictionary):
		return
	if not _has_original_route:
		_has_original_route = true
		_original_move_route = move_route
		_original_move_route_index = move_route_index
	move_route = route
	move_route_index = 0
	move_route_forcing = true
	_prelock_direction = 0
	_wait_count = 0


## Seconds per tile as in Essentials v21 (speed 3 = walking 0.25 s, 4 = running).
func move_time() -> float:
	if move_speed >= 6.0:
		return 0.05
	if move_speed >= 5.0:
		return 0.1
	return 2.0 / pow(2.0, move_speed)


func _distance_per_tick() -> float:
	return 128.0 / (move_time() * TPS)


# ---------------------------------------------------------------------------
# one game tick

func update() -> void:
	_prev_real = Vector2(real_x, real_y)
	_moved_last = _moved_this
	if bump_ticks > 0:
		bump_ticks -= 1
	_moved_this = is_jumping() or is_moving() or bump_ticks > 0
	if is_jumping():
		_update_jump()
	elif is_moving():
		_update_move()
	else:
		_update_stop()
	if _moved_this and (walk_anime or step_anime):
		_anime_count += 1.0 / TPS
	_update_pattern()
	if _wait_count > 0:
		_wait_count -= 1
		return
	if move_route_forcing:
		move_type_custom()
		return
	if locked:
		return
	_update_self_movement()


## Animation frame like Essentials Game_Character#update_pattern.
func _update_pattern() -> void:
	if _moved_last and not _moved_this and not step_anime:
		pattern = original_pattern
		_anime_count = 0.0
		return
	if not _moved_last and _moved_this and not step_anime:
		if walk_anime:
			pattern = (pattern + 1) % 4
		_anime_count = 0.0
		return
	var cycle := 0.5 if is_jumping() else move_time() * 2.0
	if move_speed >= 5.0:
		cycle *= 2.0
	var t := cycle / 4.0
	if _anime_count < t:
		return
	pattern = (pattern + 1) % 4
	_anime_count -= t


func _update_self_movement() -> void:
	pass


func _update_jump() -> void:
	jump_count -= 1
	real_x = (real_x * jump_count + x * 128.0) / (jump_count + 1)
	real_y = (real_y * jump_count + y * 128.0) / (jump_count + 1)
	if not is_jumping():
		Game.world.on_step_taken(self)


func _update_move() -> void:
	var d := _distance_per_tick()
	var tx := x * 128.0
	var ty := y * 128.0
	if ty > real_y:
		real_y = minf(real_y + d, ty)
	if tx < real_x:
		real_x = maxf(real_x - d, tx)
	if tx > real_x:
		real_x = minf(real_x + d, tx)
	if ty < real_y:
		real_y = maxf(real_y - d, ty)
	if not is_moving():
		Game.world.on_step_taken(self)
		_on_step_finished()


func _on_step_finished() -> void:
	pass


func _update_stop() -> void:
	if step_anime:
		_anime_count += 1.0 / TPS
	if not locked:
		_stop_count += 1


## Carries out the move route (command codes as in RPG Maker XP).
func move_type_custom() -> void:
	if is_jumping() or is_moving():
		return
	if not (move_route is Dictionary):
		move_route_forcing = false
		return
	var route: Dictionary = move_route
	var list: Array = route.get("list", [])
	var player = Game.world.player
	while move_route_index < list.size():
		var c: Dictionary = list[move_route_index]
		var code := int(c.get("code", 0))
		var p: Array = c.get("parameters", [])
		if code == 0:
			if bool(route.get("repeat", false)) and move_route_index > 0:
				move_route_index = 0
			else:
				if move_route_forcing:
					move_route_forcing = false
					move_route = _original_move_route
					move_route_index = _original_move_route_index
					_original_move_route = null
					_has_original_route = false
				_stop_count = 0
			return
		if code <= 14:
			var before := Vector2i(x, y)
			match code:
				1: move(2)
				2: move(4)
				3: move(6)
				4: move(8)
				5: move_diagonal(-1, 1)
				6: move_diagonal(1, 1)
				7: move_diagonal(-1, -1)
				8: move_diagonal(1, -1)
				9: move(DIRS[randi() % 4])
				10: move_toward_character(player)
				11: move_away_from_character(player)
				12: move(direction, false)
				13: move(REVERSE[direction], false)
				14: jump(_int(p, 0), _int(p, 1))
			# with "skippable" carry on, otherwise try the step again
			if not bool(route.get("skippable", false)) and before == Vector2i(x, y) and code != 14 and not is_moving():
				return
			move_route_index += 1
			return
		if code == 15:
			_wait_count = _int(p, 0) * 2 - 1
			move_route_index += 1
			return
		if code >= 16 and code <= 26:
			match code:
				16: turn(2)
				17: turn(4)
				18: turn(6)
				19: turn(8)
				20: turn(TURN_RIGHT[direction])
				21: turn(TURN_LEFT[direction])
				22: turn(REVERSE[direction])
				23: turn(TURN_RIGHT[direction] if randf() < 0.5 else TURN_LEFT[direction])
				24: turn(DIRS[randi() % 4])
				25: turn_toward(player)
				26: turn_away_from(player)
			move_route_index += 1
			return
		match code:
			27: Game.set_switch(_int(p, 0), true)
			28: Game.set_switch(_int(p, 0), false)
			29: move_speed = float(_int(p, 0))
			30: move_frequency = _int(p, 0)
			31: walk_anime = true
			32: walk_anime = false
			33: step_anime = true
			34: step_anime = false
			35: direction_fix = true
			36: direction_fix = false
			37: through = true
			38: through = false
			39: always_on_top = true
			40: always_on_top = false
			41:
				tile_id = 0
				character_name = str(p[0]) if p.size() > 0 else ""
				var d := _int(p, 2)
				if d != direction and not direction_fix and DIR_ROW.has(d):
					direction = d
				pattern = _int(p, 3)
				original_pattern = pattern
			42: opacity = _int(p, 0)
			43: blend_type = _int(p, 0)
			44:
				if p.size() > 0:
					Game.audio.play_se(p[0])
			45:
				if p.size() > 0:
					Game.world.run_route_script(self, str(p[0]))
		move_route_index += 1


static func _int(p: Array, i: int) -> int:
	if i < p.size() and (p[i] is int or p[i] is float):
		return int(p[i])
	return 0


# ---------------------------------------------------------------------------
# drawing

## Position of the map corner in the parent node (events: their map is the parent).
func _map_offset() -> Vector2:
	return Vector2.ZERO


func _process(_delta: float) -> void:
	if Engine.is_editor_hint() or Game.world == null:
		return
	render(Game.world.alpha)


## Places the node between the last two ticks and shows the current graphic.
func render(alpha: float) -> void:
	var r := _prev_real.lerp(Vector2(real_x, real_y), alpha)
	position = _map_offset() + Vector2(roundf(r.x / 4.0) + 16.0, roundf(r.y / 4.0) + 32.0)
	_update_graphic()
	_update_frame()
	sprite.visible = not transparent
	sprite.modulate.a = clampf(opacity / 255.0, 0.0, 1.0)
	z_index = 2 if always_on_top else 1
	if blend_type != 0 or sprite.material != null:
		sprite.material = _blend_material(blend_type)


func _blend_material(blend: int) -> CanvasItemMaterial:
	if blend == 0:
		return null
	if not _materials.has(blend):
		var m := CanvasItemMaterial.new()
		m.blend_mode = CanvasItemMaterial.BLEND_MODE_ADD if blend == 1 else CanvasItemMaterial.BLEND_MODE_SUB
		_materials[blend] = m
	return _materials[blend]


func _update_graphic() -> void:
	if tile_id >= 384:
		if _shown_tile != tile_id:
			_shown_tile = tile_id
			_shown_name = "\n"
			var ts: Dictionary = Game.tileset(tileset_id)
			set_tile_graphic(Game.load_texture(str(ts.get("image", ""))), tile_id)
		return
	if _shown_name != character_name or _shown_tile != -1:
		_shown_name = character_name
		_shown_tile = -1
		var path := character_name
		if not path.begins_with("res://"):
			path = Game.asset("Graphics/Characters", character_name)
		set_charset_texture(Game.load_texture(path))


func set_charset_texture(tex: Texture2D) -> void:
	_tile_graphic = false
	sprite.texture = tex
	sprite.region_enabled = false
	sprite.hframes = 4
	sprite.vframes = 4
	_update_frame()


## Tile of a tileset as graphic (events with a tile graphic).
func set_tile_graphic(tex: Texture2D, tile: int) -> void:
	_tile_graphic = true
	sprite.texture = tex
	sprite.hframes = 1
	sprite.vframes = 1
	sprite.frame = 0
	sprite.region_enabled = true
	var i := tile - 384
	var row := i / 8
	# the exported image has blocks of rows side by side (see the exporter)
	sprite.region_rect = Rect2((i % 8 + 8 * (row / TILESET_BLOCK_ROWS)) * TILE, (row % TILESET_BLOCK_ROWS) * TILE, TILE, TILE)
	sprite.position = Vector2(-TILE / 2.0, -TILE)


func _update_frame() -> void:
	if _tile_graphic or sprite.texture == null:
		return
	sprite.frame = int(DIR_ROW.get(direction, 0)) * 4 + (pattern % 4)
	sprite.position = Vector2(-sprite.texture.get_width() / 8.0, -sprite.texture.get_height() / 4.0 - _jump_height())
