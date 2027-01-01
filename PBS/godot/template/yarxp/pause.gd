extends "res://yarxp/scene.gd"
## The pause menu over the map: Pokédex, Pokémon, Bag, the trainer card, Save and Exit.
## The world opens it when the player presses the menu button. Written by YaRXP.
##   await world.part("pause").open_menu(world)
## "Pokédex" is only there once the player has one (Game.has_pokedex), "Pokémon" only with
## a Pokémon in the party. The trainer card (class TrainerCard) is part of this script.

const Party := preload("res://yarxp/party.gd")
const Bag := preload("res://yarxp/bag.gd")
const Pokedex := preload("res://yarxp/pokedex.gd")
const FieldItems := preload("res://yarxp/field_items.gd")

const TEXT := {
	"pokedex": "Pokédex",
	"pokemon": "Pokémon",
	"bag": "Bag",
	"save": "Save",
	"exit": "Exit",
	"yes": "Yes",
	"no": "No",
	"ask_save": "Would you like to save the game?",
	"saved": "\\PN saved the game.",
	"not_saved": "The game could not be saved.",
	"money": "$%d",
	"trainer_card": "TRAINER CARD",
	"card_name": "Name",
	"card_money": "Money",
	"card_pokedex": "Pokédex",
	"card_time": "Time",
	"card_badges": "Badges",
}

var index := 0
## The entries that are there right now, in their order: "pokedex", "pokemon", "bag",
## "card", "save", "exit".
var entries: Array = []


## Shows the pause menu; returns when the player has closed it.
static func open_menu(p_world) -> void:
	await new(p_world).open()


func _init(p_world) -> void:
	super(p_world)
	_build()


func _build() -> void:
	entries = []
	if Game.has_pokedex:
		entries.append("pokedex")
	if not Game.party.is_empty():
		entries.append("pokemon")
	entries.append_array(["bag", "card", "save", "exit"])
	index = mini(index, entries.size() - 1)


func _label(entry: String) -> String:
	return Game.player_name if entry == "card" else str(TEXT[entry])


func handle_input() -> void:
	if input.repeat("DOWN"):
		index = (index + 1) % entries.size()
		se("cursor")
	if input.repeat("UP"):
		index = (index + entries.size() - 1) % entries.size()
		se("cursor")
	if input.trigger("BACK") or input.trigger("ACTION"):
		se("cancel")
		close()
	elif input.trigger("USE"):
		se("decision")
		act(_run.bind(entries[index]))


## Runs an entry. The menu closes after "Exit" and after the game was saved.
func _run(entry: String) -> void:
	var close_after := false
	match entry:
		"pokedex":
			await Pokedex.new(world).open()
		"pokemon":
			await Party.new(world).open()
		"bag":
			await Bag.new(world).open()
		"card":
			await TrainerCard.new(world).open()
		"save":
			close_after = await _save()
		"exit":
			close_after = true
	# the party may be empty now, or the Pokédex new
	_build()
	if close_after:
		close()


func _save() -> bool:
	var answer := await ask(TEXT["ask_save"], [TEXT["yes"], TEXT["no"]], 1)
	if answer != 0:
		return false
	if Game.save_game():
		FieldItems.jingle("GUI save game")
		await say(TEXT["saved"])
		return true
	await say(TEXT["not_saved"])
	return false


func draw(ui) -> void:
	var labels: Array = []
	for entry in entries:
		labels.append(_label(entry))
	var skin := choice_skin()
	ui.list_window(skin, UI.W - 196, 0, 196, labels, index)
	ui.skin(skin, 0, 0, 220, 64)
	ui.text(TEXT["money"] % Game.money, 200, 16, {"align": "right"})


## The trainer card: name, money, caught Pokémon, play time and badges. Confirm or back
## closes it.
class TrainerCard extends "res://yarxp/scene.gd":
	## The play time as hours:minutes.
	static func play_time(ticks_played: int) -> String:
		@warning_ignore("integer_division")
		var seconds := ticks_played / 40
		@warning_ignore("integer_division")
		return "%d:%02d" % [seconds / 3600, (seconds % 3600) / 60]

	func handle_input() -> void:
		if input.trigger("BACK") or input.trigger("USE"):
			se("cancel")
			close()

	func draw(ui) -> void:
		ui.skin(choice_skin(), 32, 48, UI.W - 64, 288)
		ui.text(TEXT["trainer_card"], UI.W / 2.0, 64, {"align": "center"})
		var rows := [
			[TEXT["card_name"], Game.player_name],
			[TEXT["card_money"], TEXT["money"] % Game.money],
			[TEXT["card_pokedex"], str(Game.owned.size())],
			[TEXT["card_time"], play_time(Game.play_time_ticks)],
			[TEXT["card_badges"], str(Game.badges.count(true))],
		]
		for i in rows.size():
			ui.text(rows[i][0], 64, 112 + i * 40)
			ui.text(rows[i][1], UI.W - 64, 112 + i * 40, {"align": "right"})
