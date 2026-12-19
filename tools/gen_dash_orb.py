# gen_dash_orb.py — ダッシュのオーブ（取るとダッシュが使えるようになる）と、その台座
#
#   py -3 tools/gen_dash_orb.py
#
# 出力（assets/）：
#   tile_dash_orb.png / tile_dash_orb.json  4 コマ横並び（光がふくらんで縮む・きらめきが回る）
#   tile_dash_orb_icon.png                   エディタのパレット用（1 コマ目）
#   tile_dash_shrine.png                     台座（1 マス）。オーブの下に置いて「特別な物」だと見せる
#   preview_dash_orb.png                     確認用（主人公と並べたもの。ゲームでは使わない）
#
# 色は水色。加速したときの残像（player_ghost_c / dango_ghost_c）と同じ系統にして、
# 「このオーブ ＝ 速く走る力」と色で結びつける。
# ふわふわ上下に浮くのはゲーム側（DashOrbComponent）で動かす。絵は止まったまま光だけ動く。

import json
import math

import pixel
from pixel import S, rd

# ------------------------------------------------------------ 色

CYAN_HI   = (0xe6, 0xfc, 0xff)
CYAN_LT   = (0x9c, 0xf0, 0xff)
CYAN      = (0x4c, 0xd4, 0xf4)
CYAN_DK   = (0x1c, 0x8c, 0xc0)
CYAN_DEEP = (0x10, 0x56, 0x8a)

STONE_HI = (0x9a, 0xa8, 0xb4)
STONE    = (0x6a, 0x78, 0x86)
STONE_SH = (0x42, 0x4e, 0x5a)

# ------------------------------------------------------------ オーブ

CX, CY = 15.5, 15.5
CORE_R = 7.0

def orb_frame(i, count):
    im = pixel.new()
    px = im.load()

    def put(x, y, c):
        if 0 <= x < S and 0 <= y < S:
            px[x, y] = c + (255,)

    # 玉：左上から光が当たっている球。中心からのずれで色を分ける
    for y in range(S):
        for x in range(S):
            dx, dy = x - CX, y - CY
            d = math.hypot(dx, dy)
            if d > CORE_R:
                continue
            # 光源（左上）にどれだけ向いているか
            lit = (-dx - dy) / (CORE_R * 1.42)
            if d < 2.2 and dx < 0 and dy < 0:
                c = CYAN_HI
            elif lit > 0.35:
                c = CYAN_LT
            elif lit > -0.35:
                c = CYAN
            elif d > CORE_R - 1.3:
                c = CYAN_DEEP
            else:
                c = CYAN_DK
            put(x, y, c)

    # 玉の中に右向きの二重の山（»）。ダッシュの力だと分かる印。
    # 向きは右に固定（左に進むときも絵は反転しない）
    for k, ox in enumerate((-2, 1)):
        for t in range(3):
            put(int(CX + ox + t - 1), int(CY) - 2 + t, CYAN_HI)
            put(int(CX + ox + t - 1), int(CY) + 2 - t, CYAN_HI)

    im = pixel.add_outline(im)
    px = im.load()

    # 光の輪：ふちの外に、点線の輪。コマごとに少し回し、半径をふくらませて「脈打つ光」に見せる。
    # ふちを付けた後に描くので、輪の点には白いふちが付かない（付けるとうるさくなる）
    ring_r = 10.5 + (1.0 if i in (1, 2) else 0.0)
    dots = 16
    for n in range(dots):
        if (n + i) % 2:
            continue
        a = 2 * math.pi * (n / dots) + i * (math.pi / dots / 2)
        put(int(round(CX + ring_r * math.cos(a))), int(round(CY + ring_r * math.sin(a))), CYAN_LT)

    # きらめき：十字の小さな星を 2 つ、対角に。コマごとに回る
    for n in range(2):
        a = i * (math.pi / 2 / count) * 2 + n * math.pi + math.pi / 4
        sx = int(round(CX + 13.0 * math.cos(a)))
        sy = int(round(CY + 13.0 * math.sin(a)))
        put(sx, sy, CYAN_HI)
        if i % 2 == 0:
            for ddx, ddy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                put(sx + ddx, sy + ddy, CYAN_LT)

    return im

# ------------------------------------------------------------ 台座
#
# 石の台。正面に、オーブと同じ水色で » の印が光っている。
# 下から：土台（4 行）・柱（6 行）・天板（3 行）。地面に置く前提で、下端はマスの下端にそろえる

def shrine():
    im = pixel.new()
    px = im.load()

    def put(x, y, c):
        px[x, y] = c + (255,)

    # 天板（18〜20 行目）
    for y in range(18, 21):
        for x in range(4, 28):
            put(x, y, STONE_HI if y == 18 else STONE_SH if y == 20 else STONE)
    # 天板の上面の光の線：オーブがここから力を受けているように見せる
    for x in range(8, 24):
        put(x, 18, CYAN_LT)

    # 柱（21〜26 行目）
    for y in range(21, 27):
        for x in range(8, 24):
            c = STONE_SH if x in (8, 23) else STONE
            if c is STONE and rd(x, y, 7) > 0.9:
                c = STONE_SH
            put(x, y, c)

    # 正面の » の印
    for ox in (-2, 2):
        for t in range(3):
            put(14 + ox + t, 22 + t, CYAN)
            put(14 + ox + t, 26 - t, CYAN)
    # 印の真ん中の行を明るく（光っている芯）
    put(14 - 2 + 2, 24, CYAN_HI)
    put(14 + 2 + 2, 24, CYAN_HI)

    # 土台（27〜30 行目）
    for y in range(27, 31):
        for x in range(5, 27):
            put(x, y, STONE_HI if y == 27 else STONE)

    return pixel.add_outline(im)

def write_json(name, count):
    """AnimatorComponent が読むコマの並び（gen_spring.py と同じ形）"""
    size = S * pixel.SCALE
    frames = {}
    for i in range(count):
        frames['f%02d' % i] = {
            "frame": {"x": i * size, "y": 0, "w": size, "h": size},
            "rotated": False, "trimmed": False,
            "spriteSourceSize": {"x": 0, "y": 0, "w": size, "h": size},
            "sourceSize": {"w": size, "h": size}}
    doc = {"frames": frames,
           "meta": {"app": "g", "version": "1.0", "image": name + ".png",
                    "format": "RGBA8888", "size": {"w": size * count, "h": size}, "scale": "1"}}
    with open(pixel.asset(name + '.json'), 'w', encoding='utf-8') as f:
        json.dump(doc, f, ensure_ascii=False, indent=1)

if __name__ == '__main__':
    COUNT = 4
    frames = [orb_frame(i, COUNT) for i in range(COUNT)]

    sheet = pixel.new(S * COUNT, S)
    for i, f in enumerate(frames):
        sheet.paste(f, (i * S, 0))

    pixel.save(sheet, 'tile_dash_orb.png')
    write_json('tile_dash_orb', COUNT)
    pixel.save(frames[0], 'tile_dash_orb_icon.png')

    base = shrine()
    pixel.save(base, 'tile_dash_shrine.png')

    # 主人公と並べて、情報量が多すぎないか確かめる
    pixel.preview(frames + [base], 'preview_dash_orb.png')
