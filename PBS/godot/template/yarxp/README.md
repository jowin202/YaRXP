# Godot project exported by YaRXP

Exported with YaRXP (PBS Editor → Godot Export) from an RPG Maker XP / Pokémon Essentials project, for **Godot 4.7**. Open the folder in Godot and press F5. You can walk around the start map, enter connected maps and use doors. Wild Pokémon appear in grass.

## Folders

| Folder | Content | Written again on export |
|---|---|---|
| `yarxp/` | runtime scripts (world, map, player, events, PBS access) | yes, always (keep your own code elsewhere) |
| `generated/maps/` | one scene per map: `Layer1`–`Layer3` (TileMapLayer) and `Events` | yes |
| `generated/tilesets/` | one TileSet per RPG Maker tileset, autotiles as animated atlases | yes |
| `data/` | JSON: maps with all event pages and commands, system, map tree, tilesets, asset index | yes |
| `data/pbs/` | every PBS file as JSON (Pokémon, moves, items, trainers, encounters, …) | yes |
| `Graphics/`, `Audio/`, `Fonts/` | copied from the project (MIDI is skipped, Godot cannot play it) | changed files only |
| `project.godot` | settings, autoloads `PBS` and `Game` | only if missing |

## What works

* Maps with all three layers, autotiles (animated), tile priorities (y-sorted with the characters) and passability. Every tile has the custom data `passage`, `priority` and `terrain_tag`.
* Player with the charsets from `PBS/metadata.txt` (`WalkCharset`, `RunCharset`), running with X/Shift.
* Events with the active page (switches, variables, self switches), graphic, random movement.
* Map connections from `PBS/map_connections.txt`: connected maps are shown next to each other and you can walk across.
* Map names and location signs from `PBS/map_metadata.txt`, map music (not MIDI).
* Wild encounters from `PBS/encounters.txt` (Land on grass tags, Cave everywhere, time of day variants).
* "Transfer Player" and the first "Show Text" of an event page.

Controls: arrow keys/WASD, C/Enter/Space = action, X/Shift = run, gamepad.

## Your own code

Event commands are exported but not interpreted. Connect to the signals of `Game`:

```gdscript
func _ready() -> void:
	Game.event_triggered.connect(_on_event)   # event node, page with "list"
	Game.wild_encounter.connect(_on_wild)     # species, level, encounter type

func _on_event(event: Node, page: Dictionary) -> void:
	for cmd in page["list"]:
		print(cmd["code"], cmd["parameters"])
```

As soon as something is connected to `event_triggered`, the built-in message is no longer shown (set `Game.builtin_transfer = false` if you also handle transfers). The same applies to `wild_encounter`.

PBS data:

```gdscript
PBS.species("PIKACHU")["BaseStats"]      # [35, 55, 40, 90, 50, 50]
PBS.level_up_moves("BULBASAUR")          # [[1, "TACKLE"], [1, "GROWL"], ...]
PBS.pokemon_graphic("PIKACHU", "Front")  # res://Graphics/Pokemon/Front/PIKACHU.png
PBS.trainer("CAMPER", "Liam")["Pokemon"]
PBS.encounters(5)["Land"]["slots"]
```

Note: JSON numbers are floats in Godot, use `int()`.
