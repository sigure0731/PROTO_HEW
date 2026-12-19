# gen_spike_trap.py — 針の罠ブロック（1 マス）。踏むと、上から針が出てくる
#
#   py -3 tools/gen_spike_trap.py
#
# 出力（assets/）：
#   tile_spike_trap.png      ブロック本体（パレットのアイコンも兼ねる）
#   tile_spike_trap_fast.png 針が速く出る罠。ふつうの罠の上位版に見えるよう、
#                            黒っぽい鋼に金の縁取りと、上向きの二重矢印（速く出る）を入れる
#   preview_spike_trap.png 確認用（主人公と並べたもの。ゲームでは使わない）
#
# 出てくる針は、ふつうの針（tile_spike.png）をそのまま使う（SpikeTrapComponent）。
# 見た目２の色は build_look2.py が、この絵の形のまま色だけ置き換えて作る。
#
# 「乗れる地面」に見えつつ、普通の地面ではないと分かるように、
# 上面に針の出てくる穴を 2 つ開け、穴のふちだけ針と同じ赤を差す

import pixel
from pixel import S

# ------------------------------------------------------------ 色
#
# 本体は針の台座（gen_objects.py の BASE_BODY）と同じ灰青。針とひと組に見せる

LIGHT = (0x6d, 0x8c, 0x93)   # 上面
BODY  = (0x33, 0x4a, 0x50)   # 中身
SHADE = (0x24, 0x34, 0x3a)   # 下の段・角の影
HOLE  = (0x0c, 0x14, 0x18)   # 穴の中
WARN  = (0xe0, 0x5a, 0x4a)   # 穴のふち（針の赤）

# 穴の左端の列。針の絵（tile_spike.png、2 本の山）の山の真下に来るようにする。
# 山は 32 ドットのうち 2〜15 列目と 16〜29 列目で、てっぺんは 6〜9 列目と 22〜25 列目
HOLE_COLUMNS = [6, 22]
HOLE_WIDTH = 4

# 速い罠の色。本体を暗くして重たく、金で「格上」に見せる。
# 穴のふちの赤はふつうの罠と同じ（針の色とそろえ、危ないことは同じだと分かるように）
FAST_BODY  = (0x22, 0x2c, 0x36)   # 中身
FAST_SHADE = (0x16, 0x1c, 0x24)   # 下の段・角の影
FAST_GOLD  = (0xf2, 0xc1, 0x4e)   # 上面の縁取り・矢印
FAST_GOLD_DARK = (0xb0, 0x7a, 0x1e)   # 上面の縁取りの下の段

# 上向きの二重矢印の頂点（中央 2 ドットの左側の列と、上の矢印の行）と、矢印どうしの間
ARROW_X = S // 2 - 1
ARROW_TOP = 10
ARROW_GAP = 6
ARROW_ARM = 5

# ------------------------------------------------------------ 形

def make():
    im = pixel.new()
    px = im.load()

    def put(x, y, c):
        px[x, y] = c + (255,)

    # 本体：周り 1 ドットはふちの場所として空ける
    for y in range(1, S - 1):
        for x in range(1, S - 1):
            if y <= 4:
                c = LIGHT
            elif y >= S - 5 or x >= S - 4:
                c = SHADE
            else:
                c = BODY
            put(x, y, c)

    # 上面の穴。2 行の深さで、両わきに赤を 1 ドットずつ
    for cx in HOLE_COLUMNS:
        for x in range(cx, cx + HOLE_WIDTH):
            for y in (2, 3):
                put(x, y, HOLE)
        put(cx - 1, 3, WARN)
        put(cx + HOLE_WIDTH, 3, WARN)

    # 中ほどに横の継ぎ目を 1 本入れて、石を組んだブロックに見せる
    for x in range(2, S - 4):
        put(x, 17, SHADE)

    return pixel.add_outline(im)

def make_fast():
    im = pixel.new()
    px = im.load()

    def put(x, y, c):
        px[x, y] = c + (255,)

    # 本体。上面だけ金にして、ふつうの罠（灰青の上面）と並べても一目で違うようにする
    for y in range(1, S - 1):
        for x in range(1, S - 1):
            if y <= 3:
                c = FAST_GOLD
            elif y == 4:
                c = FAST_GOLD_DARK
            elif y >= S - 5 or x >= S - 4:
                c = FAST_SHADE
            else:
                c = FAST_BODY
            put(x, y, c)

    # 上面の穴。位置はふつうの罠と同じ（出てくる針が同じなので）
    for cx in HOLE_COLUMNS:
        for x in range(cx, cx + HOLE_WIDTH):
            for y in (2, 3):
                put(x, y, HOLE)
        put(cx - 1, 3, WARN)
        put(cx + HOLE_WIDTH, 3, WARN)

    # 上向きの二重矢印。「針が上へ速く出る」の印。太さ 2 ドット
    for top in (ARROW_TOP, ARROW_TOP + ARROW_GAP):
        for i in range(ARROW_ARM):
            for dy in (0, 1):
                put(ARROW_X - i, top + i + dy, FAST_GOLD)
                put(ARROW_X + 1 + i, top + i + dy, FAST_GOLD)

    return pixel.add_outline(im)

if __name__ == '__main__':
    tile = make()
    pixel.save(tile, 'tile_spike_trap.png')

    fast = make_fast()
    pixel.save(fast, 'tile_spike_trap_fast.png')

    # 主人公と並べて、情報量が多すぎないか確かめる
    pixel.preview([tile, fast], 'preview_spike_trap.png')
