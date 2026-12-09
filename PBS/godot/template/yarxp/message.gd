extends CanvasLayer
## A simple message box at the bottom of the screen, written by YaRXP.
## await show_text("Hello") waits until the action button is pressed.

var panel: PanelContainer
var label: Label
var picture: TextureRect


func _init() -> void:
	layer = 20
	panel = PanelContainer.new()
	panel.anchor_left = 0.0
	panel.anchor_right = 1.0
	panel.anchor_top = 1.0
	panel.anchor_bottom = 1.0
	panel.offset_left = 8
	panel.offset_right = -8
	panel.offset_top = -104
	panel.offset_bottom = -8
	panel.visible = false
	add_child(panel)
	var row := HBoxContainer.new()
	panel.add_child(row)
	picture = TextureRect.new()
	picture.expand_mode = TextureRect.EXPAND_IGNORE_SIZE
	picture.stretch_mode = TextureRect.STRETCH_KEEP_ASPECT_CENTERED
	picture.custom_minimum_size = Vector2(88, 88)
	row.add_child(picture)
	label = Label.new()
	label.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	label.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	label.vertical_alignment = VERTICAL_ALIGNMENT_CENTER
	row.add_child(label)


func show_text(text: String, texture: Texture2D = null) -> void:
	label.text = text
	picture.texture = texture
	picture.visible = texture != null
	panel.visible = true
	# the key which opened the message must not close it at once
	await get_tree().process_frame
	while not Input.is_action_just_pressed("yx_action"):
		await get_tree().process_frame
	panel.visible = false
	await get_tree().process_frame
