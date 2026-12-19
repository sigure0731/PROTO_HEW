# gen_dust.py — ダッシュの切り返しで足もとから上がる砂ぼこり
#
#   py -3 tools/gen_dust.py
#
# 出力（assets/）：
#   fx_dust.png  16 ドットの小さな煙の玉（32px で書き出す）。ゲームでは大きさを変えながら飛ばす
#
# 見た目２の色は build_look2.py が、この絵の形のまま色だけ置き換えて作る。
# 主人公より目立たないよう、色は 2 段だけ・模様なしにする

import math

import pixel

SIZE = 16

# 灰色は「土ぼこり」に見えるよう、ほんの少し黄みを足す（真っ灰だと煙や湯気に見える）
LIGHT = (0xec, 0xe8, 0xdc)
BODY  = (0xc4, 0xbe, 0xae)

# 4 つの丸を重ねて、もこもこした形にする。(中心 x, 中心 y, 半径)。周り 1 ドットはふちの場所
PUFFS = [(4.8, 9.6, 3.3), (11.2, 9.6, 3.3), (8.0, 6.4, 3.5), (8.0, 10.2, 3.4)]

def inside(x, y):
    return any(math.hypot(x + 0.5 - cx, y + 0.5 - cy) <= r for cx, cy, r in PUFFS)

def make():
    im = pixel.new(SIZE, SIZE)
    px = im.load()
    for y in range(SIZE):
        for x in range(SIZE):
            if not inside(x, y):
                continue
            # 上半分を明るくして、ふわっと浮いて見せる
            px[x, y] = (LIGHT if y < 8 else BODY) + (255,)
    return pixel.add_outline(im)

if __name__ == '__main__':
    dust = make()
    pixel.save(dust, 'fx_dust.png')

    # 主人公と並べて、大きさと目立ち方を確かめる
    pixel.preview([dust], 'preview_dust.png')
