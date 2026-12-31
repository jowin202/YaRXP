# Godot project exported by YaRXP

Exported with YaRXP (PBS Editor → Godot Export) from a Pokémon Essentials project, for **Godot 4.7**. Open the folder in Godot and press F5: the game starts at the start position of the project and its events run.

The runtime in `yarxp/` is an engine for Pokémon Essentials games written in GDScript. It follows RPG Maker XP and Essentials closely: 40 game ticks per second, the same event commands, the same text codes, the same movement.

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
* **Event scripts**: the Ruby snippets in events are run by a small Ruby interpreter (`ruby.gd`). The functions and objects of Essentials they use are in `bridge.gd`: `pbSet`, `pbGet`, `pbMessage`, `pbConfirmMessage`, `pbReceiveItem`, `pbItemBall`, `pbAddPokemon`, `pbTrainerName`, `pbChangePlayer`, `pbToneChangeAll`, `pbNoticePlayer`, `setTempSwitchOn`, `get_self`, `$game_switches`, `$game_variables`, `$game_player`, `$game_map`, `$player`, `$bag`, `GameData::Item` and more.
* **Player**: charsets from `PBS/metadata.txt`, turning on the spot, running (hold X with the Running Shoes), ledges, trainers that notice the player (`Trainer(3)`).
* **Screen and sound**: tone, flash, shake, pictures with their own tone, BGM, BGS, ME and SE with fading and memorize/restore (not MIDI).
* Location signs (`ShowArea` in `PBS/map_metadata.txt`).
* **Saving**: the menu button opens a small menu with *Save*. With a save game (`user://save.json`) the game asks *Continue / New Game* at the start.

Controls: arrow keys/WASD, C/Enter/Space = confirm, X/Esc = back (hold to run), Z/Shift = menu, gamepad.

## What is missing

The export does not contain the battle system and the menus of Essentials yet. Where a game needs them, it says so and goes on:

* **Battles**: a trainer battle shows a message and counts as won, so the events after it run. Wild Pokémon are announced and nothing else happens.
* **Menus**: the pause menu of Essentials, bag, party, Pokédex, summary, PC, Poké Mart, town map, the title screen. Where an event lets the player choose a Pokémon, the first one is taken.
* **Field moves** (Cut, Surf, Strength …), bicycle, fishing, planting berries, day care, minigames, the Battle Frontier.
* **Animations** ("Show Animation", rustling grass), weather, fog and panorama.
* The constants of the game's `Settings` script.

Everything the engine does not know is reported once in the output of Godot (`[YaRXP] not supported yet: …`), shown for a moment at the top of the screen (`Game.world.show_unsupported = false` switches that off) and skipped. `Game.missing_log` holds the list.

Tileset images are cut into blocks of 64 rows that lie side by side (`generated/tilesets/images/`): the images of RPG Maker XP can be taller than the textures of a graphics card.

## Your own code

Put it into your own scripts (the folder `yarxp/` is overwritten by the next export).

```gdscript
func _ready() -> void:
	Game.map_entered.connect(func(map_id: int) -> void: print("entered ", Game.map_name(map_id)))
	Game.wild_encounter.connect(_on_wild)        # species, level, encounter type: your own battle
	Game.unsupported_found.connect(func(what: String) -> void: print("missing: ", what))

	# a function for event scripts: "pbMyFunction(3)" in a Script command
	Game.world.bridge.fns["pbMyFunction"] = func(args: Array, _block: Callable) -> Variant:
		await Game.world.message.show("You passed %d." % int(args[0]))
		return true
```

State of the game: `Game.switch(id)`, `Game.set_switch(id, value)`, `Game.variable(id)`, `Game.set_variable(id, value)`, `Game.self_switch(map, event, "A")`, `Game.party`, `Game.bag`, `Game.money`, `Game.player_name`.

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

## The scripts

| Script | Content |
|---|---|
| `game.gd` | autoload `Game`: state of the game, exported data, what is missing |
| `pbs.gd` | autoload `PBS`: the PBS data |
| `world.gd` | main scene: the game tick, maps and their connections, transfers, camera |
| `map.gd`, `character.gd`, `event.gd`, `player.gd` | maps and the characters on them |
| `interpreter.gd` | the event commands |
| `ruby.gd`, `bridge.gd` | event scripts: the Ruby interpreter and the functions of Essentials |
| `message.gd`, `ui.gd` | message window, choices, number input; the drawing layer for them |
| `screen.gd` | tone, flash, shake, fade, pictures |
| `audio.gd`, `input.gd` | sound and input |
