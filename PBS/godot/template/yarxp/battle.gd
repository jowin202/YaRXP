extends RefCounted
## The rules of a Pokémon battle (single and double battles), written by YaRXP.
## This script knows nothing about how a battle looks: it tells a UI object what
## happens and asks it what the player wants. battle_scene.gd is that UI in the game;
## a test can pass its own object that records the calls.
##
##   const Battle := preload("res://yarxp/battle.gd")
##   var battle := Battle.new({"party": Game.party, "foe_party": [wild], "player_name": Game.player_name}, ui)
##   var result: String = await battle.run()   # "win", "lose", "run" or "caught"
##
## The setup (all but the two parties optional):
##   party, foe_party  Arrays of Pokémon (pokemon.gd); the battle changes them
##   trainer           { name, type_name, type, base_money, lose_text }, none: a wild battle
##   trainer2_name     title of a second trainer in a double battle ("Camper Jeff")
##   double            two Pokémon per side, as far as a side has two that can fight
##   can_run           default: only a wild battle can be left
##   can_lose, no_exp, player_name
##
## The mechanics follow Essentials v21 / generation 7: damage formula, same-type bonus,
## type effectiveness, critical hits, stat stages, status problems, confusion, flinching,
## moves that hit several times, recoil, draining, catching, running, Exp. and level-ups.
## Abilities, held items, weather and the effects of most status moves are not part of
## it: a status move whose function code is not known here does nothing.
##
## What the UI object must have. The battle awaits every call, so each may take time:
##   message(text, wait = true)            wait false: go on without a button
##   command(battler, can_run) -> Dictionary, one of
##       { kind = "fight", move = index in its moves, or STRUGGLE }
##       { kind = "item", item = id, target = index in the party }   (taken from the bag by the UI)
##       { kind = "switch", index = index in the party }
##       { kind = "run" }                  for the second Pokémon of a double battle: back to the first
##   choose_target(user, candidates) -> int    battler index, -1 = back (double battles)
##   choose_replacement(party, forced) -> int  index in the party, -1 = none
##   learn_move(pokemon, move_id) -> int       slot of the move to forget, -1 = do not learn
##   send_out(battler, trainer_name = ""), recall(battler), faint(battler)
##   hp_changed(battler, from), exp_changed(battler, from, level_up)
##   damage_flash(battler, effectiveness), throw_ball(item, shakes, caught)   shakes -1: the ball is blocked
##   show_trainer(show), refresh(), play_se(name), play_me(name)
## and may have:
##   return_item(item)                     an item command was taken back
##   victory()                             the battle is won: time for the music of a victory
## In the texts "\PN" stands for the name of the player where the setup gives none.

const Pkmn := preload("res://yarxp/pokemon.gd")

const TEXT := {
	"wild_appeared": "A wild {1} appeared!",
	"wild_appeared_two": "Oh! A wild {1} and {2} appeared!",
	"trainer_wants": "You are challenged by {1}!",
	"trainer_sends": "{1} sent out {2}!",
	"trainer_sends_two": "{1} sent out {2} and {3}!",
	"a_and_b": "{1} and {2}",
	"go": "Go! {1}!",
	"go_two": "Go! {1} and {2}!",
	"come_back": "{1}, come back!",
	"already_chosen": "{1} has already been selected.",
	"no_target": "But there was no target...",
	"uses": "{1} used {2}!",
	"foe": "The opposing {1}",
	"wild": "The wild {1}",
	"super_effective": "It's super effective!",
	"not_very_effective": "It's not very effective...",
	"no_effect": "It doesn't affect {1}...",
	"critical": "A critical hit!",
	"missed": "{1}'s attack missed!",
	"fainted": "{1} fainted!",
	"hit_times": "Hit {1} time(s)!",
	"no_pp": "There's no PP left for this move!",
	"struggle": "{1} has no moves left!",
	"struggle_name": "Struggle",
	"but_failed": "But it failed!",
	"nothing_happened": "But nothing happened!",
	"stat_rose": "{2}'s {1} rose!",
	"stat_rose2": "{2}'s {1} rose sharply!",
	"stat_fell": "{2}'s {1} fell!",
	"stat_fell2": "{2}'s {1} harshly fell!",
	"stat_no_higher": "{2}'s {1} won't go any higher!",
	"stat_no_lower": "{2}'s {1} won't go any lower!",
	"stats": ["HP", "Attack", "Defense", "Speed", "Sp. Atk", "Sp. Def", "accuracy", "evasiveness"],
	"poisoned": "{1} was poisoned!",
	"badly_poisoned": "{1} was badly poisoned!",
	"paralyzed": "{1} is paralyzed! It may be unable to move!",
	"burned": "{1} was burned!",
	"asleep": "{1} fell asleep!",
	"frozen": "{1} was frozen solid!",
	"confused": "{1} became confused!",
	"hurt_poison": "{1} is hurt by poison!",
	"hurt_burn": "{1} is hurt by its burn!",
	"is_paralyzed": "{1} is paralyzed! It can't move!",
	"fast_asleep": "{1} is fast asleep.",
	"woke_up": "{1} woke up!",
	"is_frozen": "{1} is frozen solid!",
	"thawed": "{1} thawed out!",
	"is_confused": "{1} is confused!",
	"hurt_confusion": "It hurt itself in its confusion!",
	"snapped_out": "{1} snapped out of its confusion!",
	"flinched": "{1} flinched and couldn't move!",
	"must_recharge": "{1} must recharge!",
	"recoil": "{1} is damaged by recoil!",
	"drained": "{1} had its energy drained!",
	"healed": "{1}'s HP was restored.",
	"protected": "{1} protected itself!",
	"bound": "{1} was squeezed!",
	"hurt_bind": "{1} is hurt by the bind!",
	"got_exp": "{1} gained {2} Exp. Points!",
	"grew_to": "{1} grew to Lv. {2}!",
	"learned": "{1} learned {2}!",
	"forgot": "1, 2, and... Poof! {1} forgot {2}! And...",
	"did_not_learn": "{1} did not learn {2}.",
	"got_away": "You got away safely!",
	"cant_escape": "You couldn't get away!",
	"no_run_trainer": "There's no running from a Trainer battle!",
	"no_run": "You can't escape!",
	"defeated_trainer": "You defeated {1}!",
	"got_money": "You got ${1} for winning!",
	"lost_battle": "You have no more Pokémon that can fight!",
	"threw": "{1} threw a {2}!",
	"caught": "Gotcha! {1} was caught!",
	"broke_free": ["Oh no! The Pokémon broke free!", "Aww! It appeared to be caught!", "Aargh! Almost had it!", "Gah! It was so close, too!"],
	"cant_throw_trainer": "You can't catch a Trainer's Pokémon!",
	"cant_aim_two": "It's no good! It's impossible to aim when there are two Pokémon!",
	"used_item": "{1} used the {2}.",
	"item_no_effect": "It won't have any effect.",
}

## "move" of a fight command that is no move of the Pokémon: it has no PP left for any
## move, or it must rest after a move like Hyper Beam.
const STRUGGLE := -1
const RECHARGE := -2

## Stat names as they appear in function codes ("RaiseUserAtkDef1") -> index in Battler.stages.
## The longer names come first, so "Attack" is not read as "Atk" with a rest.
const STAGE_TOKENS := ["Accuracy", "Defense", "Evasion", "Attack", "Speed", "SpAtk", "SpDef", "Atk", "Def", "Spd", "Acc", "Eva"]
const STAGE_INDEX := {
	"Attack": 1, "Atk": 1, "Defense": 2, "Def": 2, "Speed": 3, "Spd": 3, "SpAtk": 4, "SpDef": 5,
	"Accuracy": 6, "Acc": 6, "Evasion": 7, "Eva": 7,
}
## Function codes that change stat stages: "RaiseUserAtkDef1", "LowerTargetSpeed2" ...
## The endings add something the battle has not (Growth in the sun, the power of Rollout
## after Defense Curl): with them the stages change as without.
const STAGE_CODE := "^(Raise|Lower)(User|Target)(.+?)(\\d)(Or2InSun|CurlUpUser|MinimizeUser|BypassSubstitute)?$"
## Abilities that strengthen one type when the Pokémon has a third of its HP or less.
const PINCH_ABILITIES := {"OVERGROW": "GRASS", "BLAZE": "FIRE", "TORRENT": "WATER", "SWARM": "BUG"}
const STATUS_OF := {"Poison": "POISON", "BadPoison": "POISON", "Paralyze": "PARALYSIS", "Burn": "BURN", "Sleep": "SLEEP", "Freeze": "FROZEN"}
## Moves that need a chosen target in a double battle.
const SINGLE_TARGETS := ["NearOther", "Other", "NearFoe", "Foe", "NearAlly", "UserOrNearAlly"]
const PROTECT_CODES := ["ProtectUser", "ProtectUserBanefulBunker", "ProtectUserFromTargetingMovesSpikyShield"]
## One critical hit in this many hits, by critical hit stage.
const CRIT_ODDS := [24, 8, 2, 1]


## A Pokémon that is in the battle now.
class Battler extends RefCounted:
	## 0 the player, 1 the foe.
	var side := 0
	## Position on its side (0, or 1 in a double battle).
	var slot := 0
	## The battler number of Essentials: side + 2 * slot (0 player left, 1 foe, 2 player right, 3 second foe).
	var index := 0
	var pkmn: Dictionary = {}
	var party_index := 0
	## Stages from -6 to 6: 1 Attack, 2 Defense, 3 Speed, 4 Sp. Atk, 5 Sp. Def, 6 accuracy, 7 evasion.
	var stages: Array = [0, 0, 0, 0, 0, 0, 0, 0]
	## Turns it stays confused.
	var confusion := 0
	var flinch := false
	var recharge := false
	var protect := false
	var protect_chain := 0
	## Turns it stays bound (Wrap, Bind).
	var bind := 0
	## Above 0: badly poisoned, the damage grows with it.
	var toxic := 0
	var moved_this_round := false


var party: Array = []
var foe_party: Array = []
## { name, type_name, type, base_money, lose_text }, empty in a wild battle.
var trainer: Dictionary = {}
var ui
var player_name := ""
## The active battlers per side and slot; null: nobody is left for that slot.
var sides: Array = [[], []]
## Pokémon per side: 1 or 2.
var size: Array = [1, 1]
var can_run := true
var can_lose := false
## The wild Pokémon that was caught (result "caught").
var caught_pokemon: Variant = null
var money_won := 0
## For tests: a Callable(n, what) that returns the "random" number from 0 to n - 1.
## what names the roll: "order", "accuracy", "crit", "damage", "effect", "hits", "sleep",
## "confusion_turns", "confusion", "paralysis", "thaw", "protect", "bind", "run",
## "shake", "ai_target", "ai_move", "ai_score", "target".
var rng := Callable()

var _trainer2_name := ""
var _no_exp := false
var _run_attempts := 0
var _victory_told := false
## index in foe_party -> the party indices that fought against it (they share its Exp.).
var _participants := {}

static var _regex := {}


func _init(setup: Dictionary, p_ui) -> void:
	party = setup.get("party", [])
	foe_party = setup.get("foe_party", [])
	var tr: Variant = setup.get("trainer")
	trainer = tr if tr is Dictionary else {}
	ui = p_ui
	player_name = str(setup.get("player_name", "\\PN"))
	var run_rule: Variant = setup.get("can_run")
	can_run = trainer.is_empty() if run_rule == null else bool(run_rule)
	can_lose = setup.get("can_lose", false) == true
	_trainer2_name = str(setup.get("trainer2_name", ""))
	_no_exp = setup.get("no_exp", false) == true
	var is_double: bool = setup.get("double", false) == true
	var able := [_able_indices(party), _able_indices(foe_party)]
	for side in 2:
		var indices: Array = able[side]
		size[side] = clampi(indices.size(), 1, 2) if is_double else 1
		sides[side] = []
		for s in int(size[side]):
			sides[side].append(_make_battler(side, int(indices[s]) if s < indices.size() else 0, s))


# ---------------------------------------------------------------------------
# helpers

## Fills a text: fill("{1} used {2}!", ["Pikachu", "Thunder"])
static func fill(template: String, args: Array) -> String:
	var out := template
	for i in args.size():
		out = out.replace("{%d}" % (i + 1), str(args[i]))
	return out


## Division of whole numbers, rounded down (no number here is negative).
static func _div(a: int, b: int) -> int:
	@warning_ignore("integer_division")
	return a / b


static func _rx(pattern: String) -> RegEx:
	if not _regex.has(pattern):
		_regex[pattern] = RegEx.create_from_string(pattern)
	return _regex[pattern]


## A number from 0 to n - 1. Every random decision of the battle comes from here.
func rand(n: int, what: String = "") -> int:
	if n <= 1:
		return 0
	if rng.is_valid():
		return clampi(int(rng.call(n, what)), 0, n - 1)
	return randi() % n


## All active battlers, the player's first.
func all() -> Array:
	var out: Array = []
	for side in 2:
		for b in sides[side]:
			if b != null:
				out.append(b)
	return out


## The active battlers of a side.
func active_on(side: int) -> Array:
	var out: Array = []
	for b in sides[side]:
		if b != null:
			out.append(b)
	return out


## The first active battler of a side (in a single battle: the only one).
func first_on(side: int) -> Battler:
	for b in sides[side]:
		if b != null:
			return b
	return null


func is_active(b: Battler) -> bool:
	return b != null and b.slot < (sides[b.side] as Array).size() and sides[b.side][b.slot] == b


func is_wild() -> bool:
	return trainer.is_empty()


## "Bulbasaur", "The wild Rattata" or "The opposing Rattata".
func battler_name(b: Battler, capital: bool = true) -> String:
	var n := Pkmn.display_name(b.pkmn)
	if b.side == 0:
		return n
	var s := fill(TEXT["wild"] if is_wild() else TEXT["foe"], [n])
	return s if capital else s.left(1).to_lower() + s.substr(1)


func max_hp(b: Battler) -> int:
	return Pkmn.total_hp(b.pkmn)


func types_of(b: Battler) -> Array:
	var types := Pkmn.types(b.pkmn)
	return types if not types.is_empty() else ["NORMAL"]


## Speed with its stage; paralysis halves it.
func speed(b: Battler) -> float:
	var s := Pkmn.stat(b.pkmn, Pkmn.SPEED) * _stage_mult(int(b.stages[3]))
	if str(b.pkmn.get("status", "NONE")) == "PARALYSIS":
		s *= 0.5
	return s


## The data of a move as the battle needs it, with the defaults of Essentials.
static func move_data(id: String) -> Dictionary:
	var f: Dictionary = PBS.move(id)
	if f.is_empty():
		return {"id": id, "name": id, "type": "NORMAL", "category": "Physical", "power": 40, "accuracy": 100,
			"target": "NearOther", "code": "None", "flags": [], "effect_chance": 0, "priority": 0}
	return {
		"id": id, "name": str(f.get("Name", id)), "type": str(f.get("Type", "NORMAL")),
		"category": str(f.get("Category", "Physical")), "power": int(f.get("Power", 0)),
		"accuracy": int(f.get("Accuracy", 0)), "target": str(f.get("Target", "NearOther")),
		"code": str(f.get("FunctionCode", "None")), "flags": Pkmn.as_list(f.get("Flags")),
		"effect_chance": int(f.get("EffectChance", 0)), "priority": int(f.get("Priority", 0)),
	}


static func _struggle() -> Dictionary:
	return {"id": "STRUGGLE", "name": TEXT["struggle_name"], "type": "QMARKS", "category": "Physical", "power": 50,
		"accuracy": 0, "target": "NearOther", "code": "Struggle", "flags": ["Contact"], "effect_chance": 0, "priority": 0}


func _make_battler(side: int, party_index: int, slot: int) -> Battler:
	var b := Battler.new()
	b.side = side
	b.slot = slot
	b.index = side + 2 * slot
	var from: Array = party if side == 0 else foe_party
	b.pkmn = from[party_index]
	b.party_index = party_index
	return b


## Indices of the Pokémon of a party that can fight.
func _able_indices(from: Array) -> Array:
	var out: Array = []
	for i in from.size():
		if from[i] is Dictionary and Pkmn.able(from[i]):
			out.append(i)
	return out


static func _fainted(b: Battler) -> bool:
	return Pkmn.fainted(b.pkmn)


static func _stage_mult(s: int) -> float:
	return (2.0 + s) / 2.0 if s >= 0 else 2.0 / (2.0 - s)


static func _acc_mult(s: int) -> float:
	return (3.0 + s) / 3.0 if s >= 0 else 3.0 / (3.0 - s)


func _names(battlers: Array) -> Array:
	var out: Array = []
	for b in battlers:
		out.append(Pkmn.display_name(b.pkmn))
	return out


func _trainer_title() -> String:
	if trainer.is_empty():
		return ""
	return "%s %s" % [str(trainer.get("type_name", "")), str(trainer.get("name", ""))]


# ---------------------------------------------------------------------------
# the course of a battle

## Plays the battle; returns "win", "lose", "run" or "caught".
func run() -> String:
	var mine := active_on(0)
	var foes := active_on(1)
	var n := _names(foes)
	if not is_wild():
		var title := _trainer_title()
		await ui.show_trainer(true)
		await ui.message(fill(TEXT["trainer_wants"], [fill(TEXT["a_and_b"], [title, _trainer2_name]) if _trainer2_name != "" else title]))
		await ui.show_trainer(false)
		await ui.message(fill(TEXT["trainer_sends_two"], [title, n[0], n[1]]) if n.size() > 1 else fill(TEXT["trainer_sends"], [title, n[0]]), false)
		for f in foes:
			await ui.send_out(f, str(trainer.get("name", "")))
	else:
		for f in foes:
			await ui.send_out(f, "")
		await ui.message(fill(TEXT["wild_appeared_two"], n) if n.size() > 1 else fill(TEXT["wild_appeared"], n))
	n = _names(mine)
	await ui.message(fill(TEXT["go_two"], n) if n.size() > 1 else fill(TEXT["go"], n), false)
	for b in mine:
		await ui.send_out(b, "")

	for _round_number in 1000:
		var result: String = await _round()
		if result != "":
			return result
	return "run"


## Remembers which of the player's Pokémon faced which foe.
func _note_participants() -> void:
	for f in active_on(1):
		if not _participants.has(f.party_index):
			_participants[f.party_index] = []
		for b in active_on(0):
			if not (_participants[f.party_index] as Array).has(b.party_index):
				_participants[f.party_index].append(b.party_index)


func _target_candidates(user: Battler, move: Dictionary) -> Array:
	var target := str(move["target"])
	if target == "NearAlly":
		return active_on(user.side).filter(func(b: Battler) -> bool: return b != user)
	if target == "UserOrNearAlly":
		return active_on(user.side)
	if target == "NearFoe" or target == "Foe":
		return active_on(1 - user.side)
	# the foes first, then the ally
	var out := active_on(1 - user.side)
	out.append_array(active_on(user.side).filter(func(b: Battler) -> bool: return b != user))
	return out


## One round: the commands, then what is no attack, then the attacks in their order,
## then poison and the like. Returns the result when the battle is over, else "".
func _round() -> String:
	for b in all():
		b.moved_this_round = false
		b.protect = false
		# a flinch lasts for the round it happened in, also if sleep kept it from showing
		b.flinch = false
	_note_participants()

	# ----- the commands, one own Pokémon after the other
	var commands := {}  # Battler -> command, in the order they were given
	var mine := active_on(0)
	var i := 0
	while i < mine.size():
		var me: Battler = mine[i]
		if me.recharge:
			commands[me] = {"kind": "fight", "move": RECHARGE}
			i += 1
			continue
		var cmd := {}
		while true:
			cmd = await ui.command(me, can_run and i == 0)
			var kind := str(cmd.get("kind", ""))
			# for the second Pokémon "Run" is "Cancel": back to the first one, as in Essentials
			if kind == "run" and i > 0:
				break
			var moves: Array = me.pkmn.get("moves", [])
			var move_index := int(cmd.get("move", STRUGGLE))
			if kind == "fight" and move_index >= 0 and move_index < moves.size():
				if int(moves[move_index].get("pp", 0)) <= 0:
					await ui.message(TEXT["no_pp"])
					continue
				if all().size() > 2:
					var move := move_data(str(moves[move_index].get("id", "")))
					if SINGLE_TARGETS.has(move["target"]):
						var candidates := _target_candidates(me, move)
						if candidates.size() > 1:
							var chosen: int = await ui.choose_target(me, candidates)
							if chosen < 0:
								continue
							cmd["target"] = chosen
						elif candidates.size() == 1:
							cmd["target"] = candidates[0].index
			if kind == "switch":
				var taken := false
				for c in commands.values():
					if str(c.get("kind", "")) == "switch" and int(c.get("index", -1)) == int(cmd.get("index", -2)):
						taken = true
				if taken:
					await ui.message(fill(TEXT["already_chosen"], [Pkmn.display_name(party[int(cmd["index"])])]))
					continue
			break
		if str(cmd.get("kind", "")) == "run" and i > 0:
			var undone: Dictionary = commands.get(mine[i - 1], {})
			# the UI took the item out of the bag when it was chosen
			if str(undone.get("kind", "")) == "item" and ui.has_method("return_item"):
				ui.return_item(str(undone.get("item", "")))
			commands.erase(mine[i - 1])
			i -= 1
			continue
		commands[me] = cmd
		if str(cmd.get("kind", "")) == "run":
			break
		i += 1
	for foe in active_on(1):
		commands[foe] = {"kind": "fight", "move": RECHARGE} if foe.recharge else _ai_command(foe)

	# ----- what is no attack comes first
	for me in mine:
		if not commands.has(me):
			continue
		var cmd: Dictionary = commands[me]
		match str(cmd.get("kind", "")):
			"run":
				if not can_run:
					await ui.message(TEXT["no_run"] if is_wild() else TEXT["no_run_trainer"])
					return ""
				if _try_run():
					ui.play_se("Battle flee")
					await ui.message(TEXT["got_away"])
					return "run"
				await ui.message(TEXT["cant_escape"])
			"switch":
				await _switch_in(0, me.slot, int(cmd.get("index", 0)), true)
			"item":
				var r: String = await _use_item(str(cmd.get("item", "")), int(cmd.get("target", 0)))
				if r != "":
					return r

	# ----- the attacks: by priority, then by speed
	var actions: Array = []
	for b in commands:
		var cmd: Dictionary = commands[b]
		if str(cmd.get("kind", "")) != "fight" or not is_active(b):
			continue
		var a := {"b": b, "move": int(cmd.get("move", STRUGGLE)), "target": int(cmd.get("target", -1))}
		a["priority"] = _priority(b, int(a["move"]))
		a["speed"] = speed(b)
		var at := actions.size()
		while at > 0 and _acts_before(a, actions[at - 1]):
			at -= 1
		actions.insert(at, a)
	for a in actions:
		var b: Battler = a["b"]
		if _fainted(b) or not is_active(b):
			continue
		await _use_move(b, int(a["target"]), int(a["move"]))
		var r: String = await _check_faints()
		if r != "":
			return r

	# ----- the end of the round
	for b in all():
		if not _fainted(b):
			await _end_of_round(b)
	return await _check_faints()


func _priority(b: Battler, move_index: int) -> int:
	var moves: Array = b.pkmn.get("moves", [])
	if move_index < 0 or move_index >= moves.size():
		return 0
	return int(PBS.move(str(moves[move_index].get("id", ""))).get("Priority", 0))


## Does action a come before action b? Equal priority and speed: chance decides.
func _acts_before(a: Dictionary, b: Dictionary) -> bool:
	if int(a["priority"]) != int(b["priority"]):
		return int(a["priority"]) > int(b["priority"])
	if float(a["speed"]) != float(b["speed"]):
		return float(a["speed"]) > float(b["speed"])
	return rand(2, "order") == 0


# ---------------------------------------------------------------------------
# the foe's choice

func _ai_command(b: Battler) -> Dictionary:
	var foes := active_on(1 - b.side)
	var target: Battler = foes[rand(foes.size(), "ai_target")] if not foes.is_empty() else first_on(0)
	var moves: Array = b.pkmn.get("moves", [])
	var usable: Array = []
	for i in moves.size():
		if int(moves[i].get("pp", 0)) > 0:
			usable.append(i)
	if usable.is_empty():
		return {"kind": "fight", "move": STRUGGLE}
	var target_index := target.index if target != null else -1
	if is_wild():
		return {"kind": "fight", "move": usable[rand(usable.size(), "ai_move")], "target": target_index}
	# a trainer prefers the move that hits hardest, with some chance in it
	var best: int = usable[0]
	var best_score := -1.0
	for i in usable:
		var m := move_data(str(moves[i].get("id", "")))
		var code := str(m["code"])
		var score := 0.0
		if str(m["category"]) == "Status":
			score = 30.0 + rand(40, "ai_score")
			if target != null and _rx("Target\\d?$").search(code) != null and _rx("^(Sleep|Paralyze|Burn|Poison|BadPoison)Target").search(code) != null \
					and str(target.pkmn.get("status", "NONE")) != "NONE":
				score = 0.0
		else:
			var eff := Pkmn.effectiveness(str(m["type"]), types_of(target)) if target != null else 1.0
			var stab := 1.5 if types_of(b).has(m["type"]) else 1.0
			var power := int(m["power"]) if int(m["power"]) > 0 else 40
			var accuracy := int(m["accuracy"]) if int(m["accuracy"]) > 0 else 100
			score = power * eff * stab * (accuracy / 100.0) + rand(20, "ai_score")
		if score > best_score:
			best_score = score
			best = i
	return {"kind": "fight", "move": best, "target": target_index}


# ---------------------------------------------------------------------------
# using a move

## The targets of a move when it is used (the target types of Essentials).
func _resolve_targets(user: Battler, move: Dictionary, chosen: int) -> Array:
	var foes := active_on(1 - user.side).filter(func(b: Battler) -> bool: return not _fainted(b))
	var target := str(move["target"])
	match target:
		"AllNearFoes", "AllFoes":
			return foes
		"AllNearOthers", "AllBattlers":
			return all().filter(func(b: Battler) -> bool: return b != user and not _fainted(b))
		"NearAlly", "UserOrNearAlly":
			for b in all():
				if b.index == chosen and not _fainted(b):
					return [b]
			return [] if target == "NearAlly" else [user]
	for b in all():
		if b.index == chosen and not _fainted(b) and b != user:
			return [b]
	return [foes[rand(foes.size(), "target")]] if not foes.is_empty() else []


func _use_move(user: Battler, chosen_target: int, move_index: int) -> void:
	user.moved_this_round = true
	var uname := battler_name(user)
	if move_index == RECHARGE:
		user.recharge = false
		await ui.message(fill(TEXT["must_recharge"], [uname]))
		return
	# what keeps it from moving
	var p: Dictionary = user.pkmn
	if str(p.get("status", "NONE")) == "SLEEP":
		p["status_count"] = int(p.get("status_count", 0)) - 1
		if int(p["status_count"]) <= 0:
			p["status"] = "NONE"
			p["status_count"] = 0
			ui.refresh()
			await ui.message(fill(TEXT["woke_up"], [uname]))
		else:
			await ui.message(fill(TEXT["fast_asleep"], [uname]))
			return
	if str(p.get("status", "NONE")) == "FROZEN":
		if rand(5, "thaw") == 0:
			p["status"] = "NONE"
			ui.refresh()
			await ui.message(fill(TEXT["thawed"], [uname]))
		else:
			await ui.message(fill(TEXT["is_frozen"], [uname]))
			return
	if user.flinch:
		user.flinch = false
		await ui.message(fill(TEXT["flinched"], [uname]))
		return
	if user.confusion > 0:
		user.confusion -= 1
		if user.confusion == 0:
			await ui.message(fill(TEXT["snapped_out"], [uname]))
		else:
			await ui.message(fill(TEXT["is_confused"], [uname]))
			if rand(3, "confusion") == 0:
				await ui.message(TEXT["hurt_confusion"])
				# it hits itself with a typeless move of power 40
				var atk := Pkmn.stat(p, Pkmn.ATTACK) * _stage_mult(int(user.stages[1]))
				var def := Pkmn.stat(p, Pkmn.DEFENSE) * _stage_mult(int(user.stages[2]))
				var base := floorf(floorf(2.0 * int(p.get("level", 1)) / 5.0 + 2.0) * 40.0 * atk / def / 50.0 + 2.0)
				await damage(user, maxi(1, int(floorf(base * (85 + rand(16, "damage")) / 100.0))), 1.0)
				return
	if str(p.get("status", "NONE")) == "PARALYSIS" and rand(4, "paralysis") == 0:
		await ui.message(fill(TEXT["is_paralyzed"], [uname]))
		return

	var moves: Array = p.get("moves", [])
	var move: Dictionary
	if move_index < 0 or move_index >= moves.size():
		await ui.message(fill(TEXT["struggle"], [uname]))
		move = _struggle()
	else:
		var slot: Dictionary = moves[move_index]
		move = move_data(str(slot.get("id", "")))
		slot["pp"] = maxi(0, int(slot.get("pp", 0)) - 1)
	await ui.message(fill(TEXT["uses"], [uname, move["name"]]), false)

	var code := str(move["code"])
	# a status move for the user itself, its side or the whole field has no target to miss
	var targets_user: bool = _rx("^User|^None$|Side$|^BothSides$").search(str(move["target"])) != null and str(move["category"]) == "Status"

	if PROTECT_CODES.has(code):
		# works less often each time it is used in a row, and never as the last move of a round
		if rand(int(pow(3, user.protect_chain)), "protect") == 0 and not _move_is_last(user):
			user.protect = true
			user.protect_chain += 1
			await ui.message(fill(TEXT["protected"], [uname]))
		else:
			user.protect_chain = 0
			await ui.message(TEXT["but_failed"])
		return
	user.protect_chain = 0
	var targets: Array
	if targets_user:
		var foe := first_on(1 - user.side)
		targets = [foe if foe != null else user]
	else:
		targets = _resolve_targets(user, move, chosen_target)
	if targets.is_empty():
		await ui.message(TEXT["no_target"])
		return
	var spread := targets.size() > 1
	for target in targets:
		if _fainted(user):
			break
		if _fainted(target) and not targets_user:
			continue
		await _use_move_on(user, target, move, targets_user, spread)


## The part of a move that hits one target.
func _use_move_on(user: Battler, target: Battler, move: Dictionary, targets_user: bool, spread: bool) -> void:
	var uname := battler_name(user)
	var code := str(move["code"])
	if not targets_user and target.protect and str(move["target"]) != "User":
		await ui.message(fill(TEXT["protected"], [battler_name(target)]))
		return

	if not targets_user and not _hits(user, target, move):
		await ui.message(fill(TEXT["missed"], [uname]))
		if code == "CrashDamageIfFailsUnusableInGravity":
			await damage(user, _div(max_hp(user), 2), 1.0)
		return

	if str(move["category"]) == "Status":
		await _status_move(user, target, move)
		return

	# ----- damage
	var hits := _hit_count(code)
	var total := 0
	var n := 0
	var effectiveness := 1.0
	while n < hits:
		if _fainted(target) or _fainted(user):
			break
		var r := calc_damage(user, target, move, n, spread)
		effectiveness = r["eff"]
		if effectiveness == 0.0:
			await ui.message(fill(TEXT["no_effect"], [battler_name(target, false)]))
			return
		await ui.damage_flash(target, effectiveness)
		total += await damage(target, int(r["dmg"]), effectiveness)
		if r["crit"]:
			await ui.message(TEXT["critical"])
		n += 1
	if hits > 1:
		await ui.message(fill(TEXT["hit_times"], [n]))
	if effectiveness > 1.0:
		await ui.message(TEXT["super_effective"])
	elif effectiveness < 1.0 and effectiveness > 0.0:
		await ui.message(TEXT["not_very_effective"])

	# ----- what comes with the damage
	var recoil := _rx("^Recoil(Quarter|Third|Half)OfDamageDealt").search(code)
	if recoil != null and total > 0:
		var part: int = {"Quarter": 4, "Third": 3, "Half": 2}[recoil.get_string(1)]
		await damage(user, maxi(1, _div(total, part)), 1.0)
		await ui.message(fill(TEXT["recoil"], [uname]))
	if code == "Struggle":
		await damage(user, maxi(1, _div(max_hp(user), 4)), 1.0)
		await ui.message(fill(TEXT["recoil"], [uname]))
	var drain := _rx("^HealUserBy(Half|ThreeQuarters)OfDamageDone").search(code)
	if drain != null and total > 0 and not _fainted(user):
		await heal_battler(user, maxi(1, int(floorf(total * (0.5 if drain.get_string(1) == "Half" else 0.75)))))
		await ui.message(fill(TEXT["drained"], [battler_name(target)]))
	if code == "AttackAndSkipNextTurn":
		user.recharge = true
	if code == "UserFaintsExplosive" and not _fainted(user):
		await damage(user, int(user.pkmn.get("hp", 0)), 1.0)
	if code == "BindTarget" and not _fainted(target) and target.bind == 0:
		target.bind = 4 + rand(2, "bind")
		await ui.message(fill(TEXT["bound"], [battler_name(target)]))
	if not _fainted(target) and total > 0:
		var chance := int(move["effect_chance"]) if int(move["effect_chance"]) > 0 else 100
		if rand(100, "effect") < chance:
			await _effect(user, target, move, true)


## Did every other battler move already in this round?
func _move_is_last(user: Battler) -> bool:
	for b in all():
		if b != user and not b.moved_this_round:
			return false
	return true


func _hit_count(code: String) -> int:
	if code in ["HitTwoTimes", "HitTwoTimesPoisonTarget", "HitTwoTimesFlinchTarget"]:
		return 2
	if code in ["HitThreeTimesPowersUpWithEachHit", "HitThreeTimesAlwaysCriticalHit"]:
		return 3
	if code == "HitTwoToFiveTimes":
		var r := rand(100, "hits")
		return 2 if r < 35 else 3 if r < 70 else 4 if r < 85 else 5
	return 1


func _hits(user: Battler, target: Battler, move: Dictionary) -> bool:
	var accuracy := int(move["accuracy"])
	if accuracy <= 0:
		return true
	var user_level := int(user.pkmn.get("level", 1))
	var target_level := int(target.pkmn.get("level", 1))
	if str(move["code"]).begins_with("OHKO"):
		return rand(100, "accuracy") < 30 + user_level - target_level and user_level >= target_level
	var stage := clampi(int(user.stages[6]) - int(target.stages[7]), -6, 6)
	return rand(100, "accuracy") < accuracy * _acc_mult(stage)


## The damage of one hit: { dmg, eff (type effectiveness, 0 = no effect), crit }.
func calc_damage(user: Battler, target: Battler, move: Dictionary, hit_index: int = 0, spread: bool = false) -> Dictionary:
	var code := str(move["code"])
	var move_type := str(move["type"])
	var eff := 1.0 if move_type == "QMARKS" else Pkmn.effectiveness(move_type, types_of(target))
	if eff == 0.0 and code != "Struggle":
		return {"dmg": 0, "eff": 0.0, "crit": false}
	if move_type == "GROUND" and Pkmn.ability(target.pkmn) == "LEVITATE":
		return {"dmg": 0, "eff": 0.0, "crit": false}
	var user_level := int(user.pkmn.get("level", 1))
	var target_hp := int(target.pkmn.get("hp", 0))
	# moves with a set damage
	var fixed := _rx("^FixedDamage(\\d+)$").search(code)
	if fixed != null:
		return {"dmg": int(fixed.get_string(1)), "eff": 1.0, "crit": false}
	if code == "FixedDamageUserLevel":
		return {"dmg": user_level, "eff": 1.0, "crit": false}
	if code == "FixedDamageHalfTargetHP":
		return {"dmg": maxi(1, _div(target_hp, 2)), "eff": 1.0, "crit": false}
	if code.begins_with("OHKO"):
		return {"dmg": target_hp, "eff": 1.0, "crit": false}

	var power := int(move["power"]) if int(move["power"]) > 0 else 40
	if code == "HitThreeTimesPowersUpWithEachHit":
		power *= hit_index + 1
	if code == "PowerHigherWithUserHP":
		power = maxi(1, _div(150 * int(user.pkmn.get("hp", 0)), max_hp(user)))
	if code == "DoublePowerIfTargetNotActed" and not target.moved_this_round:
		power *= 2
	var ability := Pkmn.ability(user.pkmn)
	if PINCH_ABILITIES.get(ability, "") == move_type and int(user.pkmn.get("hp", 0)) * 3 <= max_hp(user):
		power = int(floorf(power * 1.5))

	var crit_stage := 1 if (move["flags"] as Array).has("HighCriticalHitRate") else 0
	var crit: bool = code == "AlwaysCriticalHit" or code == "HitThreeTimesAlwaysCriticalHit" or rand(CRIT_ODDS[crit_stage], "crit") == 0

	var physical := str(move["category"]) == "Physical"
	var a_stage := int(user.stages[1 if physical else 4])
	var d_stage := int(target.stages[2 if physical else 5])
	if code == "IgnoreTargetDefSpDefEvaStatStages":
		d_stage = 0
	if crit:
		# a critical hit ignores what would weaken it
		a_stage = maxi(0, a_stage)
		d_stage = mini(0, d_stage)
	var atk := Pkmn.stat(user.pkmn, Pkmn.ATTACK if physical else Pkmn.SPECIAL_ATTACK) * _stage_mult(a_stage)
	var def_stat := Pkmn.DEFENSE if physical or code == "UseTargetDefenseInsteadOfTargetSpDef" else Pkmn.SPECIAL_DEFENSE
	var def := maxf(1.0, Pkmn.stat(target.pkmn, def_stat) * _stage_mult(d_stage))
	var dmg := int(floorf(floorf(floorf(2.0 * user_level / 5.0 + 2.0) * power * atk / def) / 50.0)) + 2
	if spread:
		dmg = int(floorf(dmg * 0.75))
	if crit:
		dmg = int(floorf(dmg * 1.5))
	dmg = _div(dmg * (85 + rand(16, "damage")), 100)
	if types_of(user).has(move_type):
		dmg = int(floorf(dmg * (2.0 if ability == "ADAPTABILITY" else 1.5)))
	dmg = int(floorf(dmg * eff))
	if physical and str(user.pkmn.get("status", "NONE")) == "BURN" and ability != "GUTS":
		dmg = _div(dmg, 2)
	dmg = maxi(1, dmg)
	if code == "CannotMakeTargetFaint":
		dmg = mini(dmg, target_hp - 1)
	return {"dmg": dmg, "eff": eff, "crit": crit}


## Takes hit points away and shows it; returns the damage that was really done.
func damage(b: Battler, amount: int, eff: float) -> int:
	var from := int(b.pkmn.get("hp", 0))
	b.pkmn["hp"] = maxi(0, from - maxi(0, amount))
	ui.play_se("Battle damage super" if eff > 1.0 else "Battle damage weak" if eff < 1.0 else "Battle damage normal")
	await ui.hp_changed(b, from)
	return from - int(b.pkmn["hp"])


func heal_battler(b: Battler, amount: int) -> void:
	var from := int(b.pkmn.get("hp", 0))
	b.pkmn["hp"] = mini(max_hp(b), from + amount)
	await ui.hp_changed(b, from)


# ---------------------------------------------------------------------------
# effects by function code

func _status_move(user: Battler, target: Battler, move: Dictionary) -> void:
	if not await _effect(user, target, move, false):
		await ui.message(TEXT["nothing_happened"])


## The effect of a function code. secondary: it comes with a damaging move, so nothing
## is said when it fails. Returns false for a status move without a function code.
func _effect(user: Battler, target: Battler, move: Dictionary, secondary: bool) -> bool:
	var code := str(move["code"])
	var stats := _rx(STAGE_CODE).search(code)
	var indices: Array = _stat_list(stats.get_string(3)) if stats != null else []
	if not indices.is_empty():
		var who: Battler = user if stats.get_string(2) == "User" else target
		if who == target and _fainted(target):
			return true
		var amount := int(stats.get_string(4)) * (1 if stats.get_string(1) == "Raise" else -1)
		for i in indices:
			await _change_stage(who, i, amount, secondary)
		return true
	var status := _rx("^(Poison|BadPoison|Paralyze|Burn|Sleep|Freeze)Target").search(code)
	if status != null:
		var which := status.get_string(1)
		# Thunder Wave: the type of the move counts, so it does nothing to a Ground type
		if code.ends_with("IfNotTypeImmune") and Pkmn.effectiveness(str(move["type"]), types_of(target)) == 0.0:
			await ui.message(fill(TEXT["no_effect"], [battler_name(target, false)]))
			return true
		await _inflict(target, STATUS_OF[which], secondary, which == "BadPoison")
		if code.ends_with("FlinchTarget") and not _move_is_last(user):
			target.flinch = true
		return true
	if code == "FlinchTarget":
		if not _move_is_last(user):
			target.flinch = true
		return true
	if code == "ConfuseTarget" or code == "ConfuseTargetAlwaysHitsInRainHitsTargetInSky":
		if target.confusion > 0:
			if not secondary:
				await ui.message(TEXT["but_failed"])
			return true
		target.confusion = 2 + rand(4, "confusion_turns")
		await ui.message(fill(TEXT["confused"], [battler_name(target)]))
		return true
	if code in ["HealUserHalfOfTotalHP", "HealUserDependingOnWeather", "HealUserPositionNextTurn"]:
		if int(user.pkmn.get("hp", 0)) >= max_hp(user):
			await ui.message(TEXT["but_failed"])
			return true
		await heal_battler(user, int(ceilf(max_hp(user) / 2.0)))
		await ui.message(fill(TEXT["healed"], [battler_name(user)]))
		return true
	if code == "None":
		return secondary
	if not secondary:
		# a status move the battle has no rule for (Splash and the like are meant to do nothing)
		if not code.begins_with("DoesNothing"):
			Game.unsupported("the effect of the move %s (%s)" % [move["name"], code])
		await ui.message(TEXT["nothing_happened"])
	return true


## "AtkDef" -> [1, 2]; "MainStats" -> all five.
func _stat_list(s: String) -> Array:
	if s == "MainStats":
		return [1, 2, 3, 4, 5]
	var out: Array = []
	var rest := s
	while not rest.is_empty():
		var found := ""
		for token in STAGE_TOKENS:
			if rest.begins_with(token):
				found = token
				break
		if found == "":
			return out
		out.append(STAGE_INDEX[found])
		rest = rest.substr(found.length())
	return out


func _change_stage(b: Battler, i: int, amount: int, quiet: bool) -> void:
	var stat_name: String = TEXT["stats"][i]
	var current := int(b.stages[i])
	var next := clampi(current + amount, -6, 6)
	if next == current:
		if not quiet:
			await ui.message(fill(TEXT["stat_no_higher"] if amount > 0 else TEXT["stat_no_lower"], [stat_name, battler_name(b)]))
		return
	b.stages[i] = next
	# the sounds of the stat animations of Essentials
	ui.play_se("Anim/increase" if amount > 0 else "Anim/decrease")
	var key := ("stat_rose" if amount > 0 else "stat_fell") + ("2" if absi(amount) >= 2 else "")
	await ui.message(fill(TEXT[key], [stat_name, battler_name(b)]))


func _inflict(b: Battler, status: String, quiet: bool, toxic: bool = false) -> void:
	var types := types_of(b)
	var immune: bool = (status == "BURN" and types.has("FIRE")) \
			or (status == "PARALYSIS" and types.has("ELECTRIC")) \
			or (status == "POISON" and (types.has("POISON") or types.has("STEEL"))) \
			or (status == "FROZEN" and types.has("ICE"))
	if str(b.pkmn.get("status", "NONE")) != "NONE" or immune or _fainted(b):
		if not quiet:
			await ui.message(TEXT["but_failed"])
		return
	b.pkmn["status"] = status
	b.pkmn["status_count"] = 2 + rand(3, "sleep") if status == "SLEEP" else 1 if toxic else 0
	b.toxic = 1 if toxic else 0
	ui.refresh()
	var key: String = {"POISON": "badly_poisoned" if toxic else "poisoned", "PARALYSIS": "paralyzed", "BURN": "burned", "SLEEP": "asleep", "FROZEN": "frozen"}[status]
	await ui.message(fill(TEXT[key], [battler_name(b)]))


func _end_of_round(b: Battler) -> void:
	var total := max_hp(b)
	var status := str(b.pkmn.get("status", "NONE"))
	if status == "POISON":
		var dmg := maxi(1, _div(total * b.toxic, 16)) if b.toxic > 0 else maxi(1, _div(total, 8))
		if b.toxic > 0:
			b.toxic += 1
		await damage(b, dmg, 1.0)
		await ui.message(fill(TEXT["hurt_poison"], [battler_name(b)]))
	elif status == "BURN":
		await damage(b, maxi(1, _div(total, 16)), 1.0)
		await ui.message(fill(TEXT["hurt_burn"], [battler_name(b)]))
	if b.bind > 0 and not _fainted(b):
		b.bind -= 1
		await damage(b, maxi(1, _div(total, 8)), 1.0)
		await ui.message(fill(TEXT["hurt_bind"], [battler_name(b)]))


# ---------------------------------------------------------------------------
# fainting and switching

## Takes fainted Pokémon out, gives Exp. and sends the next ones in. Returns the result
## when a side has nobody left, else "".
func _check_faints() -> String:
	# the foes first, like Essentials
	for foe in active_on(1):
		if not _fainted(foe):
			continue
		await ui.faint(foe)
		await ui.message(fill(TEXT["fainted"], [battler_name(foe)]))
		# a wild battle is won with the last foe, before the Exp. is given
		if is_wild() and _able_indices(foe_party).is_empty() and not _able_indices(party).is_empty():
			_victory()
		if not _no_exp:
			await _gain_exp(foe)
		sides[1][foe.slot] = null
	for me in active_on(0):
		if not _fainted(me):
			continue
		await ui.faint(me)
		await ui.message(fill(TEXT["fainted"], [battler_name(me)]))
		sides[0][me.slot] = null
	# the next ones
	var foe_active: Array = []
	for b in active_on(1):
		foe_active.append(b.party_index)
	for slot in int(size[1]):
		if sides[1][slot] != null:
			continue
		var next := -1
		for i in _able_indices(foe_party):
			if not foe_active.has(i):
				next = i
				break
		if next < 0:
			continue
		foe_active.append(next)
		await _switch_in(1, slot, next, false)
	if active_on(1).is_empty():
		if _able_indices(party).is_empty():
			await ui.message(TEXT["lost_battle"])
			return "lose"
		return await _win()
	for slot in int(size[0]):
		if sides[0][slot] != null:
			continue
		var active: Array = []
		for b in active_on(0):
			active.append(b.party_index)
		var left := _able_indices(party).filter(func(i: int) -> bool: return not active.has(i))
		if left.is_empty():
			continue
		var index := -1
		while not left.has(index):
			index = await ui.choose_replacement(party, true)
		await _switch_in(0, slot, index, false)
	if active_on(0).is_empty():
		await ui.message(TEXT["lost_battle"])
		return "lose"
	return ""


func _switch_in(side: int, slot: int, index: int, recall: bool) -> void:
	var old: Battler = sides[side][slot]
	if recall and side == 0 and old != null:
		await ui.message(fill(TEXT["come_back"], [Pkmn.display_name(old.pkmn)]), false)
		await ui.recall(old)
	var b := _make_battler(side, index, slot)
	sides[side][slot] = b
	if side == 1:
		if not is_wild():
			await ui.message(fill(TEXT["trainer_sends"], [_trainer_title(), Pkmn.display_name(b.pkmn)]), false)
		await ui.send_out(b, str(trainer.get("name", "")))
	else:
		await ui.message(fill(TEXT["go"], [Pkmn.display_name(b.pkmn)]), false)
		await ui.send_out(b, "")
	_note_participants()


# ---------------------------------------------------------------------------
# Exp. and levels

func _gain_exp(foe: Battler) -> void:
	var sp := Pkmn.species_data(foe.pkmn)
	var shares: Array = (_participants.get(foe.party_index, []) as Array).filter(func(i: int) -> bool: return not Pkmn.fainted(party[i]))
	if shares.is_empty():
		return
	var gained := _div(int(sp.get("BaseExp", 100)) * int(foe.pkmn.get("level", 1)), 7)
	if not is_wild():
		gained = int(floorf(gained * 1.5))
	gained = maxi(1, _div(gained, shares.size()))
	var yields := Pkmn.as_list(sp.get("EVs"))
	for i in shares:
		var p: Dictionary = party[i]
		if int(p.get("level", 1)) >= 100:
			continue
		var ev: Dictionary = p.get("ev", {})
		for k in range(0, yields.size() - 1, 2):
			var key := str(yields[k])
			if Pkmn.STATS.has(key):
				ev[key] = mini(252, int(ev.get(key, 0)) + int(yields[k + 1]))
		p["ev"] = ev
		await ui.message(fill(TEXT["got_exp"], [Pkmn.display_name(p), gained]))
		await add_exp(p, gained)


## Gives Exp. to a Pokémon of the party, level by level, with the moves it learns.
func add_exp(p: Dictionary, amount: int) -> void:
	var active: Battler = null
	for b in active_on(0):
		if is_same(b.pkmn, p):
			active = b
	var left := amount
	while left > 0 and int(p.get("level", 1)) < 100:
		var next := int(Pkmn.exp_to_next(p)["next"])
		var from := int(p.get("exp", 0))
		var step := clampi(next - from, 0, left)
		p["exp"] = from + step
		left -= step
		var level_up := int(p["exp"]) >= next
		if active != null:
			await ui.exp_changed(active, from, level_up)
		if not level_up:
			continue
		var old_max := Pkmn.total_hp(p)
		p["level"] = int(p["level"]) + 1
		p["hp"] = int(p.get("hp", 0)) + Pkmn.total_hp(p) - old_max
		ui.play_me("Pkmn level up")
		ui.refresh()
		await ui.message(fill(TEXT["grew_to"], [Pkmn.display_name(p), p["level"]]))
		for m in Pkmn.moves_learned_at(p, int(p["level"])):
			await learn_move(p, str(m))


func learn_move(p: Dictionary, move: String) -> void:
	if Pkmn.knows_move(p, move):
		return
	var pname := Pkmn.display_name(p)
	var mname := Pkmn.move_name(move)
	var moves: Array = p.get("moves", [])
	if moves.size() < 4:
		Pkmn.learn_move(p, move)
		await ui.message(fill(TEXT["learned"], [pname, mname]))
		return
	var forget: int = await ui.learn_move(p, move)
	if forget < 0 or forget >= moves.size():
		await ui.message(fill(TEXT["did_not_learn"], [pname, mname]))
		return
	var old := Pkmn.move_name(str(moves[forget].get("id", "")))
	Pkmn.learn_move(p, move, forget)
	await ui.message(fill(TEXT["forgot"], [pname, old]))
	await ui.message(fill(TEXT["learned"], [pname, mname]))


func _victory() -> void:
	if not _victory_told and ui.has_method("victory"):
		ui.victory()
	_victory_told = true


func _win() -> String:
	if not is_wild():
		_victory()
		await ui.show_trainer(true)
		await ui.message(fill(TEXT["defeated_trainer"], [_trainer_title()]))
		await ui.message(str(trainer.get("lose_text", "...")))
		# the prize: the base money of the trainer type times the level of the last Pokémon
		var last_level := int(foe_party[-1].get("level", 1)) if not foe_party.is_empty() else 1
		money_won = int(trainer.get("base_money", 0)) * last_level
		if money_won > 0:
			await ui.message(fill(TEXT["got_money"], [money_won]))
	return "win"


# ---------------------------------------------------------------------------
# running, items, catching

func _try_run() -> bool:
	_run_attempts += 1
	var mine := speed(first_on(0))
	var theirs := 0.0
	for f in active_on(1):
		theirs = maxf(theirs, speed(f))
	if mine >= theirs:
		return true
	var odds := int(floorf(mine * 128.0 / maxf(1.0, theirs))) + 30 * _run_attempts
	return rand(256, "run") < odds


## An item of the bag, used on the Pokémon at index target of the party (a Poké Ball:
## thrown at the wild Pokémon). Returns "caught" or "".
func _use_item(item: String, target: int) -> String:
	if Pkmn.is_ball(item):
		await ui.message(fill(TEXT["threw"], [player_name, Pkmn.item_name(item)]), false)
		if not is_wild():
			await ui.throw_ball(item, -1, false)
			await ui.message(TEXT["cant_throw_trainer"])
			return ""
		if active_on(1).size() > 1:
			await ui.throw_ball(item, -1, false)
			await ui.message(TEXT["cant_aim_two"])
			return ""
		var foe := first_on(1)
		var shakes := _capture_shakes(foe, item)
		await ui.throw_ball(item, shakes, shakes >= 4)
		if shakes >= 4:
			foe.pkmn["ball"] = item
			caught_pokemon = foe.pkmn
			ui.play_me("Battle capture success")
			await ui.message(fill(TEXT["caught"], [Pkmn.display_name(foe.pkmn)]))
			return "caught"
		await ui.message(TEXT["broke_free"][clampi(shakes, 0, 3)])
		return ""
	if Pkmn.HEAL_ITEMS.has(item):
		await ui.message(fill(TEXT["used_item"], [player_name, Pkmn.item_name(item)]), false)
		if target < 0 or target >= party.size() or not Pkmn.can_use_heal(party[target], item):
			await ui.message(TEXT["item_no_effect"])
			return ""
		var p: Dictionary = party[target]
		var active: Battler = null
		for b in active_on(0):
			if is_same(b.pkmn, p):
				active = b
		var from := int(p.get("hp", 0))
		Pkmn.apply_heal(p, item)
		if active != null:
			await ui.hp_changed(active, from)
		ui.refresh()
		await ui.message(fill(TEXT["healed"], [Pkmn.display_name(p)]))
		return ""
	await ui.message(TEXT["item_no_effect"])
	return ""


## How often the ball shakes: 4 = caught.
func _capture_shakes(b: Battler, ball: String) -> int:
	var mod := float(Pkmn.BALL_MODIFIERS.get(ball, 1.0))
	if mod >= 255.0:
		return 4
	var total := float(max_hp(b))
	var rate := float(Pkmn.species_data(b.pkmn).get("CatchRate", 45))
	var a := (3.0 * total - 2.0 * int(b.pkmn.get("hp", 0))) * rate * mod / (3.0 * total)
	var status := str(b.pkmn.get("status", "NONE"))
	if status == "SLEEP" or status == "FROZEN":
		a *= 2.5
	elif status != "NONE":
		a *= 1.5
	if a >= 255.0:
		return 4
	var c := int(floorf(65536.0 / pow(255.0 / a, 0.1875)))
	var shakes := 0
	for i in 4:
		if rand(65536, "shake") < c:
			shakes += 1
		else:
			break
	return shakes
