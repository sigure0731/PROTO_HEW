# gen_start_flag.py — スタート地点の旗（1 マス）
#
# ゴールに触れたあと、クリア演出が終わるとここへ飛ぶ（StartPointComponent）。
# チェックポイントの旗・ゴールの市松の旗と並んでも見分けられるよう、
# 緑の旗に右向きの三角（「ここから進む」）を入れる。
# 形はチェックポイントの旗（gen_objects.py の flag_tile）とポールの位置・旗の大きさをそろえ、
# はためかせない（置いてあるだけの目印なので、動かして目を引く必要はない）
#
#   python tools/gen_start_flag.py
#
# 見た目２の絵は build_look2.py が、これを色だけ置き換えて作る

import pixel
from pixel import S

# 旗の緑はすり抜け床の緑（ONEWAY）と同じ。新しい色を増やさない
BODY = pixel.ONEWAY['body']
SHADE = pixel.ONEWAY['shade']
ARROW = pixel.FLAG['lit_light']
POLE = pixel.FLAG['pole']
POLE_LITE = pixel.FLAG['pole_lite']

# チェックポイントの旗と同じ並び：ポールは x 6〜8、旗は x 9〜25・y 4〜16
POLE_X = (6, 8)
FLAG_X = (9, 25)
FLAG_Y = (4, 16)

# 三角の位置。旗の真ん中より少し左（ポール寄り）に置き、右へ向ける
ARROW_LEFT = 13
ARROW_MID_Y = 10
ARROW_LEN = 7

def in_arrow(x, y):
    dx = x - ARROW_LEFT
    if not (0 <= dx < ARROW_LEN):
        return False
    # 左端がいちばん高く、右へ行くほど細くなる
    half = (ARROW_LEN - 1 - dx) * 5 // (ARROW_LEN - 1)
    return abs(y - ARROW_MID_Y) <= half

def make():
    im = pixel.new()
    px = im.load()

    for y in range(S):
        for x in range(S):
            # ポールは下のふちがマスの下端（31 行目）に来るまで伸ばす。
            # チェックポイントの旗は下が 1 ドット空いて浮いて見えたので、書き出し後に 2px 下げている（save_flag）。
            # こちらは最初から下端まで描いておく
            if POLE_X[0] <= x <= POLE_X[1] and 2 <= y <= S - 2:
                px[x, y] = (POLE_LITE if x == POLE_X[0] + 1 else POLE) + (255,)
            elif FLAG_X[0] <= x <= FLAG_X[1] and FLAG_Y[0] <= y <= FLAG_Y[1]:
                if in_arrow(x, y):
                    color = ARROW
                elif y == FLAG_Y[1] - 1:
                    # 下の 1 行だけ暗くして、布の厚みを出す（いちばん下の行は暗い線になるので、その 1 つ上）
                    color = SHADE
                else:
                    color = BODY
                px[x, y] = color + (255,)

    # ほかの旗と同じく、形のいちばん外側の 1 ドットを暗い線にする（その外に白いふちが付く）
    filled = {(x, y) for y in range(S) for x in range(S) if px[x, y][3] > 0}

    for (x, y) in filled:
        if any((x + dx, y + dy) not in filled for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1))):
            px[x, y] = pixel.BLACK + (255,)

    return pixel.add_outline(im)

if __name__ == '__main__':
    tile = make()
    pixel.save(tile, 'tile_start.png')
    # チェックポイントの旗・ゴールと並べて、見分けられるか確かめる
    pixel.preview([tile, 'flag.png', 'tile_goal.png'], 'preview_start_flag.png')
