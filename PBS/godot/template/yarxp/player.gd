extends "res://yarxp/character.gd"
## The player, written by YaRXP. Graphic from PBS/metadata.txt ([1] WalkCharset and
## RunCharset), falling back to the first party member of RPG Maker XP.

var walk_charset := ""
var run_charset := ""
var running := false
## While true, the player does not react to input (transfers, messages).
var locked := false


func _ready() -> void:
	var meta: Dictionary = PBS.player_metadata(1)
	walk_charset = Game.asset("Graphics/Characters", str(meta.get("WalkCharset", "")))
	run_charset = Game.asset("Graphics/Characters", str(meta.get("RunCharset", "")))
	if walk_charset == "":
		walk_charset = str(Game.system.get("player_charset", ""))
	set_charset(walk_charset)


func _think(_delta: float) -> void:
	if moving or locked:
		return
	var run := Input.is_action_pressed("yx_run") and run_charset != ""
	if run != running:
		running = run
		set_charset(run_charset if running else walk_charset)
	move_speed = 5 if running else 4

	var d := _input_direction()
	if d != 0:
		if not try_move(d):
			Game.world.bump(self, d)
	elif Input.is_action_just_pressed("yx_action"):
		Game.world.action(self)


func _input_direction() -> int:
	if Input.is_action_pressed("yx_down"):
		return 2
	if Input.is_action_pressed("yx_left"):
		return 4
	if Input.is_action_pressed("yx_right"):
		return 6
	if Input.is_action_pressed("yx_up"):
		return 8
	return 0


func _on_move_finished() -> void:
	Game.world.player_moved(self)
