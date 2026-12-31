extends RefCounted
## Input as in RPG Maker XP / Pokémon Essentials, read once per game tick (40 per second):
##   arrow keys / WASD     move
##   C / Enter / Space     confirm ("USE")
##   X / Esc / Backspace   back, hold to run ("BACK")
##   Z / Shift             menu ("ACTION")
## Gamepads: d-pad and left stick, A = USE, B = BACK, X = ACTION.
## Tests press buttons with set_virtual().

const BUTTONS := ["UP", "DOWN", "LEFT", "RIGHT", "USE", "BACK", "ACTION", "SPECIAL"]
const DIR_NUM := {"DOWN": 2, "LEFT": 4, "RIGHT": 6, "UP": 8}
const ACTIONS := {
	"UP": "yx_up", "DOWN": "yx_down", "LEFT": "yx_left", "RIGHT": "yx_right",
	"USE": "yx_use", "BACK": "yx_back", "ACTION": "yx_action", "SPECIAL": "yx_special",
}

var _cur := {}
var _prev := {}
var _hold := {}
## Direction buttons in the order they were pressed: the newest one wins, as in Essentials.
var _dir_order: Array = []
## Buttons held by a test or by touch controls.
var _virtual := {}
## While true the keyboard belongs to a text field (name entry).
var text_entry := false


func _init() -> void:
	_add_action("yx_up", [KEY_UP, KEY_W], [JOY_BUTTON_DPAD_UP], JOY_AXIS_LEFT_Y, -1.0)
	_add_action("yx_down", [KEY_DOWN, KEY_S], [JOY_BUTTON_DPAD_DOWN], JOY_AXIS_LEFT_Y, 1.0)
	_add_action("yx_left", [KEY_LEFT, KEY_A], [JOY_BUTTON_DPAD_LEFT], JOY_AXIS_LEFT_X, -1.0)
	_add_action("yx_right", [KEY_RIGHT, KEY_D], [JOY_BUTTON_DPAD_RIGHT], JOY_AXIS_LEFT_X, 1.0)
	_add_action("yx_use", [KEY_C, KEY_ENTER, KEY_SPACE, KEY_KP_ENTER], [JOY_BUTTON_A])
	_add_action("yx_back", [KEY_X, KEY_ESCAPE, KEY_BACKSPACE], [JOY_BUTTON_B])
	_add_action("yx_action", [KEY_Z, KEY_SHIFT], [JOY_BUTTON_X])
	_add_action("yx_special", [KEY_Q, KEY_F5], [JOY_BUTTON_Y])
	for b in BUTTONS:
		_hold[b] = 0


func _add_action(action: String, keys: Array, buttons: Array, axis: int = -1, axis_value: float = 0.0) -> void:
	if InputMap.has_action(action):
		return
	InputMap.add_action(action, 0.5)
	for k in keys:
		var ev := InputEventKey.new()
		ev.physical_keycode = k
		InputMap.action_add_event(action, ev)
	for b in buttons:
		var jb := InputEventJoypadButton.new()
		jb.button_index = b
		InputMap.action_add_event(action, jb)
	if axis >= 0:
		var jm := InputEventJoypadMotion.new()
		jm.axis = axis
		jm.axis_value = axis_value
		InputMap.action_add_event(action, jm)


## Call once per game tick.
func update() -> void:
	_prev = _cur
	_cur = {}
	for b in BUTTONS:
		var down: bool = _virtual.has(b) or (not text_entry and Input.is_action_pressed(ACTIONS[b]))
		if down:
			_cur[b] = true
			if DIR_NUM.has(b) and not _prev.has(b):
				_dir_order.erase(b)
				_dir_order.append(b)
		elif DIR_NUM.has(b):
			_dir_order.erase(b)
		_hold[b] = (int(_hold[b]) + 1) if down else 0


func press(b: String) -> bool:
	return _cur.has(b)


func trigger(b: String) -> bool:
	return _cur.has(b) and not _prev.has(b)


## Like RGSS Input.repeat?: at once, then every 4 ticks after 15 ticks.
func repeat(b: String) -> bool:
	var n: int = _hold.get(b, 0)
	return n == 1 or (n > 15 and (n - 15) % 4 == 0)


## 4-way input: 2 = down, 4 = left, 6 = right, 8 = up, 0 = none.
func dir4() -> int:
	if _dir_order.is_empty():
		return 0
	return DIR_NUM[_dir_order[_dir_order.size() - 1]]


## Holds or releases a button without a keyboard (tests, touch controls).
func set_virtual(b: String, down: bool) -> void:
	if down:
		_virtual[b] = true
	else:
		_virtual.erase(b)


func release_all() -> void:
	_virtual.clear()
	_dir_order.clear()
