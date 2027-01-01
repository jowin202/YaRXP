extends Node
## Music and sounds as in RPG Maker XP (Game.audio), written by YaRXP:
## BGM (looping music), BGS (looping background sound), ME (a jingle, the music is
## quieter while it plays) and SE (sound effects).
## A sound is { "name": "Door enter", "volume": 100, "pitch": 100 } (an RPG::AudioFile
## of the game data) or just a name. Files are found without their extension in
## Audio/BGM, Audio/BGS, Audio/ME and Audio/SE. Godot cannot play MIDI: such music
## stays silent unless there is an .ogg or .mp3 with the same name.

## Volume of everything, 0.0 to 1.0.
var master := 0.8

var _bgm: AudioStreamPlayer
var _bgs: AudioStreamPlayer
var _me: AudioStreamPlayer
var _bgm_name := ""
var _bgs_name := ""
var _bgm_ref: Variant = null
var _bgs_ref: Variant = null
var _bgm_volume := 1.0
var _memorized: Variant = null
var _ses: Array = []
var _fades := {}  # player -> Tween


func _init() -> void:
	_bgm = AudioStreamPlayer.new()
	_bgs = AudioStreamPlayer.new()
	_me = AudioStreamPlayer.new()
	add_child(_bgm)
	add_child(_bgs)
	add_child(_me)
	_me.finished.connect(_on_me_finished)


static func _name_of(ref: Variant) -> String:
	if ref is String:
		return ref
	if ref is Dictionary:
		return str((ref as Dictionary).get("name", ""))
	return ""


static func _field(ref: Variant, key: String, default: float) -> float:
	if ref is Dictionary:
		var v: Variant = (ref as Dictionary).get(key)
		if v is int or v is float:
			return float(v)
	return default


func _stream(folder: String, ref: Variant, loop: bool) -> AudioStream:
	var path: String = Game.asset("Audio/" + folder, _name_of(ref))
	if path == "" or not ResourceLoader.exists(path):
		return null
	var stream := load(path) as AudioStream
	if stream == null:
		return null
	if stream is AudioStreamWAV:
		(stream as AudioStreamWAV).loop_mode = AudioStreamWAV.LOOP_FORWARD if loop else AudioStreamWAV.LOOP_DISABLED
	elif "loop" in stream:
		stream.set("loop", loop)
	return stream


func _db(volume: float) -> float:
	return linear_to_db(maxf(0.0001, clampf(volume * master, 0.0, 1.0)))


func _start(player: AudioStreamPlayer, stream: AudioStream, ref: Variant, volume_factor: float = 1.0) -> void:
	_stop_fade(player)
	player.stream = stream
	player.volume_db = _db(_field(ref, "volume", 100.0) / 100.0 * volume_factor)
	player.pitch_scale = clampf(_field(ref, "pitch", 100.0) / 100.0, 0.5, 2.0)
	player.play()


func _stop_fade(player: AudioStreamPlayer) -> void:
	var t: Variant = _fades.get(player)
	if t is Tween and (t as Tween).is_valid():
		(t as Tween).kill()
	_fades.erase(player)


# ---------------------------------------------------------------------------
# BGM

func play_bgm(ref: Variant) -> void:
	var n := _name_of(ref)
	if n == "":
		stop_bgm()
		return
	_bgm_ref = ref
	_bgm_volume = _field(ref, "volume", 100.0) / 100.0
	if n == _bgm_name:
		# already playing: only the volume may have changed
		if _bgm.playing and not _fades.has(_bgm):
			_bgm.volume_db = _db(_bgm_volume * (0.2 if _me.playing else 1.0))
			return
	_bgm_name = n
	var stream := _stream("BGM", ref, true)
	if stream == null:
		_stop_fade(_bgm)
		_bgm.stop()
		return
	_start(_bgm, stream, ref, 0.2 if _me.playing else 1.0)


func stop_bgm() -> void:
	_stop_fade(_bgm)
	_bgm.stop()
	_bgm_name = ""


func fade_bgm(seconds: float) -> void:
	_bgm_name = ""
	_fade(_bgm, seconds)


func bgm_name() -> String:
	return _bgm_name


## The music that plays now (for the save game), null if none.
func current_bgm() -> Variant:
	return _bgm_ref if _bgm_name != "" else null


# ---------------------------------------------------------------------------
# BGS

func play_bgs(ref: Variant) -> void:
	var n := _name_of(ref)
	if n == "":
		_stop_fade(_bgs)
		_bgs.stop()
		_bgs_name = ""
		return
	if n == _bgs_name and _bgs.playing:
		return
	_bgs_name = n
	_bgs_ref = ref
	var stream := _stream("BGS", ref, true)
	if stream == null:
		_bgs.stop()
		return
	_start(_bgs, stream, ref)


func fade_bgs(seconds: float) -> void:
	_bgs_name = ""
	_fade(_bgs, seconds)


# ---------------------------------------------------------------------------
# ME, SE

func play_me(ref: Variant) -> void:
	var stream := _stream("ME", ref, false)
	if stream == null:
		return
	_start(_me, stream, ref)
	if _bgm.playing and not _fades.has(_bgm):
		_bgm.volume_db = _db(_bgm_volume * 0.2)


## Plays a short tune of the game ("GUI save game", "Pkmn level up", ...). Essentials
## keeps some of them in Audio/ME and some in Audio/SE, and that changed between its
## versions: the file the game has is taken.
func play_jingle(jingle_name: String) -> void:
	if jingle_name == "":
		return
	if Game.asset("Audio/ME", jingle_name) != "":
		play_me({"name": jingle_name})
	else:
		play_se({"name": jingle_name})


func _on_me_finished() -> void:
	if _bgm.playing and not _fades.has(_bgm):
		_bgm.volume_db = _db(_bgm_volume)


func play_se(ref: Variant) -> void:
	var stream := _stream("SE", ref, false)
	if stream == null:
		return
	var player := AudioStreamPlayer.new()
	add_child(player)
	_ses.append(player)
	player.finished.connect(_on_se_finished.bind(player))
	_start(player, stream, ref)


func _on_se_finished(player: AudioStreamPlayer) -> void:
	_ses.erase(player)
	player.queue_free()


## RPG Maker XP "Stop SE"
func stop_se() -> void:
	for player in _ses:
		player.stop()
		player.queue_free()
	_ses.clear()


# ---------------------------------------------------------------------------
# memorize / restore, fading

## RPG Maker XP "Memorize BGM/BGS"
func memorize() -> void:
	_memorized = {"bgm": _bgm_ref if _bgm_name != "" else null, "bgs": _bgs_ref if _bgs_name != "" else null}


## RPG Maker XP "Restore BGM/BGS"
func restore() -> void:
	if not (_memorized is Dictionary):
		return
	play_bgm(_memorized["bgm"])
	play_bgs(_memorized["bgs"])


func _fade(player: AudioStreamPlayer, seconds: float) -> void:
	if not player.playing:
		return
	_stop_fade(player)
	var tween := create_tween()
	_fades[player] = tween
	tween.tween_property(player, "volume_db", -60.0, maxf(0.05, seconds))
	tween.tween_callback(_fade_done.bind(player))


func _fade_done(player: AudioStreamPlayer) -> void:
	_fades.erase(player)
	player.stop()
