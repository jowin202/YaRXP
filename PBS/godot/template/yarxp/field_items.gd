extends RefCounted
## What an item does when it is used outside of a battle: healing, status, revive, Rare
## Candy, evolution stones, TMs and HMs, Repel. Also giving an item to a Pokémon to hold
## and taking it back. Written by YaRXP.
##   const FieldItems := preload("res://yarxp/field_items.gd")
##   match FieldItems.field_use(item):
##       "party":    # the player chooses a Pokémon p first
##           used_up = await FieldItems.use_on_pokemon(world, item, p)
##       "direct":
##           used_up = await FieldItems.use_direct(world, item)
##       "none":     # the item has no "Use"
## The functions show their texts and questions in the message box of the world and
## return true if the item was used up; the caller takes it out of the bag.
##
## Items that need a part this engine does not have (bicycle, fishing rods, Escape Rope,
## town map ...) answer "That can't be used here.".

const Pkmn := preload("res://yarxp/pokemon.gd")

const TEXT := {
	"yes": "Yes",
	"no": "No",
	"cancel": "Cancel",
	"no_effect": "It won't have any effect.",
	"cant_use_here": "That can't be used here.",
	"only_in_battle": "That can only be used in battle.",
	"hp_restored": "%s's HP was restored by %d point(s).",
	"healthy_again": "%s is healthy again.",
	"repel_active": "The repellent is still in effect.",
	"player_used": "\\PN used the %s.",
	"grew_to": "%s grew to Lv. %d!",
	"knows_move": "%s already knows %s.",
	"cant_learn": "%s can't learn %s.",
	"learned": "%s learned %s!",
	"wants_to_learn": "%s wants to learn %s, but it already knows four moves. Forget a move?",
	"forget_which": "Which move should be forgotten?",
	"forgot": "1, 2, and... Poof! %s forgot %s! And...",
	"did_not_learn": "%s did not learn %s.",
	"evolving": "What? %s is evolving!",
	"evolved": "Congratulations! Your %s evolved into %s!",
	"able": "ABLE",
	"not_able": "NOT ABLE",
	"learned_mark": "LEARNED",
	"already_holding": "%s is already holding %s. Swap the items?",
	"now_holding": "%s is now holding %s.",
	"took_item": "Received the %s from %s.",
}

## Steps without weak wild Pokémon; the world counts Game.flags["repel"] down.
const REPEL_STEPS := {"REPEL": 100, "SUPERREPEL": 200, "MAXREPEL": 250}


## How an item is used from the bag: "party" (on a Pokémon), "direct" (at once) or
## "none" (it cannot be used).
static func field_use(item: String) -> String:
	if Pkmn.HEAL_ITEMS.has(item) or item == "RARECANDY":
		return "party"
	if Pkmn.item_flags(item).has("EvolutionStone") or machine_move(item) != "":
		return "party"
	if REPEL_STEPS.has(item) or str(PBS.item(item).get("FieldUse", "")) == "Direct":
		return "direct"
	return "none"


## The move a TM, TR or HM teaches, "" for other items.
static func machine_move(item: String) -> String:
	return str(PBS.item(item).get("Move", ""))


## Key items, TMs and HMs cannot be held or thrown away. TRs can: they are used up like
## other items.
static func is_important(item: String) -> bool:
	return Pkmn.is_important(item)


## The note the party screen shows for a Pokémon while an item is used ("ABLE",
## "NOT ABLE", "LEARNED"); "" if the item has none.
static func annotate(item: String, p: Dictionary) -> String:
	var move := machine_move(item)
	if move != "":
		if Pkmn.knows_move(p, move):
			return TEXT["learned_mark"]
		return TEXT["able"] if Pkmn.compatible_with_move(p, move) else TEXT["not_able"]
	if Pkmn.item_flags(item).has("EvolutionStone"):
		return TEXT["able"] if Pkmn.item_evolution(p, item) != "" else TEXT["not_able"]
	return ""


## Plays a short tune of the game. Essentials keeps some of them in Audio/SE and some in
## Audio/ME, and that changed between its versions: take the file the game has.
static func jingle(sound_name: String) -> void:
	Game.audio.play_jingle(sound_name)


## Uses an item that needs no Pokémon. Returns true if it was used up.
static func use_direct(world, item: String) -> bool:
	if REPEL_STEPS.has(item):
		if int(Game.flags.get("repel", 0)) > 0:
			await world.message.show(TEXT["repel_active"])
			return false
		Game.flags["repel"] = int(REPEL_STEPS[item])
		await world.message.show(TEXT["player_used"] % Pkmn.item_name(item))
		return true
	await world.message.show(TEXT["cant_use_here"])
	return false


## Uses an item on a Pokémon. Returns true if it was used up.
static func use_on_pokemon(world, item: String, p: Dictionary) -> bool:
	var pokemon_name := Pkmn.display_name(p)

	if Pkmn.HEAL_ITEMS.has(item):
		if not Pkmn.can_use_heal(p, item):
			await world.message.show(TEXT["no_effect"])
			return false
		var healed := Pkmn.apply_heal(p, item)
		if healed > 0:
			await world.message.show(TEXT["hp_restored"] % [pokemon_name, healed])
		else:
			await world.message.show(TEXT["healthy_again"] % pokemon_name)
		return true

	if item == "RARECANDY":
		if int(p.get("level", 1)) >= 100 or Pkmn.fainted(p) or bool(p.get("egg", false)):
			await world.message.show(TEXT["no_effect"])
			return false
		await level_up(world, p)
		return true

	if Pkmn.item_flags(item).has("EvolutionStone"):
		var to := Pkmn.item_evolution(p, item)
		if to == "" or PBS.species(to).is_empty():
			await world.message.show(TEXT["no_effect"])
			return false
		await evolve(world, p, to)
		return true

	var move := machine_move(item)
	if move != "":
		var move_name := Pkmn.move_name(move)
		if Pkmn.knows_move(p, move):
			await world.message.show(TEXT["knows_move"] % [pokemon_name, move_name])
			return false
		if bool(p.get("egg", false)) or not Pkmn.compatible_with_move(p, move):
			await world.message.show(TEXT["cant_learn"] % [pokemon_name, move_name])
			return false
		var learned: bool = await learn_move(world, p, move)
		# Essentials v21: a TR is used up, a TM or HM is not
		return learned and str(PBS.item(item).get("FieldUse", "")) == "TR"

	await world.message.show(TEXT["only_in_battle"] if Pkmn.is_ball(item) else TEXT["cant_use_here"])
	return false


## Raises the level by one (Rare Candy): new moves of that level, then an evolution.
static func level_up(world, p: Dictionary) -> void:
	var old_total := Pkmn.total_hp(p)
	var level := int(p.get("level", 1)) + 1
	p["level"] = level
	p["exp"] = maxi(int(p.get("exp", 0)), Pkmn.exp_for_level(Pkmn.growth_rate(p), level))
	p["hp"] = int(p.get("hp", 0)) + Pkmn.total_hp(p) - old_total
	jingle("Pkmn level up")
	await world.message.show(TEXT["grew_to"] % [Pkmn.display_name(p), level])
	for move in Pkmn.moves_learned_at(p, level):
		await learn_move(world, p, str(move))
	var to := Pkmn.level_evolution(p)
	if to != "" and not PBS.species(to).is_empty():
		await evolve(world, p, to)


## Teaches a move; with four moves the player chooses which one to forget. Returns true
## if the Pokémon learned it.
static func learn_move(world, p: Dictionary, move: String) -> bool:
	if Pkmn.knows_move(p, move):
		return false
	var pokemon_name := Pkmn.display_name(p)
	var move_name := Pkmn.move_name(move)
	var known := Pkmn.move_ids(p)
	if known.size() < 4:
		Pkmn.learn_move(p, move)
		jingle("Pkmn move learnt")
		await world.message.show(TEXT["learned"] % [pokemon_name, move_name])
		return true
	while true:
		var forget: Variant = await world.message.show(TEXT["wants_to_learn"] % [pokemon_name, move_name],
				{"items": [TEXT["yes"], TEXT["no"]], "cancel": 2})
		if not (forget is int) or int(forget) != 0:
			await world.message.show(TEXT["did_not_learn"] % [pokemon_name, move_name])
			return false
		var items: Array = []
		for id in known:
			items.append(Pkmn.move_name(str(id)))
		items.append(TEXT["cancel"])
		var slot: Variant = await world.message.show(TEXT["forget_which"], {"items": items, "cancel": items.size()})
		if not (slot is int) or int(slot) < 0 or int(slot) >= known.size():
			continue
		Pkmn.learn_move(p, move, int(slot))
		await world.message.show(TEXT["forgot"] % [pokemon_name, items[int(slot)]])
		jingle("Pkmn move learnt")
		await world.message.show(TEXT["learned"] % [pokemon_name, move_name])
		return true
	return false


## The Pokémon becomes another species: the texts, the new entry in the Pokédex and the
## moves the new species learns at this level.
static func evolve(world, p: Dictionary, to: String) -> void:
	var before := Pkmn.display_name(p)
	await world.message.show(TEXT["evolving"] % before)
	Pkmn.evolve(p, to)
	Game.register_owned(to)
	Game.audio.play_me({"name": "Evolution success"})
	await world.message.show(TEXT["evolved"] % [before, PBS.species_name(to)])
	for move in Pkmn.moves_learned_at(p, int(p.get("level", 1))):
		await learn_move(world, p, str(move))


## Gives an item of the bag to a Pokémon to hold. If it holds one already the player is
## asked, and that item goes back into the bag. Returns true if it holds the item now.
static func give_item(world, p: Dictionary, item: String) -> bool:
	var pokemon_name := Pkmn.display_name(p)
	var held := Pkmn.held_item(p)
	if held != "":
		var swap: Variant = await world.message.show(TEXT["already_holding"] % [pokemon_name, Pkmn.item_name(held)],
				{"items": [TEXT["yes"], TEXT["no"]], "cancel": 2})
		if not (swap is int) or int(swap) != 0:
			return false
	if not Game.remove_item(item):
		return false
	if held != "":
		Game.add_item(held)
	p["item"] = item
	await world.message.show(TEXT["now_holding"] % [pokemon_name, Pkmn.item_name(item)])
	return true


## Puts the item a Pokémon holds back into the bag. Returns false if it holds none.
static func take_item(world, p: Dictionary) -> bool:
	var held := Pkmn.held_item(p)
	if held == "":
		return false
	Game.add_item(held)
	p["item"] = null
	await world.message.show(TEXT["took_item"] % [Pkmn.item_name(held), Pkmn.display_name(p)])
	return true
