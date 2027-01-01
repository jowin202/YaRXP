extends RefCounted
## Starts battles from the map and deals with what follows them, written by YaRXP: wild
## and trainer battles, the prize money, a caught Pokémon, blacking out and the
## evolutions after a battle. The engine reaches it with world.part("battles"):
##
##   var battles: GDScript = world.part("battles")
##   var result: String = await battles.wild_battle(world, "RATTATA", 3)
##   result = await battles.trainer_battle(world, "YOUNGSTER", "Ben")
##
## Both return "win", "lose", "run" or "caught". The rules for the next battle are in
## Game.battle_rules (setBattleRule in event scripts: can_lose, can_run, backdrop,
## double); the battle uses them up. The battle itself is battle.gd (the rules) and
## battle_scene.gd (the screen).

const Pkmn := preload("res://yarxp/pokemon.gd")
const Battle := preload("res://yarxp/battle.gd")
const BattleScene := preload("res://yarxp/battle_scene.gd")

const TEXT := {
	"blacked_out": "\\PN blacked out!",
	"sent_to_box": "{1} was transferred to the PC.",
	"evolving": "What? {1} is evolving!",
	"evolved": "Congratulations! Your {1} evolved into {2}!",
	"no_trainer": "the trainer {1} {2} (not in PBS/trainers.txt)",
}

## Ticks the map takes to fade in after a battle.
const FADE_IN_TICKS := 12


## A battle against a wild Pokémon. second: [species, level] of a second one (a double
## battle), [] for none.
static func wild_battle(world, species: String, level: int, second: Array = []) -> String:
	var foes: Array = [Pkmn.create(species, level)]
	if second.size() >= 2:
		foes.append(Pkmn.create(str(second[0]), int(second[1])))
	return await _run_battle(world, foes, {}, foes.size() > 1)


## A battle against a trainer of PBS/trainers.txt. second: { type, name, version } of a
## second trainer (a double battle against both), {} for none.
static func trainer_battle(world, type: String, name: String, version: int = 0, second: Dictionary = {}) -> String:
	var data := _trainer_data(type, name, version)
	if data.is_empty():
		Game.battle_rules.clear()
		Game.unsupported(Battle.fill(TEXT["no_trainer"], [type, name]))
		return "win"
	var party := _trainer_party(data, name)
	var trainer := {"type": type, "name": name, "lose_text": str(data.get("LoseText", "..."))}
	var both := false
	if not second.is_empty():
		var type2 := str(second.get("type", ""))
		var name2 := str(second.get("name", ""))
		var data2 := _trainer_data(type2, name2, int(second.get("version", 0)))
		if data2.is_empty():
			Game.unsupported(Battle.fill(TEXT["no_trainer"], [type2, name2]))
		else:
			both = true
			trainer["name2"] = "%s %s" % [str(PBS.trainer_type(type2).get("Name", type2)), name2]
			# their Pokémon take turns, so each trainer has one out at the start
			var party2 := _trainer_party(data2, name2)
			var merged: Array = []
			for i in maxi(party.size(), party2.size()):
				if i < party.size():
					merged.append(party[i])
				if i < party2.size():
					merged.append(party2[i])
			party = merged
	return await _run_battle(world, party, trainer, both)


## The player has lost: half the money is gone, the party is healed, and the player is
## taken to the last Pokémon Center (or home).
static func blackout(world) -> void:
	await world.message.show(TEXT["blacked_out"])
	@warning_ignore("integer_division")
	Game.money = Game.money / 2
	Game.heal_party()
	var c: Dictionary = Game.pokecenter
	if c.has("map"):
		var dir := int(c.get("dir", 2))
		world.reserve_transfer(int(c["map"]), int(c.get("x", 0)), int(c.get("y", 0)), dir if dir > 0 else 2, true)
		return
	var home: Variant = PBS.metadata_value("Home")
	if home is Array and home.size() >= 3:
		world.reserve_transfer(int(home[0]), int(home[1]), int(home[2]), int(home[3]) if home.size() > 3 else 2, true)


## The Pokémon of the party that can evolve do so (after a battle that was not lost).
## levels_before: the levels of the party before the battle. As in Essentials only a
## Pokémon whose level rose in the battle evolves; without the list all are checked.
static func check_evolutions(world, levels_before: Array = []) -> void:
	for i in Game.party.size():
		var p: Variant = Game.party[i]
		if not (p is Dictionary) or not Pkmn.able(p):
			continue
		if i < levels_before.size() and int(p.get("level", 1)) <= int(levels_before[i]):
			continue
		var to := Pkmn.level_evolution(p)
		if to == "" or PBS.species(to).is_empty():
			continue
		var before := Pkmn.display_name(p)
		await world.message.show(Battle.fill(TEXT["evolving"], [before]))
		Pkmn.evolve(p, to)
		Game.register_owned(to)
		Game.audio.play_me({"name": "Evolution success"})
		await world.message.show(Battle.fill(TEXT["evolved"], [before, PBS.species_name(to)]))


# ---------------------------------------------------------------------------

## A trainer of PBS/trainers.txt; a version that does not exist gives the first one.
static func _trainer_data(type: String, name: String, version: int) -> Dictionary:
	var data: Dictionary = PBS.trainer(type, name, version)
	if data.is_empty() and version > 0:
		data = PBS.trainer(type, name, 0)
	return data


static func _trainer_party(data: Dictionary, name: String) -> Array:
	var out: Array = []
	for tp in Pkmn.as_list(data.get("Pokemon")):
		if tp is Dictionary:
			out.append(Pkmn.create_for_trainer(tp, name))
	return out


## The backdrop of the current map: BattleBack of PBS/map_metadata.txt, else by its kind.
static func _backdrop(world) -> String:
	var meta: Dictionary = PBS.map_metadata(world.map_id)
	var named := str(meta.get("BattleBack", ""))
	if named != "":
		return named
	var environment := str(meta.get("Environment", "")).to_lower()
	if environment.contains("cave"):
		return "cave1"
	if environment.contains("forest"):
		return "forest"
	return "field" if meta.get("Outdoor", false) == true else "indoor1"


## The name of a music file: a setting of PBS/metadata.txt may be a list (name, volume, pitch).
static func _audio_name(v: Variant, fallback: String) -> String:
	var list := Pkmn.as_list(v)
	return str(list[0]) if not list.is_empty() and str(list[0]) != "" else fallback


## trainer: {} (wild) or { type, name, lose_text, name2 (title of a second trainer) }.
static func _run_battle(world, foe_party: Array, trainer: Dictionary, force_double: bool) -> String:
	var rules: Dictionary = Game.battle_rules.duplicate()
	Game.battle_rules.clear()
	var party: Array = Game.party
	if Pkmn.first_able(party) < 0 or foe_party.is_empty():
		return "win"  # no Pokémon, no battle
	for p in foe_party:
		Game.register_seen(str(p.get("species", "")))

	var wild := trainer.is_empty()
	var type_id := str(trainer.get("type", ""))
	var type_data: Dictionary = PBS.trainer_type(type_id) if not wild else {}
	var backdrop := str(rules.get("backdrop", ""))
	var victory := _audio_name(PBS.metadata_value("WildVictoryBGM"), "Battle victory wild")
	if not wild:
		victory = _audio_name(type_data.get("VictoryBGM"), _audio_name(PBS.metadata_value("TrainerVictoryBGM"), "Battle victory trainer"))
	var scene = BattleScene.new(world, {
		"backdrop": backdrop if backdrop != "" else _backdrop(world),
		"trainer_type": type_id,
		"player_trainer_type": str(PBS.player_metadata(maxi(1, Game.player_id)).get("TrainerType", "POKEMONTRAINER_Red")),
		"victory_bgm": victory,
	})
	var can_lose: bool = rules.get("can_lose", false) == true
	var setup := {
		"party": party, "foe_party": foe_party, "player_name": Game.player_name,
		"can_lose": can_lose, "double": force_double or rules.get("double", false) == true,
	}
	if rules.has("can_run"):
		setup["can_run"] = rules["can_run"] == true
	if not wild:
		setup["trainer"] = {
			"name": str(trainer.get("name", "")), "type": type_id, "type_name": str(type_data.get("Name", type_id)),
			"base_money": int(type_data.get("BaseMoney", 30)), "lose_text": str(trainer.get("lose_text", "...")),
		}
		setup["trainer2_name"] = str(trainer.get("name2", ""))
	var battle = Battle.new(setup, scene)

	# The music of the battle. Afterwards the music from before plays again; where that
	# was the theme of the trainer who challenged the player, the music of the map.
	var audio = Game.audio
	var resume: Variant = audio.current_bgm()
	var intro := str(type_data.get("IntroBGM", ""))
	if intro != "" and audio.bgm_name() == intro:
		var m = world.current_map()
		resume = m.data.get("bgm") if m != null and m.data.get("autoplay_bgm", false) == true else null
	var bgm := _audio_name(PBS.metadata_value("WildBattleBGM"), "Battle wild")
	if not wild:
		bgm = _audio_name(type_data.get("BattleBGM"), _audio_name(PBS.metadata_value("TrainerBattleBGM"), "Battle trainer"))
	audio.play_bgm({"name": bgm})

	var outdoor: bool = PBS.map_metadata(world.map_id).get("Outdoor", false) == true
	await BattleScene.Transition.new(world, "trainer" if not wild else "wild" if outdoor else "wild_indoor").open()
	var levels_before: Array = party.map(func(p: Variant) -> int: return int(p.get("level", 1)) if p is Dictionary else 0)
	var result: String = await scene.play(battle)
	# the screen of the battle ended black: the map comes back out of black
	world.screen.set_fade(1.0)
	world.screen.fade_in(FADE_IN_TICKS)

	Game.money += int(battle.money_won)
	for p in party:
		if int(p.get("hp", 0)) > 0 and str(p.get("status", "NONE")) == "NONE":
			p["status_count"] = 0
	audio.play_bgm(resume)

	if result == "caught" and battle.caught_pokemon is Dictionary:
		var caught: Dictionary = battle.caught_pokemon
		caught["ot"] = Game.player_name
		if not Game.add_pokemon(caught):
			await world.message.show(Battle.fill(TEXT["sent_to_box"], [Pkmn.display_name(caught)]))
	if result == "lose":
		if can_lose:
			Game.heal_party()
		else:
			await blackout(world)
	else:
		# a caught Pokémon is the last of the party: it has no level from before
		await check_evolutions(world, levels_before)
	return result
