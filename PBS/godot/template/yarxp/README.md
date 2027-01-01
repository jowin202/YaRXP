# Godot project exported by YaRXP

Exported with YaRXP (PBS Editor → Godot Export) from a Pokémon Essentials project, for **Godot 4.7**. Open the folder in Godot and press F5: the game starts at the start position of the project and its events run.

The runtime in `yarxp/` is an engine for Pokémon Essentials games written in GDScript. It follows RPG Maker XP and Essentials closely: 40 game ticks per second, the same event commands, the same text codes, the same movement. It has the battles, the pause menu with its screens, the Poké Mart and the PC.

## Folders

| Folder | Content | Written again on export |
|---|---|---|
| `yarxp/` | the engine (GDScript) | yes, always (keep your own code elsewhere) |
| `generated/maps/` | one scene per map: `Layer1`–`Layer3` (TileMapLayer) and `Events` | yes |
| `generated/tilesets/` | one TileSet per RPG Maker tileset, autotiles as animated atlases | yes |
| `data/` | JSON: maps with all event pages and commands, common events, system, map tree, tilesets, asset index | yes |
| `data/pbs/` | every PBS file as JSON (Pokémon, moves, items, trainers, encounters, …) | yes |
| `Graphics/`, `Audio/`, `Fonts/` | copied from the project (MIDI is skipped, Godot cannot play it) | changed files only |
| `project.godot` | settings, autoloads `PBS` and `Game` | only if missing |

## What runs

* **Maps** with all three layers, animated autotiles, tile priorities (y-sorted with the characters), passability, counters, ledges and bridges. Connected maps (`PBS/map_connections.txt`) are shown next to each other and you can walk across.
* **Events** as in RPG Maker XP: pages with their conditions (switches, variables, self switches and the script switches of Essentials such as `s:tsOff?("A")`), all five triggers (action, player touch, event touch, autorun, parallel), common events (called, autorun, parallel), movement types and move routes.
* **Event commands**: text with choices and number input, conditional branches, loops, labels, switches, variables, self switches, gold, transfers, event locations, map scrolling, move routes, tone, flash, shake, pictures, music and sounds, wait, erase event, common events, scripts.
* **Messages** as in Essentials: the window skin of the game, text shown letter by letter, text codes (`\PN`, `\v[1]`, `\c[2]`, `\b`, `\r`, `\G`, `\se[..]`, `\wt[..]`, `<ac>` …), choices, number input.
* **Event scripts**: the Ruby snippets in events are run by a small Ruby interpreter (`ruby.gd`). The functions and objects of Essentials they use are in `bridge.gd`: `pbSet`, `pbGet`, `pbMessage`, `pbConfirmMessage`, `pbReceiveItem`, `pbItemBall`, `pbAddPokemon`, `pbTrainerName`, `pbChangePlayer`, `pbToneChangeAll`, `pbNoticePlayer`, `TrainerBattle.start`, `WildBattle.start`, `setBattleRule`, `pbPokemonMart`, `pbPokeCenterPC`, `pbChoosePokemon`, `pbMoveTutorChoose`, `setTempSwitchOn`, `get_self`, `$game_switches`, `$game_variables`, `$game_player`, `$game_map`, `$player`, `$bag`, `GameData::Item` and more.
* **Player**: charsets from `PBS/metadata.txt`, turning on the spot, running (hold X with the Running Shoes), ledges, trainers that notice the player (`Trainer(3)`).
* **Wild Pokémon** in grass and caves from `PBS/encounters.txt`, with the tables for the time of day. The chance per step is counted as in Essentials: small right after an encounter, then growing. A Repel keeps weaker Pokémon away.
* **Battles** against wild Pokémon and trainers (`PBS/trainers.txt`), single and double, on the battle screen of Essentials with its backdrops, data boxes and menus.
  * The damage formula of generation 7 with types, same-type bonus, critical hits and stat stages. Status problems, confusion, flinching. Moves that hit several times, recoil, draining, healing, Protect, fixed damage, one-hit KO moves.
  * Items from the bag, switching, running, catching with the Poké Balls.
  * Exp. Points, level-ups, new moves, evolution after the battle, prize money. Who loses blacks out and wakes up in the last Pokémon Center (or at home).
  * Event scripts start them with `TrainerBattle.start` and `WildBattle.start` and set rules with `setBattleRule` (`"canLose"`, `"cannotRun"`, `"double"`, `"backdrop"`, `"outcomeVar"`).
* **Pause menu** (menu button): Pokédex, Pokémon, Bag, trainer card, Save.
  * **Party**: summary with two pages, switching places, giving and taking held items.
  * **Bag** with its pockets: using items (medicine, Revive, Rare Candy, evolution stones, TMs and HMs, Repel), giving them to a Pokémon, tossing them.
  * **Pokédex**: the list of the regional numbers with seen and owned Pokémon, and the entries.
* **Poké Mart** (`pbPokemonMart`): buying with a quantity, selling from the bag, the free Premier Ball for ten Poké Balls.
* **PC** in a Pokémon Center (`pbPokeCenterPC`): depositing and withdrawing Pokémon.
* **Screen and sound**: tone, flash, shake, pictures with their own tone, BGM, BGS, ME and SE with fading and memorize/restore (not MIDI).
* Location signs (`ShowArea` in `PBS/map_metadata.txt`).
* **Saving**: *Save* in the pause menu. With a save game (`user://save.json`) the game asks *Continue / New Game* at the start.

Controls: arrow keys/WASD, C/Enter/Space = confirm, X/Esc = back (hold to run), Z/Shift = menu, gamepad.

## What is missing

Where a game needs one of these, it says so and goes on:

* **In battles**:
  * Abilities (only a few that change damage are there), held items, weather, the items of trainers.
  * Moves with an effect that is not in the list above: Leech Seed, Reflect, Substitute, weather, moves that take two turns such as Fly. Such a move only does its damage. If it does no damage, it says "But nothing happened!". In Essentials v21.1 these are about 320 of the 740 moves.
  * Move animations and cries. Mega Evolution, Z-Moves and the like. Shadow Pokémon, the Safari Zone, the Bug-Catching Contest, the Battle Frontier.
* **Menus**: Pokégear, Options, the town map, the title screen of Essentials, the item storage of the PC. The Pokémon storage is a list, not boxes with wallpapers. Summary, Pokédex and trainer card are drawn with plain windows, not with the backgrounds in `Graphics/UI`.
* Trading, the move reminder, nicknames and other text input, eggs and the Day Care.
* **Field moves** (Cut, Surf, Strength …), bicycle, fishing, planting berries, minigames.
* **Animations** ("Show Animation", rustling grass), weather, fog and panorama.
* The constants of the game's `Settings` script.

Everything the engine does not know is reported once in the output of Godot (`[YaRXP] not supported yet: …`), shown for a moment at the top of the screen (`Game.world.show_unsupported = false` switches that off) and skipped. `Game.missing_log` holds the list.

Tileset images are cut into blocks of 64 rows that lie side by side (`generated/tilesets/images/`): the images of RPG Maker XP can be taller than the textures of a graphics card.

## Your own code

Put it into your own scripts (the folder `yarxp/` is overwritten by the next export).

```gdscript
func _ready() -> void:
	Game.map_entered.connect(func(map_id: int) -> void: print("entered ", Game.map_name(map_id)))
	Game.wild_encounter.connect(_on_wild)        # species, level, encounter type: your own battle, the engine starts none
	Game.unsupported_found.connect(func(what: String) -> void: print("missing: ", what))

	# a function for event scripts: "pbMyFunction(3)" in a Script command
	Game.world.bridge.fns["pbMyFunction"] = func(args: Array, _block: Callable) -> Variant:
		await Game.world.message.show("You passed %d." % int(args[0]))
		return true
```

State of the game: `Game.switch(id)`, `Game.set_switch(id, value)`, `Game.variable(id)`, `Game.set_variable(id, value)`, `Game.self_switch(map, event, "A")`, `Game.party`, `Game.box`, `Game.bag`, `Game.money`, `Game.player_name`, `Game.seen`, `Game.owned`, `Game.badges`.

The world: `Game.world.player`, `Game.world.event(id)`, `Game.world.map_id`, `Game.world.reserve_transfer(map, x, y, direction, fade)`, `await Game.world.message.show("Text")`, `await Game.world.wait(ticks)`.

PBS data:

```gdscript
PBS.species("PIKACHU")["BaseStats"]      # [35, 55, 40, 90, 50, 50]
PBS.level_up_moves("BULBASAUR")          # [[1, "TACKLE"], [1, "GROWL"], ...]
PBS.pokemon_graphic("PIKACHU", "Front")  # res://Graphics/Pokemon/Front/PIKACHU.png
PBS.trainer("CAMPER", "Liam")["Pokemon"]
PBS.encounters(5)["Land"]["slots"]
```

Note: numbers in `data/pbs/` are floats in Godot (JSON), use `int()`.

Pokémon are plain Dictionaries (`species`, `level`, `hp`, `moves`, `item` …). `pokemon.gd` makes them and knows their numbers:

```gdscript
const Pkmn := preload("res://yarxp/pokemon.gd")

var p: Dictionary = Pkmn.create("PIKACHU", 12, {"item": "ORANBERRY"})
Pkmn.total_hp(p)                         # its hit points when healthy
Pkmn.move_ids(p)                         # the ids of its moves
Game.add_pokemon(p)                      # false: the party was full, it is in the PC
```

Battles and screens. `Game.world.part("name")` loads a script of the engine. Everything here waits until the player is done:

```gdscript
var world = Game.world
var battles: GDScript = world.part("battles")
var result: String = await battles.wild_battle(world, "RATTATA", 3)       # "win", "lose", "run" or "caught"
result = await battles.trainer_battle(world, "YOUNGSTER", "Ben")

var index: int = await world.part("party").new(world, {"choose": true, "help": "Which Pokémon?"}).open()   # -1: none
var item: String = await world.part("bag").new(world, {"choose": true}).open()                            # "": none
await world.part("mart").pokemon_mart(world, ["POTION", "POKEBALL"])
await world.part("pc").pokecenter_pc(world)
```

A screen of your own extends `res://yarxp/scene.gd` (see the comment at its top): while it is open, the map stands still.

## The scripts

| Script | Content |
|---|---|
| `game.gd` | autoload `Game`: state of the game, exported data, what is missing |
| `pbs.gd` | autoload `PBS`: the PBS data |
| `world.gd` | main scene: the game tick, maps and their connections, transfers, camera |
| `map.gd`, `character.gd`, `event.gd`, `player.gd` | maps and the characters on them |
| `interpreter.gd` | the event commands |
| `ruby.gd`, `bridge.gd` | event scripts: the Ruby interpreter and the functions of Essentials |
| `pokemon.gd` | Pokémon as data: stats, moves, Exp. Points, evolution, what items do to them |
| `scene.gd` | base of the screens (menus, battle) |
| `pause.gd`, `party.gd`, `summary.gd`, `bag.gd`, `pokedex.gd` | the pause menu and its screens |
| `field_items.gd` | items used from the bag: healing, level-ups, teaching moves, evolution |
| `mart.gd`, `pc.gd` | Poké Mart, Pokémon storage |
| `battles.gd` | starts wild and trainer battles; money, blacking out, evolution afterwards |
| `battle.gd`, `battle_scene.gd` | the rules of a battle, and its screen |
| `message.gd`, `ui.gd` | message window, choices, number input; the drawing layer for them |
| `screen.gd` | tone, flash, shake, fade, pictures |
| `audio.gd`, `input.gd` | sound and input |
