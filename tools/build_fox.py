from PIL import Image
import os, glob
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)              # プロジェクトの直下
os.chdir(HERE)                            # cut/ を読むのでここが基準

# 出力先：assets/player/
OUTDIR = os.path.join(ROOT, 'assets', 'player')
os.makedirs(OUTDIR, exist_ok=True)

FRAME = 64          # 1 コマ（既存のスプライトシートと同じ）
FOOT  = 57          # 足元を置く行。コライダーの下端と同じ高さ

cells = {}
for f in sorted(glob.glob('cut/a*.png')):
    k = os.path.basename(f)[1:3]
    cells[k] = Image.open(f).convert('RGBA')

sw, sh = next(iter(cells.values())).size
MARGIN = 1                      # 白いふちを描くための余白
scale = (FRAME - MARGIN * 2) / sw
tw, th = FRAME - MARGIN * 2, int(round(sh * scale))
print('元 %dx%d → %dx%d' % (sw, sh, tw, th))

# --- 元絵の色を集めて、縮小後にその色へ寄せる（にじみを消す） ---
pal = []
counts = {}
for im in cells.values():
    for c in im.getdata():
        if c[3] > 200:
            counts[c[:3]] = counts.get(c[:3], 0) + 1
top = sorted(counts.items(), key=lambda kv: -kv[1])
for col, n in top:
    if len(pal) >= 12:
        break
    if all(abs(col[0]-p[0]) + abs(col[1]-p[1]) + abs(col[2]-p[2]) > 60 for p in pal):
        pal.append(col)
print('使う色', ['#%02x%02x%02x' % c for c in pal])

def snap(c):
    best, bd = pal[0], 1 << 30
    for p in pal:
        d = (c[0]-p[0])**2 + (c[1]-p[1])**2 + (c[2]-p[2])**2
        if d < bd: bd, best = d, p
    return best

def shrink(im):
    small = im.resize((tw, th), Image.BOX)

    # にじみを消してから、そのコマ自身のいちばん下を足元とみなす。
    # 元絵はポーズごとに足の高さが違うので、共通の枠で置くと
    # コマによって浮いて見える
    clean = Image.new('RGBA', (tw, th), (0, 0, 0, 0))
    sp, cp = small.load(), clean.load()
    for y in range(th):
        for x in range(tw):
            r, g, b, a = sp[x, y]
            if a >= 120:
                cp[x, y] = snap((r, g, b)) + (255,)

    bb = clean.getbbox()
    out = Image.new('RGBA', (FRAME, FRAME), (0, 0, 0, 0))

    if bb is None:
        return out

    # 下をそろえる。横は元の枠のまま動かさない（頭の位置を保つ）
    out.alpha_composite(clean.crop((0, bb[1], tw, bb[3])),
                        (MARGIN, FOOT - (bb[3] - bb[1])))
    return out

base = {k: shrink(im) for k, im in cells.items()}

LEG_ROWS = 13        # 下から何行を「脚」として動かさないか
LEG_X    = 26        # この x より右だけを脚とみなす。
                     # 走りのポーズでは尻尾も下の行に来るので、
                     # 行だけで判定すると尻尾まで固定されて筋が出る

def _leg_top(im):
    bb = im.getbbox()
    return (bb[3] - LEG_ROWS) if bb else 0

def body_lift(im, amount):
    """脚を地面につけたまま、上半身だけ持ち上げる。
    空いた行は脚の上端を伸ばして埋めるので、切れ目ができない"""
    if amount == 0:
        return im.copy()
    W, H = im.size
    legTop = _leg_top(im)
    out = Image.new('RGBA', (W, H), (0, 0, 0, 0))
    px, op = im.load(), out.load()
    for y in range(H):
        for x in range(W):
            c = px[x, y]
            if c[3] == 0:
                continue
            if y >= legTop and x >= LEG_X:
                op[x, y] = c
            else:
                ny = y - amount
                if 0 <= ny < H:
                    op[x, ny] = c
    for x in range(LEG_X, W):
        top = px[x, legTop] if 0 <= legTop < H else (0, 0, 0, 0)
        if top[3] == 0:
            continue
        for y in range(max(0, legTop - amount), legTop):
            if op[x, y][3] == 0:
                op[x, y] = top
    return out

def tail_sway(im, amount, pivotX=30):
    """付け根から先へいくほど大きく縦に振る。脚の行には触らない"""
    if amount == 0:
        return im.copy()
    W, H = im.size
    legTop = _leg_top(im)
    out = Image.new('RGBA', (W, H), (0, 0, 0, 0))
    px, op = im.load(), out.load()
    for x in range(W):
        dy = int(round(-amount * (pivotX - x) / pivotX)) if x < pivotX else 0
        for y in range(H):
            c = px[x, y]
            if c[3] == 0:
                continue
            ny = y + dy if (y < legTop or x < LEG_X) else y
            if 0 <= ny < H:
                op[x, ny] = c
    return out

OUTLINE = (0xff, 0xff, 0xff, 255)   # まわりの白いふち

def add_outline(im):
    """シルエットの外側 1 ドットを白くする。
    他のオブジェクトと同じ「外が白・内が黒」にそろえる"""
    W, H = im.size
    px = im.load()
    solid = [[px[x, y][3] > 0 for x in range(W)] for y in range(H)]
    out = im.copy()
    op = out.load()
    for y in range(H):
        for x in range(W):
            if solid[y][x]:
                continue
            for dx, dy in ((1,0),(-1,0),(0,1),(0,-1),(1,1),(1,-1),(-1,1),(-1,-1)):
                nx, ny = x + dx, y + dy
                if 0 <= nx < W and 0 <= ny < H and solid[ny][nx]:
                    op[x, y] = OUTLINE
                    break
    return out

def anim(im, lift=0, sway=0):
    out = tail_sway(body_lift(im, lift), sway)
    # 尻尾を下へ振ったとき、地面の線（FOOT 行）より下へはみ出さないようにする
    op = out.load()
    for y in range(FOOT, out.size[1]):
        for x in range(out.size[0]):
            op[x, y] = (0, 0, 0, 0)
    # 白いふちは動かしたあとに付ける。先に付けると振りでちぎれる
    return add_outline(out)



def bob(im, dy):
    out = Image.new('RGBA', (FRAME, FRAME), (0, 0, 0, 0))
    out.alpha_composite(im, (0, dy))
    return out

SETS = {
    # 待機：立ち姿のまま、尻尾だけゆっくり左右（上下）に振る
    # 待機：歩きの 1 コマ目と同じポーズを土台にして、
    # 呼吸（上半身の上下 2px）と尻尾の振り（±4px）を重ねる。
    # 土台をそろえておくと、歩き出すときに絵が飛ばない
    'idle':  [anim(base['00'], 0,  0), anim(base['00'], 1,  2),
              anim(base['00'], 2,  4), anim(base['00'], 2,  2),
              anim(base['00'], 1,  0), anim(base['00'], 0, -2),
              anim(base['00'], 0, -4), anim(base['00'], 0, -2)],
    # 歩き：1 段目の 4 ポーズに、上半身の上下と尻尾の振りを重ねる
    'walk':  [anim(base['00'], 0,  0), anim(base['00'], 1,  2),
              anim(base['01'], 1,  1), anim(base['01'], 0,  0),
              anim(base['02'], 0, -1), anim(base['02'], 1, -2),
              anim(base['03'], 1, -1), anim(base['03'], 0,  0)],
    # ダッシュ：走りの伸縮に合わせて、上下も尻尾も大きく振る
    'dash':  [anim(base['13'], 0,  3), anim(base['10'], 2,  1),
              anim(base['11'], 2, -2), anim(base['12'], 0, -3),
              anim(base['11'], 2, -1), anim(base['10'], 2,  2)],
    # ジャンプ：かがむ→跳ぶ→丸まる
    'jump':  [anim(base['20'], 0,  2), anim(base['21'], 0, -3),
              anim(base['22'], 0,  1)],
    # 座り込み：しばらく立ち止まったときの休憩ポーズ。
    # 尻尾を大きく振って、呼吸もゆっくり入れる
    'sit':   [anim(base['22'], 0,  0), anim(base['22'], 0,  3),
              anim(base['22'], 1,  5), anim(base['22'], 1,  3),
              anim(base['22'], 1,  0), anim(base['22'], 1, -3),
              anim(base['22'], 0, -5), anim(base['22'], 0, -3)],
    # スライディング（しゃがみも同じ絵を使う）：
    # 止まっている時間が長いので、尻尾を大きく振って呼吸も入れる
    'slide': [anim(base['23'], 0,  0), anim(base['23'], 0,  3),
              anim(base['23'], 1,  5), anim(base['23'], 1,  3),
              anim(base['23'], 1,  0), anim(base['23'], 1, -3),
              anim(base['23'], 0, -5), anim(base['23'], 0, -3)],
}

for name, frames in SETS.items():
    sheet = Image.new('RGBA', (FRAME * len(frames), FRAME), (0, 0, 0, 0))
    left  = Image.new('RGBA', (FRAME * len(frames), FRAME), (0, 0, 0, 0))
    for i, f in enumerate(frames):
        sheet.paste(f, (i * FRAME, 0))
        left.paste(f.transpose(Image.FLIP_LEFT_RIGHT), (i * FRAME, 0))
    sheet.save(os.path.join(OUTDIR, 'player_%s_r.png' % name))
    left.save(os.path.join(OUTDIR, 'player_%s_l.png' % name))
    print(name, len(frames), sheet.size)

# --- 残像。ダッシュの 1 コマを色ごとに塗り替える ---
RAMPS = {
    '':  [(205,205,255),(236,236,255),(243,243,255),(249,249,255)],
    '_b':[(28,106,140),(39,122,158),(83,174,213),(114,204,243)],
    '_g':[(32,120,72),(44,140,86),(96,194,126),(132,222,158)],
    '_o':[(150,78,24),(176,98,34),(226,146,62),(248,182,96)],
    '_p':[(96,52,132),(118,66,156),(166,110,206),(198,150,236)],
    '_r':[(140,38,44),(166,50,54),(214,86,88),(240,124,122)],
    '_y':[(152,124,26),(180,150,36),(226,200,70),(246,228,112)],
}
ghost_src = base['11']
for key, ramp in RAMPS.items():
    out = Image.new('RGBA', (FRAME, FRAME), (0, 0, 0, 0))
    sp, op = ghost_src.load(), out.load()
    alpha = 216 if key == '' else 255
    for y in range(FRAME):
        for x in range(FRAME):
            r, g, b, a = sp[x, y]
            if a == 0: continue
            lum = (0.299*r + 0.587*g + 0.114*b) / 255.0
            op[x, y] = ramp[min(3, int(lum * 4))] + (alpha,)
    out.save(os.path.join(OUTDIR, 'player_ghost%s.png' % key))

# --- コマ数が変わるアニメは JSON も作り直す ---
import json
def write_json(name, count, side):
    frames = {}
    for i in range(count):
        frames['f%02d' % i] = {
            "frame": {"x": i * FRAME, "y": 0, "w": FRAME, "h": FRAME},
            "rotated": False, "trimmed": False,
            "spriteSourceSize": {"x": 0, "y": 0, "w": FRAME, "h": FRAME},
            "sourceSize": {"w": FRAME, "h": FRAME}}
    doc = {"frames": frames,
           "meta": {"app": "g", "version": "1.0",
                    "image": "player_%s_%s.png" % (name, side),
                    "format": "RGBA8888",
                    "size": {"w": FRAME * count, "h": FRAME}, "scale": "1"}}
    with open(os.path.join(OUTDIR, 'player_%s_%s.json' % (name, side)), 'w', encoding='utf-8') as f:
        json.dump(doc, f, ensure_ascii=False, indent=1)

for side in ('r', 'l'):
    write_json('idle', len(SETS['idle']), side)
    write_json('slide', len(SETS['slide']), side)
    write_json('sit', len(SETS['sit']), side)
print('待機 %d コマ / スライディング %d コマ の JSON を作成'
      % (len(SETS['idle']), len(SETS['slide'])))

# 確認用
rows = list(SETS.items())
cols = max(len(v) for _, v in rows)
Z = 3
prev = Image.new('RGBA', (cols*FRAME*Z, len(rows)*FRAME*Z), (0x2a,0x33,0x30,255))
for r, (name, frames) in enumerate(rows):
    for c, f in enumerate(frames):
        prev.alpha_composite(f.resize((FRAME*Z, FRAME*Z), Image.NEAREST), (c*FRAME*Z, r*FRAME*Z))
prev.save('preview_newfox.png')
print('ok')
