from PIL import Image
# 自動生成スクリプト。tools/ から実行する前提で、
# 出力先はプロジェクトの assets/ に向けてある。
#   python tools/gen_objects.py
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)              # プロジェクトの直下
ASSETS = os.path.join(ROOT, 'assets')
os.makedirs(ASSETS, exist_ok=True)
os.chdir(ASSETS)                          # 以降の save() は assets/ に出る

S = 32
OUT = (0x06, 0x1c, 0x1b)          # 外側の輪郭（全オブジェクト共通）

def rd(x, y, s):
    h = (x * 374761393 + y * 668265263 + s * 2246822519) & 0xffffffff
    h = (h ^ (h >> 13)) * 1274126177 & 0xffffffff
    return ((h ^ (h >> 16)) & 0xffff) / 65535.0

HALO = (0xff, 0xff, 0xff)         # 主人公と同じ白いふち

def render(w, h, shape, fill, inner, outline=OUT):
    """shape(x,y)->bool で形を決め、外側に明るい線・内側に暗い線を自動で付ける。
    外が黒・内が白だったのを反転してある"""
    m = [[shape(x, y) for x in range(w)] for y in range(h)]
    def inside(x, y):
        return 0 <= x < w and 0 <= y < h and m[y][x]
    im = Image.new('RGBA', (w, h), (0, 0, 0, 0))
    px = im.load()
    for y in range(h):
        for x in range(w):
            n4 = [(x+1,y), (x-1,y), (x,y+1), (x,y-1)]
            if m[y][x]:
                edge = any(not inside(a, b) for a, b in n4)
                px[x, y] = (outline if edge else fill(x, y)) + (255,)
            else:
                n8 = n4 + [(x+1,y+1), (x-1,y+1), (x+1,y-1), (x-1,y-1)]
                if any(inside(a, b) for a, b in n8):
                    px[x, y] = HALO + (255,)
    return im

def save(im, name, scale=2):
    im.resize((im.size[0]*scale, im.size[1]*scale), Image.NEAREST).save(name)

# ---------------- 壊れる壁：サーモンの角ブロック＋ひび ----------------
BR_BODY, BR_DARK, BR_LIGHT, BR_INNER = (0xc9,0x70,0x5a), (0xa6,0x55,0x44), (0xe3,0x94,0x79), (0xf5,0xc3,0xa8)
def br_shape(x, y):
    # 角を 1px 落とした四角
    return not ((x == 0 or x == S-1) and (y == 0 or y == S-1))
CRACK = {(10,4),(11,5),(11,6),(12,7),(11,8),(12,9),(13,10),(12,11),
         (20,18),(21,19),(20,20),(21,21),(22,22),(21,23),(22,24),
         (5,20),(6,21),(6,22),(7,23),(24,6),(25,7),(24,8)}
def br_fill(x, y):
    if (x, y) in CRACK: return BR_DARK
    if y < 6: return BR_LIGHT
    if rd(x//2, y//2, 7) < 0.10: return BR_LIGHT
    if rd(x//2, y//2, 9) < 0.10: return BR_DARK
    return BR_BODY
# save(render(S, S, br_shape, br_fill, lambda x, y: BR_INNER), 'tile_breakable.png')   # 作り直し済みなので上書きしない

# ---------------- トゲ：3本の赤い山＋台座 ----------------
SP_BODY, SP_LIGHT, SP_INNER = (0xe0,0x5a,0x4a), (0xff,0x9b,0x86), (0xff,0xd0,0xbe)
BASE_BODY, BASE_INNER = (0x33,0x4a,0x50), (0x6d,0x8c,0x93)
BASE_TOP = 26
def sp_shape(x, y):
    if y >= BASE_TOP: return True
    for cx in (5, 16, 27):
        half = y * 11 // BASE_TOP      # 上が尖り、下へ行くほど広い
        if abs(x - cx) <= half: return True
    return False
def sp_fill(x, y):
    if y >= BASE_TOP: return BASE_BODY
    for cx in (5, 16, 27):
        if abs(x - cx) <= 1 and y > 4: return SP_LIGHT
    return SP_BODY
def sp_inner(x, y):
    return BASE_INNER if y >= BASE_TOP else SP_INNER
# save(render(S, S, sp_shape, sp_fill, sp_inner), 'tile_spike.png')   # 作り直し済みなので上書きしない

# ---------------- 加速装置：黄色の矢印パネル ----------------
BO_BODY, BO_DARK, BO_INNER = (0x25,0x56,0x5c), (0x1a,0x3f,0x44), (0x7f,0xe3,0xcf)
ARROW, ARROW_L = (0xff,0xd3,0x4d), (0xff,0xef,0xb0)
def bo_shape(x, y):
    return not ((x <= 1 or x >= S-2) and (y <= 1 or y >= S-2))
def chevron(x, y, ox):
    dx = x - ox
    if not (0 <= dx <= 7): return False
    arm = 7 - dx                      # 先端ほど細く
    return abs(abs(y - 16) - arm) <= 1
def bo_fill(x, y):
    for ox in (5, 12, 19):
        if chevron(x, y, ox):
            return ARROW_L if y < 16 else ARROW
    return BO_BODY
save(render(S, S, bo_shape, bo_fill, lambda x, y: BO_INNER), 'tile_boost.png')

# ---------------- 旗（チェックポイント・未取得／取得済み4コマ）----------------
POLE, POLE_L = (0x6d,0x8c,0x93), (0xb6,0xcf,0xd4)
def flag_tile(wave, lit):
    body  = (0xff,0xd3,0x4d) if lit else (0x4a,0x66,0x6b)
    light = (0xff,0xef,0xb0) if lit else (0x7d,0x9a,0x9f)
    inner = (0xff,0xff,0xff)      # 主人公と同じ白いふち
    import math
    def shape(x, y):
        if 6 <= x <= 8 and 2 <= y <= S-3: return True          # ポール
        if 9 <= x <= 25:
            off = int(round(1.8 * math.sin((x - 9) * 0.42 + wave)))
            top, bot = 4 + off, 16 + off
            return top <= y <= bot
        return False
    def fill(x, y):
        if x <= 8: return POLE_L if x == 7 else POLE
        import math as _m
        off = int(round(1.8 * _m.sin((x - 9) * 0.42 + wave)))
        return light if y < 10 + off else body
    def inn(x, y):
        return inner
    return render(S, S, shape, fill, inn)

def save_flag(im, name, scale=2):
    """旗だけは、書き出す大きさで 2px 下げてから保存する。

    絵の下 2px ぶんが空いていて地面から浮いて見えるため。
    ずらす量は拡大後（64px）での 2px なので、
    必ず resize したあとに動かす"""
    big = im.resize((im.size[0] * scale, im.size[1] * scale), Image.NEAREST)

    dst = Image.new('RGBA', big.size, (0, 0, 0, 0))
    dst.alpha_composite(big.crop((0, 0, big.width, big.height - 2)), (0, 2))
    dst.save(name)

save_flag(flag_tile(0.0, False), 'flag.png')
sheet = Image.new('RGBA', (S*4, S), (0,0,0,0))
for i in range(4):
    sheet.paste(flag_tile(i * 1.57, True), (i*S, 0))
save_flag(sheet, 'flag_wave.png')

# ---------------- ゴール：市松の大きな旗 ----------------
G_A, G_B, G_INNER = (0xff,0xf2,0xd8), (0xe0,0x5a,0x4a), (0xff,0xd3,0x4d)
def goal_shape(x, y):
    if 4 <= x <= 6 and 1 <= y <= S-2: return True
    if 7 <= x <= 28 and 2 <= y <= 17: return True
    return False
def goal_fill(x, y):
    if x <= 6: return POLE_L if x == 5 else POLE
    return G_A if ((x - 7)//5 + (y - 2)//4) % 2 == 0 else G_B
def goal_inner(x, y):
    return POLE_L if x <= 6 else G_INNER
save(render(S, S, goal_shape, goal_fill, goal_inner), 'tile_goal.png')

# ---------------- 並べて確認 ----------------
names = ['tile_breakable.png','tile_spike.png','tile_boost.png','flag.png','tile_goal.png']
prev = Image.new('RGBA', (len(names)*72+8, 80), (0x1a,0x3a,0x3f,255))
for i, n in enumerate(names):
    prev.alpha_composite(Image.open(n), (8+i*72, 8))
prev.resize((prev.size[0]*3, prev.size[1]*3), Image.NEAREST).save('preview_objects.png')
print('ok')
