#!/usr/bin/env python3
"""
Draws all graphics of the Greenvale demo project (used for the screenshots of the manual).
Everything is generated here, so the project is free of third-party copyrights.

usage: make_graphics.py <project dir>
Writes Graphics/... and tiles.json (tile name -> tile id and flags) into the project dir.
"""
import json, math, os, random, sys
from PIL import Image, ImageDraw

OUT = sys.argv[1] if len(sys.argv) > 1 else 'Greenvale'
T = 32
rnd = random.Random(7)


def C(h):
    h = h.lstrip('#')
    return tuple(int(h[i:i + 2], 16) for i in (0, 2, 4)) + (255,)


def shade(c, f):
    return tuple(max(0, min(255, int(v * f))) for v in c[:3]) + (c[3] if len(c) > 3 else 255,)


GRASS = C('6cc070'); GRASS_D = C('4fa45a'); GRASS_L = C('8fd88a')
DIRT = C('d9b77e'); DIRT_D = C('b8955e'); DIRT_L = C('ead09c')
WATER = C('4a90d9'); WATER_D = C('3670b8'); WATER_L = C('8cc4f0')
SAND = C('ecdca0')
OUTLINE = C('2b2b38')
TRUNK = C('8a5a32'); TRUNK_D = C('5e3b1f')
LEAF = C('3f9e4a'); LEAF_D = C('2c7a38'); LEAF_L = C('66c26a')
PINE = C('2f8a5a'); PINE_D = C('1f6542'); PINE_L = C('4fb07a')
STONE = C('a9a9b4'); STONE_D = C('7d7d8a'); STONE_L = C('cfcfd8')
WOOD = C('b07a45'); WOOD_D = C('80552c'); WOOD_L = C('cf9a62')
CLEAR = (0, 0, 0, 0)


def new(w=T, h=T, c=CLEAR):
    return Image.new('RGBA', (w, h), c)


def speckle(img, colors, n, box=None, seed=None):
    r = random.Random(seed)
    w, h = img.size
    x0, y0, x1, y1 = box or (0, 0, w, h)
    px = img.load()
    for _ in range(n):
        x, y = r.randrange(x0, x1), r.randrange(y0, y1)
        if px[x, y][3] > 0:
            px[x, y] = r.choice(colors)


def grass(seed=1, variant=0):
    img = new(c=GRASS)
    d = ImageDraw.Draw(img)
    r = random.Random(seed)
    for _ in range(10 + variant * 4):
        x, y = r.randrange(1, 31), r.randrange(3, 31)
        d.line([(x, y), (x, y - 2)], fill=GRASS_D)
        d.point((x + 1, y - 1), fill=GRASS_D)
    speckle(img, [GRASS_L], 14, seed=seed + 1)
    if variant == 1:  # tiny white/blue flowers
        for _ in range(4):
            x, y = r.randrange(3, 29), r.randrange(3, 29)
            col = r.choice([C('ffffff'), C('a8c8ff')])
            d.point([(x, y - 1), (x - 1, y), (x + 1, y), (x, y + 1)], fill=col)
            d.point((x, y), fill=C('ffe066'))
    return img


def tall_grass():
    img = grass(11)
    d = ImageDraw.Draw(img)
    for i in range(7):
        x = 2 + i * 4 + (i % 2)
        for k in range(3):
            xx = x + k - 1
            d.line([(xx, 30), (xx + (k - 1) * 2, 12 + (i * 3) % 7)], fill=[GRASS_D, LEAF, GRASS_L][k])
    return img


def dirt():
    img = new(c=DIRT)
    speckle(img, [DIRT_D, DIRT_L], 40, seed=3)
    return img


def sand():
    img = new(c=SAND)
    speckle(img, [shade(SAND, 0.9), shade(SAND, 1.06)], 40, seed=4)
    return img


def plaza():
    img = new(c=STONE)
    d = ImageDraw.Draw(img)
    for y in (0, 16):
        off = 0 if y == 0 else 8
        for x in range(-8, 32, 16):
            d.rectangle([x + off, y, x + off + 15, y + 15], outline=STONE_D, fill=STONE)
            d.line([(x + off + 1, y + 1), (x + off + 14, y + 1)], fill=STONE_L)
    return img


def flowers(petal, center):
    img = new()
    d = ImageDraw.Draw(img)
    r = random.Random(sum(petal))
    for x, y in [(7, 8), (21, 6), (14, 18), (25, 22), (6, 25)]:
        x += r.randrange(-1, 2); y += r.randrange(-1, 2)
        d.line([(x, y + 2), (x, y + 6)], fill=LEAF_D)
        d.point((x + 1, y + 5), fill=LEAF)
        for dx, dy in [(-2, 0), (2, 0), (0, -2), (0, 2), (-1, -1), (1, 1), (1, -1), (-1, 1)]:
            d.point((x + dx, y + dy), fill=petal)
        d.point((x, y), fill=center)
    return img


def rock():
    img = new()
    d = ImageDraw.Draw(img)
    d.ellipse([5, 23, 27, 30], fill=(0, 0, 0, 60))
    d.polygon([(5, 25), (8, 13), (16, 8), (25, 12), (28, 24), (20, 28), (10, 28)], fill=STONE, outline=OUTLINE)
    d.polygon([(9, 14), (16, 10), (22, 13), (15, 16)], fill=STONE_L)
    d.line([(14, 20), (20, 24)], fill=STONE_D)
    return img


def bush():
    img = new()
    d = ImageDraw.Draw(img)
    d.ellipse([3, 24, 29, 31], fill=(0, 0, 0, 60))
    for box, col in [([3, 12, 19, 28], LEAF_D), ([12, 10, 29, 28], LEAF_D), ([6, 6, 24, 24], LEAF)]:
        d.ellipse(box, fill=col, outline=OUTLINE)
    d.ellipse([9, 9, 17, 15], fill=LEAF_L)
    for x, y in [(12, 20), (20, 16), (8, 17)]:
        d.point((x, y), fill=C('e04848'))
    return img


def sign():
    img = new()
    d = ImageDraw.Draw(img)
    d.rectangle([14, 16, 17, 30], fill=TRUNK, outline=OUTLINE)
    d.rectangle([4, 5, 27, 18], fill=WOOD, outline=OUTLINE)
    d.line([(5, 6), (26, 6)], fill=WOOD_L)
    for y in (10, 14):
        d.line([(8, y), (23, y)], fill=WOOD_D)
    return img


def stump():
    img = new()
    d = ImageDraw.Draw(img)
    d.ellipse([6, 24, 26, 30], fill=(0, 0, 0, 60))
    d.rectangle([8, 14, 24, 27], fill=TRUNK, outline=OUTLINE)
    d.ellipse([8, 10, 24, 18], fill=WOOD_L, outline=OUTLINE)
    d.ellipse([12, 12, 20, 16], outline=WOOD_D)
    return img


def barrel():
    img = new()
    d = ImageDraw.Draw(img)
    d.ellipse([7, 25, 25, 31], fill=(0, 0, 0, 60))
    d.rounded_rectangle([8, 6, 24, 28], radius=4, fill=WOOD, outline=OUTLINE)
    for y in (10, 23):
        d.line([(8, y), (24, y)], fill=STONE_D, width=2)
    d.line([(12, 7), (12, 27)], fill=WOOD_L)
    return img


def crate():
    img = new()
    d = ImageDraw.Draw(img)
    d.rectangle([5, 9, 27, 29], fill=WOOD, outline=OUTLINE)
    d.rectangle([7, 11, 25, 27], outline=WOOD_D)
    d.line([(7, 11), (25, 27)], fill=WOOD_D, width=2)
    d.line([(6, 10), (26, 10)], fill=WOOD_L)
    return img


def tree(pine=False):
    """2x2 tiles (64x64), transparent background"""
    img = new(64, 64)
    d = ImageDraw.Draw(img)
    d.ellipse([12, 52, 52, 62], fill=(0, 0, 0, 70))
    d.rectangle([27, 40, 37, 58], fill=TRUNK, outline=OUTLINE)
    d.line([(30, 42), (30, 56)], fill=shade(TRUNK, 1.25))
    if pine:
        for i, (y0, w) in enumerate([(2, 10), (12, 17), (22, 23), (32, 28)]):
            pts = [(32, y0), (32 - w, y0 + 16), (32 + w, y0 + 16)]
            d.polygon(pts, fill=PINE, outline=OUTLINE)
            d.polygon([(32, y0 + 2), (32 - w + 5, y0 + 15), (30, y0 + 15)], fill=PINE_L)
            d.line([(33, y0 + 4), (32 + w - 4, y0 + 15)], fill=PINE_D)
    else:
        for box, col in [([6, 14, 34, 44], LEAF_D), ([30, 14, 58, 44], LEAF_D), ([12, 2, 52, 36], LEAF)]:
            d.ellipse(box, fill=col, outline=OUTLINE)
        d.ellipse([18, 8, 34, 20], fill=LEAF_L)
        d.ellipse([38, 24, 50, 34], fill=LEAF)
        speckle(img, [LEAF_D, LEAF_L], 60, box=(10, 6, 54, 40), seed=9)
    return img


def fence(kind):
    img = new()
    d = ImageDraw.Draw(img)
    rail = lambda x0, x1: [d.rectangle([x0, y, x1, y + 3], fill=WOOD, outline=OUTLINE) for y in (11, 20)]
    if kind == 'L':
        rail(14, 31)
    elif kind == 'M':
        rail(0, 31)
    elif kind == 'R':
        rail(0, 17)
    if kind in 'LMRV':
        xs = [14] if kind != 'M' else [3, 25]
        if kind == 'V':
            d.rectangle([13, 0, 18, 31], fill=WOOD, outline=OUTLINE)
        for x in xs:
            d.rectangle([x, 6, x + 4, 28], fill=WOOD_L, outline=OUTLINE)
    return img


def lamp(part):
    img = new()
    d = ImageDraw.Draw(img)
    if part == 'top':
        d.rectangle([14, 20, 17, 31], fill=STONE_D, outline=OUTLINE)
        d.polygon([(9, 10), (22, 10), (19, 22), (12, 22)], fill=C('ffe58a'), outline=OUTLINE)
        d.rectangle([8, 6, 23, 10], fill=STONE_D, outline=OUTLINE)
        d.ellipse([12, 13, 19, 19], fill=C('fff6c8'))
    else:
        d.ellipse([9, 26, 23, 31], fill=(0, 0, 0, 60))
        d.rectangle([14, 0, 17, 28], fill=STONE_D, outline=OUTLINE)
        d.rectangle([11, 24, 20, 29], fill=STONE, outline=OUTLINE)
    return img


def chest(opened=False):
    img = new()
    d = ImageDraw.Draw(img)
    d.ellipse([5, 25, 27, 31], fill=(0, 0, 0, 60))
    d.rectangle([5, 14, 26, 28], fill=WOOD, outline=OUTLINE)
    if opened:
        d.rectangle([5, 6, 26, 13], fill=WOOD_D, outline=OUTLINE)
        d.rectangle([8, 13, 23, 16], fill=C('ffd84a'))
    else:
        d.rounded_rectangle([5, 7, 26, 16], radius=4, fill=WOOD_L, outline=OUTLINE)
        d.rectangle([14, 13, 17, 18], fill=C('ffd84a'), outline=OUTLINE)
    d.line([(5, 21), (26, 21)], fill=WOOD_D)
    return img


def pot():
    img = new()
    d = ImageDraw.Draw(img)
    d.ellipse([7, 25, 25, 31], fill=(0, 0, 0, 60))
    d.ellipse([7, 10, 25, 29], fill=C('c8643c'), outline=OUTLINE)
    d.rectangle([11, 7, 21, 12], fill=C('a84e2c'), outline=OUTLINE)
    d.arc([10, 14, 20, 24], 180, 260, fill=C('e8946a'))
    return img


def mailbox():
    img = new()
    d = ImageDraw.Draw(img)
    d.rectangle([14, 16, 17, 30], fill=TRUNK, outline=OUTLINE)
    d.rounded_rectangle([7, 6, 24, 17], radius=5, fill=C('d04848'), outline=OUTLINE)
    d.rectangle([22, 4, 24, 9], fill=C('ffd84a'))
    return img


def well():
    """2x2"""
    img = new(64, 64)
    d = ImageDraw.Draw(img)
    d.ellipse([6, 50, 58, 62], fill=(0, 0, 0, 60))
    d.ellipse([8, 30, 56, 58], fill=STONE, outline=OUTLINE)
    d.ellipse([14, 34, 50, 50], fill=C('203048'), outline=OUTLINE)
    d.rectangle([10, 6, 14, 42], fill=WOOD, outline=OUTLINE)
    d.rectangle([50, 6, 54, 42], fill=WOOD, outline=OUTLINE)
    d.polygon([(4, 10), (32, 0), (60, 10), (56, 14), (8, 14)], fill=C('c0503c'), outline=OUTLINE)
    d.line([(14, 22), (50, 22)], fill=WOOD_D, width=2)
    d.line([(32, 22), (32, 34)], fill=OUTLINE)
    d.rectangle([28, 32, 36, 38], fill=WOOD_L, outline=OUTLINE)
    return img


def bench(side):
    img = new()
    d = ImageDraw.Draw(img)
    x0, x1 = (6, 31) if side == 'L' else (0, 25)
    d.rectangle([x0, 12, x1, 17], fill=WOOD_L, outline=OUTLINE)
    d.rectangle([x0, 18, x1, 21], fill=WOOD, outline=OUTLINE)
    leg = 8 if side == 'L' else 21
    d.rectangle([leg, 21, leg + 2, 28], fill=WOOD_D, outline=OUTLINE)
    return img


def stairs():
    img = new(c=STONE)
    d = ImageDraw.Draw(img)
    for y in range(0, 32, 8):
        d.rectangle([0, y, 31, y + 7], fill=STONE, outline=STONE_D)
        d.line([(1, y + 1), (30, y + 1)], fill=STONE_L)
    return img


def bridge():
    img = new(c=WOOD)
    d = ImageDraw.Draw(img)
    for x in range(0, 32, 8):
        d.rectangle([x, 0, x + 7, 31], fill=WOOD, outline=WOOD_D)
        d.line([(x + 1, 0), (x + 1, 31)], fill=WOOD_L)
    d.rectangle([0, 0, 31, 2], fill=WOOD_D)
    d.rectangle([0, 29, 31, 31], fill=WOOD_D)
    return img


def planter():
    img = new()
    d = ImageDraw.Draw(img)
    d.rectangle([3, 18, 28, 29], fill=WOOD, outline=OUTLINE)
    d.line([(4, 19), (27, 19)], fill=WOOD_L)
    for x, col in [(8, C('e04848')), (16, C('ffd84a')), (24, C('e070c0'))]:
        d.line([(x, 18), (x, 12)], fill=LEAF_D)
        d.ellipse([x - 3, 7, x + 3, 13], fill=col, outline=OUTLINE)
    return img


def house(roof, roof_d, wall, door_col):
    """4x4 tiles: roof (2 rows), wall (2 rows, door in column 1)"""
    img = new(128, 128)
    d = ImageDraw.Draw(img)
    # roof
    d.polygon([(0, 60), (14, 4), (114, 4), (128, 60)], fill=roof, outline=OUTLINE)
    for y in range(12, 60, 8):
        d.line([(int(14 - (y - 4) * 14 / 56), y), (int(114 + (y - 4) * 14 / 56), y)], fill=roof_d)
    d.line([(16, 6), (112, 6)], fill=shade(roof, 1.25), width=2)
    d.rectangle([92, 0, 104, 18], fill=STONE, outline=OUTLINE)  # chimney
    # wall
    d.rectangle([4, 60, 123, 127], fill=wall, outline=OUTLINE)
    for y in range(66, 127, 10):
        d.line([(5, y), (122, y)], fill=shade(wall, 0.9))
    d.rectangle([0, 58, 127, 63], fill=roof_d, outline=OUTLINE)
    # windows
    for x in (76, 100):
        d.rectangle([x - 10, 72, x + 10, 92], fill=C('9fd4ff'), outline=OUTLINE)
        d.line([(x, 72), (x, 92)], fill=OUTLINE)
        d.line([(x - 10, 82), (x + 10, 82)], fill=OUTLINE)
        d.line([(x - 8, 74), (x - 3, 74)], fill=C('e6f5ff'))
        d.rectangle([x - 12, 92, x + 12, 96], fill=WOOD_D, outline=OUTLINE)
    # door (column 1 = x 32..63)
    d.rectangle([38, 88, 58, 127], fill=door_col, outline=OUTLINE)
    d.line([(48, 90), (48, 126)], fill=shade(door_col, 0.8))
    d.point((54, 108), fill=C('ffd84a'))
    d.rectangle([34, 84, 62, 88], fill=WOOD_D, outline=OUTLINE)
    # small window left of the door
    d.rectangle([10, 72, 26, 90], fill=C('9fd4ff'), outline=OUTLINE)
    d.line([(18, 72), (18, 90)], fill=OUTLINE)
    return img


def cliff(kind):
    img = new(c=C('a0785a'))
    d = ImageDraw.Draw(img)
    for y in range(4, 32, 9):
        for x in range((y // 9) % 2 * 8, 32, 16):
            d.rounded_rectangle([x, y, x + 13, y + 7], radius=2, fill=C('b48a68'), outline=C('7d5a40'))
    if kind == 'top':
        d.rectangle([0, 0, 31, 6], fill=GRASS)
        d.line([(0, 7), (31, 7)], fill=OUTLINE)
    return img


# ---------------------------------------------------------------------------
# tileset layout: name -> (col, row, passage, priority, flags)
# passage: 0 passable, 15 blocked;  flags: 'bush', 'counter'
# ---------------------------------------------------------------------------
tiles = {}
sheet = new(256, 32 * 11)


def put(name, img, col, row, passage=0, priority=0, terrain=0, bush=False):
    sheet.paste(img, (col * T, row * T), img)
    tiles[name] = dict(id=384 + row * 8 + col, passage=passage, priority=priority, terrain=terrain, bush=bush)


def put_big(name, img, col, row, w, h, passage_rows, priority_rows=()):
    for dy in range(h):
        for dx in range(w):
            part = img.crop((dx * T, dy * T, dx * T + T, dy * T + T))
            put('%s_%d_%d' % (name, dx, dy), part, col + dx, row + dy,
                passage=15 if dy in passage_rows else 0, priority=1 if dy in priority_rows else 0)


put('empty', new(), 0, 0)
put('grass', grass(1), 1, 0)
put('grass2', grass(2, 1), 2, 0)
put('tallgrass', tall_grass(), 3, 0, bush=True, terrain=1)
put('dirt', dirt(), 4, 0)
put('sand', sand(), 5, 0)
put('plaza', plaza(), 6, 0)
put('cliff_top', cliff('top'), 7, 0, passage=15)

put('flowers_red', flowers(C('e85050'), C('ffe066')), 0, 1)
put('flowers_yellow', flowers(C('ffd84a'), C('e08030')), 1, 1)
put('rock', rock(), 2, 1, passage=15)
put('bush', bush(), 3, 1, passage=15)
put('sign', sign(), 4, 1, passage=15)
put('stump', stump(), 5, 1, passage=15)
put('barrel', barrel(), 6, 1, passage=15)
put('crate', crate(), 7, 1, passage=15)

put_big('tree', tree(), 0, 2, 2, 2, passage_rows=(1,), priority_rows=(0,))
put_big('pine', tree(True), 2, 2, 2, 2, passage_rows=(1,), priority_rows=(0,))
put('fence_l', fence('L'), 4, 2, passage=15)
put('fence_m', fence('M'), 5, 2, passage=15)
put('fence_r', fence('R'), 6, 2, passage=15)
put('fence_v', fence('V'), 7, 2, passage=15)

put('lamp_top', lamp('top'), 4, 3, priority=1)
put('chest', chest(), 5, 3, passage=15)
put('pot', pot(), 6, 3, passage=15)
put('mailbox', mailbox(), 7, 3, passage=15)

put('lamp_bottom', lamp('bottom'), 0, 4, passage=15)
put_big('well', well(), 1, 4, 2, 2, passage_rows=(0, 1), priority_rows=(0,))
put('bench_l', bench('L'), 3, 4, passage=15)
put('bench_r', bench('R'), 4, 4, passage=15)
put('stairs', stairs(), 5, 4)
put('bridge', bridge(), 6, 4)
put('planter', planter(), 7, 4, passage=15)

put('chest_open', chest(True), 3, 5, passage=15)
put('cliff', cliff('face'), 4, 5, passage=15)

put_big('house_red', house(C('d0584a'), C('a8443a'), C('f2e2c4'), C('8a5a32')), 0, 6, 4, 4,
        passage_rows=(0, 1, 2, 3), priority_rows=(0,))
put_big('house_blue', house(C('4a78c8'), C('3a5ea0'), C('e8e0d0'), C('5a7a4a')), 4, 6, 4, 4,
        passage_rows=(0, 1, 2, 3), priority_rows=(0,))
# the doors are passable (transfer events)
tiles['house_red_1_3']['passage'] = 0
tiles['house_blue_1_3']['passage'] = 0

for name in ('grass',):
    pass


# ---------------------------------------------------------------------------
# autotiles (RPG Maker XP format, 96 x 128)
# ---------------------------------------------------------------------------
def autotile(fill_fn, edge, edge_w=3):
    """fill_fn(img) paints the inner material; edge = border colour.
    (0,0) thumbnail, (64,0) inner corners, (0,32) 3x3 block with border outside."""
    img = new(96, 128)
    # 3x3 block
    block = new(96, 96)
    inner = fill_fn(96, 96)
    mask = Image.new('L', (96, 96), 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, 95, 95], radius=12, fill=255)
    block.paste(inner, (0, 0), mask)
    ImageDraw.Draw(block).rounded_rectangle([0, 0, 95, 95], radius=12, outline=edge, width=edge_w)
    img.paste(block, (0, 32))
    # thumbnail: a small isolated patch
    thumb = new()
    m2 = Image.new('L', (32, 32), 0)
    ImageDraw.Draw(m2).rounded_rectangle([0, 0, 31, 31], radius=10, fill=255)
    thumb.paste(fill_fn(32, 32), (0, 0), m2)
    ImageDraw.Draw(thumb).rounded_rectangle([0, 0, 31, 31], radius=10, outline=edge, width=edge_w)
    img.paste(thumb, (0, 0))
    # inner corners: material with concave notches in all four corners
    ic = fill_fn(32, 32)
    d = ImageDraw.Draw(ic)
    for cx, cy in [(0, 0), (32, 0), (0, 32), (32, 32)]:
        d.ellipse([cx - 7, cy - 7, cx + 6, cy + 6], fill=CLEAR, outline=edge, width=edge_w)
    img.paste(ic, (64, 0))
    return img


def water_fill(w, h):
    img = new(w, h, WATER)
    d = ImageDraw.Draw(img)
    r = random.Random(5)
    for _ in range(w * h // 180):
        x, y = r.randrange(0, w - 6), r.randrange(0, h)
        d.line([(x, y), (x + 2, y - 1), (x + 4, y), (x + 6, y - 1)], fill=WATER_L)
    speckle(img, [WATER_D], w * h // 60, seed=6)
    return img


def path_fill(w, h):
    img = new(w, h, DIRT)
    speckle(img, [DIRT_D, DIRT_L], w * h // 25, seed=8)
    return img


def hedge_fill(w, h):
    img = new(w, h, LEAF)
    speckle(img, [LEAF_D, LEAF_L], w * h // 6, seed=10)
    return img


AUTOTILES = [
    ('Water', autotile(water_fill, C('e8f4ff'), 3)),
    ('Path', autotile(path_fill, DIRT_D, 2)),
    ('Hedge', autotile(hedge_fill, OUTLINE, 2)),
]


# ---------------------------------------------------------------------------
# characters (4 x 4 frames of 32 x 48: down, left, right, up)
# ---------------------------------------------------------------------------
def character(shirt, hair, pants=C('4a5a8a'), skin=C('f2c9a0'), hair_style='short', hat=None):
    img = new(128, 192)
    for row, direction in enumerate(['down', 'left', 'right', 'up']):
        for f in range(4):
            fr = new(32, 48)
            d = ImageDraw.Draw(fr)
            step = [0, 1, 0, -1][f]
            d.ellipse([8, 42, 24, 47], fill=(0, 0, 0, 70))
            # legs
            if direction in ('down', 'up'):
                d.rectangle([11, 34 + max(0, step), 15, 44], fill=pants, outline=OUTLINE)
                d.rectangle([17, 34 + max(0, -step), 21, 44], fill=pants, outline=OUTLINE)
            else:
                d.rectangle([13 - step * 2, 34, 17 - step * 2, 44], fill=pants, outline=OUTLINE)
                d.rectangle([15 + step * 2, 34, 19 + step * 2, 44], fill=shade(pants, 0.8), outline=OUTLINE)
            # body
            d.rounded_rectangle([9, 22, 23, 36], radius=3, fill=shirt, outline=OUTLINE)
            if direction in ('down', 'up'):
                d.rectangle([6, 23 + step, 9, 33 + step], fill=shirt, outline=OUTLINE)
                d.rectangle([23, 23 - step, 26, 33 - step], fill=shirt, outline=OUTLINE)
            else:
                ax = 14 + step * 2
                d.rectangle([ax, 23, ax + 4, 33], fill=shade(shirt, 0.85), outline=OUTLINE)
            # head
            d.ellipse([7, 4, 25, 24], fill=skin, outline=OUTLINE)
            # hair
            if direction == 'up':
                d.ellipse([7, 3, 25, 23], fill=hair, outline=OUTLINE)
            else:
                d.chord([7, 3, 25, 21], 180, 360, fill=hair, outline=OUTLINE)
                if direction == 'left':
                    d.rectangle([17, 8, 25, 16], fill=hair)
                elif direction == 'right':
                    d.rectangle([7, 8, 15, 16], fill=hair)
            if hair_style == 'long' and direction != 'up':
                d.rectangle([7, 10, 9, 26], fill=hair)
                d.rectangle([23, 10, 25, 26], fill=hair)
            elif hair_style == 'long':
                d.rectangle([8, 12, 24, 27], fill=hair, outline=OUTLINE)
            if hair_style == 'beard' and direction != 'up':
                d.chord([9, 12, 23, 26], 0, 180, fill=hair, outline=OUTLINE)
            if hat:
                d.rectangle([5, 6, 27, 9], fill=hat, outline=OUTLINE)
                d.rectangle([9, 0, 23, 7], fill=hat, outline=OUTLINE)
            # eyes
            if direction == 'down':
                d.rectangle([12, 14, 13, 16], fill=OUTLINE)
                d.rectangle([19, 14, 20, 16], fill=OUTLINE)
            elif direction == 'left':
                d.rectangle([10, 14, 11, 16], fill=OUTLINE)
            elif direction == 'right':
                d.rectangle([21, 14, 22, 16], fill=OUTLINE)
            img.paste(fr, (f * 32, row * 48), fr)
    return img


CHARACTERS = {
    'Hero': character(C('3a7ad0'), C('7a4a2a'), hat=None),
    'Elder': character(C('8a5ab0'), C('e8e8e8'), pants=C('5a4a6a'), hair_style='beard'),
    'Girl': character(C('e870a0'), C('d89a3a'), pants=C('6a4a8a'), hair_style='long'),
    'Farmer': character(C('5aa050'), C('3a2a1a'), pants=C('7a5a3a'), hat=C('e0c060')),
    'Guard': character(C('808898'), C('2a2a2a'), pants=C('4a4a5a'), hat=C('5a6070')),
    'Merchant': character(C('d0a040'), C('6a3a2a'), pants=C('5a3a2a'), hair_style='beard'),
}


# ---------------------------------------------------------------------------
# battlers, icons, animation, battleback
# ---------------------------------------------------------------------------
def slime(col):
    img = new(96, 80)
    d = ImageDraw.Draw(img)
    d.ellipse([10, 66, 86, 78], fill=(0, 0, 0, 60))
    d.chord([8, 12, 88, 104], 180, 360, fill=col, outline=OUTLINE, width=2)
    d.rectangle([9, 57, 87, 70], fill=col)
    d.line([(9, 70), (87, 70)], fill=OUTLINE, width=2)
    d.ellipse([22, 22, 40, 34], fill=shade(col, 1.35))
    d.ellipse([34, 40, 42, 50], fill=OUTLINE)
    d.ellipse([54, 40, 62, 50], fill=OUTLINE)
    d.arc([40, 48, 56, 58], 20, 160, fill=OUTLINE, width=2)
    return img


def bat():
    img = new(120, 80)
    d = ImageDraw.Draw(img)
    body = C('5a4a7a')
    for s in (1, -1):
        cx = 60
        pts = [(cx, 34), (cx + s * 55, 18), (cx + s * 48, 36), (cx + s * 40, 30), (cx + s * 34, 46), (cx + s * 22, 40), (cx, 48)]
        d.polygon(pts, fill=shade(body, 0.8), outline=OUTLINE)
    d.ellipse([46, 24, 74, 56], fill=body, outline=OUTLINE)
    d.polygon([(48, 28), (50, 14), (56, 26)], fill=body, outline=OUTLINE)
    d.polygon([(72, 28), (70, 14), (64, 26)], fill=body, outline=OUTLINE)
    d.ellipse([52, 34, 57, 39], fill=C('ffe066'))
    d.ellipse([63, 34, 68, 39], fill=C('ffe066'))
    return img


def mushroom():
    img = new(80, 96)
    d = ImageDraw.Draw(img)
    d.ellipse([12, 84, 68, 94], fill=(0, 0, 0, 60))
    d.rounded_rectangle([26, 46, 54, 90], radius=8, fill=C('f2e2c4'), outline=OUTLINE, width=2)
    d.chord([4, 8, 76, 72], 180, 360, fill=C('d04848'), outline=OUTLINE, width=2)
    d.line([(5, 40), (75, 40)], fill=OUTLINE, width=2)
    for box in ([16, 18, 28, 28], [44, 14, 58, 24], [34, 28, 44, 36]):
        d.ellipse(box, fill=C('ffffff'))
    d.ellipse([32, 58, 37, 64], fill=OUTLINE)
    d.ellipse([43, 58, 48, 64], fill=OUTLINE)
    return img


def icon(kind):
    img = new(24, 24)
    d = ImageDraw.Draw(img)
    if kind == 'potion':
        d.rectangle([9, 2, 14, 7], fill=C('c0c0c8'), outline=OUTLINE)
        d.ellipse([4, 6, 19, 22], fill=C('e04848'), outline=OUTLINE)
        d.ellipse([7, 9, 11, 13], fill=C('ffb0b0'))
    elif kind == 'elixir':
        d.rectangle([9, 2, 14, 7], fill=C('c0c0c8'), outline=OUTLINE)
        d.ellipse([4, 6, 19, 22], fill=C('4a90d9'), outline=OUTLINE)
        d.ellipse([7, 9, 11, 13], fill=C('b0d8ff'))
    elif kind == 'herb':
        d.line([(12, 22), (12, 8)], fill=LEAF_D, width=2)
        for y, s in [(8, 1), (12, -1), (16, 1)]:
            d.ellipse([12 if s > 0 else 4, y - 3, 20 if s > 0 else 12, y + 3], fill=LEAF, outline=OUTLINE)
    elif kind == 'key':
        d.ellipse([2, 6, 12, 16], outline=C('e0b030'), width=3)
        d.line([(11, 11), (22, 11)], fill=C('e0b030'), width=3)
        d.line([(18, 11), (18, 16)], fill=C('e0b030'), width=2)
    elif kind == 'sword':
        d.line([(5, 19), (19, 5)], fill=C('d8d8e0'), width=3)
        d.line([(4, 14), (10, 20)], fill=C('b07a45'), width=3)
        d.line([(3, 21), (6, 18)], fill=C('8a5a32'), width=3)
    elif kind == 'staff':
        d.line([(5, 21), (17, 7)], fill=C('8a5a32'), width=3)
        d.ellipse([14, 1, 22, 9], fill=C('a070e0'), outline=OUTLINE)
    elif kind == 'bow':
        d.arc([2, 2, 22, 22], 300, 150, fill=C('b07a45'), width=3)
        d.line([(19, 5), (5, 19)], fill=C('e0e0e0'))
    elif kind == 'shield':
        d.polygon([(4, 4), (20, 4), (20, 12), (12, 21), (4, 12)], fill=C('5a7ac8'), outline=OUTLINE)
        d.line([(12, 5), (12, 19)], fill=C('ffd84a'), width=2)
    elif kind == 'cap':
        d.chord([3, 6, 21, 24], 180, 360, fill=C('a0703c'), outline=OUTLINE)
        d.rectangle([2, 14, 22, 17], fill=C('80552c'), outline=OUTLINE)
    elif kind == 'coat':
        d.polygon([(6, 3), (18, 3), (21, 21), (3, 21)], fill=C('6a8a4a'), outline=OUTLINE)
        d.line([(12, 3), (12, 21)], fill=OUTLINE)
    elif kind == 'charm':
        d.ellipse([5, 7, 19, 21], fill=C('ffd84a'), outline=OUTLINE)
        d.line([(12, 2), (12, 7)], fill=OUTLINE)
        d.polygon([(12, 9), (14, 13), (12, 18), (10, 13)], fill=C('e04848'))
    elif kind == 'smoke':
        for box in ([3, 9, 13, 19], [9, 4, 19, 14], [11, 11, 21, 21]):
            d.ellipse(box, fill=C('b8b8c0'), outline=OUTLINE)
    return img


def sparkle_sheet():
    """animation graphic: cells of 192x192, 5 per row"""
    img = new(192 * 5, 192)
    d = ImageDraw.Draw(img)
    for f in range(5):
        cx, cy = 96 + f * 192, 96
        r = 20 + f * 14
        a = 255 - f * 40
        for k in range(8):
            ang = k * math.pi / 4 + f * 0.2
            x, y = cx + math.cos(ang) * r, cy + math.sin(ang) * r
            s = 10 - f
            d.polygon([(x, y - s), (x + s / 3, y), (x, y + s), (x - s / 3, y)], fill=(255, 240, 140, a))
            d.polygon([(x - s, y), (x, y + s / 3), (x + s, y), (x, y - s / 3)], fill=(255, 255, 220, a))
        d.ellipse([cx - 14 + f * 2, cy - 14 + f * 2, cx + 14 - f * 2, cy + 14 - f * 2], fill=(180, 255, 200, a))
    return img


def battleback():
    img = new(640, 320)
    d = ImageDraw.Draw(img)
    for y in range(320):
        t = y / 320
        if y < 170:
            col = (int(140 + 80 * t), int(190 + 50 * t), 255, 255)
        else:
            col = shade(GRASS, 0.85 + 0.25 * (y - 170) / 150)
        d.line([(0, y), (639, y)], fill=col)
    for x0, h in [(0, 60), (120, 90), (300, 70), (460, 100), (560, 60)]:
        d.ellipse([x0 - 40, 170 - h, x0 + 160, 190], fill=C('5aa868'))
    for x in range(20, 640, 70):
        d.ellipse([x, 140, x + 50, 190], fill=LEAF_D)
    return img


def save(img, *path):
    p = os.path.join(OUT, *path)
    os.makedirs(os.path.dirname(p), exist_ok=True)
    img.save(p)


def main():
    save(sheet, 'Graphics', 'Tilesets', 'Greenvale.png')
    for name, img in AUTOTILES:
        save(img, 'Graphics', 'Autotiles', name + '.png')
    for name, img in CHARACTERS.items():
        save(img, 'Graphics', 'Characters', name + '.png')
    save(slime(C('5ac85a')), 'Graphics', 'Battlers', 'Slime.png')
    save(bat(), 'Graphics', 'Battlers', 'Bat.png')
    save(mushroom(), 'Graphics', 'Battlers', 'Mushroom.png')
    for k in ['potion', 'elixir', 'herb', 'key', 'sword', 'staff', 'bow', 'shield', 'cap', 'coat', 'charm', 'smoke']:
        save(icon(k), 'Graphics', 'Icons', k.capitalize() + '.png')
    save(sparkle_sheet(), 'Graphics', 'Animations', 'Sparkle.png')
    save(battleback(), 'Graphics', 'Battlebacks', 'Meadow.png')
    for sub in ['Fogs', 'Panoramas', 'Pictures', 'Titles', 'Gameovers', 'Transitions', 'Windowskins']:
        os.makedirs(os.path.join(OUT, 'Graphics', sub), exist_ok=True)
    for sub in ['BGM', 'BGS', 'ME', 'SE']:
        os.makedirs(os.path.join(OUT, 'Audio', sub), exist_ok=True)
    json.dump(dict(tiles=tiles, autotiles=[n for n, _ in AUTOTILES], rows=sheet.height // 32),
              open(os.path.join(OUT, 'tiles.json'), 'w'), indent=1)


if __name__ == '__main__':
    main()
