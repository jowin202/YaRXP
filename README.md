# Yet Another RPGMaker XP (YaRXP)

[![Windows Build](https://github.com/jowin202/YaRXP/actions/workflows/windows-build.yml/badge.svg)](https://github.com/jowin202/YaRXP/actions/workflows/windows-build.yml)
[![Linux Build](https://github.com/jowin202/YaRXP/actions/workflows/linux-build.yml/badge.svg)](https://github.com/jowin202/YaRXP/actions/workflows/linux-build.yml)
[![macOS Build](https://github.com/jowin202/YaRXP/actions/workflows/macos-build.yml/badge.svg)](https://github.com/jowin202/YaRXP/actions/workflows/macos-build.yml)

YaRXP is a cross-platform, open-source editor for **RPG Maker XP** projects, built with C++ and the Qt framework. It allows you to open, edit, and save RPG Maker XP game projects without needing the original RPG Maker XP application.

📖 **User manual:** [manual/yarxp_manual.pdf](manual/yarxp_manual.pdf) — a complete guide with screenshots (LaTeX sources in [manual/](manual/)).

---

## Table of Contents

- [Documentation](#documentation)
- [Features](#features)
- [Architecture Overview](#architecture-overview)
- [Prerequisites](#prerequisites)
- [Building](#building)
- [Usage](#usage)
- [Project Structure](#project-structure)
- [RPG Maker XP Data Format](#rpg-maker-xp-data-format)
- [Export](#export)
- [Import](#import)
- [Contributing](#contributing)
- [License](#license)

---

## Documentation

The [YaRXP User Manual (PDF)](manual/yarxp_manual.pdf) explains every feature of the editor: the map editor, events, all database editors, importing (RGSSAD archives, maps from other projects, screenshots), AI-assisted map editing and keyboard shortcuts.

The manual is written in LaTeX. Its screenshots show *Greenvale*, a small demo project whose graphics and data are generated entirely by scripts in `manual/demo/` (no third-party assets). To rebuild everything:

```bash
cd manual
./screenshots/make_screenshots.sh   # builds the demo project and captures the screenshots
make                                # builds yarxp_manual.pdf (requires latexmk)
```

---

## Features

### Map Editor
- Visual tile-based map editor with three independent layers
- Multiple editing modes: pen (draw), selection (copy/paste/delete), and event placement
- Tileset viewer with multi-tile selection support
- Autotile support with automatic border calculation
- Map manipulation tools: shift, and a size dialog that adds or removes tiles at every side and moves teleports, the starting position and other stored positions along
- Undo/redo support for all map operations
- Zoom in/out for detailed editing

### Data Editors
Full editors for all RPG Maker XP database entries:

| Category | Description |
|---|---|
| **Actors** | Character stats, level curves, equipment slots, graphics |
| **Classes** | Character classes with skill learning schedules |
| **Skills** | Battle and menu skills with effect parameters |
| **Items** | Consumable and key items |
| **Weapons** | Weapon definitions with stat modifiers |
| **Armors** | Armor and accessories with stat modifiers |
| **Enemies** | Enemy stats, AI actions, and loot |
| **Troops** | Battle groups and encounter conditions |
| **States** | Status conditions (poison, sleep, etc.) |
| **Animations** | Frame-by-frame battle animation editor |
| **Tilesets** | Tileset passability and terrain tag configuration |
| **Common Events** | Reusable event scripts |
| **System** | Global game settings (title, currency, starting position, etc.) |
| **Scripts** | Script editor with syntax highlighting |

### Event System
- Over 100 individual event command types, each with a dedicated editor dialog
- Color-coded event list display for quick readability
- Conditional branches, loops, and page switching
- Full coverage of RPG Maker XP's event command set

### Map Management
- Hierarchical map tree with drag-and-drop reordering
- Map properties dialog (name, tileset, size, BGM, fog, panorama)
- Context menus for quick map operations (add, delete, duplicate, copy/paste)

### Import & Export
- **Import:** Decrypt and extract RGSSAD archives (the encrypted project format used by some RPG Maker XP distributions)
- **Godot Export:** Turn a Pokémon Essentials game into a [Godot Engine](https://godotengine.org/) 4.7 project that runs its maps, events, battles and menus, with an engine in GDScript (PBS Editor → Godot Export)
- **Web Export:** Play Pokémon Essentials games in the browser with the Essentials Web engine, as a folder or a ZIP for itch.io, with a local test server and live reload (PBS Editor → Web Export)

The PBS Editor is in the *Editors* menu only if the open project is one of Pokémon Essentials (a `PBS` folder or compiled PBS data in `Data`).

---

## Architecture Overview

YaRXP follows a layered, MVC-inspired architecture:

```
┌────────────────────────────────────────────────────┐
│                 Qt Application                     │
│              MainWindow / Menus / Toolbars         │
└──────────────┬────────────────┬────────────────────┘
               │                │
   ┌───────────▼──────┐  ┌──────▼───────────┐
   │    Map Editor    │  │   Data Editors   │
   │  (viewer/)       │  │   (editors/)     │
   │  MapView         │  │   DataEditor     │
   │  TilesetView     │  │   14 sub-editors │
   └───────────┬──────┘  └──────┬───────────┘
               │                │
               └───────┬────────┘
                       │
          ┌────────────▼────────────┐
          │          RPGDB          │
          │   Central Database      │
          │  (RXIO2/rpgdb.h/.cpp)   │
          └────────────┬────────────┘
                       │
      ┌────────────────┼──────────────────┐
      │                │                  │
 ┌────▼─────┐   ┌───────▼──────┐   ┌──────▼────┐
 │  Parser  │   │  Controllers │   │  Factory  │
 │  Writer  │   │  (RPGEditor  │   │  (object  │
 │  RGSSAD  │   │   RPGMap     │   │  creation)│
 │  (I/O)   │   │   RPGMapInfo)│   └───────────┘
 └──────────┘   └──────────────┘
```

### Core Layers

| Layer | Location | Responsibility |
|---|---|---|
| **UI** | `mainwindow.*`, `viewer/`, `editors/`, `events/`, `dialogs/` | All Qt widgets, rendering, and user interaction |
| **Controllers** | `RXIO2/rpg*controller.*` | Bridge between UI and data; handle selection, modification, signals |
| **Database** | `RXIO2/rpgdb.*` | Central store for all project data; loads/saves all `.rxdata` files |
| **I/O** | `RXIO2/parser.*`, `RXIO2/writer.*`, `RXIO2/iorgssad.*` | Binary `.rxdata` parsing/writing, RGSSAD decryption |
| **Factory** | `RXIO2/factory.*` | Creates new game objects with correct default values |

### Key Components

- **`RPGDB`** — The central database object. Reads all RPG Maker data files from disk into JSON (`QJsonDocument`), exposes them to controllers and editors, and writes them back on save.
- **`RPGEditorController`** — Manages the connection between the data editor widgets and the underlying JSON data. Handles list selection, field changes, and apply/cancel logic.
- **`RPGMapController`** — Controls map rendering and tile manipulation. Converts raw tile data to `MapTile` graphics items and manages layer drawing and event overlays.
- **`MapView`** — The main map editing canvas, implemented as a `QGraphicsView`. Handles all mouse-based drawing operations, tile painting across layers, and undo integration.
- **`EventCommandDialog`** — The root dialog for placing event commands. Spawns one of 100+ individual command dialogs based on the selected command type.

---

## Prerequisites

- **Qt 6.5.0** or later (Qt Widgets, Qt Multimedia, Qt Core, Qt GUI)
- **qmake** (included with Qt)
- A C++11-capable compiler:
  - Windows: MSVC 2019 or later
  - macOS: Clang (Xcode Command Line Tools)
  - Linux: GCC 7+ or Clang 6+

---

## Building

### 1. Clone the repository

```bash
git clone https://github.com/jowin202/YaRXP.git
cd YaRXP
```

### 2. Generate build files

```bash
qmake YaRXP.pro
```

### 3. Compile

**Linux / macOS:**
```bash
make
```

**Windows (MSVC):**
```bash
msbuild YaRXP.vcxproj -property:Configuration=Release
```

Build output is placed in:
- `build/debug/YaRXP` (debug build)
- `build/release/YaRXP` (release build)

### 4. Deploy runtime dependencies (Windows only)

After a Windows build, run Qt's deployment tool to copy the required DLLs next to the executable:

```bash
windeployqt.exe build\release\YaRXP.exe
```

### CI/CD

All builds are triggered **manually** via `workflow_dispatch` in GitHub Actions. There are three workflows:

| Workflow | File | Runner | Output |
|---|---|---|---|
| Windows | `windows-build.yml` | `windows-latest` | `.exe` + Qt DLLs (zip) |
| Linux | `linux-build.yml` | `ubuntu-latest` | binary (zip) |
| macOS | `macos-build.yml` | `macos-latest` (Apple Silicon) | `.dmg` |

All pipelines install Qt 6.5.0 via `aqtinstall`, build in Release mode, upload artifacts, and publish a pre-release tag. A GitLab CI pipeline (`.gitlab-ci.yml`) is also available for the Windows build.

---

## Usage

### Opening a Project

1. Launch YaRXP.
2. Go to **File → Open Project** and select a `Game.rxproj` file, or select the project root directory.
3. The map tree populates on the left. Click a map to open it in the map editor.

### Editing Maps

- **Layer selection:** Use the layer toolbar to switch between Layers 1, 2, and 3.
- **Pen tool:** Select tiles in the tileset panel (right side), then click or drag on the map to paint.
- **Multi-tile selection:** In the tileset panel, click and drag to select a rectangular region of tiles and paint them all at once.
- **Selection tool:** Draw a selection rectangle on the map to copy, paste, or delete a region.
- **Event tool:** Click on the map to place or edit map events.
- **Undo/Redo:** `Ctrl+Z` / `Ctrl+Y` (or toolbar buttons).

### Editing Database Entries

1. Go to **Data → [category]** (e.g., Actors, Items, Skills).
2. Select an entry from the list on the left.
3. Modify fields in the right panel.
4. Click **Apply** to save changes or **OK** to close and save.

### Managing Maps

- Right-click a map in the map tree to **Add**, **Delete**, **Duplicate**, or change **Properties**.
- Drag maps in the tree to reorder them or change their parent.

### Saving

- **File → Save** (`Ctrl+S`) writes all modified `.rxdata` files back to the project's `Data/` directory.

---

## Project Structure

```
YaRXP/
├── YaRXP.pro               # qmake project file
├── main.cpp                # Entry point
├── mainwindow.h/.cpp       # Main application window
├── maptreewidget.h/.cpp    # Hierarchical map tree widget
│
├── RXIO2/                  # Core data layer
│   ├── rpgdb.h/.cpp        # Central database (load/save all project data)
│   ├── rpgeditorcontroller.*  # Data editor controller
│   ├── rpgmapcontroller.*     # Map rendering controller
│   ├── rpgmapinfocontroller.* # Map metadata controller
│   ├── rpgeventlistcontroller.* # Event list controller
│   ├── factory.*           # Object factory (default value creation)
│   ├── parser.*            # .rxdata binary format parser → JSON
│   ├── writer.*            # JSON → .rxdata binary format writer
│   ├── iorgssad.*          # RGSSAD archive decryption
│   ├── fileopener.*        # File/directory discovery helpers
│   ├── autotileset.*       # Autotile layout and rendering helpers
│   └── searchthread.*      # Background search thread
│
├── viewer/                 # Map editor UI
│   ├── mapview.h/.cpp      # Main map editing canvas (QGraphicsView)
│   ├── maptile.h/.cpp      # Individual tile graphics item
│   ├── tilesetview.h/.cpp  # Tileset selector panel
│   ├── tilesetrectangle.*  # Selection rectangle in tileset
│   ├── mapselectrectangle.* # Selection rectangle on map
│   └── undodb.*            # Undo/redo stack
│
├── editors/                # Data editors (one sub-folder per category)
│   ├── dataeditor.h/.cpp   # Master editor container (tabs + controller setup)
│   ├── actors/             # Actor editor widgets
│   ├── classes/            # Class editor widgets
│   ├── skills/             # Skill editor widgets
│   ├── items/              # Item editor widgets
│   ├── weapons/            # Weapon editor widgets
│   ├── armors/             # Armor editor widgets
│   ├── enemies/            # Enemy editor widgets
│   ├── troops/             # Troop editor widgets
│   ├── states/             # State editor widgets
│   ├── animations/         # Animation editor widgets
│   ├── tilesets/           # Tileset editor widgets
│   ├── commonevents/       # Common event editor widgets
│   ├── system/             # System settings editor
│   └── scripts/            # Script editor with syntax highlighting
│
├── events/                 # Event system UI
│   ├── eventdialog.*       # Event container dialog
│   ├── eventpage.*         # Event page (conditions + commands)
│   ├── eventlistitem.*     # Colored event command list entry
│   ├── eventcommanddialog.* # Command picker dialog (100+ commands)
│   └── commands/           # Individual command editor dialogs (~110 files)
│
├── dialogs/                # Reusable dialog components
│   ├── audiodialog.*       # BGM/SFX file picker
│   ├── imagedialog.*       # Graphic file picker
│   ├── listdialog.*        # Generic list selector
│   ├── switchwidget.*      # Switch selector widget
│   ├── variablewidget.*    # Variable selector widget
│   └── ...
│
├── export/                 # Export pipelines
│   └── aiexporter.*        # AI package (map images, context) for the JSON dialog
│
└── import/                 # Import pipelines
    ├── importdialog.*      # RGSSAD import workflow UI
    ├── importscreenshotdialog.* # Screenshot-based tileset import
    └── tilesetcompare.*    # Tileset comparison logic
```

---

## RPG Maker XP Data Format

RPG Maker XP stores game data as serialized Ruby objects in binary `.rxdata` files. YaRXP includes a custom **parser** and **writer** that convert between this binary format and JSON (`QJsonDocument`) for in-memory manipulation.

### Directory Layout of an RPG Maker XP Project

```
MyGame/
├── Game.rxproj             # Project marker file
├── Data/
│   ├── Actors.rxdata
│   ├── Classes.rxdata
│   ├── Skills.rxdata
│   ├── Items.rxdata
│   ├── Weapons.rxdata
│   ├── Armors.rxdata
│   ├── Enemies.rxdata
│   ├── Troops.rxdata
│   ├── States.rxdata
│   ├── Animations.rxdata
│   ├── Tilesets.rxdata
│   ├── CommonEvents.rxdata
│   ├── System.rxdata
│   ├── Scripts.rxdata
│   ├── MapInfos.rxdata     # Map hierarchy and metadata
│   ├── Map001.rxdata
│   ├── Map002.rxdata
│   └── ...
└── Graphics/
    ├── Tilesets/
    ├── Autotiles/
    ├── Characters/
    ├── Battlers/
    ├── Battlebacks/
    ├── Animations/
    ├── Icons/
    ├── Pictures/
    ├── Windowskins/
    ├── Transitions/
    ├── Panoramas/
    ├── Fogs/
    ├── Titles/
    └── Gameovers/
```

### RGSSAD Archives

Some distributed RPG Maker XP projects ship as a single `.rgssad` encrypted archive file instead of loose files. YaRXP can decrypt and extract these archives via **File → Import from RGSSAD**, making the project editable. Decryption uses the standard RGSSAD XOR key (`0xDEADCAFE`).

---

## Export

### Godot Engine Export

**PBS Editor → Godot Export** turns a Pokémon Essentials game into a [Godot Engine](https://godotengine.org/) 4.7 project that runs: open the folder in Godot, press F5, and the game starts with its intro (code in `PBS/godot/`). Like the web export it is only there for projects of Pokémon Essentials.

- Maps as scenes with three `TileMapLayer`s, one `TileSet` per tileset (animated autotiles, priorities y-sorted with the characters, custom data `passage`, `priority`, `terrain_tag`), events with a preview graphic in the editor
- Events, common events and all PBS files as JSON (`data/`), the PBS data accessible through the `PBS` autoload
- An engine in GDScript (`yarxp/` in the exported project), modelled on RPG Maker XP and Essentials: 40 game ticks per second, event pages with all five triggers, the event commands (text, choices, branches, loops, switches, variables, transfers, move routes, tone, flash, shake, pictures, sound, common events, scripts), the message window of Essentials with its text codes, map connections, ledges, trainers that notice the player
- The Ruby snippets in events are run by a small Ruby interpreter; the functions and objects of Essentials they call (`pbSet`, `pbReceiveItem`, `pbTrainerName`, `TrainerBattle.start`, `pbPokemonMart`, `$game_switches`, `$player`, `$bag`, `get_self` …) are written in GDScript
- Battles against wild Pokémon and trainers, single and double, on the battle screen of Essentials: damage, types, status problems, items, switching, catching, running, Exp. Points, level-ups, evolution, prize money, blacking out
- The pause menu with party, summary, bag (items can be used, given and tossed), Pokédex, trainer card and Save; the Poké Mart; the Pokémon storage of the PC
- Saving and continuing
- Graphics, fonts and audio are copied (only changed files; MIDI is skipped)

Not in the export yet: in battles the abilities, held items, weather, move animations and most status moves without damage; the Pokégear, the options, the town map and the title screen of Essentials; trading and the Day Care; field moves, minigames, animations and weather on the map. Where a game needs one of them, it says so and goes on. See `yarxp/README.md` in the exported project.

### Web Export (Essentials Web)

**PBS Editor → Web Export** creates a web version of a Pokémon Essentials game that runs in any browser, on desktop and phone (code in `PBS/web/`). It writes the same files as `pkmn2web export` of [Essentials Web](https://github.com/jowin202/pkmn_to_web): the compiled engine (built into YaRXP as a Qt resource, no Node.js needed) and the project files, copied unchanged; the engine reads `Data/`, `PBS/`, graphics and audio in the browser.

- **Folder** (`index.html`, `assets/`, `game/` with `files.json`) for your own website, or **one ZIP** (`game.zip`) for itch.io. Only changed files are copied again. In the ZIP, maps, scripts and other data are compressed; images and music are stored as they are.
- **What is exported:** the files of the game folder the game can use. Left out: programs (`Game.exe`, DLLs), the RPG Maker project file, shortcuts, backups, image editor files, SoundFonts, system files (`Thumbs.db` ...), hidden files and folders (`.git`, `.github`, `.env` ...), documents in the main folder (`README.md` ...) and the helper files of the Essentials kit (`townmapgen.html` ...). To leave out more, list them in a file `.pkmn2webignore` in the game folder, one pattern per line as in `.gitignore` (`Anleitung/`, `/docker`, `*.pdf`; `#` starts a comment). The log of the export says how many files the list leaves out. The rules also apply to *Play Project* and the watch mode.
- **Icon:** an `icon.ico`, `icon.png` or `icon.svg` in the game folder becomes the icon in the browser tab. It is copied next to `index.html` as `favicon.ico`, `.png` or `.svg`.
- **Play Project** starts a local server (only reachable from this computer) and plays the saved project files directly; **Play Export** plays the exported folder.
- **Watch mode:** the browser reloads when project files change (e.g. after saving) and the game continues at the same spot; optionally the target folder is exported again on every change.
- **MIDI:** browsers cannot play MIDI. With [fluidsynth](https://www.fluidsynth.org) and [ffmpeg](https://ffmpeg.org) the tracks are rendered with the game's SoundFont and encoded as MP3/OGG (cached), including a transposed version for every pitch the game uses. Without them the tracks stay silent. Program and SoundFont paths can be set in the dialog; the usual install locations of each operating system are searched automatically.
- **Engine version:** `PBS/web/update_engine.sh <essential-port folder>` builds the engine (Node.js needed for this step only) and replaces `PBS/web/engine/` and `PBS/web/engine.qrc`. In the dialog, a newer build (`essential-port/engine/dist`) can also be used without rebuilding YaRXP.

Do not publish games that contain Nintendo graphics or music or RPG Maker RTP files.

---

## Import

### RGSSAD Archive Import

Use **File → Import** to open the import dialog. Select an `.rgssad` file and a destination directory. YaRXP will decrypt the archive and extract all project files so they can be loaded as a regular project.

### Screenshot-Based Tileset Import

YaRXP also includes a screenshot-based tileset importer that can analyze a screenshot of a game to assist with mapping tileset graphics to the correct tile positions.

---

## Contributing

Contributions are welcome. Please open an issue or pull request on [GitHub](https://github.com/jowin202/YaRXP).

When contributing code, please follow the existing conventions:
- Snake_case for method names
- Qt signal/slot architecture for cross-component communication
- Keep the PBS directory structure separate from the main editor code. Pokémon Essentials is not a part of RPG Maker XP: the few places outside of the `PBS` folder that belong to it are marked with the words `POKEMON ESSENTIALS ONLY`, and they do nothing in a project without it

---

## License

This project is licensed under the **GNU General Public License v3.0**. See [LICENSE](LICENSE) for the full text.
