# gen_hidden_cracked.py — ひびの入った隠しブロック
#
#   py -3 tools/gen_hidden_cracked.py
#
# 地形のオートタイル（tile_ground_auto.png）の上に、うっすらとひびを描き足したもの。
# よく見れば「ここは壊せそう」と分かる隠しブロックとして使う。
#
# ひびはブロックの全体（中身まるごと）に入れる。
# 以前は「隣にブロックが無い面」の縁にだけ入れていたが、埋まった所のブロックが
# ふつうの地形と見分けられず分かりにくかったので、全体にひびが走るようにした。
# 形はコマ（隣の詰まり方）ごとに少し変えて、並べたときに同じ模様が続かないようにする。
#
# 絵は地形のシートをそのまま土台にするので、地形を描き直したら（gen_grass.py / build_look2.py）
# こちらも走らせ直すこと。見た目１・見た目２の両方を作る。
#
# 出力：
#   assets/tile_hidden_cracked_auto.png        オートタイル（地形と同じ 8 × 6 の並び）
#   assets/tile_hidden_cracked.png             パレットのアイコン（四方が空いたコマ）
#   assets/tile_hidden.png                     ふつうの隠しブロックのパレットのアイコン。
#                                              地形の四方が空いたコマに、点線の枠と「?」を描いたもの。
#                                              地面と同じ見た目にして、置けば地面に見えることを伝える
#   assets/look2/ の同じ名前                    見た目２
#   tools/preview_hidden_cracked.png           確認用（地形にはめ込み、主人公と並べたもの）

import os
from PIL import Image

import pixel
from pixel import S, rd, UP, RIGHT, DOWN, LEFT

# ひびの濃さ。元の色にこの割合を掛けて暗くする。
# 最初は 0.62 にしたが、うっすらしすぎて気づけなかったので濃くした
CRACK_DARK = 0.38

# ひびの片側に入れる明るい線の強さ（元の色に掛ける）。
# 見た目２の地形の中身は暗く、暗くするだけでは差が出にくいので、明るい縁を添えて割れ目を立たせる
CRACK_LIGHT = 1.45

# ひびが走る範囲（32 ドットのコマの中）。
# 上は 7 段目から。見た目１は空いた上面に草が生えているので、草の上にひびを描かない。
# 左右と下は 3 ドット空けて、いちばん外のふちを切らない（ふちまで切ると輪郭が欠けて目立つ）
CRACK_TOP, CRACK_BOTTOM = 7, S - 4
CRACK_LEFT, CRACK_RIGHT = 3, S - 4

# ひびが始まりの線からずれてよい幅（ドット）。
# 制限しないと、ずれが積み重なってコマの端まで流れ、ひびが縁に沿ってしまった
CRACK_BAND = 3

def walk(start, length, step, drift_axis, seed, mask):
    """start から step の向きへ length 歩く折れ線。1 歩ごとに drift_axis の向きへ -1/0/+1 ずれる"""
    x, y = start
    base = start[drift_axis]
    points = []
    for n in range(length):
        points.append((x, y))
        r = rd(mask, seed, n)
        # まっすぐな所が続くと「+」の記号に見えるので、半分以上の歩でずらしてギザギザにする
        d = -1 if r < 0.3 else (1 if r > 0.7 else 0)
        if d == 0 and n % 3 == 2:
            d = 1 if rd(mask, seed, n, 7) > 0.5 else -1
        # 帯からはみ出しそうなら、戻る向きにする
        if abs((x, y)[drift_axis] + d - base) > CRACK_BAND:
            d = -d
        x += step[0] + (d if drift_axis == 0 else 0)
        y += step[1] + (d if drift_axis == 1 else 0)
        x = max(CRACK_LEFT, min(CRACK_RIGHT, x))
        y = max(CRACK_TOP, min(CRACK_BOTTOM, y))
    return points

def crack_points(mask):
    """コマ全体に入れるひびの点（ドット座標）。形はコマごとに rd で決める（走らせるたびに変わらない）"""
    points = []

    # 横に走る太いひび。左端から右端まで
    main_y = 13 + int(rd(mask, 1) * 8)
    main = walk((CRACK_LEFT, main_y), CRACK_RIGHT - CRACK_LEFT + 1, (1, 0), 1, 11, mask)
    points += main

    # 縦に走るひび。上から、横のひびを越えて下の方まで
    v_x = 9 + int(rd(mask, 2) * 14)
    points += walk((v_x, CRACK_TOP), 18 + int(rd(mask, 3) * 4), (0, 1), 0, 12, mask)

    # 横のひびから斜めに分かれる短い枝を 2 本
    for k, seed in ((0, 13), (1, 14)):
        bx, by = main[5 + int(rd(mask, 4, k) * (len(main) - 10))]
        dy = -1 if k == 0 else 1
        dx = 1 if rd(mask, 5, k) > 0.5 else -1
        points += walk((bx + dx, by + dy), 5, (dx, dy), 0, seed, mask)

    # 左右反転してばらけさせる
    if rd(mask, 6) > 0.5:
        points = [(S - 1 - x, y) for x, y in points]
    return points

def crack(tile, mask):
    """地形の 1 コマ（32 ドット）の全体にひびを描く"""
    out = tile.copy()
    px = out.load()
    points = crack_points(mask)
    dark = set(points)

    def is_body(x, y):
        # 透明な所と、見た目１の白いふちには描かない
        r, g, b, a = px[x, y]
        return a != 0 and (r, g, b) != (255, 255, 255)

    # 明るい縁は、割れ目の右下側（光が左上から当たったときに割れ目の向こう側の縁が光る向き）
    for x, y in points:
        for lx, ly in ((x + 1, y), (x, y + 1)):
            if (lx, ly) in dark or not (0 <= lx < S and 0 <= ly < S) or not is_body(lx, ly):
                continue
            r, g, b, a = px[lx, ly]
            px[lx, ly] = (min(255, int(r * CRACK_LIGHT)), min(255, int(g * CRACK_LIGHT)), min(255, int(b * CRACK_LIGHT)), a)

    for x, y in dark:
        if not is_body(x, y):
            continue
        r, g, b, a = px[x, y]
        px[x, y] = (int(r * CRACK_DARK), int(g * CRACK_DARK), int(b * CRACK_DARK), a)
    return out

def cracked_sheet(ground_sheet):
    """地形のシート（2 倍で書き出したもの）から、ひび入りのシートを作る"""
    small = ground_sheet.resize((ground_sheet.width // pixel.SCALE, ground_sheet.height // pixel.SCALE), Image.NEAREST)
    out = small.copy()
    cols = small.width // S
    for i, mask in enumerate(pixel.autotile_order()):
        box = ((i % cols) * S, (i // cols) * S, (i % cols + 1) * S, (i // cols + 1) * S)
        out.paste(crack(small.crop(box), mask), box[:2])
    return out

def frame(sheet, mask):
    i = pixel.autotile_order().index(pixel.canon(mask))
    cols = sheet.width // S
    return sheet.crop(((i % cols) * S, (i // cols) * S, (i % cols + 1) * S, (i // cols + 1) * S))

# ふつうの隠しブロックのアイコンに描く印の色。地面のアイコン（パレットの「地面」）と見分けるため。
# 見た目１は以前のアイコン（gen_grass.py にあったもの）と同じ紫、見た目２は背景に映える明るい橙
HIDDEN_MARK = {'': (0xff, 0x4f, 0xd0), 'look2': (0xff, 0xd6, 0x8a)}

def hidden_icon(ground_frame, where):
    """四方が空いた地形のコマに、点線の枠と「?」を描く"""
    icon = ground_frame.copy()
    ip = icon.load()
    mark = HIDDEN_MARK[where] + (255,)
    for i in range(S):
        if (i // 2) % 2 == 0:
            ip[i, 0] = mark; ip[i, S - 1] = mark
            ip[0, i] = mark; ip[S - 1, i] = mark
    for (qx, qy) in [(13, 10), (14, 10), (15, 10), (16, 10), (17, 11), (17, 12), (16, 13), (15, 13),
                     (15, 14), (15, 15), (15, 17), (15, 18), (12, 11), (12, 12)]:
        ip[qx, qy] = mark
    return icon

def make(where):
    """where は assets/ の下のフォルダ（見た目１は ''、見た目２は 'look2'）"""
    folder = pixel.asset(where) if where else pixel.ASSETS
    ground = Image.open(os.path.join(folder, 'tile_ground_auto.png')).convert('RGBA')
    sheet = cracked_sheet(ground)

    small_ground = ground.resize((ground.width // pixel.SCALE, ground.height // pixel.SCALE), Image.NEAREST)
    icon = hidden_icon(frame(small_ground, 0), where)

    for name, im in (('tile_hidden_cracked_auto.png', sheet), ('tile_hidden_cracked.png', frame(sheet, 0)),
                     ('tile_hidden.png', icon)):
        path = os.path.join(folder, name)
        im.resize((im.width * pixel.SCALE, im.height * pixel.SCALE), Image.NEAREST).save(path)
        print('  →', os.path.relpath(path, pixel.ROOT))

    return small_ground, sheet

def scene(ground, cracked):
    """確認用：地形の中にひび入りブロックをはめ込んだ場面。'#' 地形、'c' ひび入り"""
    grid = [
        "...........",
        "......ccc..",
        "...........",
        "##c....####",
        "##c....#c##",
        "###cc###c##",
    ]
    w, h = len(grid[0]), len(grid)
    im = Image.new('RGBA', (w * S, h * S), pixel.BACKDROP)

    def solid(cx, cy):
        return 0 <= cy < h and 0 <= cx < w and grid[cy][cx] != '.'

    for cy in range(h):
        for cx in range(w):
            if not solid(cx, cy):
                continue
            m = 0
            for b, (dx, dy) in ((UP, (0, -1)), (RIGHT, (1, 0)), (DOWN, (0, 1)), (LEFT, (-1, 0)),
                                (pixel.UL, (-1, -1)), (pixel.UR, (1, -1)), (pixel.DR, (1, 1)), (pixel.DL, (-1, 1))):
                if solid(cx + dx, cy + dy):
                    m |= b
            src = cracked if grid[cy][cx] == 'c' else ground
            im.alpha_composite(frame(src, m), (cx * S, cy * S))
    return im

if __name__ == '__main__':
    g1, c1 = make('')
    g2, c2 = make('look2')

    # 見た目１と見た目２の場面を縦に並べ、主人公も置いて情報量を見比べる
    a, b = scene(g1, c1), scene(g2, c2)
    both = Image.new('RGBA', (a.width, a.height * 2 + 8), pixel.BACKDROP)
    both.alpha_composite(a, (0, 0))
    both.alpha_composite(b, (0, a.height + 8))
    pixel.preview([both], 'preview_hidden_cracked.png', cols=1)
