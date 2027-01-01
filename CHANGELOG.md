# Changelog

## Tileset image editor

*Edit Image...* in the tileset editor changes the image of a tileset directly. The maps and events that use it are adjusted.

- **Delete** tiles and leave blank ones, or delete them and close the gap. Delete, insert and append rows, and remove empty rows.
- **Move** tiles by dragging them. They swap places with the tiles at the target, so nothing gets lost.
- **Replace** graphics from the clipboard or an image file, and copy or export tiles for other programs.
- **Draw** single pixels with a pencil and an eraser, **fill** an area of one color (also across tiles, with Shift only inside the tile), and pick colors from the image.
- See which maps and events use the selected tiles, mark unused tiles or select all of them.
- Show the tile ids on the tiles. The tileset editor itself has a *Tile ID* view too, and shows the id of the tile under the mouse.
- Undo and redo, up to 200 steps.

The image is only overwritten after a confirmation. It lists all tilesets with this image and all affected maps, the cells that become empty and the events that lose their graphic.

Passage, priority, bush, counter and terrain flags move with their tiles. This includes all other tilesets that use the same image. Cells and event graphics with a deleted tile become empty.

What was opened or copied before follows too: an event window that is still open gets the new tile id of its graphic, a copied map gets the new tile ids and a copied tileset the new flags, so they can be saved and pasted afterwards. The windows *Import* and *Import Screenshot* keep their adjusted tiles, corrections by hand and results with the new tile ids. A tile that was deleted counts as missing there again, and a comparison that was still running has to be started again.

An image that is wider than a tileset (256 pixels) can still be pasted or appended. A question says that only its left 8 columns of tiles are used.

The project is saved together with the image, because both only fit together. If something cannot be written, all files go back to their old state. The old image, tilesets and maps are kept in the folder *Tileset Backups* of the project (this can be switched off in the confirmation).

Only PNG images in the project folder can be edited.

## Map editor

### Change Size

*Map → Change Size...* replaces the eight menu entries *Extend* and *Crop*. One dialog adds or removes columns and rows at all four sides, with a preview of the new map.

Columns at the left or rows at the top give everything on the map new coordinates. Before, only the events of the map moved, and every teleport to the map led to another tile. Now the dialog lists the positions on this map that are stored in other places, with their old and new value, and moves them along:

- the starting position of the party
- *Transfer Player* to this map, in the events of all maps, in common events and in battle events
- *Set Event Location* in the events of this map

Moving them is a choice. Each group has a check box, and one box switches all of them off: then only the map changes.

- A position on a removed tile is shown in red. It points outside of the map afterwards. The dialog also says how many events are deleted with their tiles.
- Undo takes back the new size together with the moved positions, also after the project was saved. The undo steps of other maps keep the moved positions.
- Event windows and the database have to be closed before: they work on a copy and would write back the old positions.
- Not found: positions that come from variables or from scripts.
- The shortcuts of *Extend* and *Crop* are gone with their entries. *Shift* is unchanged.

Only in projects of Pokémon Essentials, the list also has the map connections (`PBS/map_connections.txt` and `Data/map_connections.dat`), `Home` and `HealingSpot` (`metadata.txt`, `map_metadata.txt`) and the fly targets of `town_map.txt`. In these files only the numbers are replaced, comments and layout stay. They are written when the project is saved, like all other data. The PBS editor has to be closed before, and it asks to save first when a move is not written yet.

### Flood fill

Flood fill has a button in the toolbar, between the pen and the selection, with its own icon. Before, it was only in the *Draw* menu.

## Pokémon Essentials

Pokémon Essentials is not a part of RPG Maker XP. *Editors → PBS Editor* is in the menu only if the open project is one of Pokémon Essentials: it has a `PBS` folder or compiled PBS data (`Data/*.dat`). In any other project nothing of it is shown, read or written.

The Godot export is a tool of the PBS editor, so it is hidden with it in other projects.

### Web export

The built-in engine of Essentials Web is the version of 2026-12-26 (before: 2026-12-19). New in the engine:

- The arrow key pressed last decides the direction, as in Essentials. Keys no longer stay pressed after switching to another window or pressing Cmd.
- Field moves ask for the badges the game's Settings name (`BADGE_FOR_CUT` ..., `FIELD_MOVES_COUNT_BADGES`). A missing badge has its own message.
- Where the browser allows sound without a key press, the title music plays at once.

New in the export, as in `pkmn2web`:

- **Files that are not part of the game are left out:** hidden files and folders (`.git`, `.github`, `.env` ...), documents in the main folder (`README.md` ...) and the helper files of the Essentials kit (`townmapgen.html`, `mkxp.json` ...). More can be listed in a file `.pkmn2webignore` in the game folder, one pattern per line as in `.gitignore`. The log says how many files the list leaves out. The rules also apply to *Play Project* and the watch mode.
- **Icon:** an `icon.ico`, `icon.png` or `icon.svg` in the game folder becomes the icon in the browser tab (`favicon.*` next to `index.html`). *Play Project* shows it too.
- **ZIP:** maps, scripts and other data are compressed, images and music are stored as they are. The ZIP of the example game of Essentials is 83 MB, before 90 MB.

### Godot export

*PBS Editor → Godot Export* now makes a Godot 4.7 project that runs the game. Before, the exported project showed the maps and let the player walk, but no event did anything. Now you open the folder in Godot, press F5, and the game starts with its intro.

The exported project contains an engine for Pokémon Essentials games, written in GDScript (folder `yarxp`). It works like RPG Maker XP and Essentials, with 40 game ticks per second:

- **Events** with their pages and conditions (also the script switches of Essentials, e.g. `s:tsOff?("A")`), all five triggers, common events, movement types and move routes.
- **Event commands**: text, choices, number input, branches, loops, labels, switches, variables, self switches, transfers, event locations, map scrolling, move routes, tone, flash, shake, pictures, music and sounds, wait, scripts.
- **Messages** in the window skin of the game, shown letter by letter, with the text codes of Essentials (`\PN`, `\v[1]`, `\c[2]`, `\b`, `\r`, `<ac>` ...).
- **Event scripts**: a small Ruby interpreter runs the Ruby snippets of the events. The functions and objects of Essentials they call are written in GDScript: `pbSet`, `pbGet`, `pbReceiveItem`, `pbItemBall`, `pbAddPokemon`, `pbTrainerName`, `pbChangePlayer`, `TrainerBattle.start`, `WildBattle.start`, `setBattleRule`, `pbPokemonMart`, `pbPokeCenterPC`, `pbChoosePokemon`, `pbMoveTutorChoose`, `setTempSwitchOn`, `rename_choice`, `get_self`, `$game_switches`, `$player`, `$bag`, `GameData::Item` and more. Script commands that follow each other are one script, as in Essentials.
- Map connections, ledges, running with the Running Shoes, trainers that notice the player, location signs.
- **Wild Pokémon** in grass and caves, with the chance per step counted as in Essentials. A Repel keeps weaker Pokémon away.
- **Battles** against wild Pokémon and trainers, single and double, on the battle screen of Essentials:
  - damage with types, same-type bonus, critical hits and stat stages; status problems, confusion, flinching; moves that hit several times, recoil, draining, healing, Protect;
  - items from the bag, switching, running, catching;
  - Exp. Points, level-ups, new moves, evolution after the battle, prize money. Who loses blacks out and wakes up in the last Pokémon Center.
- **Pause menu** with Pokédex, Pokémon, Bag, trainer card and Save:
  - the party with the summary, switching places, giving and taking held items;
  - the bag with its pockets: items can be used (medicine, Revive, Rare Candy, evolution stones, TMs and HMs, Repel), given to a Pokémon and tossed;
  - the Pokédex with its list and entries.
- **Poké Mart**: buying with a quantity and selling from the bag. **PC** of the Pokémon Centers: depositing and withdrawing Pokémon.
- **Saving** from the pause menu. With a save game, the game asks *Continue / New Game* at the start.

Not in the export yet:

- In battles: abilities, held items, weather, move animations. Moves with an effect of their own beyond the list above (Leech Seed, Reflect, Substitute, moves that take two turns ...) only do their damage or say that nothing happened. In Essentials v21.1 these are about 320 of the 740 moves.
- The Pokégear, the options, the town map and the title screen of Essentials, the item storage of the PC. The Pokémon storage is a list, not boxes.
- Trading, the move reminder, text input for nicknames, eggs and the Day Care.
- Field moves, bicycle, fishing, minigames, animations and weather on the map.

Where a game needs one of them, it says so and goes on. Everything that is missing is also listed in the output of Godot.

Also new in the exported files:

- Common events are exported (`data/common_events.json`), and the sounds of the interface in `data/system.json`.
- Tileset images are cut into blocks of 64 rows that lie side by side. The outdoor tileset of Essentials is 16064 pixels tall. Godot could not show it, and the outdoor maps stayed black.
- The player has no graphic until the intro chooses a character (`pbChangePlayer`), as in Essentials.

Tested with the example game of Pokémon Essentials v21.1: the intro and the first maps are played by a script, and every event of all 69 maps is started once, with the battles, shops and menus it opens (764 events, about 20 battles), without a script error. About 1000 more automatic checks cover the battle rules, the battle screen, the menus, the shop and the PC.

For developers: the code for Pokémon Essentials is in the folder `PBS`. The few places outside of it are marked with the words `POKEMON ESSENTIALS ONLY`.

## Fixes

- Graphics and audio files with `[`, `*` or `?` in their name are found. Before, a tileset named *Town [old]* showed no image, because the name was read as a search pattern.

## X-mas Update 2026 (2026-12-24)

This update makes event command lists work with whole commands and blocks. It also stops dialogs from silently changing commands when they are only opened and confirmed. It fixes memory leaks and a crash, and makes the map editor faster.

### Event command lists

This applies to the command lists of event pages, common events and troop pages.

**Blocks stay intact**

- A selection always covers whole commands. Selecting one line of a block (Conditional Branch, Show Choices, Loop, Battle Processing) selects the whole block: its head, every branch and its end. A single *Branch End*, *Else* or *When* line can no longer be deleted on its own.
- Lines that belong to a command move, copy and delete together with it: the text lines of *Show Text*, *Comment* and *Script*, and the steps of a *Set Move Route*.
- The empty line at the end of a branch and at the end of the list cannot be deleted.

**Inserting**

A new command (the *Add Command* button, the Insert key or a double-click on an empty line) goes above the current line, with the indentation of that place:

| Current line | New command goes |
|---|---|
| an ordinary command | above it |
| *Else*, *When [...]* or *When Cancel* | to the first line of that branch |
| *Branch End* | to the end of the last branch |
| a text, script or move route line | above the whole command |

Double-clicking a *Branch End*, *Else* or text line edits the command it belongs to.

**Moving**

*Move Up* and *Move Down* (Alt+Up and Alt+Down) move the selected commands as a unit. They swap places with the neighbouring command. When they reach a block, they move into it (to its first or last branch) or out of it, and the indentation is adjusted.

**Copying and pasting**

- Copy and Cut take whole commands. Paste fits the indentation to the place where the commands are inserted.
- Copied commands are also put on the system clipboard as event script text, so they can be pasted into a text editor.
- Cut only deletes what could actually be copied.

**Undo and the context menu**

- The list has its own undo and redo, up to 200 steps. A change made in a command dialog is one step. Reloading a page from YAML can also be undone.
- A context menu offers every action: Insert, Edit, Cut, Copy, Paste, Delete, Move Up, Move Down, Select All, Undo and Redo.

**Shortcuts**

| Key | Action |
|---|---|
| Insert | Insert command |
| Enter, Return, Space | Edit command |
| Delete, Backspace | Delete |
| Ctrl+X, Ctrl+C, Ctrl+V | Cut, copy, paste |
| Alt+Up, Alt+Down | Move up or down |
| Ctrl+A | Select all |
| Ctrl+Z, Ctrl+Y or Ctrl+Shift+Z | Undo, redo |

On macOS, use Cmd instead of Ctrl.

**Editing block commands keeps their content**

- *Conditional Branch*: switching *Else* on adds an empty Else branch. Switching it off removes the Else branch together with its commands.
- *Show Choices*: every remaining choice keeps the commands of its branch. A *When Cancel* branch is kept or added when cancelling branches.
- *Battle Processing*: the *Escape* and *Lose* branches are added or removed, and the commands of the remaining branches stay.
- *Show Text*, *Comment* and *Script*: an empty text becomes one empty line.
- Common events and troop pages now have an *Add Command* button.

### Opening and confirming a dialog no longer changes the command

Opening a command dialog and clicking OK without changing anything now leaves the command as it was. This was checked on about 100,900 commands, see the last section. Before, these cases changed or lost data:

- **Common events and troop pages:** changes made in their command lists were not stored, so they were lost.
- **Switches and variables:** an ID beyond the list of names became 0. This happened in every switch or variable selector and in event page conditions.
- **Database references:** an item, weapon, armor, actor, skill, state, troop, animation, class, enemy, common event or tileset that no longer exists in the database became 0. Such IDs now show as numbered entries and are kept.
- **Events:** an event that is not on the map became the player. This could be an event that was deleted, or one from another map while a common event is edited. It affected *Set Move Route*, *Conditional Branch*, *Control Variables*, *Set Event Location* and *Show Animation*. Such events are now kept as "(not on this map)".
- **Number limits:** values above 99 were cut to 99, and negative values were cut to 0. This hit the variable constant and gold in *Conditional Branch*, and the constant and random range in *Control Variables*. These now allow ±99,999,999, gold up to 9,999,999, and seconds 0–59. Event page variable conditions now allow ±99,999,999.
- **Show Choices:** extra parameters written by other tools, and choices beyond the fourth, are kept.
- **Change Equipment:** equipment the actor's class cannot equip is kept.
- **Audio and graphics not in the project folder** (for example from the RTP):
  - The audio dialog did nothing on OK. The file now shows as "(not in the folder)" and is kept.
  - The image dialog turned such a file into "(None)". It now keeps it the same way.
- **Weather (Pokémon Essentials types 4–8):** the dialog dropped a parameter, so the power took the place of the type. These types are now kept and named: Blizzard, Sandstorm, Heavy Rain, Sun and Fog.
- **Set Move Route:** when the lines that show the route steps are missing in the data, they are added. The game ignores these lines.

### Stability and memory

- **Crash fix:** event pages using Essentials weather types 4–8 could crash YaRXP when opened. In general, a value that a command's text does not know now shows as `[n]` instead of reading past the end of a table.
- **Memory leaks:**
  - Closed dialogs are now freed. Before, every opened dialog stayed in memory until YaRXP was closed, including its switch and variable lists. Memory grew with every dialog, to several GB in long sessions.
  - This covers the event dialog with all its pages, every event command dialog, the command chooser, the audio, image and graphic pickers, map properties, search, the map location finder, and the sub-dialogs of the database editors.
  - The troop editor no longer keeps the pages of previously shown troops.
- **Script editor:**
  - Viewing a script no longer writes it back into the database. Before, just browsing scripts changed `Scripts.rxdata`.
  - Scripts are shown as plain text, so a script that looks like HTML is no longer changed on save.
  - Exporting scripts handles names with characters that are not allowed in file names, such as `/` or `:`, and reports files that could not be written.

### Map editor

- **Flood fill:**
  - The tool fills the connected area of equal tiles on the current layer with the selected tile or tile pattern. Autotiles count as equal by their kind.
  - The pattern repeats from the clicked tile, and autotile borders are adjusted. One fill is one undo step.
  - A right click picks tiles, like with the pen.
- **Toolbar:** the toolbar and the menu now follow the current mode, for example when picking a tile switches to the pen.
- **Selections:**
  - Lifting tiles makes the undo step, so undo restores the map from before the move.
  - A click without dragging only deselects.
  - Saving or closing with lifted or pasted tiles that are not put down no longer leaves a hole in the map.
  - Shift, extend, crop, changing the map and exporting put such tiles down first.
- **Speed:**
  - Maps draw about 2–2.5 times faster, with identical pixels. Tiles come straight from the tileset image, and the map data, events and start position are looked up once per redraw instead of once per tile. In event mode, a redraw no longer searches all events for every tile.
  - The pen is about 3–4 times faster, because a stroke no longer copies the map data.
  - Changing the map size takes linear time instead of quadratic time in the map size.
  - Autotile borders are computed without creating images.

### For developers

- `events/eventstructure.h/.cpp` contains the new `EventStructure` class. It reads the indent-based structure of a command list: commands, continuation lines, branch headers, ends and empty lines. It is used for selections, the insert position, moving, copy checks and the block dialogs.
- `RPGEventListController` was rewritten:
  - It has the actions, the context menu and undo.
  - It emits `changed()` after edits, which common events and troops use to store the list.
  - It takes a parent object.
- `RPGDB::select_id()` and `RPGDB::select_event()` select an ID in a combo box and keep IDs that the box does not contain.
- Dialogs that are opened with `show()` set `Qt::WA_DeleteOnClose` in their constructor. Create them with `new` and do not use the pointer after the dialog has closed.
- `MapView::paintEvent()` fills a per-redraw cache in `tile_options`, which `MapTile::paint()` uses. `scene()->render()`, used by *Save Map Pic*, still works without the cache.
- Other additions: `MapView::commit_selection()`, `MapView::mode_changed()`, `UndoDB::drop_if_top()`, `Autotileset::get_id_by_neighbourhood()` (now static), and `RPGMapController::flood_fill()`.
- Build warnings: `Q_OS_MAC` is replaced by `Q_OS_MACOS`, and a missing `override` was added.

### How this was tested

An offscreen test program ran these checks on copies of seven RPG Maker XP projects: Pokémon Essentials and Pokémon fan games.

| Check | What it covered | Result |
|---|---|---|
| Block structure | about 36,000 command lists and 680,000 moves | all stayed consistent, every move could be undone |
| Command list edits | about 2,200 lists and 395,000 random edits | no errors |
| Event pages | about 29,700 pages opened and confirmed | none changed |
| Command dialogs | about 100,900 dialogs opened and confirmed with OK | none changed, apart from the *Set Move Route* step lines that were added once |
| Event dialogs | 2,547 opened and closed | all unchanged and freed; additionally checked under macOS Guard Malloc |
| Map drawing | about 3,400 images | pixel-identical to the old drawing code |
| Map resizing | about 3,400 resizes | identical to the old algorithm |
| Pen and flood fill | pen strokes and flood fills | pen identical to the old code; flood fills correct |
| Selections | lift, move, delete, shift, pen and flood fill, each followed by undo | all restored the original map |
