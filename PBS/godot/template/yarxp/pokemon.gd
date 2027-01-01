extends RefCounted
## Pokémon as plain data, and the rules of Essentials that work on them: stats, Exp.,
## moves, evolutions, type effectiveness, healing items. Written by YaRXP.
##   const Pkmn := preload("res://yarxp/pokemon.gd")
##   var p := Pkmn.create("PIKACHU", 5)
##   Pkmn.stat(p, Pkmn.SPEED)
##
## A Pokémon is a Dictionary that a save game can hold:
##   species        id of PBS/pokemon.txt, e.g. "PIKACHU"
##   form           0 or the form of pokemon_forms.txt
##   name           nickname, or the name of the species
##   level, exp
##   iv, ev         { HP, ATTACK, DEFENSE, SPECIAL_ATTACK, SPECIAL_DEFENSE, SPEED: number }
##   nature         "HARDY", "LONELY", ...
##   ability_index  0 or 1: Abilities of the species, 2 and more: HiddenAbilities
##   gender         0 male, 1 female, 2 none
##   shiny, egg
##   hp             0 = fainted
##   status         "NONE", "SLEEP", "POISON", "BURN", "PARALYSIS", "FROZEN"
##   status_count   turns left to sleep; above 0 with POISON: badly poisoned
##   moves          [{ id, pp, total_pp }], at most 4
##   item           id of the held item or null
##   ball, happiness, ot (name of the original trainer), obtained_level

## The order of BaseStats in PBS/pokemon.txt.
const STATS := ["HP", "ATTACK", "DEFENSE", "SPEED", "SPECIAL_ATTACK", "SPECIAL_DEFENSE"]
const HP := 0
const ATTACK := 1
const DEFENSE := 2
const SPEED := 3
const SPECIAL_ATTACK := 4
const SPECIAL_DEFENSE := 5
const STAT_NAMES := ["HP", "Attack", "Defense", "Speed", "Sp. Atk", "Sp. Def"]

const NATURES := [
	"HARDY", "LONELY", "BRAVE", "ADAMANT", "NAUGHTY", "BOLD", "DOCILE", "RELAXED", "IMPISH", "LAX",
	"TIMID", "HASTY", "SERIOUS", "JOLLY", "NAIVE", "MODEST", "MILD", "QUIET", "BASHFUL", "RASH",
	"CALM", "GENTLE", "SASSY", "CAREFUL", "QUIRKY",
]
## The nature table goes over Attack, Defense, Speed, Sp. Atk, Sp. Def: the row is raised, the column lowered.
const NATURE_ORDER := [ATTACK, DEFENSE, SPEED, SPECIAL_ATTACK, SPECIAL_DEFENSE]

## GenderRatio of PBS/pokemon.txt -> chance in percent to be female. Others have no gender.
const FEMALE_CHANCE := {
	"AlwaysMale": 0.0, "FemaleOneEighth": 12.5, "Female25Percent": 25.0, "Female50Percent": 50.0,
	"Female75Percent": 75.0, "FemaleSevenEighths": 87.5, "AlwaysFemale": 100.0,
}

const STATUS_NAMES := {"SLEEP": "SLP", "POISON": "PSN", "BURN": "BRN", "PARALYSIS": "PAR", "FROZEN": "FRZ"}


## A PBS value as a list: a single value becomes a list with one element, nothing an empty list.
static func as_list(v: Variant) -> Array:
	if v == null:
		return []
	return v if v is Array else [v]


# ---------------------------------------------------------------------------
# names and data

static func species_data(p: Dictionary) -> Dictionary:
	return PBS.species(str(p.get("species", "")), int(p.get("form", 0)))


static func species_name(species: String) -> String:
	return PBS.species_name(species)


## The nickname, or the name of the species.
static func display_name(p: Dictionary) -> String:
	var n := str(p.get("name", ""))
	return n if n != "" else PBS.species_name(str(p.get("species", "")))


static func move_name(id: String) -> String:
	return str(PBS.move(id).get("Name", id))


static func item_name(id: String, quantity: int = 1) -> String:
	var it: Dictionary = PBS.item(id)
	if quantity > 1:
		return str(it.get("NamePlural", it.get("Name", id)))
	return str(it.get("Name", id))


static func ability_name(id: String) -> String:
	return str(PBS.ability(id).get("Name", id))


## Id of the held item, "" if it holds none.
static func held_item(p: Dictionary) -> String:
	var item: Variant = p.get("item")
	return str(item) if item != null else ""


static func types(p: Dictionary) -> Array:
	return as_list(species_data(p).get("Types"))


## Id of the ability, "" if the species has none.
static func ability(p: Dictionary) -> String:
	var sp := species_data(p)
	var normal := as_list(sp.get("Abilities"))
	var hidden := as_list(sp.get("HiddenAbilities"))
	var i := int(p.get("ability_index", 0))
	if i >= 2 and i - 2 < hidden.size():
		return str(hidden[i - 2])
	if i < normal.size():
		return str(normal[i])
	return str(normal[0]) if not normal.is_empty() else ""


# ---------------------------------------------------------------------------
# stats

## Multiplier of a nature for a stat (index as in STATS, HP excluded).
static func nature_factor(nature: String, stat_index: int) -> float:
	var n := maxi(0, NATURES.find(nature))
	var up: int = NATURE_ORDER[n / 5]
	var down: int = NATURE_ORDER[n % 5]
	if up == down:
		return 1.0
	if stat_index == up:
		return 1.1
	if stat_index == down:
		return 0.9
	return 1.0


## A stat by its index in STATS (HP = 0 is the largest number of hit points).
static func stat(p: Dictionary, i: int) -> int:
	var base_stats := as_list(species_data(p).get("BaseStats"))
	var base := int(base_stats[i]) if i < base_stats.size() else 50
	var key: String = STATS[i]
	var iv := int((p.get("iv", {}) as Dictionary).get(key, 0))
	var ev := int((p.get("ev", {}) as Dictionary).get(key, 0))
	var level := int(p.get("level", 1))
	@warning_ignore("integer_division")
	var core := (2 * base + iv + ev / 4) * level / 100
	if i == HP:
		if base == 1:
			return 1  # Shedinja
		return core + level + 10
	return int(floor((core + 5) * nature_factor(str(p.get("nature", "HARDY")), i)))


static func total_hp(p: Dictionary) -> int:
	return stat(p, HP)


## All six stats in the order of STATS.
static func stats(p: Dictionary) -> Array:
	var out: Array = []
	for i in 6:
		out.append(stat(p, i))
	return out


static func fainted(p: Dictionary) -> bool:
	return int(p.get("hp", 0)) <= 0


## Can it fight? Not an egg and not fainted.
static func able(p: Dictionary) -> bool:
	return not bool(p.get("egg", false)) and int(p.get("hp", 0)) > 0


## Index of the first Pokémon of a party that can fight, -1 if none.
static func first_able(party: Array) -> int:
	for i in party.size():
		if party[i] is Dictionary and able(party[i]):
			return i
	return -1


# ---------------------------------------------------------------------------
# Exp.

static func growth_rate(p: Dictionary) -> String:
	return str(species_data(p).get("GrowthRate", "Medium"))


## Exp. a Pokémon has when it reaches a level.
static func exp_for_level(rate: String, level: int) -> int:
	if level <= 1:
		return 0
	var n := float(level)
	var n3 := n * n * n
	match rate:
		"Fast":
			return int(floor(4.0 * n3 / 5.0))
		"Slow":
			return int(floor(5.0 * n3 / 4.0))
		"Parabolic", "MediumSlow":
			return maxi(0, int(floor(6.0 * n3 / 5.0 - 15.0 * n * n + 100.0 * n - 140.0)))
		"Erratic":
			if level <= 50:
				return int(floor(n3 * (100.0 - n) / 50.0))
			if level <= 68:
				return int(floor(n3 * (150.0 - n) / 100.0))
			if level <= 98:
				return int(floor(n3 * floor((1911.0 - 10.0 * n) / 3.0) / 500.0))
			return int(floor(n3 * (160.0 - n) / 100.0))
		"Fluctuating":
			if level <= 15:
				return int(floor(n3 * (floor((n + 1.0) / 3.0) + 24.0) / 50.0))
			if level <= 36:
				return int(floor(n3 * (n + 14.0) / 50.0))
			return int(floor(n3 * (floor(n / 2.0) + 32.0) / 50.0))
	return int(n3)  # Medium, MediumFast


## { start, next }: the Exp. at the start of the current level and of the next one.
static func exp_to_next(p: Dictionary) -> Dictionary:
	var rate := growth_rate(p)
	var level := int(p.get("level", 1))
	return {"start": exp_for_level(rate, level), "next": exp_for_level(rate, level + 1)}


## Sets the level; the missing hit points stay the same. Exp. become those of the level.
static func set_level(p: Dictionary, level: int) -> void:
	var missing := total_hp(p) - int(p.get("hp", 0))
	p["level"] = clampi(level, 1, 100)
	p["exp"] = exp_for_level(growth_rate(p), int(p["level"]))
	if int(p.get("hp", 0)) > 0:
		p["hp"] = maxi(1, total_hp(p) - missing)


# ---------------------------------------------------------------------------
# moves

static func make_move(id: String) -> Dictionary:
	var pp := int(PBS.move(id).get("TotalPP", 5))
	return {"id": id, "pp": pp, "total_pp": pp}


## The last four moves a species knows at a level.
static func default_moves(species: String, level: int, form: int = 0) -> Array:
	var learned: Array = []
	for m in PBS.level_up_moves(species, form):
		if m is Array and m.size() >= 2 and int(m[0]) <= level and not learned.has(str(m[1])):
			learned.append(str(m[1]))
	var out: Array = []
	for id in learned.slice(maxi(0, learned.size() - 4)):
		out.append(make_move(id))
	return out


## Ids of the moves a Pokémon knows.
static func move_ids(p: Dictionary) -> Array:
	var out: Array = []
	for m in p.get("moves", []):
		out.append(str(m.get("id", "")) if m is Dictionary else str(m))
	return out


static func knows_move(p: Dictionary, id: String) -> bool:
	return move_ids(p).has(id)


## Learns a move: in a free slot, or in place of the move at index slot. Returns false if
## it knows the move already, or if all four slots are taken and no slot is given.
static func learn_move(p: Dictionary, id: String, slot: int = -1) -> bool:
	if knows_move(p, id):
		return false
	var moves: Array = p.get("moves", [])
	if slot >= 0 and slot < moves.size():
		moves[slot] = make_move(id)
	elif moves.size() < 4:
		moves.append(make_move(id))
	else:
		return false
	p["moves"] = moves
	return true


## Moves the species learns when it reaches a level.
static func moves_learned_at(p: Dictionary, level: int) -> Array:
	var out: Array = []
	for m in PBS.level_up_moves(str(p.get("species", "")), int(p.get("form", 0))):
		if m is Array and m.size() >= 2 and int(m[0]) == level:
			out.append(str(m[1]))
	return out


## Can the species learn the move from a TM or a tutor?
static func compatible_with_move(p: Dictionary, id: String) -> bool:
	var sp := species_data(p)
	if as_list(sp.get("TutorMoves")).has(id) or as_list(sp.get("EggMoves")).has(id):
		return true
	for m in PBS.level_up_moves(str(p.get("species", "")), int(p.get("form", 0))):
		if m is Array and m.size() >= 2 and str(m[1]) == id:
			return true
	return false


# ---------------------------------------------------------------------------
# types

## Type effectiveness: 1 normal, 2 or 4 super effective, 0.5 or 0.25 not very effective, 0 no effect.
static func effectiveness(move_type: String, defender_types: Array) -> float:
	var m := 1.0
	for t in defender_types:
		var d: Dictionary = PBS.pokemon_type(str(t))
		if d.is_empty():
			continue
		if as_list(d.get("Immunities")).has(move_type):
			return 0.0
		if as_list(d.get("Weaknesses")).has(move_type):
			m *= 2.0
		elif as_list(d.get("Resistances")).has(move_type):
			m *= 0.5
	return m


# ---------------------------------------------------------------------------
# new Pokémon

## A new Pokémon. opts (all optional): name, ot, moves (ids), ivs (one number or six in the
## order of STATS), nature, ability_index, gender ("male", "female" or 0 / 1 / 2), shiny,
## item, ball, form.
static func create(species: String, level: int, opts: Dictionary = {}) -> Dictionary:
	var form := int(opts.get("form", 0))
	var sp: Dictionary = PBS.species(species, form)
	level = clampi(level, 1, 100)

	var gender := 2
	var ratio := str(sp.get("GenderRatio", "Female50Percent"))
	if FEMALE_CHANCE.has(ratio):
		gender = 1 if randf() * 100.0 < float(FEMALE_CHANCE[ratio]) else 0
		var wanted: Variant = opts.get("gender")
		if wanted is int or wanted is float:
			gender = clampi(int(wanted), 0, 1)
		elif wanted != null and str(wanted).to_lower().begins_with("f"):
			gender = 1
		elif wanted != null and str(wanted).to_lower().begins_with("m"):
			gender = 0

	var iv := {}
	var ev := {}
	var given := as_list(opts.get("ivs"))
	for i in 6:
		var key: String = STATS[i]
		ev[key] = 0
		if given.is_empty():
			iv[key] = randi() % 32
		else:
			iv[key] = clampi(int(given[i] if i < given.size() else given[0]), 0, 31)

	var moves: Array = []
	for id in as_list(opts.get("moves")).slice(0, 4):
		moves.append(make_move(str(id)))
	if moves.is_empty():
		moves = default_moves(species, level, form)

	var p := {
		"species": species, "form": form, "name": str(opts.get("name", PBS.species_name(species))),
		"level": level, "exp": exp_for_level(str(sp.get("GrowthRate", "Medium")), level),
		"iv": iv, "ev": ev,
		"nature": str(opts.get("nature", NATURES[randi() % NATURES.size()])),
		"ability_index": int(opts.get("ability_index", randi() % maxi(1, as_list(sp.get("Abilities")).size()))),
		"gender": gender, "shiny": bool(opts.get("shiny", randi() % 4096 == 0)), "egg": false,
		"hp": 1, "status": "NONE", "status_count": 0,
		"moves": moves, "item": opts.get("item"), "ball": str(opts.get("ball", "POKEBALL")),
		"happiness": int(sp.get("Happiness", 70)), "ot": str(opts.get("ot", "")), "obtained_level": level,
		"ribbons": [], "beauty": 0, "cool": 0, "cute": 0, "smart": 0, "tough": 0, "sheen": 0,
	}
	p["hp"] = total_hp(p)
	return p


## A Pokémon of a trainer of PBS/trainers.txt: { species, level, Moves, AbilityIndex, Item,
## Gender, IV, Shiny, Name, Nature, Ball }.
static func create_for_trainer(tp: Dictionary, trainer_name: String) -> Dictionary:
	var opts := {"ot": trainer_name}
	for pair in [["Moves", "moves"], ["AbilityIndex", "ability_index"], ["Item", "item"], ["Gender", "gender"],
			["IV", "ivs"], ["Name", "name"], ["Nature", "nature"], ["Ball", "ball"]]:
		if tp.has(pair[0]):
			opts[pair[1]] = tp[pair[0]]
	opts["shiny"] = tp.get("Shiny", false) == true
	if not tp.has("AbilityIndex"):
		opts["ability_index"] = 0
	return create(str(tp.get("species", "")), int(tp.get("level", 5)), opts)


## Fills in what a Pokémon of an older save game or of a script lacks. Returns p.
static func normalize(p: Dictionary) -> Dictionary:
	var species := str(p.get("species", ""))
	var fresh := create(species, int(p.get("level", 1)), {"form": int(p.get("form", 0))})
	var was_fainted: bool = p.get("fainted", false) == true
	p.erase("fainted")
	for key in fresh:
		if not p.has(key):
			p[key] = fresh[key]
	for key in ["iv", "ev"]:
		if not (p[key] is Dictionary):
			p[key] = fresh[key]
		for stat_key in STATS:
			if not (p[key] as Dictionary).has(stat_key):
				p[key][stat_key] = fresh[key][stat_key]
	var moves: Array = []
	for m in as_list(p.get("moves")):
		if m is Dictionary and m.has("id"):
			var total := int(m.get("total_pp", PBS.move(str(m["id"])).get("TotalPP", 5)))
			moves.append({"id": str(m["id"]), "pp": int(m.get("pp", total)), "total_pp": total})
		elif m is String or m is StringName:
			moves.append(make_move(str(m)))
	p["moves"] = moves.slice(0, 4)
	if was_fainted:
		p["hp"] = 0
	p["hp"] = clampi(int(p["hp"]), 0, total_hp(p))
	return p


## Full hit points, no status problem, all PP.
static func heal(p: Dictionary) -> void:
	p["hp"] = total_hp(p)
	p["status"] = "NONE"
	p["status_count"] = 0
	for m in p.get("moves", []):
		if m is Dictionary:
			m["pp"] = int(m.get("total_pp", m.get("pp", 0)))


# ---------------------------------------------------------------------------
# evolution

static func _is_day() -> bool:
	var hour := int(Time.get_time_dict_from_system()["hour"])
	return hour >= 6 and hour < 20


## The species a Pokémon evolves into now by its level or happiness, "" if none.
static func level_evolution(p: Dictionary) -> String:
	var level := int(p.get("level", 1))
	for e in PBS.evolutions(str(p.get("species", "")), int(p.get("form", 0))):
		if not (e is Array) or e.size() < 2:
			continue
		var to := str(e[0])
		var needed := int(e[2]) if e.size() > 2 and (e[2] is int or e[2] is float) else 0
		match str(e[1]):
			"Level":
				if level >= needed:
					return to
			"LevelMale":
				if level >= needed and int(p.get("gender", 2)) == 0:
					return to
			"LevelFemale":
				if level >= needed and int(p.get("gender", 2)) == 1:
					return to
			"LevelDay":
				if level >= needed and _is_day():
					return to
			"LevelNight":
				if level >= needed and not _is_day():
					return to
			"Happiness":
				if int(p.get("happiness", 0)) >= 220:
					return to
			"AttackGreater":
				if level >= needed and stat(p, ATTACK) > stat(p, DEFENSE):
					return to
			"DefenseGreater":
				if level >= needed and stat(p, ATTACK) < stat(p, DEFENSE):
					return to
			"AtkDefEqual":
				if level >= needed and stat(p, ATTACK) == stat(p, DEFENSE):
					return to
	return ""


## The species a Pokémon evolves into when an item (a stone) is used on it, "" if none.
static func item_evolution(p: Dictionary, item: String) -> String:
	for e in PBS.evolutions(str(p.get("species", "")), int(p.get("form", 0))):
		if e is Array and e.size() > 2 and str(e[2]) == item and str(e[1]).begins_with("Item"):
			var method := str(e[1])
			if method == "ItemMale" and int(p.get("gender", 2)) != 0:
				continue
			if method == "ItemFemale" and int(p.get("gender", 2)) != 1:
				continue
			return str(e[0])
	return ""


## Changes the species; the missing hit points stay the same. A name that was the name of
## the old species becomes the name of the new one.
static func evolve(p: Dictionary, species: String) -> void:
	var missing := total_hp(p) - int(p.get("hp", 0))
	if str(p.get("name", "")) == PBS.species_name(str(p.get("species", ""))):
		p["name"] = PBS.species_name(species)
	p["species"] = species
	p["form"] = 0
	if int(p.get("hp", 0)) > 0:
		p["hp"] = maxi(1, total_hp(p) - missing)


# ---------------------------------------------------------------------------
# items. In Essentials their effects are Ruby scripts, not part of PBS/items.txt;
# these are the ones of Essentials v21.

## item -> { hp: points or "full" / "half" / "quarter", cure: [status or "ALL" or "CONFUSION"], revive: "half" / "full" }
const HEAL_ITEMS := {
	"POTION": {"hp": 20}, "SUPERPOTION": {"hp": 60}, "HYPERPOTION": {"hp": 120}, "MAXPOTION": {"hp": "full"},
	"FULLRESTORE": {"hp": "full", "cure": ["ALL", "CONFUSION"]},
	"FRESHWATER": {"hp": 30}, "SODAPOP": {"hp": 50}, "LEMONADE": {"hp": 70}, "MOOMOOMILK": {"hp": 100},
	"ENERGYPOWDER": {"hp": 60}, "ENERGYROOT": {"hp": 120}, "BERRYJUICE": {"hp": 20},
	"ORANBERRY": {"hp": 10}, "SITRUSBERRY": {"hp": "quarter"},
	"ANTIDOTE": {"cure": ["POISON"]}, "PECHABERRY": {"cure": ["POISON"]},
	"PARALYZEHEAL": {"cure": ["PARALYSIS"]}, "CHERIBERRY": {"cure": ["PARALYSIS"]},
	"AWAKENING": {"cure": ["SLEEP"]}, "CHESTOBERRY": {"cure": ["SLEEP"]},
	"BURNHEAL": {"cure": ["BURN"]}, "RAWSTBERRY": {"cure": ["BURN"]},
	"ICEHEAL": {"cure": ["FROZEN"]}, "ASPEARBERRY": {"cure": ["FROZEN"]},
	"FULLHEAL": {"cure": ["ALL", "CONFUSION"]}, "LUMBERRY": {"cure": ["ALL", "CONFUSION"]}, "LAVACOOKIE": {"cure": ["ALL"]},
	"OLDGATEAU": {"cure": ["ALL"]}, "CASTELIACONE": {"cure": ["ALL"]}, "HEALPOWDER": {"cure": ["ALL"]}, "BIGMALASADA": {"cure": ["ALL"]},
	"REVIVE": {"revive": "half"}, "MAXREVIVE": {"revive": "full"}, "REVIVALHERB": {"revive": "full"},
}

## Catch rate multiplier of the Poké Balls.
const BALL_MODIFIERS := {
	"POKEBALL": 1.0, "GREATBALL": 1.5, "ULTRABALL": 2.0, "MASTERBALL": 255.0, "PREMIERBALL": 1.0, "SAFARIBALL": 1.5,
	"LUXURYBALL": 1.0, "HEALBALL": 1.0, "CHERISHBALL": 1.0, "FRIENDBALL": 1.0, "LEVELBALL": 1.0, "LUREBALL": 1.0, "HEAVYBALL": 1.0,
	"LOVEBALL": 1.0, "FASTBALL": 1.0, "MOONBALL": 1.0, "SPORTBALL": 1.5, "NETBALL": 1.0, "DIVEBALL": 1.0, "NESTBALL": 1.0,
	"REPEATBALL": 1.0, "TIMERBALL": 1.0, "DUSKBALL": 1.0, "QUICKBALL": 1.0, "DREAMBALL": 1.0, "BEASTBALL": 0.1, "PARKBALL": 255.0,
}


static func item_flags(item: String) -> Array:
	return as_list(PBS.item(item).get("Flags"))


static func is_ball(item: String) -> bool:
	return BALL_MODIFIERS.has(item) or item_flags(item).has("PokeBall")


static func is_key_item(item: String) -> bool:
	return item_flags(item).has("KeyItem") or int(PBS.item(item).get("Pocket", 1)) == 8


## Key items, TMs and HMs: they cannot be sold, thrown away or held, and a shop sells
## them once. TRs are used up like other items.
static func is_important(item: String) -> bool:
	var use := str(PBS.item(item).get("FieldUse", ""))
	return is_key_item(item) or use == "TM" or use == "HM"


## Can the healing item do something for this Pokémon?
static func can_use_heal(p: Dictionary, item: String) -> bool:
	if not HEAL_ITEMS.has(item) or bool(p.get("egg", false)):
		return false
	var e: Dictionary = HEAL_ITEMS[item]
	var hp := int(p.get("hp", 0))
	if e.has("revive"):
		return hp <= 0
	if hp <= 0:
		return false
	if e.has("hp") and hp < total_hp(p):
		return true
	var status := str(p.get("status", "NONE"))
	var cure: Array = e.get("cure", [])
	return status != "NONE" and (cure.has("ALL") or cure.has(status))


## Applies a healing item; returns the hit points restored.
static func apply_heal(p: Dictionary, item: String) -> int:
	if not HEAL_ITEMS.has(item):
		return 0
	var e: Dictionary = HEAL_ITEMS[item]
	var total := total_hp(p)
	var before := int(p.get("hp", 0))
	if e.has("revive"):
		@warning_ignore("integer_division")
		p["hp"] = total if str(e["revive"]) == "full" else maxi(1, total / 2)
		p["status"] = "NONE"
		p["status_count"] = 0
		return int(p["hp"]) - before
	if e.has("hp"):
		var amount := total
		@warning_ignore("integer_division")
		match e["hp"]:
			"full":
				amount = total
			"half":
				amount = total / 2
			"quarter":
				amount = total / 4
			_:
				amount = int(e["hp"])
		p["hp"] = mini(total, before + maxi(1, amount))
	var cure: Array = e.get("cure", [])
	if cure.has("ALL") or cure.has(str(p.get("status", "NONE"))):
		p["status"] = "NONE"
		p["status_count"] = 0
	return int(p["hp"]) - before
