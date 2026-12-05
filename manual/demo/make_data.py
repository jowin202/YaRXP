#!/usr/bin/env python3
"""
Creates the data of the Greenvale demo project as JSON (converted to .rxdata by demo_tool).
All names, texts, maps and scripts are made up for the YaRXP manual.

usage: make_data.py <templates.json> <project dir> <json out dir> [--other]
  --other: the "other game" for the map import example: a different tileset arrangement
"""
import base64, copy, json, os, random, sys, zlib
from PIL import Image, ImageEnhance

TPL = json.load(open(sys.argv[1]))
PROJECT = sys.argv[2]
OUT = sys.argv[3]
OTHER = '--other' in sys.argv
os.makedirs(OUT, exist_ok=True)
LAYOUT = json.load(open(os.path.join(PROJECT, 'tiles.json')))
TILES = LAYOUT['tiles']
ROWS = LAYOUT['rows']


def tpl(_name, **kw):
    o = copy.deepcopy(TPL[_name])
    for k, v in kw.items():
        o['@' + k] = v
    return o


def audio(name='', volume=100, pitch=100):
    return {'@name': name, '@pitch': pitch, '@volume': volume, 'RXClass': 'RPG::AudioFile'}


def write(name, data):
    json.dump(data, open(os.path.join(OUT, name + '.json'), 'w'), indent=1, ensure_ascii=False)


def tid(name):
    return TILES[name]['id']


WATER, PATH, HEDGE = 48, 96, 144  # autotile groups 1..3 (shape fixed by demo_tool)

# the other game uses a shuffled tileset (same graphics, other positions, other colours)
PERM = None
if OTHER:
    ids = list(range(385, 384 + 8 * ROWS))
    shuffled = ids[:]
    random.Random(3).shuffle(shuffled)
    PERM = dict(zip(ids, shuffled))


def remap(i):
    return PERM.get(i, i) if PERM else i


# ---------------------------------------------------------------------------
# maps
# ---------------------------------------------------------------------------
class Map:
    def __init__(self, w, h, ground='grass'):
        self.w, self.h = w, h
        self.L = [[[0] * w for _ in range(h)] for _ in range(3)]
        self.events = {}
        self.rnd = random.Random(w * 100 + h)
        for y in range(h):
            for x in range(w):
                self.L[0][y][x] = tid(ground) if self.rnd.random() > 0.12 or ground != 'grass' else tid('grass2')

    def inside(self, x, y):
        return 0 <= x < self.w and 0 <= y < self.h

    def set(self, layer, x, y, v):
        if self.inside(x, y):
            self.L[layer][y][x] = v if isinstance(v, int) else tid(v)

    def get(self, layer, x, y):
        return self.L[layer][y][x] if self.inside(x, y) else -1

    def rect(self, layer, x0, y0, x1, y1, v):
        for y in range(y0, y1 + 1):
            for x in range(x0, x1 + 1):
                self.set(layer, x, y, v)

    def free(self, x, y, w=1, h=1):
        return all(self.inside(xx, yy) and self.L[1][yy][xx] == 0 and self.L[2][yy][xx] == 0
                   and self.L[0][yy][xx] in (tid('grass'), tid('grass2'), tid('tallgrass'))
                   for yy in range(y, y + h) for xx in range(x, x + w))

    def big(self, prefix, x, y, w, h, layer=1):
        for dy in range(h):
            for dx in range(w):
                self.set(layer, x + dx, y + dy, '%s_%d_%d' % (prefix, dx, dy))

    def tree(self, x, y, pine=False):
        self.big('pine' if pine else 'tree', x, y, 2, 2)

    def forest(self, x0, y0, x1, y1, pine_ratio=0.4, gap=0.0):
        for y in range(y0, y1, 2):
            for x in range(x0 + (y // 2) % 2 * 0, x1, 2):
                if self.rnd.random() < gap:
                    continue
                if self.free(x, y, 2, 2):
                    self.tree(x, y, self.rnd.random() < pine_ratio)

    def scatter(self, names, n, box=None, layer=1):
        x0, y0, x1, y1 = box or (0, 0, self.w - 1, self.h - 1)
        for _ in range(n * 4):
            if n <= 0:
                break
            x, y = self.rnd.randint(x0, x1), self.rnd.randint(y0, y1)
            if self.free(x, y) and self.L[0][y][x] != tid('tallgrass'):
                self.set(layer, x, y, self.rnd.choice(names))
                n -= 1

    def house(self, x, y, color):
        self.big('house_' + color, x, y, 4, 4)

    def lamp(self, x, y):
        self.set(2, x, y, 'lamp_top')
        self.set(1, x, y + 1, 'lamp_bottom')

    def fence_h(self, x0, x1, y):
        self.set(1, x0, y, 'fence_l')
        for x in range(x0 + 1, x1):
            self.set(1, x, y, 'fence_m')
        self.set(1, x1, y, 'fence_r')

    def fence_v(self, x, y0, y1):
        for y in range(y0, y1 + 1):
            self.set(1, x, y, 'fence_v')

    def event(self, eid, name, x, y, pages):
        ev = tpl('event', id=eid, name=name, x=x, y=y)
        page_t = ev['@pages'][0]
        ev['@pages'] = []
        for p in pages:
            page = copy.deepcopy(page_t)
            g = page['@graphic']
            if 'char' in p:
                g['@character_name'] = p['char']
                g['@direction'] = p.get('dir', 2)
            if 'tile' in p:
                g['@tile_id'] = remap(tid(p['tile']))
            c = page['@condition']
            if 'switch' in p:
                c['@switch1_valid'] = True
                c['@switch1_id'] = p['switch']
            if 'self' in p:
                c['@self_switch_valid'] = True
                c['@self_switch_ch'] = p['self']
            if 'variable' in p:
                c['@variable_valid'] = True
                c['@variable_id'], c['@variable_value'] = p['variable']
            page['@trigger'] = p.get('trigger', 0)
            page['@move_type'] = p.get('move', 0)
            page['@step_anime'] = p.get('step_anime', False)
            page['@direction_fix'] = p.get('direction_fix', False)
            page['@through'] = p.get('through', False)
            page['@script'] = p.get('script', '')
            del page['@list']
            ev['@pages'].append(page)
        self.events[str(eid)] = ev

    def to_json(self, tileset_id=1, bgm='', encounters=(), encounter_step=30):
        m = copy.deepcopy(TPL['map'])
        values = []
        for layer in self.L:
            for row in layer:
                values += [remap(v) for v in row]
        m['@data'].update({'x': self.w, 'y': self.h, 'z': 3, 'values': values})
        m['@width'], m['@height'] = self.w, self.h
        m['@tileset_id'] = tileset_id
        m['@events'] = dict(self.events, RXClass='dictionary')
        m['@encounter_list'] = list(encounters)
        m['@encounter_step'] = encounter_step
        if bgm:
            m['@autoplay_bgm'] = True
            m['@bgm'] = audio(bgm)
        return m


def path(m, cells):
    for x, y in cells:
        m.set(0, x, y, PATH)


def hline(x0, x1, y, width=2):
    return [(x, y + k) for x in range(x0, x1 + 1) for k in range(width)]


def vline(x, y0, y1, width=2):
    return [(x + k, y) for y in range(y0, y1 + 1) for k in range(width)]


def blob(m, layer, v, cx, cy, rx, ry):
    for y in range(cy - ry, cy + ry + 1):
        for x in range(cx - rx, cx + rx + 1):
            if ((x - cx) / (rx + 0.5)) ** 2 + ((y - cy) / (ry + 0.5)) ** 2 <= 1:
                m.set(layer, x, y, v)


# --- 1: Greenfield Village --------------------------------------------------
def village():
    m = Map(36, 26)
    path(m, vline(17, 0, 25))
    path(m, hline(3, 35, 12))
    m.rect(0, 13, 10, 22, 15, 'plaza')
    path(m, vline(6, 8, 11, 1) + vline(26, 8, 11, 1) + vline(26, 21, 23, 1) + hline(19, 26, 23, 1))
    blob(m, 0, WATER, 6, 21, 3, 2)
    # border forest
    m.forest(0, 0, 16, 3, 0.3)
    m.forest(20, 0, 36, 3, 0.3)
    m.forest(0, 4, 3, 26, 0.5)
    m.forest(32, 0, 36, 11, 0.5)
    m.forest(32, 15, 36, 26, 0.5)
    # houses
    m.house(5, 4, 'red')
    m.house(25, 4, 'blue')
    m.house(25, 17, 'red')
    m.set(1, 8, 8, 'mailbox')
    m.set(1, 28, 8, 'mailbox')
    m.set(1, 24, 20, 'barrel')
    m.set(1, 29, 7, 'barrel')
    m.set(1, 29, 6, 'crate')
    # garden with fence
    m.fence_h(9, 14, 4)
    m.fence_v(9, 5, 8)
    m.fence_v(14, 5, 8)
    m.rect(0, 10, 5, 13, 8, 'tallgrass')
    m.set(1, 11, 6, 'planter')
    m.set(1, 12, 6, 'planter')
    # plaza: well, lamps, benches
    m.big('well', 15, 10, 2, 2)
    m.lamp(13, 9)
    m.lamp(22, 9)
    m.lamp(13, 15)
    m.lamp(22, 15)
    m.set(1, 20, 14, 'bench_l')
    m.set(1, 21, 14, 'bench_r')
    m.set(1, 16, 3, 'sign')
    m.set(1, 10, 19, 'sign')
    # decoration
    m.scatter(['flowers_red', 'flowers_yellow'], 26)
    m.scatter(['rock', 'bush', 'stump'], 8)
    for x, y in [(11, 22), (12, 21), (3, 18)]:
        m.set(1, x, y, 'flowers_red')

    m.event(1, 'Village Sign', 16, 3, [dict(script='show_text("Greenfield Village\\nNorth: North Road   East: Lakeside")')])
    m.event(2, 'Elder Rowan', 14, 13, [
        dict(char='Elder', script='''\
show_text("Welcome to Greenfield, traveller! I am Rowan, the elder of this village.")
show_choices("Is there any work?", "Just looking around.", cancel=1):
    when("Is there any work?"):
        show_text("Slimes have been eating the herbs on the North Road. Could you drive them away?")
        switch(1) = ON
        variable(1) = 1
        item(1) += 3
        play_se("Item", 80, 100)
        show_text("Take these Herbal Tonics, they will help you.")
    when("Just looking around."):
        show_text("Enjoy your stay. The well on the plaza gives fresh strength.")
end_choices'''),
        dict(char='Elder', switch=1, script='''\
if variable(1) >= 2:
    show_text("The road is safe again - thank you! Here is your reward.")
    gold += 200
    variable(1) = 3
else:
    show_text("The slimes live in the tall grass of the North Road. Good luck!")
endif'''),
    ])
    m.event(3, 'Lena', 21, 8, [dict(char='Girl', move=1, script='''\
show_text("Have you seen the lake in the east? The water is so clear!")
''')])
    m.event(4, 'Farmer Tom', 11, 9, [dict(char='Farmer', dir=8, script='''\
show_text("My garden needs rain. Or someone with a watering can...")
variable(2) += 1''')])
    m.event(5, 'Guard', 19, 1, [dict(char='Guard', script='''\
if switch(1) == ON:
    show_text("The elder sent you? Then go ahead, but be careful.")
else:
    show_text("The North Road is dangerous. Talk to the elder first.")
endif''')])
    m.event(6, 'Chest', 30, 13, [
        dict(tile='chest', script='''\
play_se("Chest", 80, 100)
self_switch(A) = ON
gold += 50
item(2) += 1
show_text("You found 50 gold and an Elixir!")'''),
        dict(tile='chest_open', self='A', script='show_text("The chest is empty.")'),
    ])
    m.event(7, 'Well', 15, 11, [dict(script='''\
show_text("The water is cool and fresh.")
show_animation(player, anim=1)
recover_all(party)
show_text("Your party is fully healed!")''')])
    m.event(8, 'Merchant Mia', 19, 11, [dict(char='Merchant', script='''\
show_text("Fresh goods from the city!")
shop:
    item(1)
    item(2)
    item(3)
    weapon(1)
    armor(1)
end_shop''')])
    m.event(9, 'Door', 6, 7, [dict(trigger=1, script='show_text("The door is locked.")')])
    m.event(10, 'To North Road', 17, 0, [dict(trigger=1, script='transfer(map=3, x=20, y=22, dir=up, fading)')])
    m.event(11, 'To North Road', 18, 0, [dict(trigger=1, script='transfer(map=3, x=21, y=22, dir=up, fading)')])
    m.event(12, 'To Lakeside', 35, 12, [dict(trigger=1, script='transfer(map=5, x=1, y=10, dir=right, fading)')])
    m.event(13, 'To Lakeside', 35, 13, [dict(trigger=1, script='transfer(map=5, x=1, y=11, dir=right, fading)')])
    m.event(14, 'To Orchard', 26, 23, [dict(trigger=1, script='transfer(map=2, x=11, y=1, dir=down, fading)')])
    return m


# --- 2: Orchard --------------------------------------------------------------
def orchard():
    m = Map(24, 18)
    path(m, vline(11, 0, 4))
    m.forest(0, 0, 10, 2, 0)
    m.forest(14, 0, 24, 2, 0)
    m.forest(0, 2, 2, 18, 0.2)
    m.forest(22, 2, 24, 18, 0.2)
    m.forest(0, 16, 24, 18, 0.2)
    m.fence_h(3, 20, 5)
    for y in (7, 10, 13):
        for x in range(4, 20, 3):
            m.tree(x, y)
    m.scatter(['flowers_red', 'flowers_yellow'], 12, box=(3, 6, 20, 15))
    m.set(1, 9, 3, 'crate')
    m.set(1, 13, 3, 'barrel')
    m.event(1, 'Farmer', 12, 4, [dict(char='Farmer', script='show_text("The apples are not ripe yet. Come back in autumn!")')])
    m.event(2, 'To Village', 11, 0, [dict(trigger=1, script='transfer(map=1, x=26, y=22, dir=up, fading)')])
    return m


# --- 3: North Road -----------------------------------------------------------
def north_road():
    m = Map(40, 24)
    cells = vline(20, 14, 23) + hline(8, 21, 13) + vline(8, 4, 13) + hline(8, 30, 4) + vline(29, 0, 4)
    path(m, cells)
    m.rect(0, 22, 8, 30, 11, 'tallgrass')
    m.rect(0, 11, 15, 16, 20, 'tallgrass')
    m.forest(0, 0, 6, 24, 0.5)
    m.forest(34, 0, 40, 24, 0.5)
    m.forest(10, 0, 27, 3, 0.5)
    m.forest(0, 22, 18, 24, 0.5)
    m.forest(24, 14, 34, 24, 0.6, gap=0.3)
    m.forest(10, 6, 20, 11, 0.5, gap=0.4)
    m.scatter(['rock', 'bush', 'stump', 'flowers_yellow'], 18)
    m.set(1, 23, 14, 'sign')
    m.event(1, 'Sign', 23, 14, [dict(script='show_text("North Road\\nCaution: wild slimes in the tall grass!")')])
    m.event(2, 'Slime Nest', 26, 10, [dict(script='''\
show_text("Something moves in the grass...")
battle(troop=1):
    win:
        variable(1) = 2
        show_text("The slimes are gone!")
    lose:
        game_over
end_battle''')])
    m.event(3, 'To Village', 20, 23, [dict(trigger=1, script='transfer(map=1, x=17, y=1, dir=down, fading)')])
    m.event(4, 'To Village', 21, 23, [dict(trigger=1, script='transfer(map=1, x=18, y=1, dir=down, fading)')])
    m.event(5, 'To Woods', 29, 0, [dict(trigger=1, script='transfer(map=4, x=20, y=28, dir=up, fading)')])
    return m


# --- 4: Whispering Woods -----------------------------------------------------
def woods():
    m = Map(40, 30)
    path(m, vline(20, 18, 29) + hline(12, 21, 17))
    blob(m, 0, WATER, 28, 9, 4, 3)
    m.forest(0, 0, 40, 30, 0.8, gap=0.15)
    for x, y in [(12, 16), (13, 15), (14, 16)]:
        m.set(1, x, y, 'stump')
    m.scatter(['flowers_red', 'rock', 'bush'], 14)
    m.event(1, 'Chest', 12, 17, [
        dict(tile='chest', script='self_switch(A) = ON\nweapon(2) += 1\nshow_text("You found an Oak Staff!")'),
        dict(tile='chest_open', self='A', script='show_text("The chest is empty.")'),
    ])
    m.event(2, 'To North Road', 20, 29, [dict(trigger=1, script='transfer(map=3, x=29, y=1, dir=down, fading)')])
    return m


# --- 5: Lakeside -------------------------------------------------------------
def lakeside():
    m = Map(30, 22)
    blob(m, 0, 'sand', 17, 11, 10, 8)
    blob(m, 0, WATER, 17, 11, 8, 6)
    path(m, hline(0, 8, 10))
    for x in range(9, 13):
        m.set(0, x, 10, 'bridge')
        m.set(0, x, 11, 'bridge')
    m.forest(0, 0, 30, 3, 0.5)
    m.forest(0, 19, 30, 22, 0.5)
    m.forest(27, 3, 30, 19, 0.5)
    m.scatter(['flowers_red', 'flowers_yellow', 'bush'], 14)
    m.event(1, 'Fisher Ada', 13, 10, [dict(char='Girl', dir=6, script='show_text("Shh! The fish are about to bite.")')])
    m.event(2, 'To Village', 0, 10, [dict(trigger=1, script='transfer(map=1, x=34, y=12, dir=left, fading)')])
    m.event(3, 'To Village', 0, 11, [dict(trigger=1, script='transfer(map=1, x=34, y=13, dir=left, fading)')])
    return m


MAPS = [  # id, name, parent, builder, extra
    (1, 'Greenfield Village', 0, village, dict(bgm='')),
    (2, 'Orchard', 1, orchard, {}),
    (3, 'North Road', 0, north_road, dict(encounters=[1, 2])),
    (4, 'Whispering Woods', 3, woods, dict(encounters=[2, 3])),
    (5, 'Lakeside', 0, lakeside, {}),
]
if OTHER:
    MAPS = [(1, 'Sunny Orchard', 0, orchard, {}), (2, 'Lakeside Camp', 0, lakeside, {})]

infos = {'RXClass': 'dictionary'}
for order, (mid, name, parent, fn, extra) in enumerate(MAPS, 1):
    m = fn()
    write('Map%03d' % mid, m.to_json(**extra))
    info = tpl('mapinfo', name=name, order=order, parent_id=parent, expanded=True)
    infos[str(mid)] = info
write('MapInfos', infos)

# ---------------------------------------------------------------------------
# tileset
# ---------------------------------------------------------------------------
n = 384 + 8 * ROWS
passages = [0] * n
priorities = [0] * n
terrain = [0] * n
priorities[0] = 5
for t in TILES.values():
    i = remap(t['id'])
    passages[i] = t['passage'] | (0x40 if t['bush'] else 0)
    priorities[i] = t['priority']
    terrain[i] = t['terrain']
for i in range(48, 96):  # water is blocked
    passages[i] = 15
for i in range(144, 192):  # hedge is blocked
    passages[i] = 15


def table(values):
    return {'RXClass': 'Table', 'shitty_num': 1, 'values': values, 'x': len(values), 'y': 1, 'z': 1}


ts = tpl('tileset', name='Greenvale' if not OTHER else 'Sunny Fields',
         tileset_name='Greenvale' if not OTHER else 'SunnyFields',
         autotile_names=LAYOUT['autotiles'] + [''] * (7 - len(LAYOUT['autotiles'])),
         battleback_name='Meadow', passages=table(passages), priorities=table(priorities),
         terrain_tags=table(terrain))
write('Tilesets', [None, ts])

if OTHER:
    # shuffled + recoloured copy of the tileset graphic
    src = Image.open(os.path.join(PROJECT, 'Graphics', 'Tilesets', 'Greenvale.png'))
    dst = Image.new('RGBA', src.size, (0, 0, 0, 0))
    for old, new in PERM.items():
        o, nn = old - 384, new - 384
        tile = src.crop(((o % 8) * 32, (o // 8) * 32, (o % 8) * 32 + 32, (o // 8) * 32 + 32))
        dst.paste(tile, ((nn % 8) * 32, (nn // 8) * 32))
    rgb = ImageEnhance.Color(dst.convert('RGBA')).enhance(1.25)
    rgb = ImageEnhance.Brightness(rgb).enhance(1.06)
    rgb.putalpha(dst.getchannel('A'))
    rgb.save(os.path.join(PROJECT, 'Graphics', 'Tilesets', 'SunnyFields.png'))

# ---------------------------------------------------------------------------
# database
# ---------------------------------------------------------------------------
ELEMENTS = ['', 'Fire', 'Ice', 'Wind', 'Earth', 'Light', 'Dark']


def param_table(base, growth):
    """base/growth: 6 values (MaxHP, MaxSP, STR, DEX, AGI, INT)"""
    values = [0] * 600
    for level in range(1, 100):
        for k in range(6):
            values[k + level * 6] = int(base[k] + growth[k] * (level - 1) + (growth[k] * 0.004) * (level - 1) ** 2)
    return {'RXClass': 'Table', 'shitty_num': 2, 'values': values, 'x': 6, 'y': 100, 'z': 1}


actors = [None]
for i, (name, cls, char, base, growth, weapon, armors) in enumerate([
        ('Aria', 1, 'Hero', [520, 60, 45, 40, 42, 30], [52, 6, 3.2, 3.0, 3.0, 2.0], 1, [1, 2, 3, 0]),
        ('Bram', 2, 'Guard', [640, 30, 55, 35, 30, 20], [64, 3, 4.0, 2.4, 2.0, 1.2], 4, [1, 2, 3, 0]),
        ('Cleo', 3, 'Girl', [380, 120, 25, 38, 40, 58], [38, 12, 1.8, 2.8, 3.0, 4.4], 2, [0, 2, 3, 4]),
        ('Dorin', 4, 'Farmer', [450, 70, 38, 52, 50, 32], [46, 7, 2.8, 3.8, 3.6, 2.2], 3, [0, 2, 3, 0])], 1):
    a = tpl('actor', id=i, name=name, class_id=cls, character_name=char, initial_level=1, final_level=99,
            exp_basis=30, exp_inflation=30, weapon_id=weapon, armor1_id=armors[0], armor2_id=armors[1],
            armor3_id=armors[2], armor4_id=armors[3], parameters=param_table(base, growth))
    actors.append(a)
write('Actors', actors)

classes = [None]
for i, (name, pos, weapons, armors, learn) in enumerate([
        ('Wanderer', 0, [1, 4], [1, 2, 3, 4], [(1, 1), (5, 4), (12, 7)]),
        ('Knight', 0, [4, 1], [1, 2, 3], [(1, 4), (8, 5)]),
        ('Mage', 2, [2], [2, 3, 4], [(1, 2), (3, 1), (6, 3), (10, 6)]),
        ('Ranger', 1, [3], [2, 3, 4], [(1, 6), (7, 7)])], 1):
    c = tpl('class', id=i, name=name, position=pos, weapon_set=weapons, armor_set=armors)
    c['@learnings'] = []
    for level, skill in learn:
        c['@learnings'].append({'@level': level, '@skill_id': skill, 'RXClass': 'RPG::Class::Learning'})
    ranks = c['@element_ranks']['values']
    if name == 'Mage':
        ranks[1:3] = [2, 2]
    classes.append(c)
write('Classes', classes)

skills = [None]
for i, (name, desc, scope, occasion, sp, power, elements, anim) in enumerate([
        ('Heal', 'Restores the HP of one ally.', 3, 0, 8, -300, [5], 1),
        ('Fireball', 'Hurls a ball of fire at one enemy.', 1, 1, 10, 350, [1], 2),
        ('Frost Shard', 'Pierces all enemies with ice.', 2, 1, 18, 260, [2], 2),
        ('Shield Bash', 'Strikes with the shield, may stun.', 1, 1, 6, 200, [], 2),
        ('Rally', 'Raises the spirits of all allies.', 4, 1, 12, -150, [5], 1),
        ('Gust', 'A sharp wind hits all enemies.', 2, 1, 14, 220, [3], 2),
        ('Aimed Shot', 'A precise shot at one enemy.', 1, 1, 5, 280, [], 2),
        ('Smoke Screen', 'Raises the evasion of the party.', 4, 1, 9, 0, [], 1)], 1):
    s = tpl('skill', id=i, name=name, description=desc, scope=scope, occasion=occasion, sp_cost=sp,
            power=power, element_set=elements, animation2_id=anim, icon_name='Staff' if power < 0 else 'Sword')
    if name == 'Shield Bash':
        s['@plus_state_set'] = [3]
        s['@atk_f'] = 100
    skills.append(s)
write('Skills', skills)

items = [None]
for i, (name, desc, icon, price, hp, sp, scope, occasion, consumable) in enumerate([
        ('Herbal Tonic', 'Restores 200 HP.', 'Herb', 40, 200, 0, 3, 0, True),
        ('Elixir', 'Restores all HP and SP.', 'Elixir', 500, 0, 0, 3, 0, True),
        ('Antidote', 'Cures poison.', 'Potion', 30, 0, 0, 3, 0, True),
        ('Smoke Bomb', 'Allows to escape from battle.', 'Smoke', 60, 0, 0, 0, 1, True),
        ('Old Key', 'An old iron key. Which door does it open?', 'Key', 0, 0, 0, 0, 3, False)], 1):
    it = tpl('item', id=i, name=name, description=desc, icon_name=icon, price=price, recover_hp=hp,
             recover_sp=sp, scope=scope, occasion=occasion, consumable=consumable, animation1_id=1 if hp else 0)
    if name == 'Elixir':
        it['@recover_hp_rate'] = 100
        it['@recover_sp_rate'] = 100
    if name == 'Antidote':
        it['@minus_state_set'] = [1]
    items.append(it)
write('Items', items)

weapons = [None]
for i, (name, desc, icon, price, atk, plus) in enumerate([
        ('Bronze Sword', 'A simple but reliable sword.', 'Sword', 150, 25, {}),
        ('Oak Staff', 'A staff carved from old oak.', 'Staff', 120, 12, {'int_plus': 8}),
        ('Short Bow', 'A light bow for quick shots.', 'Bow', 180, 22, {'dex_plus': 5}),
        ('Iron Spear', 'Long reach, heavy hits.', 'Sword', 260, 34, {'str_plus': 4})], 1):
    w = tpl('weapon', id=i, name=name, description=desc, icon_name=icon, price=price, atk=atk, pdef=2,
            animation2_id=2)
    for k, v in plus.items():
        w['@' + k] = v
    weapons.append(w)
write('Weapons', weapons)

armors = [None]
for i, (name, desc, icon, kind, price, pdef, mdef) in enumerate([
        ('Wooden Shield', 'A round shield of oak planks.', 'Shield', 0, 80, 10, 2),
        ('Leather Cap', 'Protects the head a little.', 'Cap', 1, 60, 5, 3),
        ("Traveller's Coat", 'Warm and light.', 'Coat', 2, 120, 12, 6),
        ('Lucky Charm', 'Brings luck. Probably.', 'Charm', 3, 300, 0, 10)], 1):
    armors.append(tpl('armor', id=i, name=name, description=desc, icon_name=icon, kind=kind, price=price,
                      pdef=pdef, mdef=mdef, eva=5 if kind == 3 else 0))
write('Armors', armors)

enemies = [None]
for i, (name, battler, hp, atk, exp, gold, item, elem_weak) in enumerate([
        ('Slime', 'Slime', 180, 40, 8, 12, 1, 1),
        ('Cave Bat', 'Bat', 140, 55, 10, 15, 3, 5),
        ('Mushroom', 'Mushroom', 260, 50, 14, 20, 1, 1)], 1):
    e = tpl('enemy', id=i, name=name, battler_name=battler, maxhp=hp, maxsp=40, atk=atk, pdef=40, mdef=30,
            str=40, dex=35, agi=45, int=30, exp=exp, gold=gold, item_id=item, treasure_prob=50,
            animation2_id=2)
    e['@element_ranks']['values'][elem_weak] = 1
    if name == 'Mushroom':
        act = copy.deepcopy(e['@actions'][0])
        act.update({'@kind': 1, '@skill_id': 5, '@condition_hp': 50, '@rating': 7})
        e['@actions'].append(act)
    enemies.append(e)
write('Enemies', enemies)

troops = [None]
for i, (name, members) in enumerate([
        ('Slime x2', [(1, 250, 250), (1, 390, 250)]),
        ('Bat, Mushroom', [(2, 240, 200), (3, 400, 260)]),
        ('Mushroom x3', [(3, 200, 250), (3, 320, 230), (3, 440, 250)])], 1):
    t = tpl('troop', id=i, name=name)
    for enemy, x, y in members:
        t['@members'].append(tpl('troop_member', enemy_id=enemy, x=x, y=y))
    page = t['@pages'][0]
    del page['@list']
    page['@script'] = ''
    if i == 1:
        page['@condition']['@turn_valid'] = True
        page['@condition']['@turn_a'] = 2
        page['@script'] = 'show_text("The slimes are wobbling angrily!")'
    troops.append(t)
write('Troops', troops)

states = [None]
for i, (name, restriction, rating, extra) in enumerate([
        ('Poison', 0, 5, {'slip_damage': True, 'battle_only': False}),
        ('Sleep', 4, 6, {'shock_release_prob': 100, 'hold_turn': 3, 'auto_release_prob': 50, 'eva': 0}),
        ('Stun', 4, 7, {'hold_turn': 1, 'auto_release_prob': 100}),
        ('Shielded', 0, 3, {'pdef_rate': 150, 'mdef_rate': 150, 'hold_turn': 3, 'auto_release_prob': 100})], 1):
    s = tpl('state', id=i, name=name, restriction=restriction, rating=rating)
    for k, v in extra.items():
        s['@' + k] = v
    states.append(s)
write('States', states)

animations = [None]
for i, (name, frames, position) in enumerate([('Sparkle Heal', 5, 1), ('Hit', 3, 1)], 1):
    a = tpl('animation', id=i, name=name, animation_name='Sparkle', frame_max=frames, position=position)
    frame_t = a['@frames'][0]
    a['@frames'] = []
    for f in range(frames):
        fr = copy.deepcopy(frame_t)
        cells = [[f, 0, 0, 100 + f * 10, f * 15, 0, 255 - f * 30, 1]]
        if name == 'Sparkle Heal' and f >= 2:
            cells.append([f - 2, -40, 20, 70, 0, 0, 200, 1])
            cells.append([f - 2, 40, 20, 70, 0, 1, 200, 1])
        n = len(cells)
        values = [0] * (n * 8)
        for c, cell in enumerate(cells):
            for attr, v in enumerate(cell):
                values[c + attr * n] = v
        fr['@cell_data'].update({'values': values, 'x': n, 'y': 8})
        fr['@cell_max'] = n
        a['@frames'].append(fr)
    animations.append(a)
write('Animations', animations)

common = [None]
c1 = tpl('commonevent', id=1, name='Heal Party', trigger=0)
del c1['@list']
c1['@script'] = '''\
play_se("Recovery", 80, 100)
recover_all(party)
show_animation(player, anim=1)
show_text("Everyone feels refreshed.")'''
c2 = tpl('commonevent', id=2, name='Quest Reminder', trigger=2, switch_id=1)
del c2['@list']
c2['@script'] = '''\
if variable(1) == 1:
    wait(600)
    show_text("(The elder asked you to clear the North Road.)")
endif'''
c3 = tpl('commonevent', id=3, name='Coin Counter', trigger=0)
del c3['@list']
c3['@script'] = 'variable(3) += 1\nif variable(3) >= 10:\n    show_text("You collected ten coins!")\nendif'
write('CommonEvents', [None, c1, c2, c3])

# ---------------------------------------------------------------------------
# system
# ---------------------------------------------------------------------------
switches = [None, 'Talked to Elder', 'North Road cleared', 'Orchard open', 'Bridge repaired', 'Night'] + [''] * 15
variables = [None, 'Quest Step', 'Garden Visits', 'Coins Found', 'Fish Caught'] + [''] * 16
words = {'@gold': 'Coins', '@hp': 'HP', '@sp': 'SP', '@str': 'STR', '@dex': 'DEX', '@agi': 'AGI',
         '@int': 'INT', '@atk': 'ATK', '@pdef': 'PDEF', '@mdef': 'MDEF', '@weapon': 'Weapon',
         '@armor1': 'Shield', '@armor2': 'Helmet', '@armor3': 'Armor', '@armor4': 'Accessory',
         '@attack': 'Attack', '@skill': 'Skill', '@guard': 'Guard', '@item': 'Item', '@equip': 'Equip',
         'RXClass': 'RPG::System::Words'}
system = {
    'RXClass': 'RPG::System', '@magic_number': 0, '@_': 0, '@edit_map_id': 1,
    '@party_members': [1, 3], '@elements': ELEMENTS, '@switches': switches, '@variables': variables,
    '@windowskin_name': '', '@title_name': '', '@gameover_name': '', '@battle_transition': '',
    '@title_bgm': audio(), '@battle_bgm': audio(), '@battle_end_me': audio(), '@gameover_me': audio(),
    '@cursor_se': audio('', 80), '@decision_se': audio('', 80), '@cancel_se': audio('', 80),
    '@buzzer_se': audio('', 80), '@equip_se': audio('', 80), '@shop_se': audio('', 80),
    '@save_se': audio('', 80), '@load_se': audio('', 80), '@battle_start_se': audio('', 80),
    '@escape_se': audio('', 80), '@actor_collapse_se': audio('', 80), '@enemy_collapse_se': audio('', 80),
    '@words': words, '@start_map_id': 1, '@start_x': 17, '@start_y': 14,
    '@test_battlers': [{'@actor_id': a, '@armor1_id': 0, '@armor2_id': 0, '@armor3_id': 0, '@armor4_id': 0,
                        '@level': 5, '@weapon_id': 0, 'RXClass': 'RPG::System::TestBattler'} for a in (1, 3)],
    '@test_troop_id': 1, '@battleback_name': 'Meadow', '@battler_name': '', '@battler_hue': 0,
}
write('System', system)

# ---------------------------------------------------------------------------
# scripts (own example code; strings are base64, content zlib compressed)
# ---------------------------------------------------------------------------
SCRIPTS = [
    ('Greenvale Settings', '''\
#==============================================================================
# Greenvale Settings
#------------------------------------------------------------------------------
# Example script of the YaRXP demo project.
#==============================================================================
module Greenvale
  START_COINS   = 100
  QUEST_VAR     = 1     # variable: quest step
  NIGHT_SWITCH  = 5     # switch: night time
  NIGHT_TONE    = [-60, -60, -20, 40]
end
'''),
    ('Day And Night', '''\
#==============================================================================
# Day And Night
#------------------------------------------------------------------------------
# Tints the screen while the night switch is ON.
#==============================================================================
class DayNight
  def self.update
    night = $game_switches[Greenvale::NIGHT_SWITCH]
    tone = night ? Tone.new(*Greenvale::NIGHT_TONE) : Tone.new(0, 0, 0, 0)
    $game_screen.start_tone_change(tone, 40)
  end
end
'''),
    ('Quest Log', '''\
#==============================================================================
# Quest Log
#------------------------------------------------------------------------------
# A tiny quest log, e.g. QuestLog.add("Clear the North Road")
#==============================================================================
module QuestLog
  @entries = []

  def self.add(text)
    @entries.push(text) unless @entries.include?(text)
  end

  def self.done(text)
    @entries.delete(text)
  end

  def self.entries
    @entries.dup
  end
end
'''),
    ('Main', '''\
#==============================================================================
# Main
#------------------------------------------------------------------------------
# Note: the demo project only contains example scripts, it is not a playable game.
#==============================================================================
begin
  QuestLog.add("Talk to the elder")
end
'''),
]
scripts = []
for i, (name, code) in enumerate(SCRIPTS):
    scripts.append([1000 + i, base64.b64encode(name.encode()).decode(),
                    base64.b64encode(zlib.compress(code.encode())).decode()])
write('Scripts', scripts)

print('data written to', OUT)
