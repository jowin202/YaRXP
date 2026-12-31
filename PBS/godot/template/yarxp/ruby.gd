extends RefCounted
## Small Ruby interpreter for the event scripts of Pokémon Essentials, written by YaRXP.
##
## Events contain short Ruby snippets ("Script" command, the "Script" condition of
## a conditional branch, scripts in move routes), for example
##     pbReceiveItem(:POTION, 3)
##     $game_variables[3] += 1
##     $player.badge_count >= 2 && !pbHasEligible?
## run() parses such a text (tokenizer and parser, with a cache by source text) and
## evaluates it against a Context, which holds the functions, globals and constants
## of the engine. It is a port of ruby.ts of the Essentials Web engine.
##
## Supported syntax: numbers, "strings" with #{} and 'strings', :symbols, %w[],
## arrays, hashes, ranges, true/false/nil/self, local variables, $globals, @ivars,
## Constants and A::B, calls with and without parentheses, chained calls, obj&.name,
## blocks ({ |x| ... } and do |x| ... end), proc/lambda, &block and &:symbol
## arguments, the operators with the precedence of Ruby, not/and/or, ?:,
## assignments (= += -= *= /= %= **= ||= &&=, also to obj.attr and obj[index]),
## if/unless/elsif/else, case/when, while/until, for ... in, begin/rescue/end, the
## modifiers if/unless/while/until/rescue, return, next, break and defined?.
## Not supported: def/class/module (a syntax error, so their bodies never run),
## regular expressions, heredocs, ->() and multiple assignment (a, b = 1, 2).
##
## Nothing here ever stops the game: unknown functions, methods and constants are
## reported through Context.missing and evaluate to nil, operations on values of
## the wrong type give nil or false, a syntax error is reported as "Syntax: ..."
## and the script evaluates to nil.
##
## Values: nil = null, true/false = bool, Integer = int, Float = float,
## String = String, Symbol = StringName, Array = Array, Hash = Dictionary with
## String keys (a symbol key is stored as its name), Range = Array of ints, objects
## of the engine = Obj, blocks and procs = Callable with one Array argument (the
## block arguments), which may be a coroutine; "no block" = an invalid Callable().

const _OPS: Array[String] = [
	"**=", "||=", "&&=", "<=>", "===", "...",
	"**", "==", "!=", ">=", "<=", "&&", "||", "<<", ">>", "+=", "-=", "*=", "/=", "%=", "::", "..", "=>", "=~", "&.",
	"+", "-", "*", "/", "%", "<", ">", "=", "!", "(", ")", "[", "]", "{", "}", ",", ".", "?", ":", "|", "&", "^", "~",
]
const _BINPREC := {
	"or": 1, "and": 1,
	"||": 4, "&&": 5,
	"..": 6, "...": 6,
	"==": 8, "!=": 8, "===": 8, "<=>": 8, "=~": 8,
	"<": 9, ">": 9, "<=": 9, ">=": 9,
	"|": 10, "^": 10, "&": 11,
	"<<": 12, ">>": 12,
	"+": 13, "-": 13,
	"*": 14, "/": 14, "%": 14,
	"**": 16,
}
const _ASSIGN_OPS: Array[String] = ["=", "+=", "-=", "*=", "/=", "%=", "||=", "&&=", "**="]
## Words that never start an argument of a call without parentheses.
const _BARE_STOP: Array[String] = ["if", "unless", "and", "or", "then", "do", "end", "while", "until", "else", "elsif", "when", "in", "rescue"]
## Ruby classes that is_a? and case/when know even if Context.consts does not have them.
const _CORE_CLASSES: Array[String] = ["Object", "NilClass", "TrueClass", "FalseClass", "Integer", "Float", "Numeric", "String", "Symbol", "Array", "Hash", "Proc"]
const _NIL_NODE := {"k": "lit", "v": null}

## Most iterations of while/until/loop without a frame passing in between.
const _LOOP_GUARD := 10000
## Most elements of a range and most rounds of times/upto/downto.
const _MAX_RANGE := 100000
const _MAX_PARSE_DEPTH := 64
const _MAX_EVAL_DEPTH := 120

## What is pending in the evaluator (GDScript has no exceptions):
## next/return leave the block (or the script), break leaves the loop, an error (raise) leaves everything.
enum { _GO, _NEXT, _RETURN, _BREAK, _ERROR }

static var _cache := {}  # source text -> syntax tree
static var _stubs := {}  # name of an unknown constant -> Obj
static var _core := {}   # name of a Ruby core class -> Obj
static var _parse_depth := 0


## A Ruby object implemented by the engine ($player, $bag, GameData::Item, an event ...).
class Obj extends RefCounted:
	## For messages: "Game_Character", "Settings", ...
	var ruby_name := ""
	## Method name ("name", "name=", "has?", "[]", "[]=", "new") -> Callable(args: Array, block: Callable),
	## which returns the result and may be a coroutine.
	var methods := {}
	## Plain attributes: obj.x reads data["x"], obj.x = v stores data["x"] (unless methods has "x" / "x=").
	var data := {}
	## true: unknown methods return nil without a report (modules that do nothing, like Followers).
	var silent := false

	func _init(p_name := "", p_methods := {}, p_data := {}, p_silent := false) -> void:
		ruby_name = p_name
		methods = p_methods
		data = p_data
		silent = p_silent


## Everything a script can reach.
class Context extends RefCounted:
	## Global functions: name -> Callable(args: Array, block: Callable), may be a coroutine.
	var fns := {}
	## "$game_switches" -> value (the key includes the "$").
	var globals := {}
	## "GameData" -> Obj, "Settings" -> Obj ...; A::B reads consts["A"].data["B"] (or its method "B").
	var consts := {}
	## Receiver of calls without a receiver and of @ivars (an Obj or null).
	var self_obj = null
	## Local variables; they stay until the engine replaces the Dictionary.
	var locals := {}
	## Callable(name: String), called for everything unknown; may be invalid.
	var missing := Callable()


## State of one run() call; the blocks made by the script keep it alive.
class _State extends RefCounted:
	## Only set while the script or one of its blocks runs: a proc stored in a variable of the
	## Context must not keep the Context alive (Context -> proc -> _State -> Context).
	var ctx: Context
	var owner: WeakRef
	var sig := _GO
	var sig_value = null
	var depth := 0
	var active := 0  # > 0 while the script or one of its blocks is being evaluated


# ---------------------------------------------------------------- Public

## Parses and evaluates a script (coroutine: functions of the engine may wait).
## Never fails: a syntax error is reported as missing("Syntax: <first line>") and gives null.
static func run(ctx: Context, src: String) -> Variant:
	if ctx == null:
		return null
	var ast := _parse(src)
	if ast.k == "error":
		_missing(ctx, "Syntax: " + src.get_slice("\n", 0).left(60))
		return null
	var st := _State.new()
	st.owner = weakref(ctx)
	_enter(st)
	var v = await _eval(st, ast)
	var sig := st.sig
	var sig_value = st.sig_value
	st.sig = _GO
	_leave(st)
	if sig == _RETURN or sig == _NEXT:
		return sig_value
	return v if sig == _GO else null


## "" if the script can be parsed, else the syntax error.
static func syntax_error(src: String) -> String:
	var ast := _parse(src)
	return ast.msg if ast.k == "error" else ""


## Ruby truthiness: only nil and false are false.
static func truthy(v: Variant) -> bool:
	match typeof(v):
		TYPE_NIL:
			return false
		TYPE_BOOL:
			return v
		TYPE_OBJECT:
			return is_instance_valid(v)
	return true


## Text of a value as in "#{value}": nil = "", a symbol = its name, arrays joined with ", ".
## Obj: its method "to_s" (which must not be a coroutine here), else "#<ruby_name>".
static func to_s(v: Variant) -> String:
	if typeof(v) == TYPE_STRING:
		return v
	return _to_s(v, [])


## _INTL("Hello {1}", name): {n} is the n-th argument; %d and %s take the arguments in order.
static func format_intl(args: Array) -> String:
	if args.is_empty():
		return ""
	var s := to_s(args[0])
	var out := ""
	var next_arg := 1
	var n := s.length()
	var i := 0
	while i < n:
		var c := s[i]
		if c == "{":
			# {1} or {1:anything}
			var j := i + 1
			while j < n and _is_digit(s[j]):
				j += 1
			var k := j
			if j > i + 1 and k < n and s[k] == ":":
				while k < n and s[k] != "}":
					k += 1
			if j > i + 1 and k < n and s[k] == "}":
				var idx := s.substr(i + 1, j - i - 1).to_int() if j - i - 1 < 10 else -1
				if idx >= 0 and idx < args.size():
					out += to_s(args[idx])
				i = k + 1
				continue
		elif c == "%":
			# %d, %3d, %03d or %s
			var j := i + 1
			while j < n and _is_digit(s[j]):
				j += 1
			if j < n and (s[j] == "d" or (s[j] == "s" and j == i + 1)):
				var v = args[next_arg] if next_arg < args.size() else null
				next_arg += 1
				if typeof(v) == TYPE_FLOAT and s[j] == "d":
					v = _f2i(v)
				var text := to_s(v)
				if j > i + 1 and j - i - 1 < 4:
					var width := s.substr(i + 1, j - i - 1)
					text = text.lpad(width.to_int(), "0" if width[0] == "0" else " ")
				out += text
				i = j + 1
				continue
		out += c
		i += 1
	return out


## A symbol or string as upper-case String ("" for nil).
static func sym_name(v: Variant) -> String:
	return to_s(v).to_upper()


# ------------------------------------------------------------- Tokenizer
# Tokens are Dictionaries: {t = "num"/"sym"/"id"/"const"/"gvar"/"ivar"/"op", v}, {t = "str", parts},
# {t = "nl"} and {t = "eof"}. The parts of a string are Strings and syntax trees (#{...}).

static func _is_digit(c: String) -> bool:
	return c >= "0" and c <= "9"


## Letter or "_".
static func _is_alpha(c: String) -> bool:
	return (c >= "a" and c <= "z") or (c >= "A" and c <= "Z") or c == "_"


static func _is_word(c: String) -> bool:
	return _is_alpha(c) or _is_digit(c)


static func _is_space(c: String) -> bool:
	return c == " " or c == "\t" or c == "\r" or c == "\u000b" or c == "\u000c" or c == "\u00a0" or c == "\u3000" or c == "\ufeff"


static func _at(s: String, i: int) -> String:
	return s[i] if i >= 0 and i < s.length() else ""


## Fills out with the tokens of src; returns the error ("" if none).
static func _tokenize(src: String, out: Array) -> String:
	var n := src.length()
	var i := 0
	while i < n:
		var c := src[i]
		if c == "#":
			while i < n and src[i] != "\n":
				i += 1
			continue
		if c == "\n" or c == ";":
			out.append({"t": "nl"})
			i += 1
			continue
		if c == "\\" and _at(src, i + 1) == "\n":
			i += 2
			continue
		if _is_space(c):
			i += 1
			continue
		if _is_digit(c):
			var j := i
			var is_float := false
			while j < n and (_is_digit(src[j]) or src[j] == "_"):
				j += 1
			if j + 1 < n and src[j] == "." and _is_digit(src[j + 1]):
				is_float = true
				j += 1
				while j < n and (_is_digit(src[j]) or src[j] == "_"):
					j += 1
			var digits := src.substr(i, j - i).replace("_", "")
			var number: Variant
			if is_float or digits.length() > 18:
				number = digits.to_float()
			else:
				number = digits.to_int()
			out.append({"t": "num", "v": number})
			i = j
			continue
		if c == "\"" or c == "'":
			var j := i + 1
			var parts := []
			var buf := ""
			while j < n and src[j] != c:
				if src[j] == "\\":
					var e := _at(src, j + 1)
					if c == "'":
						buf += e if (e == "'" or e == "\\") else "\\" + e
					elif e == "n":
						buf += "\n"
					elif e == "t":
						buf += "\t"
					else:
						buf += e
					j += 2
					continue
				if c == "\"" and src[j] == "#" and _at(src, j + 1) == "{":
					var braces := 1
					var k := j + 2
					while k < n and braces > 0:
						if src[k] == "{":
							braces += 1
						elif src[k] == "}":
							braces -= 1
						k += 1
					if buf != "":
						parts.append(buf)
					buf = ""
					var sub := _parse(src.substr(j + 2, maxi(0, k - j - 3)))
					if sub.k == "error":
						return sub.msg
					parts.append(sub)
					j = k
					continue
				buf += src[j]
				j += 1
			if buf != "" or parts.is_empty():
				parts.append(buf)
			out.append({"t": "str", "parts": parts})
			i = j + 1
			continue
		if c == ":" and _is_alpha(_at(src, i + 1)) and _at(src, i - 1) != ":":
			var j := i + 1
			while j < n and _is_word(src[j]):
				j += 1
			if j < n and (src[j] == "?" or src[j] == "!"):
				j += 1
			out.append({"t": "sym", "v": src.substr(i + 1, j - i - 1)})
			i = j
			continue
		if c == ":" and _at(src, i + 1) == "\"":
			var j := i + 2
			while j < n and src[j] != "\"":
				j += 1
			out.append({"t": "sym", "v": src.substr(i + 2, j - i - 2)})
			i = j + 1
			continue
		if c == "$" or c == "@":
			var j := i + 1
			while j < n and (_is_word(src[j]) or (c == "@" and src[j] == "@")):
				j += 1
			out.append({"t": "gvar" if c == "$" else "ivar", "v": src.substr(i, j - i)})
			i = j
			continue
		if _is_alpha(c):
			var j := i
			while j < n and _is_word(src[j]):
				j += 1
			var after := _at(src, j)
			if (after == "?" or after == "!") and _at(src, j + 1) != "=":
				j += 1
			elif after == "?" and _at(src, j + 1) == "=" and _at(src, j + 2) == "=":
				j += 1
			var word := src.substr(i, j - i)
			out.append({"t": "const" if (c >= "A" and c <= "Z") else "id", "v": word})
			i = j
			continue
		# %w[] word lists
		if c == "%" and _at(src, i + 1) == "w" and (out.is_empty() or out[-1].t == "op" or out[-1].t == "nl"):
			var open := _at(src, i + 2)
			if open != "" and not _is_word(open) and not _is_space(open) and open != "\n":
				var close: String = {"[": "]", "(": ")", "{": "}", "<": ">"}.get(open, open)
				var end := src.find(close, i + 3)
				if end < 0:
					return "unterminated %w"
				var words := src.substr(i + 3, end - i - 3).replace("\n", " ").replace("\t", " ").replace("\r", " ").split(" ", false)
				out.append({"t": "op", "v": "[", "sp": true})
				for k in words.size():
					if k > 0:
						out.append({"t": "op", "v": ","})
					out.append({"t": "str", "parts": [words[k]]})
				out.append({"t": "op", "v": "]"})
				i = end + 1
				continue
		var op := ""
		for k: int in [3, 2, 1]:
			var s := src.substr(i, k)
			if s.length() == k and s in _OPS:
				op = s
				break
		if op == "":
			return "unexpected character '%s'" % c
		if op == "[":
			# "x[0]" is an index, "x [0]" a call with an array (see _Parser._primary)
			out.append({"t": "op", "v": op, "sp": i == 0 or _is_space(src[i - 1]) or src[i - 1] == "\n"})
		else:
			# nil is safe anyway, so "&." is the same as "."
			out.append({"t": "op", "v": "." if op == "&." else op})
		i += op.length()
	out.append({"t": "eof"})
	return ""


# ---------------------------------------------------------------- Parser
# Syntax tree nodes are Dictionaries with the kind in "k":
#   lit {v}, str {parts}, var {name}, gvar {name}, ivar {name}, const {path},
#   call {recv, name, args, block}, index {obj, args}, un {op, e}, bin {op, l, r},
#   tern {c, a, b}, assign {target, op, value}, if {c, a, b, neg}, while {c, body, neg},
#   for {vars, iter, body}, case {subject, whens, other}, seq {list}, arr {items},
#   hash {pairs}, range {a, b, excl}, ret {e, how}, blockarg {e}, error {msg}.
# A block is {params, body}.

class _Parser:
	var toks: Array
	var p := 0
	var err := ""
	var depth := 0
	var no_do := 0  # > 0 inside the condition of while/until/for: "do" belongs to the loop

	func _init(p_toks: Array) -> void:
		toks = p_toks

	func _fail(msg: String) -> Dictionary:
		if err == "":
			err = msg
		return _NIL_NODE

	func _peek(o := 0) -> Dictionary:
		return toks[mini(p + o, toks.size() - 1)]

	func _is_op(v: String, o := 0) -> bool:
		var t := _peek(o)
		return t.t == "op" and t.v == v

	func _is_id(v: String, o := 0) -> bool:
		var t := _peek(o)
		return t.t == "id" and t.v == v

	func _expect_op(v: String) -> void:
		if _is_op(v):
			p += 1
		else:
			_fail("'%s' expected" % v)

	func _expect_id(v: String) -> void:
		if _is_id(v):
			p += 1
		else:
			_fail("'%s' expected" % v)

	func _skip_nl() -> void:
		while _peek().t == "nl":
			p += 1

	## Statements up to the end of the text or one of the stop words.
	func program(stop: Array) -> Dictionary:
		var list := []
		_skip_nl()
		while err == "" and _peek().t != "eof" and not _at_stop(stop):
			list.append(_statement())
			_skip_nl()
		return list[0] if list.size() == 1 else {"k": "seq", "list": list}

	func _at_stop(stop: Array) -> bool:
		var t := _peek()
		return (t.t == "id" or t.t == "op") and t.v in stop

	func _statement() -> Dictionary:
		var e := _expr(0)
		# modifiers: x if y / x unless y / x while y / x until y / x rescue y
		while err == "":
			if _is_id("if") or _is_id("unless"):
				var neg := _is_id("unless")
				p += 1
				var c := _expr(0)
				e = {"k": "if", "c": c, "a": e, "b": null, "neg": neg}
			elif _is_id("while") or _is_id("until"):
				var neg := _is_id("until")
				p += 1
				e = {"k": "while", "c": _expr(0), "body": e, "neg": neg}
			elif _is_id("rescue"):
				# nothing can fail here, so the fallback value is never needed
				p += 1
				_expr(0)
			else:
				break
		return e

	func _expr(min_prec: int) -> Dictionary:
		depth += 1
		if depth > _MAX_PARSE_DEPTH:
			depth -= 1
			return _fail("nested too deeply")
		var left := _unary()
		while err == "":
			var t := _peek()
			# assignment
			if t.t == "op" and t.v in _ASSIGN_OPS and min_prec <= 2:
				p += 1
				_skip_nl()
				var value := _expr(2)
				if _is_op(",") and t.v == "=":
					var items := [value]
					while _is_op(","):
						p += 1
						items.append(_expr(3))
					value = {"k": "arr", "items": items}
				left = {"k": "assign", "target": left, "op": t.v, "value": value}
				continue
			if t.t == "op" and t.v == "?" and min_prec <= 3:
				p += 1
				var a := _expr(3)
				_expect_op(":")
				var b := _expr(3)
				left = {"k": "tern", "c": left, "a": a, "b": b}
				continue
			var op := ""
			if t.t == "op" or (t.t == "id" and (t.v == "and" or t.v == "or")):
				op = t.v
			if op != "" and _BINPREC.has(op) and _BINPREC[op] >= min_prec:
				p += 1
				_skip_nl()
				var prec: int = _BINPREC[op]
				var right := _expr(prec if op == "**" else prec + 1)
				if op == ".." or op == "...":
					left = {"k": "range", "a": left, "b": right, "excl": op == "..."}
				else:
					left = {"k": "bin", "op": op, "l": left, "r": right}
				continue
			break
		depth -= 1
		return left

	func _unary() -> Dictionary:
		var op := ""
		if _is_op("!") or _is_op("-") or _is_op("+"):
			op = _peek().v
		elif _is_id("not") or _is_id("defined?"):
			op = _peek().v
		if op == "":
			return _postfix(_primary())
		p += 1
		depth += 1
		if depth > _MAX_PARSE_DEPTH:
			depth -= 1
			return _fail("nested too deeply")
		var e: Dictionary
		match op:
			"!":
				e = {"k": "un", "op": "!", "e": _unary()}
			"not":
				e = {"k": "un", "op": "!", "e": _expr(2)}
			"-":
				e = {"k": "un", "op": "-", "e": _unary()}
			"+":
				e = _unary()
			_:
				e = {"k": "call", "recv": null, "name": "__defined", "args": [_unary()], "block": null}
		depth -= 1
		return e

	## Appends an argument; "key: value" and "key => value" pairs next to each other become one hash.
	func _add_arg(out: Array, a: Dictionary) -> void:
		if a.k == "hash" and a.has("bare") and not out.is_empty() and out[-1].k == "hash" and out[-1].has("bare"):
			out[-1].pairs.append_array(a.pairs)
		else:
			out.append(a)

	func _args(close: String) -> Array:
		var out := []
		_skip_nl()
		while err == "" and not _is_op(close):
			_add_arg(out, _argument())
			_skip_nl()
			if _is_op(","):
				p += 1
				_skip_nl()
		if err == "":
			p += 1
		return out

	func _argument() -> Dictionary:
		var block_arg := _is_op("&")
		if _is_op("*") or block_arg:
			p += 1
		# keyword argument  key: value
		var t := _peek()
		if t.t == "id" and _is_op(":", 1):
			p += 2
			var v := _expr(3)
			return {"k": "hash", "pairs": [[{"k": "lit", "v": t.v}, v]], "bare": true}
		var e := _expr(3)
		if _is_op("=>"):
			p += 1
			return {"k": "hash", "pairs": [[e, _expr(3)]], "bare": true}
		return {"k": "blockarg", "e": e} if block_arg else e

	## Arguments without parentheses: foo 1, 2 (null if the next token does not start a value).
	func _bare_args() -> Variant:
		var t := _peek()
		var starts_value: bool = t.t in ["num", "str", "sym", "gvar", "ivar", "const"] \
				or (t.t == "id" and not (t.v in _BARE_STOP)) \
				or (t.t == "op" and (t.v == "!" or t.v == "["))
		if not starts_value:
			return null
		var out := []
		_add_arg(out, _argument())
		while err == "" and _is_op(","):
			p += 1
			_skip_nl()
			_add_arg(out, _argument())
		return out

	## After obj.method without parentheses only values that cannot be misread are arguments.
	func _bare_args_after_dot() -> Variant:
		var t := _peek()
		if t.t == "num" or t.t == "str" or t.t == "sym" or t.t == "gvar":
			return _bare_args()
		return null

	## { |x| ... } or do |x| ... end; null if there is no block.
	func _block() -> Variant:
		var close := ""
		if _is_op("{"):
			close = "}"
		elif _is_id("do") and no_do == 0:
			close = "end"
		else:
			return null
		p += 1
		var params := []
		if _is_op("|"):
			p += 1
			while not _is_op("|"):
				var t := _peek()
				if t.t == "eof":
					_fail("'|' expected")
					return null
				p += 1
				if t.t == "id":
					params.append(t.v)
			p += 1
		var saved_no_do := no_do
		no_do = 0
		var body := program([close])
		no_do = saved_no_do
		if close == "}":
			_expect_op(close)
		else:
			_expect_id(close)
		return {"params": params, "body": body}

	## true if return/next/break has no value.
	func _ends_here() -> bool:
		var t := _peek()
		if t.t == "nl" or t.t == "eof":
			return true
		if t.t == "id":
			return t.v in ["if", "unless", "while", "until", "end"]
		return t.t == "op" and (t.v == "}" or t.v == ")")

	func _primary() -> Dictionary:
		var t := _peek()
		while t.t == "op" and t.v == "::":
			p += 1
			t = _peek()
		if t.t == "eof":
			return _fail("unexpected end")
		p += 1
		match t.t:
			"num":
				return {"k": "lit", "v": t.v}
			"str":
				if t.parts.size() == 1 and typeof(t.parts[0]) == TYPE_STRING:
					return {"k": "lit", "v": t.parts[0]}
				return {"k": "str", "parts": t.parts}
			"sym":
				return {"k": "lit", "v": StringName(t.v)}
			"gvar":
				return {"k": "gvar", "name": t.v}
			"ivar":
				return {"k": "ivar", "name": t.v}
			"const":
				var path := [t.v]
				while _is_op("::") and _peek(1).t == "const":
					p += 1
					path.append(_peek().v)
					p += 1
				if _is_op("("):
					p += 1
					return {"k": "call", "recv": null, "name": "::".join(PackedStringArray(path)), "args": _args(")"), "block": null}
				return {"k": "const", "path": path}
			"id":
				return _word(t.v)
			"op":
				if t.v == "(":
					var saved_no_do := no_do
					no_do = 0
					var e := program([")"])
					no_do = saved_no_do
					_expect_op(")")
					return e
				if t.v == "[":
					return {"k": "arr", "items": _args("]")}
				if t.v == "{":
					var pairs := []
					_skip_nl()
					while err == "" and not _is_op("}"):
						var a := _argument()
						if a.k == "hash":
							pairs.append_array(a.pairs)
						_skip_nl()
						if _is_op(","):
							p += 1
						_skip_nl()
					if err == "":
						p += 1
					return {"k": "hash", "pairs": pairs}
				return _fail("unexpected: %s" % t.v)
		return _fail("unexpected end")

	## An identifier: keyword, call or variable.
	func _word(w: String) -> Dictionary:
		match w:
			"true":
				return {"k": "lit", "v": true}
			"false":
				return {"k": "lit", "v": false}
			"nil":
				return _NIL_NODE
			"self":
				return {"k": "var", "name": "self"}
			"if", "unless":
				return _if_expr(w == "unless")
			"while", "until":
				no_do += 1
				var c := _expr(0)
				no_do -= 1
				if _is_id("do"):
					p += 1
				var body := program(["end"])
				_expect_id("end")
				return {"k": "while", "c": c, "body": body, "neg": w == "until"}
			"for":
				var vars := []
				while _peek().t == "id" and not _is_id("in"):
					vars.append(_peek().v)
					p += 1
					if _is_op(","):
						p += 1
				if vars.is_empty() or not _is_id("in"):
					return _fail("'in' expected")
				p += 1
				no_do += 1
				var iter := _expr(0)
				no_do -= 1
				if _is_id("do"):
					p += 1
				var body := program(["end"])
				_expect_id("end")
				return {"k": "for", "vars": vars, "iter": iter, "body": body}
			"case":
				var subject = null
				if _peek().t != "nl":
					subject = _expr(0)
				_skip_nl()
				var whens := []
				while err == "" and _is_id("when"):
					p += 1
					var conds := [_expr(3)]
					while err == "" and _is_op(","):
						p += 1
						_skip_nl()
						conds.append(_expr(3))
					if _is_id("then"):
						p += 1
					whens.append([conds, program(["when", "else", "end"])])
				var other = null
				if _is_id("else"):
					p += 1
					other = program(["end"])
				_expect_id("end")
				return {"k": "case", "subject": subject, "whens": whens, "other": other}
			"begin":
				var body := program(["end", "rescue"])
				while err == "" and _is_id("rescue"):
					# nothing can fail here: the rescue part is read and dropped
					while _peek().t != "nl" and _peek().t != "eof":
						p += 1
					program(["end", "rescue"])
				_expect_id("end")
				return body
			"return", "next", "break":
				var e = null
				if not _ends_here():
					e = _expr(0)
				return {"k": "ret", "e": e, "how": w}
			"def", "class", "module":
				return _fail("'%s' is not supported" % w)
		if _is_op("("):
			p += 1
			var args := _args(")")
			return {"k": "call", "recv": null, "name": w, "args": args, "block": _block()}
		if _is_op("[") and not _peek().sp:
			return {"k": "var", "name": w}
		var bare = _bare_args()
		if bare != null:
			return {"k": "call", "recv": null, "name": w, "args": bare, "block": _block()}
		var blk = _block()
		if blk != null:
			return {"k": "call", "recv": null, "name": w, "args": [], "block": blk}
		return {"k": "var", "name": w}

	func _if_expr(neg: bool) -> Dictionary:
		depth += 1
		if depth > _MAX_PARSE_DEPTH:
			depth -= 1
			return _fail("nested too deeply")
		var c := _expr(0)
		if _is_id("then"):
			p += 1
		var a := program(["elsif", "else", "end"])
		var b = null
		if _is_id("elsif"):
			p += 1
			b = _if_expr(false)
		else:
			if _is_id("else"):
				p += 1
				b = program(["end"])
			_expect_id("end")
		depth -= 1
		return {"k": "if", "c": c, "a": a, "b": b, "neg": neg}

	func _postfix(e: Dictionary) -> Dictionary:
		while err == "":
			if _is_op(".") or (_is_op("::") and _peek(1).t == "id"):
				p += 1
				_skip_nl()
				var t := _peek()
				if t.t == "eof":
					return _fail("unexpected end")
				p += 1
				var mname: String = t.v if (t.t == "id" or t.t == "const" or t.t == "op") else "?"
				if _is_op("="):
					# setter: obj.attr = value  -> an assign with a call as target
					e = {"k": "call", "recv": e, "name": mname, "args": [], "block": null}
				elif _is_op("("):
					p += 1
					var args := _args(")")
					e = {"k": "call", "recv": e, "name": mname, "args": args, "block": _block()}
				else:
					var bare = null
					if _peek().t != "nl" and _peek().t != "eof":
						bare = _bare_args_after_dot()
					e = {"k": "call", "recv": e, "name": mname, "args": bare if bare != null else [], "block": _block()}
				continue
			if _is_op("["):
				p += 1
				e = {"k": "index", "obj": e, "args": _args("]")}
				continue
			break
		return e


static func _parse(src: String) -> Dictionary:
	var ast = _cache.get(src)
	if ast == null:
		ast = _parse_text(src)
		if _cache.size() >= 4096:
			_cache.clear()
		_cache[src] = ast
	return ast


static func _parse_text(src: String) -> Dictionary:
	if _parse_depth > 16:
		return {"k": "error", "msg": "nested too deeply"}
	_parse_depth += 1
	var toks := []
	var err := _tokenize(src, toks)
	_parse_depth -= 1
	if err == "":
		var parser := _Parser.new(toks)
		var ast := parser.program([])
		if parser.err == "":
			return ast
		err = parser.err
	return {"k": "error", "msg": err}


# ---------------------------------------------------------------- Values

static func _missing(ctx: Context, what: String) -> void:
	if ctx != null and ctx.missing.is_valid():
		ctx.missing.call(what)


static func _is_nil(v: Variant) -> bool:
	var t := typeof(v)
	return t == TYPE_NIL or (t == TYPE_OBJECT and not is_instance_valid(v))


static func _is_obj(v: Variant) -> bool:
	return typeof(v) == TYPE_OBJECT and is_instance_valid(v) and v is Obj


static func _is_num(v: Variant) -> bool:
	return typeof(v) == TYPE_INT or typeof(v) == TYPE_FLOAT


## Float to int without an error for inf and nan.
static func _f2i(v: Variant) -> int:
	if typeof(v) == TYPE_INT:
		return v
	if typeof(v) != TYPE_FLOAT or is_nan(v) or is_inf(v):
		return 0
	return int(v)


## Ruby class of a value, for the reports.
static func _type_name(v: Variant) -> String:
	match typeof(v):
		TYPE_NIL:
			return "NilClass"
		TYPE_BOOL:
			return "TrueClass" if v else "FalseClass"
		TYPE_INT:
			return "Integer"
		TYPE_FLOAT:
			return "Float"
		TYPE_STRING:
			return "String"
		TYPE_STRING_NAME:
			return "Symbol"
		TYPE_ARRAY:
			return "Array"
		TYPE_DICTIONARY:
			return "Hash"
		TYPE_CALLABLE:
			return "Proc"
		TYPE_OBJECT:
			if _is_obj(v):
				return v.ruby_name
	return "Object"


## stack: the arrays and hashes that are being written (one that contains itself is written as "...").
static func _to_s(v: Variant, stack: Array) -> String:
	match typeof(v):
		TYPE_NIL:
			return ""
		TYPE_STRING:
			return v
		TYPE_STRING_NAME:
			return String(v)
		TYPE_BOOL:
			return "true" if v else "false"
		TYPE_INT:
			return str(v)
		TYPE_FLOAT:
			if is_nan(v):
				return "NaN"
			if is_inf(v):
				return "Infinity" if v > 0 else "-Infinity"
			var s := str(v)
			return s if (s.contains(".") or s.contains("e")) else s + ".0"
		TYPE_ARRAY, TYPE_DICTIONARY:
			if stack.size() > 16:
				return "..."
			for outer in stack:
				if is_same(outer, v):
					return "..."
			stack.append(v)
			var parts := PackedStringArray()
			var text: String
			if typeof(v) == TYPE_ARRAY:
				for x in v:
					parts.append(_to_s(x, stack))
				text = ", ".join(parts)
			else:
				for k in v:
					parts.append(_to_s(k, stack) + "=>" + _to_s(v[k], stack))
				text = "{" + ", ".join(parts) + "}"
			stack.pop_back()
			return text
		TYPE_CALLABLE:
			return "#<Proc>"
		TYPE_OBJECT:
			if not is_instance_valid(v):
				return ""
			if v is Obj:
				var f = v.methods.get("to_s")
				if typeof(f) == TYPE_CALLABLE and f.is_valid():
					var r = f.call([], Callable())
					if typeof(r) == TYPE_STRING or typeof(r) == TYPE_STRING_NAME:
						return String(r)
				return "#<%s>" % v.ruby_name
	return str(v)


## Like to_s, but waits for the "to_s" method of an Obj.
static func _to_s_wait(v: Variant) -> String:
	if _is_obj(v) and v.methods.has("to_s"):
		return to_s(await _invoke(v.methods["to_s"], [], Callable()))
	return to_s(v)


## Key of a value in a Hash: symbols and strings are the same key, 1 is "1".
static func _key(v: Variant) -> String:
	if typeof(v) == TYPE_FLOAT and not is_nan(v) and not is_inf(v) and v == floor(v) and absf(v) < 1e15:
		return str(int(v))
	return to_s(v)


## true if a value fits into a typed Array or Dictionary of the engine (builtin = TYPE_NIL: untyped).
static func _fits(builtin: int, v: Variant) -> bool:
	return builtin == TYPE_NIL or (builtin != TYPE_OBJECT and typeof(v) == builtin)


## [key under which k is stored in d]: its String form first, then k itself (a Dictionary of the
## engine may have numbers as keys); [] if it is not there.
static func _hkey(d: Dictionary, k: Variant) -> Array:
	var kt := d.get_typed_key_builtin()
	if kt == TYPE_NIL or kt == TYPE_STRING or kt == TYPE_STRING_NAME:
		var s := _key(k)
		if d.has(s):
			return [s]
	var t := typeof(k)
	if (kt == TYPE_NIL or kt == t) and (t == TYPE_INT or t == TYPE_FLOAT or t == TYPE_BOOL) and d.has(k):
		return [k]
	return []


static func _hget(d: Dictionary, k: Variant) -> Variant:
	var found := _hkey(d, k)
	return null if found.is_empty() else _clean(d[found[0]])


static func _hset(ctx: Context, d: Dictionary, k: Variant, v: Variant) -> void:
	var found := _hkey(d, k)
	var kt := d.get_typed_key_builtin()
	var key: Variant = _key(k)
	if not found.is_empty():
		key = found[0]
	elif kt != TYPE_NIL and kt != TYPE_STRING and kt != TYPE_STRING_NAME:
		key = k
	if d.is_read_only() or not (_fits(kt, key) or kt == TYPE_STRING_NAME) or not _fits(d.get_typed_value_builtin(), v):
		_missing(ctx, "Hash.[]= (read-only or typed Dictionary)")
		return
	d[key] = v


static func _pairs(d: Dictionary) -> Array:
	var out := []
	for k in d:
		out.append([k, d[k]])
	return out


## Appends to an Array of the script or the engine; false if the Array does not take the value.
static func _push(ctx: Context, arr: Array, v: Variant) -> bool:
	if arr.is_read_only() or not _fits(arr.get_typed_builtin(), v):
		_missing(ctx, "Array.push (read-only or typed Array)")
		return false
	arr.append(v)
	return true


static func _eq(a: Variant, b: Variant, depth := 0) -> bool:
	var ta := typeof(a)
	var tb := typeof(b)
	if (ta == TYPE_INT or ta == TYPE_FLOAT) and (tb == TYPE_INT or tb == TYPE_FLOAT):
		return a == b
	if ta != tb:
		return _is_nil(a) and _is_nil(b)
	match ta:
		TYPE_NIL:
			return true
		TYPE_ARRAY:
			if is_same(a, b):
				return true
			if a.size() != b.size() or depth > 16:
				return false
			for i in a.size():
				if not _eq(a[i], b[i], depth + 1):
					return false
			return true
		TYPE_DICTIONARY:
			if is_same(a, b):
				return true
			if a.size() != b.size() or depth > 16 or a.get_typed_key_builtin() != b.get_typed_key_builtin():
				return false
			for k in a:
				var kt := typeof(k)
				if kt == TYPE_ARRAY or kt == TYPE_DICTIONARY or not b.has(k) or not _eq(a[k], b[k], depth + 1):
					return false
			return true
		TYPE_OBJECT:
			if not is_instance_valid(a) or not is_instance_valid(b):
				return not is_instance_valid(a) and not is_instance_valid(b)
			return is_same(a, b)
	return a == b


## -1, 0 or 1; null if the values cannot be compared. nil counts as 0 next to a number (as in ruby.ts).
static func _cmp(l: Variant, r: Variant) -> Variant:
	if _is_nil(l) and (_is_num(r) or _is_nil(r)):
		l = 0
	if _is_nil(r) and _is_num(l):
		r = 0
	var lt := typeof(l)
	var rt := typeof(r)
	if _is_num(l) and _is_num(r):
		if (lt == TYPE_FLOAT and is_nan(l)) or (rt == TYPE_FLOAT and is_nan(r)):
			return null
		return -1 if l < r else (1 if l > r else 0)
	if lt == TYPE_STRING and rt == TYPE_STRING:
		return -1 if l < r else (1 if l > r else 0)
	if lt == TYPE_STRING_NAME and rt == TYPE_STRING_NAME:
		var sl := String(l)
		var sr := String(r)
		return -1 if sl < sr else (1 if sl > sr else 0)
	return null


static func _to_i(v: Variant) -> int:
	match typeof(v):
		TYPE_INT:
			return v
		TYPE_FLOAT:
			return _f2i(v)
		TYPE_STRING, TYPE_STRING_NAME:
			var s := String(v)
			var n := s.length()
			var i := 0
			while i < n and (_is_space(s[i]) or s[i] == "\n"):
				i += 1
			var negative := _at(s, i) == "-"
			if negative or _at(s, i) == "+":
				i += 1
			var value := 0
			var count := 0
			while i < n and count < 18 and (_is_digit(s[i]) or (s[i] == "_" and count > 0)):
				if s[i] != "_":
					value = value * 10 + s.unicode_at(i) - 48
					count += 1
				i += 1
			return -value if negative else value
	return 0


static func _make_stub(cname: String) -> Obj:
	var o = _stubs.get(cname)
	if o == null:
		o = Obj.new(cname)
		_stubs[cname] = o
	return o


## Placeholder of an unknown constant: every method is reported and gives nil.
static func _is_stub(o: Obj) -> bool:
	return is_same(_stubs.get(o.ruby_name), o)


static func _core_class(cname: String) -> Obj:
	var o = _core.get(cname)
	if o == null:
		o = Obj.new(cname)
		match cname:
			"Array":
				o.methods["new"] = func(args: Array, _block: Callable) -> Array:
					var out := []
					if args.size() > 0 and typeof(args[0]) == TYPE_ARRAY:
						out.append_array(args[0])
					elif args.size() > 0 and typeof(args[0]) == TYPE_INT:
						out.resize(clampi(args[0], 0, _MAX_RANGE))
						out.fill(args[1] if args.size() > 1 else null)
					return out
			"Hash":
				o.methods["new"] = func(_args: Array, _block: Callable) -> Dictionary:
					return {}
			"String":
				o.methods["new"] = func(args: Array, _block: Callable) -> String:
					return to_s(args[0]) if args.size() > 0 else ""
		_core[cname] = o
	return o


static func _is_core(v: Variant) -> bool:
	return _is_obj(v) and is_same(_core.get(v.ruby_name), v)


## v.is_a?(cls): checked for the Ruby core classes, true for every other class (as in ruby.ts).
static func _is_a(v: Variant, cls: Variant) -> bool:
	if not _is_core(cls):
		return not _is_nil(v)
	var t := typeof(v)
	match cls.ruby_name:
		"Object":
			return true
		"NilClass":
			return _is_nil(v)
		"TrueClass":
			return t == TYPE_BOOL and v
		"FalseClass":
			return t == TYPE_BOOL and not v
		"Integer":
			return t == TYPE_INT
		"Float":
			return t == TYPE_FLOAT
		"Numeric":
			return t == TYPE_INT or t == TYPE_FLOAT
		"String":
			return t == TYPE_STRING
		"Symbol":
			return t == TYPE_STRING_NAME
		"Array":
			return t == TYPE_ARRAY
		"Hash":
			return t == TYPE_DICTIONARY
		"Proc":
			return t == TYPE_CALLABLE
	return false


## A value of the engine as the evaluator wants it: a freed object is nil, and so are a Signal
## and a coroutine nobody waited for. GDScript cannot "await" a call that returns one of them
## (an error, or it waits for the signal), so no function here that is awaited may return such a value.
static func _clean(v: Variant) -> Variant:
	var t := typeof(v)
	if t == TYPE_SIGNAL or (t == TYPE_OBJECT and (not is_instance_valid(v) or v.is_class("GDScriptFunctionState"))):
		return null
	return v


## Calls a Callable of the engine and waits for it if it is a coroutine (or returns a Signal).
static func _call(f: Callable, argv: Array) -> Variant:
	if not f.is_valid():
		return null
	var r = f.callv(argv)
	if typeof(r) == TYPE_OBJECT and is_instance_valid(r) and r.is_class("GDScriptFunctionState"):
		r = await r.completed
	elif typeof(r) == TYPE_SIGNAL and not r.is_null():
		r = await r
	return _clean(r)


## Calls a function of the engine: Callable(args, block). Anything else stored in its place is the value.
static func _invoke(f: Variant, args: Array, block: Callable) -> Variant:
	if typeof(f) != TYPE_CALLABLE:
		return _clean(f)
	return await _call(f, [args, block])


# ------------------------------------------------------------- Operators

## l op r for every operator except && and ||. Never fails: values that do not fit give nil or false.
static func _binop(ctx: Context, op: String, l: Variant, r: Variant) -> Variant:
	match op:
		"==", "===":
			return _eq(l, r)
		"!=":
			return not _eq(l, r)
		"<", ">", "<=", ">=", "<=>":
			var c = _cmp(l, r)
			if op == "<=>":
				return 0 if c == null else c
			if c == null:
				return false
			match op:
				"<":
					return c < 0
				">":
					return c > 0
				"<=":
					return c <= 0
			return c >= 0
		"=~":
			return false
	var lt := typeof(l)
	var rt := typeof(r)
	match op:
		"&", "|", "^":
			if lt == TYPE_INT and rt == TYPE_INT:
				return (l & r) if op == "&" else ((l | r) if op == "|" else (l ^ r))
			if op == "&":
				return truthy(l) and truthy(r)
			if op == "|":
				return truthy(l) or truthy(r)
			return truthy(l) != truthy(r)
		"<<", ">>":
			if op == "<<" and lt == TYPE_ARRAY:
				_push(ctx, l, r)
				return l
			if op == "<<" and lt == TYPE_STRING:
				return l + to_s(r)
			if lt == TYPE_INT and rt == TYPE_INT:
				# GDScript shifts only numbers >= 0; a negative count shifts the other way
				var left: bool = (op == "<<") == (r >= 0)
				var bits: int = 63 if (r > 62 or r < -62) else absi(r)
				if left:
					return l * (1 << bits) if bits < 63 else 0
				return (l >> bits) if l >= 0 else -((-(l + 1)) >> bits) - 1
			if not _is_nil(l):
				_missing(ctx, "%s %s %s" % [_type_name(l), op, _type_name(r)])
			return null
		"+":
			if lt == TYPE_ARRAY:
				var out := []
				out.append_array(l)
				if rt == TYPE_ARRAY:
					out.append_array(r)
				else:
					out.append(r)
				return out
			if lt == TYPE_STRING:
				return l + to_s(r)
			if rt == TYPE_STRING and (_is_num(l) or _is_nil(l)):
				return to_s(l) + r
		"-":
			if lt == TYPE_ARRAY and rt == TYPE_ARRAY:
				var out := []
				for x in l:
					var found := false
					for y in r:
						if _eq(x, y):
							found = true
							break
					if not found:
						out.append(x)
				return out
		"*":
			if lt == TYPE_STRING and rt == TYPE_INT:
				if r <= 0 or r > 1000000 or r * l.length() > 1000000:
					return ""
				return l.repeat(r)
	# numbers; nil counts as 0 (as in ruby.ts)
	if _is_nil(l) and (_is_num(r) or _is_nil(r)):
		l = 0
		lt = TYPE_INT
	if _is_nil(r) and _is_num(l):
		r = 0
		rt = TYPE_INT
	if not _is_num(l) or not _is_num(r):
		_missing(ctx, "%s %s %s" % [_type_name(l), op, _type_name(r)])
		return null
	var ints := lt == TYPE_INT and rt == TYPE_INT
	match op:
		"+":
			return l + r
		"-":
			return l - r
		"*":
			return l * r
		"/":
			if ints:
				if r == 0:
					_missing(ctx, "ZeroDivisionError")
					return null
				if r == -1:
					return -l
				# Ruby rounds down: -7 / 2 == -4
				var q: int = l / r
				if l % r != 0 and (l < 0) != (r < 0):
					q -= 1
				return q
			if r == 0:
				return NAN if (l == 0 or is_nan(l)) else (INF if l > 0 else -INF)
			return float(l) / r
		"%":
			if ints:
				if r == 0:
					_missing(ctx, "ZeroDivisionError")
					return null
				if r == -1:
					return 0
				# the result has the sign of the divisor: -7 % 3 == 2
				var m: int = l % r
				if m != 0 and (m < 0) != (r < 0):
					m += r
				return m
			if r == 0:
				return NAN
			var fm := fmod(l, r)
			if fm != 0.0 and (fm < 0.0) != (r < 0):
				fm += r
			return fm
		"**":
			if ints and r >= 0:
				var result := 1
				var base: int = l
				var e: int = r
				while e > 0:
					if e & 1:
						result *= base
					base *= base
					e >>= 1
				return result
			return pow(l, r)
	return null


# ------------------------------------------------------------- Evaluator

## Evaluates a node; null without doing anything while a return/break/error is pending.
static func _eval(st: _State, n: Dictionary) -> Variant:
	if st.sig != _GO:
		return null
	st.depth += 1
	if st.depth > _MAX_EVAL_DEPTH:
		st.depth -= 1
		_missing(st.ctx, "Script nested too deeply")
		st.sig = _ERROR
		return null
	var v = await _eval_node(st, n)
	st.depth -= 1
	return v


static func _eval_list(st: _State, nodes: Array) -> Array:
	var out := []
	for node: Dictionary in nodes:
		out.append(await _eval(st, node))
		if st.sig != _GO:
			break
	return out


static func _eval_node(st: _State, n: Dictionary) -> Variant:
	var ctx := st.ctx
	match n.k:
		"lit":
			return n.v
		"str":
			var s := ""
			for part in n.parts:
				if typeof(part) == TYPE_STRING:
					s += part
				else:
					var v = await _eval(st, part)
					if st.sig != _GO:
						return null
					s += await _to_s_wait(v)
			return s
		"var":
			if n.name == "self":
				return _clean(ctx.self_obj)
			if ctx.locals.has(n.name):
				return _clean(ctx.locals[n.name])
			return await _call_fn(st, n.name, [], Callable())
		"gvar":
			return _clean(ctx.globals.get(n.name))
		"ivar":
			var me = ctx.self_obj
			if not _is_obj(me):
				return null
			if me.data.has(n.name):
				return _clean(me.data[n.name])
			# @name falls back to the attribute "name"
			var plain: String = n.name.trim_prefix("@").trim_prefix("@")
			if me.data.has(plain):
				return _clean(me.data[plain])
			if me.methods.has(plain):
				return await _invoke(me.methods[plain], [], Callable())
			return null
		"const":
			return await _eval_const(st, n.path)
		"call":
			var cname: String = n.name
			if n.recv == null and cname == "__defined":
				if _defined(ctx, n.args[0]):
					return true
				return null
			var recv = null
			if n.recv != null:
				recv = await _eval(st, n.recv)
				if st.sig != _GO:
					return null
			var args := []
			var block := Callable()
			for a: Dictionary in n.args:
				var is_block: bool = a.k == "blockarg"
				var v = await _eval(st, a.e if is_block else a)
				if st.sig != _GO:
					return null
				if is_block:
					block = _to_block(st, v)
				else:
					args.append(v)
			if n.block != null:
				block = _make_block(st, n.block)
			var result
			if n.recv == null:
				result = await _call_fn(st, cname, args, block)
			else:
				result = await _call_method(st, recv, cname, args, block)
			if st.sig == _BREAK and block.is_valid():
				# break in the block ends the call
				st.sig = _GO
				return st.sig_value
			return result
		"index":
			var o = await _eval(st, n.obj)
			if st.sig != _GO:
				return null
			var args: Array = await _eval_list(st, n.args)
			if st.sig != _GO:
				return null
			return await _index_get(st, o, args)
		"un":
			var v = await _eval(st, n.e)
			if st.sig != _GO:
				return null
			if n.op == "!":
				return not truthy(v)
			if _is_num(v):
				return -v
			if _is_nil(v):
				return 0
			_missing(ctx, "-%s" % _type_name(v))
			return null
		"bin":
			var l = await _eval(st, n.l)
			if st.sig != _GO:
				return null
			if n.op == "&&" or n.op == "and":
				return await _eval(st, n.r) if truthy(l) else l
			if n.op == "||" or n.op == "or":
				return l if truthy(l) else await _eval(st, n.r)
			var r = await _eval(st, n.r)
			if st.sig != _GO:
				return null
			return _binop(ctx, n.op, l, r)
		"tern":
			var c = await _eval(st, n.c)
			if st.sig != _GO:
				return null
			return await _eval(st, n.a if truthy(c) else n.b)
		"if":
			var c = await _eval(st, n.c)
			if st.sig != _GO:
				return null
			if truthy(c) != n.neg:
				return await _eval(st, n.a)
			return await _eval(st, n.b) if n.b != null else null
		"while":
			var guard := 0
			var frame := Engine.get_process_frames()
			while st.sig == _GO:
				var c = await _eval(st, n.c)
				if st.sig != _GO or truthy(c) == n.neg:
					break
				await _eval(st, n.body)
				if st.sig == _NEXT:
					st.sig = _GO
				# a loop that waits (pbWait ...) may run as long as it likes
				if Engine.get_process_frames() != frame:
					frame = Engine.get_process_frames()
					guard = 0
				guard += 1
				if guard >= _LOOP_GUARD:
					_missing(ctx, "while: stopped after %d rounds" % _LOOP_GUARD)
					break
			return _end_loop(st, null)
		"for":
			var it = await _eval(st, n.iter)
			if st.sig != _GO:
				return null
			var items: Array = it if typeof(it) == TYPE_ARRAY else (_pairs(it) if typeof(it) == TYPE_DICTIONARY else [])
			var vars: Array = n.vars
			for i in items.size():
				if i >= items.size():
					break
				var x = items[i]
				if vars.size() == 1:
					ctx.locals[vars[0]] = x
				else:
					for k in vars.size():
						ctx.locals[vars[k]] = x[k] if (typeof(x) == TYPE_ARRAY and k < x.size()) else null
				await _eval(st, n.body)
				if st.sig == _NEXT:
					st.sig = _GO
				if st.sig != _GO:
					break
			return _end_loop(st, it)
		"case":
			var subject = null
			if n.subject != null:
				subject = await _eval(st, n.subject)
			for w: Array in n.whens:
				for cond: Dictionary in w[0]:
					var c = await _eval(st, cond)
					if st.sig != _GO:
						return null
					var hit: bool
					if n.subject == null:
						hit = truthy(c)
					elif cond.k == "range" and typeof(c) == TYPE_ARRAY:
						hit = false
						for x in c:
							if _eq(x, subject):
								hit = true
								break
					elif _is_core(c):
						hit = _is_a(subject, c)
					else:
						hit = _eq(c, subject)
					if hit:
						return await _eval(st, w[1])
			return await _eval(st, n.other) if n.other != null else null
		"seq":
			var v = null
			for s: Dictionary in n.list:
				v = await _eval(st, s)
				if st.sig != _GO:
					return null
			return v
		"arr":
			var out: Array = await _eval_list(st, n.items)
			if st.sig != _GO:
				return null
			return out
		"hash":
			var h := {}
			for pair: Array in n.pairs:
				var k = await _eval(st, pair[0])
				var v = await _eval(st, pair[1])
				if st.sig != _GO:
					return null
				h[_key(k)] = v
			return h
		"range":
			var a = await _eval(st, n.a)
			var b = await _eval(st, n.b)
			if st.sig != _GO:
				return null
			var out := []
			if (_is_num(a) or _is_nil(a)) and (_is_num(b) or _is_nil(b)):
				var from := _f2i(a)
				var to := _f2i(b) - (1 if n.excl else 0)
				if float(to) - float(from) >= _MAX_RANGE:
					_missing(ctx, "Range with more than %d elements" % _MAX_RANGE)
					to = from + _MAX_RANGE - 1
				for i in range(from, to + 1):
					out.append(i)
			return out
		"ret":
			var v = null
			if n.e != null:
				v = await _eval(st, n.e)
				if st.sig != _GO:
					return null
			st.sig_value = v
			st.sig = _BREAK if n.how == "break" else (_NEXT if n.how == "next" else _RETURN)
			return null
		"assign":
			return await _assign(st, n)
		"blockarg":
			return await _eval(st, n.e)
	return null


## After a loop: break is done here and gives the value of the loop.
static func _end_loop(st: _State, value: Variant) -> Variant:
	if st.sig == _BREAK:
		st.sig = _GO
		return st.sig_value
	return value if st.sig == _GO else null


static func _eval_const(st: _State, path: Array) -> Variant:
	var ctx := st.ctx
	var v: Variant
	if ctx.consts.has(path[0]):
		v = ctx.consts[path[0]]
	elif path[0] in _CORE_CLASSES:
		v = _core_class(path[0])
	else:
		var full := "::".join(PackedStringArray(path))
		_missing(ctx, full)
		return _make_stub(full)
	for i in range(1, path.size()):
		var part: String = path[i]
		if _is_obj(v):
			if v.data.has(part):
				v = v.data[part]
			elif v.methods.has(part):
				v = await _invoke(v.methods[part], [], Callable())
			elif v.silent:
				return null
			else:
				var full := "::".join(PackedStringArray(path.slice(0, i + 1)))
				_missing(ctx, full)
				return _make_stub(full)
		elif typeof(v) == TYPE_DICTIONARY:
			v = _hget(v, part)
		else:
			return null
	return _clean(v)


## defined?(x): true if x is a known variable, function, global or constant.
static func _defined(ctx: Context, e: Dictionary) -> bool:
	match e.k:
		"var", "call":
			if e.k == "call" and e.recv != null:
				return true
			if e.name == "self" or ctx.locals.has(e.name) or ctx.fns.has(e.name):
				return true
			var me = ctx.self_obj
			if _is_obj(me) and (me.methods.has(e.name) or me.data.has(e.name)):
				return true
			return e.name in ["rand", "p", "print", "puts", "raise", "_INTL", "_I", "sprintf", "format", "loop", "proc", "lambda"]
		"gvar":
			return ctx.globals.has(e.name)
		"ivar":
			return _is_obj(ctx.self_obj) and ctx.self_obj.data.has(e.name)
		"const":
			return ctx.consts.has(e.path[0]) or e.path[0] in _CORE_CLASSES
	return true


static func _assign(st: _State, n: Dictionary) -> Variant:
	var ctx := st.ctx
	var target: Dictionary = n.target
	var op: String = n.op
	var value
	if op == "=":
		value = await _eval(st, n.value)
	else:
		# a local variable that does not exist yet is nil ("x ||= 5", "x += 1")
		var cur = null
		if target.k != "var" or ctx.locals.has(target.name):
			cur = await _eval(st, target)
			if st.sig != _GO:
				return null
		if op == "||=":
			if truthy(cur):
				return cur
			value = await _eval(st, n.value)
		elif op == "&&=":
			if not truthy(cur):
				return cur
			value = await _eval(st, n.value)
		else:
			var r = await _eval(st, n.value)
			if st.sig != _GO:
				return null
			value = _binop(ctx, op.left(-1), cur, r)
	if st.sig != _GO:
		return null
	match target.k:
		"var":
			ctx.locals[target.name] = value
		"gvar":
			ctx.globals[target.name] = value
		"ivar":
			if _is_obj(ctx.self_obj):
				ctx.self_obj.data[target.name] = value
		"index":
			var o = await _eval(st, target.obj)
			if st.sig != _GO:
				return null
			var args: Array = await _eval_list(st, target.args)
			if st.sig != _GO:
				return null
			await _index_set(st, o, args, value)
		"call":
			if target.recv == null:
				ctx.locals[target.name] = value
			else:
				var recv = await _eval(st, target.recv)
				if st.sig != _GO:
					return null
				await _attr_set(st, recv, target.name, value)
	return value


## recv.name = value
static func _attr_set(st: _State, recv: Variant, aname: String, value: Variant) -> void:
	if _is_nil(recv):
		return
	if _is_obj(recv):
		var o: Obj = recv
		if o.methods.has(aname + "="):
			await _invoke(o.methods[aname + "="], [value], Callable())
		elif _is_stub(o):
			_missing(st.ctx, "%s.%s=" % [o.ruby_name, aname])
		else:
			o.data[aname] = value
	elif typeof(recv) == TYPE_DICTIONARY:
		_hset(st.ctx, recv, aname, value)
	else:
		_missing(st.ctx, "%s.%s=" % [_type_name(recv), aname])


## o[args]
static func _index_get(st: _State, o: Variant, args: Array) -> Variant:
	if _is_nil(o):
		return null
	var t := typeof(o)
	if t == TYPE_OBJECT:
		if o is Obj:
			if o.methods.has("[]"):
				return await _invoke(o.methods["[]"], args, Callable())
			if not o.silent:
				_missing(st.ctx, o.ruby_name + ".[]")
		return null
	if t >= TYPE_PACKED_BYTE_ARRAY and t < TYPE_MAX:
		o = type_convert(o, TYPE_ARRAY)
		t = TYPE_ARRAY
	var a0 = args[0] if args.size() > 0 else null
	if t == TYPE_DICTIONARY:
		return _hget(o, a0)
	if t != TYPE_ARRAY and t != TYPE_STRING:
		return null
	var size: int = o.size() if t == TYPE_ARRAY else o.length()
	if typeof(a0) == TYPE_ARRAY:
		# a range: the elements at these positions
		if t == TYPE_STRING:
			var s := ""
			for i in a0:
				if typeof(i) == TYPE_INT and i >= -size and i < size:
					s += o[i]
			return s
		var out := []
		for i in a0:
			if typeof(i) == TYPE_INT and i >= -size and i < size:
				out.append(o[i])
		return out
	if typeof(a0) == TYPE_FLOAT:
		a0 = _f2i(a0)
	if typeof(a0) != TYPE_INT:
		return null
	var i: int = a0 + size if a0 < 0 else a0
	if args.size() > 1:
		# o[start, length]
		var count: int = _f2i(args[1]) if _is_num(args[1]) else 0
		if i < 0 or i > size or count < 0:
			return null
		count = mini(count, size - i)
		return o.slice(i, i + count) if t == TYPE_ARRAY else o.substr(i, count)
	if i < 0 or i >= size:
		return null
	return _clean(o[i])


## o[args] = value
static func _index_set(st: _State, o: Variant, args: Array, value: Variant) -> void:
	if _is_nil(o):
		return
	var t := typeof(o)
	var a0 = args[0] if args.size() > 0 else null
	if t == TYPE_OBJECT:
		if o is Obj:
			if o.methods.has("[]="):
				await _invoke(o.methods["[]="], args + [value], Callable())
			elif not o.silent:
				_missing(st.ctx, o.ruby_name + ".[]=")
	elif t == TYPE_DICTIONARY:
		_hset(st.ctx, o, a0, value)
	elif t == TYPE_ARRAY:
		if typeof(a0) == TYPE_FLOAT:
			a0 = _f2i(a0)
		if typeof(a0) != TYPE_INT:
			return
		var i: int = a0 + o.size() if a0 < 0 else a0
		if i < 0 or i >= o.size() + _MAX_RANGE or o.is_read_only() or not _fits(o.get_typed_builtin(), value):
			_missing(st.ctx, "Array.[]= (index %d, read-only or typed Array)" % a0)
			return
		if i >= o.size():
			o.resize(i + 1)
		o[i] = value
	else:
		_missing(st.ctx, _type_name(o) + ".[]=")


# ---------------------------------------------------------------- Blocks

## Start of the script or of one of its blocks. A block that the engine calls after the script
## has ended (a stored proc) starts afresh; false if its Context does not exist any more.
static func _enter(st: _State) -> bool:
	if st.active == 0:
		st.ctx = st.owner.get_ref()
		if st.ctx == null:
			return false
		st.sig = _GO
		st.depth = 0
	st.active += 1
	return true


static func _leave(st: _State) -> void:
	st.active -= 1
	if st.active <= 0:
		st.active = 0
		st.ctx = null
		st.sig_value = null  # may be a proc of this script, which holds the state


static func _make_block(st: _State, blk: Dictionary) -> Callable:
	return func(args: Variant = null) -> Variant:
		return await _run_block(st, blk, args)


## &value as block: a proc, or a symbol (&:name calls that method on the element).
static func _to_block(st: _State, v: Variant) -> Callable:
	if typeof(v) == TYPE_CALLABLE:
		return v
	if typeof(v) == TYPE_STRING_NAME:
		var mname := String(v)
		return func(args: Variant = null) -> Variant:
			if not _enter(st):
				return null
			var recv = args[0] if (typeof(args) == TYPE_ARRAY and args.size() > 0) else null
			var r = await _call_method(st, recv, mname, [], Callable())
			_leave(st)
			return r
	return Callable()


static func _run_block(st: _State, blk: Dictionary, args: Variant) -> Variant:
	var outside := st.active == 0
	if not _enter(st):
		return null
	if st.sig != _GO:
		_leave(st)
		return null
	var ctx := st.ctx
	var params: Array = blk.params
	var values: Array = args if typeof(args) == TYPE_ARRAY else ([] if args == null else [args])
	if params.size() > 1 and values.size() == 1 and typeof(values[0]) == TYPE_ARRAY:
		values = values[0]  # { |a, b| } called with one array
	var saved := {}
	for i in params.size():
		if ctx.locals.has(params[i]):
			saved[params[i]] = ctx.locals[params[i]]
		ctx.locals[params[i]] = values[i] if i < values.size() else null
	var v = await _eval(st, blk.body)
	for param: String in params:
		if saved.has(param):
			ctx.locals[param] = saved[param]
		else:
			ctx.locals.erase(param)
	var sig_value = st.sig_value
	_leave(st)
	if st.sig == _NEXT or st.sig == _RETURN:
		# next (and return, as in ruby.ts) leave the block with a value
		st.sig = _GO
		return sig_value
	if st.sig != _GO:
		# break or error: the caller deals with it
		if outside:
			st.sig = _GO
		return null
	return v


# ----------------------------------------------------------------- Calls

## name(args) without a receiver.
static func _call_fn(st: _State, fname: String, args: Array, block: Callable) -> Variant:
	var ctx := st.ctx
	if ctx.fns.has(fname):
		return await _invoke(ctx.fns[fname], args, block)
	var me = ctx.self_obj
	if _is_obj(me):
		if me.methods.has(fname):
			return await _invoke(me.methods[fname], args, block)
		if me.data.has(fname):
			return _clean(me.data[fname])
	var a0 = args[0] if args.size() > 0 else null
	match fname:
		"rand":
			if args.is_empty():
				return randf()
			if typeof(a0) == TYPE_INT:
				return randi_range(0, absi(a0) - 1) if a0 != 0 else 0
			if typeof(a0) == TYPE_FLOAT:
				return randf() * a0
			if typeof(a0) == TYPE_ARRAY:
				# a range
				if a0.is_empty():
					return null
				return _clean(a0[randi() % a0.size()])
			return 0
		"p", "print", "puts":
			var parts := PackedStringArray()
			for a in args:
				parts.append(to_s(a))
			print("[Ruby] ", " ".join(parts))
			return null
		"raise":
			# stops the script; the game goes on
			var message = args[1] if (args.size() > 1 and _is_obj(a0)) else a0
			_missing(ctx, "raise: " + (to_s(message) if message != null else "unhandled exception"))
			st.sig = _ERROR
			return null
		"_INTL", "_I", "sprintf", "format":
			return format_intl(args)
		"loop":
			if block.is_valid():
				var guard := 0
				var frame := Engine.get_process_frames()
				while st.sig == _GO:
					await _call(block, [[]])
					if Engine.get_process_frames() != frame:
						frame = Engine.get_process_frames()
						guard = 0
					guard += 1
					if guard >= _LOOP_GUARD:
						_missing(ctx, "loop: stopped after %d rounds" % _LOOP_GUARD)
						break
			return null
		"proc", "lambda":
			if block.is_valid():
				return block
			return null
	_missing(ctx, fname)
	return null


## recv.name(args)
static func _call_method(st: _State, recv: Variant, mname: String, args: Array, block: Callable) -> Variant:
	if _is_nil(recv):
		match mname:
			"nil?":
				return true
			"to_i":
				return 0
			"to_s":
				return ""
			"is_a?", "kind_of?":
				return args.size() > 0 and _is_core(args[0]) and _is_a(null, args[0])
		return null
	var t := typeof(recv)
	if t == TYPE_OBJECT:
		if recv is Obj:
			return await _call_obj(st, recv, mname, args, block)
	elif t == TYPE_DICTIONARY:
		# hash.name reads the entry "name" (as in ruby.ts)
		var found := _hkey(recv, mname)
		if not found.is_empty():
			return _clean(recv[found[0]])
		if mname.length() > 1 and mname.ends_with("=") and _is_alpha(mname[0]):
			var v = args[0] if args.size() > 0 else null
			_hset(st.ctx, recv, mname.left(-1), v)
			return v
	elif t >= TYPE_PACKED_BYTE_ARRAY and t < TYPE_MAX:
		recv = type_convert(recv, TYPE_ARRAY)
	return await _builtin(st, recv, mname, args, block)


## A method of an engine object: its methods, its data, a setter, then what every object can do.
static func _call_obj(st: _State, o: Obj, mname: String, args: Array, block: Callable) -> Variant:
	if o.methods.has(mname):
		return await _invoke(o.methods[mname], args, block)
	if o.data.has(mname) and args.is_empty():
		return _clean(o.data[mname])
	if _is_stub(o):
		_missing(st.ctx, "%s.%s" % [o.ruby_name, mname])
		return null
	var a0 = args[0] if args.size() > 0 else null
	if mname.length() > 1 and mname.ends_with("=") and _is_alpha(mname[0]):
		o.data[mname.left(-1)] = a0
		return a0
	match mname:
		"nil?":
			return false
		"is_a?", "kind_of?", "instance_of?":
			return not _is_core(a0) or a0.ruby_name == "Object" or is_same(a0, o)
		"to_s", "inspect":
			return to_s(o)
		"respond_to?":
			var wanted := to_s(a0)
			return o.methods.has(wanted) or o.data.has(wanted)
		"freeze", "dup", "clone":
			return o
		"==", "equal?", "eql?":
			return is_same(o, a0)
		"!=":
			return not is_same(o, a0)
	if o.data.has(mname):
		return _clean(o.data[mname])
	if not o.silent:
		_missing(st.ctx, "%s.%s" % [o.ruby_name, mname])
	return null


## Calls the block for every element (with the index as second argument if wanted) and returns
## the results. Stops when a break or an error is pending.
static func _collect(st: _State, items: Array, block: Callable, with_index := false) -> Array:
	var out := []
	for i in items.size():
		if i >= items.size() or st.sig != _GO:
			break
		out.append(await _call(block, [[items[i], i] if with_index else [items[i]]]))
	return out


## The built-in methods of numbers, strings, symbols, arrays, hashes and procs.
static func _builtin(st: _State, recv: Variant, mname: String, args: Array, block: Callable) -> Variant:
	var ctx := st.ctx
	var t := typeof(recv)
	var a0 = args[0] if args.size() > 0 else null
	var a1 = args[1] if args.size() > 1 else null
	var has_block := block.is_valid()
	var is_number := t == TYPE_INT or t == TYPE_FLOAT
	var is_arr := t == TYPE_ARRAY
	var is_hash := t == TYPE_DICTIONARY
	# elements for the methods with a block: of an array, or the [key, value] pairs of a hash
	var items: Array = recv if is_arr else (_pairs(recv) if is_hash else [])
	var enumerable := is_arr or is_hash
	match mname:
		"nil?":
			return false
		"to_i":
			return _to_i(recv)
		"to_f":
			if t == TYPE_STRING:
				return recv.to_float()
			return float(recv) if is_number else 0.0
		"to_s":
			return to_s(recv)
		"to_sym":
			return StringName(to_s(recv))
		"to_a":
			if enumerable:
				return items
		"abs":
			if is_number:
				return abs(recv)
		"floor":
			if is_number:
				return _f2i(floor(recv))
		"ceil":
			if is_number:
				return _f2i(ceil(recv))
		"round":
			if is_number:
				if t == TYPE_FLOAT and typeof(a0) == TYPE_INT and a0 > 0:
					var factor := pow(10.0, mini(a0, 15))
					return round(recv * factor) / factor
				return _f2i(round(recv))
		"zero?":
			return is_number and recv == 0
		"even?":
			if t == TYPE_INT:
				return recv % 2 == 0
		"odd?":
			if t == TYPE_INT:
				return recv % 2 != 0
		"between?":
			var low = _cmp(recv, a0)
			var high = _cmp(recv, a1)
			return low != null and high != null and low >= 0 and high <= 0
		"clamp":
			if is_number and _is_num(a0) and _is_num(a1):
				return min(max(recv, a0), a1)
		"length", "size", "count":
			if mname == "count" and is_arr and has_block:
				var results: Array = await _collect(st, items, block)
				return results.filter(truthy).size()
			if mname == "count" and is_arr and args.size() > 0:
				return items.filter(func(x: Variant) -> bool: return _eq(x, a0)).size()
			if enumerable:
				return recv.size()
			if t == TYPE_STRING or t == TYPE_STRING_NAME:
				return String(recv).length()
			return 0
		"empty?":
			if enumerable:
				return recv.is_empty()
			return recv == "" if t == TYPE_STRING else true
		"include?":
			if is_arr:
				for x in items:
					if _eq(x, a0):
						return true
				return false
			if is_hash:
				return not _hkey(recv, a0).is_empty()
			return a0 != null and to_s(recv).contains(to_s(a0))
		"upcase", "downcase":
			var text := to_s(recv).to_upper() if mname == "upcase" else to_s(recv).to_lower()
			if t == TYPE_STRING_NAME:
				return StringName(text)
			return text
		"first", "last":
			if is_arr:
				if typeof(a0) == TYPE_INT:
					var count: int = clampi(a0, 0, items.size())
					return items.slice(0, count) if mname == "first" else items.slice(items.size() - count)
				if items.is_empty():
					return null
				return _clean(items[0] if mname == "first" else items[-1])
			if t == TYPE_STRING and recv != "":
				return recv.left(1) if mname == "first" else recv.right(1)
			return null
		"each", "each_with_index", "each_pair":
			if enumerable:
				if has_block:
					await _collect(st, items, block, mname == "each_with_index")
				return recv
		"each_value", "each_key":
			if is_hash:
				if has_block:
					await _collect(st, recv.values() if mname == "each_value" else recv.keys(), block)
				return recv
		"map", "collect":
			if enumerable:
				return await _collect(st, items, block) if has_block else items.duplicate()
		"select", "find_all", "filter", "reject":
			if enumerable:
				var results: Array = await _collect(st, items, block) if has_block else []
				var keep := []
				for i in results.size():
					if truthy(results[i]) != (mname == "reject"):
						keep.append(items[i])
				if is_hash:
					var h := {}
					for pair: Array in keep:
						h[pair[0]] = pair[1]
					return h
				return keep
		"find", "detect", "any?", "all?", "none?":
			if enumerable:
				var is_find := mname == "find" or mname == "detect"
				if is_find and not has_block:
					return null
				for i in items.size():
					if i >= items.size():
						break
					# without a block the element itself is tested
					var r = items[i]
					if has_block:
						r = await _call(block, [[items[i]]])
						if st.sig != _GO:
							return null
					if truthy(r) and mname != "all?":
						# found: find gives the element, any? true, none? false
						return _clean(items[i]) if is_find else mname == "any?"
					if not truthy(r) and mname == "all?":
						return false
				if is_find:
					return null
				return mname != "any?"
		"index", "find_index", "rindex":
			if is_arr:
				# position of the first (rindex: last) element that is equal or for which the block is true
				var size := items.size()
				for n in size:
					var i := size - 1 - n if mname == "rindex" else n
					if i >= items.size():
						continue
					var hit: bool
					if args.size() > 0:
						hit = _eq(items[i], a0)
					elif has_block:
						hit = truthy(await _call(block, [[items[i]]]))
						if st.sig != _GO:
							return null
					else:
						return null
					if hit:
						return i
				return null
			if t == TYPE_STRING and mname != "find_index":
				var needle := to_s(a0)
				if needle == "":
					return null
				var at: int = recv.rfind(needle) if mname == "rindex" else recv.find(needle)
				if at < 0:
					return null
				return at
		"sum":
			if is_arr:
				var total = a0 if args.size() > 0 else 0
				var values: Array = await _collect(st, items, block) if has_block else items
				if st.sig != _GO:
					return null
				for x in values:
					total = _binop(ctx, "+", total, x)
				return total
		"max", "min":
			if is_arr:
				var best = null
				var first := true
				for x in items:
					var c = null if first else _cmp(x, best)
					if first or (c != null and ((c > 0) if mname == "max" else (c < 0))):
						best = x
						first = false
				return _clean(best)
		"push", "<<", "append":
			if is_arr:
				for x in args:
					_push(ctx, recv, x)
				return recv
		"compact":
			if is_arr:
				return items.filter(func(x: Variant) -> bool: return not _is_nil(x))
		"compact!":
			if is_arr:
				var kept: Array = items.filter(func(x: Variant) -> bool: return not _is_nil(x))
				if kept.size() == items.size():
					return null
				if recv.is_read_only():
					_missing(ctx, "Array.compact! (read-only Array)")
					return null
				recv.assign(kept)
				return recv
		"keys", "values":
			if is_hash:
				return recv.keys() if mname == "keys" else recv.values()
		"key?", "has_key?":
			if is_hash:
				return not _hkey(recv, a0).is_empty()
		"merge", "merge!":
			if is_hash:
				var target: Dictionary = recv if mname == "merge!" else recv.duplicate()
				if typeof(a0) == TYPE_DICTIONARY:
					for k in a0:
						_hset(ctx, target, k, a0[k])
				return target
		"is_a?", "kind_of?", "instance_of?":
			return _is_a(recv, a0)
		"times":
			if is_number:
				if has_block:
					for i in clampi(_f2i(recv), 0, _MAX_RANGE):
						await _call(block, [[i]])
						if st.sig != _GO:
							break
				return recv
		"upto", "downto":
			if is_number and _is_num(a0):
				if has_block:
					var step := 1 if mname == "upto" else -1
					var first := _f2i(recv)
					var rounds: int = clampi((_f2i(a0) - first) * step + 1, 0, _MAX_RANGE)
					for i in rounds:
						await _call(block, [[first + i * step]])
						if st.sig != _GO:
							break
				return recv
		"sample":
			if is_arr:
				return _clean(items[randi() % items.size()]) if not items.is_empty() else null
		"id":
			return recv
		"freeze":
			return recv
		"dup", "clone":
			return recv.duplicate() if enumerable else recv
		"call", "yield":
			if t == TYPE_CALLABLE:
				return await _call(recv, [args])
	_missing(ctx, "%s.%s" % [_type_name(recv), mname])
	return null
