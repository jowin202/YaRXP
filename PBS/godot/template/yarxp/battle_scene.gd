extends "res://yarxp/scene.gd"
## The battle screen in the style of Essentials, written by YaRXP: backdrop and bases,
## the sprites of the Pokémon and the trainers, data boxes, the command and fight menus,
## the messages of the battle, the bars of HP and Exp. and the thrown ball.
## It is the UI object of battle.gd: the battle calls message(), command(), hp_changed()
## ... and waits for each of them.
##
##   const Battle := preload("res://yarxp/battle.gd")
##   const BattleScene := preload("res://yarxp/battle_scene.gd")
##   var scene := BattleScene.new(world, {"backdrop": "field", "trainer_type": "YOUNGSTER",
##       "player_trainer_type": "POKEMONTRAINER_Red", "victory_bgm": "Battle victory trainer"})
##   var battle := Battle.new({"party": Game.party, "foe_party": foes, "player_name": Game.player_name}, scene)
##   var result: String = await scene.play(battle)   # "win", "lose", "run" or "caught"
##
## Graphics of the game it uses: Graphics/Battlebacks/<backdrop>_bg, _base0, _base1 and
## _message, Graphics/UI/Battle, Graphics/UI/types, Graphics/Pokemon/Front, Back and
## Shadow, Graphics/Trainers/<type> and <type>_back, Graphics/Items for the ball.
## The bag and the party are plain lists here, as are the targets of a double battle.
## Transition (at the end of this file) is the change from the map to the battle.

const Pkmn := preload("res://yarxp/pokemon.gd")
const Battle := preload("res://yarxp/battle.gd")

const TEXT := {
	"what_will_do": "What will\n{1} do?",
	"choose_target": "Choose a target.",
	"choose_switch": "Choose a Pokémon.",
	"already_out": "{1} is already in battle!",
	"no_energy": "{1} has no energy left to battle!",
	"egg": "An Egg can't battle!",
	"no_items": "No usable items.",
	"bag": "Bag",
	"item_no_effect": "It won't have any effect.",
	"wants_to_learn": "{1} wants to learn {2}, but it already knows four moves. Forget a move?",
	"forget_which": "Which move should be forgotten?",
	"yes": "Yes",
	"no": "No",
	"pp": "PP: {1}/{2}",
	"party_row": "{1}  Lv.{2}  {3}/{4}",
	"heal_row": "{1}  {2}/{3}",
	"item_row": "{1}  x{2}",
	"male": "♂",
	"female": "♀",
}

const W := 512
const H := 384
## Top of the message box and the menus.
const BOTTOM := H - 96
## Where the bases stand: the player's by the bottom edge of its graphic, the foe's by its centre.
const PLAYER_BASE := Vector2(128, 304)
const FOE_BASE := Vector2(384, 176)
## Where the trainers stand (bottom centre of their sprites), from Essentials pbTrainerPosition.
const PLAYER_TRAINER := Vector2(128, 288)
const FOE_TRAINER := Vector2(384, 182)
## Shift of the battlers 0 to 3 in a double battle (Essentials Battle::Scene.pbBattlerPosition).
const DOUBLE_SHIFT := [Vector2(-48, 0), Vector2(48, 0), Vector2(32, 16), Vector2(-32, -16)]
## Shift of their data boxes (PokemonDataBox#initializeDataBoxGraphic).
const DOUBLE_BOX_SHIFT := [Vector2(-12, -20), Vector2(12, -34), Vector2(0, 34), Vector2(0, 20)]
const INTRO_TICKS := 30
## Rows of Graphics/UI/Battle/icon_statuses.
const STATUS_ROW := {"SLEEP": 0, "POISON": 1, "BURN": 2, "PARALYSIS": 3, "FROZEN": 4}
const BADLY_POISONED_ROW := 5
## Rows of Graphics/UI/Battle/cursor_command for the four buttons Fight, Bag, Pokémon, Run.
const COMMAND_ROWS := [0, 2, 1, 3]
const CANCEL_ROW := 9
const BUTTON_H := 46
const NAME_COLOR := Color8(72, 72, 72)
const NAME_SHADOW := Color8(184, 184, 184)
const MALE_COLOR := Color8(48, 96, 216)
const FEMALE_COLOR := Color8(248, 88, 40)
## Colours of the PP: none left, a quarter, a half.
const PP_COLORS := [[Color8(248, 72, 72), Color8(136, 48, 48)], [Color8(248, 136, 32), Color8(144, 72, 24)], [Color8(248, 192, 0), Color8(144, 104, 0)]]
## Rows of a list that fit above the message box.
const LIST_ROWS := 7
## Ticks a message without a button stays before the battle goes on.
const MESSAGE_TICKS := 24

## Sent after every game tick of this screen; the animations wait for it.
signal stepped

var battle  # battle.gd
var backdrop := "field"
## Trainer type of the foe, "" in a wild battle.
var trainer_type := ""
var player_trainer_type := "POKEMONTRAINER_Red"
## Music that starts when the battle is won, "" for none.
var victory_bgm := ""

## One per battler index: { visible, appear (0 to 1 while it comes out), sink (pixels it
## has sunk while fainting), flash, hp and exp as the bars show them, held (in a ball) }
var _sprites: Array = []
var _msg: Variant = null   # { lines, length, shown, wait, timer, done }
var _menu: Variant = null  # { kind = "command" / "fight" / "list", done, ... }
var _show_foe_trainer := false
var _player_trainer_visible := true
var _ball: Variant = null  # { item, frame, shakes, caught, phase }
var _intro := INTRO_TICKS
## 1 = black: the screen fades in at the start and out at the end.
var _black := 1.0
var _black_target := 0.0
var _textures := {}
var _move_colors := {}  # type id -> colour of the move names on its button


func _init(p_world, opts: Dictionary = {}) -> void:
	super(p_world)
	show_map = false
	backdrop = str(opts.get("backdrop", "field"))
	trainer_type = str(opts.get("trainer_type", ""))
	player_trainer_type = str(opts.get("player_trainer_type", player_trainer_type))
	victory_bgm = str(opts.get("victory_bgm", ""))
	for i in 4:
		_sprites.append({"visible": false, "appear": 0.0, "sink": 0.0, "flash": 0, "hp": 0.0, "exp": 0.0, "held": false})


## Shows the screen, plays the battle and fades out; returns its result.
func play(p_battle) -> String:
	setup(p_battle)
	_play()
	var result := str(await open())
	# the battle and its screen hold each other: let go, so that both are freed
	battle.ui = null
	battle = null
	return result


func _play() -> void:
	var result: String = await battle.run()
	await fade_out()
	close(result)


## Takes the battle and looks up what depends on the graphics of the game.
func setup(p_battle) -> void:
	battle = p_battle
	if _tex("Graphics/Battlebacks", backdrop + "_bg") == null:
		backdrop = "field"
	# Like Essentials: a move name has the colour of one pixel of the button of its type.
	var buttons := _tex("Graphics/UI/Battle", "cursor_fight")
	var img: Image = buttons.get_image() if buttons != null else null
	if img != null and not img.is_empty():
		if img.is_compressed():
			img.decompress()
		for id in PBS.entries("types"):
			var y := int(PBS.pokemon_type(str(id)).get("IconPosition", 0)) * BUTTON_H + 34
			if y < img.get_height():
				_move_colors[str(id)] = img.get_pixel(10, y)


func tick_scene(top: bool, accept_input: bool) -> void:
	super.tick_scene(top, accept_input)
	stepped.emit()


## Waits until the bases have slid in at the start of the battle.
func _intro_over() -> void:
	while _intro > 0:
		await stepped


func fade_out() -> void:
	_black_target = 1.0
	while _black < 1.0:
		await stepped


# ---------------------------------------------------------------------------
# what tests and other scripts may ask

## "command", "fight" or "list" while a menu is open, else "".
func menu_kind() -> String:
	return str(_menu["kind"]) if _menu != null else ""


## The selected entry of the open menu.
func menu_index() -> int:
	if _menu == null:
		return -1
	return int(_menu["cursor"].index) if _menu["kind"] == "list" else int(_menu["index"])


## The entries of an open list.
func menu_items() -> Array:
	return _menu["items"] if _menu != null and _menu["kind"] == "list" else []


## The text in the message box ("" if none).
func message_text() -> String:
	if _msg != null:
		return " ".join(PackedStringArray(_msg["lines"]))
	if _menu != null and _menu["kind"] == "list":
		return " ".join(PackedStringArray(_menu["lines"]))
	return ""


## True while a message is fully shown and waits for a button.
func message_waiting() -> bool:
	return _msg != null and not _msg["done"] and _msg["wait"] and int(_msg["timer"]) > 0


# ---------------------------------------------------------------------------
# graphics and data

func _tex(folder: String, file_name: String) -> Texture2D:
	var key := folder + "/" + file_name
	if not _textures.has(key):
		_textures[key] = Game.texture(folder, file_name)
	return _textures[key]


func _pokemon_tex(p: Dictionary, back: bool) -> Texture2D:
	var kind := "Back" if back else "Front"
	var key := "%s/%s/%d/%s/%s" % [kind, p.get("species", ""), int(p.get("form", 0)), p.get("shiny", false), p.get("gender", 2)]
	if not _textures.has(key):
		var path: String = PBS.pokemon_graphic(str(p.get("species", "")), kind, p.get("shiny", false) == true, int(p.get("form", 0)), int(p.get("gender", 2)) == 1)
		if path == "" and p.get("shiny", false) == true:
			path = PBS.pokemon_graphic(str(p.get("species", "")), kind, false, int(p.get("form", 0)), int(p.get("gender", 2)) == 1)
		_textures[key] = Game.load_texture(path)
	return _textures[key]


## PBS/pokemon_metrics.txt: where the sprites of a species stand.
func _metrics(p: Dictionary) -> Dictionary:
	var species := str(p.get("species", ""))
	var f: Dictionary = {}
	if int(p.get("form", 0)) > 0:
		f = PBS.entry("pokemon_metrics", "%s,%d" % [species, int(p["form"])])
	if f.is_empty():
		f = PBS.entry("pokemon_metrics", species)
	return {
		"back": _pair(f.get("BackSprite")), "front": _pair(f.get("FrontSprite")),
		"altitude": float(f.get("FrontSpriteAltitude", 0)), "shadow_x": float(f.get("ShadowX", 0)),
		"shadow_size": clampi(int(f.get("ShadowSize", 2)), 1, 3),
	}


static func _pair(v: Variant) -> Vector2:
	if v is Array and v.size() >= 2:
		return Vector2(float(v[0]), float(v[1]))
	return Vector2.ZERO


## Centre of the base a battler stands on.
func _position(b) -> Vector2:
	var base := PLAYER_BASE if b.side == 0 else FOE_BASE
	if int(battle.size[b.side]) < 2:
		return base
	return base + DOUBLE_SHIFT[b.index]


## Breaks a text into lines of at most max_w pixels.
static func _wrap(text: String, max_w: float) -> Array:
	var out: Array = []
	for para in text.split("\n"):
		var line := ""
		for word in para.split(" "):
			var test := line + " " + word if line != "" else word
			if line != "" and UI.text_width(test) > max_w:
				out.append(line)
				line = word
			else:
				line = test
		out.append(line)
	return out


# ---------------------------------------------------------------------------
# the calls of the battle

func message(text: String, wait: bool = true) -> void:
	await _intro_over()
	var lines := _wrap(world.message.plain_text(text), W - 64)
	var i := 0
	while i < lines.size():
		var page: Array = lines.slice(i, i + 2)
		i += 2
		var length := 0
		for l in page:
			length += str(l).length()
		# only the last page of a message may go on by itself
		var m := {"lines": page, "length": length, "shown": 0, "wait": wait or i < lines.size(), "timer": 0, "done": false}
		_msg = m
		while not m["done"]:
			await stepped


func command(b, _can_run: bool) -> Dictionary:
	var index := 0
	while true:
		index = await _command_menu(b, index)
		match index:
			0:
				var move: int = await _fight_menu(b)
				if move >= 0:
					var usable := false
					for m in b.pkmn.get("moves", []):
						if int(m.get("pp", 0)) > 0:
							usable = true
					return {"kind": "fight", "move": move if usable else Battle.STRUGGLE}
			1:
				var cmd: Dictionary = await _choose_item()
				if not cmd.is_empty():
					return cmd
			2:
				var chosen: int = await choose_replacement(battle.party, false)
				if chosen >= 0:
					return {"kind": "switch", "index": chosen}
			_:
				return {"kind": "run"}
	return {"kind": "run"}


func choose_target(user, candidates: Array) -> int:
	var labels: Array = []
	for b in candidates:
		labels.append(Pkmn.display_name(b.pkmn) if b.side == user.side else battle.battler_name(b))
	var i: int = await _list(TEXT["choose_target"], labels, true)
	return candidates[i].index if i >= 0 else -1


## The party as a list; returns the index of a Pokémon that can come in, -1 for "back"
## or after a choice that is not possible (the battle asks again when it must).
func choose_replacement(party: Array, forced: bool) -> int:
	var labels: Array = []
	for p in party:
		labels.append(Battle.fill(TEXT["party_row"], [Pkmn.display_name(p), p.get("level", 1), p.get("hp", 0), Pkmn.total_hp(p)]))
	var i: int = await _list(TEXT["choose_switch"], labels, not forced)
	if i < 0:
		return -1
	var chosen: Dictionary = party[i]
	for b in battle.active_on(0):
		if b.party_index == i:
			await message(Battle.fill(TEXT["already_out"], [Pkmn.display_name(chosen)]))
			return -1
	if chosen.get("egg", false) == true:
		await message(TEXT["egg"])
		return -1
	if Pkmn.fainted(chosen):
		await message(Battle.fill(TEXT["no_energy"], [Pkmn.display_name(chosen)]))
		return -1
	return i


func send_out(b, _trainer_name: String = "") -> void:
	var s: Dictionary = _sprites[b.index]
	s["visible"] = true
	s["held"] = false
	s["appear"] = 0.0
	s["sink"] = 0.0
	s["hp"] = float(b.pkmn.get("hp", 0))
	s["exp"] = float(b.pkmn.get("exp", 0))
	if b.side == 1 and trainer_type == "" and _intro > 0:
		# a wild Pokémon stands on its base from the start and slides in with it
		s["appear"] = 1.0
		await _intro_over()
		return
	if b.side == 0:
		_player_trainer_visible = false
	else:
		_show_foe_trainer = false
	play_se("Battle recall" if b.side == 0 else "Battle jump to ball")
	while float(s["appear"]) < 1.0:
		await stepped


func recall(b) -> void:
	play_se("Battle recall")
	var s: Dictionary = _sprites[b.index]
	s["held"] = true
	while float(s["appear"]) > 0.0:
		s["appear"] = maxf(0.0, float(s["appear"]) - 0.1)
		await stepped
	s["visible"] = false
	s["held"] = false


func hp_changed(b, _from: int) -> void:
	var s: Dictionary = _sprites[b.index]
	var target := float(b.pkmn.get("hp", 0))
	var step := maxf(1.0, Pkmn.total_hp(b.pkmn) / 40.0)
	while float(s["hp"]) != target:
		s["hp"] = move_toward(float(s["hp"]), target, step)
		await stepped


func exp_changed(b, _from: int, level_up: bool) -> void:
	var s: Dictionary = _sprites[b.index]
	var target := float(b.pkmn.get("exp", 0))
	var span := Pkmn.exp_to_next(b.pkmn)
	var step := maxf(1.0, (int(span["next"]) - int(span["start"])) / 50.0)
	play_se("Pkmn exp gain")
	while float(s["exp"]) < target:
		s["exp"] = minf(target, float(s["exp"]) + step)
		await stepped
	if level_up:
		play_se("Pkmn exp full")


func faint(b) -> void:
	var s: Dictionary = _sprites[b.index]
	play_se("Pkmn faint")
	while float(s["sink"]) < 160.0:
		s["sink"] = float(s["sink"]) + 8.0
		await stepped
	s["visible"] = false


func damage_flash(b, _effectiveness: float) -> void:
	var s: Dictionary = _sprites[b.index]
	s["flash"] = 16
	while int(s["flash"]) > 0:
		await stepped


## shakes below 0: the ball is only thrown (it cannot catch here). A caught Pokémon stays
## in the ball, which stays on the ground.
func throw_ball(item: String, shakes: int, caught: bool) -> void:
	var ball := {"item": item, "frame": 0, "shakes": shakes, "caught": caught, "phase": "throw"}
	_ball = ball
	play_se("Battle throw")
	while ball["phase"] != "done":
		await stepped
	if caught:
		for f in battle.active_on(1):
			_sprites[f.index]["visible"] = false
	else:
		_ball = null


## The screen is drawn again in every frame. Only the hit points in the data boxes follow
## the bars, so they are set here when they changed without one moving (a new level).
func refresh() -> void:
	for b in battle.all():
		_sprites[b.index]["hp"] = float(b.pkmn.get("hp", 0))


func learn_move(p: Dictionary, move: String) -> int:
	if not await _yes_no(Battle.fill(TEXT["wants_to_learn"], [Pkmn.display_name(p), Pkmn.move_name(move)])):
		return -1
	var items: Array = []
	for id in Pkmn.move_ids(p):
		items.append(Pkmn.move_name(str(id)))
	items.append(Pkmn.move_name(move))
	var r: int = await _list(TEXT["forget_which"], items, true)
	# the last entry is the new move: it is not learned then
	return r if r < items.size() - 1 else -1


func show_trainer(show: bool) -> void:
	_show_foe_trainer = show


func play_se(se_name: String) -> void:
	if se_name != "":
		Game.audio.play_se({"name": se_name})


## Plays a jingle. Some of them are sound effects in a game (Audio/SE): those are found too.
func play_me(me_name: String) -> void:
	Game.audio.play_jingle(me_name)


## The battle is won: the music changes while the last messages are shown.
func victory() -> void:
	if victory_bgm != "" and Game.asset("Audio/BGM", victory_bgm) != "":
		Game.audio.play_bgm({"name": victory_bgm})


## An item command was taken back: the item returns to the bag.
func return_item(item: String) -> void:
	if item != "":
		Game.add_item(item)


# ---------------------------------------------------------------------------
# menus

func _command_menu(b, index: int) -> int:
	_msg = null
	var m := {"kind": "command", "index": index, "battler": b, "done": false}
	_menu = m
	while not m["done"]:
		await stepped
	_menu = null
	return int(m["index"])


## Returns the index of the chosen move, -1 for "back".
func _fight_menu(b) -> int:
	_msg = null
	var m := {"kind": "fight", "index": 0, "battler": b, "done": false}
	_menu = m
	while not m["done"]:
		await stepped
	_menu = null
	return int(m["index"])


## A list in a window above the message box; returns the index, -1 when cancelled.
## lines: what the message box shows (default: the title).
func _list(title: String, items: Array, can_cancel: bool, lines: Array = []) -> int:
	_msg = null
	var m := {
		"kind": "list", "lines": lines if not lines.is_empty() else [title], "wrapped": not lines.is_empty(), "items": items,
		"cursor": UI.ListCursor.new(items.size(), mini(items.size(), LIST_ROWS)), "cancel": can_cancel, "result": -1, "done": false,
	}
	_menu = m
	while not m["done"]:
		await stepped
	_menu = null
	return int(m["result"])


func _yes_no(text: String) -> bool:
	await message(text, false)
	# the question stays in the box while the answer is chosen
	var lines := _wrap(world.message.plain_text(text), W - 64)
	var r: int = await _list(text, [TEXT["yes"], TEXT["no"]], true, lines.slice(maxi(0, lines.size() - 2)))
	return r == 0


## The bag: balls and medicine. Returns the item command, {} for "back". The item is
## taken out of the bag here.
func _choose_item() -> Dictionary:
	var usable: Array = []
	for k in Game.bag:
		if Game.item_quantity(str(k)) > 0 and (Pkmn.is_ball(str(k)) or Pkmn.HEAL_ITEMS.has(str(k))):
			usable.append(str(k))
	if usable.is_empty():
		await message(TEXT["no_items"])
		return {}
	var labels: Array = []
	for k in usable:
		labels.append(Battle.fill(TEXT["item_row"], [Pkmn.item_name(k), Game.item_quantity(k)]))
	var i: int = await _list(TEXT["bag"], labels, true)
	if i < 0:
		return {}
	var item: String = usable[i]
	var target := 0
	if not Pkmn.is_ball(item):
		var party: Array = battle.party
		labels = []
		for p in party:
			labels.append(Battle.fill(TEXT["heal_row"], [Pkmn.display_name(p), p.get("hp", 0), Pkmn.total_hp(p)]))
		target = await _list(Pkmn.item_name(item), labels, true)
		if target < 0:
			return {}
		if not Pkmn.can_use_heal(party[target], item):
			await message(TEXT["item_no_effect"])
			return {}
	Game.remove_item(item)
	return {"kind": "item", "item": item, "target": target}


# ---------------------------------------------------------------------------
# once per tick

func update() -> void:
	if _intro > 0:
		_intro -= 1
	_black = move_toward(_black, _black_target, 0.08)
	for s in _sprites:
		if s["visible"] and not s["held"] and float(s["appear"]) < 1.0:
			s["appear"] = minf(1.0, float(s["appear"]) + 0.08)
		if int(s["flash"]) > 0:
			s["flash"] = int(s["flash"]) - 1
	_update_ball()
	if _msg != null:
		var m: Dictionary = _msg
		if int(m["shown"]) < int(m["length"]):
			m["shown"] = mini(int(m["length"]), int(m["shown"]) + 2)
		else:
			m["timer"] = int(m["timer"]) + 1
			if not m["wait"] and int(m["timer"]) > MESSAGE_TICKS:
				# it stays in the box until the next message or menu
				m["done"] = true


func handle_input() -> void:
	if _msg != null and not _msg["done"]:
		var m: Dictionary = _msg
		if int(m["timer"]) == 0:
			if input.trigger("USE"):
				m["shown"] = m["length"]
		elif m["wait"] and (input.trigger("USE") or input.trigger("BACK")):
			se("cursor")
			m["done"] = true
			_msg = null
	elif _menu != null and not _menu["done"]:
		if _menu["kind"] == "list":
			_list_input(_menu)
		else:
			_button_input(_menu)


## The command menu and the fight menu: four buttons in two rows.
func _button_input(m: Dictionary) -> void:
	var fight: bool = m["kind"] == "fight"
	var count: int = (m["battler"].pkmn.get("moves", []) as Array).size() if fight else 4
	var index := int(m["index"])
	var old := index
	if input.repeat("LEFT") and index % 2 == 1:
		index -= 1
	if input.repeat("RIGHT") and index % 2 == 0 and index + 1 < count:
		index += 1
	if input.repeat("UP") and index >= 2:
		index -= 2
	if input.repeat("DOWN") and index + 2 < count:
		index += 2
	m["index"] = index
	if old != index:
		se("cursor")
	if input.trigger("USE"):
		se("decision")
		m["done"] = true
	elif input.trigger("BACK") and (fight or _is_second(m["battler"])):
		# back to the command menu, or (second Pokémon of a double battle) to the first one
		se("cancel")
		m["index"] = -1 if fight else 3
		m["done"] = true


func _list_input(m: Dictionary) -> void:
	var cursor: UI.ListCursor = m["cursor"]
	cursor.update(input, se.bind("cursor"))
	if input.trigger("USE"):
		se("decision")
		m["result"] = cursor.index
		m["done"] = true
	elif input.trigger("BACK") and m["cancel"]:
		se("cancel")
		m["result"] = -1
		m["done"] = true


## Is this the second Pokémon of the player in a double battle? Its "Run" is "Cancel".
func _is_second(b) -> bool:
	return battle.first_on(0) != b


func _update_ball() -> void:
	if _ball == null or battle == null or _ball["phase"] == "done":
		return
	var ball: Dictionary = _ball
	var foe = battle.first_on(1)
	var s: Dictionary = _sprites[foe.index if foe != null else 1]
	ball["frame"] = int(ball["frame"]) + 1
	var frame := int(ball["frame"])
	var shown := mini(3, int(ball["shakes"]))
	match str(ball["phase"]):
		"throw":
			if frame >= 24:
				if int(ball["shakes"]) < 0:
					ball["phase"] = "done"
					return
				ball["phase"] = "absorb"
				ball["frame"] = 0
				s["held"] = true
				play_se("Battle ball hit")
		"absorb":
			s["appear"] = maxf(0.0, 1.0 - frame / 16.0)
			if frame >= 16:
				ball["phase"] = "shake"
				ball["frame"] = 0
				play_se("Battle ball drop")
		"shake":
			if frame % 30 == 15 and frame < 30 * shown:
				play_se("Battle ball shake")
			if frame >= 30 * shown + 20:
				if ball["caught"]:
					play_se("Battle catch click")
				else:
					# it breaks free
					s["held"] = false
					s["appear"] = 1.0
				ball["phase"] = "done"


# ---------------------------------------------------------------------------
# drawing

func draw(ui) -> void:
	ui.image(_tex("Graphics/Battlebacks", backdrop + "_bg"), 0, 0)
	# at the start the two bases slide in from the sides, with everything on them
	var slide := float(_intro) / INTRO_TICKS * W
	var base0 := _tex("Graphics/Battlebacks", backdrop + "_base0")
	if base0 != null:
		ui.image(base0, PLAYER_BASE.x - base0.get_width() / 2.0 - slide, PLAYER_BASE.y - base0.get_height())
	var base1 := _tex("Graphics/Battlebacks", backdrop + "_base1")
	if base1 != null:
		ui.image(base1, FOE_BASE.x - base1.get_width() / 2.0 + slide, FOE_BASE.y - base1.get_height() / 2.0)

	# the foe's trainer: before the first Pokémon is out, and when the battle is won
	var foe_shown: bool = _sprites[1]["visible"] or _sprites[3]["visible"]
	var foe_appear := maxf(float(_sprites[1]["appear"]), float(_sprites[3]["appear"]))
	if trainer_type != "" and (_show_foe_trainer or (not foe_shown and (_intro > 0 or foe_appear == 0.0))):
		var tr := _tex("Graphics/Trainers", trainer_type)
		if tr != null:
			ui.image(tr, FOE_TRAINER.x - tr.get_width() / 2.0 + slide, FOE_TRAINER.y - tr.get_height())
	if battle != null:
		# from the back to the front: the far foe, the near foe, then the player's side
		var foes: Array = battle.active_on(1)
		for i in range(foes.size() - 1, -1, -1):
			_draw_battler(ui, foes[i], slide)
		for b in battle.active_on(0):
			_draw_battler(ui, b, slide)
	if _player_trainer_visible:
		var back := _tex("Graphics/Trainers", player_trainer_type + "_back")
		if back != null:
			# a sheet of square frames: the first one is the trainer standing
			var fw := float(mini(back.get_width(), back.get_height()))
			var fh := float(back.get_height())
			ui.image_region(back, Rect2(0, 0, fw, fh), Rect2(PLAYER_TRAINER.x - fw / 2.0 - slide, PLAYER_TRAINER.y - fh, fw, fh))
	_draw_ball(ui)
	if battle != null and _intro <= 0:
		for b in battle.all():
			if _sprites[b.index]["visible"]:
				_draw_databox(ui, b)
	_draw_bottom(ui)
	if _black > 0.0:
		ui.fill(Rect2(0, 0, W, H), Color(0, 0, 0, _black))


func _draw_battler(ui, b, slide: float) -> void:
	var s: Dictionary = _sprites[b.index]
	if not s["visible"]:
		return
	var own: bool = b.side == 0
	var m := _metrics(b.pkmn)
	var pos := _position(b)
	var at: Vector2
	if own:
		at = pos + (m["back"] as Vector2) * 2.0 - Vector2(slide, 0)
	else:
		at = pos + (m["front"] as Vector2) * 2.0 + Vector2(slide, -float(m["altitude"]) * 2.0)
		var shadow := _tex("Graphics/Pokemon/Shadow", str(m["shadow_size"]))
		if shadow != null and float(s["appear"]) >= 1.0 and float(s["sink"]) == 0.0:
			ui.image(shadow, pos.x + float(m["shadow_x"]) * 2.0 - shadow.get_width() / 2.0 + slide, pos.y - shadow.get_height() / 2.0)
	var tex := _pokemon_tex(b.pkmn, own)
	if tex == null:
		return
	# it blinks while it is hit
	if int(s["flash"]) > 0 and (int(s["flash"]) >> 1) % 2 == 0:
		return
	# coming out it grows from the middle; fainting it sinks into the ground
	var appear := float(s["appear"])
	var w := tex.get_width() * appear
	var h := float(tex.get_height())
	var visible_h := maxf(0.0, h - float(s["sink"]))
	if w <= 0.0 or visible_h <= 0.0:
		return
	ui.image_region(tex, Rect2(0, 0, tex.get_width(), visible_h), Rect2(at.x - w / 2.0, at.y - h + float(s["sink"]), w, visible_h),
			Color(1, 1, 1, minf(1.0, appear * 1.5)))


## A number in the digits of Graphics/UI/Battle/icon_numbers ("/" is its eleventh glyph).
func _draw_number(ui, text: String, x: float, y: float, right := false) -> void:
	var tex := _tex("Graphics/UI/Battle", "icon_numbers")
	if tex == null:
		return
	var cw := tex.get_width() / 11.0
	var h := float(tex.get_height())
	if right:
		x -= cw * text.length()
	for ch in text:
		var glyph := 10 if ch == "/" else int(ch)
		ui.image_region(tex, Rect2(glyph * cw, 0, cw, h), Rect2(x, y, cw, h))
		x += cw


func _draw_databox(ui, b) -> void:
	var own: bool = b.side == 0
	var thin := int(battle.size[b.side]) > 1
	var p: Dictionary = b.pkmn
	var s: Dictionary = _sprites[b.index]
	# Essentials PokemonDataBox#initializeDataBoxGraphic
	var x := (W - 244.0) if own else -16.0
	var y := (H - 192.0) if own else 36.0
	if thin:
		x += DOUBLE_BOX_SHIFT[b.index].x
		y += DOUBLE_BOX_SHIFT[b.index].y
	var left := x + (34.0 if own else 16.0)
	ui.image(_tex("Graphics/UI/Battle", "databox_%s%s" % ["thin" if thin else "normal", "" if own else "_foe"]), x, y)
	ui.text(Pkmn.display_name(p), left + 8, y + 6, {"color": NAME_COLOR, "shadow": NAME_SHADOW, "max_w": 116})
	var gender := int(p.get("gender", 2))
	if gender != 2:
		ui.text(TEXT["male"] if gender == 0 else TEXT["female"], left + 126, y + 6, {"color": MALE_COLOR if gender == 0 else FEMALE_COLOR, "shadow": NAME_SHADOW})
	ui.image(_tex("Graphics/UI/Battle", "overlay_lv"), left + 140, y + 16)
	_draw_number(ui, str(int(p.get("level", 1))), left + 162, y + 16)
	var status := str(p.get("status", "NONE"))
	var icons := _tex("Graphics/UI/Battle", "icon_statuses")
	if STATUS_ROW.has(status) and icons != null:
		var row: int = BADLY_POISONED_ROW if status == "POISON" and int(p.get("status_count", 0)) > 0 else int(STATUS_ROW[status])
		ui.image_region(icons, Rect2(0, row * 16, icons.get_width(), 16), Rect2(left + 24, y + 36, icons.get_width(), 16))
	# the HP bar: green, yellow below a half, red below a quarter
	var total := Pkmn.total_hp(p)
	var hp := int(roundf(float(s["hp"])))
	var bar := _tex("Graphics/UI/Battle", "overlay_hp")
	if bar != null and hp > 0:
		var bw := maxf(2.0, roundf(bar.get_width() * float(hp) / total / 2.0) * 2.0)
		var row := 2 if hp * 4 <= total else 1 if hp * 2 <= total else 0
		var bh := bar.get_height() / 3.0
		ui.image_region(bar, Rect2(0, row * bh, bw, bh), Rect2(left + 102, y + 40, bw, bh))
	if own and not thin:
		_draw_number(ui, str(hp), left + 134, y + 54, true)
		_draw_number(ui, "/", left + 134, y + 54)
		_draw_number(ui, str(total), left + 150, y + 54)
		var exp_bar := _tex("Graphics/UI/Battle", "overlay_exp")
		if exp_bar != null:
			var span := Pkmn.exp_to_next(p)
			var start := float(span["start"])
			var next := float(span["next"])
			var part := clampf((minf(float(s["exp"]), next) - start) / (next - start), 0.0, 1.0) if next > start else 0.0
			var ew := floorf(exp_bar.get_width() * part)
			if ew > 0.0:
				ui.image_region(exp_bar, Rect2(0, 0, ew, exp_bar.get_height()), Rect2(left + 6, y + 74, ew, exp_bar.get_height()))


func _draw_ball(ui) -> void:
	if _ball == null or battle == null:
		return
	var foe = battle.first_on(1)
	var ground: Vector2 = _position(foe) if foe != null else FOE_BASE
	var at := ground + Vector2(0, -40)
	var frame := int(_ball["frame"])
	match str(_ball["phase"]):
		"throw":
			# an arc from the player's side to the foe
			var f := frame / 24.0
			at = Vector2(80, 260).lerp(at, f) - Vector2(0, sin(f * PI) * 120.0)
		"shake":
			at.y = minf(ground.y, at.y + frame * 4.0)
			if frame < 30 * mini(3, int(_ball["shakes"])) and frame % 30 < 12:
				at.x += sin((frame % 30) / 2.0) * 6.0
		"done":
			if _ball["caught"]:
				at.y = ground.y
	var icon := _tex("Graphics/Items", str(_ball["item"]))
	if icon != null:
		ui.image(icon, at.x - icon.get_width() / 2.0, at.y - icon.get_height() / 2.0)
	else:
		ui.draw_circle(at, 10.0, Color8(224, 48, 48))


## The message box, or the menu in its place.
func _draw_bottom(ui) -> void:
	var y := float(BOTTOM)
	ui.image(_tex("Graphics/Battlebacks", backdrop + "_message"), 0, y)
	if _menu != null and _menu["kind"] == "command":
		_draw_command(ui, _menu, y)
	elif _menu != null and _menu["kind"] == "fight":
		_draw_fight(ui, _menu, y)
	elif _menu != null:
		ui.image(_tex("Graphics/UI/Battle", "overlay_message"), 0, y)
		var lines: Array = _menu["lines"]
		for i in lines.size():
			ui.text(str(lines[i]), 32, y + 18 + i * 32, {"max_w": W - 64})
		# the list is a window above the box
		var items: Array = _menu["items"]
		var cursor: UI.ListCursor = _menu["cursor"]
		var lw := 240.0
		for item in items:
			lw = maxf(lw, UI.text_width(str(item)) + 64.0)
		lw = minf(W - 16.0, lw)
		var lh := cursor.rows * 32 + 32.0
		ui.list_window(choice_skin(), W - lw - 4, maxf(4.0, y - lh - 4), lw, items, cursor.index, {"rows": cursor.rows, "top": cursor.top})
	else:
		ui.image(_tex("Graphics/UI/Battle", "overlay_message"), 0, y)
		if _msg != null:
			var left := int(_msg["shown"])
			var lines: Array = _msg["lines"]
			for i in lines.size():
				var line := str(lines[i])
				ui.text(line.left(maxi(0, left)), 32, y + 18 + i * 32)
				left -= line.length()


func _draw_command(ui, m: Dictionary, y: float) -> void:
	ui.image(_tex("Graphics/UI/Battle", "overlay_command"), 0, y)
	# Essentials: a text window of 220 pixels at x 16, so 188 for the text
	var lines := _wrap(Battle.fill(TEXT["what_will_do"], [Pkmn.display_name(m["battler"].pkmn)]), 188)
	for i in mini(2, lines.size()):
		ui.text(str(lines[i]), 32, y + 18 + i * 32)
	var buttons := _tex("Graphics/UI/Battle", "cursor_command")
	if buttons == null:
		return
	# left half of the graphic: the buttons, right half: the same ones selected
	var bw := buttons.get_width() / 2.0
	for i in 4:
		var row: int = CANCEL_ROW if i == 3 and _is_second(m["battler"]) else int(COMMAND_ROWS[i])
		var bx := W - 260.0 + (bw - 4.0 if i % 2 == 1 else 0.0)
		var by := y + 6.0 + (42.0 if i >= 2 else 0.0)
		ui.image_region(buttons, Rect2(bw if i == int(m["index"]) else 0.0, row * BUTTON_H, bw, BUTTON_H), Rect2(bx, by, bw, BUTTON_H))


func _draw_fight(ui, m: Dictionary, y: float) -> void:
	ui.image(_tex("Graphics/UI/Battle", "overlay_fight"), 0, y)
	var buttons := _tex("Graphics/UI/Battle", "cursor_fight")
	var bw := buttons.get_width() / 2.0 if buttons != null else 192.0
	var moves: Array = m["battler"].pkmn.get("moves", [])
	for i in moves.size():
		var move: Dictionary = PBS.move(str(moves[i].get("id", "")))
		var type_id := str(move.get("Type", "NORMAL"))
		var row := int(PBS.pokemon_type(type_id).get("IconPosition", 0))
		var bx := 4.0 + (bw - 4.0 if i % 2 == 1 else 0.0)
		var by := y + 6.0 + (42.0 if i >= 2 else 0.0)
		if buttons != null:
			ui.image_region(buttons, Rect2(bw if i == int(m["index"]) else 0.0, row * BUTTON_H, bw, BUTTON_H), Rect2(bx, by, bw, BUTTON_H))
		ui.text(str(move.get("Name", moves[i].get("id", ""))), bx + bw / 2.0, by + 8, {"align": "center", "color": _move_colors.get(type_id, UI.DARK), "max_w": 170})
	# the selected move: its type and PP
	var index := int(m["index"])
	if index < 0 or index >= moves.size():
		return
	var sel: Dictionary = moves[index]
	var type_row := int(PBS.pokemon_type(str(PBS.move(str(sel.get("id", ""))).get("Type", "NORMAL"))).get("IconPosition", 0))
	ui.image_region(_tex("Graphics/UI", "types"), Rect2(0, type_row * 28, 64, 28), Rect2(416, y + 20, 64, 28))
	var pp := int(sel.get("pp", 0))
	var total := int(sel.get("total_pp", pp))
	var colors: Array = [UI.DARK, UI.DARK_SHADOW]
	if pp == 0:
		colors = PP_COLORS[0]
	elif pp * 4 <= total:
		colors = PP_COLORS[1]
	elif pp * 2 <= total:
		colors = PP_COLORS[2]
	ui.text(Battle.fill(TEXT["pp"], [pp, total]), 448, y + 50, {"align": "center", "color": colors[0], "shadow": colors[1], "max_w": 112})


# ---------------------------------------------------------------------------
# the change from the map to the battle

## Like Essentials (pbBattleAnimation): the map flashes white twice, then it turns black
## in a pattern. kind: "wild" (squares in a snake line), "wild_indoor" (circles that grow
## from the top left) or "trainer" (two bars close, a Poké Ball spins in the middle).
##   await BattleScene.Transition.new(world, "wild").open()
class Transition extends "res://yarxp/scene.gd":
	const FLASH_TICKS := 24
	const WIPE_TICKS := 36

	var kind := "wild"
	var _t := 0
	var _ball_tex: Texture2D = null

	func _init(p_world, p_kind: String = "wild") -> void:
		super(p_world)
		kind = p_kind
		_ball_tex = Game.texture("Graphics/Transitions", "ball_large")

	func update() -> void:
		_t += 1
		if _t >= FLASH_TICKS + WIPE_TICKS + 4:
			close()

	func draw(ui) -> void:
		var w := float(UI.W)
		var h := float(UI.H)
		if _t < FLASH_TICKS:
			var phase := (_t % 12) / 12.0
			ui.fill(Rect2(0, 0, w, h), Color(1, 1, 1, (phase * 2.0 if phase < 0.5 else 2.0 - phase * 2.0) * 0.85))
			return
		var p := minf(1.0, float(_t - FLASH_TICKS) / WIPE_TICKS)
		match kind:
			"wild":
				# squares of 32 pixels, row by row, every second row from the right
				var cols := int(w / 32)
				var rows := int(h / 32)
				for i in int(p * cols * rows):
					var row := floori(float(i) / cols)
					var col := i % cols if row % 2 == 0 else cols - 1 - (i % cols)
					ui.fill(Rect2(col * 32, row * 32, 32, 32), Color.BLACK)
			"wild_indoor":
				for cy in int(h / 32) + 1:
					for cx in int(w / 32) + 1:
						var delay := (cx + cy) / (w / 32 + h / 32)
						var r := clampf((p - delay * 0.6) / 0.4, 0.0, 1.0) * 24.0
						if r > 0.0:
							ui.draw_circle(Vector2(cx * 32 + 16, cy * 32 + 16), r, Color.BLACK)
			_:
				var bar := h / 2.0 * p
				ui.fill(Rect2(0, 0, w, bar), Color.BLACK)
				ui.fill(Rect2(0, h - bar, w, bar), Color.BLACK)
				if _ball_tex != null and p < 1.0:
					var size := Vector2(_ball_tex.get_size()) * (0.5 + p)
					ui.draw_set_transform(Vector2(w / 2.0, h / 2.0), p * PI * 4.0, Vector2.ONE)
					ui.draw_texture_rect(_ball_tex, Rect2(-size / 2.0, size), false)
					ui.draw_set_transform(Vector2.ZERO, 0.0, Vector2.ONE)
