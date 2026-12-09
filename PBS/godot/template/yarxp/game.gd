extends Node
## Global game state (autoload "Game"), written by YaRXP. Overwritten on every export:
## put your own code into separate scripts and connect to the signals below.
##
## Switches, variables and self switches decide which event page is active, exactly
## like in RPG Maker XP. Event commands are exported (page["list"]) but not
## interpreted: when an event is triggered, event_triggered is emitted. Without a
## connected interpreter, the world shows the first message of the page and
## carries out "Transfer Player".

## An event was triggered (action button, touch). page is the active page with "list".
signal event_triggered(event: Node, page: Dictionary)
## A wild Pokémon appeared (from PBS/encounters.txt).
signal wild_encounter(species: String, level: int, encounter_type: String)
## The player entered another map (transfer or map connection).
signal map_entered(map_id: int)
## A switch or variable changed: event pages are refreshed.
signal state_changed

const DATA := "res://data/"

## Set to false if your own interpreter handles "Transfer Player".
var builtin_transfer := true
## Set to false to switch off the wild encounters of PBS/encounters.txt.
var encounters_enabled := true

var system: Dictionary = {}    # data/system.json: title, start position, switch/variable names
var mapinfos: Dictionary = {}  # data/mapinfos.json: id -> name, parent, order, width, height
var tilesets: Dictionary = {}  # data/tilesets.json: id -> image, passages, priorities, terrain_tags
var assets: Dictionary = {}    # data/assets.json: "graphics/characters/name" -> res:// path

var switches: Dictionary = {}       # id -> bool
var variables: Dictionary = {}      # id -> int
var self_switches: Dictionary = {}  # "map,event,A" -> bool
var money := 0
var player_name := "Player"

var world = null  # the World node (world.gd), set by it


func _ready() -> void:
	system = PBS.read_json(DATA + "system.json", {})
	mapinfos = PBS.read_json(DATA + "mapinfos.json", {})
	tilesets = PBS.read_json(DATA + "tilesets.json", {})
	assets = PBS.read_json(DATA + "assets.json", {})
	money = int(PBS.metadata_value("StartMoney", 3000))
	_setup_input()


# ---------------------------------------------------------------------------
# switches, variables

func switch(id: int) -> bool:
	return switches.get(id, false)


func set_switch(id: int, value: bool) -> void:
	switches[id] = value
	state_changed.emit()


func variable(id: int) -> int:
	return variables.get(id, 0)


func set_variable(id: int, value: int) -> void:
	variables[id] = value
	state_changed.emit()


func self_switch(map_id: int, event_id: int, letter: String) -> bool:
	return self_switches.get("%d,%d,%s" % [map_id, event_id, letter], false)


func set_self_switch(map_id: int, event_id: int, letter: String, value: bool) -> void:
	self_switches["%d,%d,%s" % [map_id, event_id, letter]] = value
	state_changed.emit()


## Index of the active page (the last one whose conditions are met), -1 if none.
func active_page_index(map_id: int, event: Dictionary) -> int:
	var pages: Array = event.get("pages", [])
	for i in range(pages.size() - 1, -1, -1):
		var c: Dictionary = pages[i].get("condition", {})
		if c.get("switch1_valid", false) and not switch(int(c.get("switch1_id", 0))):
			continue
		if c.get("switch2_valid", false) and not switch(int(c.get("switch2_id", 0))):
			continue
		if c.get("variable_valid", false) and variable(int(c.get("variable_id", 0))) < int(c.get("variable_value", 0)):
			continue
		if c.get("self_switch_valid", false) and not self_switch(map_id, int(event.get("id", 0)), str(c.get("self_switch_ch", "A"))):
			continue
		return i
	return -1


# ---------------------------------------------------------------------------
# data

## Path of a graphic or sound, file name case-insensitive and without extension,
## e.g. asset("Graphics/Characters", "trainer_POKEMONTRAINER_Red"). "" if missing.
func asset(folder: String, name: String) -> String:
	if name.is_empty():
		return ""
	var key := (folder + "/" + name).to_lower()
	if assets.has(key):
		return assets[key]
	return assets.get((folder + "/" + name.get_basename()).to_lower(), "")


func load_texture(path: String) -> Texture2D:
	if path.is_empty() or not ResourceLoader.exists(path):
		return null
	return load(path) as Texture2D


func map_info(map_id: int) -> Dictionary:
	return mapinfos.get(str(map_id), {})


## Name of a map: map_metadata.txt first (like Essentials), then the map tree.
func map_name(map_id: int) -> String:
	var name: String = str(PBS.map_metadata(map_id).get("Name", ""))
	if name.is_empty():
		name = str(map_info(map_id).get("name", ""))
	return name.replace("\\PN", player_name)


func tileset(id: int) -> Dictionary:
	return tilesets.get(str(id), {})


# ---------------------------------------------------------------------------
# wild encounters (PBS/encounters.txt)

## Essentials terrain tags on which land encounters happen (Grass, TallGrass).
const GRASS_TAGS := [2, 10]


## Rolls for an encounter after a step; returns {} or { species, level, type }.
func roll_encounter(map_id: int, terrain_tag: int) -> Dictionary:
	if not encounters_enabled:
		return {}
	var tables: Dictionary = PBS.encounters(map_id)
	if tables.is_empty():
		return {}
	var enc_type := ""
	if terrain_tag in GRASS_TAGS:
		enc_type = _time_variant(tables, "Land")
	if enc_type == "":
		enc_type = _time_variant(tables, "Cave")
	if enc_type == "":
		return {}
	var table: Dictionary = tables[enc_type]
	if randf() * 180.0 >= float(table.get("density", 0)):
		return {}
	var slots: Array = table.get("slots", [])
	var total := 0
	for s in slots:
		total += int(s.get("chance", 0))
	if total <= 0:
		return {}
	var roll := randi() % total
	for s in slots:
		roll -= int(s.get("chance", 0))
		if roll < 0:
			var level := randi_range(int(s.get("min", 1)), int(s.get("max", s.get("min", 1))))
			return {"species": str(s.get("species", "")), "level": level, "type": enc_type}
	return {}


## "LandMorning", "LandDay", ... if the table exists for the current time, else the base type.
func _time_variant(tables: Dictionary, base: String) -> String:
	var hour: int = int(Time.get_datetime_dict_from_system()["hour"])
	var variants := []
	if hour >= 5 and hour < 10:
		variants = ["Morning", "Day"]
	elif hour >= 14 and hour < 17:
		variants = ["Afternoon", "Day"]
	elif hour >= 17 and hour < 20:
		variants = ["Evening", "Day"]
	elif hour >= 10 and hour < 20:
		variants = ["Day"]
	else:
		variants = ["Night"]
	for v in variants:
		if tables.has(base + v):
			return base + v
	return base if tables.has(base) else ""


# ---------------------------------------------------------------------------
# input: arrow keys / WASD, C / Enter / Space = action, X / Shift = run, gamepad

func _setup_input() -> void:
	_add_action("yx_up", [KEY_UP, KEY_W], [JOY_BUTTON_DPAD_UP])
	_add_action("yx_down", [KEY_DOWN, KEY_S], [JOY_BUTTON_DPAD_DOWN])
	_add_action("yx_left", [KEY_LEFT, KEY_A], [JOY_BUTTON_DPAD_LEFT])
	_add_action("yx_right", [KEY_RIGHT, KEY_D], [JOY_BUTTON_DPAD_RIGHT])
	_add_action("yx_action", [KEY_C, KEY_ENTER, KEY_SPACE], [JOY_BUTTON_A])
	_add_action("yx_run", [KEY_X, KEY_SHIFT], [JOY_BUTTON_B])


func _add_action(action: String, keys: Array, buttons: Array) -> void:
	if InputMap.has_action(action):
		return
	InputMap.add_action(action)
	for k in keys:
		var ev := InputEventKey.new()
		ev.physical_keycode = k
		InputMap.action_add_event(action, ev)
	for b in buttons:
		var jb := InputEventJoypadButton.new()
		jb.button_index = b
		InputMap.action_add_event(action, jb)
