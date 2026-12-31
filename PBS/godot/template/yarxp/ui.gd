extends Control
## The 512x384 canvas of messages and menus, written by YaRXP.
## Everything on it is drawn again in every frame: the world adds painters, and they
## call the helpers below while _draw() runs.
##   const UI := preload("res://yarxp/ui.gd")
##   ui.painters.append(func(u) -> void: u.text("Hello", 16, 16))
## Text is placed by the top of its line, like in RPG Maker XP.

const W := 512
const H := 384
## Essentials font sizes (MessageConfig::FONT_SIZE and SMALL_FONT_SIZE).
const FONT_SIZE := 27
const SMALL_FONT_SIZE := 21
## mkxp, the player of Essentials, draws a font at 0.9 times its size: 27 becomes 24
## pixels and 21 becomes 18. There one pixel of the Power Green fonts is exactly 2x2
## screen pixels, so the text is sharp without smoothing. With 1.0 the glyphs get the
## nominal size and uneven strokes.
const FONT_SCALE := 0.9
const FONT_PATH := "res://Fonts/power green.ttf"
const SMALL_FONT_PATH := "res://Fonts/power green small.ttf"

const DARK := Color8(80, 80, 88)
const DARK_SHADOW := Color8(160, 160, 168)
const LIGHT := Color8(248, 248, 248)
const LIGHT_SHADOW := Color8(40, 40, 40)

## Callables func(ui) -> void, called in this order inside _draw().
var painters: Array = []

static var _fonts := {}    # small (bool) -> Font
static var _ascents := {}  # small (bool) -> part of the em box above the baseline
static var _metrics := {}  # size * 2 + small -> [font, pixel size, baseline below the top of the line]


func _ready() -> void:
	set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
	mouse_filter = Control.MOUSE_FILTER_IGNORE
	texture_filter = CanvasItem.TEXTURE_FILTER_NEAREST


func _process(_delta: float) -> void:
	queue_redraw()


func _draw() -> void:
	for p in painters:
		if p is Callable and p.is_valid():
			p.call(self)


# ---------------------------------------------------------------------------
# fonts

## The text font "Power Green", small: "Power Green Small". Without the font files the
## fallback font of Godot. The fonts are drawn like in Essentials: no smoothing, no
## hinting, whole pixel positions.
static func font(small := false) -> Font:
	if _fonts.has(small):
		return _fonts[small]
	var f: Font = _load_font(SMALL_FONT_PATH if small else FONT_PATH)
	if f == null and small:
		f = _load_font(FONT_PATH)
	if f == null:
		f = ThemeDB.fallback_font
	_fonts[small] = f
	return f


static func _load_font(path: String) -> FontFile:
	var f: FontFile = null
	if ResourceLoader.exists(path):
		var imported := load(path) as FontFile
		if imported != null:
			f = imported.duplicate() as FontFile
	if f == null and FileAccess.file_exists(path):
		# a project that was not imported yet
		var bytes := FileAccess.get_file_as_bytes(path)
		if not bytes.is_empty():
			f = FontFile.new()
			f.data = bytes
	if f == null:
		return null
	f.antialiasing = TextServer.FONT_ANTIALIASING_NONE
	f.hinting = TextServer.HINTING_NONE
	f.subpixel_positioning = TextServer.SUBPIXEL_POSITIONING_DISABLED
	f.force_autohinter = false
	f.generate_mipmaps = false
	return f


## Part of the em box that is above the baseline: sTypoAscender / (sTypoAscender -
## sTypoDescender) of the OS/2 table, which is where browsers put the top of a line.
## (The hhea table of the Power Green fonts has a descent with the wrong sign, so
## Font.get_descent() is of no use here.)
static func _em_ascent(f: Font) -> float:
	if f is FontFile:
		var d: PackedByteArray = f.data
		var tables := _be16(d, 4) if d.size() >= 12 else 0
		for i in tables:
			var rec := 12 + i * 16
			if rec + 16 > d.size():
				break
			if d.slice(rec, rec + 4).get_string_from_ascii() != "OS/2":
				continue
			var at := (_be16(d, rec + 8) << 16) | _be16(d, rec + 10)
			if at + 72 <= d.size():
				var asc := _be16(d, at + 68, true)
				var desc := _be16(d, at + 70, true)
				if asc > 0 and desc <= 0:
					return float(asc) / float(asc - desc)
			break
	if f != null:
		var a := f.get_ascent(64)
		var b := f.get_descent(64)
		if a > 0.0 and b > 0.0:
			return a / (a + b)
	return 0.8


## Big-endian 16-bit number of a font file.
static func _be16(d: PackedByteArray, at: int, signed := false) -> int:
	var v := (d[at] << 8) | d[at + 1]
	return v - 0x10000 if signed and v >= 0x8000 else v


## [font, pixel size, baseline below the top of the line] for a font size of Essentials.
## The glyphs are FONT_SCALE times the size, their em box is centred in the line.
static func _font_metrics(small: bool, font_size: int) -> Array:
	if font_size <= 0:
		font_size = SMALL_FONT_SIZE if small else FONT_SIZE
	var key := font_size * 2 + int(small)
	if _metrics.has(key):
		return _metrics[key]
	var f := font(small)
	if not _ascents.has(small):
		_ascents[small] = _em_ascent(f)
	var px := maxi(1, int(font_size * FONT_SCALE))
	var m := [f, px, roundf((font_size - px) / 2.0 + px * float(_ascents[small]))]
	_metrics[key] = m
	return m


# ---------------------------------------------------------------------------
# drawing helpers, valid only while a painter runs

func fill(rect: Rect2, color: Color) -> void:
	draw_rect(rect, color, true)


## Draws a texture with its top-left corner at x, y (nothing if it is null).
func image(tex: Texture2D, x: float, y: float, tint := Color.WHITE) -> void:
	if tex != null:
		draw_texture(tex, Vector2(x, y), tint)


## Draws the part src of a texture into the rectangle dst.
func image_region(tex: Texture2D, src: Rect2, dst: Rect2, tint := Color.WHITE) -> void:
	if tex != null:
		draw_texture_rect_region(tex, dst, src, tint)


## Filled triangle (cursors and arrows).
func triangle(a: Vector2, b: Vector2, c: Vector2, color: Color) -> void:
	draw_primitive(PackedVector2Array([a, b, c]), PackedColorArray([color]), PackedVector2Array())


## Draws an Essentials window skin as a 9-slice (16x16 centre piece).
## Without a skin a plain light box with a dark border.
func skin(tex: Texture2D, x: float, y: float, w: float, h: float) -> void:
	if tex == null:
		draw_rect(Rect2(x, y, w, h), Color(LIGHT, 0.95), true)
		draw_rect(Rect2(x + 1, y + 1, w - 2, h - 2), DARK, false, 2.0)
		return
	# Like Essentials SpriteWindow#loadSkinFile: position of the 16x16 centre piece
	var sw := tex.get_width()
	var sh := tex.get_height()
	var mw := mini(16, sw)
	var mh := mini(16, sh)
	var cx := floori((sw - mw) / 2.0)
	var cy := floori((sh - mh) / 2.0)
	if (sw == 80 or sw == 96) and sh == 48:
		cx = 32
		cy = 16
	elif sw == 80 and sh == 80:
		cx = 32
		cy = 32
	var rw := sw - cx - mw  # right border
	var bh := sh - cy - mh  # bottom border
	var iw := w - cx - rw
	var ih := h - cy - bh
	_piece(tex, 0, 0, cx, cy, x, y, cx, cy)
	_piece(tex, cx + mw, 0, rw, cy, x + w - rw, y, rw, cy)
	_piece(tex, 0, cy + mh, cx, bh, x, y + h - bh, cx, bh)
	_piece(tex, cx + mw, cy + mh, rw, bh, x + w - rw, y + h - bh, rw, bh)
	_piece(tex, cx, 0, mw, cy, x + cx, y, iw, cy)
	_piece(tex, cx, cy + mh, mw, bh, x + cx, y + h - bh, iw, bh)
	_piece(tex, 0, cy, cx, mh, x, y + cy, cx, ih)
	_piece(tex, cx + mw, cy, rw, mh, x + w - rw, y + cy, rw, ih)
	_piece(tex, cx, cy, mw, mh, x + cx, y + cy, iw, ih)


func _piece(tex: Texture2D, sx: float, sy: float, sw: float, sh: float, dx: float, dy: float, dw: float, dh: float) -> void:
	if sw > 0 and sh > 0 and dw > 0 and dh > 0:
		draw_texture_rect_region(tex, Rect2(dx, dy, dw, dh), Rect2(sx, sy, sw, sh))


## Text with the shadow of Essentials; y is the top of the line.
## opts: color, shadow (Color, null = no shadow), align ("left", "center", "right"),
## size (font size of Essentials, 27), small (true: the small font, size 21),
## max_w (wider text is squeezed to this width).
func text(s: String, x: float, y: float, opts := {}) -> void:
	if s.is_empty():
		return
	var small := bool(opts.get("small", false))
	var font_size := _size_of(opts)
	var w := _width(s, small, font_size)
	var max_w := _number_of(opts.get("max_w"))
	var squeezed := max_w > 0.0 and w > max_w
	if squeezed:
		draw_set_transform(Vector2(roundf(x), 0), 0.0, Vector2(max_w / w, 1.0))
		x = 0.0
	match str(opts.get("align", "left")):
		"center":
			x -= w / 2.0
		"right":
			x -= w
	var shadow: Variant = opts.get("shadow", DARK_SHADOW)
	shadow_text(s, x, y, _color_of(opts.get("color"), DARK), shadow if shadow == null else _color_of(shadow, DARK_SHADOW), small, font_size)
	if squeezed:
		draw_set_transform(Vector2.ZERO, 0.0, Vector2.ONE)


## Text in a main colour over its shadow (the shadow colour at +2,0 / 0,+2 / +2,+2);
## x is the left edge, y the top of the line. shadow null = no shadow.
func shadow_text(s: String, x: float, y: float, color: Color = DARK, shadow: Variant = DARK_SHADOW, small := false, font_size := 0) -> void:
	var m := _font_metrics(small, font_size)
	var f: Font = m[0]
	if f == null or s.is_empty():
		return
	var px: int = m[1]
	var pos := Vector2(roundf(x), roundf(y) + float(m[2]))
	if shadow is Color:
		draw_string(f, pos + Vector2(2, 0), s, HORIZONTAL_ALIGNMENT_LEFT, -1, px, shadow)
		draw_string(f, pos + Vector2(0, 2), s, HORIZONTAL_ALIGNMENT_LEFT, -1, px, shadow)
		draw_string(f, pos + Vector2(2, 2), s, HORIZONTAL_ALIGNMENT_LEFT, -1, px, shadow)
	draw_string(f, pos, s, HORIZONTAL_ALIGNMENT_LEFT, -1, px, color)


## Width of a text as text() draws it (opts: size, small, max_w).
static func text_width(s: String, opts := {}) -> float:
	var w := _width(s, bool(opts.get("small", false)), _size_of(opts))
	var max_w := _number_of(opts.get("max_w"))
	return minf(w, max_w) if max_w > 0.0 else w


static func _width(s: String, small: bool, font_size: int) -> float:
	if s.is_empty():
		return 0.0
	var m := _font_metrics(small, font_size)
	var f: Font = m[0]
	if f == null:
		return 0.0
	return f.get_string_size(s, HORIZONTAL_ALIGNMENT_LEFT, -1, int(m[1])).x


static func _size_of(opts: Dictionary) -> int:
	return int(_number_of(opts.get("size")))


static func _number_of(v: Variant) -> float:
	if v is int or v is float:
		return float(v) if is_finite(v) else 0.0
	return 0.0


static func _color_of(v: Variant, fallback: Color) -> Color:
	if v is Color:
		return v
	if v is String:
		return Color.from_string(v, fallback)
	return fallback


## The selection arrow of lists.
func cursor_arrow(x: float, y: float, color: Color = DARK) -> void:
	triangle(Vector2(x, y), Vector2(x + 10, y + 7), Vector2(x, y + 14), color)


## Small arrow above or below a list that can be scrolled.
func arrow(x: float, y: float, up: bool) -> void:
	if up:
		triangle(Vector2(x - 6, y + 6), Vector2(x + 6, y + 6), Vector2(x, y), DARK)
	else:
		triangle(Vector2(x - 6, y), Vector2(x + 6, y), Vector2(x, y + 6), DARK)


## List in a window; returns its height.
## opts: rows (visible rows), top (first visible item), right (texts at the right edge).
func list_window(skin_tex: Texture2D, x: float, y: float, w: float, items: Array, index: int, opts := {}) -> float:
	var rows := int(_number_of(opts.get("rows", items.size())))
	var top := int(_number_of(opts.get("top")))
	var right: Variant = opts.get("right")
	var h := rows * 32 + 32
	skin(skin_tex, x, y, w, h)
	for r in rows:
		var i := top + r
		if i >= items.size():
			break
		if i < 0:
			continue
		var yy := y + 16 + r * 32
		text(str(items[i]), x + 36, yy, {"max_w": w - (120 if right is Array else 56)})
		if right is Array and i < right.size() and right[i] != null:
			text(str(right[i]), x + w - 20, yy, {"align": "right"})
		if i == index:
			cursor_arrow(x + 16, yy + 8)
	if top > 0:
		arrow(x + w / 2, y + 6, true)
	if top + rows < items.size():
		arrow(x + w / 2, y + h - 10, false)
	return h


## Scrolling list selection with the direction buttons.
class ListCursor:
	var index := 0
	var top := 0
	var count := 0
	var rows := 1

	func _init(item_count := 0, visible_rows := 1) -> void:
		count = item_count
		rows = visible_rows

	## Once per game tick; input is input.gd. Returns true when the selection moved
	## (cursor_se is called then).
	func update(input, cursor_se := Callable()) -> bool:
		var old := index
		if count <= 0 or input == null:
			return false
		if input.repeat("DOWN"):
			index = (index + 1) % count
		if input.repeat("UP"):
			index = (index + count - 1) % count
		if input.repeat("RIGHT"):
			index = mini(count - 1, index + rows)
		if input.repeat("LEFT"):
			index = maxi(0, index - rows)
		if index < top:
			top = index
		if index >= top + rows:
			top = index - rows + 1
		if old != index:
			if cursor_se.is_valid():
				cursor_se.call()
			return true
		return false

	func set_count(n: int) -> void:
		count = n
		index = mini(index, maxi(0, n - 1))
		top = mini(top, maxi(0, n - rows))
