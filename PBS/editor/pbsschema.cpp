#include "pbsschema.h"

#include <QHash>

static PBSField F(QString key, QString type, QStringList enums, QString description, QStringList labels = {})
{
    return PBSField{key, type, enums, description, labels};
}

//shared by pokemon.txt and pokemon_forms.txt
static QList<PBSField> species_fields(bool forms)
{
    QList<PBSField> f;
    if (!forms)
        f << F("Name", "s", {}, "Name of the Pokémon.");
    f << F("FormName", "q", {}, "Name of this form of the Pokémon.");
    if (forms)
    {
        f << F("PokedexForm", "u", {}, "Form whose Pokédex entry is shown for this form (0 = this form).");
        f << F("MegaStone", "e", {"@Item"}, "Item which Mega Evolves the Pokémon into this form.");
        f << F("MegaMove", "e", {"@Move"}, "Move which Mega Evolves the Pokémon into this form (e.g. Dragon Ascent).");
        f << F("UnmegaForm", "u", {}, "Form the Pokémon returns to after battle.");
        f << F("MegaMessage", "u", {}, "Number of the message shown when Mega Evolving (0 = default).");
    }
    f << F("Types", "*e", {"@Type"}, "The Pokémon's type(s).", {"Type"});
    f << F("BaseStats", "vvvvvv", {}, "Base stats of the Pokémon.", {"HP", "Attack", "Defense", "Speed", "Sp. Atk", "Sp. Def"});
    if (!forms)
    {
        f << F("GenderRatio", "e", {"GenderRatio"}, "Proportion of males to females for this species.");
        f << F("GrowthRate", "e", {"GrowthRate"}, "Pokémon's growth rate.");
    }
    f << F("BaseExp", "v", {}, "Base experience earned when this species is defeated.");
    f << F("EVs", "*ev", {"Stat", ""}, "Effort Value points earned when this species is defeated.", {"Stat", "Points"});
    f << F("CatchRate", "u", {}, "Catch rate of this species (0-255).");
    f << F("Happiness", "u", {}, "Base happiness of this species (0-255).");
    f << F("Abilities", "*e", {"@Ability"}, "Abilities which the Pokémon can have (max. 2).", {"Ability"});
    f << F("HiddenAbilities", "*e", {"@Ability"}, "Secret abilities which the Pokémon can have.", {"Ability"});
    f << F("Moves", "*ue", {"", "@Move"}, "Moves which the Pokémon learns while levelling up.", {"Level", "Move"});
    f << F("TutorMoves", "*e", {"@Move"}, "Moves which the Pokémon can be taught by TM/HM/Move Tutor.", {"Move"});
    f << F("EggMoves", "*e", {"@Move"}, "Moves which the Pokémon can learn via breeding.", {"Move"});
    f << F("EggGroups", "*e", {"EggGroup"}, "Egg groups that the Pokémon belongs to for breeding purposes.", {"Egg group"});
    f << F("HatchSteps", "v", {}, "Number of steps until an egg of this species hatches.");
    if (forms)
        f << F("Offspring", "*e", {"@Species"}, "All possible species that an egg of this form can be.", {"Species"});
    else
    {
        f << F("Incense", "e", {"@Item"}, "Item needed to be held by a parent to produce an egg of this species.");
        f << F("Offspring", "*s", {"@Species"}, "All possible species that an egg can be when breeding for an egg of this species (if blank, the egg can only be this species).", {"Species"});
    }
    f << F("Height", "f", {}, "Height of the Pokémon in metres (e.g. 0.7).");
    f << F("Weight", "f", {}, "Weight of the Pokémon in kilograms (e.g. 6.9).");
    f << F("Color", "e", {"BodyColor"}, "Pokémon's body color.");
    f << F("Shape", "e", {"BodyShape"}, "Body shape of this species.");
    f << F("Habitat", "e", {"Habitat"}, "The habitat of this species.");
    f << F("Category", "s", {}, "Kind of Pokémon species.");
    f << F("Pokedex", "q", {}, "Description of the Pokémon as displayed in the Pokédex.");
    f << F("Generation", "i", {}, "The number of the generation the Pokémon debuted in.");
    f << F("Flags", "*s", {}, "Words/phrases that distinguish this species from others.", {"Flag"});
    f << F("WildItemCommon", "*e", {"@Item"}, "Item(s) commonly held by wild Pokémon of this species.", {"Item"});
    f << F("WildItemUncommon", "*e", {"@Item"}, "Item(s) uncommonly held by wild Pokémon of this species.", {"Item"});
    f << F("WildItemRare", "*e", {"@Item"}, "Item(s) rarely held by wild Pokémon of this species.", {"Item"});
    f << F("Evolutions", "*ees", {forms ? "@Species" : "@Species", "Evolution", ""},
           "Evolution paths of this species: species, method and parameter (level, item, move, ... depending on the method).",
           {"Species", "Method", "Parameter"});
    return f;
}

static QList<PBSFileSchema> build()
{
    QList<PBSFileSchema> list;
    PBSFileSchema s;

    // ---- Pokémon -------------------------------------------------------------
    s = PBSFileSchema();
    s.base = "pokemon"; s.title = "Species"; s.group = "Pokémon";
    s.id_type = "m"; s.id_description = "ID of the species, e.g. BULBASAUR.";
    s.fields = species_fields(false);
    s.description = "All Pokémon species (pokemon.txt).";
    list << s;

    s = PBSFileSchema();
    s.base = "pokemon_forms"; s.title = "Forms"; s.group = "Pokémon";
    s.id_type = "ev"; s.id_enums = {"@Species", ""}; s.id_description = "Species and form number, e.g. BULBASAUR,1.";
    s.fields = species_fields(true);
    s.description = "Alternative forms. Fields left empty are taken from the species.";
    list << s;

    s = PBSFileSchema();
    s.base = "pokemon_metrics"; s.title = "Sprite Metrics"; s.group = "Pokémon";
    s.id_type = "eV"; s.id_enums = {"@Species", ""}; s.id_description = "Species and optionally form, e.g. PIKACHU or PIKACHU,1.";
    s.fields << F("BackSprite", "ii", {}, "Offset of the back sprite (player's side) in pixels.", {"X", "Y"})
             << F("FrontSprite", "ii", {}, "Offset of the front sprite (foe's side) in pixels.", {"X", "Y"})
             << F("FrontSpriteAltitude", "i", {}, "How high the front sprite floats above the ground.")
             << F("ShadowX", "i", {}, "Horizontal offset of the shadow.")
             << F("ShadowSize", "u", {}, "Size of the shadow (0 = none).");
    s.description = "Positions of the battle sprites (pokemon_metrics.txt).";
    list << s;

    s = PBSFileSchema();
    s.base = "shadow_pokemon"; s.title = "Shadow Pokémon"; s.group = "Pokémon";
    s.id_type = "eV"; s.id_enums = {"@Species", ""}; s.id_description = "Species and optionally form.";
    s.fields << F("GaugeSize", "v", {}, "Size of the heart gauge (default 4000).")
             << F("Moves", "*e", {"@Move"}, "Shadow moves of this Pokémon.", {"Move"})
             << F("Flags", "*s", {}, "Words/phrases that distinguish this Shadow Pokémon.", {"Flag"});
    list << s;

    s = PBSFileSchema();
    s.base = "regional_dexes"; s.title = "Regional Dexes"; s.group = "Pokémon";
    s.kind = PBSFileSchema::SECTION_LINES;
    s.id_type = "u"; s.id_description = "Number of the regional Dex (0, 1, ...).";
    s.description = "One line per evolution family, species separated by commas, in Dex order.";
    list << s;

    // ---- Battle ---------------------------------------------------------------
    s = PBSFileSchema();
    s.base = "moves"; s.title = "Moves"; s.group = "Battle";
    s.id_type = "m"; s.id_description = "ID of the move, e.g. TACKLE.";
    s.fields << F("Name", "s", {}, "Name of the move.")
             << F("Type", "e", {"@Type"}, "Type of the move.")
             << F("Category", "e", {"MoveCategory"}, "Physical, Special or Status.")
             << F("Power", "u", {}, "Base power (0 for status moves, 1 for moves with variable power).")
             << F("Accuracy", "u", {}, "Accuracy in percent (0 = never misses).")
             << F("TotalPP", "u", {}, "Maximum PP.")
             << F("Target", "e", {"Target"}, "Which battlers the move affects.")
             << F("Priority", "i", {}, "Priority (-6 to 6).")
             << F("FunctionCode", "s", {}, "Function code of the effect (see the battle scripts), e.g. ParalyzeTarget.")
             << F("Flags", "*s", {}, "Flags such as Contact, CanProtect, CanMirrorMove, Punching, Sound, ...", {"Flag"})
             << F("EffectChance", "u", {}, "Chance of the additional effect in percent.")
             << F("Description", "q", {}, "Description of the move.");
    list << s;

    s = PBSFileSchema();
    s.base = "abilities"; s.title = "Abilities"; s.group = "Battle";
    s.id_type = "m"; s.id_description = "ID of the ability, e.g. OVERGROW.";
    s.fields << F("Name", "s", {}, "Name of the ability.")
             << F("Description", "q", {}, "Description of the ability.")
             << F("Flags", "*s", {}, "Words/phrases that distinguish this ability.", {"Flag"});
    list << s;

    s = PBSFileSchema();
    s.base = "types"; s.title = "Types"; s.group = "Battle";
    s.id_type = "m"; s.id_description = "ID of the type, e.g. FIRE.";
    s.fields << F("Name", "s", {}, "Name of the type.")
             << F("IconPosition", "u", {}, "Row of the type icon in Graphics/UI/types.png.")
             << F("IsSpecialType", "b", {}, "Gen 1-3: moves of this type are special.")
             << F("IsPseudoType", "b", {}, "Not a real type (e.g. QMARKS).")
             << F("Weaknesses", "*e", {"@Type"}, "Types which are super effective against this type.", {"Type"})
             << F("Resistances", "*e", {"@Type"}, "Types which are not very effective against this type.", {"Type"})
             << F("Immunities", "*e", {"@Type"}, "Types which have no effect on this type.", {"Type"})
             << F("Flags", "*s", {}, "Words/phrases that distinguish this type.", {"Flag"});
    list << s;

    s = PBSFileSchema();
    s.base = "items"; s.title = "Items"; s.group = "Battle";
    s.id_type = "m"; s.id_description = "ID of this item (used as a symbol like :XXX).";
    s.fields << F("Name", "s", {}, "Name of this item as displayed by the game.")
             << F("NamePlural", "s", {}, "Plural name of this item as displayed by the game.")
             << F("PortionName", "s", {}, "Name of a portion of this item as displayed by the game.")
             << F("PortionNamePlural", "s", {}, "Name of 2 or more portions of this item as displayed by the game.")
             << F("Pocket", "v", {}, "Pocket in the Bag where this item is stored (1 Items, 2 Medicine, 3 Poké Balls, 4 TMs & HMs, 5 Berries, 6 Mail, 7 Battle Items, 8 Key Items).")
             << F("Price", "u", {}, "Purchase price of this item.")
             << F("SellPrice", "u", {}, "Sell price of this item. If blank, is half the purchase price.")
             << F("BPPrice", "u", {}, "Purchase price of this item in Battle Points (BP).")
             << F("FieldUse", "e", {"FieldUse"}, "How this item can be used outside of battle.")
             << F("BattleUse", "e", {"BattleUse"}, "How this item can be used within a battle.")
             << F("Flags", "*s", {}, "Words/phrases that can be used to group certain kinds of items (e.g. Fling_30, PokeBall, Mail, Berry).", {"Flag"})
             << F("Consumable", "b", {}, "Whether this item is consumed after use.")
             << F("ShowQuantity", "b", {}, "Whether the Bag shows how many of this item are in there.")
             << F("Move", "e", {"@Move"}, "Move taught by this HM, TM or TR.")
             << F("Description", "q", {}, "Description of this item.");
    list << s;

    s = PBSFileSchema();
    s.base = "berry_plants"; s.title = "Berry Plants"; s.group = "Battle";
    s.id_type = "m"; s.id_enums = {"@Item"}; s.id_description = "Item ID of the berry.";
    s.fields << F("HoursPerStage", "v", {}, "Hours per growth stage (default 3).")
             << F("DryingPerHour", "u", {}, "How much the soil dries out per hour (default 15).")
             << F("Yield", "uv", {}, "Minimum and maximum number of berries (default 2,5).", {"Min", "Max"});
    list << s;

    s = PBSFileSchema();
    s.base = "ribbons"; s.title = "Ribbons"; s.group = "Battle";
    s.id_type = "m"; s.id_description = "ID of the ribbon.";
    s.fields << F("Name", "s", {}, "Name of the ribbon.")
             << F("IconPosition", "u", {}, "Position of the icon in Graphics/UI/Summary/ribbons.png.")
             << F("Description", "q", {}, "Description of the ribbon.")
             << F("Flags", "*s", {}, "Words/phrases that distinguish this ribbon.", {"Flag"});
    list << s;

    // ---- Trainers ---------------------------------------------------------------
    s = PBSFileSchema();
    s.base = "trainer_types"; s.title = "Trainer Types"; s.group = "Trainers";
    s.id_type = "m"; s.id_description = "ID of this Trainer Type (used as a symbol like :XXX).";
    s.fields << F("Name", "s", {}, "Name of this Trainer Type as displayed by the game.")
             << F("Gender", "e", {"TrainerGender"}, "Gender of this Trainer Type.")
             << F("BaseMoney", "u", {}, "Player earns this much money times the highest level among the trainer's Pokémon.")
             << F("SkillLevel", "u", {}, "Skill level of this Trainer Type (AI).")
             << F("Flags", "*s", {}, "Words/phrases that can be used to make trainers of this type behave differently to others.", {"Flag"})
             << F("IntroBGM", "s", {"@BGM"}, "BGM played before battles against trainers of this type.")
             << F("BattleBGM", "s", {"@BGM"}, "BGM played in battles against trainers of this type.")
             << F("VictoryBGM", "s", {"@BGM"}, "BGM played when player wins battles against trainers of this type.");
    list << s;

    s = PBSFileSchema();
    s.base = "trainers"; s.title = "Trainers"; s.group = "Trainers";
    s.kind = PBSFileSchema::TRAINERS;
    s.id_type = "esU"; s.id_enums = {"@TrainerType", "", ""};
    s.id_description = "Trainer type, name and optionally a version number, e.g. CAMPER,Liam or CAMPER,Liam,1.";
    s.fields << F("Items", "*e", {"@Item"}, "Items the trainer can use in battle.", {"Item"})
             << F("LoseText", "q", {}, "Text shown when the trainer loses.");
    s.sub_fields << F("Form", "u", {}, "Form of the Pokémon.")
                 << F("Name", "s", {}, "Nickname.")
                 << F("Moves", "*e", {"@Move"}, "Moves (max. 4). If empty, the last moves learned by level.", {"Move"})
                 << F("Ability", "e", {"@Ability"}, "Ability.")
                 << F("AbilityIndex", "u", {}, "Index of the ability (0, 1 = normal, 2+ = hidden).")
                 << F("Item", "e", {"@Item"}, "Held item.")
                 << F("Gender", "e", {"PokemonGender"}, "Gender.")
                 << F("Nature", "e", {"Nature"}, "Nature.")
                 << F("IV", "uUUUUU", {}, "Individual values (one value = all stats).", {"HP", "Atk", "Def", "Spd", "SpA", "SpD"})
                 << F("EV", "uUUUUU", {}, "Effort values (one value = all stats).", {"HP", "Atk", "Def", "Spd", "SpA", "SpD"})
                 << F("Happiness", "u", {}, "Happiness (0-255).")
                 << F("Shiny", "b", {}, "Shiny.")
                 << F("SuperShiny", "b", {}, "Super shiny.")
                 << F("Shadow", "b", {}, "Shadow Pokémon.")
                 << F("Ball", "e", {"@Item"}, "Poké Ball the Pokémon is in.");
    s.description = "Trainers with their teams. Each Pokémon has a species, a level and optional details.";
    list << s;

    s = PBSFileSchema();
    s.base = "phone"; s.title = "Phone Messages"; s.group = "Trainers";
    s.id_type = "q"; s.id_description = "Default, or trainer type and name (e.g. CAMPER,Jeff) for messages of one trainer.";
    s.fields << F("Intro", "^q", {}, "Greeting (\\PN = player, \\TN = trainer name).", {"Text"})
             << F("IntroMorning", "^q", {}, "Greeting in the morning.", {"Text"})
             << F("IntroAfternoon", "^q", {}, "Greeting in the afternoon.", {"Text"})
             << F("IntroEvening", "^q", {}, "Greeting in the evening.", {"Text"})
             << F("Body", "^q", {}, "Main part of the call (\\TP = trainer's Pokémon, \\TE = encountered Pokémon).", {"Text"})
             << F("Body1", "^q", {}, "First part of the body.", {"Text"})
             << F("Body2", "^q", {}, "Second part of the body.", {"Text"})
             << F("BattleRequest", "^q", {}, "Asking for a rematch.", {"Text"})
             << F("BattleRemind", "^q", {}, "Reminder of a requested rematch.", {"Text"})
             << F("End", "^q", {}, "End of the call.", {"Text"});
    list << s;

    // ---- World ------------------------------------------------------------------
    s = PBSFileSchema();
    s.base = "metadata"; s.title = "Metadata & Players"; s.group = "World";
    s.id_type = "u"; s.id_description = "0 = global metadata, 1, 2, ... = player characters.";
    s.fields << F("StartMoney", "u", {}, "The amount of money that the player starts the game with.")
             << F("StartItemStorage", "*e", {"@Item"}, "Items that are already in the player's PC at the start of the game.", {"Item"})
             << F("Home", "vuuu", {}, "Map ID and X/Y coordinates of where the player goes after a loss if no Pokémon Center was visited.", {"Map", "X", "Y", "Direction"})
             << F("StorageCreator", "s", {}, "Name of the Pokémon Storage creator (the storage option is named \"XXX's PC\").")
             << F("WildBattleBGM", "s", {"@BGM"}, "Default BGM for wild Pokémon battles.")
             << F("TrainerBattleBGM", "s", {"@BGM"}, "Default BGM for Trainer battles.")
             << F("WildVictoryBGM", "s", {"@BGM"}, "Default BGM played after winning a wild Pokémon battle.")
             << F("TrainerVictoryBGM", "s", {"@BGM"}, "Default BGM played after winning a Trainer battle.")
             << F("WildCaptureME", "s", {"@ME"}, "Default ME played after catching a Pokémon.")
             << F("SurfBGM", "s", {"@BGM"}, "BGM played while surfing.")
             << F("BicycleBGM", "s", {"@BGM"}, "BGM played while on a bicycle.");
    s.alt_fields << F("TrainerType", "e", {"@TrainerType"}, "Trainer type of this player.")
                 << F("WalkCharset", "s", {"@Characters"}, "Charset used while the player is still or walking.")
                 << F("RunCharset", "s", {"@Characters"}, "Charset used while the player is running. Uses WalkCharset if undefined.")
                 << F("CycleCharset", "s", {"@Characters"}, "Charset used while the player is cycling. Uses RunCharset if undefined.")
                 << F("SurfCharset", "s", {"@Characters"}, "Charset used while the player is surfing. Uses CycleCharset if undefined.")
                 << F("DiveCharset", "s", {"@Characters"}, "Charset used while the player is diving. Uses SurfCharset if undefined.")
                 << F("FishCharset", "s", {"@Characters"}, "Charset used while the player is fishing. Uses WalkCharset if undefined.")
                 << F("SurfFishCharset", "s", {"@Characters"}, "Charset used while the player is fishing while surfing. Uses FishCharset if undefined.")
                 << F("Home", "vuuu", {}, "Map ID and X/Y coordinates of where the player goes after a loss if no Pokémon Center was visited.", {"Map", "X", "Y", "Direction"});
    s.description = "[0] holds the global settings, [1], [2], ... the player characters.";
    list << s;

    s = PBSFileSchema();
    s.base = "map_metadata"; s.title = "Map Metadata"; s.group = "World";
    s.id_type = "u"; s.id_enums = {"@Map"}; s.id_description = "ID number of this map.";
    s.comments = true;
    s.fields << F("Name", "s", {}, "The name of the map, as seen by the player. Can be different to the map's name as seen in RMXP.")
             << F("Outdoor", "b", {}, "If true, this map is an outdoor map and will be tinted according to time of day.")
             << F("ShowArea", "b", {}, "If true, the game will display the map's name upon entry.")
             << F("Bicycle", "b", {}, "If true, the bicycle can be used on this map.")
             << F("BicycleAlways", "b", {}, "If true, the bicycle will be mounted automatically on this map and cannot be dismounted.")
             << F("HealingSpot", "vuu", {"@Map", "", ""}, "Map ID of this Pokémon Center's town, and X and Y coordinates of its entrance within that town.", {"Map", "X", "Y"})
             << F("Weather", "eu", {"Weather", ""}, "Weather conditions in effect for this map, and the chance in percent.", {"Weather", "Chance"})
             << F("MapPosition", "uuu", {}, "Identifies the point on the regional map for this map.", {"Region", "X", "Y"})
             << F("DiveMap", "v", {"@Map"}, "Specifies the underwater layer of this map. Use only if this map has deep water.")
             << F("DarkMap", "b", {}, "If true, this map is dark and a circle of light appears around the player. Flash can be used to expand the circle.")
             << F("SafariMap", "b", {}, "If true, this map is part of the Safari Zone (both indoor and outdoor). Not to be used in the reception desk.")
             << F("SnapEdges", "b", {}, "If true, when the player goes near this map's edge, the game doesn't center the player as usual.")
             << F("StillReflections", "b", {}, "If true, reflections of events and the player will not ripple horizontally.")
             << F("Dungeon", "b", {}, "If true, this map has a randomly generated layout. See the wiki for more information.")
             << F("BattleBack", "s", {}, "PNG files named 'XXX_bg', 'XXX_base0', 'XXX_base1', 'XXX_message' in Battlebacks folder, where XXX is this property's value.")
             << F("WildBattleBGM", "s", {"@BGM"}, "Default BGM for wild Pokémon battles on this map.")
             << F("TrainerBattleBGM", "s", {"@BGM"}, "Default BGM for trainer battles on this map.")
             << F("WildVictoryBGM", "s", {"@BGM"}, "Default BGM played after winning a wild Pokémon battle on this map.")
             << F("TrainerVictoryBGM", "s", {"@BGM"}, "Default BGM played after winning a Trainer battle on this map.")
             << F("WildCaptureME", "s", {"@ME"}, "Default ME played after catching a wild Pokémon on this map.")
             << F("MapSize", "us", {}, "The width of the map in Town Map squares, and a string of 1/0 indicating which squares are part of this map.", {"Width", "Squares"})
             << F("Environment", "e", {"Environment"}, "The default battle environment for battles on this map.")
             << F("Flags", "*s", {}, "Words/phrases that distinguish this map from others.", {"Flag"});
    list << s;

    s = PBSFileSchema();
    s.base = "town_map"; s.title = "Town Map"; s.group = "World";
    s.id_type = "u"; s.id_description = "Number of the region (0, 1, ...).";
    s.fields << F("Name", "s", {}, "Name of the region.")
             << F("Filename", "s", {}, "Image of the region in Graphics/UI/Town Map.")
             << F("Point", "^uusSUUUU", {"", "", "", "", "@Map", "", "", ""},
                  "Points of the map: position, name, point of interest, fly destination (map, x, y) and a switch which must be ON to fly there.",
                  {"X", "Y", "Name", "Point name", "Fly map", "Fly X", "Fly Y", "Switch"})
             << F("Flags", "*s", {}, "Words/phrases that distinguish this region.", {"Flag"});
    list << s;

    s = PBSFileSchema();
    s.base = "dungeon_tilesets"; s.title = "Dungeon Tilesets"; s.group = "World";
    s.id_type = "u"; s.id_description = "ID of the RPG Maker tileset.";
    s.fields << F("Autotile", "^um", {"", "DungeonTile"}, "Autotile for a part of the dungeon.", {"Autotile", "Part"})
             << F("Tile", "^um", {"", "DungeonTile"}, "Tile ID for a part of the dungeon.", {"Tile ID", "Part"})
             << F("SnapToLargeGrid", "b", {}, "Snaps walls and floors to a 2x2 grid.")
             << F("LargeVoidTiles", "b", {}, "Void tiles are 2x2.")
             << F("LargeWallTiles", "b", {}, "Wall tiles are 2x2.")
             << F("LargeFloorTiles", "b", {}, "Floor tiles are 2x2.")
             << F("DoubleWalls", "b", {}, "Walls are two tiles high.")
             << F("FloorPatchUnderWalls", "b", {}, "Floor patches continue under walls.")
             << F("ThinNorthWallOffset", "i", {}, "Offset of thin north walls.")
             << F("Flags", "*s", {}, "Flags.", {"Flag"});
    list << s;

    s = PBSFileSchema();
    s.base = "dungeon_parameters"; s.title = "Dungeon Parameters"; s.group = "World";
    s.id_type = "mV"; s.id_description = "Area (e.g. default) and optionally a version.";
    s.fields << F("DungeonSize", "vv", {}, "Size of the dungeon in cells.", {"Width", "Height"})
             << F("CellSize", "vv", {}, "Size of one cell in tiles.", {"Width", "Height"})
             << F("MinRoomSize", "vv", {}, "Minimum room size.", {"Width", "Height"})
             << F("MaxRoomSize", "vv", {}, "Maximum room size.", {"Width", "Height"})
             << F("CorridorWidth", "v", {}, "Width of the corridors.")
             << F("ShiftCorridors", "b", {}, "Corridors are shifted randomly.")
             << F("NodeLayout", "m", {"DungeonLayout"}, "Layout of the nodes.")
             << F("RoomLayout", "m", {"DungeonLayout"}, "Layout of the rooms.")
             << F("RoomChance", "v", {}, "Chance of a room at a node in percent.")
             << F("ExtraConnections", "u", {}, "Number of additional connections.")
             << F("FloorPatches", "vvu", {}, "Floor patches: radius, chance, smoothing.", {"Radius", "Chance", "Smoothing"})
             << F("FloorDecorations", "uu", {}, "Floor decorations: density and maximum per room.", {"Density", "Max"})
             << F("VoidDecorations", "uu", {}, "Void decorations: density and maximum.", {"Density", "Max"})
             << F("RNGSeed", "u", {}, "Fixed random seed (0 = random).")
             << F("Flags", "*s", {}, "Flags.", {"Flag"});
    list << s;

    // ---- Battle facilities ------------------------------------------------------
    s = PBSFileSchema();
    s.base = "battle_facility_lists"; s.title = "Facility Lists"; s.group = "Battle Facilities";
    s.id_type = "s"; s.id_description = "DefaultTrainerList (the standard list) or TrainerList (list of a challenge).";
    s.fields << F("Trainers", "s", {}, "File with the trainers of this list (in PBS).")
             << F("Pokemon", "s", {}, "File with the Pokémon of this list (in PBS).")
             << F("Challenges", "*s", {}, "IDs of the challenges which use this list (e.g. pokecup).", {"Challenge"});
    s.description = "Lists of trainers and Pokémon for the Battle Tower, cups and other challenges.";
    list << s;

    return list;
}

const QList<PBSFileSchema> &PBSSchema::files()
{
    static const QList<PBSFileSchema> list = build();
    return list;
}

const PBSFileSchema *PBSSchema::find(QString base)
{
    for (const PBSFileSchema &s : files())
        if (s.base == base) return &s;
    return nullptr;
}

PBSFileSchema PBSSchema::facility_trainers(QString base)
{
    PBSFileSchema s;
    s.base = base; s.title = base; s.group = "Battle Facilities";
    s.id_type = "u"; s.id_description = "Number of the trainer (000, 001, ...).";
    s.fields << F("Type", "e", {"@TrainerType"}, "Trainer type.")
             << F("Name", "s", {}, "Name of the trainer.")
             << F("BeginSpeech", "s", {}, "Text before the battle.")
             << F("EndSpeechWin", "s", {}, "Text when the trainer wins.")
             << F("EndSpeechLose", "s", {}, "Text when the trainer loses.")
             << F("PokemonNos", "*u", {}, "Indices of the Pokémon (in the Pokémon file of the list) the trainer can use.", {"Index"});
    return s;
}

PBSFileSchema PBSSchema::facility_pokemon(QString base)
{
    PBSFileSchema s;
    s.base = base; s.title = base; s.group = "Battle Facilities";
    s.kind = PBSFileSchema::LINES;
    s.description = "One Pokémon per line: species; item; nature; EVs (HP,ATK,DEF,SA,SD,SPD); up to 4 moves.";
    s.fields << F("Species", "e", {"@Species"}, "")
             << F("Item", "e", {"@Item"}, "")
             << F("Nature", "e", {"Nature"}, "")
             << F("EVs", "s", {}, "")
             << F("Moves", "s", {}, "");
    return s;
}

QStringList PBSSchema::enum_values(QString name)
{
    static const QHash<QString, QStringList> lists = {
        {"GenderRatio", {"AlwaysMale", "AlwaysFemale", "Genderless", "FemaleOneEighth", "Female25Percent",
                         "Female50Percent", "Female75Percent", "FemaleSevenEighths"}},
        {"GrowthRate", {"Medium", "Erratic", "Fluctuating", "Parabolic", "Fast", "Slow"}},
        {"EggGroup", {"Undiscovered", "Monster", "Water1", "Bug", "Flying", "Field", "Fairy", "Grass",
                      "Humanlike", "Water3", "Mineral", "Amorphous", "Water2", "Ditto", "Dragon"}},
        {"BodyColor", {"Red", "Blue", "Yellow", "Green", "Black", "Brown", "Purple", "Gray", "White", "Pink"}},
        {"BodyShape", {"Head", "Serpentine", "Finned", "HeadArms", "HeadBase", "BipedalTail", "HeadLegs",
                       "Quadruped", "Winged", "Multiped", "MultiBody", "Bipedal", "MultiWinged", "Insectoid"}},
        {"Habitat", {"None", "Grassland", "Forest", "WatersEdge", "Sea", "Cave", "Mountain", "RoughTerrain", "Urban", "Rare"}},
        {"Stat", {"HP", "ATTACK", "DEFENSE", "SPECIAL_ATTACK", "SPECIAL_DEFENSE", "SPEED"}},
        {"Nature", {"HARDY", "LONELY", "BRAVE", "ADAMANT", "NAUGHTY", "BOLD", "DOCILE", "RELAXED", "IMPISH",
                    "LAX", "TIMID", "HASTY", "SERIOUS", "JOLLY", "NAIVE", "MODEST", "MILD", "QUIET", "BASHFUL",
                    "RASH", "CALM", "GENTLE", "SASSY", "CAREFUL", "QUIRKY"}},
        {"Target", {"None", "User", "NearAlly", "UserOrNearAlly", "AllAllies", "UserAndAllies", "NearFoe",
                    "RandomNearFoe", "AllNearFoes", "Foe", "AllFoes", "NearOther", "AllNearOthers", "Other",
                    "AllBattlers", "UserSide", "FoeSide", "BothSides"}},
        {"Weather", {"None", "Rain", "Storm", "Snow", "Blizzard", "Sandstorm", "HeavyRain", "Sun", "Fog"}},
        {"Environment", {"None", "Grass", "TallGrass", "MovingWater", "StillWater", "Puddle", "Underwater",
                         "Cave", "Rock", "Sand", "Forest", "ForestGrass", "Snow", "Ice", "Volcano",
                         "Graveyard", "Sky", "Space", "UltraSpace"}},
        {"EncounterType", {"Land", "LandDay", "LandNight", "LandMorning", "LandAfternoon", "LandEvening",
                           "PokeRadar", "Cave", "CaveDay", "CaveNight", "CaveMorning", "CaveAfternoon",
                           "CaveEvening", "Water", "WaterDay", "WaterNight", "WaterMorning", "WaterAfternoon",
                           "WaterEvening", "OldRod", "GoodRod", "SuperRod", "RockSmash", "HeadbuttLow",
                           "HeadbuttHigh", "BugContest"}},
        {"Evolution", {"Level", "LevelMale", "LevelFemale", "LevelDay", "LevelNight", "LevelMorning",
                       "LevelAfternoon", "LevelEvening", "LevelNoWeather", "LevelSun", "LevelRain", "LevelSnow",
                       "LevelSandstorm", "LevelCycling", "LevelSurfing", "LevelDiving", "LevelDarkness",
                       "LevelDarkInParty", "AttackGreater", "AtkDefEqual", "DefenseGreater", "Silcoon",
                       "Cascoon", "Ninjask", "Shedinja", "Happiness", "HappinessMale", "HappinessFemale",
                       "HappinessDay", "HappinessNight", "HappinessMove", "HappinessMoveType",
                       "HappinessHoldItem", "MaxHappiness", "Beauty", "HoldItem", "HoldItemMale",
                       "HoldItemFemale", "DayHoldItem", "NightHoldItem", "HoldItemHappiness", "HasMove",
                       "HasMoveType", "HasInParty", "Location", "LocationFlag", "Region", "Item", "ItemMale",
                       "ItemFemale", "ItemDay", "ItemNight", "ItemHappiness", "Trade", "TradeMale",
                       "TradeFemale", "TradeDay", "TradeNight", "TradeItem", "TradeSpecies",
                       "BattleDealCriticalHit", "Event", "EventAfterDamageTaken", "None"}},
        {"MoveCategory", {"Physical", "Special", "Status"}},
        {"FieldUse", {"OnPokemon", "Direct", "TM", "HM", "TR"}},
        {"BattleUse", {"OnPokemon", "OnMove", "OnBattler", "OnFoe", "Direct"}},
        {"TrainerGender", {"Male", "Female", "Unknown"}},
        {"PokemonGender", {"M", "F"}},
        {"DungeonTile", {"void", "void_decoration", "void_decoration_large", "floor", "floor_patch",
                         "floor_decoration", "floor_decoration_large", "walls", "wall_top"}},
        {"DungeonLayout", {"full", "no_corners", "ring", "antiring", "plus", "diagonal_up",
                           "diagonal_down", "cross", "quadrants"}},
    };
    return lists.value(name);
}
