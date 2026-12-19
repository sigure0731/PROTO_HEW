# gen_gravity.py — 重力つきのばね・重力つきの壊れる壁
#
#   py -3 tools/gen_gravity.py
#
# 下に支えが無くなると落ちてくるもの（GravityBodyComponent）の絵。
# ふつうのばね（gen_spring.py）・壊れる壁（gen_objects.py、見た目２は build_look2.py）の絵を土台にして、
# 「下へ落ちる」印の下向きの山形（∨）を描き足す。土台の絵を読むので、それらより後に走らせること。
# 見た目１・見た目２の両方を作る。
#
# 速く出る針の罠（gen_spike_trap.py）の上向きの二重矢印と対になる印にしてある。
#
# 出力（assets/ と assets/look2/）：
#   tile_breakable_gravity.png      重力つきの壊れる壁。真ん中に下向きの二重の山形
#   tile_spring_gravity.png         重力つきのばね（3 コマ。コマの並びは tile_spring.png と同じなので JSON は共通）
#                                   土台を重りの色にして、下向きの山形を入れる
#   tile_spring_gravity_icon.png    そのパレット用（待機の 1 コマ）

import os
from PIL import Image

import pixel
from pixel import S

# 見た目ごとの色。
#   mark：山形の色。見た目１は金（速い針の罠の矢印と同じ）、見た目２は橙の壁に映える暗い青緑
#   weight_top / weight：ばねの土台（重り）の上の段と中身
COLORS = {
    '': {
        'mark': (0xf2, 0xc1, 0x4e),
        'spring_mark': (0xf2, 0xc1, 0x4e),
        'weight_top': (0x6a, 0x6a, 0x7a),
        'weight': (0x40, 0x40, 0x4e),
    },
    'look2': {
        'mark': (0x0f, 0x45, 0x41),
        'spring_mark': (0xf6, 0xa6, 0x48),
        'weight_top': (0x0f, 0x45, 0x41),
        'weight': (0x06, 0x21, 0x20),
    },
}

# 壊れる壁に描く二重の山形。上の山形の上端の行と、2 つの間（行）、腕の長さ（ドット）
WALL_MARK_TOP = 9
WALL_MARK_GAP = 6
WALL_MARK_ARM = 5

# ばねの土台（重り）の範囲（32 ドットのコマの中）。gen_spring.py の土台と同じ場所
SPRING_BASE_LEFT, SPRING_BASE_RIGHT = 6, 25
SPRING_BASE_TOP, SPRING_BASE_BOTTOM = 27, 30

# ばねの土台に描く山形（左上からの x, y）。幅 8、高さ 3 の∨
SPRING_MARK = [(12, 27), (13, 27), (18, 27), (19, 27),
               (13, 28), (14, 28), (17, 28), (18, 28),
               (14, 29), (15, 29), (16, 29), (17, 29)]

def load_small(folder, name):
    im = Image.open(os.path.join(folder, name)).convert('RGBA')
    return im.resize((im.width // pixel.SCALE, im.height // pixel.SCALE), Image.NEAREST)

def make_wall(src, colors):
    out = src.copy()
    px = out.load()
    for top in (WALL_MARK_TOP, WALL_MARK_TOP + WALL_MARK_GAP):
        for i in range(WALL_MARK_ARM):
            for dy in (0, 1):
                left = S // 2 - WALL_MARK_ARM + i
                right = S // 2 - 1 + WALL_MARK_ARM - i
                px[left, top + i + dy] = colors['mark'] + (255,)
                px[right, top + i + dy] = colors['mark'] + (255,)
    return out

def make_spring(sheet, colors):
    out = sheet.copy()
    px = out.load()
    for f in range(sheet.width // S):
        ox = f * S
        for y in range(SPRING_BASE_TOP, SPRING_BASE_BOTTOM + 1):
            for x in range(SPRING_BASE_LEFT, SPRING_BASE_RIGHT + 1):
                c = colors['weight_top'] if y == SPRING_BASE_TOP else colors['weight']
                px[ox + x, y] = c + (255,)
        for x, y in SPRING_MARK:
            px[ox + x, y] = colors['spring_mark'] + (255,)
    return out

def make(where):
    folder = pixel.asset(where) if where else pixel.ASSETS
    colors = COLORS[where]

    wall = make_wall(load_small(folder, 'tile_breakable.png'), colors)
    spring = make_spring(load_small(folder, 'tile_spring.png'), colors)

    pixel.save(wall, 'tile_breakable_gravity.png', where=folder)
    pixel.save(spring, 'tile_spring_gravity.png', where=folder)
    pixel.save(spring.crop((0, 0, S, S)), 'tile_spring_gravity_icon.png', where=folder)
    return wall, spring.crop((0, 0, S, S))

if __name__ == '__main__':
    tiles = []
    for where in ('', 'look2'):
        tiles += make(where)

    # 主人公と並べて、情報量が多すぎないか確かめる
    pixel.preview(tiles, 'preview_gravity.png')
