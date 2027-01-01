extends "res://yarxp/scene.gd"
## The Poké Mart: buying items of a stock and selling items of the bag. Written by YaRXP.
## Event scripts reach it through pbPokemonMart (bridge.gd):
##   const Mart := preload("res://yarxp/mart.gd")
##   await Mart.pokemon_mart(world, ["POTION", "POKEBALL"])            # Buy / Sell / Quit
##   await Mart.pokemon_mart(world, ["POTION"], "Hi! What do you need?")
## The script itself is the buy screen (Graphics/UI/Mart):
##   await Mart.new(world, ["POTION", "POKEBALL"]).open()
## Selling picks the item in the bag (bag.gd), so it needs that script.

const Pkmn := preload("res://yarxp/pokemon.gd")

const TEXT := {
	"welcome": "Welcome! How may I help you?",
	"anything_else": "Is there anything else I can do for you?",
	"buy": "Buy",
	"sell": "Sell",
	"quit": "Quit",
	"bye": "Please come again!",
	"not_enough_money": "You don't have enough money.",
	"buy_confirm": "%d× %s, that will be $%d. OK?",
	"here_you_go": "Here you are! Thank you!",
	"premier_bonus": "I'll throw in a Premier Ball, too.",
	"leave_shop": "Quit shopping.",
	"in_bag": "In Bag: %d",
	"sell_confirm": "I can pay $%d for %d× %s. Would that be OK?",
	"got_money": "You received $%d.",
	"cannot_sell": "Oh, no. I can't buy %s.",
	"cancel": "Cancel",
	"yes": "Yes",
	"no": "No",
	"money": "$%d",
	"quantity": "× %02d",
	"machine": "%s %s",
	"no_bag": "selling items: the bag is not available",
}

const FOLDER := "Graphics/UI/Mart"
const ROWS := 7
const ROW_H := 32
## Where the list is in Graphics/UI/Mart/bg (Essentials Window_PokemonMart): the cursor
## image, the names, the right edge of the prices and the text of the first row.
const CURSOR_X := 196
const NAME_X := 212
const PRICE_X := 492
const LIST_Y := 32
## The bar at the bottom: the middle of the item icon, the description and its width.
const ICON_X := 36
const ICON_Y := 334
const DESC_X := 80
const DESC_Y := 292
const DESC_W := 420
const DESC_LINES := 3
const DESC_LINE_H := 30
## Without the graphics the description is in a window, which has room for two lines.
const PLAIN_DESC_Y := 304
const PLAIN_DESC_LINES := 2
const PLAIN_DESC_LINE_H := 32
const MAX_PER_PURCHASE := 99

const LIST_TEXT := {"color": Color8(88, 88, 80), "shadow": Color8(168, 184, 184)}
const LIGHT_TEXT := {"color": UI.LIGHT, "shadow": UI.LIGHT_SHADOW}

var stock: Array
var cursor: UI.ListCursor

var _bg: Texture2D
var _cursor_image: Texture2D
var _icons := {}
var _descriptions := {}


# ---------------------------------------------------------------------------
# the shop as events use it

## The talk with the clerk: Buy, Sell, Quit. stock: item ids; left out are ids
## PBS/items.txt does not have, and key items the player has already (as in Essentials:
## there is only one of each). speech: the greeting, "" for the usual one.
static func pokemon_mart(world, stock: Array, speech: String = "") -> void:
	var valid: Array = []
	for id in stock:
		var item := str(id)
		if not PBS.item(item).is_empty() and not (is_important(item) and Game.item_quantity(item) > 0):
			valid.append(item)
	var first := true
	while true:
		var text: String = TEXT["anything_else"]
		if first:
			text = speech if speech != "" else TEXT["welcome"]
		first = false
		var r: Variant = await world.message.show(text, {"items": [TEXT["buy"], TEXT["sell"], TEXT["quit"]], "cancel": 3})
		if r is int and r == 0:
			await new(world, valid).open()
		elif r is int and r == 1:
			await sell(world)
		else:
			break
	await world.message.show(TEXT["bye"])


## Selling: the player picks items in the bag, one after the other, until the bag is closed.
static func sell(world) -> void:
	var bag: GDScript = world.part("bag")
	if bag == null:
		Game.unsupported(TEXT["no_bag"])
		return
	while true:
		var chosen: Variant = await bag.new(world, {"choose": true, "filter": func(id: String) -> bool: return can_sell(id)}).open()
		var item: String = chosen if chosen is String else ""
		if item == "":
			return
		# a bag that shows more than the filter allows
		if not can_sell(item) or Game.item_quantity(item) <= 0:
			await world.message.show(TEXT["cannot_sell"] % Pkmn.item_name(item, 2))
			continue
		var pays := sell_price(item)
		var n: int = await Quantity.new(world, Game.item_quantity(item), pays).open()
		if n <= 0:
			continue
		var ok: Variant = await world.message.show(TEXT["sell_confirm"] % [n * pays, n, Pkmn.item_name(item, n)],
				{"items": [TEXT["yes"], TEXT["no"]], "cancel": 2})
		if not (ok is int and ok == 0):
			continue
		Game.remove_item(item, n)
		Game.money += n * pays
		Game.audio.play_se({"name": "Mart buy item"})
		await world.message.show(TEXT["got_money"] % (n * pays))


static func price(item: String) -> int:
	return int(PBS.item(item).get("Price", 0))


## What a shop pays for an item: SellPrice of PBS/items.txt, else half the price.
static func sell_price(item: String) -> int:
	var data: Dictionary = PBS.item(item)
	if data.has("SellPrice"):
		return int(data["SellPrice"])
	@warning_ignore("integer_division")
	return int(data.get("Price", 0)) / 2


## Key items, TMs and HMs: bought once and never sold (TRs are used up, they count as
## normal items).
static func is_important(item: String) -> bool:
	return Pkmn.is_important(item)


static func can_sell(item: String) -> bool:
	return sell_price(item) > 0 and not is_important(item)


## The name in the list; a TM, TR or HM with the name of its move, as in Essentials.
static func list_name(item: String) -> String:
	var move := str(PBS.item(item).get("Move", ""))
	if move != "":
		return TEXT["machine"] % [Pkmn.item_name(item), Pkmn.move_name(move)]
	return Pkmn.item_name(item)


## Splits a text into lines that are at most max_w wide.
static func wrap_lines(text: String, max_w: float) -> Array:
	var out: Array = []
	var line := ""
	for word in text.split(" ", false):
		var longer: String = word if line == "" else line + " " + word
		if line != "" and UI.text_width(longer) > max_w:
			out.append(line)
			line = word
		else:
			line = longer
	if line != "":
		out.append(line)
	return out


# ---------------------------------------------------------------------------
# the buy screen

func _init(p_world, p_stock: Array) -> void:
	super(p_world)
	stock = p_stock
	cursor = UI.ListCursor.new(stock.size() + 1, ROWS)
	_bg = image(FOLDER, "bg")
	_cursor_image = image(FOLDER, "cursor")


## The item under the cursor, "" on the last row ("Cancel").
func selected() -> String:
	return str(stock[cursor.index]) if cursor.index < stock.size() else ""


func handle_input() -> void:
	cursor.update(input, func() -> void: se("cursor"))
	if input.trigger("BACK"):
		se("cancel")
		close()
	elif input.trigger("USE"):
		se("decision")
		var item := selected()
		if item == "":
			close()
		else:
			act(_buy.bind(item))


func _buy(item: String) -> void:
	var cost := price(item)
	if Game.money < cost:
		await say(TEXT["not_enough_money"])
		return
	@warning_ignore("integer_division")
	var most := mini(MAX_PER_PURCHASE, Game.money / maxi(1, cost))
	var n := 1
	if not is_important(item):
		n = await Quantity.new(world, most, cost).open()
	if n <= 0:
		return
	var answer := await ask(TEXT["buy_confirm"] % [n, Pkmn.item_name(item, n), n * cost], [TEXT["yes"], TEXT["no"]], 1)
	if answer != 0:
		return
	Game.money -= n * cost
	Game.add_item(item, n)
	Game.audio.play_se({"name": "Mart buy item"})
	if is_important(item):
		# sold out: the list is the one of pokemon_mart(), so it stays away for this visit
		stock.erase(item)
		cursor.set_count(stock.size() + 1)
	await say(TEXT["here_you_go"])
	if item == "POKEBALL" and n >= 10 and not PBS.item("PREMIERBALL").is_empty():
		@warning_ignore("integer_division")
		Game.add_item("PREMIERBALL", n / 10)
		await say(TEXT["premier_bonus"])


## The icon of an item (see PBS.item_graphic). "" gives the icon of the last row.
func _icon(item: String) -> Texture2D:
	if not _icons.has(item):
		_icons[item] = image("Graphics/Items", "back") if item == "" else Game.load_texture(PBS.item_graphic(item))
	return _icons[item]


func _description(item: String) -> Array:
	if not _descriptions.has(item):
		_descriptions[item] = wrap_lines(str(PBS.item(item).get("Description", "")), DESC_W).slice(0, DESC_LINES)
	return _descriptions[item]


func draw(ui) -> void:
	var skin := choice_skin()
	if _bg != null:
		ui.image(_bg, 0, 0)
	else:
		# a game without the graphics of the shop: plain windows in the same places
		ui.skin(skin, CURSOR_X - 16, LIST_Y - 16, UI.W - CURSOR_X + 16, ROWS * ROW_H + 32)
		ui.skin(skin, 0, 288, UI.W, 96)
	ui.skin(skin, 0, 0, 180, 64)
	ui.text(TEXT["money"] % Game.money, 160, 16, {"align": "right"})
	_draw_list(ui)
	_draw_description(ui)
	if selected() != "":
		ui.skin(skin, 0, 64, 180, 64)
		ui.text(TEXT["in_bag"] % Game.item_quantity(selected()), 20, 80)


func _draw_list(ui) -> void:
	for row in ROWS:
		var i := cursor.top + row
		if i > stock.size():
			break
		var y := LIST_Y + row * ROW_H
		if i == cursor.index:
			if _cursor_image != null:
				# the frame is four pixels thick, the text stands inside it
				ui.image(_cursor_image, CURSOR_X, y - 4)
			else:
				ui.cursor_arrow(CURSOR_X, y + 8)
		if i == stock.size():
			ui.text(TEXT["cancel"], NAME_X, y, LIST_TEXT)
			continue
		var id := str(stock[i])
		var cost: String = TEXT["money"] % price(id)
		var name_w := PRICE_X - NAME_X - UI.text_width(cost) - 12
		ui.text(list_name(id), NAME_X, y, LIST_TEXT.merged({"max_w": name_w}))
		ui.text(cost, PRICE_X, y, LIST_TEXT.merged({"align": "right"}))
	@warning_ignore("integer_division")
	var middle := (CURSOR_X + UI.W) / 2
	if cursor.top > 0:
		ui.arrow(middle, LIST_Y - 16, true)
	if cursor.top + ROWS < stock.size() + 1:
		ui.arrow(middle, LIST_Y + ROWS * ROW_H + 2, false)


func _draw_description(ui) -> void:
	var item := selected()
	var icon := _icon(item)
	if icon != null:
		ui.image(icon, ICON_X - icon.get_width() / 2.0, ICON_Y - icon.get_height() / 2.0)
	var plain := _bg == null
	var style: Dictionary = {} if plain else LIGHT_TEXT
	var y := PLAIN_DESC_Y if plain else DESC_Y
	if item == "":
		ui.text(TEXT["leave_shop"], DESC_X, y, style)
		return
	var lines := _description(item)
	for k in mini(lines.size(), PLAIN_DESC_LINES if plain else DESC_LINES):
		ui.text(lines[k], DESC_X, y + k * (PLAIN_DESC_LINE_H if plain else DESC_LINE_H), style)


# ---------------------------------------------------------------------------

## The window that asks how many: up / down one, left / right ten. Gives 0 when cancelled.
##   var n: int = await Mart.Quantity.new(world, 99, 200).open()
class Quantity extends "res://yarxp/scene.gd":
	var quantity := 1
	var most := 1
	var unit_price := 0

	func _init(p_world, p_most: int, p_unit_price: int) -> void:
		super(p_world)
		most = maxi(1, p_most)
		unit_price = p_unit_price

	func handle_input() -> void:
		var old := quantity
		if input.repeat("UP"):
			quantity = 1 if quantity >= most else quantity + 1
		if input.repeat("DOWN"):
			quantity = most if quantity <= 1 else quantity - 1
		if input.repeat("RIGHT"):
			quantity = mini(most, quantity + 10)
		if input.repeat("LEFT"):
			quantity = maxi(1, quantity - 10)
		if old != quantity:
			se("cursor")
		if input.trigger("USE"):
			se("decision")
			close(quantity)
		elif input.trigger("BACK"):
			se("cancel")
			close(0)

	func draw(ui) -> void:
		ui.skin(choice_skin(), 252, 224, 256, 64)
		ui.text(TEXT["quantity"] % quantity, 272, 240)
		ui.text(TEXT["money"] % (quantity * unit_price), 488, 240, {"align": "right"})
