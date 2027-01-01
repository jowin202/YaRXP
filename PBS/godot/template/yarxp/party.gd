extends "res://yarxp/scene.gd"
## The party screen in the Essentials style (Graphics/UI/Party). Written by YaRXP.
##   const Party := preload("res://yarxp/party.gd")
##   await Party.new(world).open()                       # look at the party, -1 when closed
##   var i: int = await Party.new(world, {"choose": true, "help": "Use on which Pokémon?"}).open()
## opts:
##   choose    true: the player picks a Pokémon, open() returns its index (-1 when cancelled);
##             there is no command menu
##   help      the text at the bottom
##   annotate  Callable(p: Dictionary) -> String: a text per Pokémon in place of its hit
##             points ("ABLE", "NOT ABLE" ...), "" for none
##   eligible  Callable(p: Dictionary) -> bool: in choose mode a Pokémon for which this
##             gives false cannot be picked (buzzer)
##   action    Callable(p: Dictionary), may take time: in choose mode it runs for the
##             picked Pokémon while this screen is still shown, so its messages appear
##             over the party (an item is used on it); then the screen closes
##   party     the list to show, Game.party if left out
## Without "choose" a Pokémon has the commands Summary, Switch, Item and Cancel.

const Pkmn := preload("res://yarxp/pokemon.gd")
const Summary := preload("res://yarxp/summary.gd")
const FieldItems := preload("res://yarxp/field_items.gd")

const TEXT := {
	"summary": "Summary",
	"switch": "Switch",
	"item": "Item",
	"cancel": "Cancel",
	"give": "Give",
	"take": "Take",
	"do_what": "Do what with %s?",
	"holds": "%s is holding %s.",
	"holds_nothing": "%s isn't holding anything.",
	"cancel_button": "CANCEL",
	"move_to": "Move to where?",
	"choose": "Choose a Pokémon.",
}

const FOLDER := "Graphics/UI/Party"
## Row of Graphics/UI/statuses.png per status; the row after them is "fainted".
const STATUS_ROW := {"SLEEP": 0, "POISON": 1, "BURN": 2, "PARALYSIS": 3, "FROZEN": 4}
const FAINTED_ROW := 5
const MALE := Color8(0, 112, 248)
const MALE_SHADOW := Color8(120, 184, 232)
const FEMALE := Color8(232, 32, 16)
const FEMALE_SHADOW := Color8(248, 168, 184)
## Boxes in place of the panel graphics if the game has none.
const PLAIN_PANEL := Color8(40, 72, 96)
const PLAIN_SELECTED := Color8(200, 72, 64)
const PLAIN_SWAP := Color8(48, 112, 200)

var party: Array
## 0 .. party.size() - 1: a Pokémon, party.size(): the cancel button.
var index := 0
## The Pokémon that is being moved to another place, -1 if none.
var swap_from := -1

var _opts: Dictionary
var _textures := {}


func _init(p_world, opts := {}) -> void:
	super(p_world)
	_opts = opts
	party = opts["party"] if opts.get("party") is Array else Game.party
	show_map = false


func _choosing() -> bool:
	return bool(_opts.get("choose", false))


func handle_input() -> void:
	var n := party.size()
	var old := index
	if input.repeat("RIGHT") and index < n and index % 2 == 0 and index + 1 < n:
		index += 1
	elif input.repeat("LEFT") and index < n and index % 2 == 1:
		index -= 1
	elif input.repeat("DOWN"):
		index = 0 if index >= n else (index + 2 if index + 2 < n else n)
	elif input.repeat("UP"):
		index = maxi(0, n - 1) if index >= n else (index - 2 if index - 2 >= 0 else n)
	if old != index:
		se("cursor")

	if input.trigger("BACK"):
		se("cancel")
		if swap_from >= 0:
			swap_from = -1
		else:
			close(-1)
		return
	if not input.trigger("USE"):
		return
	if index >= n:
		se("decision")
		if swap_from >= 0:
			swap_from = -1
		else:
			close(-1)
		return
	if swap_from >= 0:
		se("decision")
		var moved: Variant = party[swap_from]
		party[swap_from] = party[index]
		party[index] = moved
		swap_from = -1
		return
	if _choosing():
		var eligible: Variant = _opts.get("eligible")
		if eligible is Callable and (eligible as Callable).is_valid() and not bool((eligible as Callable).call(party[index])):
			se("buzzer")
			return
		se("decision")
		var action: Variant = _opts.get("action")
		if action is Callable and (action as Callable).is_valid():
			act(_run_action.bind(action, index))
		else:
			close(index)
		return
	se("decision")
	act(_commands.bind(index))


func _run_action(action: Callable, i: int) -> void:
	await action.call(party[i])
	close(i)


func _commands(i: int) -> void:
	var p: Dictionary = party[i]
	var items: Array = [TEXT["summary"]]
	if party.size() > 1:
		items.append(TEXT["switch"])
	items.append_array([TEXT["item"], TEXT["cancel"]])
	var r := await ask(TEXT["do_what"] % Pkmn.display_name(p), items, items.size() - 1)
	var command: String = items[r] if r >= 0 and r < items.size() else TEXT["cancel"]
	if command == TEXT["summary"]:
		await Summary.new(world, party, i).open()
	elif command == TEXT["switch"]:
		swap_from = i
	elif command == TEXT["item"]:
		await _item_menu(p)


func _item_menu(p: Dictionary) -> void:
	var pokemon_name := Pkmn.display_name(p)
	var held := Pkmn.held_item(p)
	var items: Array = [TEXT["give"], TEXT["take"], TEXT["cancel"]] if held != "" else [TEXT["give"], TEXT["cancel"]]
	var text: String = TEXT["holds"] % [pokemon_name, Pkmn.item_name(held)] if held != "" else TEXT["holds_nothing"] % pokemon_name
	var r := await ask(text, items, items.size() - 1)
	var command: String = items[r] if r >= 0 and r < items.size() else TEXT["cancel"]
	if command == TEXT["give"]:
		# the bag needs this screen too (use an item on a Pokémon): loaded here, not
		# preloaded, so the two scripts do not wait for each other
		var bag: GDScript = load("res://yarxp/bag.gd")
		var can_hold := func(id: String) -> bool: return not FieldItems.is_important(id)
		var item: Variant = await bag.new(world, {"choose": true, "filter": can_hold}).open()
		if item is String and item != "":
			await FieldItems.give_item(world, p, item)
	elif command == TEXT["take"]:
		await FieldItems.take_item(world, p)


func _img(file_name: String, folder := FOLDER) -> Texture2D:
	if not _textures.has(file_name):
		_textures[file_name] = image(folder, file_name)
	return _textures[file_name]


func _icon(p: Dictionary) -> Texture2D:
	var path: String = PBS.pokemon_graphic(str(p.get("species", "")), "Icons", bool(p.get("shiny", false)),
			int(p.get("form", 0)), int(p.get("gender", 2)) == 1)
	if not _textures.has(path):
		_textures[path] = Game.load_texture(path)
	return _textures[path]


func _annotation(p: Dictionary) -> String:
	var annotate: Variant = _opts.get("annotate")
	if annotate is Callable and (annotate as Callable).is_valid():
		var note: Variant = (annotate as Callable).call(p)
		return str(note) if note != null else ""
	return ""


func draw(ui) -> void:
	var bg := _img("bg")
	if bg != null:
		ui.image(bg, 0, 0)
	else:
		ui.fill(Rect2(0, 0, UI.W, UI.H), Color8(58, 96, 128))
	for i in 6:
		@warning_ignore("integer_division")
		var x := (i % 2) * (UI.W / 2)
		@warning_ignore("integer_division")
		var y := 16 * (i % 2) + 96 * (i / 2)
		if i >= party.size() or not (party[i] is Dictionary):
			ui.image(_img("panel_blank"), x, y)
			continue
		_draw_panel(ui, party[i], x, y, i == 0, index == i, swap_from == i)

	# cancel button and help text
	var cancel := _img("icon_cancel_sel" if index >= party.size() else "icon_cancel")
	if cancel != null:
		ui.image(cancel, 398, 328)
	else:
		ui.fill(Rect2(398, 328, 112, 48), PLAIN_SELECTED if index >= party.size() else PLAIN_PANEL)
	ui.text(TEXT["cancel_button"], 398 + 56, 328 + 14, {"align": "center", "color": UI.LIGHT, "shadow": UI.LIGHT_SHADOW, "max_w": 96})
	var help: String = TEXT["move_to"] if swap_from >= 0 else str(_opts.get("help", TEXT["choose"]))
	ui.fill(Rect2(4, 336, 384, 44), Color(UI.LIGHT, 0.95))
	ui.text(help, 16, 342, {"max_w": 360})


func _draw_panel(ui, p: Dictionary, x: int, y: int, first: bool, selected: bool, swapping: bool) -> void:
	var fainted := Pkmn.fainted(p)
	var shape := "panel_round" if first else "panel_rect"
	var panel_name := shape + ("_swap" if swapping else ("_faint" if fainted else "")) + ("_sel" if selected else "")
	var panel := _img(panel_name)
	if panel == null:
		panel = _img(shape)
	if panel != null:
		ui.image(panel, x, y)
	else:
		# a game without these graphics: plain boxes, so the cursor can still be seen
		ui.fill(Rect2(x + 2, y + 2, 252, 94), PLAIN_SWAP if swapping else (PLAIN_SELECTED if selected else PLAIN_PANEL))
	ui.image(_img("icon_ball_sel" if selected else "icon_ball"), x + 10, y)
	# the icon has two frames side by side; it bobs while the Pokémon is selected
	var icon := _icon(p)
	if icon != null:
		var fw := icon.get_width() / 2.0
		var frame := 0
		if selected and not fainted:
			@warning_ignore("integer_division")
			frame = (ticks / 8) % 2
		ui.image_region(icon, Rect2(frame * fw, 0, fw, icon.get_height()), Rect2(x + 28, y + 2 - (4 if frame == 1 else 0), fw, icon.get_height()))
	if Pkmn.held_item(p) != "":
		ui.image(_img("icon_item"), x + 62, y + 48)
	ui.text(Pkmn.display_name(p), x + 96, y + 16, {"color": UI.LIGHT, "shadow": UI.LIGHT_SHADOW, "max_w": 124})
	var gender := int(p.get("gender", 2))
	if gender == 0:
		ui.text("♂", x + 224, y + 16, {"color": MALE, "shadow": MALE_SHADOW})
	elif gender == 1:
		ui.text("♀", x + 224, y + 16, {"color": FEMALE, "shadow": FEMALE_SHADOW})
	ui.image(_img("overlay_lv"), x + 20, y + 70)
	ui.text(str(int(p.get("level", 1))), x + 42, y + 66, {"color": UI.LIGHT, "shadow": UI.LIGHT_SHADOW, "small": true})

	var note := _annotation(p)
	if note != "":
		ui.text(note, x + 96, y + 56, {"color": UI.LIGHT, "shadow": UI.LIGHT_SHADOW})
		return
	ui.image(_img("overlay_hp_back_faint" if fainted else "overlay_hp_back"), x + 96, y + 50)
	var hp := int(p.get("hp", 0))
	var total := maxi(1, Pkmn.total_hp(p))
	ui.text("%d/%d" % [hp, total], x + 224, y + 60, {"color": UI.LIGHT, "shadow": UI.LIGHT_SHADOW, "align": "right"})
	var bar := _img("overlay_hp")
	if bar != null and hp > 0:
		# the bar grows in steps of two pixels; its colour is one of three rows of the image
		var w := clampi(roundi(hp * 96.0 / total / 2.0) * 2, 2, 96)
		var zone := 2 if hp * 4 <= total else (1 if hp * 2 <= total else 0)
		ui.image_region(bar, Rect2(0, zone * 8, w, 8), Rect2(x + 128, y + 52, w, 8))
	var row := FAINTED_ROW if fainted else int(STATUS_ROW.get(str(p.get("status", "NONE")), -1))
	if row >= 0:
		ui.image_region(_img("statuses", "Graphics/UI"), Rect2(0, row * 16, 44, 16), Rect2(x + 78, y + 68, 44, 16))
