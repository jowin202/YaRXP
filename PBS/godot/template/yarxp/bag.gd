extends "res://yarxp/scene.gd"
## The bag in the Essentials style (Graphics/UI/Bag): the pockets, the list of a pocket,
## the icon and the description of the item. Written by YaRXP.
##   const Bag := preload("res://yarxp/bag.gd")
##   await Bag.new(world).open()                         # use, give and toss items
##   var item: String = await Bag.new(world, {"choose": true,
##           "filter": func(id: String) -> bool: return int(PBS.item(id).get("Price", 0)) > 0}).open()
## opts:
##   choose  true: the player picks an item, open() returns its id ("" when cancelled);
##           there is no command menu
##   filter  Callable(item_id: String) -> bool: only these items are listed
## Left / right changes the pocket. Without "choose" open() returns "".

const Pkmn := preload("res://yarxp/pokemon.gd")
const FieldItems := preload("res://yarxp/field_items.gd")
const Party := preload("res://yarxp/party.gd")

const TEXT := {
	"pockets": ["Items", "Medicine", "Poké Balls", "TMs & HMs", "Berries", "Mail", "Battle Items", "Key Items"],
	"close_bag": "CLOSE BAG",
	"close_bag_desc": "Close the Bag.",
	"use": "Use",
	"give": "Give",
	"toss": "Toss",
	"cancel": "Cancel",
	"yes": "Yes",
	"no": "No",
	"selected": "%s is selected.",
	"use_on": "Use %s on which Pokémon?",
	"give_to": "Give %s to which Pokémon?",
	"confirm_toss": "Throw away the %s?",
	"tossed": "Threw away the %s.",
	"no_pokemon": "There is no Pokémon.",
}

const FOLDER := "Graphics/UI/Bag"
const POCKETS := 8
const ROWS := 7
const DESC_X := 88
const DESC_Y := 288
const DESC_W := 384
const LIST_COLOR := Color8(88, 88, 80)
const LIST_SHADOW := Color8(168, 184, 184)

## 1 .. 8, as "Pocket" in PBS/items.txt.
var pocket := 1
## The list of the pocket and one more row: "CLOSE BAG".
var cursor: UI.ListCursor

var _opts: Dictionary
var _textures := {}
## The item ids of the open pocket; _refresh() reads them again.
var _list: Array = []


func _init(p_world, opts := {}) -> void:
	super(p_world)
	_opts = opts
	show_map = false
	# start in the first pocket that holds something
	for i in range(1, POCKETS + 1):
		if not items(i).is_empty():
			pocket = i
			break
	_list = items()
	cursor = UI.ListCursor.new(_list.size() + 1, ROWS)


## The item ids of a pocket (of the open one if left out), sorted by name.
func items(of_pocket: int = 0) -> Array:
	if of_pocket <= 0:
		of_pocket = pocket
	var filter: Variant = _opts.get("filter")
	var out: Array = []
	for id in Game.bag:
		var item := str(id)
		if int(Game.bag[id]) <= 0 or int(PBS.item(item).get("Pocket", 1)) != of_pocket:
			continue
		if filter is Callable and (filter as Callable).is_valid() and not bool((filter as Callable).call(item)):
			continue
		out.append(item)
	out.sort_custom(func(a: String, b: String) -> bool: return Pkmn.item_name(a).naturalnocasecmp_to(Pkmn.item_name(b)) < 0)
	return out


## The item under the cursor, "" on "CLOSE BAG".
func selected_item() -> String:
	return _list[cursor.index] if cursor.index >= 0 and cursor.index < _list.size() else ""


## Reads the list again after the bag changed; the cursor stays where it is.
func _refresh() -> void:
	_list = items()
	cursor.set_count(_list.size() + 1)


func handle_input() -> void:
	var left: bool = input.repeat("LEFT")
	if left or input.repeat("RIGHT"):
		pocket = (pocket - 1 + (POCKETS - 1 if left else 1)) % POCKETS + 1
		_list = items()
		cursor = UI.ListCursor.new(_list.size() + 1, ROWS)
		se("cursor")
		return
	cursor.update(input, se.bind("cursor"))
	if input.trigger("BACK"):
		se("cancel")
		close("")
		return
	if not input.trigger("USE"):
		return
	se("decision")
	var item := selected_item()
	if item == "":
		close("")
	elif bool(_opts.get("choose", false)):
		close(item)
	else:
		act(_item_commands.bind(item))


func _item_commands(item: String) -> void:
	var item_name := Pkmn.item_name(item)
	var use := FieldItems.field_use(item)
	var commands: Array = []
	if use != "none":
		commands.append(TEXT["use"])
	if not FieldItems.is_important(item):
		commands.append_array([TEXT["give"], TEXT["toss"]])
	commands.append(TEXT["cancel"])
	var r := await ask(TEXT["selected"] % item_name, commands, commands.size() - 1)
	var command: String = commands[r] if r >= 0 and r < commands.size() else TEXT["cancel"]
	if command == TEXT["use"]:
		await _use(item, use)
	elif command == TEXT["give"]:
		var give := func(p: Dictionary) -> void: await FieldItems.give_item(world, p, item)
		await _choose_pokemon(TEXT["give_to"] % item_name, Callable(), give)
	elif command == TEXT["toss"]:
		var answer := await ask(TEXT["confirm_toss"] % item_name, [TEXT["yes"], TEXT["no"]], 1)
		if answer == 0:
			Game.remove_item(item, Game.item_quantity(item))
			_refresh()
			await say(TEXT["tossed"] % Pkmn.item_name(item, 2))
	_refresh()


func _use(item: String, use: String) -> void:
	if use == "direct":
		var used_up: bool = await FieldItems.use_direct(world, item)
		if used_up:
			Game.remove_item(item)
			# a Repel works on the map: the bag closes, as in the reference engine
			close("")
		return
	var note := func(p: Dictionary) -> String: return FieldItems.annotate(item, p)
	var apply := func(p: Dictionary) -> void:
		var used_up: bool = await FieldItems.use_on_pokemon(world, item, p)
		if used_up:
			Game.remove_item(item)
	await _choose_pokemon(TEXT["use_on"] % Pkmn.item_name(item), note, apply)


## The party screen in choose mode. action runs for the Pokémon the player picks, while
## the party is still shown: what happens to it is seen there.
func _choose_pokemon(help: String, annotate: Callable, action: Callable) -> void:
	if Game.party.is_empty():
		await say(TEXT["no_pokemon"])
		return
	var opts := {"choose": true, "help": help, "action": action}
	if annotate.is_valid():
		opts["annotate"] = annotate
	await Party.new(world, opts).open()


func _img(file_name: String) -> Texture2D:
	if not _textures.has(file_name):
		_textures[file_name] = image(FOLDER, file_name)
	return _textures[file_name]


func _item_icon(item: String) -> Texture2D:
	var path := item_icon_path(item)
	if not _textures.has(path):
		_textures[path] = Game.load_texture(path)
	return _textures[path]


## Path of the icon of an item (see PBS.item_graphic).
static func item_icon_path(item: String) -> String:
	return PBS.item_graphic(item)


## Breaks a text into lines that are at most max_w wide in the normal font.
static func wrap_text(s: String, max_w: float) -> Array:
	var out: Array = []
	var line := ""
	for word in s.split(" ", false):
		var longer: String = word if line == "" else line + " " + word
		if line != "" and UI.text_width(longer) > max_w:
			out.append(line)
			line = word
		else:
			line = longer
	if line != "":
		out.append(line)
	return out


func draw(ui) -> void:
	var bg := _img("bg_%d" % pocket)
	if bg != null:
		ui.image(bg, 0, 0)
	else:
		ui.fill(Rect2(0, 0, UI.W, UI.H), Color8(232, 208, 136))
	ui.image(_img("bag_%d" % pocket), 30, 20)
	# icon_pocket.png: the upper row holds the icons of the open pocket, 28 pixels each
	ui.image_region(_img("icon_pocket"), Rect2((pocket - 1) * 28, 0, 28, 28), Rect2(2 + (pocket - 1) * 22, 226, 28, 28))
	ui.text(TEXT["pockets"][pocket - 1], 94, 180, {"align": "center", "color": LIST_COLOR, "shadow": LIST_SHADOW, "max_w": 170})

	for r in ROWS:
		var i: int = cursor.top + r
		if i > _list.size():
			break
		var y := 30 + r * 32
		if i == cursor.index:
			# Essentials draws the whole cursor image 20 pixels above the text of its row
			var frame := _img("cursor")
			if frame != null:
				ui.image(frame, 168 + 16, y - 20)
			else:
				ui.cursor_arrow(186, y + 8, LIST_COLOR)
		if i == _list.size():
			ui.text(TEXT["close_bag"], 200, y, {"color": LIST_COLOR, "shadow": LIST_SHADOW})
			continue
		var item: String = _list[i]
		ui.text(Pkmn.item_name(item), 200, y, {"color": LIST_COLOR, "shadow": LIST_SHADOW, "max_w": 160})
		if not FieldItems.is_important(item):
			ui.text("×%d" % Game.item_quantity(item), 420, y, {"align": "right", "color": LIST_COLOR, "shadow": LIST_SHADOW})

	# the description: three lines in the box of the background, as the text window of
	# Essentials at 72, 272 has them
	var light := {"color": UI.LIGHT, "shadow": UI.LIGHT_SHADOW}
	var selected := selected_item()
	if selected == "":
		ui.text(TEXT["close_bag_desc"], DESC_X, DESC_Y, light)
		return
	var icon := _item_icon(selected)
	if icon != null:
		ui.image(icon, 48 - icon.get_width() / 2.0, 336 - icon.get_height() / 2.0)
	var lines := wrap_text(str(PBS.item(selected).get("Description", "")), DESC_W)
	for k in mini(3, lines.size()):
		ui.text(lines[k], DESC_X, DESC_Y + k * 32, light)
