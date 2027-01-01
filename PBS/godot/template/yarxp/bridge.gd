extends RefCounted
## The Pokémon Essentials functions and objects that event scripts use, written by
## YaRXP: pbMessage, pbReceiveItem, pbSet, $game_switches, $player, $bag, get_self,
## GameData::Item, TrainerBattle ... (the GDScript counterpart of the Ruby scripts
## of Essentials, as far as events need them).
##
## A function is a method fn_<name>(a: Array, b: Callable) of this script: a holds the
## arguments, b the Ruby block (an invalid Callable if there is none). A name that
## ends with "?" is written with "_q" (fn_pbBoxesFull_q). Add your own in a script
## of yours:  Game.world.bridge.fns["pbMyFunction"] = func(a, b): ...
##
## Battles, the bag and party screens, shops, the PC and field moves belong to later
## stages: their functions say so in a message and return a sensible value, so the
## events of the game keep running. Everything unknown is reported once
## (Game.unsupported) and returns nil.

const Ruby := preload("res://yarxp/ruby.gd")
const Pkmn := preload("res://yarxp/pokemon.gd")

const TEXT := {
	"yes": "Yes",
	"cancel": "Cancel",
	"no": "No",
	"received_item": "You obtained \\c[1]%s\\c[0]!",
	"received_items": "You obtained %d× \\c[1]%s\\c[0]!",
	"found_item": "You found \\c[1]%s\\c[0]!",
	"received_pokemon": "\\PN obtained %s!",
	"party_full": "Your party is full. %s was transferred to the PC.",
	"your_name": "What's your name?",
	"phone_registered": "Registered %s in the Pokégear.",
	"controls": "Controls: arrow keys = walk, C/Enter/Space = confirm, X/Esc = back (hold to run), Z/Shift = menu.",
	"no_battle_trainer": "%s would like to battle!\\nThe battle system (yarxp/battles.gd) is missing: the battle counts as won.",
	"no_battle_wild": "A wild %s appeared! (Lv. %d)\\nThe battle system (yarxp/battles.gd) is missing: the battle counts as won.",
	"choose_pokemon": "Choose a Pokémon.",
	"able": "ABLE",
	"not_able": "NOT ABLE",
	"learned_mark": "LEARNED",
	"teach_which": "Teach which Pokémon?",
	"which_move": "Which move?",
	"pc_boot": "\\se[PC open]\\PN booted up the PC.",
	"pc_no_items": "There are no items stored in the PC.",
	"not_yet": "%s is not part of this export yet.",
	"save_question": "Would you like to save the game?",
}

## Parts of Essentials that are not in this export yet: function -> [what the message
## names, value returned]. The value keeps the event going on its "nothing happened" way.
const NOT_YET := {
	"pbSlotMachine": ["The slot machine", null],
	"pbVoltorbFlip": ["Voltorb Flip", null],
	"pbTilePuzzle": ["The tile puzzle", false],
	"pbMiningGame": ["The mining game", null],
	"pbDuel": ["The duel", false],
	"pbTriadDuel": ["Triple Triad", false],
	"pbBuyTriads": ["The Triple Triad shop", null],
	"pbSellTriads": ["The Triple Triad shop", null],
	"pbTriadList": ["Triple Triad", null],
	"pbLottery": ["The lottery", null],
	"pbBattlePointShop": ["The Battle Point shop", null],
	"pbRelearnMoveScreen": ["The move reminder", false],
	"pbStartTrade": ["Trading", null],
	"pbRelicStone": ["The Relic Stone", null],
	"pbHallOfFameEntry": ["The Hall of Fame", null],
	"pbBerryPlant": ["Berry plants", null],
	"pbEvolutionEvent": ["Evolution", null],
	"pbPurify": ["Purification", null],
	"pbRecordTrainer": ["Recording a team", false],
}
## Functions that only prepare one of those parts: no message, only the value.
const QUIET := {
	"pbCanTriadDuel?": false, "pbSetLotteryNumber": null, "pbEntryScreen": false,
	"pbBattleTowerRules": null, "pbBattlePalaceRules": null, "pbBattleArenaRules": null,
	"pbBattleFactoryRules": null, "pbPikaCupRules": null, "pbPokeCupRules": null,
	"pbPrimeCupRules": null, "pbFancyCupRules": null, "pbLittleCupRules": null,
	"pbStrictLittleCupRules": null, "setPrice": null, "setSellPrice": null,
	"pbChooseFossil": null, "pbChooseApricorn": null,
	"pbChoosePokemonForTrade": null, "pbChooseTradablePokemon": null, "pbGenerateEgg": false,
	"pbTrainerCheck": true, "pbRegisterPartner": null, "pbDeregisterPartner": null,
	"pbUnlockDex": null, "pbLockDex": null, "pbSetViableDexes": null,
}

var world
## The event interpreter whose script runs (for rename_choice and hide_choice), or null.
var interpreter = null
## Global functions: name -> Callable(args: Array, block: Callable).
var fns := {}
## "$game_switches" -> object or value.
var globals := {}
## "GameData" -> object.
var consts := {}
## The event whose script runs (-1 = the player, 0 = none) and its map.
var event_id := 0
var map_id := 0

var _characters := {}


func _init(p_world) -> void:
	world = p_world
	for m in get_method_list():
		var n: String = m["name"]
		if n.begins_with("fn_"):
			var ruby_name := n.substr(3)
			if ruby_name.ends_with("_q"):
				ruby_name = ruby_name.substr(0, ruby_name.length() - 2) + "?"
			fns[ruby_name] = _keeping_scope(Callable(self, n))
	for name in NOT_YET:
		fns[name] = _keeping_scope(_placeholder.bind(name))
	for name in QUIET:
		fns[name] = _quiet.bind(name)
	_build_globals()
	_build_consts()


## Functions can wait (a message is open), and scripts of other events run meanwhile:
## the event a script belongs to is put back after every call.
func _keeping_scope(fn: Callable) -> Callable:
	return func(a: Array, b: Callable) -> Variant:
		var e := event_id
		var m := map_id
		var i = interpreter
		var r: Variant = await fn.call(a, b)
		event_id = e
		map_id = m
		interpreter = i
		return r


func _placeholder(_a: Array, _b: Callable, name: String) -> Variant:
	var entry: Array = NOT_YET[name]
	await _not_yet(str(entry[0]))
	return entry[1]


func _quiet(_a: Array, _b: Callable, name: String) -> Variant:
	Game.unsupported("script: " + name)
	return QUIET[name]


## The context for one script run.
func context(p_event_id: int, p_map_id: int, ch = null, p_interpreter = null):
	event_id = p_event_id
	map_id = p_map_id
	interpreter = p_interpreter
	var ctx = Ruby.Context.new()
	ctx.fns = fns
	ctx.globals = globals
	ctx.consts = consts
	ctx.missing = _missing
	if ch != null:
		ctx.self_obj = character_obj(-1 if ch == world.player else int(ch.id))
	elif p_event_id > 0 and world.event(p_event_id) != null:
		ctx.self_obj = character_obj(p_event_id)
	return ctx


func _missing(what: String) -> void:
	Game.unsupported("script: " + what)


# ---------------------------------------------------------------------------
# helpers

static func _s(v: Variant) -> String:
	return Ruby.to_s(v)


static func _n(a: Array, i: int, default: int = 0) -> int:
	if i < a.size() and (a[i] is int or a[i] is float):
		return int(a[i])
	return default


static func _arg(a: Array, i: int, default: Variant = null) -> Variant:
	return a[i] if i < a.size() and a[i] != null else default


func _say(text: String) -> void:
	await world.message.show(text)


func _confirm(text: String) -> bool:
	var r: Variant = await world.message.show(text, {"items": [TEXT["yes"], TEXT["no"]], "cancel": 2})
	return r is int and int(r) == 0


func _not_yet(what: String) -> void:
	Game.unsupported(what)
	await _say(TEXT["not_yet"] % what)


static func _obj(ruby_name: String, methods: Dictionary = {}, data: Dictionary = {}, silent: bool = false):
	return Ruby.Obj.new(ruby_name, methods, data, silent)


func _item_name(item: Variant, quantity: int = 1) -> String:
	var id := Ruby.sym_name(item)
	var entry: Dictionary = PBS.item(id)
	var n := str(entry.get("NamePlural" if quantity > 1 else "Name", entry.get("Name", "")))
	return n if n != "" else id.capitalize()


func _character(ev: int):
	return world.player if ev < 0 else world.event(ev)


## The event id of a character object, or of the running script if it is none.
func _event_of(v: Variant) -> int:
	if v is Ruby.Obj and (v as Ruby.Obj).data.has("__event_id"):
		return int((v as Ruby.Obj).data["__event_id"])
	return event_id


# ---------------------------------------------------------------------------
# characters ($game_player, get_self, get_character(n), $game_map.events[n])

func _prop(ev: int, prop: String, default: Variant) -> Variant:
	var c = _character(ev)
	return c.get(prop) if c != null else default


func _set_prop(ev: int, prop: String, value: Variant) -> Variant:
	var c = _character(ev)
	if c == null:
		return value
	match typeof(c.get(prop)):
		TYPE_BOOL:
			c.set(prop, Ruby.truthy(value))
		TYPE_INT:
			if value is int or value is float:
				c.set(prop, int(value))
		TYPE_FLOAT:
			if value is int or value is float:
				c.set(prop, float(value))
		TYPE_STRING:
			c.set(prop, _s(value))
	return value


func _do(ev: int, method: String, args: Array = []) -> Variant:
	var c = _character(ev)
	if c != null and c.has_method(method):
		return c.callv(method, args)
	return null


func _move_random_range(ev: int, xr: int, yr: int) -> Variant:
	var c = _character(ev)
	if c == null:
		return null
	var ox: int = c.x
	var oy: int = c.y
	if "data" in c and c.data is Dictionary:
		ox = int(c.data.get("x", c.x))
		oy = int(c.data.get("y", c.y))
	var dirs := []
	for d in [2, 4, 6, 8]:
		var nx: int = c.x + world.DIR_DX[d]
		var ny: int = c.y + world.DIR_DY[d]
		if (xr < 0 or absi(nx - ox) <= xr) and (yr < 0 or absi(ny - oy) <= yr):
			dirs.append(d)
	if not dirs.is_empty():
		c.move(dirs[randi() % dirs.size()])
	return null


func character_obj(ev: int):
	if _characters.has(ev):
		return _characters[ev]
	var m := {}
	var readable := {
		"x": 0, "y": 0, "direction": 2, "character_name": "", "through": false, "transparent": false,
		"opacity": 255, "move_speed": 3.0, "move_frequency": 3, "walk_anime": true, "step_anime": false,
		"direction_fix": false, "always_on_top": false, "pattern": 0, "blend_type": 0,
	}
	for prop in readable:
		m[prop] = func(_a: Array, _b: Callable) -> Variant: return _prop(ev, prop, readable[prop])
		if prop != "x" and prop != "y":
			m[prop + "="] = func(a: Array, _b: Callable) -> Variant: return _set_prop(ev, prop, _arg(a, 0))
	var calls := {
		"turn_down": ["turn", 2], "turn_left": ["turn", 4], "turn_right": ["turn", 6], "turn_up": ["turn", 8],
		"move_down": ["move", 2], "move_left": ["move", 4], "move_right": ["move", 6], "move_up": ["move", 8],
		"lock": ["lock"], "unlock": ["unlock"], "erase": ["erase"],
	}
	for n in calls:
		m[n] = func(_a: Array, _b: Callable) -> Variant: return _do(ev, calls[n][0], (calls[n] as Array).slice(1))
	m["id"] = func(_a: Array, _b: Callable) -> Variant: return ev
	m["map_id"] = func(_a: Array, _b: Callable) -> Variant: return world.map_id
	m["name"] = func(_a: Array, _b: Callable) -> Variant: return _prop(ev, "event_name", "")
	m["moving?"] = func(_a: Array, _b: Callable) -> Variant: return _do(ev, "is_moving") == true
	m["jumping?"] = func(_a: Array, _b: Callable) -> Variant: return _do(ev, "is_jumping") == true
	m["onEvent?"] = func(_a: Array, _b: Callable) -> Variant:
		var c = _character(ev)
		return c != null and world.player.x == c.x and world.player.y == c.y
	m["tsOn?"] = func(a: Array, _b: Callable) -> Variant: return Game.temp_switch(world.map_id, ev, _s(_arg(a, 0, "A")))
	m["tsOff?"] = func(a: Array, _b: Callable) -> Variant: return not Game.temp_switch(world.map_id, ev, _s(_arg(a, 0, "A")))
	m["isOff?"] = func(a: Array, _b: Callable) -> Variant: return not Game.self_switch(world.map_id, ev, _s(_arg(a, 0, "A")))
	m["setTempSwitchOn"] = func(a: Array, _b: Callable) -> Variant:
		Game.set_temp_switch(world.map_id, ev, _s(_arg(a, 0, "A")), true)
		return null
	m["setTempSwitchOff"] = func(a: Array, _b: Callable) -> Variant:
		Game.set_temp_switch(world.map_id, ev, _s(_arg(a, 0, "A")), false)
		return null
	m["moveto"] = func(a: Array, _b: Callable) -> Variant: return _do(ev, "moveto", [_n(a, 0), _n(a, 1)])
	m["jump"] = func(a: Array, _b: Callable) -> Variant: return _do(ev, "jump", [_n(a, 0), _n(a, 1)])
	m["turn_toward_player"] = func(_a: Array, _b: Callable) -> Variant: return _do(ev, "turn_toward", [world.player])
	m["turn_away_from_player"] = func(_a: Array, _b: Callable) -> Variant: return _do(ev, "turn_away_from", [world.player])
	m["move_toward_player"] = func(_a: Array, _b: Callable) -> Variant: return _do(ev, "move_toward_character", [world.player])
	m["move_away_from_player"] = func(_a: Array, _b: Callable) -> Variant: return _do(ev, "move_away_from_character", [world.player])
	m["move_forward"] = func(_a: Array, _b: Callable) -> Variant: return _do(ev, "move", [_prop(ev, "direction", 2), false])
	m["straighten"] = func(_a: Array, _b: Callable) -> Variant: return _set_prop(ev, "pattern", 0)
	m["variable"] = func(_a: Array, _b: Callable) -> Variant: return Game.flags.get("ev:%d,%d" % [world.map_id, ev])
	m["setVariable"] = func(a: Array, _b: Callable) -> Variant:
		Game.flags["ev:%d,%d" % [world.map_id, ev]] = _arg(a, 0)
		return _arg(a, 0)
	m["refresh"] = func(_a: Array, _b: Callable) -> Variant:
		Game.need_refresh = true
		return null
	m["to_s"] = func(_a: Array, _b: Callable) -> Variant: return "Event %d" % ev
	m["has_follower?"] = func(_a: Array, _b: Callable) -> Variant: return false
	# Essentials move route helpers: a random step that stays near the starting position
	m["move_random_range"] = func(a: Array, _b: Callable) -> Variant: return _move_random_range(ev, _n(a, 0, -1), _n(a, 1, -1))
	m["move_random_UD"] = func(a: Array, _b: Callable) -> Variant: return _move_random_range(ev, 0, _n(a, 0, -1))
	m["move_random_LR"] = func(a: Array, _b: Callable) -> Variant: return _move_random_range(ev, _n(a, 0, -1), 0)
	var o = _obj("Game_Character", m, {"__event_id": ev})
	_characters[ev] = o
	return o


# ---------------------------------------------------------------------------
# Pokémon (plain data in Game.party, see pokemon.gd)

func pokemon_obj(p: Variant):
	if not (p is Dictionary):
		return null
	var d: Dictionary = p
	var m := {
		"species": func(_a: Array, _b: Callable) -> Variant: return StringName(str(d.get("species", ""))),
		"isSpecies?": func(a: Array, _b: Callable) -> Variant: return str(d.get("species", "")) == Ruby.sym_name(_arg(a, 0)),
		"shiny?": func(_a: Array, _b: Callable) -> Variant: return Ruby.truthy(d.get("shiny", false)),
		"egg?": func(_a: Array, _b: Callable) -> Variant: return Ruby.truthy(d.get("egg", false)),
		"fainted?": func(_a: Array, _b: Callable) -> Variant: return Pkmn.fainted(Pkmn.normalize(d)),
		"able?": func(_a: Array, _b: Callable) -> Variant: return Pkmn.able(Pkmn.normalize(d)),
		"totalhp": func(_a: Array, _b: Callable) -> Variant: return Pkmn.total_hp(d),
		"level=": func(a: Array, _b: Callable) -> Variant:
			Pkmn.set_level(Pkmn.normalize(d), _n(a, 0, 1))
			return _n(a, 0, 1),
		"heal": func(_a: Array, _b: Callable) -> Variant:
			Pkmn.heal(Pkmn.normalize(d))
			return null,
		"speciesName": func(_a: Array, _b: Callable) -> Variant: return PBS.species_name(str(d.get("species", ""))),
		"to_s": func(_a: Array, _b: Callable) -> Variant: return str(d.get("name", "")),
		"male?": func(_a: Array, _b: Callable) -> Variant: return int(d.get("gender", 0)) == 0,
		"female?": func(_a: Array, _b: Callable) -> Variant: return int(d.get("gender", 0)) == 1,
		"makeMale": func(_a: Array, _b: Callable) -> Variant:
			d["gender"] = 0
			return null,
		"makeFemale": func(_a: Array, _b: Callable) -> Variant:
			d["gender"] = 1
			return null,
		"shiny=": func(a: Array, _b: Callable) -> Variant:
			d["shiny"] = Ruby.truthy(_arg(a, 0))
			return _arg(a, 0),
		"shadowPokemon?": func(_a: Array, _b: Callable) -> Variant: return false,
		"foreign?": func(_a: Array, _b: Callable) -> Variant: return str(d.get("ot", "")) != Game.player_name,
		"calcIV": func(_a: Array, _b: Callable) -> Variant: return d.get("iv", {}),
		"calc_stats": func(_a: Array, _b: Callable) -> Variant: return null,
		"changeHappiness": func(_a: Array, _b: Callable) -> Variant:
			d["happiness"] = clampi(int(d.get("happiness", 70)) + 3, 0, 255)
			return null,
		"numMoves": func(_a: Array, _b: Callable) -> Variant: return (d.get("moves", []) as Array).size(),
		"hasMove?": func(a: Array, _b: Callable) -> Variant: return Pkmn.knows_move(d, Ruby.sym_name(_arg(a, 0))),
		# like Essentials: with four moves the first one is forgotten
		"learn_move": func(a: Array, _b: Callable) -> Variant:
			var id := Ruby.sym_name(_arg(a, 0))
			Pkmn.normalize(d)
			if not Pkmn.knows_move(d, id):
				var moves: Array = d["moves"]
				if moves.size() >= 4:
					moves.pop_front()
				moves.append(Pkmn.make_move(id))
			return null,
		"forget_move_at_index": func(a: Array, _b: Callable) -> Variant:
			var moves: Array = d.get("moves", [])
			if _n(a, 0, -1) >= 0 and _n(a, 0) < moves.size():
				moves.remove_at(_n(a, 0))
			return null,
		"compatible_with_move?": func(a: Array, _b: Callable) -> Variant: return Pkmn.compatible_with_move(d, Ruby.sym_name(_arg(a, 0))),
		"species_data": func(_a: Array, _b: Callable) -> Variant: return _data_obj("Species", PBS.species(str(d.get("species", ""))), str(d.get("species", ""))),
		"hasRibbon?": func(a: Array, _b: Callable) -> Variant: return (d.get("ribbons", []) as Array).has(Ruby.sym_name(_arg(a, 0))),
		"numRibbons": func(_a: Array, _b: Callable) -> Variant: return (d.get("ribbons", []) as Array).size(),
		"giveRibbon": func(a: Array, _b: Callable) -> Variant:
			var ribbons: Array = d.get("ribbons", [])
			var id := Ruby.sym_name(_arg(a, 0))
			if not ribbons.has(id):
				ribbons.append(id)
			d["ribbons"] = ribbons
			return null,
		# the next ribbon of a series: returns it, or nil if the Pokémon has the last one
		"upgradeRibbon": func(a: Array, _b: Callable) -> Variant:
			var ribbons: Array = d.get("ribbons", [])
			for i in a.size():
				var id := Ruby.sym_name(a[i])
				if ribbons.has(id):
					continue
				if i > 0:
					ribbons.erase(Ruby.sym_name(a[i - 1]))
				ribbons.append(id)
				d["ribbons"] = ribbons
				return StringName(id)
			return null,
	}
	return _obj("Pokemon", m, d)


const STATS := ["HP", "ATTACK", "DEFENSE", "SPECIAL_ATTACK", "SPECIAL_DEFENSE", "SPEED"]
const STAT_NAMES := {
	"HP": "HP", "ATTACK": "Attack", "DEFENSE": "Defense", "SPECIAL_ATTACK": "Special Attack",
	"SPECIAL_DEFENSE": "Special Defense", "SPEED": "Speed",
}


func _new_pokemon(species: Variant, level: int) -> Dictionary:
	if species is Ruby.Obj and (species as Ruby.Obj).ruby_name == "Pokemon":
		return (species as Ruby.Obj).data
	return Game.create_pokemon(Ruby.sym_name(species), level)


func _party_objs(only_able: bool = false) -> Array:
	var out := []
	for p in Game.party:
		if p is Dictionary and (not only_able or Pkmn.able(p)):
			out.append(pokemon_obj(p))
	return out


func _first_able_index() -> int:
	return Pkmn.first_able(Game.party)


# ---------------------------------------------------------------------------
# global objects

func _build_globals() -> void:
	globals["$game_switches"] = _obj("Game_Switches", {
		"[]": func(a: Array, _b: Callable) -> Variant: return Game.switch(_n(a, 0), event_id, map_id),
		"[]=": func(a: Array, _b: Callable) -> Variant:
			Game.set_switch(_n(a, 0), Ruby.truthy(_arg(a, 1)))
			return _arg(a, 1),
	})
	globals["$game_variables"] = _obj("Game_Variables", {
		"[]": func(a: Array, _b: Callable) -> Variant: return Game.variable(_n(a, 0)),
		"[]=": func(a: Array, _b: Callable) -> Variant:
			Game.set_variable(_n(a, 0), _arg(a, 1))
			return _arg(a, 1),
	})
	globals["$game_self_switches"] = _obj("Game_SelfSwitches", {
		"[]": func(a: Array, _b: Callable) -> Variant:
			var k: Variant = _arg(a, 0)
			return Game.self_switch(_n(k, 0), _n(k, 1), _s(_arg(k, 2, "A"))) if k is Array else false,
		"[]=": func(a: Array, _b: Callable) -> Variant:
			var k: Variant = _arg(a, 0)
			if k is Array:
				Game.set_self_switch(_n(k, 0), _n(k, 1), _s(_arg(k, 2, "A")), Ruby.truthy(_arg(a, 1)))
			return _arg(a, 1),
	})
	globals["$game_player"] = character_obj(-1)
	globals["$game_map"] = _obj("Game_Map", {
		"map_id": func(_a: Array, _b: Callable) -> Variant: return world.map_id,
		"need_refresh": func(_a: Array, _b: Callable) -> Variant: return Game.need_refresh,
		"need_refresh=": func(a: Array, _b: Callable) -> Variant:
			Game.need_refresh = Ruby.truthy(_arg(a, 0))
			return _arg(a, 0),
		"refresh": func(_a: Array, _b: Callable) -> Variant:
			Game.need_refresh = true
			return null,
		"events": func(_a: Array, _b: Callable) -> Variant:
			return _obj("Hash", {"[]": func(a: Array, _c: Callable) -> Variant: return character_obj(_n(a, 0))}),
		"width": func(_a: Array, _b: Callable) -> Variant: return world.current_map().map_size.x if world.current_map() != null else 0,
		"height": func(_a: Array, _b: Callable) -> Variant: return world.current_map().map_size.y if world.current_map() != null else 0,
		"name": func(_a: Array, _b: Callable) -> Variant: return Game.map_name(world.map_id),
		# RGSS Game_Map#autoplay: the music of the map again
		"autoplay": func(_a: Array, _b: Callable) -> Variant:
			var m = world.current_map()
			if m != null and bool(m.data.get("autoplay_bgm", false)):
				Game.audio.play_bgm(m.data.get("bgm"))
			if m != null and bool(m.data.get("autoplay_bgs", false)):
				Game.audio.play_bgs(m.data.get("bgs"))
			return null,
		"terrain_tag": func(a: Array, _b: Callable) -> Variant: return world.terrain_tag(_n(a, 0), _n(a, 1)),
	})
	globals["$game_screen"] = _obj("Game_Screen", {
		"start_tone_change": func(a: Array, _b: Callable) -> Variant:
			var t: Array = world.screen.components(_tone(_arg(a, 0)))
			world.screen.start_tone(t[0], t[1], t[2], t[3], _n(a, 1))
			return null,
		"start_flash": func(a: Array, _b: Callable) -> Variant:
			var c: Array = world.screen.components(_tone(_arg(a, 0)), 255.0)
			world.screen.start_flash(c[0], c[1], c[2], c[3], _n(a, 1))
			return null,
		"start_shake": func(a: Array, _b: Callable) -> Variant:
			world.screen.start_shake(_n(a, 0), _n(a, 1), _n(a, 2))
			return null,
		"weather": func(a: Array, _b: Callable) -> Variant:
			world.set_weather(_s(_arg(a, 0, "None")), _n(a, 1, 9), _n(a, 2) * 2)
			return null,
		"weather_type": func(_a: Array, _b: Callable) -> Variant:
			var w: Variant = Game.flags.get("weather")
			return StringName(str(w["type"])) if w is Dictionary else &"None",
	})
	globals["$game_system"] = _obj("Game_System", {
		"bgm_memorize": func(_a: Array, _b: Callable) -> Variant: return Game.audio.memorize(),
		"bgm_restore": func(_a: Array, _b: Callable) -> Variant: return Game.audio.restore(),
		"bgs_memorize": func(_a: Array, _b: Callable) -> Variant: return Game.audio.memorize(),
		"bgs_restore": func(_a: Array, _b: Callable) -> Variant: return Game.audio.restore(),
		"bgm_play": func(a: Array, _b: Callable) -> Variant: return Game.audio.play_bgm(_audio(a)),
		"bgm_stop": func(_a: Array, _b: Callable) -> Variant: return Game.audio.stop_bgm(),
		"bgm_fade": func(a: Array, _b: Callable) -> Variant: return Game.audio.fade_bgm(float(_arg(a, 0, 1.0))),
		"bgs_play": func(a: Array, _b: Callable) -> Variant: return Game.audio.play_bgs(_audio(a)),
		"bgs_fade": func(a: Array, _b: Callable) -> Variant: return Game.audio.fade_bgs(float(_arg(a, 0, 1.0))),
		"me_play": func(a: Array, _b: Callable) -> Variant: return Game.audio.play_me(_audio(a)),
		"se_play": func(a: Array, _b: Callable) -> Variant: return Game.audio.play_se(_audio(a)),
	})
	globals["$game_temp"] = _obj("Game_Temp")
	var player = _player_obj()
	globals["$player"] = player
	globals["$Trainer"] = player
	var bag = _obj("PokemonBag", {
		"add": func(a: Array, _b: Callable) -> Variant:
			Game.add_item(Ruby.sym_name(_arg(a, 0)), _n(a, 1, 1))
			return true,
		"can_add?": func(_a: Array, _b: Callable) -> Variant: return true,
		"has?": func(a: Array, _b: Callable) -> Variant: return Game.item_quantity(Ruby.sym_name(_arg(a, 0))) >= _n(a, 1, 1),
		"quantity": func(a: Array, _b: Callable) -> Variant: return Game.item_quantity(Ruby.sym_name(_arg(a, 0))),
		"remove": func(a: Array, _b: Callable) -> Variant: return Game.remove_item(Ruby.sym_name(_arg(a, 0)), _n(a, 1, 1)),
	})
	globals["$bag"] = bag
	globals["$PokemonBag"] = bag
	globals["$PokemonGlobal"] = _obj("PokemonGlobal", {}, {}, true)
	globals["$PokemonMap"] = _obj("PokemonMap")
	globals["$PokemonSystem"] = _obj("PokemonSystem")
	globals["$stats"] = _obj("GameStats", {}, {}, true)
	globals["$DEBUG"] = false


func _player_obj():
	return _obj("Player", {
		"name": func(_a: Array, _b: Callable) -> Variant: return Game.player_name,
		"name=": func(a: Array, _b: Callable) -> Variant:
			Game.player_name = _s(_arg(a, 0, Game.player_name))
			return Game.player_name,
		"money": func(_a: Array, _b: Callable) -> Variant: return Game.money,
		"money=": func(a: Array, _b: Callable) -> Variant:
			Game.money = maxi(0, _n(a, 0))
			return Game.money,
		"badge_count": func(_a: Array, _b: Callable) -> Variant: return Game.badges.count(true),
		"badges": func(_a: Array, _b: Callable) -> Variant: return Game.badges,
		"party": func(_a: Array, _b: Callable) -> Variant: return _party_objs(),
		"pokemon_party": func(_a: Array, _b: Callable) -> Variant: return _party_objs(),
		"able_party": func(_a: Array, _b: Callable) -> Variant: return _party_objs(true),
		"party_count": func(_a: Array, _b: Callable) -> Variant: return Game.party.size(),
		"pokemon_count": func(_a: Array, _b: Callable) -> Variant: return Game.party.size(),
		"able_pokemon_count": func(_a: Array, _b: Callable) -> Variant: return _party_objs(true).size(),
		"first_pokemon": func(_a: Array, _b: Callable) -> Variant: return pokemon_obj(Game.party[0]) if not Game.party.is_empty() else null,
		"last_party": func(_a: Array, _b: Callable) -> Variant: return pokemon_obj(Game.party[Game.party.size() - 1]) if not Game.party.is_empty() else null,
		"first_able_pokemon": func(_a: Array, _b: Callable) -> Variant:
			var i := _first_able_index()
			return pokemon_obj(Game.party[i]) if i >= 0 else null,
		"has_species?": func(a: Array, _b: Callable) -> Variant:
			var id := Ruby.sym_name(_arg(a, 0))
			for p in Game.party:
				if p is Dictionary and str(p.get("species", "")) == id:
					return true
			return false,
		"party_full?": func(_a: Array, _b: Callable) -> Variant: return Game.party.size() >= 6,
		"has_pokedex": func(_a: Array, _b: Callable) -> Variant: return Game.has_pokedex,
		"has_pokedex=": func(a: Array, _b: Callable) -> Variant:
			Game.has_pokedex = Ruby.truthy(_arg(a, 0))
			return Game.has_pokedex,
		"has_pokegear": func(_a: Array, _b: Callable) -> Variant: return Game.has_pokegear,
		"has_pokegear=": func(a: Array, _b: Callable) -> Variant:
			Game.has_pokegear = Ruby.truthy(_arg(a, 0))
			return Game.has_pokegear,
		"has_running_shoes": func(_a: Array, _b: Callable) -> Variant: return Game.has_running_shoes,
		"has_running_shoes=": func(a: Array, _b: Callable) -> Variant:
			Game.has_running_shoes = Ruby.truthy(_arg(a, 0))
			return Game.has_running_shoes,
		"pokedex": func(_a: Array, _b: Callable) -> Variant: return _obj("Pokedex", {}, {}, true),
		"character_ID": func(_a: Array, _b: Callable) -> Variant: return Game.player_id,
		"mystery_gift_unlocked": func(_a: Array, _b: Callable) -> Variant: return false,
		"male?": func(_a: Array, _b: Callable) -> Variant: return Game.player_gender() == "Male",
		"female?": func(_a: Array, _b: Callable) -> Variant: return Game.player_gender() == "Female",
		"gender": func(_a: Array, _b: Callable) -> Variant: return 0 if Game.player_gender() == "Male" else 1,
		"heal_party": func(_a: Array, _b: Callable) -> Variant:
			Game.heal_party()
			return null,
		"coins": func(_a: Array, _b: Callable) -> Variant: return int(Game.flags.get("coins", 0)),
		"coins=": func(a: Array, _b: Callable) -> Variant:
			Game.flags["coins"] = clampi(_n(a, 0), 0, 99999)
			return Game.flags["coins"],
		"battle_points": func(_a: Array, _b: Callable) -> Variant: return int(Game.flags.get("battle_points", 0)),
		"battle_points=": func(a: Array, _b: Callable) -> Variant:
			Game.flags["battle_points"] = maxi(0, _n(a, 0))
			return Game.flags["battle_points"],
	})


## A Tone/Color made by a script (an object with red, green, blue, gray/alpha) as a dictionary.
static func _tone(v: Variant) -> Variant:
	if v is Ruby.Obj:
		return (v as Ruby.Obj).data
	return v


## A sound from script arguments: ("name", volume, pitch) or an RPG::AudioFile.
static func _audio(a: Array) -> Variant:
	var first: Variant = _arg(a, 0)
	if first is Ruby.Obj:
		return (first as Ruby.Obj).data
	if first is String or first is StringName:
		return {"name": str(first), "volume": _n(a, 1, 100), "pitch": _n(a, 2, 100)}
	return first


# ---------------------------------------------------------------------------
# constants

## A PBS entry as an object: its fields in the spelling of Ruby (NamePlural ->
## name_plural), ids as symbols.
func _data_obj(kind: String, fields: Dictionary, id: String = ""):
	var n := str(fields.get("Name", id.capitalize()))
	var data := {"id": StringName(id), "name": n, "name_plural": str(fields.get("NamePlural", n)), "real_name": n}
	for key in fields:
		var k := str(key).to_snake_case()
		if not data.has(k):
			data[k] = _ruby_value(fields[key])
	return _obj(kind, {"to_s": func(_x: Array, _y: Callable) -> Variant: return n}, data)


static func _ruby_value(v: Variant) -> Variant:
	if v is float and v == floorf(v):
		return int(v)
	if v is String and _is_id(v):
		return StringName(v)
	if v is Array:
		var out := []
		for x in v:
			out.append(_ruby_value(x))
		return out
	return v


## "FRENZYPLANT", "TM01": an id of the PBS files (a symbol in Ruby).
static func _is_id(text: String) -> bool:
	if text.length() < 2 or text != text.to_upper() or text.to_lower() == text:
		return false
	for i in text.length():
		var c := text.unicode_at(i)
		if not ((c >= 65 and c <= 90) or (c >= 48 and c <= 57) or c == 95):
			return false
	return true


func _game_data(kind: String, file: String):
	var entry := func(a: Array, _b: Callable) -> Variant:
		var id := Ruby.sym_name(_arg(a, 0))
		return _data_obj(kind, PBS.entry(file, id), id)
	return _obj("GameData::" + kind, {
		"get": entry,
		"try_get": entry,
		"exists?": func(a: Array, _b: Callable) -> Variant: return not PBS.entry(file, Ruby.sym_name(_arg(a, 0))).is_empty(),
	})


func _build_consts() -> void:
	consts["Followers"] = _obj("Followers", {}, {}, true)
	consts["DayCare"] = _obj("DayCare", {}, {}, true)
	consts["ButtonEventScene"] = _obj("ButtonEventScene", {}, {}, true)
	consts["Kernel"] = _obj("Kernel", {"pbMessage": Callable(self, "fn_pbMessage"), "pbConfirmMessage": Callable(self, "fn_pbConfirmMessage")})
	consts["GameData"] = _obj("GameData", {}, {
		"Item": _game_data("Item", "items"),
		"Species": _game_data("Species", "pokemon"),
		"Move": _game_data("Move", "moves"),
		"Type": _game_data("Type", "types"),
		"TrainerType": _game_data("TrainerType", "trainer_types"),
		"Ribbon": _game_data("Ribbon", "ribbons"),
		"Ability": _game_data("Ability", "abilities"),
		"Stat": _obj("GameData::Stat", {
			"get": func(a: Array, _b: Callable) -> Variant:
				var id := Ruby.sym_name(_arg(a, 0))
				return _obj("GameData::Stat", {}, {"id": StringName(id), "name": STAT_NAMES.get(id, id.capitalize())}),
			"each_main": func(_a: Array, b: Callable) -> Variant:
				if b.is_valid():
					for id in STATS:
						await b.call([_obj("GameData::Stat", {}, {"id": StringName(id), "name": STAT_NAMES[id]})])
				return null,
		}),
	})
	consts["TrainerBattle"] = _obj("TrainerBattle", {"start": _trainer_battle})
	consts["WildBattle"] = _obj("WildBattle", {"start": _wild_battle})
	consts["Pokemon"] = _obj("Pokemon", {
		"new": func(a: Array, _b: Callable) -> Variant: return pokemon_obj(_new_pokemon(_arg(a, 0), _n(a, 1, 5))),
		"play_cry": func(a: Array, _b: Callable) -> Variant:
			Game.audio.play_se({"name": "Cries/" + Ruby.sym_name(_arg(a, 0))})
			return null,
	}, {"EV_LIMIT": 510, "EV_STAT_LIMIT": 252, "IV_STAT_LIMIT": 31, "MAX_NAME_SIZE": 10, "MAX_MOVES": 4})
	consts["Tone"] = _obj("Tone", {"new": func(a: Array, _b: Callable) -> Variant:
		return _obj("Tone", {}, {"red": _n(a, 0), "green": _n(a, 1), "blue": _n(a, 2), "gray": _n(a, 3)})})
	consts["Color"] = _obj("Color", {"new": func(a: Array, _b: Callable) -> Variant:
		return _obj("Color", {}, {"red": _n(a, 0), "green": _n(a, 1), "blue": _n(a, 2), "alpha": _n(a, 3, 255)})})
	consts["RPG"] = _obj("RPG", {}, {"AudioFile": _obj("RPG::AudioFile", {"new": func(a: Array, _b: Callable) -> Variant:
		return _obj("RPG::AudioFile", {}, {"name": _s(_arg(a, 0, "")), "volume": _n(a, 1, 100), "pitch": _n(a, 2, 100)})})})
	consts["PBDayNight"] = _obj("PBDayNight", {
		"isDay?": func(_a: Array, _b: Callable) -> Variant: return Game._script_switch("PBDayNight.isDay?", 0, 0),
		"isNight?": func(_a: Array, _b: Callable) -> Variant: return Game._script_switch("PBDayNight.isNight?", 0, 0),
		"isMorning?": func(_a: Array, _b: Callable) -> Variant: return Game._script_switch("PBDayNight.isMorning?", 0, 0),
		"isAfternoon?": func(_a: Array, _b: Callable) -> Variant: return Game._script_switch("PBDayNight.isAfternoon?", 0, 0),
		"isEvening?": func(_a: Array, _b: Callable) -> Variant: return Game._script_switch("PBDayNight.isEvening?", 0, 0),
	})
	# constants of the game's "Settings" script are not exported: they read as nil
	consts["Settings"] = _obj("Settings", {}, {}, true)
	consts["Input"] = _obj("Input", {
		"trigger?": func(_a: Array, _b: Callable) -> Variant: return false,
		"press?": func(_a: Array, _b: Callable) -> Variant: return false,
	}, {"USE": 0, "BACK": 1, "ACTION": 2})
	consts["Graphics"] = _obj("Graphics", {"update": func(_a: Array, _b: Callable) -> Variant: return null}, {"frame_rate": 40})
	consts["Phone"] = _obj("Phone", {
		"can_add?": func(a: Array, _b: Callable) -> Variant: return not _phone_has(_phone_contact(a)),
		"add": func(a: Array, _b: Callable) -> Variant:
			var c := _phone_store(a)
			if c.is_empty():
				return false
			Game.audio.play_me({"name": "Register phone"})
			await _say(TEXT["phone_registered"] % str(c["name"]))
			return true,
		"add_silent": func(a: Array, _b: Callable) -> Variant: return not _phone_store(a).is_empty(),
		# rematches belong to the battles: a contact always has its first team
		"variant": func(_a: Array, _b: Callable) -> Variant: return 0,
		"increment_version": func(_a: Array, _b: Callable) -> Variant: return null,
		"reset_after_win": func(_a: Array, _b: Callable) -> Variant: return null,
		"battle": func(a: Array, b: Callable) -> Variant: return await _trainer_battle(a, b),
	})
	# the Battle Frontier and the Bug-Catching Contest belong to the battles
	var challenge = _obj("BattleChallenge", {}, {}, true)
	fns["pbBattleChallenge"] = func(_a: Array, _b: Callable) -> Variant:
		Game.unsupported("The Battle Frontier")
		return challenge
	var contest = _obj("BugContestState", {}, {}, true)
	fns["pbBugContestState"] = func(_a: Array, _b: Callable) -> Variant:
		Game.unsupported("The Bug-Catching Contest")
		return contest
	consts["Scene_Credits"] = _obj("Scene_Credits", {"new": func(_a: Array, _b: Callable) -> Variant:
		Game.unsupported("The credits")
		return null})


## TrainerBattle.start(:TYPE, "Name"[, version][, :TYPE2, "Name2"[, version]]): true if the
## player won. Two trainers are a double battle.
func _trainer_battle(a: Array, _b: Callable) -> Variant:
	var trainers: Array = []
	var i := 0
	while i + 1 < a.size():
		var t := {"type": Ruby.sym_name(a[i]), "name": _s(a[i + 1]), "version": 0}
		i += 2
		if i < a.size() and (a[i] is int or a[i] is float):
			t["version"] = int(a[i])
			i += 1
		trainers.append(t)
	if trainers.is_empty():
		return true
	var battles: GDScript = world.part("battles")
	if battles == null:
		var names: PackedStringArray = []
		for t in trainers:
			names.append("%s %s" % [str(PBS.trainer_type(t["type"]).get("Name", str(t["type"]).capitalize())), t["name"]])
		Game.unsupported("battles")
		await _say(TEXT["no_battle_trainer"] % " and ".join(names))
		return true
	var first: Dictionary = trainers[0]
	var second: Dictionary = trainers[1] if trainers.size() > 1 else {}
	var outcome_var := int(Game.battle_rules.get("outcome_var", 0))
	var result: String = await battles.trainer_battle(world, first["type"], first["name"], first["version"], second)
	if outcome_var > 0:
		Game.set_variable(outcome_var, OUTCOMES.get(result, 1))
	return result == "win"


## Results of a battle as Essentials numbers them (setBattleRule("outcomeVar", n)).
const OUTCOMES := {"win": 1, "lose": 2, "run": 3, "caught": 4}


## WildBattle.start(:SPECIES, level[, :SPECIES2, level2]): false if the player lost.
## Two Pokémon are a double battle.
func _wild_battle(a: Array, _b: Callable) -> Variant:
	var species := Ruby.sym_name(_arg(a, 0))
	var battles: GDScript = world.part("battles")
	if battles == null:
		Game.unsupported("battles")
		Game.register_seen(species)
		await _say(TEXT["no_battle_wild"] % [PBS.species_name(species), _n(a, 1, 5)])
		return true
	var second: Array = [Ruby.sym_name(a[2]), _n(a, 3, 5)] if a.size() >= 4 else []
	var outcome_var := int(Game.battle_rules.get("outcome_var", 0))
	var result: String = await battles.wild_battle(world, species, _n(a, 1, 5), second)
	if outcome_var > 0:
		Game.set_variable(outcome_var, OUTCOMES.get(result, 1))
	return result != "lose"


func _phone_contact(a: Array) -> Dictionary:
	# Phone.add(map, "Name", common event)  or  Phone.add([map, ]event, :TYPE, "Name", ...)
	for i in a.size():
		if a[i] is String:
			var trainer: bool = i > 0 and a[i - 1] is StringName
			return {"map": _n(a, 0), "name": str(a[i]), "common_event": 0 if trainer else _n(a, i + 1)}
	return {"map": _n(a, 0), "name": "", "common_event": 0}


func _phone_has(c: Dictionary) -> bool:
	for x in Game.flags.get("phone", []):
		if x is Dictionary and x.get("name") == c["name"]:
			return true
	return false


func _phone_store(a: Array) -> Dictionary:
	var c := _phone_contact(a)
	if str(c["name"]) == "" or _phone_has(c):
		return {}
	var list: Array = Game.flags.get("phone", [])
	list.append(c)
	Game.flags["phone"] = list
	return c


# ---------------------------------------------------------------------------
# functions: messages

## pbMessage(text, commands = nil, cmdIfCancel = 0, skin = nil, defaultCmd = 0): with commands
## it returns the chosen index (cmdIfCancel > 0: cmdIfCancel - 1, < 0: -1, 0: cannot be cancelled)
func fn_pbMessage(a: Array, _b: Callable) -> Variant:
	var commands: Variant = _arg(a, 1)
	if not (commands is Array) or (commands as Array).is_empty():
		await _say(_s(_arg(a, 0, "")))
		return null
	var items := []
	for c in commands:
		items.append(_s(c))
	return await world.message.show(_s(_arg(a, 0, "")), {"items": items, "cancel": _n(a, 2), "index": _n(a, 4)})


func fn_pbConfirmMessage(a: Array, _b: Callable) -> Variant:
	return await _confirm(_s(_arg(a, 0, "")))


func fn_pbConfirmMessageSerious(a: Array, _b: Callable) -> Variant:
	return await _confirm(_s(_arg(a, 0, "")))


## pbShowCommands(msgwindow, commands, cmdIfCancel = 0, defaultCmd = 0)
func fn_pbShowCommands(a: Array, _b: Callable) -> Variant:
	var items := []
	var commands: Variant = _arg(a, 1, [])
	if commands is Array:
		for c in commands:
			items.append(_s(c))
	if items.is_empty():
		return -1
	return await world.message.choose(items, _n(a, 2), _n(a, 3))


## pbMessageChooseNumber(text, params): a text with a number input
func fn_pbMessageChooseNumber(a: Array, _b: Callable) -> Variant:
	var params: Variant = _arg(a, 1)
	var maximum := 999
	var digits := 0
	var initial := 0
	if params is Ruby.Obj:
		var d: Dictionary = (params as Ruby.Obj).data
		maximum = int(d.get("maxNumber", d.get("max", 999)))
		digits = int(d.get("maxDigits", 0))
		initial = int(d.get("initialNumber", 0))
	if digits <= 0:
		digits = str(maxi(1, maximum)).length()
	return await world.message.show(_s(_arg(a, 0, "")), {"digits": digits, "initial": initial})


func fn__INTL(a: Array, _b: Callable) -> Variant:
	return Ruby.format_intl(a)


func fn_pbEventScreen(a: Array, _b: Callable) -> Variant:
	var scene: Variant = _arg(a, 0)
	if scene is Ruby.Obj and (scene as Ruby.Obj).ruby_name == "ButtonEventScene":
		await _say(TEXT["controls"])
		return null
	Game.unsupported("script: pbEventScreen")
	return null


# ---------------------------------------------------------------------------
# functions: switches, variables, events

func fn_pbGet(a: Array, _b: Callable) -> Variant:
	return Game.variable(_n(a, 0))


func fn_pbSet(a: Array, _b: Callable) -> Variant:
	Game.set_variable(_n(a, 0), _arg(a, 1))
	return null


## pbSetSelfSwitch(event, switch, value = true, map = current)
func fn_pbSetSelfSwitch(a: Array, _b: Callable) -> Variant:
	Game.set_self_switch(_n(a, 3, world.map_id), _n(a, 0), _s(_arg(a, 1, "A")), Ruby.truthy(_arg(a, 2, true)))
	return null


func fn_get_self(_a: Array, _b: Callable) -> Variant:
	return character_obj(event_id) if event_id != 0 else null


func fn_get_character(a: Array, _b: Callable) -> Variant:
	var n := _n(a, 0)
	if n == -1:
		return character_obj(-1)
	return character_obj(event_id if n == 0 else n)


func fn_get_player(_a: Array, _b: Callable) -> Variant:
	return character_obj(-1)


func fn_get_event(a: Array, _b: Callable) -> Variant:
	return character_obj(_n(a, 0))


func fn_tsOn_q(a: Array, _b: Callable) -> Variant:
	return Game.temp_switch(world.map_id, event_id, _s(_arg(a, 0, "A")))


func fn_tsOff_q(a: Array, _b: Callable) -> Variant:
	return not Game.temp_switch(world.map_id, event_id, _s(_arg(a, 0, "A")))


func fn_isTempSwitchOn_q(a: Array, b: Callable) -> Variant:
	return fn_tsOn_q(a, b)


func fn_isTempSwitchOff_q(a: Array, b: Callable) -> Variant:
	return fn_tsOff_q(a, b)


## Essentials: rename_choice(number, text, condition = true) for the next "Show Choices"
func fn_rename_choice(a: Array, _b: Callable) -> Variant:
	if interpreter != null and Ruby.truthy(_arg(a, 2, true)) and _s(_arg(a, 1, "")) != "":
		interpreter.renamed_choices[_n(a, 0) - 1] = _s(a[1])
	return null


## Essentials: hide_choice(number, condition = true) for the next "Show Choices"
func fn_hide_choice(a: Array, _b: Callable) -> Variant:
	if interpreter != null:
		interpreter.hidden_choices[_n(a, 0) - 1] = Ruby.truthy(_arg(a, 1, true))
	return null


func fn_setTempSwitchOn(a: Array, _b: Callable) -> Variant:
	Game.set_temp_switch(world.map_id, event_id, _s(_arg(a, 0, "A")), true)
	return null


func fn_setTempSwitchOff(a: Array, _b: Callable) -> Variant:
	Game.set_temp_switch(world.map_id, event_id, _s(_arg(a, 0, "A")), false)
	return null


## Essentials: stores the current time for this event (and the given ones) and sets self switch A
func fn_pbSetEventTime(a: Array, _b: Callable) -> Variant:
	var ids := [event_id]
	for v in a:
		if v is int or v is float:
			ids.append(int(v))
	var now := int(Time.get_unix_time_from_system())
	for id in ids:
		if id <= 0:
			continue
		Game.set_self_switch(world.map_id, id, "A", true)
		Game.flags["ev:%d,%d" % [world.map_id, id]] = now
	return null


func fn_pbSmashThisEvent(_a: Array, _b: Callable) -> Variant:
	return _do(event_id, "erase")


func fn_pbNoticePlayer(a: Array, _b: Callable) -> Variant:
	await world.notice_player(_event_of(_arg(a, 0)))
	return null


## pbExclaim(event or [events] = this event): "!" above the characters
func fn_pbExclaim(a: Array, _b: Callable) -> Variant:
	var targets: Variant = _arg(a, 0)
	var list: Array = targets if targets is Array else [targets]
	for t in list:
		var c = _character(_event_of(t))
		if c != null:
			world.exclaim[c] = 20
	Game.audio.play_se({"name": "Exclaim"})
	await world.wait(20)
	return null


func fn_pbMapInterpreterRunning_q(_a: Array, _b: Callable) -> Variant:
	return world.interpreter.is_running()


func fn_pbMapInterpreterRunning(_a: Array, _b: Callable) -> Variant:
	return world.interpreter.is_running()


func fn_pbMapInterpreter(_a: Array, _b: Callable) -> Variant:
	return null


func fn_pbJumpToward(a: Array, _b: Callable) -> Variant:
	var p = world.player
	var n := _n(a, 0, 1)
	p.jump(world.DIR_DX[p.direction] * n, world.DIR_DY[p.direction] * n)
	return true


func fn_pbBridgeOn(a: Array, _b: Callable) -> Variant:
	Game.flags["bridge"] = _n(a, 0, 2)
	return null


func fn_pbBridgeOff(_a: Array, _b: Callable) -> Variant:
	Game.flags["bridge"] = 0
	return null


func fn_pbCaveEntrance(_a: Array, _b: Callable) -> Variant:
	return null


func fn_pbCaveExit(_a: Array, _b: Callable) -> Variant:
	return null


## pbIsWeekday(variable, *days): the weekday name goes into the variable (if > 0); true on one of the days (0 = Sunday)
func fn_pbIsWeekday(a: Array, _b: Callable) -> Variant:
	var today := int(Time.get_datetime_dict_from_system()["weekday"])
	if _n(a, 0) > 0:
		Game.set_variable(_n(a, 0), ["Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"][today])
	for i in range(1, a.size()):
		if (a[i] is int or a[i] is float) and int(a[i]) == today:
			return true
	return false


func fn_proc(_a: Array, b: Callable) -> Variant:
	return b


func fn_lambda(_a: Array, b: Callable) -> Variant:
	return b


# ---------------------------------------------------------------------------
# functions: screen, sound, time

func fn_pbToneChangeAll(a: Array, _b: Callable) -> Variant:
	world.screen.start_tone_all(world.screen.components(_tone(_arg(a, 0))), _n(a, 1) * 2)
	return null


## pbWait(n): seconds; a whole number above 10 is frames as in older versions of Essentials
func fn_pbWait(a: Array, _b: Callable) -> Variant:
	var v: Variant = _arg(a, 0, 0)
	var ticks := 0
	if v is int and int(v) > 10:
		ticks = int(v)
	elif v is int or v is float:
		ticks = roundi(float(v) * 40.0)
	await world.wait(ticks)
	return null


func _fade_out_in(b: Callable) -> Variant:
	for i in range(1, 9):
		world.screen.set_fade(i / 8.0)
		await world.ticked
	var v: Variant = null
	if b.is_valid():
		v = await b.call([])
	for i in range(7, -1, -1):
		world.screen.set_fade(i / 8.0)
		await world.ticked
	return v


func fn_pbFadeOutIn(_a: Array, b: Callable) -> Variant:
	return await _fade_out_in(b)


func fn_pbFadeOutInWithMusic(_a: Array, b: Callable) -> Variant:
	return await _fade_out_in(b)


func fn_pbSEPlay(a: Array, _b: Callable) -> Variant:
	Game.audio.play_se(_audio(a))
	return null


func fn_pbMEPlay(a: Array, _b: Callable) -> Variant:
	Game.audio.play_me(_audio(a))
	return null


func fn_pbBGMPlay(a: Array, _b: Callable) -> Variant:
	Game.audio.play_bgm(_audio(a))
	return null


func fn_pbBGMFade(a: Array, _b: Callable) -> Variant:
	var v: Variant = _arg(a, 0, 1.0)
	Game.audio.fade_bgm(float(v) if (v is int or v is float) else 1.0)
	return null


func fn_pbBGMStop(_a: Array, _b: Callable) -> Variant:
	Game.audio.stop_bgm()
	return null


func fn_pbPlayDecisionSE(_a: Array, _b: Callable) -> Variant:
	Game.system_se("decision_se")
	return null


func fn_pbPlayCancelSE(_a: Array, _b: Callable) -> Variant:
	Game.system_se("cancel_se")
	return null


func fn_pbPlayBuzzerSE(_a: Array, _b: Callable) -> Variant:
	Game.system_se("buzzer_se")
	return null


func fn_pbGetTimeNow(_a: Array, _b: Callable) -> Variant:
	var t := Time.get_datetime_dict_from_system()
	return _obj("Time", {}, {"hour": t["hour"], "min": t["minute"], "sec": t["second"], "day": t["day"], "mon": t["month"], "year": t["year"], "wday": t["weekday"]})


# ---------------------------------------------------------------------------
# functions: player, items, Pokémon

func fn_pbChangePlayer(a: Array, _b: Callable) -> Variant:
	Game.player_id = maxi(1, _n(a, 0, 1))
	world.player.apply_charset()
	return true


func _enter_text(a: Array) -> String:
	var label := _s(_arg(a, 0, ""))
	if label == "":
		label = TEXT["your_name"]
	var minimum := maxi(0, _n(a, 1))
	var maximum := _n(a, 2, 12)
	if maximum <= 0:
		maximum = 12
	var text := _s(_arg(a, 3, ""))
	for attempt in 20:
		text = await world.enter_text(label, text, maximum)
		if text.length() >= minimum:
			break
	return text


## pbTrainerName(name = nil): asks for the player's name
func fn_pbTrainerName(a: Array, _b: Callable) -> Variant:
	var given: Variant = _arg(a, 0)
	if given is String and given != "":
		Game.player_name = given
		return null
	var suggestion := Game.player_name
	if suggestion == "Player":
		suggestion = "Red" if Game.player_gender() == "Male" else "Leaf"
	var entered: String = await world.enter_text(TEXT["your_name"], suggestion, 10)
	Game.player_name = entered if entered != "" else suggestion
	return null


func fn_pbEnterText(a: Array, _b: Callable) -> Variant:
	return await _enter_text(a)


func fn_pbEnterPlayerName(a: Array, _b: Callable) -> Variant:
	return await _enter_text(a)


func fn_pbEnterNPCName(a: Array, _b: Callable) -> Variant:
	return await _enter_text(a)


func fn_pbEnterPokemonName(a: Array, _b: Callable) -> Variant:
	return await _enter_text(a)


func fn_pbEnterBoxName(a: Array, _b: Callable) -> Variant:
	return await _enter_text(a)


func fn_pbSetPokemonCenter(_a: Array, _b: Callable) -> Variant:
	Game.pokecenter = {"map": world.map_id, "x": world.player.x, "y": world.player.y, "dir": world.player.direction}
	return null


## pbTextEntry(help text, minimum, maximum, variable): the text goes into the variable
func fn_pbTextEntry(a: Array, _b: Callable) -> Variant:
	var text := await _enter_text([_arg(a, 0, ""), _n(a, 1), _n(a, 2, 12)])
	Game.set_variable(_n(a, 3), text)
	return null


func fn_pbGetStorageCreator(_a: Array, _b: Callable) -> Variant:
	return str(PBS.metadata_value("StorageCreator", "Bill"))


func fn_pbCanDoubleBattle_q(_a: Array, _b: Callable) -> Variant:
	return _party_objs(true).size() >= 2


func fn_pbCanTripleBattle_q(_a: Array, _b: Callable) -> Variant:
	return _party_objs(true).size() >= 3


## A berry tree that is ready: the berries go into the bag (planting is a later stage).
func fn_pbPickBerry(a: Array, b: Callable) -> Variant:
	return await fn_pbItemBall(a, b)


## pbAddForeignPokemon(species, level, owner name, nickname, owner gender)
func fn_pbAddForeignPokemon(a: Array, _b: Callable) -> Variant:
	if Game.party.size() >= 6:
		return false
	var p := _new_pokemon(_arg(a, 0), _n(a, 1, 5))
	if _arg(a, 2) != null:
		p["ot"] = _s(a[2])
	if _arg(a, 3) != null and _s(a[3]) != "":
		p["name"] = _s(a[3])
	Game.register_owned(str(p.get("species", "")))
	Game.party.append(p)
	await _say("\\me[Pkmn get]" + (TEXT["received_pokemon"] % str(p.get("name", ""))))
	return true


func fn_pbReceiveItem(a: Array, _b: Callable) -> Variant:
	var quantity := _n(a, 1, 1)
	Game.add_item(Ruby.sym_name(_arg(a, 0)), quantity)
	var n := _item_name(_arg(a, 0), quantity)
	await _say("\\me[Item get]" + ((TEXT["received_items"] % [quantity, n]) if quantity > 1 else (TEXT["received_item"] % n)))
	return true


func fn_pbItemBall(a: Array, _b: Callable) -> Variant:
	var quantity := _n(a, 1, 1)
	Game.add_item(Ruby.sym_name(_arg(a, 0)), quantity)
	await _say("\\me[Item get]" + (TEXT["found_item"] % _item_name(_arg(a, 0), quantity)))
	return true


func _add_pokemon(a: Array, silent: bool) -> bool:
	var p := _new_pokemon(_arg(a, 0), _n(a, 1, 5))
	Game.register_owned(str(p.get("species", "")))
	if not silent:
		await _say("\\me[Pkmn get]" + (TEXT["received_pokemon"] % str(p.get("name", ""))))
	if not Game.add_pokemon(p) and not silent:
		await _say(TEXT["party_full"] % str(p.get("name", "")))
	return true


func fn_pbAddPokemon(a: Array, _b: Callable) -> Variant:
	return await _add_pokemon(a, false)


func fn_pbAddToParty(a: Array, _b: Callable) -> Variant:
	return await _add_pokemon(a, false)


func fn_pbAddPokemonSilent(a: Array, _b: Callable) -> Variant:
	return await _add_pokemon(a, true)


func fn_pbHasEligible_q(_a: Array, _b: Callable) -> Variant:
	return _first_able_index() >= 0


## pbChoosePokemon(variable, name variable[, proc { |pkmn| ... }]): the party screen; the
## index goes into the variable (-1 when cancelled), the name into the name variable.
## Only Pokémon for which can_choose gives true can be taken.
func _choose_pokemon(a: Array, can_choose: Callable) -> Variant:
	var allowed: Array = []
	for p in Game.party:
		var ok := true
		if p is Dictionary and can_choose.is_valid():
			ok = Ruby.truthy(await can_choose.call(p))
		allowed.append(ok)
	var index := allowed.find(true)
	var party: GDScript = world.part("party")
	if party != null and not Game.party.is_empty():
		var opts := {"choose": true, "help": TEXT["choose_pokemon"]}
		if can_choose.is_valid():
			opts["eligible"] = func(p: Dictionary) -> bool:
				var at := Game.party.find(p)
				return at >= 0 and allowed[at]
			opts["annotate"] = func(p: Dictionary) -> String:
				var at := Game.party.find(p)
				return TEXT["able"] if at >= 0 and allowed[at] else TEXT["not_able"]
		var chosen: Variant = await party.new(world, opts).open()
		index = int(chosen) if chosen is int else -1
	Game.set_variable(_n(a, 0), index)
	if _n(a, 1) > 0:
		Game.set_variable(_n(a, 1), Pkmn.display_name(Game.party[index]) if index >= 0 and index < Game.party.size() else "")
	return null


func fn_pbChoosePokemon(a: Array, _b: Callable) -> Variant:
	var given: Variant = _arg(a, 2)
	if given is Callable and (given as Callable).is_valid():
		var proc: Callable = given
		return await _choose_pokemon(a, func(p: Dictionary) -> Variant: return await proc.call([pokemon_obj(p)]))
	return await _choose_pokemon(a, Callable())


func fn_pbChooseNonEggPokemon(a: Array, _b: Callable) -> Variant:
	return await _choose_pokemon(a, func(p: Dictionary) -> Variant: return not bool(p.get("egg", false)))


func fn_pbChooseAblePokemon(a: Array, _b: Callable) -> Variant:
	return await _choose_pokemon(a, func(p: Dictionary) -> Variant: return Pkmn.able(p))


func fn_pbFirstAblePokemon(a: Array, _b: Callable) -> Variant:
	var i := _first_able_index()
	if _n(a, 0) > 0:
		Game.set_variable(_n(a, 0), i)
	return pokemon_obj(Game.party[i]) if i >= 0 else null


func fn_pbGetPokemon(a: Array, _b: Callable) -> Variant:
	if Game.party.is_empty():
		return null
	var i := Game.variable_int(_n(a, 0, 1))
	return pokemon_obj(Game.party[i] if i >= 0 and i < Game.party.size() else Game.party[0])


func fn_pbHealAll(_a: Array, _b: Callable) -> Variant:
	Game.heal_party()
	return null


func fn_pbBoxesFull_q(_a: Array, _b: Callable) -> Variant:
	return false


func fn_pbPokerus_q(_a: Array, _b: Callable) -> Variant:
	return false


# ---------------------------------------------------------------------------
# functions: trainers and battles (battles.gd)

## setBattleRule("canLose") ...: rules for the next battle, used up by it (Game.battle_rules).
func fn_setBattleRule(a: Array, _b: Callable) -> Variant:
	var rule := _s(_arg(a, 0, "")).to_lower()
	match rule:
		"canlose":
			Game.battle_rules["can_lose"] = true
		"cannotlose":
			Game.battle_rules["can_lose"] = false
		"cannotrun", "disablepokeballs":
			Game.battle_rules["can_run"] = false
		"canrun":
			Game.battle_rules["can_run"] = true
		"backdrop", "battleback":
			Game.battle_rules["backdrop"] = _s(_arg(a, 1, ""))
		"double", "2v2":
			Game.battle_rules["double"] = true
		"single", "1v1":
			Game.battle_rules["double"] = false
		"outcomevar", "outcome":
			Game.battle_rules["outcome_var"] = _n(a, 1, 1)
		"nopartner", "noexp", "nomoney", "weather", "terrain", "environment", "base", "switchstyle", "setstyle", "anims", "noanims":
			pass
		_:
			Game.unsupported("setBattleRule(\"%s\")" % rule)
	return null


func fn_pbTrainerIntro(a: Array, _b: Callable) -> Variant:
	var bgm := str(PBS.trainer_type(Ruby.sym_name(_arg(a, 0))).get("IntroBGM", ""))
	if bgm != "":
		Game.audio.play_bgm({"name": bgm})
	return true


func fn_pbTrainerEnd(_a: Array, _b: Callable) -> Variant:
	var m = world.current_map()
	if m != null and bool(m.data.get("autoplay_bgm", false)):
		Game.audio.play_bgm(m.data.get("bgm"))
	return null


func fn_pbRecordLastBattle(_a: Array, _b: Callable) -> Variant:
	return null


func fn_pbPlayLastBattle(_a: Array, _b: Callable) -> Variant:
	return null


func fn_pbItemIconFile(_a: Array, _b: Callable) -> Variant:
	return null


func fn_pbStartOver(_a: Array, _b: Callable) -> Variant:
	world.to_title()
	return null


# ---------------------------------------------------------------------------
# functions: the screens of the menus (party.gd, bag.gd, pokedex.gd, field_items.gd)

func _open_part(part_name: String, what: String) -> Variant:
	var script: GDScript = world.part(part_name)
	if script == null:
		await _not_yet(what)
		return null
	return await script.new(world).open()


func fn_pbPokemonScreen(_a: Array, _b: Callable) -> Variant:
	if not Game.party.is_empty():
		await _open_part("party", "The party screen")
	return null


func fn_pbPokedex(_a: Array, _b: Callable) -> Variant:
	await _open_part("pokedex", "The Pokédex")
	return null


## pbChooseItem(variable): the bag to pick an item from. The variable gets the item
## (:NONE if none was picked).
func fn_pbChooseItem(a: Array, _b: Callable) -> Variant:
	var bag: GDScript = world.part("bag")
	var item := ""
	if bag != null:
		item = str(await bag.new(world, {"choose": true}).open())
	else:
		Game.unsupported("pbChooseItem: the bag (yarxp/bag.gd) is missing")
	if _n(a, 0) > 0:
		Game.set_variable(_n(a, 0), StringName(item if item != "" else "NONE"))
	return StringName(item) if item != "" else null


## pbChooseMove(pokemon, variable, name variable): a move of the Pokémon; the variable
## gets its position (-1 if none was picked).
func fn_pbChooseMove(a: Array, _b: Callable) -> Variant:
	var obj: Variant = _arg(a, 0)
	if not (obj is Ruby.Obj and (obj as Ruby.Obj).ruby_name == "Pokemon"):
		return null
	var items: Array = []
	for id in Pkmn.move_ids((obj as Ruby.Obj).data):
		items.append(Pkmn.move_name(str(id)))
	var count := items.size()
	items.append(TEXT["cancel"])
	var r: Variant = await world.message.show(TEXT["which_move"], {"items": items, "cancel": items.size()})
	var index := int(r) if r is int and int(r) >= 0 and int(r) < count else -1
	if _n(a, 1) > 0:
		Game.set_variable(_n(a, 1), index)
	if _n(a, 2) > 0:
		Game.set_variable(_n(a, 2), str(items[index]) if index >= 0 else "")
	Game.need_refresh = true
	return null


## pbMoveTutorChoose(:MOVE[, [species that can learn it]]): the party to teach a move
## to. Returns whether a Pokémon learned it.
func fn_pbMoveTutorChoose(a: Array, _b: Callable) -> Variant:
	var move := Ruby.sym_name(_arg(a, 0))
	var party: GDScript = world.part("party")
	var field_items: GDScript = world.part("field_items")
	if party == null or field_items == null:
		await _not_yet("The move tutor")
		return false
	var listed: Array = []
	for species in Pkmn.as_list(_arg(a, 1)):
		listed.append(Ruby.sym_name(species))
	var can_learn := func(p: Dictionary) -> bool:
		if bool(p.get("egg", false)):
			return false
		return listed.has(str(p.get("species", ""))) or Pkmn.compatible_with_move(p, move)
	var taught := [false]
	while not Game.party.is_empty():
		var opts := {
			"choose": true,
			"help": TEXT["teach_which"],
			"annotate": func(p: Dictionary) -> String:
				if Pkmn.knows_move(p, move) and not bool(p.get("egg", false)):
					return TEXT["learned_mark"]
				return TEXT["able"] if can_learn.call(p) else TEXT["not_able"],
			"eligible": func(p: Dictionary) -> bool: return can_learn.call(p) and not Pkmn.knows_move(p, move),
			"action": func(p: Dictionary) -> void: taught[0] = await field_items.learn_move(world, p, move),
		}
		var chosen: Variant = await party.new(world, opts).open()
		if taught[0] or not (chosen is int) or int(chosen) < 0:
			break
	return taught[0]


# ---------------------------------------------------------------------------
# functions of later stages: they tell the player and return what keeps events going

## pbPokemonMart([:POTION, :POKEBALL, ...][, "speech"]): the shop (mart.gd)
func fn_pbPokemonMart(a: Array, _b: Callable) -> Variant:
	var mart: GDScript = world.part("mart")
	if mart == null:
		await _not_yet("The Poké Mart")
		return null
	var stock: Array = []
	for item in Pkmn.as_list(_arg(a, 0)):
		stock.append(Ruby.sym_name(item))
	var speech: Variant = _arg(a, 1)
	await mart.pokemon_mart(world, stock, str(speech) if speech is String else "")
	return null


## The PC in a Pokémon Center: the Pokémon storage (pc.gd)
func fn_pbPokeCenterPC(_a: Array, _b: Callable) -> Variant:
	var pc: GDScript = world.part("pc")
	if pc != null:
		await pc.pokecenter_pc(world)
		return null
	await _not_yet("The PC")
	return null


## The player's own PC at home: the item storage, which is empty in this engine.
func fn_pbTrainerPC(_a: Array, _b: Callable) -> Variant:
	await _say(TEXT["pc_boot"])
	await _say(TEXT["pc_no_items"])
	return null


## The save screen of Essentials is a later stage: asks and saves (see Game.save_game).
func fn_pbSaveScreen(_a: Array, _b: Callable) -> Variant:
	if not await _confirm(TEXT["save_question"]):
		return false
	if not Game.save_game():
		await _say(world.TEXT["not_saved"])
		return false
	Game.audio.play_jingle("GUI save game")
	await _say(world.TEXT["saved"])
	return true


func fn_pbShowMap(_a: Array, _b: Callable) -> Variant:
	await _not_yet("The town map")
	return null


func _field_move(what: String) -> Variant:
	Game.unsupported("field move " + what)
	return false


func fn_pbCut(_a: Array, _b: Callable) -> Variant:
	return _field_move("Cut")


func fn_pbRockSmash(_a: Array, _b: Callable) -> Variant:
	return _field_move("Rock Smash")


func fn_pbRockSmashRandomEncounter(_a: Array, _b: Callable) -> Variant:
	return null


func fn_pbHeadbutt(_a: Array, _b: Callable) -> Variant:
	return _field_move("Headbutt")


func fn_pbStrength(_a: Array, _b: Callable) -> Variant:
	return _field_move("Strength")


func fn_pbPushThisBoulder(_a: Array, _b: Callable) -> Variant:
	return _field_move("Strength")


func fn_pbPushThisEvent(_a: Array, _b: Callable) -> Variant:
	return _field_move("Strength")


func fn_pbSurf(_a: Array, _b: Callable) -> Variant:
	return _field_move("Surf")


func fn_pbDive(_a: Array, _b: Callable) -> Variant:
	return _field_move("Dive")


func fn_pbSurfacing(_a: Array, _b: Callable) -> Variant:
	return _field_move("Dive")


func fn_pbWaterfall(_a: Array, _b: Callable) -> Variant:
	return _field_move("Waterfall")


func fn_pbFishing(_a: Array, _b: Callable) -> Variant:
	return _field_move("fishing")


func fn_pbHiddenMoveAnimation(_a: Array, _b: Callable) -> Variant:
	return false
