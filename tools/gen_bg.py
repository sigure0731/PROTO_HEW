from PIL import Image, ImageDraw, ImageFilter
import math, random

# 自動生成スクリプト。tools/ から実行する前提で、
# 出力先はプロジェクトの assets/ に向けてある。
#   python tools/gen_bg.py
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)              # プロジェクトの直下
ASSETS = os.path.join(ROOT, 'assets')
os.makedirs(ASSETS, exist_ok=True)
os.chdir(ASSETS)                          # 以降の save() は assets/ に出る

W, H = 9600, 2160
HORIZON = int(H * 0.62)

SKY_TOP   = (0x6c, 0xd6, 0xf2)
SKY_LOW   = (0xd8, 0xf4, 0xf4)
FAR1      = (0xa6, 0xc8, 0xd6)
FAR2      = (0x9a, 0xc3, 0xc2)
FAR3      = (0x8d, 0xbc, 0xa8)
HILL1     = (0xb6, 0xd8, 0x9e)
HILL2     = (0xa2, 0xcb, 0x8a)
PLAIN     = (0xc5, 0xe4, 0xb5)
PLAIN_D   = (0xb0, 0xd6, 0x9e)
TORII_D   = (0x5c, 0x43, 0x47)
TORII_L   = (0x7c, 0x60, 0x64)
ROCK      = (0xa8, 0xb0, 0xa6)
ROCK_D    = (0x94, 0x9e, 0x94)

rnd = random.Random(20261207)

im = Image.new('RGB', (W, H), SKY_TOP)
d = ImageDraw.Draw(im)

# --- 空。水平線に向かってうっすら明るく ---
for y in range(HORIZON + 1):
    t = (y / HORIZON) ** 1.4
    c = tuple(int(SKY_TOP[i] + (SKY_LOW[i] - SKY_TOP[i]) * t) for i in range(3))
    d.line([(0, y), (W, y)], fill=c)

# --- 雲。やわらかい白の塊 ---
cloud = Image.new('L', (W, H), 0)
cd = ImageDraw.Draw(cloud)
for i in range(70):
    cx = rnd.randint(0, W)
    cy = rnd.randint(int(H * 0.05), int(H * 0.42))
    for k in range(rnd.randint(4, 8)):
        r = rnd.randint(60, 190)
        ox = cx + rnd.randint(-260, 260)
        oy = cy + rnd.randint(-50, 50)
        cd.ellipse([ox - r, oy - r * 0.55, ox + r, oy + r * 0.55], fill=190)
cloud = cloud.filter(ImageFilter.GaussianBlur(26))
im.paste(Image.new('RGB', (W, H), (255, 255, 255)), (0, 0), cloud)

def ridge(baseY, amp, step, color, seed, jag=0.0):
    """山なみ。でこぼこを作って下まで塗る"""
    r = random.Random(seed)
    pts = [(0, H)]
    x = 0
    y = baseY
    while x <= W + step:
        y = baseY + r.uniform(-amp, amp)
        if jag > 0 and r.random() < 0.5:
            pts.append((x, y - r.uniform(0, amp * jag)))
        pts.append((x, y))
        x += step
    pts.append((W, H))
    d.polygon(pts, fill=color)

ridge(HORIZON - 430, 160, 520, FAR1, 11, 0.8)
ridge(HORIZON - 300, 120, 430, FAR2, 22, 0.7)
ridge(HORIZON - 180,  90, 360, FAR3, 33, 0.5)
ridge(HORIZON -  70,  55, 300, HILL1, 44)
ridge(HORIZON -  20,  35, 260, HILL2, 55)

# --- 手前の平原 ---
d.rectangle([0, HORIZON, W, H], fill=PLAIN)
ridge(HORIZON + 120, 40, 340, PLAIN_D, 66)

def torii(cx, baseY, height, dark, light):
    """鳥居。笠木・島木・貫・柱"""
    w = height * 0.82
    post = max(6, int(height * 0.075))
    # 柱（下へ向かって少し外へ開く）
    for s in (-1, 1):
        topX = cx + s * w * 0.42
        botX = cx + s * w * 0.48
        d.polygon([(topX - post, baseY - height),
                   (topX + post, baseY - height),
                   (botX + post, baseY),
                   (botX - post, baseY)], fill=light)
    # 貫（下の横木）
    ny = baseY - height * 0.70
    d.rectangle([cx - w * 0.56, ny - post * 0.9, cx + w * 0.56, ny + post * 0.9], fill=dark)
    # 島木
    sy = baseY - height * 0.90
    d.rectangle([cx - w * 0.66, sy - post, cx + w * 0.66, sy + post], fill=dark)
    # 笠木（いちばん上。端を少し反らせる）
    ky = baseY - height
    d.polygon([(cx - w * 0.78, ky + post * 1.1), (cx - w * 0.72, ky - post * 1.2),
               (cx + w * 0.72, ky - post * 1.2), (cx + w * 0.78, ky + post * 1.1)],
              fill=dark)

# 大きな鳥居を等間隔に置く。画面の端で切れてもよい
for i, cx in enumerate(range(-200, W + 400, 1900)):
    h = 900 + (i % 3) * 120
    torii(cx, HORIZON + 90, h, TORII_D, TORII_L)

# --- 手前の岩 ---
for i in range(18):
    rx = rnd.randint(0, W)
    ry = HORIZON + rnd.randint(40, int(H - HORIZON - 80))
    rw = rnd.randint(90, 200)
    rh = int(rw * rnd.uniform(0.45, 0.8))
    pts = []
    for k in range(7):
        a = math.pi * 2 * k / 7
        pts.append((rx + math.cos(a) * rw * rnd.uniform(0.7, 1.0),
                    ry + math.sin(a) * rh * rnd.uniform(0.7, 1.0)))
    d.polygon(pts, fill=ROCK if k % 2 else ROCK_D)

# --- 草むら ---
for i in range(900):
    gx = rnd.randint(0, W)
    gy = HORIZON + rnd.randint(0, int(H - HORIZON))
    gh = rnd.randint(14, 46)
    d.polygon([(gx, gy), (gx + 6, gy - gh), (gx + 12, gy)], fill=PLAIN_D)

im.save('haikei.png', optimize=True)
im.resize((W // 10, H // 10), Image.LANCZOS).save('preview_bg.png')
print('saved', im.size)
