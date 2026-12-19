# pixel.py — ドット絵を作るときの共通部品
#
# 新しい絵を足すときは、これを import して使う。
# 白いふちの付け方も、色も、書き出しの倍率も、
# ここに一本化してあるので、散らばった定義とずれる心配がない。
#
#     import pixel
#     im = pixel.new()                      # 32x32 の透明なコマ
#     ... 絵を描く ...
#     pixel.save(pixel.add_outline(im), 'tile_newthing.png')
#
# 絵は 32px で描いて、書き出すときに 2 倍にする。
# ゲーム側はこれを 1 マス（64px）として表示する。

import os
from PIL import Image

# ---------------------------------------------------------------- 寸法

S = 32          # 1 コマを描く大きさ（ドット）
SCALE = 2       # 書き出し倍率。32 * 2 = 64px が 1 マス
CELL = 64       # ゲーム内の 1 マス（px）

# プレイヤーは 1.3 マス。足元はテクスチャの 57 行目
PLAYER_FRAME = 64
PLAYER_SCALE = 1.3
PLAYER_FOOT = 57

# ---------------------------------------------------------------- 色
#
# アウトラインは全オブジェクトで純白にそろえてある。
# ここを変えると全部の見た目が変わるので、変えるなら全部まとめて。

WHITE = (0xff, 0xff, 0xff)      # 外側のふち（共通）
BLACK = (0x06, 0x1c, 0x1b)      # ふちの内側に入れる暗い線

# 地形（草原）
GROUND = {
    'outline': WHITE,
    'dark':    BLACK,
    'face':    (0x7f, 0xe3, 0xcf),   # 枠の上の面
    'band':    (0x4f, 0xc9, 0xb4),   # 枠の本体
    'edge':    (0x1f, 0x6f, 0x69),   # 中身との境目
    'body':    (0x2e, 0x9b, 0x92),   # 中身（平ら）
}

# 壊せるブロック
BREAKABLE = {
    'body':    (0xa0, 0x6a, 0xa8),
    'shade':   (0x7a, 0x4a, 0x86),
    'mortar':  (0x4a, 0x22, 0x54),
    'light':   (0xc4, 0x9a, 0xc8),
    'dark':    (0x1a, 0x08, 0x20),
}

# 針（プレイヤーの耳の赤を基準にしたランプ）
SPIKE = {
    'bright':  (0xff, 0x5a, 0x3c),
    'light':   (0xff, 0xb0, 0x9a),
    'shade':   (0xc0, 0x29, 0x1f),
    'deep':    (0x8e, 0x26, 0x24),
}

# 足場
FALLING = {'shade': (0x06, 0x20, 0x1f), 'body': (0x0c, 0x62, 0x5d)}
ONEWAY  = {'shade': (0x0f, 0x3a, 0x28), 'body': (0x3f, 0xae, 0x63)}

# 旗・ゴール
FLAG = {
    'pole':      (0x6d, 0x8c, 0x93),
    'pole_lite': (0xb6, 0xcf, 0xd4),
    'lit':       (0xff, 0xd3, 0x4d),
    'lit_light': (0xff, 0xef, 0xb0),
    'dark':      (0x4a, 0x66, 0x6b),
    'dark_light':(0x7d, 0x9a, 0x9f),
}

# プレビューの下地（ゲーム画面の背景に近い暗い青緑）
BACKDROP = (0x1a, 0x3a, 0x3f, 255)

# ---------------------------------------------------------------- 場所

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
ASSETS = os.path.join(ROOT, 'assets')

def asset(*parts):
    """assets/ の中のパスを組み立てる"""
    return os.path.join(ASSETS, *parts)

# ---------------------------------------------------------------- 部品

def new(w=S, h=S):
    """透明なコマを 1 枚作る"""
    return Image.new('RGBA', (w, h), (0, 0, 0, 0))

def rd(*args):
    """同じ引数なら必ず同じ値を返す 0.0〜1.0 の乱数。

    毎回ちがう絵にならないよう、random ではなくこれを使う。
    ドットのばらつきを付けたいときの種にする"""
    h = 2166136261
    for v in args:
        h = ((h ^ (int(v) & 0xffffffff)) * 16777619) & 0xffffffff
    return ((h ^ (h >> 15)) & 0xffff) / 65535.0

def add_outline(im, color=WHITE, diagonal=True):
    """絵のシルエットの外側に 1 ドットのふちを足す。

    中身には触らないので、描き終わった最後に通す。
    ふちを描く余地（周囲 1 ドット）が空いていないと枠からはみ出す"""
    out = im.copy()
    px = out.load()
    w, h = out.size
    solid = [[px[x, y][3] > 0 for x in range(w)] for y in range(h)]

    around = [(1, 0), (-1, 0), (0, 1), (0, -1)]
    if diagonal:
        around += [(1, 1), (1, -1), (-1, 1), (-1, -1)]

    for y in range(h):
        for x in range(w):
            if solid[y][x]:
                continue
            for dx, dy in around:
                nx, ny = x + dx, y + dy
                if 0 <= nx < w and 0 <= ny < h and solid[ny][nx]:
                    px[x, y] = color + (255,)
                    break
    return out

def clip_below(im, row):
    """その行から下を消す。地面の線より下へはみ出させたくないときに使う"""
    out = im.copy()
    px = out.load()
    for y in range(row, out.size[1]):
        for x in range(out.size[0]):
            px[x, y] = (0, 0, 0, 0)
    return out

def save(im, name, scale=SCALE, where=None):
    """assets/ へ書き出す。拡大は必ず NEAREST（ぼかさない）"""
    big = im.resize((im.size[0] * scale, im.size[1] * scale), Image.NEAREST)
    path = os.path.join(where or ASSETS, name)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    big.save(path)
    print('  →', os.path.relpath(path, ROOT), big.size)
    return big

# ---------------------------------------------------------------- 確認用

def player_frame(frame=0, anim='idle', facing='r'):
    """プレイヤーの 1 コマを、ゲームと同じ大きさで返す。

    新しい絵が主人公と並べて浮かないか見るために使う"""
    sheet = Image.open(asset('player', 'player_%s_%s.png' % (anim, facing)))
    sheet = sheet.convert('RGBA')
    f = sheet.crop((frame * PLAYER_FRAME, 0,
                    (frame + 1) * PLAYER_FRAME, PLAYER_FRAME))
    k = int(CELL * PLAYER_SCALE)
    return f.resize((k, k), Image.NEAREST)

def preview(tiles, name='preview.png', cols=8, zoom=3, with_player=True):
    """作った絵を並べて 1 枚にする。ゲームでは使わない確認用。

    tiles は PIL の画像か、assets からの相対パスの一覧。
    with_player を立てると、右端にプレイヤーを同じ縮尺で置く"""
    images = []
    for t in tiles:
        im = Image.open(asset(t)).convert('RGBA') if isinstance(t, str) else t
        if im.size[0] != CELL or im.size[1] != CELL:
            im = im.resize((CELL, CELL), Image.NEAREST)
        images.append(im)

    if with_player:
        try:
            images.append(player_frame())
        except FileNotFoundError:
            pass

    pad = 8
    cols = min(cols, max(1, len(images)))
    rows = (len(images) + cols - 1) // cols
    cw = max(im.size[0] for im in images) + pad
    ch = max(im.size[1] for im in images) + pad

    out = Image.new('RGBA', (cols * cw + pad, rows * ch + pad), BACKDROP)
    for i, im in enumerate(images):
        x = pad + (i % cols) * cw
        y = pad + (i // cols) * ch + (ch - pad - im.size[1])   # 下をそろえる
        out.alpha_composite(im, (x, y))

    out = out.resize((out.size[0] * zoom, out.size[1] * zoom), Image.NEAREST)
    path = os.path.join(ROOT, 'tools', name)
    out.save(path)
    print('  確認用 →', os.path.relpath(path, ROOT))
    return out

# ---------------------------------------------------------------- オートタイル

# 隣がどこに詰まっているかのビット。gen_grass.py と同じ並び
UP, RIGHT, DOWN, LEFT = 1, 2, 4, 8
UL, UR, DR, DL = 16, 32, 64, 128

def canon(mask):
    """8 方向のビットを、意味のある 47 種類へまとめる。

    斜めは、その両隣が詰まっているときしか効かない"""
    u, r, d, l = bool(mask & UP), bool(mask & RIGHT), bool(mask & DOWN), bool(mask & LEFT)
    k = mask & (UP | RIGHT | DOWN | LEFT)
    if u and l and (mask & UL): k |= UL
    if u and r and (mask & UR): k |= UR
    if d and r and (mask & DR): k |= DR
    if d and l and (mask & DL): k |= DL
    return k

def autotile_order():
    """オートタイルのシートに並べる順。
    添字が tile_ground_auto.png の何枚目かになる"""
    uniq, seen = [], set()
    for m in range(256):
        k = canon(m)
        if k not in seen:
            seen.add(k)
            uniq.append(k)
    return uniq
