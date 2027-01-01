extends Node
## PBS data of Pokémon Essentials (autoload "PBS"), exported by YaRXP to res://data/pbs/.
##
## Every PBS file becomes one JSON file, loaded on first use:
##   section files  -> "entries": { id: fields }, "order": [ids]
##                     ids are joined with ",", numbers without leading zeros:
##                     [002] -> "2", [BULBASAUR,1] -> "BULBASAUR,1", [CAMPER,Liam] -> "CAMPER,Liam"
##   encounters     -> "entries": { "map[,version]": { map, version, types: { Land: { density, slots } } } }
##   map_connections-> "connections": [ { map1, edge1, offset1, map2, edge2, offset2 } ]
## Values: numbers are numbers (JSON: float, use int()), lists stay lists, texts stay texts.
##
## Examples:
##   PBS.species("PIKACHU")["BaseStats"]       -> [35, 55, 40, 90, 50, 50]
##   PBS.level_up_moves("BULBASAUR")           -> [[1, "TACKLE"], [1, "GROWL"], ...]
##   PBS.pokemon_graphic("PIKACHU", "Front")   -> "res://Graphics/Pokemon/Front/PIKACHU.png"

const DIR := "res://data/pbs/"

var _files := {}
## file name -> { id in small letters -> id }, built when an id is not found as written.
var _folded := {}


## Reads a JSON file; returns default if it does not exist or is invalid.
func read_json(path: String, default: Variant = null) -> Variant:
	var text := ""
	if FileAccess.file_exists(path):
		text = FileAccess.get_file_as_string(path)
	elif ResourceLoader.exists(path):
		var res: Resource = load(path)
		if res is JSON:
			return (res as JSON).data
	if text.is_empty():
		return default
	var parsed: Variant = JSON.parse_string(text)
	return default if parsed == null else parsed


## The whole JSON of a PBS file (without ".txt"), e.g. file("pokemon").
func file(name: String) -> Dictionary:
	if not _files.has(name):
		var data: Variant = read_json(DIR + name + ".json", {})
		_files[name] = data if data is Dictionary else {}
	return _files[name]


func has_file(name: String) -> bool:
	return not file(name).is_empty()


## All sections of a file: id -> fields.
func entries(name: String) -> Dictionary:
	return file(name).get("entries", {})


## Ids in the order of the PBS file.
func order(name: String) -> Array:
	return file(name).get("order", [])


## One section, empty if it does not exist. id may be a number (maps) or a string.
func entry(name: String, id: Variant) -> Dictionary:
	var all: Dictionary = entries(name)
	var key := _key(id)
	if all.has(key):
		return all[key]
	# Ids are written in capitals, but some have small letters (the trainer type
	# LEADER_Brock), and the ids of event scripts arrive in capitals: look again
	# without the difference.
	if not _folded.has(name):
		var index := {}
		for k in all:
			index[str(k).to_lower()] = k
		_folded[name] = index
	var found: Variant = (_folded[name] as Dictionary).get(key.to_lower())
	return all[found] if found != null else {}


func _key(id: Variant) -> String:
	if id is float or id is int:
		return str(int(id))
	return str(id)


# ---------------------------------------------------------------------------
# Pokémon

## Species data; with form > 0 the fields of pokemon_forms.txt replace the base ones.
func species(id: String, form: int = 0) -> Dictionary:
	var base := entry("pokemon", id)
	if form > 0:
		var f := entry("pokemon_forms", "%s,%d" % [id, form])
		if not f.is_empty():
			var merged := base.duplicate(true)
			merged.merge(f, true)
			return merged
	return base


func species_name(id: String) -> String:
	return str(species(id).get("Name", id))


## [[level, move], ...] from "Moves = 1,TACKLE,1,GROWL".
func level_up_moves(species_id: String, form: int = 0) -> Array:
	return _groups(species(species_id, form).get("Moves", []), 2)


## [[species, method, parameter], ...] from "Evolutions = IVYSAUR,Level,16".
func evolutions(species_id: String, form: int = 0) -> Array:
	return _groups(species(species_id, form).get("Evolutions", []), 3)


func _groups(list: Variant, size: int) -> Array:
	var out := []
	if not list is Array:
		list = [list]
	for i in range(0, list.size() - size + 1, size):
		out.append(list.slice(i, i + size))
	return out


## Path of a Pokémon graphic. kind: "Front", "Back", "Icons", "Footprints", "Shadow".
## Tries form and gender variants like Essentials (BULBASAUR_1_female, BULBASAUR_1, BULBASAUR).
func pokemon_graphic(species_id: String, kind: String = "Front", shiny: bool = false, form: int = 0, female: bool = false) -> String:
	var folder := "Graphics/Pokemon/" + kind + (" shiny" if shiny else "")
	var names := []
	if form > 0 and female:
		names.append("%s_%d_female" % [species_id, form])
	if form > 0:
		names.append("%s_%d" % [species_id, form])
	if female:
		names.append(species_id + "_female")
	names.append(species_id)
	for n in names:
		var path: String = Game.asset(folder, n)
		if path != "":
			return path
	return ""


func move(id: String) -> Dictionary:
	return entry("moves", id)


func item(id: String) -> Dictionary:
	return entry("items", id)


## Path of the icon of an item, as Essentials finds it: its own picture, for a TM, TR or
## HM the one of the type of its move (machine_FIRE, machine_tr_FIRE, machine_hm_WATER),
## else the picture "000". "" if the game has none of them.
func item_graphic(id: String) -> String:
	var path: String = Game.asset("Graphics/Items", id)
	if path != "":
		return path
	var data: Dictionary = item(id)
	var move_id := str(data.get("Move", ""))
	if move_id != "":
		var type_id := str(move(move_id).get("Type", "NORMAL"))
		var use := str(data.get("FieldUse", ""))
		if use == "HM" or use == "TR":
			path = Game.asset("Graphics/Items", "machine_%s_%s" % [use.to_lower(), type_id])
		if path == "":
			path = Game.asset("Graphics/Items", "machine_" + type_id)
		if path != "":
			return path
	return Game.asset("Graphics/Items", "000")


func ability(id: String) -> Dictionary:
	return entry("abilities", id)


func pokemon_type(id: String) -> Dictionary:
	return entry("types", id)


# ---------------------------------------------------------------------------
# Trainers

func trainer_type(id: String) -> Dictionary:
	return entry("trainer_types", id)


## A trainer of trainers.txt; its team is in ["Pokemon"]: [{ species, level, Moves, ... }].
func trainer(type_id: String, name: String, version: int = 0) -> Dictionary:
	if version > 0:
		return entry("trainers", "%s,%s,%d" % [type_id, name, version])
	return entry("trainers", "%s,%s" % [type_id, name])


func trainer_graphic(type_id: String) -> String:
	return Game.asset("Graphics/Trainers", type_id)


# ---------------------------------------------------------------------------
# Metadata, maps

## metadata.txt: [0] is global (StartMoney, Home, ...), [1], [2], ... are the player characters.
func metadata(id: int = 0) -> Dictionary:
	return entry("metadata", id)


func metadata_value(key: String, default: Variant = null) -> Variant:
	return metadata(0).get(key, default)


func player_metadata(player_id: int = 1) -> Dictionary:
	return metadata(player_id)


## map_metadata.txt: Name, Outdoor, ShowArea, Weather, BattleBack, MapPosition, ...
func map_metadata(map_id: int) -> Dictionary:
	return entry("map_metadata", map_id)


## Encounter tables of a map: { "Land": { "density": 21, "slots": [{ chance, species, min, max }] } }
func encounters(map_id: int, version: int = 0) -> Dictionary:
	var e := entry("encounters", "%d,%d" % [map_id, version]) if version > 0 else {}
	if e.is_empty():
		e = entry("encounters", map_id)
	return e.get("types", {})


func map_connections() -> Array:
	return file("map_connections").get("connections", [])
