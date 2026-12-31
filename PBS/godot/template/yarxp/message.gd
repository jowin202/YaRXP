extends RefCounted
## Message boxes, choice windows and number input in the Essentials style, written by YaRXP.
##   await message.show("Hello \\PN!")
##   var answer: int = await message.show("Really?", {"items": ["Yes", "No"], "cancel": 2})
## The world calls update() once per game tick (40 per second) and adds draw() to the
## painters of ui.gd. show(), show_timed(), choose() and choose_number() are coroutines:
## they return when the player has closed the window. The waiting code goes on inside
## update() (or reset()), so it can open the next message at once. Only one request is
## open at a time: a new one ends the one before, which returns as if cancelled.
##
## Supported control codes (Essentials):
##   \PN player name, \v[n] variable, \n[n] actor name, \G money,
##   \c[n] colour (0-12, as getSkinColor), \b male / \r female colour, \[XXXXXXXX] and
##   <c2=...>/<c3=base,shadow> colours, \n line break, \wt[n] \. \| \^ pauses (ignored),
##   \se[name] sound effect, \me[name] ME, \l[n] lines per page,
##   \wu \wm \wd box at the top / middle / bottom, <ac> centred text

const UI := preload("res://yarxp/ui.gd")

const LINE_H := 32
# MessageConfig (Essentials v21.1); a text colour is [main colour, shadow colour]
const DARK_MAIN := Color8(80, 80, 88)
const DARK_SHADOW := Color8(160, 160, 168)
const DARK_DEFAULT := [DARK_MAIN, DARK_SHADOW]
const LIGHT_DEFAULT := [Color8(248, 248, 248), Color8(72, 80, 88)]
## \b: MALE_TEXT_MAIN_COLOR / MALE_TEXT_SHADOW_COLOR
const MALE := [Color8(48, 80, 200), Color8(208, 208, 200)]
## \r: FEMALE_TEXT_MAIN_COLOR / FEMALE_TEXT_SHADOW_COLOR
const FEMALE := [Color8(224, 8, 8), Color8(208, 208, 200)]
## \c[n], as in Essentials' getSkinColor (index 0 = default colour)
const COLORS := [
	DARK_DEFAULT,  # 0  default
	[Color8(0, 112, 248), Color8(120, 184, 232)],  # 1  blue
	[Color8(232, 32, 16), Color8(248, 168, 184)],  # 2  red
	[Color8(96, 176, 72), Color8(174, 208, 144)],  # 3  green
	[Color8(72, 216, 216), Color8(168, 224, 224)],  # 4  cyan
	[Color8(208, 56, 184), Color8(232, 160, 224)],  # 5  magenta
	[Color8(232, 208, 32), Color8(248, 232, 136)],  # 6  yellow
	[Color8(160, 160, 168), Color8(208, 208, 216)],  # 7  gray
	[Color8(240, 240, 248), Color8(200, 200, 208)],  # 8  white
	[Color8(114, 64, 232), Color8(184, 168, 224)],  # 9  purple
	[Color8(248, 152, 24), Color8(248, 200, 152)],  # 10 orange
	DARK_DEFAULT,  # 11 dark default
	LIGHT_DEFAULT,  # 12 light default
]
## The speech skins are light.
const DARK_SKIN := false
const SHOW_ALL := 1 << 30

## A request ended. The coroutines waiting in show() etc. then look up their result.
signal _resolved

## Window skins "speech hgss 1" and "choice 1" (the speech skin if that is missing);
## loaded by load_skins(), at the latest when draw() runs for the first time.
var speech_skin: Texture2D = null
var choice_skin: Texture2D = null
## Characters per tick.
var text_speed := 2
## Size of the screen. The box spans its width; lines are broken at width - 64.
var width := UI.W
var height := UI.H
## RMXP "Change Text Options" (event command 104): 0 top, 1 middle, 2 bottom.
## -1 = Game.message_position (bottom if Game has none).
var position := -1
## 0 = the box is shown, 1 = hidden (only the text, in the light colour).
## -1 = Game.message_frame (shown if Game has none).
var frame := -1
## True while a message, a choice list or a number input is open.
var busy: bool:
	get:
		return _active or _choice != null or _number != null

var _pages: Array = []  # of { lines: Array of Array of glyph, center: bool }; glyph = { ch, color }
var _page := 0
var _shown := 0
## A text is open (also below a choice list or number input that came with it).
var _active := false
## cancel: what the cancel button does (like Essentials cmdIfCancel / RMXP "When Cancel"):
## 0 = cannot cancel, n > 0 = returns n - 1, negative = returns -1.
var _choice: Variant = null  # { items, cancel, index, top }
var _choice_after_text: Variant = null  # { items, cancel, index }
## RMXP "Input Number": one digit per column, changed with up/down
var _number: Variant = null  # { digits: Array of int, index, initial }
var _number_after_text: Variant = null  # { digits: int, initial: int }
var _timed: Variant = null  # { left }
var _sounds: Array = []  # of { at, se } or { at, me }, in the order of the text
var _sound_next := 0
var _global_index := 0
var _blink := 0
var _lines_per_page := 2
var _position_override := -1
var _skins_loaded := false
var _glyph_widths := {}
## Each request has a ticket; its result waits in _results until its coroutine takes it.
var _ticket := 0
var _serial := 0
var _results := {}

static var _regex := {}


func _init(w: int = UI.W, h: int = UI.H) -> void:
	width = w
	height = h


func load_skins() -> void:
	_skins_loaded = true
	speech_skin = Game.load_texture(Game.asset("Graphics/Windowskins", "speech hgss 1"))
	choice_skin = Game.load_texture(Game.asset("Graphics/Windowskins", "choice 1"))
	if choice_skin == null:
		choice_skin = speech_skin


## RMXP "Text Options": { position: 0 top / 1 middle / 2 bottom, frame: 0 shown / 1 hidden }
func options() -> Dictionary:
	return {
		"position": position if position >= 0 else _int(Game.get("message_position"), 2),
		"frame": frame if frame >= 0 else _int(Game.get("message_frame"), 0),
	}


# ---------------------------------------------------------------------------
# requests

## Shows text and waits until the player continues; returns null.
## opts { items: Array of String, cancel: int, index: int }: choices appear with the last
## character, returns the chosen index (cancel as in choose()).
## opts { digits: int, initial: int }: a number input appears, returns the number.
func show(text: String, opts := {}) -> Variant:
	var replaced := _open()
	var ticket := _ticket
	var parsed := parse_text(text)
	_position_override = parsed.position
	_sounds = parsed.sounds
	_lines_per_page = parsed.lines
	_pages = layout(parsed.glyphs, width - 64, parsed.lines, parsed.center)
	_shown = 0
	_active = true
	if opts.has("digits"):
		_number_after_text = {"digits": _int(opts.get("digits"), 1), "initial": _int(opts.get("initial"), 0)}
	elif opts.get("items") is Array:
		_choice_after_text = {"items": opts.get("items"), "cancel": _int(opts.get("cancel"), 0), "index": opts.get("index", 0)}
	if replaced:
		_resolved.emit()
	return await _wait(ticket)


## Text that closes by itself after `frames` ticks; returns true if the player pressed
## the action button before that (Essentials pbWaitMessage / pbWaitForInput, used by fishing).
func show_timed(text: String, frames: Variant) -> bool:
	var replaced := _open()
	var ticket := _ticket
	var parsed := parse_text(text)
	_lines_per_page = parsed.lines
	_pages = layout(parsed.glyphs, width - 64, parsed.lines, parsed.center)
	_shown = SHOW_ALL
	_active = true
	_timed = {"left": _int(frames, 0)}
	if replaced:
		_resolved.emit()
	return (await _wait(ticket)) == true


## Only a choice window (without preceding text); returns the chosen index.
## cancel: 0 = cannot cancel, n > 0 = the cancel button returns n - 1, negative = it returns -1.
func choose(items: Array, cancel: Variant = 0, index: Variant = 0) -> int:
	var replaced := _open()
	var ticket := _ticket
	_open_choice(items, _int(cancel, 0), index)
	if replaced:
		_resolved.emit()
	return _int(await _wait(ticket), -1)


## Only a number input (without text); returns the number.
func choose_number(digits: Variant, initial: Variant = 0) -> int:
	var replaced := _open()
	var ticket := _ticket
	_open_number(_int(digits, 1), _int(initial, 0))
	if replaced:
		_resolved.emit()
	return _int(await _wait(ticket), 0)


## Closes everything. Requests that are still open return as if cancelled: a choice its
## cancel value (-1 if it cannot be cancelled), a number input its initial number,
## show_timed() false, a plain message null.
func reset() -> void:
	if _close_all():
		_resolved.emit()


## Clears the pages after a choice without text.
func clear() -> void:
	_pages = []


## Starts a request. True if an older one was still open: it got its cancel value, and
## the caller emits _resolved when the new state is complete.
func _open() -> bool:
	var replaced := _close_all()
	_serial += 1
	_ticket = _serial
	return replaced


func _close_all() -> bool:
	var had := _ticket != 0
	if had:
		_results[_ticket] = _cancel_value()
	_ticket = 0
	_pages = []
	_page = 0
	_shown = 0
	_active = false
	_choice = null
	_choice_after_text = null
	_number = null
	_number_after_text = null
	_timed = null
	_sounds = []
	_sound_next = 0
	_global_index = 0
	_position_override = -1
	return had


func _cancel_value() -> Variant:
	if _timed != null:
		return false
	var c: Variant = _choice if _choice != null else _choice_after_text
	if c != null:
		return _cancel_index(c.cancel)
	if _number != null:
		return _number.initial
	if _number_after_text != null:
		return _number_value(_number_digits(_number_after_text.digits, _number_after_text.initial))
	return null


## Ends the open request with this result. The waiting coroutine continues inside
## emit(), so nothing may touch the state after this call.
func _finish(value: Variant) -> void:
	var ticket := _ticket
	_ticket = 0
	if ticket == 0:
		return
	_results[ticket] = value
	_resolved.emit()


func _wait(ticket: int) -> Variant:
	while not _results.has(ticket):
		await _resolved
	var value: Variant = _results[ticket]
	_results.erase(ticket)
	return value


func _open_choice(items: Array, cancel: int, index: Variant) -> void:
	var names: Array = []
	for s in items:
		names.append(plain_text(str(s)))
	if names.is_empty():
		# nothing to choose: ends like a cancelled choice instead of waiting forever
		_active = false
		_finish(_cancel_index(cancel))
		return
	_choice = {"items": names, "cancel": cancel, "index": _clamp_index(index, names.size()), "top": 0}


func _open_pending_choice() -> void:
	var c: Dictionary = _choice_after_text
	_choice_after_text = null
	_open_choice(c.items, c.cancel, c.index)


func _finish_choice(n: int) -> void:
	_choice = null
	_active = false
	_finish(n)


func _open_number(digits: int, initial: int) -> void:
	var list := _number_digits(digits, initial)
	_number = {"digits": list, "index": list.size() - 1, "initial": _number_value(list)}


func _open_pending_number() -> void:
	var c: Dictionary = _number_after_text
	_number_after_text = null
	_open_number(c.digits, c.initial)


static func _number_digits(digits: int, initial: int) -> Array:
	var n := clampi(digits, 1, 8)
	var list: Array = []
	for ch in str(maxi(0, initial)).pad_zeros(n).right(n):
		list.append(int(ch))
	return list


static func _number_value(digits: Array) -> int:
	var v := 0
	for d in digits:
		v = v * 10 + int(d)
	return v


static func _cancel_index(cancel: int) -> int:
	return cancel - 1 if cancel > 0 else -1


static func _clamp_index(i: Variant, n: int) -> int:
	if i is float and i == floorf(i):
		i = int(i)
	return i if i is int and i >= 0 and i < n else 0


static func _int(v: Variant, fallback: int) -> int:
	match typeof(v):
		TYPE_INT:
			return v
		TYPE_FLOAT:
			return int(v) if is_finite(v) else fallback
		TYPE_BOOL:
			return int(v)
		TYPE_STRING, TYPE_STRING_NAME:
			return str(v).to_int() if str(v).is_valid_int() else fallback
	return fallback


# ---------------------------------------------------------------------------
# text codes

## Essentials getSkinColor for the (non-VX) message skins: \c[0] and numbers above 12
## give the default colour; on a dark background main and shadow are swapped (except 12).
static func skin_color(n: int, dark_skin := false) -> Array:
	if n <= 0 or n >= COLORS.size():
		return LIGHT_DEFAULT if dark_skin else DARK_DEFAULT
	var c: Array = COLORS[n]
	return [c[1], c[0]] if dark_skin and n != 12 else c


## Color.new_from_rgb: RRGGBBAA, RRGGBB or 15-bit RGB (4 hex digits); null if it is none of them.
static func hex_color(hex: String) -> Variant:
	var h := hex.strip_edges()
	if _rx(r"(?i)^[0-9a-f]+$").search(h) == null:
		return null
	var v := h.hex_to_int()
	match h.length():
		8:
			return Color8((v >> 24) & 255, (v >> 16) & 255, (v >> 8) & 255, v & 255)
		6:
			return Color8((v >> 16) & 255, (v >> 8) & 255, v & 255)
		4:
			return Color8((v & 31) << 3, ((v >> 5) & 31) << 3, ((v >> 10) & 31) << 3)
	return null


## Splits Essentials text into coloured characters:
## { glyphs: Array of { ch: String, color: [main, shadow] }, sounds: Array of { at, se } or
## { at, me } (at = number of glyphs before the sound), lines: lines per page,
## center: bool, position: 0 top / 1 middle / 2 bottom for this message, -1 = as usual }
func parse_text(raw: String) -> Dictionary:
	var lines := 2
	# Essentials: \wu / \wm / \wd put this one message at the top / middle / bottom
	var wp := _rx(r"(?i)\\w([umd])(?![a-z\[])").search(raw)
	var pos := "umd".find(wp.get_string(1).to_lower()) if wp != null else -1
	var center := _rx(r"(?i)<ac>").search(raw) != null
	var lm := _rx(r"(?i)\\l\[(\d+)\]").search(raw)
	if lm != null:
		lines = clampi(_digits(lm.get_string(1)), 1, 4)
	var s := raw
	s = _replace(s, r"(?i)\\PN", func(_m: RegExMatch) -> String: return _esc(str(Game.player_name)))
	s = _replace(s, r"(?i)\\v\[(\d+)\]", func(m: RegExMatch) -> String: return _esc(_value_text(Game.variable(_digits(m.get_string(1))))))
	s = _replace(s, r"\\G", func(_m: RegExMatch) -> String: return "$" + _value_text(Game.money))
	s = _replace(s, r"(?i)\\n\[\d+\]", func(_m: RegExMatch) -> String: return _esc(str(Game.player_name)))
	# Essentials: \[RRRRSSSS] = <c2=...>, base and shadow as 15-bit colours
	s = _replace(s, r"(?i)\\\[([0-9a-f]{8})\]", func(m: RegExMatch) -> String: return "<c2=" + m.get_string(1) + ">")
	var glyphs: Array = []
	var sounds: Array = []
	# With the frame hidden (Text Options) Essentials starts with the light default
	# colour, so the text stays readable on the map.
	var color: Array = LIGHT_DEFAULT if int(options().frame) != 0 else skin_color(0, DARK_SKIN)
	# <c2>/<c3> tags push onto a stack; </c2>/</c3> return to the colour before
	var stack: Array = []
	var i := 0
	while i < s.length():
		var c := s[i]
		if c == "\\":
			var rest := s.substr(i + 1)
			var first := rest.left(1)
			var m := _rx(r"(?i)^c\[(\d+)\]").search(rest)
			if m != null:
				color = skin_color(_digits(m.get_string(1)), DARK_SKIN)
				i += 1 + m.get_string().length()
				continue
			m = _rx(r"(?i)^se\[([^\]]*)\]").search(rest)
			if m != null:
				sounds.append({"at": glyphs.size(), "se": m.get_string(1)})
				i += 1 + m.get_string().length()
				continue
			m = _rx(r"(?i)^me\[([^\]]*)\]").search(rest)
			if m != null:
				sounds.append({"at": glyphs.size(), "me": m.get_string(1)})
				i += 1 + m.get_string().length()
				continue
			m = _rx(r"(?i)^(wt|wtnp|l|ts|w|f|ff|xn|dxn|op|cl|ar|al|ac|i|u|o|fs|fn)\[[^\]]*\]").search(rest)
			if m == null:
				m = _rx(r"(?i)^w[umd](?![a-z\[])").search(rest)
			if m != null:
				i += 1 + m.get_string().length()
				continue
			# \b = male colour, \r = female colour (MessageConfig), even when a name follows directly ("\b\PN")
			if first == "b" or first == "B":
				color = MALE
				i += 2
			elif first == "r" or first == "R":
				color = FEMALE
				i += 2
			elif first == "n":
				glyphs.append({"ch": "\n", "color": color})
				i += 2
			elif first != "" and first in ".|^!@~":
				i += 2
			elif first == "\\":
				glyphs.append({"ch": "\\", "color": color})
				i += 2
			else:
				i += 1
			continue
		# Remove Essentials' HTML-like tags (<b>, <i>, <ac> ...)
		if c == "<":
			var m := _rx(r"(?i)^</?(b|i|u|s|ac|ar|al|c2(?:=[0-9a-fA-F]+)?|c3(?:=[^>]+)?|outln|outln2|fn=[^>]*|fs=\d+|o=\d+|fn|fs|o|br|icon=[^>]*|r|ar)>").search(s.substr(i))
			if m != null:
				var name := m.get_string(1)
				var tag := m.get_string().to_lower()
				if name == "br":
					glyphs.append({"ch": "\n", "color": color})
				if tag.begins_with("<c2="):
					var p := name.substr(3)
					stack.append(color)
					color = [_or(hex_color(p.substr(0, 4)), color[0]), _or(hex_color(p.substr(4, 4)), color[1])]
				elif tag.begins_with("<c3="):
					var parts := name.substr(3).split(",")
					stack.append(color)
					color = [_or(hex_color(parts[0]), color[0]), _or(hex_color(parts[1]) if parts.size() > 1 else null, color[1])]
				elif tag == "</c2>" or tag == "</c3>":
					if not stack.is_empty():
						color = stack.pop_back()
				i += m.get_string().length()
				continue
		glyphs.append({"ch": c, "color": color})
		i += 1
	return {"glyphs": glyphs, "sounds": sounds, "lines": lines, "center": center, "position": pos}


## The text without its control codes.
func plain_text(raw: String) -> String:
	return _text_of(parse_text(raw).glyphs)


static func _rx(pattern: String) -> RegEx:
	if not _regex.has(pattern):
		_regex[pattern] = RegEx.create_from_string(pattern)
	return _regex[pattern]


## Replaces every match by what fn(match) returns.
static func _replace(s: String, pattern: String, fn: Callable) -> String:
	var out := ""
	var at := 0
	for m in _rx(pattern).search_all(s):
		out += s.substr(at, m.get_start() - at) + str(fn.call(m))
		at = m.get_end()
	return out + s.substr(at)


## Do not treat backslashes in inserted text (names, variables) as control codes
static func _esc(t: String) -> String:
	return t.replace("\\", "\\\\")


static func _digits(s: String) -> int:
	return s.left(9).to_int()


## Whole numbers without ".0" (variables read from JSON are floats).
static func _value_text(v: Variant) -> String:
	if v == null:
		return "0"
	if v is float and is_finite(v) and v == floorf(v):
		return str(int(v))
	return str(v)


static func _or(v: Variant, fallback: Variant) -> Variant:
	return fallback if v == null else v


static func _text_of(glyphs: Array) -> String:
	var s := ""
	for g in glyphs:
		s += g.ch
	return s


# ---------------------------------------------------------------------------
# layout

## Breaks the glyphs of parse_text() into lines of at most max_w pixels and into pages
## of per_page lines: Array of { lines: Array of Array of glyph, center: bool }
func layout(glyphs: Array, max_w: float, per_page: int, center: bool) -> Array:
	var lines: Array = []
	var line: Array = []
	var word: Array = []
	for g in glyphs:
		if g.ch == "\n":
			line = _flush_word(lines, line, word, max_w)
			lines.append(line)
			line = []
			continue
		if g.ch == " ":
			line = _flush_word(lines, line, word, max_w)
		word.append(g)
	line = _flush_word(lines, line, word, max_w)
	if not line.is_empty() or lines.is_empty():
		lines.append(line)
	var pages: Array = []
	per_page = maxi(1, per_page)
	for i in range(0, lines.size(), per_page):
		pages.append({"lines": lines.slice(i, i + per_page), "center": center})
	return pages


## Adds the word to the line, or starts a new line with it; returns the current line.
func _flush_word(lines: Array, line: Array, word: Array, max_w: float) -> Array:
	if word.is_empty():
		return line
	if not line.is_empty() and _width(line + word) > max_w:
		while not line.is_empty() and line[-1].ch == " ":
			line.pop_back()
		lines.append(line)
		line = []
		while not word.is_empty() and word[0].ch == " ":
			word.pop_front()
	line.append_array(word)
	word.clear()
	return line


func _width(glyphs: Array) -> float:
	return UI.text_width(_text_of(glyphs))


func _glyph_width(ch: String) -> float:
	if not _glyph_widths.has(ch):
		_glyph_widths[ch] = UI.text_width(ch)
	return _glyph_widths[ch]


func _page_length(p: Dictionary) -> int:
	var n := 0
	for l in p.lines:
		n += l.size()
	return n


# ---------------------------------------------------------------------------
# once per game tick

## input is input.gd; the Callables play the cursor, decision and cancel sounds.
func update(input, cursor_se := Callable(), decision_se := Callable(), cancel_se := Callable()) -> void:
	_blink += 1
	if input == null:
		return
	if _timed != null:
		var pressed: bool = input.trigger("USE")
		if not pressed:
			_timed.left -= 1
		if pressed or _timed.left <= 0:
			_timed = null
			_active = false
			_pages = []
			_finish(pressed)
		return
	if _number != null:
		var d: Array = _number.digits
		var at: int = _number.index
		if input.repeat("UP"):
			d[at] = (d[at] + 1) % 10
			_call(cursor_se)
		if input.repeat("DOWN"):
			d[at] = (d[at] + 9) % 10
			_call(cursor_se)
		if input.repeat("RIGHT") and at < d.size() - 1:
			_number.index = at + 1
			_call(cursor_se)
		if input.repeat("LEFT") and _number.index > 0:
			_number.index -= 1
			_call(cursor_se)
		if input.trigger("USE"):
			_call(decision_se)
			_number = null
			_active = false
			_finish(_number_value(d))
		return
	if _choice != null:
		var count: int = _choice.items.size()
		if input.repeat("DOWN"):
			_choice.index = (_choice.index + 1) % count
			_call(cursor_se)
		if input.repeat("UP"):
			_choice.index = (_choice.index + count - 1) % count
			_call(cursor_se)
		if input.trigger("USE"):
			_call(decision_se)
			_finish_choice(_choice.index)
		elif input.trigger("BACK") and _choice.cancel != 0:
			_call(cancel_se)
			_finish_choice(_cancel_index(_choice.cancel))
		return
	if not _active:
		return
	if _page >= _pages.size():
		_active = false
		_finish(null)
		return
	var length := _page_length(_pages[_page])
	var last := _page == _pages.size() - 1
	if _shown < length:
		_shown = mini(length, _shown + maxi(1, text_speed))
		if input.trigger("USE") or input.trigger("BACK"):
			_shown = length
		_play_sounds(last and _shown >= length)
		# open the choices right after the last character
		if _shown >= length and last:
			if _choice_after_text != null:
				_open_pending_choice()
			elif _number_after_text != null:
				_open_pending_number()
		return
	_play_sounds(last)
	if last and _choice_after_text != null:
		_open_pending_choice()
		return
	if last and _number_after_text != null:
		_open_pending_number()
		return
	if input.trigger("USE") or input.trigger("BACK"):
		_call(cursor_se)
		if not last:
			_global_index += length
			_page += 1
			_shown = 0
		else:
			_active = false
			_finish(null)


## Plays the \se and \me before the characters shown so far; all that are left once
## the text is complete.
func _play_sounds(all: bool) -> void:
	var limit := _global_index + _shown
	while _sound_next < _sounds.size():
		var s: Dictionary = _sounds[_sound_next]
		if not all and int(s.at) >= limit:
			break
		_sound_next += 1
		var audio: Variant = Game.get("audio")
		if not (audio is Object) or not is_instance_valid(audio):
			continue
		if s.has("se") and audio.has_method("play_se"):
			audio.play_se({"name": s.se})
		elif s.has("me") and audio.has_method("play_me"):
			audio.play_me({"name": s.me})


static func _call(c: Callable) -> void:
	if c.is_valid():
		c.call()


# ---------------------------------------------------------------------------
# drawing

## A painter of ui.gd: draws the open box, choice list and number input.
func draw(ui) -> void:
	if ui == null:
		return
	if not _skins_loaded:
		load_skins()
	var box_h := 32 + _lines_per_page * LINE_H
	var opt := options()
	var pos: int = _position_override if _position_override >= 0 else int(opt.position)
	var by := height - box_h
	if pos == 0:
		by = 0
	elif pos == 1:
		by = roundi((height - box_h) / 2.0)
	if _active or ((_choice != null or _number != null) and not _pages.is_empty()):
		if int(opt.frame) == 0:
			ui.skin(speech_skin, 0, by, width, box_h)
		if _page < _pages.size():
			var p: Dictionary = _pages[_page]
			var left := _shown
			var lines: Array = p.lines
			for li in lines.size():
				var line: Array = lines[li]
				var x := 24.0
				if p.center:
					x = roundf((width - _width(line)) / 2.0)
				var y := by + 16 + li * LINE_H
				for g in line:
					if left <= 0:
						break
					left -= 1
					ui.shadow_text(g.ch, x, y, g.color[0], g.color[1])
					x += _glyph_width(g.ch)
			if _choice == null and _number == null and _timed == null and _shown >= _page_length(p) and _blink % 20 < 10:
				var ax := width - 36
				var ay := by + box_h - 28
				ui.triangle(Vector2(ax, ay), Vector2(ax + 12, ay), Vector2(ax + 6, ay + 8), DARK_MAIN)
	if _number != null:
		var digits: Array = _number.digits
		var cw := 24
		var w := digits.size() * cw + 48
		var h := LINE_H + 32
		var x := width - w
		var y := height - h
		if not _pages.is_empty():
			y = by + box_h if pos == 0 else by - h
		ui.skin(choice_skin, x, y, w, h)
		for i in digits.size():
			var dx := x + 24 + i * cw
			if i == _number.index:
				ui.fill(Rect2(dx - 2, y + 14, cw - 2, LINE_H), Color8(96, 96, 112, 64))
			ui.shadow_text(str(digits[i]), dx + 4, y + 16, DARK_MAIN, DARK_SHADOW)
	if _choice != null:
		var items: Array = _choice.items
		var w := 0.0
		for s in items:
			w = maxf(w, UI.text_width(s))
		w = ceilf(w) + 64
		# scroll long lists so they fit next to the message box (above it, or below it when the box is at the top)
		var with_box := not _pages.is_empty() and _active
		var below := with_box and pos == 0
		var bottom := by if with_box and not below else height
		var space := height - (by + box_h) if below else bottom
		var rows := maxi(1, mini(items.size(), floori((space - 8 - 32) / float(LINE_H))))
		if _choice.index < _choice.top:
			_choice.top = _choice.index
		if _choice.index >= _choice.top + rows:
			_choice.top = _choice.index - rows + 1
		var top: int = _choice.top
		var h := rows * LINE_H + 32
		var x := width - w
		var y := by + box_h if below else bottom - h
		ui.skin(choice_skin, x, y, w, h)
		for r in rows:
			var i := top + r
			if i >= items.size():
				break
			ui.shadow_text(items[i], x + 36, y + 16 + r * LINE_H, DARK_MAIN, DARK_SHADOW)
			if i == _choice.index:
				ui.cursor_arrow(x + 16, y + 16 + r * LINE_H + 8, DARK_MAIN)
		if top > 0:
			ui.arrow(x + w / 2, y + 6, true)
		if top + rows < items.size():
			ui.arrow(x + w / 2, y + h - 12, false)
