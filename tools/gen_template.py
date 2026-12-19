# gen_template.py — 新しい 1 マスのオブジェクトを作るときの雛形
#
# これをコピーして名前を変えて使う。
#   copy tools\gen_template.py tools\gen_mything.py
#   python tools/gen_mything.py
#
# 絵は 32 ドットで描いて、書き出しで 2 倍にする。
# 周囲 1 ドットは白いふちの場所なので、本体は 1〜30 に収める。

import pixel
from pixel import S, rd

# ------------------------------------------------------------ 色を決める
#
# 使い回せるものは pixel.py に置いてある。
# このオブジェクト専用の色だけここに書く

BODY  = (0x4a, 0x8f, 0xc9)
LIGHT = (0x8f, 0xc9, 0xef)
SHADE = (0x27, 0x55, 0x80)

# ------------------------------------------------------------ 形を決める

def shape(x, y):
    """ここが True のところに絵が入る。
    角を落として、四角すぎないようにしている例"""
    corner = 4
    if x + y < corner:                       return False
    if (S - 1 - x) + y < corner:             return False
    if x + (S - 1 - y) < corner:             return False
    if (S - 1 - x) + (S - 1 - y) < corner:   return False

    # 周囲 1 ドットはふちの場所として空けておく
    return 1 <= x <= S - 2 and 1 <= y <= S - 2

def fill(x, y):
    """その位置を何色で塗るか。
    上を明るく、下を暗くすると立体に見える"""
    if y < S * 0.35:
        return LIGHT

    if y > S * 0.75:
        return SHADE

    # ちらつかない程度にばらつきを入れる。
    # random ではなく rd を使うので、何度走らせても同じ絵になる
    return SHADE if rd(x, y, 1) > 0.88 else BODY

# ------------------------------------------------------------ 組み立て

def make():
    im = pixel.new()
    px = im.load()

    for y in range(S):
        for x in range(S):
            if shape(x, y):
                px[x, y] = fill(x, y) + (255,)

    # 白いふちは最後に足す。中身には触らない
    return pixel.add_outline(im)

if __name__ == '__main__':
    tile = make()
    pixel.save(tile, 'tile_template.png')

    # 主人公と並べて、情報量が多すぎないか確かめる
    pixel.preview([tile], 'preview_template.png')
