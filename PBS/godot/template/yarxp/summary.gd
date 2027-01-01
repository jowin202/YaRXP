extends "res://yarxp/scene.gd"
## The summary of a Pokémon: picture, level and types on the left; on the right the page
## "STATS" (stats, Exp., ability, nature) or "MOVES". Written by YaRXP.
##   const Summary := preload("res://yarxp/summary.gd")
##   await Summary.new(world, Game.party, 0).open()
## Left / right changes the page, up / down the Pokémon of the list; confirm or back closes.

const Pkmn := preload("res://yarxp/pokemon.gd")

const TEXT := {
	"stats": "STATS",
	"moves": "MOVES",
	"hint": "◀ ▶ page   ▲ ▼ Pokémon",
	"level": "Lv. %d",
	"exp_points": "Exp. Points: %d",
	"to_next": "To next Lv.: %d",
	"ability": "Ability: %s",
	"nature_ot": "Nature: %s   OT: %s",
	"pp": "PP %d/%d",
	"power": "Power %d",
	"physical": "Physical",
	"special": "Special",
	"status": "Status",
	"status_names": {"SLEEP": "Sleep", "POISON": "Poison", "BURN": "Burn", "PARALYSIS": "Paralysis", "FROZEN": "Frozen"},
}

const PAGES := 2
const BACKGROUND := Color8(232, 224, 200)
const HEADER := Color8(200, 72, 64)
const HEADER_SHADOW := Color8(120, 40, 40)
const MALE := Color8(0, 112, 248)
const FEMALE := Color8(232, 32, 16)
const SHINY := Color8(232, 176, 32)
const BAR_BACK := Color8(200, 200, 200)
const BAR_EXP := Color8(64, 160, 232)
## The rows of the stats page after the hit points, as indices of Pkmn.STATS.
const STAT_ROWS := [Pkmn.ATTACK, Pkmn.DEFENSE, Pkmn.SPECIAL_ATTACK, Pkmn.SPECIAL_DEFENSE, Pkmn.SPEED]

var party: Array
var index := 0
var page := 0

var _sprites := {}  # path -> Texture2D
var _types: Texture2D


func _init(p_world, p_party: Array, p_index: int) -> void:
	super(p_world)
	party = p_party
	index = clampi(p_index, 0, maxi(0, party.size() - 1))
	show_map = false
	_types = image("Graphics/UI", "types")


func handle_input() -> void:
	if input.trigger("BACK") or input.trigger("USE"):
		se("cancel")
		close()
		return
	if input.repeat("DOWN") and index < party.size() - 1:
		index += 1
		se("cursor")
	if input.repeat("UP") and index > 0:
		index -= 1
		se("cursor")
	if input.repeat("RIGHT") or input.repeat("LEFT"):
		page = (page + 1) % PAGES
		se("cursor")


func _sprite(p: Dictionary) -> Texture2D:
	var path: String = PBS.pokemon_graphic(str(p.get("species", "")), "Front", bool(p.get("shiny", false)),
			int(p.get("form", 0)), int(p.get("gender", 2)) == 1)
	if not _sprites.has(path):
		_sprites[path] = Game.load_texture(path)
	return _sprites[path]


## The icon of a type: types.png holds one row of 28 pixels per type.
func _draw_type(ui, type_id: String, x: float, y: float) -> void:
	var t: Dictionary = PBS.pokemon_type(type_id)
	if _types != null and not t.is_empty():
		ui.image_region(_types, Rect2(0, int(t.get("IconPosition", 0)) * 28, 64, 28), Rect2(x, y, 64, 28))


func draw(ui) -> void:
	ui.fill(Rect2(0, 0, UI.W, UI.H), BACKGROUND)
	ui.fill(Rect2(0, 0, UI.W, 40), HEADER)
	ui.text(TEXT["stats"] if page == 0 else TEXT["moves"], 16, 6, {"color": UI.LIGHT, "shadow": HEADER_SHADOW})
	ui.text(TEXT["hint"], UI.W - 16, 10, {"align": "right", "small": true, "color": UI.LIGHT, "shadow": HEADER_SHADOW})
	var skin := choice_skin()
	ui.skin(skin, 8, 48, 200, 328)
	ui.skin(skin, 216, 48, 288, 328)
	if index < 0 or index >= party.size() or not (party[index] is Dictionary):
		return
	var p: Dictionary = party[index]

	# left side: picture and basic data
	var sprite := _sprite(p)
	if sprite != null:
		ui.image(sprite, 108 - sprite.get_width() / 2.0, 56)
	ui.text(Pkmn.display_name(p), 24, 216, {"max_w": 140})
	var gender := int(p.get("gender", 2))
	if gender != 2:
		ui.text("♂" if gender == 0 else "♀", 180, 216, {"color": MALE if gender == 0 else FEMALE})
	ui.text(TEXT["level"] % int(p.get("level", 1)), 24, 248)
	if bool(p.get("shiny", false)):
		ui.text("★", 180, 248, {"color": SHINY})
	var types := Pkmn.types(p)
	for i in types.size():
		_draw_type(ui, str(types[i]), 24 + i * 70, 284)
	var status := str(p.get("status", "NONE"))
	if TEXT["status_names"].has(status):
		ui.text(TEXT["status_names"][status], 24, 320, {"color": HEADER})

	if page == 0:
		_draw_stats(ui, p)
	else:
		_draw_moves(ui, p)


func _draw_stats(ui, p: Dictionary) -> void:
	var rows: Array = [[Pkmn.STAT_NAMES[Pkmn.HP], "%d/%d" % [int(p.get("hp", 0)), Pkmn.total_hp(p)]]]
	for s in STAT_ROWS:
		rows.append([Pkmn.STAT_NAMES[s], str(Pkmn.stat(p, s))])
	for i in rows.size():
		ui.text(rows[i][0], 236, 64 + i * 30, {"small": true})
		ui.text(rows[i][1], 484, 64 + i * 30, {"align": "right", "small": true})
	var e := Pkmn.exp_to_next(p)
	var start := int(e["start"])
	var next := int(e["next"])
	var points := int(p.get("exp", 0))
	ui.text(TEXT["exp_points"] % points, 236, 250, {"small": true})
	if int(p.get("level", 1)) < 100:
		ui.text(TEXT["to_next"] % (next - points), 236, 274, {"small": true})
	ui.fill(Rect2(236, 300, 248, 6), BAR_BACK)
	var part := clampf(float(points - start) / float(maxi(1, next - start)), 0.0, 1.0)
	ui.fill(Rect2(236, 300, roundf(248 * part), 6), BAR_EXP)
	ui.text(TEXT["ability"] % Pkmn.ability_name(Pkmn.ability(p)), 236, 314, {"small": true, "max_w": 248})
	var ot := str(p.get("ot", ""))
	ui.text(TEXT["nature_ot"] % [str(p.get("nature", "HARDY")).capitalize(), ot if ot != "" else "-"], 236, 340, {"small": true, "max_w": 248})


func _draw_moves(ui, p: Dictionary) -> void:
	var moves: Array = p.get("moves", [])
	for i in moves.size():
		if not (moves[i] is Dictionary):
			continue
		var m: Dictionary = moves[i]
		var id := str(m.get("id", ""))
		var data: Dictionary = PBS.move(id)
		var y := 64 + i * 64
		_draw_type(ui, str(data.get("Type", "NORMAL")), 232, y + 2)
		ui.text(Pkmn.move_name(id), 304, y, {"max_w": 184})
		ui.text(TEXT["pp"] % [int(m.get("pp", 0)), int(m.get("total_pp", 0))], 484, y + 30, {"align": "right", "small": true})
		if data.is_empty():
			continue
		var category := str(data.get("Category", "Status"))
		var line: String = TEXT["status"] if category == "Status" else (TEXT["physical"] if category == "Physical" else TEXT["special"])
		var power := int(data.get("Power", 0))
		if power > 0:
			line += "  " + TEXT["power"] % power
		# below the type icon, not below the name: next to the PP there is no room for
		# "Physical  Power 120"
		ui.text(line, 232, y + 30, {"small": true})
