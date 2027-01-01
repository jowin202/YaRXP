extends "res://yarxp/scene.gd"
## The Pokédex: the list of the species (the first regional dex of PBS/regional_dexes.txt,
## without one every species) up to the last one that was seen, and the entry of a seen
## species. Written by YaRXP.
##   const Pokedex := preload("res://yarxp/pokedex.gd")
##   await Pokedex.new(world).open()
## A species that was only seen shows its picture and name; one that was caught also its
## category, types, height, weight and text.

const Pkmn := preload("res://yarxp/pokemon.gd")
const Bag := preload("res://yarxp/bag.gd")

const TEXT := {
	"seen": "Seen: %d",
	"owned": "Owned: %d",
	"unknown": "-----",
	"owned_mark": "●",
	"not_caught": "Not caught yet.",
	"category": "%s Pokémon",
	"height_weight": "Height: %.1f m   Weight: %.1f kg",
}

const ROWS := 9
const LIST_X := 192
const LIST_W := 320
const BACKGROUND := Color8(200, 72, 64)

## The species ids of the list.
var list: Array = []
var cursor: UI.ListCursor


func _init(p_world) -> void:
	super(p_world)
	show_map = false
	var order := dex_order()
	# the list ends with the last species that was seen
	var last := 0
	for i in order.size():
		if Game.seen.has(order[i]):
			last = i
	list = order.slice(0, last + 1)
	cursor = UI.ListCursor.new(list.size(), ROWS)


## The species in the order of the Pokédex.
static func dex_order() -> Array:
	var out: Array = []
	var dexes: Array = PBS.order("regional_dexes")
	if not dexes.is_empty():
		for line in Pkmn.as_list(PBS.entry("regional_dexes", dexes[0]).get("lines")):
			if not (line is Dictionary):
				continue
			for id in Pkmn.as_list(line.get("values")):
				if not PBS.species(str(id)).is_empty():
					out.append(str(id))
	if out.is_empty():
		for id in PBS.order("pokemon"):
			out.append(str(id))
	return out


func handle_input() -> void:
	cursor.update(input, se.bind("cursor"))
	if input.trigger("BACK"):
		se("cancel")
		close()
	elif input.trigger("USE") and cursor.index < list.size():
		var species: String = list[cursor.index]
		if Game.seen.has(species):
			se("decision")
			act(func() -> void: await Entry.new(world, species).open())
		else:
			se("buzzer")


func draw(ui) -> void:
	ui.fill(Rect2(0, 0, UI.W, UI.H), BACKGROUND)
	# only the rows that are shown: the list can hold every species of the game, and this
	# runs in every frame
	var items: Array = []
	var marks: Array = []
	for i in range(cursor.top, mini(list.size(), cursor.top + ROWS)):
		var species: String = list[i]
		items.append("%03d  %s" % [i + 1, PBS.species_name(species) if Game.seen.has(species) else TEXT["unknown"]])
		marks.append(TEXT["owned_mark"] if Game.owned.has(species) else "")
	var skin := choice_skin()
	var h: float = ui.list_window(skin, LIST_X, 0, LIST_W, items, cursor.index - cursor.top, {"rows": ROWS, "right": marks})
	if cursor.top > 0:
		ui.arrow(LIST_X + LIST_W / 2.0, 6, true)
	if cursor.top + ROWS < list.size():
		ui.arrow(LIST_X + LIST_W / 2.0, h - 10, false)
	ui.skin(skin, 0, 0, 192, 112)
	ui.text(TEXT["seen"] % Game.seen.size(), 16, 16)
	ui.text(TEXT["owned"] % Game.owned.size(), 16, 56)


## The entry of one species; confirm or back closes it.
class Entry extends "res://yarxp/scene.gd":
	var species := ""
	var _sprite: Texture2D
	var _types: Texture2D
	var _lines: Array = []

	func _init(p_world, p_species: String) -> void:
		super(p_world)
		species = p_species
		show_map = false
		_sprite = Game.load_texture(PBS.pokemon_graphic(species, "Front"))
		_types = image("Graphics/UI", "types")
		_lines = Bag.wrap_text(str(PBS.species(species).get("Pokedex", "")), 450)

	func handle_input() -> void:
		if input.trigger("BACK") or input.trigger("USE"):
			se("cancel")
			close()

	func draw(ui) -> void:
		var data: Dictionary = PBS.species(species)
		ui.fill(Rect2(0, 0, UI.W, UI.H), BACKGROUND)
		ui.skin(choice_skin(), 8, 8, UI.W - 16, UI.H - 16)
		ui.image(_sprite, 24, 24)
		ui.text(PBS.species_name(species), 200, 32)
		if not Game.owned.has(species):
			ui.text(TEXT["not_caught"], 32, 200)
			return
		ui.text(TEXT["category"] % str(data.get("Category", "")), 200, 64, {"small": true})
		var types := Pkmn.as_list(data.get("Types"))
		for i in types.size():
			var t: Dictionary = PBS.pokemon_type(str(types[i]))
			if not t.is_empty():
				ui.image_region(_types, Rect2(0, int(t.get("IconPosition", 0)) * 28, 64, 28), Rect2(200 + i * 72, 100, 64, 28))
		ui.text(TEXT["height_weight"] % [float(data.get("Height", 0)), float(data.get("Weight", 0))], 200, 140, {"small": true, "max_w": 280})
		for i in mini(5, _lines.size()):
			ui.text(_lines[i], 32, 200 + i * 32)
