extends RefCounted
## Base of the screens that take over the game until they close: the pause menu, the bag,
## the party, a shop, a battle. Written by YaRXP.
##
## While a screen is open the map stands still. The world calls update() once per game
## tick (40 per second) and draw() in every frame, for all open screens from the first
## to the last one; only the last one gets input (handle_input()).
##
##   extends "res://yarxp/scene.gd"
##
##   func handle_input() -> void:
##       if input.trigger("BACK"):
##           se("cancel")
##           close(-1)
##       elif input.trigger("USE"):
##           act(func() -> void: await say("Hello!"))   # something that takes time
##
##   func draw(ui) -> void:
##       ui.skin(choice_skin(), 16, 16, 200, 64)
##       ui.text("Hello", 32, 32)
##
##   var result = await MyScene.new(world).open()

const UI := preload("res://yarxp/ui.gd")

var world
## The buttons (input.gd): input.trigger("USE"), input.repeat("DOWN"), input.press("BACK").
var input
## false: the screen covers the map, it is drawn on black.
var show_map := true
## True while an action started with act() runs; handle_input() is not called then.
var busy := false
## Game ticks since the screen was opened (for blinking cursors and small animations).
var ticks := 0

var _open := false
var _result: Variant = null


func _init(p_world) -> void:
	world = p_world
	input = Game.input


## Shows the screen and waits until it closes; returns the value given to close().
func open() -> Variant:
	_open = true
	world.push_scene(self)
	while _open:
		await world.ticked
	world.pop_scene(self)
	return _result


func is_open() -> bool:
	return _open


## Closes the screen; open() returns value.
func close(value: Variant = null) -> void:
	_result = value
	_open = false


## Runs something that takes time (a message, another screen); no input is handled meanwhile.
##   act(func() -> void: await say("Saved."))
func act(action: Callable) -> void:
	if busy:
		return
	busy = true
	await action.call()
	busy = false


## Shows a text and waits until the player continues.
func say(text: String) -> void:
	await world.message.show(text)


## Shows a text with choices; returns the chosen index. cancel: what the cancel button
## gives (an index, or -1), 0 and more: that index is returned.
func ask(text: String, items: Array, cancel: int = -1) -> int:
	var r: Variant = await world.message.show(text, {"items": items, "cancel": cancel + 1 if cancel >= 0 else -1})
	return int(r) if r is int else -1


## Asks a yes/no question.
func confirm(text: String) -> bool:
	return await ask(text, ["Yes", "No"], 1) == 0


## A list of commands without a text; returns the chosen index, -1 when cancelled.
func choose(items: Array) -> int:
	var r: Variant = await world.message.choose(items, -1)
	return int(r) if r is int else -1


## A sound of the interface: "cursor", "decision", "cancel" or "buzzer".
func se(kind: String) -> void:
	Game.system_se(kind + "_se")


## A graphic of the game, e.g. image("Graphics/UI/Party", "bg"); null if it is missing.
func image(folder: String, file_name: String) -> Texture2D:
	return Game.texture(folder, file_name)


## The window skin of choice lists and menus.
func choice_skin() -> Texture2D:
	world.message.load_skins()
	return world.message.choice_skin


## The window skin of messages.
func speech_skin() -> Texture2D:
	world.message.load_skins()
	return world.message.speech_skin


## Called by the world once per game tick for every open screen. top: this is the last
## one; accept_input: no message was open at the start of the tick (the button that
## closes a message belongs to the message).
func tick_scene(top: bool, accept_input: bool) -> void:
	ticks += 1
	update()
	if top and accept_input and _open and not busy and not world.message.busy:
		handle_input()


## Once per game tick, also while a message is open or an action runs: animations.
func update() -> void:
	pass


## The buttons of this tick; only called for the last screen, when no message is open
## and no action runs.
func handle_input() -> void:
	pass


## Draws the screen; ui is ui.gd (ui.text(), ui.image(), ui.skin(), ui.fill() ...).
func draw(_ui) -> void:
	pass
