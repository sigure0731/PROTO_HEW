# gen_crumble_floor.py — 消える床（岩の床）と、崩れるときに落ちる岩のかけら
#
#   py -3 tools/gen_crumble_floor.py
#
# 出力（assets/）：
#   tile_falling.png   消える床。石を 3 つ並べた岩の板（上 24px だけ。当たり判定と同じ高さ）
#   fx_rock.png        崩れるときに落ちる岩のかけら（大）
#   fx_rock2.png       同じく（小さめ、形違い）
#   tile_falling_fast.png         すぐ崩れる消える床。赤茶けた小石を 4 つ並べ、ひびを入れて脆そうに見せる
#   fx_rock_fast.png / fx_rock2_fast.png  そのかけら（同じ形で赤茶色）
#   preview_crumble_floor.png 確認用（主人公と並べたもの。ゲームでは使わない）
#
# 以前の消える床（gen_platform2.py にあった、ドーム 2 つの板）は「落ちる床」の絵だった。
# 消えるとき岩が崩れ落ちるように見せるため、石を組んだ板にして、かけらも同じ色にした。
# 見た目２の色は build_look2.py が、この絵の形のまま色だけ置き換えて作る（桃色＝乗れる面）。
# build_look2.py より先に走らせること。

import pixel
from pixel import S, rd

# ------------------------------------------------------------ 色
#
# 灰色の石。見た目２では build_look2.py がこの明るさの順に桃色の段へ置き換える

LIGHT = (0xb4, 0xbe, 0xc2)   # 上面の光っている所
BODY  = (0x7c, 0x88, 0x8e)   # 石の中身
DARK  = (0x4e, 0x58, 0x5e)   # 石の下の段

# 床の高さ（ドット）。当たり判定（上 24px = 12 ドット）にそろえる。
# いちばん外の白いふちを含めて 12 段なので、石の中身は 1〜10 段目
FLOOR_H = 12

# 1 マスに並べる石の左端と右端（x）。石の幅が少しずつ違うと、拾ってきた岩を並べたように見える。
# 石と石の間は 1 ドット空ける。そこに白いふちが入って、石が 1 つずつ分かれて見える
STONES = [(1, 10), (12, 20), (22, 30)]

# 石ごとの下の端（y）。そろえないと、下側がゴツゴツした岩に見える
STONE_BOTTOMS = [10, 9, 10]

# すぐ崩れる床。石の並びはふつうの床と同じにして、石ごとに斜めのひびを通し、「もうすぐ割れる」ように見せる。
# （最初は石を細く 4 つにしたが、歯や豆が並んでいるように見えた。
#   下にかけらをぶら下げたら茎に見えたのでやめた）
# 色は赤茶けた脆い石。見た目２では build_look2.py が RUST（さび色）の段へ置き換え、桃色の床と見分ける
FAST_STONES = STONES
FAST_STONE_BOTTOMS = STONE_BOTTOMS
FAST_LIGHT = (0xd6, 0xa0, 0x74)
FAST_BODY  = (0xa4, 0x6c, 0x48)
FAST_DARK  = (0x66, 0x3e, 0x2a)
FAST_CRACK = (0x30, 0x1c, 0x14)

# すぐ崩れる床の石に入れるひび（石の左端からの x, y）。上の光っている段の下から、石の下の端まで
# 一方向へ斜めに通す（稲妻の形）。途中で折り返すと「?」に見えた。
# 点ではなく線にする（ふつうの床で点を 2 つ打ったら顔に見えたため）
FAST_CRACK_PATH = [(2, 3), (3, 4), (3, 5), (4, 6), (5, 7), (5, 8), (6, 9)]

# ------------------------------------------------------------ 形

def make_floor(stones=STONES, bottoms=STONE_BOTTOMS, colors=(LIGHT, BODY, DARK), crack=None):
    light, body, dark = colors
    im = pixel.new()
    px = im.load()

    def put(x, y, c):
        px[x, y] = c + (255,)

    for k, (left, right) in enumerate(stones):
        for x in range(left, right + 1):
            # 下の端は列ごとに 1 ドットだけ上下させて、ゴツゴツさせる
            bottom = bottoms[k] - (1 if rd(k, x, 3) < 0.35 else 0)

            # 角を丸める。上は 1 ドット、下は 2 ドット（岩は下がすぼまって見える）
            top = 1
            if x in (left, right):
                top = 2
                bottom -= 2
            elif x in (left + 1, right - 1):
                bottom -= 1

            for y in range(top, bottom + 1):
                if y <= top + 1:
                    c = light
                elif y >= bottom - 1:
                    c = dark
                else:
                    c = body
                put(x, y, c)

        # ふつうの床は石の中に模様を入れない。影の点を 2 つ打ったら顔に見えたため（地形の中身は平らに）。
        # すぐ崩れる床だけ、ひびを 1 本入れる。左右の向きは石ごとに変える
        if crack is not None:
            color, path = crack
            flip = k % 2 == 1
            for dx, y in path:
                x = right - dx if flip else left + dx
                put(x, y, color)

    return pixel.add_outline(im)

# 岩のかけら。'#' 中身、'L' 光っている所、'D' 影
ROCK_ART = [
    "...####...",
    "..#LLL##..",
    ".#LL####D.",
    "#L######DD",
    "#L#######D",
    "########DD",
    ".######DD.",
    "..#DDDDD..",
]

ROCK2_ART = [
    "..###.",
    ".#LL##",
    "#L###D",
    "####DD",
    ".#DDD.",
]

def make_rock(art, colors=(LIGHT, BODY, DARK)):
    # ふちのぶん 1 ドット余白を取る
    w, h = len(art[0]) + 2, len(art) + 2
    size = max(w, h)
    im = pixel.new(size, size)
    px = im.load()
    ox, oy = (size - w) // 2 + 1, (size - h) // 2 + 1
    light, body, dark = colors
    colors = {'#': body, 'L': light, 'D': dark}

    for y, line in enumerate(art):
        for x, ch in enumerate(line):
            if ch in colors:
                px[ox + x, oy + y] = colors[ch] + (255,)

    return pixel.add_outline(im)

if __name__ == '__main__':
    floor = make_floor()
    pixel.save(floor, 'tile_falling.png')

    rock = make_rock(ROCK_ART)
    rock2 = make_rock(ROCK2_ART)
    pixel.save(rock, 'fx_rock.png')
    pixel.save(rock2, 'fx_rock2.png')

    fast_colors = (FAST_LIGHT, FAST_BODY, FAST_DARK)
    fast = make_floor(FAST_STONES, FAST_STONE_BOTTOMS, fast_colors, (FAST_CRACK, FAST_CRACK_PATH))
    pixel.save(fast, 'tile_falling_fast.png')
    fast_rock = make_rock(ROCK_ART, fast_colors)
    fast_rock2 = make_rock(ROCK2_ART, fast_colors)
    pixel.save(fast_rock, 'fx_rock_fast.png')
    pixel.save(fast_rock2, 'fx_rock2_fast.png')

    # 主人公と並べて、情報量が多すぎないか確かめる
    pixel.preview([floor, fast, rock.resize((S, S)), fast_rock.resize((S, S))], 'preview_crumble_floor.png')
