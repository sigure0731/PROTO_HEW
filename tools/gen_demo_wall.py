# gen_demo_wall.py — デモ版の行き止まりブロック（1 マス）
#
# 「今はデモ版だからいけないよ。」を出す壁（DemoWallComponent）。
# 工事中の柵と同じ黄色と黒の斜めじまにして、ひと目で「通れない」と分かるようにする。
# 縦に積んで通路をふさぐので、上下に並べてもしまがつながるよう、しまの間隔はマスの高さを割り切る数にする
#
#   python tools/gen_demo_wall.py

import pixel
from pixel import S

# 黄色は旗の灯り（FLAG['lit']）と同じ。新しい色を増やさない
YELLOW = pixel.FLAG['lit']
YELLOW_LIGHT = pixel.FLAG['lit_light']
DARK = pixel.BLACK
DARK_LIGHT = (0x24, 0x3a, 0x38)

# しまの幅（ドット）。8 × 2 = 16 で 32 を割り切るので、積んだときに継ぎ目でずれない
STRIPE = 8

def shape(x, y):
    # 周囲 1 ドットは白いふちの場所
    return 1 <= x <= S - 2 and 1 <= y <= S - 2

def fill(x, y):
    is_yellow = ((x + y) // STRIPE) % 2 == 0

    # 上の 2 行だけ明るくして、板の厚みを出す。模様のばらつきは入れない（情報量を増やさない）
    if y <= 2:
        return YELLOW_LIGHT if is_yellow else DARK_LIGHT

    return YELLOW if is_yellow else DARK

def make():
    im = pixel.new()
    px = im.load()

    for y in range(S):
        for x in range(S):
            if shape(x, y):
                px[x, y] = fill(x, y) + (255,)

    return pixel.add_outline(im)

if __name__ == '__main__':
    tile = make()
    pixel.save(tile, 'tile_demo_wall.png')
    pixel.preview([tile, tile], 'preview_demo_wall.png')
