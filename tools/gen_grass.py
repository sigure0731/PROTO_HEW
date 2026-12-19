from PIL import Image
# 自動生成スクリプト。tools/ から実行する前提で、
# 出力先はプロジェクトの assets/ に向けてある。
#   python tools/gen_grass.py
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)              # プロジェクトの直下
ASSETS = os.path.join(ROOT, 'assets')
os.makedirs(ASSETS, exist_ok=True)
os.chdir(ASSETS)                          # 以降の save() は assets/ に出る

S = 32
UP, RIGHT, DOWN, LEFT = 1, 2, 4, 8
UL, UR, DR, DL = 16, 32, 64, 128

def rd(*a):
    h = 2166136261
    for v in a:
        h = ((h ^ (v & 0xffffffff)) * 16777619) & 0xffffffff
    return ((h ^ (h >> 15)) & 0xffff) / 65535.0

# ---- 画面写真から拾った色をそのまま使う ----
OUT   = (0x06, 0x1c, 0x1b)      # アウトライン
LITE  = (0x8f, 0xf0, 0xdd)      # 枠のいちばん外（ハイライト）
MID   = (0x7f, 0xe3, 0xcf)      # 枠の中間
BAND  = (0x4f, 0xc9, 0xb4)      # 枠の本体
SEP   = (0x1f, 0x6f, 0x69)      # 枠の内側の影
BODY  = (0x2e, 0x9b, 0x92)      # 中身
SPEC  = (0x3f, 0xb3, 0xa6)      # 草のつぶ
WHITE = (0xff, 0xff, 0xff)      # 主人公と同じアウトライン

BASE = 7            # 枠の最低の太さ
def fringe(t):
    """枠の内側のふち。草のように不揃いにする"""
    v = rd(t // 2, 7)
    if v < 0.50: return 1
    if v < 0.82: return 2
    if v < 0.95: return 3
    return 4

def depth(x, y, m):
    """開いている辺からの距離と、どの辺か。塞がっていれば None"""
    u, r, d, l = bool(m&UP), bool(m&RIGHT), bool(m&DOWN), bool(m&LEFT)
    ul, ur, dr, dl = bool(m&UL), bool(m&UR), bool(m&DR), bool(m&DL)
    best, side, tan = 99, None, 0
    if not u and y < best:           best, side, tan = y, 'U', x
    if not d and (S-1-y) < best:     best, side, tan = S-1-y, 'D', x
    if not l and x < best:           best, side, tan = x, 'L', y
    if not r and (S-1-x) < best:     best, side, tan = S-1-x, 'R', y
    # 内側の角。斜めだけが空いている場所
    for (ca, cb, cd, px_, py_) in [(u, l, ul, x, y), (u, r, ur, S-1-x, y),
                                   (d, l, dl, x, S-1-y), (d, r, dr, S-1-x, S-1-y)]:
        if ca and cb and not cd:
            dd = max(px_, py_)
            if dd < best: best, side, tan = dd, 'C', px_ + py_
    return (best, side, tan) if side else (99, None, 0)

def make_ground(m):
    im = Image.new('RGBA', (S, S), (0, 0, 0, 0))
    px = im.load()
    for y in range(S):
        for x in range(S):
            d, side, tan = depth(x, y, m)
            w = BASE + fringe(tan)
            if d == 0:                      c = WHITE   # 主人公と同じ白いふち
            elif d == 1:                    c = OUT     # その内側の黒い線
            elif d <= 3:                    c = MID     # 枠の上の面
            elif d < w:                     c = BAND    # 枠の本体
            elif d == w:                    c = SEP     # 中身との境目
            else:
                # 中身は平らにして、主人公より目立たせない
                c = BODY
            px[x, y] = c + (255,)
    return im

# ---------------- 壊せるブロック：四角を少し崩す ----------------
PB = (0xa0, 0x6a, 0xa8); PS = (0x7a, 0x4a, 0x86)
PM = (0x4a, 0x22, 0x54); PH = (0xc4, 0x9a, 0xc8)
PO = (0x1a, 0x08, 0x20)
PL = (0xe4, 0xcd, 0xe8)      # 外側のふち。白寄りの薄紫

def row_cuts(row):
    widths, total = [], 0
    while total < S:
        w = 6 + int(rd(row, len(widths), 5) * 9)
        if total + w > S - 5: w = S - total
        widths.append(w); total += w
    cuts, acc = set(), 0
    for w in widths:
        cuts.add(acc); acc += w
    return cuts

def make_breakable():
    im = Image.new('RGBA', (S, S), (0, 0, 0, 0))
    px = im.load()
    # 外形を少し崩す。辺は ±1px、角は 2〜3px 欠けさせる
    def inset(t, seed):
        # 四角さを残しつつ、ときどき 1 ドットだけ欠けさせる
        v = rd(t // 4, seed)
        return 1 if v > 0.78 else 0
    solid = [[True]*S for _ in range(S)]
    for x in range(S):
        for k in range(inset(x, 1)):  solid[k][x] = False
        for k in range(inset(x, 2)):  solid[S-1-k][x] = False
    for y in range(S):
        for k in range(inset(y, 3)):  solid[y][k] = False
        for k in range(inset(y, 4)):  solid[y][S-1-k] = False
    for (sx, sy, dx, dy, seed) in [(0,0,1,1,11),(S-1,0,-1,1,12),(0,S-1,1,-1,13),(S-1,S-1,-1,-1,14)]:
        n = 1 + int(rd(seed) * 2)   # 角は 1〜2 ドットだけ落とす
        for a in range(n):
            for b in range(n - a):
                solid[sy + dy*a][sx + dx*b] = False
    bounds = [0, 7, 16, 23, 32]
    cuts_by_row = [row_cuts(i) for i in range(4)]
    for y in range(S):
        row = next(i for i in range(4) if bounds[i] <= y < bounds[i+1])
        iny = y - bounds[row]
        cuts = cuts_by_row[row]
        for x in range(S):
            if not solid[y][x]: continue
            col = max([c for c in cuts if c <= x], default=0)
            if iny == 0 or x in cuts:   c = PM
            elif iny == 1:              c = PH
            else:                       c = PB
            px[x, y] = c + (255,)
    # 欠け
    for i in range(2):
        cx = 5 + int(rd(i, 11) * (S - 12)); cy = 6 + int(rd(i, 23) * (S - 14))
        for dx in range(2 + int(rd(i, 31) * 2)):
            for dy in range(2):
                if solid[min(S-1, cy+dy)][min(S-1, cx+dx)]:
                    px[min(S-1, cx+dx), min(S-1, cy+dy)] = PM + (255,)
    # 崩した形に沿ってアウトラインを引く。
    # 外側を明るく、そのひとつ内側を黒くする（外が黒・内が白の反転）
    def is_edge(x, y):
        if not solid[y][x]: return False
        for dx, dy in ((1,0),(-1,0),(0,1),(0,-1)):
            nx, ny = x+dx, y+dy
            if not (0 <= nx < S and 0 <= ny < S) or not solid[ny][nx]:
                return True
        return False
    edge = {(x, y) for y in range(S) for x in range(S) if is_edge(x, y)}
    inner = set()
    for (ex, ey) in edge:
        for dx, dy in ((1,0),(-1,0),(0,1),(0,-1)):
            nx, ny = ex+dx, ey+dy
            if 0 <= nx < S and 0 <= ny < S and solid[ny][nx] and (nx, ny) not in edge:
                inner.add((nx, ny))
    for (x, y) in inner: px[x, y] = PO + (255,)
    for (x, y) in edge:  px[x, y] = (0xff, 0xff, 0xff) + (255,)
    return im

def canon(m):
    u, r, d, l = bool(m&UP), bool(m&RIGHT), bool(m&DOWN), bool(m&LEFT)
    k = m & (UP|RIGHT|DOWN|LEFT)
    if u and l and (m&UL): k |= UL
    if u and r and (m&UR): k |= UR
    if d and r and (m&DR): k |= DR
    if d and l and (m&DL): k |= DL
    return k

uniq, idx = [], {}
for m in range(256):
    k = canon(m)
    if k not in idx: idx[k] = len(uniq); uniq.append(k)

COLS, ROWS = 8, 6
sheet = Image.new('RGBA', (COLS*S, ROWS*S), (0,0,0,0))
for i, k in enumerate(uniq):
    sheet.paste(make_ground(k), ((i%COLS)*S, (i//COLS)*S))
sheet.resize((COLS*S*2, ROWS*S*2), Image.NEAREST).save('tile_ground_auto.png')
make_breakable().resize((S*2, S*2), Image.NEAREST).save('tile_breakable.png')

# 隠しブロックのパレットのアイコン（tile_hidden.png）は gen_hidden_cracked.py が作る。
# 見た目２のアイコンも見た目２の地形から作りたいので、両方の地形を読むそちらへ移した

grid = [
 "..................",
 "......####........",
 "..................",
 ".####.......#####.",
 ".#..........#....#",
 ".#####......#....#",
 ".#####......######",
 ".#####..##########",
]
W, H = 18, 8
bg = Image.new('RGBA', (W*S, H*S), (0x1a, 0x3a, 0x3f, 255))
def solid(cx, cy): return 0 <= cy < H and 0 <= cx < W and grid[cy][cx] == '#'
for cy in range(H):
    for cx in range(W):
        if not solid(cx, cy): continue
        mm = 0
        for b,(dx,dy) in [(UP,(0,-1)),(RIGHT,(1,0)),(DOWN,(0,1)),(LEFT,(-1,0)),
                          (UL,(-1,-1)),(UR,(1,-1)),(DR,(1,1)),(DL,(-1,1))]:
            if solid(cx+dx, cy+dy): mm |= b
        bg.paste(make_ground(canon(mm)), (cx*S, cy*S))
brk = make_breakable()
for pos in [(6,5),(7,5),(8,5),(6,6),(7,6),(8,6)]:
    bg.alpha_composite(brk, (pos[0]*S, pos[1]*S))
cat = Image.open(os.path.join(ASSETS, 'player', 'player_idle_r.png')).convert('RGBA')
f = cat.crop((0,0,64,64)).resize((int(S*1.3), int(S*1.3)), Image.NEAREST)
bg.alpha_composite(f, (2*S+4, 4*S-int(S*1.3)))
bg.alpha_composite(f, (13*S, 7*S-int(S*1.3)))
bg.resize((W*S*3, H*S*3), Image.NEAREST).save('preview_grass.png')
print('tiles', len(uniq))
