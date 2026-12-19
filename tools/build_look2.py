# build_look2.py — 見た目２の地形・オブジェクト・背景を作る
#
#   py -3 tools/build_look2.py
#
# 見た目２は「暗い青緑の洞窟に、桃色〜橙の足場が浮かぶ」方向。
# 出力は assets/look2/ に、見た目１と「同じ名前・同じ大きさ・同じコマの並び」で置く。
# ゲームは見た目２のとき、assets/xxx.png の代わりに assets/look2/xxx.png を読む
#（Framework/LookSettings.h の ResolveAsset）。並びが違うとコマや当たり判定がずれるので、
# 大きさは元の絵から取り、変えない。
#
# 地形（オートタイル）と背景はここで描き直す。
# それ以外は、見た目１の絵の形をそのまま使って色だけ置き換える。
# 形を変えないので、針の当たり判定（21/64）などもそのまま合う。
# 見た目１の絵を先に作っておくこと（tools/README.md の順番）。

import os
from PIL import Image, ImageDraw

import pixel
from pixel import S, rd, UP, RIGHT, DOWN, LEFT, UL, UR, DR, DL

OUT = pixel.asset('look2')
os.makedirs(OUT, exist_ok=True)

# ------------------------------------------------------------ 色
#
# 暗い所は背景より少しだけ明るくして、地形のかたまりが背景から分かれて見えるようにする。
# 明るい色（桃色・橙）は「乗れる面」と「危ないもの」にだけ使い、目がそこへ行くようにする

BG        = (0x04, 0x1a, 0x1b)   # 背景のいちばん奥
BG_PILLAR = (0x07, 0x25, 0x25)   # 背景の柱
BG_EDGE   = (0x0a, 0x2f, 0x2e)   # 柱のふち
BG_FAR    = (0x05, 0x20, 0x20)   # 遠くのかたまり

BODY      = (0x0b, 0x35, 0x33)   # 地形の中身（平ら）
RIM       = (0x15, 0x55, 0x4e)   # 地形の側面・下面のふち
RIM_IN    = (0x0f, 0x45, 0x41)   # その内側

CAP_HI    = (0xff, 0xe4, 0xae)   # 上面のいちばん上（光が当たる所）
CAP       = (0xf6, 0xbd, 0x6e)   # 上面
CAP_SH    = (0xe0, 0x8a, 0x3c)   # 上面の下の段
CAP_DARK  = (0x6e, 0x33, 0x1c)   # 上面と中身の境目

LINE      = (0x05, 0x1c, 0x1c)   # 見た目１の白いふちの代わり。背景に溶ける暗い線

# 色を置き換えるときの段階（暗い → 明るい）
WARM = [(0x5a, 0x1e, 0x12), (0xb4, 0x44, 0x1f), (0xe8, 0x76, 0x2e), (0xf6, 0xa6, 0x48), (0xff, 0xd6, 0x8a)]
PEACH = [(0x06, 0x1e, 0x1d), (0x6e, 0x33, 0x1c), (0xe0, 0x8a, 0x3c), (0xf6, 0xbd, 0x6e), (0xff, 0xe4, 0xae)]
TEAL = [(0x06, 0x21, 0x20), (0x0f, 0x45, 0x41), (0x1f, 0x7a, 0x6c), (0x3f, 0xb3, 0x9a), (0x9f, 0xf0, 0xd8)]
RUST = [(0x1c, 0x0e, 0x0a), (0x5a, 0x2c, 0x1a), (0x93, 0x50, 0x2c), (0xc9, 0x80, 0x48), (0xef, 0xb9, 0x7a)]

# ------------------------------------------------------------ 地形（オートタイル）

CAP_ROWS = 8        # 上面の厚さ（ドット）。6 では細い線にしか見えなかったので太くした
SEAM = 8            # 上面の継ぎ目の間隔。1 マス（32 ドット）を割り切るので、隣のタイルと線がつながる

def ground(mask):
    """mask は隣が詰まっている方向のビット（pixel.canon 済み）"""
    im = pixel.new()
    px = im.load()
    u, r, d, l = bool(mask & UP), bool(mask & RIGHT), bool(mask & DOWN), bool(mask & LEFT)

    for y in range(S):
        for x in range(S):
            # 空いている辺からの距離（上は別に扱う）
            side = 99
            if not l: side = min(side, x)
            if not r: side = min(side, S - 1 - x)
            if not d: side = min(side, S - 1 - y)

            # 内側の角（斜めだけ空いている）。そこだけ 1 ドットのふちを付ける
            if u and l and not (mask & UL): side = min(side, max(x, y))
            if u and r and not (mask & UR): side = min(side, max(S - 1 - x, y))
            if d and l and not (mask & DL): side = min(side, max(x, S - 1 - y))
            if d and r and not (mask & DR): side = min(side, max(S - 1 - x, S - 1 - y))

            if not u and y < CAP_ROWS:
                # 上面。左右が空いている角は 1 ドット丸める
                if y == 0 and ((not l and x == 0) or (not r and x == S - 1)):
                    continue
                # 継ぎ目。上面が板を並べたように見え、平らすぎない
                is_seam = x % SEAM == SEAM - 1 and 2 <= y < CAP_ROWS - 1

                if y == 0:
                    c = CAP_HI
                elif is_seam:
                    c = CAP_DARK
                elif y < 4:
                    c = CAP
                elif y < CAP_ROWS - 1:
                    c = CAP_SH
                else:
                    c = CAP_DARK
            elif not u and y == CAP_ROWS and rd(x, 41) > 0.8:
                # 上面の下に、ところどころ 1 ドットだけ垂れを付ける（x だけで決めるので隣とつながる）
                c = CAP_DARK
            elif side == 0:
                c = RIM
            elif side == 1:
                c = RIM_IN
            else:
                # 中身は平らにして、プレイヤーより目立たせない
                c = BODY

            px[x, y] = c + (255,)
    return im

def autotile_sheet():
    order = pixel.autotile_order()
    cols, rows = 8, 6          # 見た目１の tile_ground_auto.png と同じ並び
    sheet = pixel.new(cols * S, rows * S)
    for i, mask in enumerate(order):
        sheet.paste(ground(mask), ((i % cols) * S, (i // cols) * S))
    return sheet

# ------------------------------------------------------------ 色の置き き換え

def luminance(c):
    return 0.299 * c[0] + 0.587 * c[1] + 0.114 * c[2]

def saturation(c):
    hi, lo = max(c[:3]), min(c[:3])
    return 0 if hi == 0 else (hi - lo) / hi

def recolor(src, warm, cool=TEAL, white=LINE, gray_limit=0.18):
    """見た目１の絵の形はそのままに、色だけ見た目２へ置き換える。

    色の付いた所は warm、灰色っぽい所は cool の段階へ、明るさの順番で割り当てる。
    順番で割り当てるので、元の絵の明暗の関係（影・ハイライト）は保たれる。
    純白（見た目１の共通のふち）は white にする"""
    im = src.convert('RGBA')
    px = im.load()
    w, h = im.size

    warm_colors, cool_colors = set(), set()
    for y in range(h):
        for x in range(w):
            c = px[x, y]
            if c[3] == 0 or c[:3] == (255, 255, 255):
                continue
            (warm_colors if saturation(c) > gray_limit else cool_colors).add(c[:3])

    def table(colors, ramp):
        ordered = sorted(colors, key=luminance)
        n = len(ordered)
        return {c: ramp[round(i * (len(ramp) - 1) / max(1, n - 1))] if n > 1 else ramp[len(ramp) // 2 + 1]
                for i, c in enumerate(ordered)}

    mapping = {**table(warm_colors, warm), **table(cool_colors, cool)}

    out = im.copy()
    op = out.load()
    for y in range(h):
        for x in range(w):
            c = px[x, y]
            if c[3] == 0:
                continue
            rgb = white if c[:3] == (255, 255, 255) else mapping[c[:3]]
            op[x, y] = rgb + (c[3],)
    return out

# ------------------------------------------------------------ 背景

def background():
    """見た目１の haikei.png と同じ 9600×2160 にする（ゲーム側の大きさの決め方に合わせる）。
    2 倍で書き出すので、4800×1080 ドットで描く"""
    w, h = 4800, 1080
    im = Image.new('RGBA', (w, h), BG + (255,))
    draw = ImageDraw.Draw(im)

    # 遠くのかたまり。大きく、背景とほとんど同じ色にして奥に見せる
    for i in range(40):
        x = int(rd(i, 1) * w)
        y = int(rd(i, 2) * h)
        bw = 60 + int(rd(i, 3) * 220)
        bh = 40 + int(rd(i, 4) * 160)
        draw.rectangle([x, y, x + bw, y + bh], fill=BG_FAR + (255,))

    # 柱。細い 2 本を組にして、ところどころに立てる
    x = 20
    i = 0
    while x < w:
        cw = 6 + int(rd(i, 5) * 6)
        for k in (0, cw + 4):
            draw.rectangle([x + k, 0, x + k + cw, h], fill=BG_PILLAR + (255,))
            draw.line([x + k, 0, x + k, h], fill=BG_EDGE + (255,))
            draw.line([x + k + cw, 0, x + k + cw, h], fill=BG_EDGE + (255,))
        x += 120 + int(rd(i, 6) * 260)
        i += 1

    # 小さな苔のつぶ。ほんの少しだけ
    for j in range(500):
        px_ = int(rd(j, 7) * w)
        py_ = int(rd(j, 8) * h)
        draw.rectangle([px_, py_, px_ + 1, py_ + 1], fill=BG_EDGE + (255,))

    return im.resize((w * 2, h * 2), Image.NEAREST)

# ------------------------------------------------------------ 書き出し

def save_same_size(im, name):
    """見た目１の同じ名前の絵と大きさがそろっているか確かめてから保存する"""
    ref = Image.open(pixel.asset(name))
    if ref.size != im.size:
        raise SystemExit('%s の大きさが見た目１と違います：%s と %s' % (name, im.size, ref.size))
    im.save(os.path.join(OUT, name))
    print('  →', os.path.relpath(os.path.join(OUT, name), pixel.ROOT), im.size)

def load(name):
    return Image.open(pixel.asset(name)).convert('RGBA')

def scaled(im):
    return im.resize((im.size[0] * pixel.SCALE, im.size[1] * pixel.SCALE), Image.NEAREST)

if __name__ == '__main__':
    sheet = autotile_sheet()
    save_same_size(scaled(sheet), 'tile_ground_auto.png')

    # パレットのアイコン（上が空いた 1 枚）
    save_same_size(scaled(ground(pixel.canon(RIGHT | DOWN | LEFT | DR | DL))), 'tile_ground.png')

    # 色だけ置き換えるもの：(名前, 色付きの所の段階, 灰色の所の段階, 白の行き先)
    RECOLOR = [
        ('tile_spike.png',        WARM,  TEAL, LINE),
        ('tile_spike_down.png',   WARM,  TEAL, LINE),
        ('tile_spike_left.png',   WARM,  TEAL, LINE),
        ('tile_spike_right.png',  WARM,  TEAL, LINE),
        ('tile_spike_trap.png',   WARM,  TEAL, LINE, 0.55),  # 針の罠ブロック。本体の灰青は色味が強め（0.36）なので、0.55 までを灰色として青緑へ。穴のふちの赤（0.67）だけ橙になる
        ('tile_spike_trap_fast.png', WARM, TEAL[:3], LINE, 0.55),  # 速い針の罠。灰色が 3 色しかなく TEAL 全体に割り当てると本体が一番明るい段になるので、暗い 3 段だけを使い、ふつうの罠より重たく見せる。金と赤は橙へ
        ('tile_falling.png',      PEACH, PEACH, LINE),   # 消える床は桃色（乗れる面）
        ('fx_rock.png',           PEACH, PEACH, LINE),   # 消える床が崩れるときのかけら。床と同じ色
        ('fx_rock2.png',          PEACH, PEACH, LINE),
        ('tile_falling_fast.png', RUST,  RUST,  LINE),   # すぐ崩れる消える床はさび色。桃色の床と見分ける
        ('fx_rock_fast.png',      RUST,  RUST,  LINE),
        ('fx_rock2_fast.png',     RUST,  RUST,  LINE),
        ('tile_oneway.png',       TEAL,  TEAL, LINE),    # すり抜け床は青緑で、落ちる床と見分ける
        ('tile_breakable.png',    RUST,  RUST, RUST[1]),
        ('flag.png',              PEACH, TEAL, LINE),
        ('flag_wave.png',         PEACH, TEAL, LINE),
        ('flag_wave_dark.png',    PEACH, TEAL, LINE),
        ('tile_goal.png',         WARM,  TEAL, CAP_HI),  # 市松の白い所は白のまま明るく残す
        ('tile_start.png',        TEAL,  TEAL, LINE),    # スタート地点は青緑。桃色のチェックポイント・橙のゴールと見分ける
        ('tile_boost.png',        PEACH, TEAL, LINE),
        ('tile_key.png',          WARM,  TEAL, LINE),    # 鍵は橙。拾う物なので明るい色にする
        ('tile_door.png',         PEACH, TEAL, LINE),    # 扉は桃色。壊れる壁（さび色）と見分ける
        # 板（乗る所）は桃色、ばねと土台は青緑。
        # ばねの灰青は少し色味があり、ふつうの境目（0.18）では「色付き」に数えられて桃色と混ざったので 0.35 に上げる
        ('tile_spring.png',       PEACH, TEAL, LINE, 0.35),
        ('tile_spring_icon.png',  PEACH, TEAL, LINE, 0.35),
        ('tile_spring_right.png', PEACH, TEAL, LINE, 0.35),
        ('tile_spring_right_icon.png', PEACH, TEAL, LINE, 0.35),
        ('tile_spring_left.png',  PEACH, TEAL, LINE, 0.35),
        ('tile_spring_left_icon.png', PEACH, TEAL, LINE, 0.35),
        ('fx_ring.png',           PEACH, PEACH, CAP_HI), # 光は白を明るい桃色に
        ('fx_spark.png',          PEACH, PEACH, CAP_HI),
        # 切り返しの砂ぼこりは青緑。色が 2 つしかないので、ふつうの段階だと暗い方が背景に溶けて見えなくなる。
        # 明るい 2 段だけを渡す
        ('fx_dust.png',           TEAL[3:], TEAL[3:], LINE),
        ('break_flash.png',       PEACH, PEACH, CAP_HI),
        ('break_spark.png',       PEACH, PEACH, CAP_HI),
    ]
    for name, warm, cool, white, *rest in RECOLOR:
        # 5 つ目は灰色とみなす境目（省略したら recolor の初期値）
        gray_limit = rest[0] if rest else 0.18
        save_same_size(recolor(load(name), warm, cool, white, gray_limit), name)

    save_same_size(background(), 'haikei.png')

    # --- 確認用：見た目２の絵だけで小さな場面を組み、ダンゴムシを置く ---
    grid = [
        "....................",
        "..............######",
        "......==............",
        "....................",
        "######.....###......",
        "######^^^^^###..####",
        "###################.",
    ]
    W, H = len(grid[0]), len(grid)
    scene = Image.new('RGBA', (W * S, H * S), BG + (255,))
    scene.alpha_composite(Image.open(os.path.join(OUT, 'haikei.png')).convert('RGBA').crop((0, 0, W * S * 4, H * S * 4)).resize((W * S, H * S), Image.NEAREST))

    def solid(cx, cy):
        return 0 <= cy < H and 0 <= cx < W and grid[cy][cx] == '#'

    order = pixel.autotile_order()
    for cy in range(H):
        for cx in range(W):
            ch = grid[cy][cx]
            if ch == '#':
                m = 0
                for b, (dx, dy) in [(UP, (0, -1)), (RIGHT, (1, 0)), (DOWN, (0, 1)), (LEFT, (-1, 0)),
                                    (UL, (-1, -1)), (UR, (1, -1)), (DR, (1, 1)), (DL, (-1, 1))]:
                    if solid(cx + dx, cy + dy):
                        m |= b
                i = order.index(pixel.canon(m))
                scene.alpha_composite(sheet.crop(((i % 8) * S, (i // 8) * S, (i % 8 + 1) * S, (i // 8 + 1) * S)), (cx * S, cy * S))
            elif ch == '^':
                spike = Image.open(os.path.join(OUT, 'tile_spike.png')).convert('RGBA').resize((S, S), Image.NEAREST)
                scene.alpha_composite(spike, (cx * S, cy * S))
            elif ch == '=':
                plat = Image.open(os.path.join(OUT, 'tile_falling.png')).convert('RGBA').resize((S, S), Image.NEAREST)
                scene.alpha_composite(plat, (cx * S, cy * S))

    # 旗とダンゴムシ。ゲームと同じ比率（1 マス 32 ドットに対してプレイヤーは 1.3 マス）
    flag = Image.open(os.path.join(OUT, 'flag.png')).convert('RGBA').resize((S, S), Image.NEAREST)
    scene.alpha_composite(flag, (1 * S, 3 * S))
    bug = Image.open(pixel.asset('look2', 'player', 'dango_r.png')).convert('RGBA')
    k = int(S * pixel.PLAYER_SCALE)
    bug = bug.resize((k, k), Image.NEAREST)
    scene.alpha_composite(bug, (3 * S, 4 * S - int(k * pixel.PLAYER_FOOT / pixel.PLAYER_FRAME)))

    scene = scene.resize((scene.size[0] * 3, scene.size[1] * 3), Image.NEAREST)
    scene.save(os.path.join(OUT, 'preview_look2.png'))
    print('  確認用 →', os.path.relpath(os.path.join(OUT, 'preview_look2.png'), pixel.ROOT))
