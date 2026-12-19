from PIL import Image, ImageDraw

# 自動生成スクリプト。tools/ から実行する前提で、
# 出力先はプロジェクトの assets/ に向けてある。
#   python tools/gen_platform2.py
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)              # プロジェクトの直下
ASSETS = os.path.join(ROOT, 'assets')
os.makedirs(ASSETS, exist_ok=True)
os.chdir(ASSETS)                          # 以降の save() は assets/ に出る

S = 32
UW, UH = 16, 12          # ドーム 1 個。参考画像の 8x7 をひと回り大きくした
N = S // UW              # 1 マスに 2 個

# 外を明るく、内を黒く（反転）
FALL = {'o': (0xff, 0xff, 0xff), 'C': (0x06, 0x20, 0x1f), '#': (0x0c, 0x62, 0x5d)}
FALL_ART = [            # 落ちる床：角を 1 ドットだけ落とした四角寄り。重く見せる
    ".oooooooooooooo.",
    "oCCCCCCCCCCCCCCo",
    "oCCCCCCCCCCCCCCo",
    "oCCC########CCCo",
    "oCC##########CCo",
    "oC############Co",
    "o##############o",
    "o##############o",
    "o##############o",
    "o##############o",
    ".o############o.",
    "..oooooooooooo..",
]

PASS = {'o': (0xff, 0xff, 0xff), 'C': (0x0f, 0x3a, 0x28), '#': (0x3f, 0xae, 0x63)}
PASS_ART = [            # すり抜け床：角を 3 ドット落として丸く。白と緑で軽く見せる
    "...oooooooooo...",
    "..oCCCCCCCCCCo..",
    ".oCCCCCCCCCCCCo.",
    "oCCCCCCCCCCCCCCo",
    "oCCC########CCCo",
    "oCC##########CCo",
    "oC############Co",
    "oC############Co",
    "o##############o",
    ".o############o.",
    "..oo########oo..",
    "...oooooooooo...",
]

def make(art, pal):
    assert len(art) == UH and all(len(r) == UW for r in art)
    im = Image.new('RGBA', (S, S), (0, 0, 0, 0))
    px = im.load()
    top = 0                    # 上基準。1 マスの上辺に足場の上面をそろえる
    for k in range(N):
        for ly, line in enumerate(art):
            for lx, ch in enumerate(line):
                if ch != '.':
                    px[k * UW + lx, top + ly] = pal[ch] + (255,)
    return im

# 消える床（tile_falling.png）は gen_crumble_floor.py が作る（岩の床に描き直した）。
# FALL_ART は以前の絵として残してある
make(PASS_ART, PASS).resize((S*2, S*2), Image.NEAREST).save('tile_oneway.png')

# 旗の 2px 下げは gen_objects.py 側で済ませてある

wave = Image.open('flag_wave.png').convert('RGBA')
wp = wave.load()
dark = Image.new('RGBA', wave.size, (0, 0, 0, 0))
dp = dark.load()
for y in range(wave.height):
    for x in range(wave.width):
        r, g, b_, a_ = wp[x, y]
        if a_ == 0:
            continue
        lum = int(0.299 * r + 0.587 * g + 0.114 * b_)
        v = int(lum * 0.26)
        dp[x, y] = (v, v + 2, v + 4, a_)
dark.save('flag_wave_dark.png')

# ---- エフェクト用の絵 ----
ring = Image.new('RGBA', (32, 32), (0, 0, 0, 0))
ImageDraw.Draw(ring).ellipse([1, 1, 30, 30], outline=(0xff, 0xe8, 0xa8, 255), width=3)
ring.save('fx_ring.png')

spark = Image.new('RGBA', (16, 16), (0, 0, 0, 0))
sp = spark.load()
for x in range(16):
    for y in range(16):
        d = abs(x - 7.5) + abs(y - 7.5)        # ひし形
        if d < 4:   sp[x, y] = (0xff, 0xf4, 0xd6, 255)
        elif d < 7: sp[x, y] = (0xff, 0xd2, 0x6b, 255)
spark.save('fx_spark.png')

# ---- 確認 ----
Z = 8
half, off = 12/64, -20/64
out = Image.new('RGBA', (S*Z*2 + 60, S*Z + 40), (0x1a, 0x3a, 0x3f, 255))
d = ImageDraw.Draw(out)
for i, n in enumerate(('tile_falling.png', 'tile_oneway.png')):
    x0, y0 = 20 + i*(S*Z + 20), 20
    out.alpha_composite(Image.open(n).convert('RGBA').resize((S*Z, S*Z), Image.NEAREST), (x0, y0))
    d.rectangle([x0, y0, x0+S*Z-1, y0+S*Z-1], outline=(255,255,255,80))
    cy = y0 + S*Z/2 - off*S*Z; hh = half*S*Z
    d.rectangle([x0, cy-hh, x0+S*Z-1, cy+hh-1], outline=(255,70,70), width=3)
out.save('preview_platform.png')
print('ok')
