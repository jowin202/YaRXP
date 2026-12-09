extends Node2D
## One RPG Maker XP map, written by YaRXP: the layers Layer1-3 (TileMapLayer) and
## the events below "Events". Every tile has the custom data of its tileset:
## "passage" (RPG Maker passage bits), "priority" (0-5) and "terrain_tag".
## Event data (pages, command lists) is loaded from res://data/maps/MapNNN.json.

const TILE := 32

@export var map_id := 0
@export var map_size := Vector2i.ZERO
@export var tileset_id := 0

## World tile of the top-left corner (maps connected via PBS/map_connections.txt
## are placed next to each other). Set by the world before the map is added.
var origin := Vector2i.ZERO
var data: Dictionary = {}
var layers: Array[TileMapLayer] = []
var events: Array = []


func _ready() -> void:
	data = PBS.read_json("res://data/maps/Map%03d.json" % map_id, {})
	for n in ["Layer1", "Layer2", "Layer3"]:
		var layer := get_node_or_null(n) as TileMapLayer
		if layer != null:
			layers.append(layer)
	var event_data: Dictionary = data.get("events", {})
	var container := get_node_or_null("Events")
	if container != null:
		for child in container.get_children():
			if child.has_method("setup"):
				child.setup(map_id, tileset_id, origin, event_data.get(str(child.event_id), {}))
				events.append(child)


func contains(local: Vector2i) -> bool:
	return local.x >= 0 and local.y >= 0 and local.x < map_size.x and local.y < map_size.y


func events_at(local: Vector2i) -> Array:
	var out := []
	for e in events:
		if e.tile == local and e.visible:
			out.append(e)
	return out


## RPG Maker XP passability: can the tile be left/entered in direction d (2, 4, 6, 8)?
func passable(local: Vector2i, d: int) -> bool:
	if not contains(local):
		return false
	var bit := 1 << (d / 2 - 1)
	# tile events count as the top-most tile
	var passages: Array = Game.tileset(tileset_id).get("passages", [])
	for e in events_at(local):
		if e.tile_id >= 384 and not e.through:
			var p: int = int(passages[e.tile_id]) if e.tile_id < passages.size() else 0
			if (p & bit) != 0 or (p & 0x0f) == 0x0f:
				return false
	for i in range(layers.size() - 1, -1, -1):
		var td := layers[i].get_cell_tile_data(local)
		if td == null:
			continue
		var p := int(td.get_custom_data("passage"))
		if (p & bit) != 0:
			return false
		if (p & 0x0f) == 0x0f:
			return false
		if int(td.get_custom_data("priority")) == 0:
			return true
	return true


## Top-most terrain tag (Essentials: 1 Ledge, 2 Grass, 3 Sand, 5-9 water, 10 TallGrass, ...).
func terrain_tag(local: Vector2i) -> int:
	for i in range(layers.size() - 1, -1, -1):
		var td := layers[i].get_cell_tile_data(local)
		if td != null and int(td.get_custom_data("terrain_tag")) > 0:
			return int(td.get_custom_data("terrain_tag"))
	return 0


## Counter tiles (passage bit 0x80): talking across them reaches the tile behind.
func is_counter(local: Vector2i) -> bool:
	for layer in layers:
		var td := layer.get_cell_tile_data(local)
		if td != null and (int(td.get_custom_data("passage")) & 0x80) != 0:
			return true
	return false


func refresh_events() -> void:
	for e in events:
		e.refresh()
