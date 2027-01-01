extends Node
## Global game state (autoload "Game"), written by YaRXP for a Pokémon Essentials game.
## Overwritten on every export: put your own code into separate scripts.
##
## Holds what a save game holds (switches, variables, self switches, bag, party, ...)
## and the exported data (system, map tree, tilesets, common events, asset index).
## The engine parts are reachable from here: Game.world, Game.audio, Game.input.
##
## Everything the engine does not know yet (an event command, a function called by
## an event script) is reported once through unsupported() and skipped, so the game
## keeps running. The list is in Game.missing_log.

## A wild Pokémon appeared (from PBS/encounters.txt).
signal wild_encounter(species: String, level: int, encounter_type: String)
## The player entered another map (transfer or map connection).
signal map_entered(map_id: int)
## Something the engine does not support was used for the first time.
signal unsupported_found(what: String)

const DATA := "res://data/"
const AudioScript := preload("res://yarxp/audio.gd")
const InputScript := preload("res://yarxp/input.gd")
const Pkmn := preload("res://yarxp/pokemon.gd")

var system: Dictionary = {}    # data/system.json: title, start position, switch/variable names, system sounds
var mapinfos: Dictionary = {}  # data/mapinfos.json: id -> name, parent, order, width, height
var tilesets: Dictionary = {}  # data/tilesets.json: id -> image, passages, priorities, terrain_tags
var assets: Dictionary = {}    # data/assets.json: "graphics/characters/name" -> res:// path
var common_events: Array = []  # data/common_events.json: index = id, null or { id, name, trigger, switch_id, list }

# ---- the state of a save game
var switches: Dictionary = {}       # id -> bool
var variables: Dictionary = {}      # id -> value (numbers, and texts set by scripts)
var self_switches: Dictionary = {}  # "map,event,A" -> bool
var flags: Dictionary = {}          # everything else, e.g. "ev:map,event" -> time of pbSetEventTime
var money := 0
var player_name := "Player"
var player_id := 0                  # section of PBS/metadata.txt ([1], [2], ...), 0 = not chosen yet
var party: Array = []               # Pokémon as plain data, see pokemon.gd
var box: Array = []                 # the Pokémon stored in the PC
var bag: Dictionary = {}            # item id -> quantity
var badges: Array = []
var seen: Array = []
var owned: Array = []
var has_pokedex := false
var has_pokegear := false
var has_running_shoes := false
var pokecenter: Dictionary = {}     # { map, x, y, dir } of the last healing spot
var encounters_enabled := true
var menu_disabled := false
var message_position := 2           # "Change Text Options": 0 top, 1 middle, 2 bottom
var message_frame := 0              # 0 window shown, 1 hidden
var play_time_ticks := 0

## Rules for the next battle (Essentials setBattleRule), used up by it: can_lose, can_run,
## backdrop, double, outcome_var.
var battle_rules: Dictionary = {}
## Temporary self switches (Essentials setTempSwitchOn), valid until the map changes.
var temp_switches: Dictionary = {}
## Set when a switch or variable changed: the world refreshes the event pages.
var need_refresh := false
## What was not supported: name -> how often.
var missing_log: Dictionary = {}

var world = null  # the World node (world.gd), set by it
var audio         # audio.gd
var input         # input.gd


func _ready() -> void:
	system = read_data(DATA + "system.json", {})
	mapinfos = read_data(DATA + "mapinfos.json", {})
	tilesets = PBS.read_json(DATA + "tilesets.json", {})
	assets = PBS.read_json(DATA + "assets.json", {})
	var ce: Variant = read_data(DATA + "common_events.json", [])
	common_events = ce if ce is Array else []
	input = InputScript.new()
	audio = AudioScript.new()
	audio.name = "Audio"
	add_child(audio)
	new_game()


## Resets the state to the start of a new game.
func new_game() -> void:
	switches.clear()
	variables.clear()
	self_switches.clear()
	temp_switches.clear()
	battle_rules.clear()
	flags.clear()
	party.clear()
	box.clear()
	bag.clear()
	badges.clear()
	seen.clear()
	owned.clear()
	pokecenter.clear()
	money = int(_number(PBS.metadata_value("StartMoney", 3000), 3000))
	player_name = "Player"
	player_id = 0
	has_pokedex = false
	has_pokegear = false
	has_running_shoes = false
	encounters_enabled = true
	menu_disabled = false
	message_position = 2
	message_frame = 0
	play_time_ticks = 0
	need_refresh = true


func _number(v: Variant, default: float) -> float:
	if v is int or v is float:
		return float(v)
	if v is String and (v as String).is_valid_float():
		return (v as String).to_float()
	return default


# ---------------------------------------------------------------------------
# switches, variables

## Reads a switch. Essentials: switches whose name starts with "s:" are Ruby
## expressions evaluated per event, e.g. s:tsOff?("A").
func switch(id: int, event_id: int = 0, map_id: int = 0) -> bool:
	var names: Array = system.get("switches", [])
	if id >= 0 and id < names.size() and names[id] is String and (names[id] as String).begins_with("s:"):
		return _script_switch((names[id] as String).substr(2).strip_edges(), event_id, map_id)
	return switches.get(id, false)


func set_switch(id: int, value: bool) -> void:
	if switches.get(id, false) != value:
		switches[id] = value
		need_refresh = true


func variable(id: int) -> Variant:
	return variables.get(id, 0)


## The variable as a whole number (0 for texts).
func variable_int(id: int) -> int:
	var v: Variant = variables.get(id, 0)
	if v is int or v is float:
		return int(v)
	if v is bool:
		return 1 if v else 0
	return 0


func set_variable(id: int, value: Variant) -> void:
	if value is float and float(int(value)) == value:
		value = int(value)
	var old: Variant = variables.get(id, 0)
	if typeof(old) != typeof(value) or old != value:
		variables[id] = value
		need_refresh = true


func self_switch(map_id: int, event_id: int, letter: String) -> bool:
	return self_switches.get("%d,%d,%s" % [map_id, event_id, letter], false)


func set_self_switch(map_id: int, event_id: int, letter: String, value: bool) -> void:
	var key := "%d,%d,%s" % [map_id, event_id, letter]
	if self_switches.get(key, false) != value:
		self_switches[key] = value
		need_refresh = true


func temp_switch(map_id: int, event_id: int, letter: String) -> bool:
	return temp_switches.get("%d,%d,%s" % [map_id, event_id, letter], false)


func set_temp_switch(map_id: int, event_id: int, letter: String, value: bool) -> void:
	temp_switches["%d,%d,%s" % [map_id, event_id, letter]] = value
	need_refresh = true


## The script switches of Pokémon Essentials.
func _script_switch(expr: String, event_id: int, map_id: int) -> bool:
	if expr.begins_with("!"):
		return not _script_switch(expr.substr(1).strip_edges(), event_id, map_id)
	var hour := int(Time.get_datetime_dict_from_system()["hour"])
	var m := _regex("^ts(On|Off)\\?\\(\\s*[\"'](\\w)[\"']\\s*\\)$").search(expr)
	if m != null:
		var on := temp_switch(map_id, event_id, m.get_string(2))
		return on if m.get_string(1) == "On" else not on
	match expr:
		"PBDayNight.isDay?":
			return hour >= 6 and hour < 20
		"PBDayNight.isNight?":
			return hour < 6 or hour >= 20
		"PBDayNight.isMorning?":
			return hour >= 5 and hour < 10
		"PBDayNight.isAfternoon?":
			return hour >= 14 and hour < 17
		"PBDayNight.isEvening?":
			return hour >= 17 and hour < 20
		"$player.male?", "$Trainer.male?":
			return player_gender() == "Male"
		"$player.female?", "$Trainer.female?":
			return player_gender() == "Female"
		"pbInSafari?", "pbBugContestUndecided?", "pbBugContestDecided?", "pbInChallenge?", "pbNextMysteryGiftID>0":
			return false
	m = _regex("^pbIsWeekday\\(\\s*-?\\d+\\s*,(.*)\\)$").search(expr)
	if m != null:
		var today := int(Time.get_datetime_dict_from_system()["weekday"])
		for part in m.get_string(1).split(","):
			if part.strip_edges().is_valid_int() and part.strip_edges().to_int() == today:
				return true
		return false
	# Game_Event#cooledDown?(seconds) / cooledDownDays?(days): the time stored by
	# pbSetEventTime has run out and temp switch A is off
	m = _regex("^cooledDown(Days)?\\?\\(\\s*([\\d_]+)\\s*\\)$").search(expr)
	if m != null:
		var n := m.get_string(2).replace("_", "").to_int()
		var expired := event_expired_days(map_id, event_id, n) if m.get_string(1) != "" else event_expired(map_id, event_id, n)
		return expired and not temp_switch(map_id, event_id, "A")
	unsupported("script switch s:" + expr)
	return false


var _regex_cache := {}


func _regex(pattern: String) -> RegEx:
	if not _regex_cache.has(pattern):
		_regex_cache[pattern] = RegEx.create_from_string(pattern)
	return _regex_cache[pattern]


## Time (Unix seconds) stored for an event by pbSetEventTime, -1 if none.
func event_time(map_id: int, event_id: int) -> int:
	var v: Variant = flags.get("ev:%d,%d" % [map_id, event_id])
	return int(v) if (v is int or v is float) else -1


## Essentials Game_Event#expired?(seconds)
func event_expired(map_id: int, event_id: int, seconds: int) -> bool:
	var on := event_time(map_id, event_id)
	return on >= 0 and int(Time.get_unix_time_from_system()) > on + seconds


## Essentials Game_Event#expiredDays?(days): a new day starts at midnight.
func event_expired_days(map_id: int, event_id: int, days: int) -> bool:
	var on := event_time(map_id, event_id)
	if on < 0:
		return false
	var now := Time.get_datetime_dict_from_system()
	var diff := int(Time.get_unix_time_from_system()) - on
	var elapsed := diff / 86400
	if diff % 86400 > int(now["hour"]) * 3600 + int(now["minute"]) * 60 + int(now["second"]):
		elapsed += 1
	return elapsed >= days


## "Male" or "Female": the gender of the player's trainer type.
func player_gender() -> String:
	var type_id := str(PBS.player_metadata(maxi(1, player_id)).get("TrainerType", ""))
	var gender := str(PBS.trainer_type(type_id).get("Gender", "Male"))
	return "Female" if gender.to_lower() == "female" else "Male"


# ---------------------------------------------------------------------------
# save game (user://save.json)

const SAVE_PATH := "user://save.json"
const SAVED := ["money", "player_name", "player_id", "party", "box", "bag", "badges", "seen", "owned",
	"has_pokedex", "has_pokegear", "has_running_shoes", "pokecenter", "encounters_enabled", "menu_disabled",
	"message_position", "message_frame", "play_time_ticks", "self_switches", "flags"]


func has_save() -> bool:
	return FileAccess.file_exists(SAVE_PATH)


## Only what JSON can hold: objects made by scripts are dropped.
func _plain(v: Variant) -> Variant:
	match typeof(v):
		TYPE_NIL, TYPE_BOOL, TYPE_INT, TYPE_FLOAT, TYPE_STRING:
			return v
		TYPE_STRING_NAME:
			return str(v)
		TYPE_ARRAY:
			var a := []
			for x in v:
				a.append(_plain(x))
			return a
		TYPE_DICTIONARY:
			var d := {}
			for k in v:
				d[str(k)] = _plain(v[k])
			return d
	return null


## Writes the save game: the state and where the player stands. Returns false if it cannot be written.
func save_game() -> bool:
	if world == null:
		return false
	var d := {"version": 1, "switches": _plain(switches), "variables": _plain(variables)}
	for key in SAVED:
		d[key] = _plain(get(key))
	d["position"] = {
		"map": world.map_id, "x": world.player.x, "y": world.player.y, "direction": world.player.direction,
		"steps": world.player.steps, "transparent": world.player.transparent,
	}
	d["bgm"] = _plain(audio.current_bgm())
	var f := FileAccess.open(SAVE_PATH, FileAccess.WRITE)
	if f == null:
		return false
	f.store_string(JSON.stringify(d))
	f.close()
	return true


## Reads the save game into the state. Returns { position, bgm } for the world, {} if there is none.
func load_game() -> Dictionary:
	var loaded: Variant = read_data(SAVE_PATH, null)
	if not (loaded is Dictionary) or not (loaded.get("position") is Dictionary):
		return {}
	var d: Dictionary = loaded
	new_game()
	for key in SAVED:
		if d.has(key) and typeof(d[key]) == typeof(get(key)):
			set(key, d[key])
	var sw: Variant = d.get("switches")
	if sw is Dictionary:
		for k in sw:
			switches[str(k).to_int()] = bool(sw[k])
	var vars: Variant = d.get("variables")
	if vars is Dictionary:
		for k in vars:
			variables[str(k).to_int()] = vars[k]
	# Pokémon of an older save game get what they lack (hit points, move PP ...)
	for list in [party, box]:
		for i in range(list.size() - 1, -1, -1):
			if list[i] is Dictionary and str(list[i].get("species", "")) != "":
				Pkmn.normalize(list[i])
			else:
				list.remove_at(i)
	need_refresh = true
	return {"position": d["position"], "bgm": d.get("bgm")}


# ---------------------------------------------------------------------------
# what is missing

## Reports something the engine cannot do yet; the game goes on.
func unsupported(what: String) -> void:
	var n: int = missing_log.get(what, 0)
	missing_log[what] = n + 1
	if n == 0:
		print("[YaRXP] not supported yet: ", what)
		unsupported_found.emit(what)


# ---------------------------------------------------------------------------
# data

## Reads an exported JSON file; whole numbers become int (JSON only knows floats).
func read_data(path: String, default: Variant = null) -> Variant:
	var v: Variant = PBS.read_json(path, null)
	if v == null:
		return default
	return _ints(v)


func _ints(v: Variant) -> Variant:
	match typeof(v):
		TYPE_FLOAT:
			if float(int(v)) == v:
				return int(v)
		TYPE_ARRAY:
			var a: Array = v
			for i in a.size():
				var t := typeof(a[i])
				if t == TYPE_FLOAT or t == TYPE_ARRAY or t == TYPE_DICTIONARY:
					a[i] = _ints(a[i])
		TYPE_DICTIONARY:
			var d: Dictionary = v
			for k in d:
				var t := typeof(d[k])
				if t == TYPE_FLOAT or t == TYPE_ARRAY or t == TYPE_DICTIONARY:
					d[k] = _ints(d[k])
	return v


## Path of a graphic or sound, file name case-insensitive and without extension,
## e.g. asset("Graphics/Characters", "trainer_POKEMONTRAINER_Red"). "" if missing.
func asset(folder: String, file_name: String) -> String:
	if file_name.is_empty():
		return ""
	var key := (folder + "/" + file_name).to_lower()
	if assets.has(key):
		return assets[key]
	return assets.get((folder + "/" + file_name.get_basename()).to_lower(), "")


func load_texture(path: String) -> Texture2D:
	if path.is_empty() or not ResourceLoader.exists(path):
		return null
	return load(path) as Texture2D


## A graphic by folder and name, null if missing.
func texture(folder: String, file_name: String) -> Texture2D:
	return load_texture(asset(folder, file_name))


func map_info(map_id: int) -> Dictionary:
	return mapinfos.get(str(map_id), {})


## Name of a map: map_metadata.txt first (like Essentials), then the map tree.
func map_name(map_id: int) -> String:
	var n: String = str(PBS.map_metadata(map_id).get("Name", ""))
	if n.is_empty():
		n = str(map_info(map_id).get("name", ""))
	return n.replace("\\PN", player_name)


func tileset(id: int) -> Dictionary:
	return tilesets.get(str(id), {})


func common_event(id: int) -> Dictionary:
	if id > 0 and id < common_events.size() and common_events[id] is Dictionary:
		return common_events[id]
	return {}


## A system sound of the RPG Maker database: "cursor_se", "decision_se", "cancel_se", "buzzer_se".
## Sounds of the interface: "cursor_se", "decision_se", "cancel_se", "buzzer_se". As in
## Essentials (pbPlayCursorSE ...): the sound of the database, else the file "GUI sel ...".
const DEFAULT_SE := {
	"cursor_se": "GUI sel cursor", "decision_se": "GUI sel decision",
	"cancel_se": "GUI sel cancel", "buzzer_se": "GUI sel buzzer",
}


func system_se(key: String) -> void:
	var ref: Variant = system.get(key)
	if ref is Dictionary and str(ref.get("name", "")) != "":
		audio.play_se(ref)
	elif DEFAULT_SE.has(key):
		audio.play_se({"name": DEFAULT_SE[key], "volume": 80})


# ---------------------------------------------------------------------------
# bag and party

func add_item(item: String, quantity: int = 1) -> void:
	bag[item] = int(bag.get(item, 0)) + quantity


func item_quantity(item: String) -> int:
	return int(bag.get(item, 0))


func remove_item(item: String, quantity: int = 1) -> bool:
	var n := item_quantity(item)
	if n < quantity:
		return false
	if n == quantity:
		bag.erase(item)
	else:
		bag[item] = n - quantity
	return true


## A new Pokémon of the player as plain data (see pokemon.gd).
func create_pokemon(species: String, level: int) -> Dictionary:
	return Pkmn.create(species, level, {"ot": player_name})


## Adds a Pokémon to the party, or to the PC if the party is full. Returns true if it
## went to the party.
func add_pokemon(p: Dictionary) -> bool:
	register_owned(str(p.get("species", "")))
	if party.size() < 6:
		party.append(p)
		return true
	box.append(p)
	return false


func register_seen(species: String) -> void:
	if not seen.has(species):
		seen.append(species)


func register_owned(species: String) -> void:
	register_seen(species)
	if not owned.has(species):
		owned.append(species)


func heal_party() -> void:
	for p in party:
		if p is Dictionary:
			Pkmn.heal(p)


# ---------------------------------------------------------------------------
# wild encounters (PBS/encounters.txt)

## Essentials terrain tags on which land encounters happen (Grass, TallGrass, UnderwaterGrass, SootGrass).
const GRASS_TAGS := [2, 10, 11, 14]

## Steps since the last encounter, and what every step without one adds to the chance.
var _encounter_steps := 0
var _encounter_chance := 0.0


## Forgets the steps counted towards the next encounter (after a battle, on another map).
func reset_encounter_steps() -> void:
	_encounter_steps = 0
	_encounter_chance = 0.0


## Rolls for an encounter after a step; returns {} or { species, level, type }.
## As in Essentials: the number after the encounter type in PBS/encounters.txt is the
## chance per step in percent. It is much smaller for the first steps after an
## encounter and grows with every step without one. A Repel keeps away Pokémon of a
## lower level than the first Pokémon of the party that can fight.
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
	var base := float(table.get("density", 0))
	if base <= 0.0:
		base = 21.0
	var chance := base + _encounter_chance / 200.0
	if _encounter_steps < clampf(8.0 - base / 10.0, 0.0, 8.0):
		_encounter_steps += 1
		if randf() * 100.0 >= 5.0:
			return {}
	if randf() * 100.0 >= chance:
		_encounter_chance = 0.0 if int(flags.get("repel", 0)) > 0 else _encounter_chance + base
		return {}
	reset_encounter_steps()
	return pick_encounter(table, enc_type)


## Picks a Pokémon of an encounter table by the weights of its slots; {} if a Repel keeps it away.
func pick_encounter(table: Dictionary, enc_type: String) -> Dictionary:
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
			var lead := Pkmn.first_able(party)
			if int(flags.get("repel", 0)) > 0 and lead >= 0 and level < int(party[lead].get("level", 1)):
				return {}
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
