# gen_ghost_cyan.py — ダッシュの残像（水色）。加速しているときは虹色（player_ghost_r など）
#
#   py -3 tools/gen_ghost_cyan.py
#
# 出力：
#   assets/player/player_ghost_c.png         見た目１（キツネ）
#   assets/look2/player/dango_ghost_c.png    見た目２（ダンゴムシ）
#
# 通常の残像（player_ghost.png / dango_ghost.png、白の 4 段階）の色を、
# 段階ごとに水色の 4 段階へ 1 対 1 で置き換えて作る。
#
# build_fox.py の RAMPS に足して走らせ直す方法は使わない。
# build_fox.py は今のキツネの絵をそのまま再現しなくなっていて、
# 走らせるとキツネの絵が全部書き換わってしまうため（2026-12 に確認）。
# 置き換えは段階ごとの完全一致なので、形も明るさの並びも元の残像と同じになる。

import os
import sys

from PIL import Image

import pixel

# 元の残像の 4 段階（build_fox.py / build_dango.py の RAMPS[''] と同じ）
WHITE_RAMP = [(205, 205, 255), (236, 236, 255), (243, 243, 255), (249, 249, 255)]

# 水色の 4 段階。暗い → 明るいの順で、元の段階と同じ位置に入る。
# オーブ（gen_dash_orb.py）の水色と同じ系統
CYAN_RAMP = [(30, 120, 170), (56, 166, 214), (120, 212, 240), (186, 240, 255)]

def recolor(src, dst):
    im = Image.open(src).convert('RGBA')
    px = im.load()
    w, h = im.size
    for y in range(h):
        for x in range(w):
            r, g, b, a = px[x, y]
            if a == 0:
                continue
            key = (r, g, b)
            if key not in WHITE_RAMP:
                sys.exit('想定していない色 %s が %s にある（%d, %d）' % (key, src, x, y))
            # 色つきの残像はほかの色（_b など）と同じく不透明にする
            px[x, y] = CYAN_RAMP[WHITE_RAMP.index(key)] + (255,)
    im.save(dst)
    print('  →', os.path.relpath(dst, pixel.ROOT), im.size)

if __name__ == '__main__':
    recolor(pixel.asset('player', 'player_ghost.png'),
            pixel.asset('player', 'player_ghost_c.png'))
    recolor(pixel.asset('look2', 'player', 'dango_ghost.png'),
            pixel.asset('look2', 'player', 'dango_ghost_c.png'))
