extends Node
## Screen effects and pictures as in RPG Maker XP, written by YaRXP:
## colour tone, flash, shake, the black fade of transfers, and "Show Picture".
## Durations are game ticks (40 per second); update() runs once per tick.
## Layers: 1 = tone over the map, 2 = pictures, 3 = flash and fade. Messages are above.

const TONE_SHADER := """
shader_type canvas_item;
uniform sampler2D screen_tex : hint_screen_texture, filter_nearest;
uniform vec4 tone = vec4(0.0);
void fragment() {
	vec3 c = texture(screen_tex, SCREEN_UV).rgb;
	c = mix(c, vec3(dot(c, vec3(0.299, 0.587, 0.114))), tone.a);
	COLOR = vec4(clamp(c + tone.rgb, 0.0, 1.0), 1.0);
}
"""

const PICTURE_SHADER := """
shader_type canvas_item;
render_mode BLEND;
uniform vec4 tone = vec4(0.0);
void fragment() {
	vec4 c = texture(TEXTURE, UV);
	c.rgb = mix(c.rgb, vec3(dot(c.rgb, vec3(0.299, 0.587, 0.114))), tone.a);
	c.rgb = clamp(c.rgb + tone.rgb, 0.0, 1.0);
	COLOR = c * COLOR;
}
"""

## Current tone: red, green, blue (-255..255), gray (0..255).
var tone: Array = [0.0, 0.0, 0.0, 0.0]
var shake_x := 0.0
## Black fade of transfers: 0 = clear, 1 = black.
var fade := 0.0

var _tone_target: Array = [0.0, 0.0, 0.0, 0.0]
var _tone_duration := 0
var _flash: Array = [0.0, 0.0, 0.0, 0.0]
var _flash_duration := 0
var _shake_power := 0.0
var _shake_speed := 0.0
var _shake_duration := 0
var _shake_dir := 1.0
var _fade_step := 0.0

var _tone_rect: ColorRect
var _flash_rect: ColorRect
var _fade_rect: ColorRect
var _picture_root: Node2D
var _pictures := {}  # number -> { sprite, name, origin, x, y, zoom_x, zoom_y, opacity, blend, tone, tone_target, tone_duration, target }
var _shaders := {}


func _init() -> void:
	var l1 := CanvasLayer.new()
	l1.layer = 1
	add_child(l1)
	_tone_rect = _full_rect(l1)
	var mat := ShaderMaterial.new()
	var shader := Shader.new()
	shader.code = TONE_SHADER
	mat.shader = shader
	_tone_rect.material = mat
	_tone_rect.visible = false

	var l2 := CanvasLayer.new()
	l2.layer = 2
	add_child(l2)
	_picture_root = Node2D.new()
	l2.add_child(_picture_root)

	var l3 := CanvasLayer.new()
	l3.layer = 3
	add_child(l3)
	_flash_rect = _full_rect(l3)
	_flash_rect.visible = false
	_fade_rect = _full_rect(l3)
	_fade_rect.color = Color.BLACK
	_fade_rect.visible = false


func _full_rect(parent: Node) -> ColorRect:
	var r := ColorRect.new()
	r.set_anchors_preset(Control.PRESET_FULL_RECT)
	r.mouse_filter = Control.MOUSE_FILTER_IGNORE
	parent.add_child(r)
	return r


static func _num(v: Variant, default: float = 0.0) -> float:
	return float(v) if (v is int or v is float) else default


## A Tone or Color of the game data ({ r, g, b, alpha_gray }) or of a script
## ({ red, green, blue, gray/alpha }) as [r, g, b, fourth].
static func components(v: Variant, fourth_default: float = 0.0) -> Array:
	if v is Array and (v as Array).size() >= 3:
		var a: Array = v
		return [_num(a[0]), _num(a[1]), _num(a[2]), _num(a[3], fourth_default) if a.size() > 3 else fourth_default]
	if not (v is Dictionary):
		return [0.0, 0.0, 0.0, fourth_default]
	var d: Dictionary = v
	var fourth: Variant = d.get("alpha_gray", d.get("gray", d.get("alpha", fourth_default)))
	return [_num(d.get("r", d.get("red", 0))), _num(d.get("g", d.get("green", 0))), _num(d.get("b", d.get("blue", 0))), _num(fourth, fourth_default)]


# ---------------------------------------------------------------------------
# tone, flash, shake, fade

func start_tone(r: float, g: float, b: float, gray: float, ticks: int) -> void:
	_tone_target = [r, g, b, gray]
	_tone_duration = ticks
	if ticks <= 0:
		tone = _tone_target.duplicate()
		_apply()


func start_flash(r: float, g: float, b: float, a: float, ticks: int) -> void:
	_flash = [r, g, b, a]
	_flash_duration = ticks
	_apply()


func start_shake(power: float, speed: float, ticks: int) -> void:
	_shake_power = power
	_shake_speed = speed
	_shake_duration = ticks


## Fades in from black within the given number of ticks.
func fade_in(ticks: int) -> void:
	_fade_step = fade / maxf(1.0, float(ticks))


func set_fade(value: float) -> void:
	fade = clampf(value, 0.0, 1.0)
	_fade_step = 0.0
	_apply()


func update() -> void:
	if _tone_duration > 0:
		var d := float(_tone_duration)
		for i in 4:
			tone[i] = (float(tone[i]) * (d - 1.0) + float(_tone_target[i])) / d
		_tone_duration -= 1
	if _flash_duration > 0:
		_flash[3] = float(_flash[3]) * float(_flash_duration - 1) / float(_flash_duration)
		_flash_duration -= 1
	if _shake_duration > 0 or shake_x != 0.0:
		var delta := _shake_power * _shake_speed * _shake_dir / 10.0
		if _shake_duration <= 1 and shake_x * (shake_x + delta) < 0.0:
			shake_x = 0.0
		else:
			shake_x += delta
		if shake_x > _shake_power * 2.0:
			_shake_dir = -1.0
		if shake_x < -_shake_power * 2.0:
			_shake_dir = 1.0
		if _shake_duration > 0:
			_shake_duration -= 1
	if _fade_step > 0.0:
		fade = maxf(0.0, fade - _fade_step)
		if fade == 0.0:
			_fade_step = 0.0
	_update_pictures()
	_apply()


static func _tone_uniform(t: Array) -> Vector4:
	return Vector4(float(t[0]) / 255.0, float(t[1]) / 255.0, float(t[2]) / 255.0, clampf(float(t[3]) / 255.0, 0.0, 1.0))


func _apply() -> void:
	var has_tone := false
	for v in tone:
		if absf(float(v)) > 0.01:
			has_tone = true
	_tone_rect.visible = has_tone
	if has_tone:
		(_tone_rect.material as ShaderMaterial).set_shader_parameter("tone", _tone_uniform(tone))
	_flash_rect.visible = _flash_duration > 0 and float(_flash[3]) > 0.0
	if _flash_rect.visible:
		_flash_rect.color = Color(float(_flash[0]) / 255.0, float(_flash[1]) / 255.0, float(_flash[2]) / 255.0, float(_flash[3]) / 255.0)
	_fade_rect.visible = fade > 0.0
	_fade_rect.color = Color(0, 0, 0, fade)


# ---------------------------------------------------------------------------
# pictures

func _picture_material(blend: int) -> ShaderMaterial:
	if not _shaders.has(blend):
		var shader := Shader.new()
		var mode := "blend_add" if blend == 1 else ("blend_sub" if blend == 2 else "blend_mix")
		shader.code = PICTURE_SHADER.replace("BLEND", mode)
		_shaders[blend] = shader
	var mat := ShaderMaterial.new()
	mat.shader = _shaders[blend]
	return mat


## Event commands 231 Show Picture, 232 Move Picture, 234 Change Picture Color Tone, 235 Erase Picture.
func picture_command(code: int, p: Array) -> void:
	if p.is_empty():
		return
	var id := int(_num(p[0]))
	match code:
		231:
			if p.size() < 10:
				return
			erase_picture(id)
			var sprite := Sprite2D.new()
			sprite.z_index = id
			sprite.texture = Game.texture("Graphics/Pictures", str(p[1]))
			if sprite.texture == null and str(p[1]) != "":
				Game.unsupported("picture %s is missing" % str(p[1]))
			_picture_root.add_child(sprite)
			var pos := _picture_position(p)
			var pic := {
				"sprite": sprite, "name": str(p[1]), "origin": int(_num(p[2])), "x": pos.x, "y": pos.y,
				"zoom_x": _num(p[6], 100.0), "zoom_y": _num(p[7], 100.0), "opacity": _num(p[8], 255.0), "blend": int(_num(p[9])),
				"tone": [0.0, 0.0, 0.0, 0.0], "tone_target": [0.0, 0.0, 0.0, 0.0], "tone_duration": 0, "target": null,
			}
			sprite.material = _picture_material(pic["blend"])
			_pictures[id] = pic
			_apply_picture(pic)
		232:
			if p.size() < 10 or not _pictures.has(id):
				return
			var pic: Dictionary = _pictures[id]
			var pos := _picture_position(p)
			pic["origin"] = int(_num(p[2]))
			pic["target"] = {"x": pos.x, "y": pos.y, "zoom_x": _num(p[6], 100.0), "zoom_y": _num(p[7], 100.0), "opacity": _num(p[8], 255.0), "ticks": maxi(1, int(_num(p[1])) * 2)}
			if int(_num(p[9])) != int(pic["blend"]):
				pic["blend"] = int(_num(p[9]))
				(pic["sprite"] as Sprite2D).material = _picture_material(pic["blend"])
		234:
			if p.size() >= 3 and _pictures.has(id):
				_picture_tone(_pictures[id], components(p[1]), int(_num(p[2])) * 2)
		235:
			erase_picture(id)


func _picture_position(p: Array) -> Vector2:
	if int(_num(p[3])) == 0:
		return Vector2(_num(p[4]), _num(p[5]))
	return Vector2(float(Game.variable_int(int(_num(p[4])))), float(Game.variable_int(int(_num(p[5])))))


func erase_picture(id: int) -> void:
	if _pictures.has(id):
		(_pictures[id]["sprite"] as Sprite2D).queue_free()
		_pictures.erase(id)


func erase_all_pictures() -> void:
	for id in _pictures.keys():
		erase_picture(id)


func has_picture(id: int) -> bool:
	return _pictures.has(id)


## Essentials pbToneChangeAll: the tone of the screen and of all pictures shown now.
func start_tone_all(t: Array, ticks: int) -> void:
	start_tone(float(t[0]), float(t[1]), float(t[2]), float(t[3]), ticks)
	for pic in _pictures.values():
		_picture_tone(pic, t, ticks)


func _picture_tone(pic: Dictionary, t: Array, ticks: int) -> void:
	pic["tone_target"] = t.duplicate()
	pic["tone_duration"] = ticks
	if ticks <= 0:
		pic["tone"] = t.duplicate()
		_apply_picture(pic)


func _update_pictures() -> void:
	for pic in _pictures.values():
		var changed := false
		if pic["target"] is Dictionary:
			var t: Dictionary = pic["target"]
			var d := float(t["ticks"])
			for key in ["x", "y", "zoom_x", "zoom_y", "opacity"]:
				pic[key] = (float(pic[key]) * (d - 1.0) + float(t[key])) / d
			t["ticks"] = int(t["ticks"]) - 1
			if int(t["ticks"]) <= 0:
				pic["target"] = null
			changed = true
		if int(pic["tone_duration"]) > 0:
			var d := float(pic["tone_duration"])
			var cur: Array = pic["tone"]
			var target: Array = pic["tone_target"]
			for i in 4:
				cur[i] = (float(cur[i]) * (d - 1.0) + float(target[i])) / d
			pic["tone_duration"] = int(pic["tone_duration"]) - 1
			changed = true
		if changed:
			_apply_picture(pic)


func _apply_picture(pic: Dictionary) -> void:
	var sprite: Sprite2D = pic["sprite"]
	sprite.centered = int(pic["origin"]) == 1
	sprite.position = Vector2(float(pic["x"]), float(pic["y"]))
	sprite.scale = Vector2(float(pic["zoom_x"]) / 100.0, float(pic["zoom_y"]) / 100.0)
	sprite.modulate.a = clampf(float(pic["opacity"]) / 255.0, 0.0, 1.0)
	(sprite.material as ShaderMaterial).set_shader_parameter("tone", _tone_uniform(pic["tone"]))
