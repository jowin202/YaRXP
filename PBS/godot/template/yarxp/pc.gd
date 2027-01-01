extends "res://yarxp/scene.gd"
## The PC of a Pokémon Center: the Pokémon storage, one big box (Game.box). Written by YaRXP.
## Event scripts reach it through pbPokeCenterPC (bridge.gd):
##   const PC := preload("res://yarxp/pc.gd")
##   await PC.pokecenter_pc(world)   # boot, choose a PC, log off
##   await PC.storage(world)         # only the storage: withdraw / deposit / see ya
## The script itself is the screen that lists the box:
##   var i: int = await PC.new(world).open()   # index in Game.box, -1 when cancelled
## Depositing picks the Pokémon in the party screen (party.gd), so it needs that script.

const Pkmn := preload("res://yarxp/pokemon.gd")

const TEXT := {
	"boot": "\\se[PC open]\\PN booted up the PC.",
	"which": "Which PC should be accessed?",
	"storage": "Pokémon Storage",
	"players_pc": "%s's PC",
	"log_off": "Log off",
	"no_items": "There are no items stored.",
	"what_do": "What would you like to do?",
	"withdraw": "Withdraw Pokémon",
	"deposit": "Deposit Pokémon",
	"see_ya": "See ya!",
	"box_empty": "The Box is empty.",
	"party_full": "Your party is full.",
	"withdrew": "%s was withdrawn.",
	"deposit_which": "Deposit which Pokémon?",
	"last_pokemon": "That's your last Pokémon that can battle!",
	"no_pokemon": "You have no Pokémon with you.",
	"deposited": "%s was deposited.",
	"box_count": "Box: %d",
	"back": "Back",
	"entry": "%s  Lv.%d",
	"no_party": "depositing Pokémon: the party screen is not available",
}

const ROWS := 8
const MAX_PARTY := 6

var cursor: UI.ListCursor

var _names: Array = []
var _icons := {}


# ---------------------------------------------------------------------------
# the PC as events use it

## The PC of a Pokémon Center: the Pokémon storage and the player's own PC.
static func pokecenter_pc(world) -> void:
	await world.message.show(TEXT["boot"])
	while true:
		var items: Array = [TEXT["storage"], TEXT["players_pc"] % Game.player_name, TEXT["log_off"]]
		var r: Variant = await world.message.show(TEXT["which"], {"items": items, "cancel": 3})
		if r is int and r == 0:
			await storage(world)
		elif r is int and r == 1:
			await world.message.show(TEXT["no_items"])
		else:
			break
	Game.audio.play_se({"name": "PC close"})


## The Pokémon storage: withdraw into the party, deposit from the party.
static func storage(world) -> void:
	while true:
		var r: Variant = await world.message.show(TEXT["what_do"],
				{"items": [TEXT["withdraw"], TEXT["deposit"], TEXT["see_ya"]], "cancel": 3})
		if r is int and r == 0:
			await _withdraw(world)
		elif r is int and r == 1:
			await _deposit(world)
		else:
			return


static func _withdraw(world) -> void:
	if Game.box.is_empty():
		await world.message.show(TEXT["box_empty"])
		return
	if Game.party.size() >= MAX_PARTY:
		await world.message.show(TEXT["party_full"])
		return
	var chosen: Variant = await new(world).open()
	var i: int = chosen if chosen is int else -1
	if i < 0 or i >= Game.box.size():
		return
	var p: Dictionary = Game.box.pop_at(i)
	Game.party.append(p)
	await world.message.show(TEXT["withdrew"] % Pkmn.display_name(p))


static func _deposit(world) -> void:
	if Game.party.is_empty():
		await world.message.show(TEXT["no_pokemon"])
		return
	var party: GDScript = world.part("party")
	if party == null:
		Game.unsupported(TEXT["no_party"])
		return
	var chosen: Variant = await party.new(world, {"choose": true, "help": TEXT["deposit_which"]}).open()
	var i: int = chosen if chosen is int else -1
	if i < 0 or i >= Game.party.size():
		return
	if not can_deposit(i):
		await world.message.show(TEXT["last_pokemon"])
		return
	var p: Dictionary = Game.party.pop_at(i)
	# Pokémon are healed in the box, as in the newer games
	Pkmn.heal(p)
	Game.box.append(p)
	await world.message.show(TEXT["deposited"] % Pkmn.display_name(p))


## May the Pokémon at this place of the party go into the box? Not the only one, and not
## the only one that can fight.
static func can_deposit(index: int) -> bool:
	if Game.party.size() <= 1:
		return false
	if not Pkmn.able(Game.party[index]):
		return true
	var able := 0
	for p in Game.party:
		if p is Dictionary and Pkmn.able(p):
			able += 1
	return able > 1


# ---------------------------------------------------------------------------
# the screen that lists the box

func _init(p_world) -> void:
	super(p_world)
	# the box does not change while the screen is open
	for p in Game.box:
		_names.append(TEXT["entry"] % [Pkmn.display_name(p), int(p.get("level", 1))])
	_names.append(TEXT["back"])
	cursor = UI.ListCursor.new(_names.size(), ROWS)


func handle_input() -> void:
	cursor.update(input, func() -> void: se("cursor"))
	if input.trigger("BACK"):
		se("cancel")
		close(-1)
	elif input.trigger("USE"):
		se("decision")
		close(cursor.index if cursor.index < Game.box.size() else -1)


func _icon(p: Dictionary) -> Texture2D:
	var path: String = PBS.pokemon_graphic(str(p.get("species", "")), "Icons", bool(p.get("shiny", false)),
			int(p.get("form", 0)), int(p.get("gender", 2)) == 1)
	if not _icons.has(path):
		_icons[path] = Game.load_texture(path)
	return _icons[path]


func draw(ui) -> void:
	var skin := choice_skin()
	ui.list_window(skin, 160, 0, 352, _names, cursor.index, {"rows": ROWS, "top": cursor.top})
	ui.skin(skin, 0, 0, 160, 160)
	var count: String = TEXT["box_count"] % Game.box.size()
	if cursor.index >= Game.box.size():
		ui.text(count, 80, 64, {"align": "center"})
		return
	var icon := _icon(Game.box[cursor.index])
	if icon != null:
		# an icon file holds two frames side by side: the left one
		var w := icon.get_width() / 2.0
		var h := float(icon.get_height())
		ui.image_region(icon, Rect2(0, 0, w, h), Rect2(80 - w / 2.0, 56 - h / 2.0, w, h))
	ui.text(count, 80, 112, {"align": "center"})
