from PIL import Image, ImageDraw

# 自動生成スクリプト。tools/ から実行する前提で、
# 出力先はプロジェクトの assets/ に向けてある。
#   python tools/gen_spike.py
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)              # プロジェクトの直下
ASSETS = os.path.join(ROOT, 'assets')
os.makedirs(ASSETS, exist_ok=True)
os.chdir(ASSETS)                          # 以降の save() は assets/ に出る

S = 32          # 1 マスのドット数（表示 64px）
H = 21          # 針の高さ。コライダーと 1 ドットもずらさない
N = 2           # 1 マスに並べる本数
BODY_H = H - 1  # 本体。上の 1 ドットは白いアウトラインの場所として空けておく
WHITE = (0xff, 0xff, 0xff)
W = S // N      # 針 1 本の幅

# プレイヤーの耳の赤 #c94a2f を基準にしたランプ
BRIGHT = (0xff, 0x5a, 0x3c)
LIGHT  = (0xff, 0xb0, 0x9a)
SHADE  = (0xc0, 0x29, 0x1f)
DEEP   = (0x8e, 0x26, 0x24)
BLACK  = (0x00, 0x00, 0x00)

def make_up():
    im = Image.new('RGBA', (S, S), (0, 0, 0, 0))
    px = im.load()
    top = S - BODY_H                 # 針のてっぺんの行
    for k in range(N):
        ox = k * W
        for ly in range(BODY_H):
            # 先を細く長く見せるため、根本に向かって一気に太らせる
            u = (ly + 1) / BODY_H
            hw = max(1, round((u ** 1.15) * (W / 2 - 1)))
            left, right = W // 2 - hw, W // 2 + hw - 1
            span = right - left + 1
            for lx in range(left, right + 1):
                t = lx - left
                if span <= 2:
                    c = BRIGHT
                elif t == 0 or t == span - 1:
                    c = BRIGHT                       # 両側のふち
                elif span >= 5 and t == int(span * 0.42):
                    c = BLACK                        # 明暗の境目
                elif t < int(span * 0.42):
                    c = LIGHT                        # 明るい面
                else:
                    c = SHADE                        # 影の面
                px[ox + lx, top + ly] = c + (255,)
    return add_outline(im)

def add_outline(im):
    """シルエットの外側に 1 ドットの白い線を足す。
    高さは当たり判定どおりのまま（本体を 1 ドット下げて場所を空けてある）"""
    px = im.load()
    W, Hh = im.size
    solid = [[px[x, y][3] > 0 for x in range(W)] for y in range(Hh)]
    for y in range(Hh):
        for x in range(W):
            if solid[y][x]:
                continue
            for dx, dy in ((1,0),(-1,0),(0,1),(0,-1),(1,1),(1,-1),(-1,1),(-1,-1)):
                nx, ny = x + dx, y + dy
                if 0 <= nx < W and 0 <= ny < Hh and solid[ny][nx]:
                    px[x, y] = WHITE + (255,)
                    break
    return im

up = make_up()
up2 = up.resize((S*2, S*2), Image.NEAREST)
up2.save('tile_spike.png')
up2.transpose(Image.FLIP_TOP_BOTTOM).save('tile_spike_down.png')
# PIL の回転方向は紛らわしいので、どちらがどちらかは実測で確かめてある。
# tile_spike_right は「左の壁から生えて右を向く」＝ 絵は左半分にある
up2.rotate(-90, expand=True).save('tile_spike_right.png')
up2.rotate(90,  expand=True).save('tile_spike_left.png')

# ---- 確認用：コライダーの枠を重ねて並べる ----
Z = 6
cells = [('up', 'tile_spike.png',        (0, -11/64), (0.5, 21/64)),
         ('down', 'tile_spike_down.png',  (0,  11/64), (0.5, 21/64)),
         ('right', 'tile_spike_right.png', (-11/64, 0), (21/64, 0.5)),
         ('left', 'tile_spike_left.png',  ( 11/64, 0), (21/64, 0.5))]
out = Image.new('RGBA', (S*Z*4 + 40*5, S*Z + 80), (0x1a, 0x3a, 0x3f, 255))
d = ImageDraw.Draw(out)
for i, (name, path, off, half) in enumerate(cells):
    x0 = 40 + i * (S*Z + 40)
    y0 = 40
    out.alpha_composite(Image.open(path).convert('RGBA').resize((S*Z, S*Z), Image.NEAREST), (x0, y0))
    d.rectangle([x0, y0, x0+S*Z-1, y0+S*Z-1], outline=(255,255,255,90))
    # コライダー（表示 64px を基準に正規化された値）
    cx = x0 + S*Z/2 + off[0] * S*Z
    cy = y0 + S*Z/2 - off[1] * S*Z
    hw, hh = half[0]*S*Z, half[1]*S*Z
    d.rectangle([cx-hw, cy-hh, cx+hw-1, cy+hh-1], outline=(255,70,70), width=3)
out.save('preview_spike.png')
print('ok')
