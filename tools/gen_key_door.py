# gen_key_door.py — 鍵と、鍵で開く扉
#
#   py -3 tools/gen_key_door.py
#
# 出力（assets/）：
#   tile_key.png    鍵（1 マス）。触れると拾ってプレイヤーについてくる
#   tile_door.png   扉（1 マス、通れない）。鍵を持って触れると消える
#   preview_key_door.png（tools/）  確認用（主人公と並べたもの）
#
# 鍵と扉の鍵穴の板は同じ金色にして、「この鍵でこれが開く」と結びつくようにする。
# 扉は縦に積んで使う（床から天井まで）。上下にそのまま並べても継ぎ目が目立たないよう、
# 枠は左右だけ太くして、上下は細い線にしてある。

import pixel
from pixel import S, BLACK

# ------------------------------------------------------------ 色

# 鍵と鍵穴の板。ゴールの旗と同じ金色（pixel.FLAG）にして「大事な物」と分かるようにする
GOLD       = pixel.FLAG['lit']
GOLD_LIGHT = pixel.FLAG['lit_light']
GOLD_SHADE = (0xc8, 0x8e, 0x1e)

# 扉の板。地形（青緑）や壊れる壁（紫）と見分けがつくよう、木の茶色にする
WOOD       = (0x9a, 0x5e, 0x34)
WOOD_LIGHT = (0xbe, 0x80, 0x4c)
WOOD_SHADE = (0x6e, 0x3e, 0x22)
FRAME      = (0x5a, 0x30, 0x1a)

# ------------------------------------------------------------ 鍵

def key():
    im = pixel.new()
    px = im.load()

    def put(x, y, col):
        px[x, y] = col + (255,)

    # 頭の輪：中心 (10, 16)、外の半径 6、穴の半径 2.5。左上を明るく、右下を暗くして立体に見せる
    cx, cy = 10, 16
    for y in range(S):
        for x in range(S):
            d2 = (x - cx) ** 2 + (y - cy) ** 2
            if 2.5 ** 2 < d2 <= 6.2 ** 2:
                if x - cx + y - cy < -3:
                    put(x, y, GOLD_LIGHT)
                elif x - cx + y - cy > 4:
                    put(x, y, GOLD_SHADE)
                else:
                    put(x, y, GOLD)

    # 軸：頭の右から右端の手前まで。上 1 行を明るく、下 1 行を暗く
    for x in range(16, 27):
        put(x, 15, GOLD_LIGHT)
        put(x, 16, GOLD)
        put(x, 17, GOLD_SHADE)

    # 歯：軸の先から下へ 2 本。長さを変えて、鍵らしい形にする
    for x, length in ((25, 5), (26, 5), (21, 3), (22, 3)):
        for y in range(18, 18 + length):
            put(x, y, GOLD if x % 2 else GOLD_SHADE)

    return finish(im)

# ------------------------------------------------------------ 扉

def door():
    im = pixel.new()
    px = im.load()

    def put(x, y, col):
        px[x, y] = col + (255,)

    # 1 マスいっぱいの板（周り 1 ドットは白いふちの場所）
    for y in range(1, S - 1):
        for x in range(1, S - 1):
            put(x, y, WOOD)

    # 縦の板の継ぎ目。3 枚の板を並べたように見せる
    for x in (11, 20):
        for y in range(1, S - 1):
            put(x, y, WOOD_SHADE)
            put(x + 1, y, WOOD_LIGHT)

    # 左右の太い枠（3 ドット）と、上下の細い線（1 ドット）。
    # 上下を細くするのは、縦に積んだときに 1 枚の大きな扉に見せるため
    for y in range(1, S - 1):
        for x in (1, 2, 3, S - 4, S - 3, S - 2):
            put(x, y, FRAME)
    for x in range(1, S - 1):
        put(x, 1, FRAME)
        put(x, S - 2, FRAME)

    # 鍵穴の板：真ん中に金色の板（8 × 10）、中に黒い鍵穴
    for y in range(11, 21):
        for x in range(12, 20):
            put(x, y, GOLD)
    for x in range(12, 20):
        put(x, 11, GOLD_LIGHT)
        put(x, 20, GOLD_SHADE)

    # 鍵穴：丸（2 × 2）の下に細い切れ込み
    for x, y in ((15, 13), (16, 13), (15, 14), (16, 14), (15, 15), (16, 15), (15, 16), (16, 16), (15, 17), (16, 17)):
        put(x, y, BLACK)
    for x in (14, 17):
        put(x, 14, BLACK)

    return finish(im)

def finish(im):
    """ほかのオブジェクトと同じく、外側 1 ドットを暗い線にしてから白いふちを足す"""
    px = im.load()
    w, h = im.size
    edge = []
    for y in range(h):
        for x in range(w):
            if px[x, y][3] == 0:
                continue
            for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                nx, ny = x + dx, y + dy
                if not (0 <= nx < w and 0 <= ny < h) or px[nx, ny][3] == 0:
                    edge.append((x, y))
                    break
    for x, y in edge:
        px[x, y] = BLACK + (255,)
    return pixel.add_outline(im)

if __name__ == '__main__':
    k = key()
    d = door()
    pixel.save(k, 'tile_key.png')
    pixel.save(d, 'tile_door.png')

    # 確認用：鍵、扉を 2 枚縦に積んだもの（継ぎ目の見え方）、主人公
    stack = pixel.new(S, S * 2)
    stack.paste(d, (0, 0), d)
    stack.paste(d, (0, S), d)
    pixel.preview([k, d, stack], 'preview_key_door.png')
