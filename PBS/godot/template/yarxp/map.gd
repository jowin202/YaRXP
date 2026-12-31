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
var _events_by_id := {}


func _ready() -> void:
	var loaded: Variant = Game.read_data("res://data/maps/Map%03d.json" % map_id, {})
	data = loaded if loaded is Dictionary else {}
	for n in ["Layer1", "Layer2", "Layer3"]:
		var layer := get_node_or_null(n) as TileMapLayer
		if layer != null:
			layers.append(layer)
	var event_data: Dictionary = data.get("events", {})
	var container := get_node_or_null("Events")
	if container != null:
		for child in container.get_children():
			if child.has_method("setup"):
				var d: Variant = event_data.get(str(child.event_id), {})
				child.setup(map_id, tileset_id, d if d is Dictionary else {})
				events.append(child)
				_events_by_id[child.event_id] = child


func contains(lx: int, ly: int) -> bool:
	return lx >= 0 and ly >= 0 and lx < map_size.x and ly < map_size.y


func event(id: int):
	return _events_by_id.get(id)


## Events with an active page that cover the tile.
func events_at(lx: int, ly: int) -> Array:
	var out := []
	for e in events:
		if not e.page.is_empty() and e.at(lx, ly):
			out.append(e)
	return out


## Tile data of a layer (0-2) at a tile, null if the cell is empty.
func tile_data(lx: int, ly: int, z: int) -> TileData:
	if z < 0 or z >= layers.size():
		return null
	return layers[z].get_cell_tile_data(Vector2i(lx, ly))


## Passage bits of a tile of the tileset (for events with a tile graphic).
func tile_passage(tile_id: int) -> int:
	var passages: Array = Game.tileset(tileset_id).get("passages", [])
	return int(passages[tile_id]) if tile_id >= 0 and tile_id < passages.size() else 0


func tile_priority(tile_id: int) -> int:
	var priorities: Array = Game.tileset(tileset_id).get("priorities", [])
	return int(priorities[tile_id]) if tile_id >= 0 and tile_id < priorities.size() else 0


func refresh_events() -> void:
	for e in events:
		e.refresh()
