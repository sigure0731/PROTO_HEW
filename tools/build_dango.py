# build_dango.py — 見た目２のプレイヤー（ダンゴムシ）を作る
#
#   py -3 tools/build_dango.py
#
# 元データは tools/src/dango.png（38×17 ドット、右向き、白いふち付き）。
# これは手で描いてもらった絵なので、ここでは描き直さず、
# キツネと同じ 64px のコマに置いて、左右の向きと残像を作るだけにする。
#
# 出力：assets/look2/player/
#   dango_r.png / dango_l.png と JSON（1 コマ）
#   dango_ghost*.png（ダッシュの残像。build_fox.py と同じ色の段階）
#   preview_dango.png（確認用。キツネと並べたもの。ゲームでは使わない）

from PIL import Image
import json
import os

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
SRC = os.path.join(HERE, 'src', 'dango.png')
OUTDIR = os.path.join(ROOT, 'assets', 'look2', 'player')
os.makedirs(OUTDIR, exist_ok=True)

FRAME = 64   # キツネのコマと同じ大きさ。表示の大きさ（83.2px）と当たり判定をそのまま使える
FOOT = 57    # 足元の行（build_fox.py と同じ）。絵の最終行を FOOT - 1 に置く

# キツネの絵は「1 ドット = テクスチャの 1px」で、白いふちも 1px。
# ダンゴムシも同じ密度のドット絵なので、拡大も縮小もしないで置く。
# 拡大すると、キツネとドットの大きさがそろわなくなる
src = Image.open(SRC).convert('RGBA')
bb = src.getbbox()
body = src.crop(bb)
bw, bh = body.size

if bw > FRAME or bh > FOOT:
    raise SystemExit('絵がコマに入りません：%dx%d' % (bw, bh))

def place(im):
    """64px のコマに置く。横は真ん中、縦は下を足元の線にそろえる"""
    out = Image.new('RGBA', (FRAME, FRAME), (0, 0, 0, 0))
    w, h = im.size
    out.alpha_composite(im, ((FRAME - w) // 2, FOOT - h))
    return out

# --- 動かすための部品 ---
#
# 元の絵の下 3 行（14〜16 行目）が脚。15・16 行目に、5 ドットおきに
# 「白いふち＋黒い脚」の 2 ドットが並んでいる（元の絵を見て数えた）。
# 14 行目は胴の下のふちと脚の付け根が混ざっているので動かさない
LEG_TOP = bh - 2      # 15 行目。ここから下を脚として動かす
LEG_PITCH = 5         # 脚の間隔（ドット）
LEG_ORIGIN = 2        # 16 行目のいちばん左の脚の x。脚の番号を数える基準

def legs_moved(src, step):
    """脚を 1 本おきに前後へ 1 ドットずらす。step は 0〜3 の歩きのコマ。
    偶数番の脚と奇数番の脚を逆に動かすと、交互に足を出しているように見える"""
    swing = [0, 1, 0, -1][step]
    out = src.copy()
    sp, op = src.load(), out.load()
    w, h = src.size

    for y in range(LEG_TOP, h):
        for x in range(w):
            op[x, y] = (0, 0, 0, 0)

    for y in range(LEG_TOP, h):
        for x in range(w):
            if sp[x, y][3] == 0:
                continue
            leg = (x - LEG_ORIGIN + 1) // LEG_PITCH
            dx = swing if leg % 2 == 0 else -swing
            nx = x + dx
            if 0 <= nx < w:
                op[nx, y] = sp[x, y]
    return out

SQUASH_ROW = 9        # 甲羅の真ん中あたり。ここを 1 行抜いて、少しつぶれた形にする

def squashed(src):
    """甲羅を 1 行だけつぶす。抜いた分は上を 1 行下げて埋める（下と脚は動かさない）。
    呼吸や歩くときの上下の揺れに見える。触角も一緒に 1 ドット下がる"""
    w, h = src.size
    out = Image.new('RGBA', (w, h), (0, 0, 0, 0))
    out.paste(src.crop((0, SQUASH_ROW + 1, w, h)), (0, SQUASH_ROW + 1))
    out.paste(src.crop((0, 0, w, SQUASH_ROW)), (0, 1))
    return out

# 待機：ほとんど止まっていて、ときどき息をする（4 コマ、ゲーム側で 4fps）
IDLE = [body, body, squashed(body), body]

# 歩き：脚を交互に出し、足を出し切ったところで少し沈む（4 コマ、ゲーム側で 10fps）
WALK = [legs_moved(body, 0), squashed(legs_moved(body, 1)),
        legs_moved(body, 2), squashed(legs_moved(body, 3))]

# --- 丸まり（ダッシュ中と空中。ゲーム側 PlayerController::UpdateRoll） ---
#
# 立った姿と同じ描き方で、玉にした甲羅を描く：
#   ・板と板の間は白い細い線（立った姿の縦の白線と同じ）。玉に沿って弓なりに曲げる
#   ・板は上側が明るく、下 1/3 はおなかの暗い帯（立った姿の 10〜13 行目と同じ）
#   ・外のふちは白 1 ドット
# 板の線を少しずつ横へ送って転がす。光の当たる所は動かさない（回るのは体で、光は動かない）。
#
# 試してだめだったもの（同じ失敗をしないように残す）：
#   ・継ぎ目を中心から放射状に（横から見た本当の丸まり方）→ 歯車・CD・風車に見えた
#   ・立った姿の絵をそのまま輪に曲げる → 風車に見えた
import math

OUTLINE = (255, 255, 255, 255)
DARK = (45, 59, 71, 255)
MID = (54, 97, 99, 255)
LIGHT = (76, 156, 156, 255)
SHINE = (108, 198, 198, 255)

BALL = 20             # 直径（ドット、ふち込み）。立った姿の高さ（17 ドット）より少し大きいくらいが「丸まった」に見えた
SEAM_ANGLE = 30.0     # 板の継ぎ目の間隔（度）。立った姿の板の幅（4〜5 ドット）と同じくらいに見える間隔
BELLY = 0.38          # 半径に対する、おなかの暗い帯の始まり（中心より下）
ROLL_FRAMES = 4       # 1 コマで継ぎ目の 1/4 だけ送り、4 コマで継ぎ目 1 本分 → 元の絵に戻ってつながる

def ball(frame, w=BALL, h=BALL, legs=False):
    """丸まった玉。w・h を変えると楕円（開きかけ・丸まりかけのコマに使う）。
    legs=True なら下に脚を 2 行のぞかせる（立った姿の脚の並びと同じ 5 ドットおき）"""
    leg_rows = 2 if legs else 0
    im = Image.new('RGBA', (w, h + leg_rows), (0, 0, 0, 0))
    px = im.load()
    cx, cy = (w - 1) / 2.0, (h - 1) / 2.0
    rx, ry = w / 2.0, h / 2.0
    phase = SEAM_ANGLE * frame / ROLL_FRAMES

    # 形：楕円の中かどうか。ふちは「中の点のうち、上下左右のどれかが外」の所に白で付ける。
    # 楕円でも円でもふちが 1 ドットにそろう（半径から計算すると、平たい所でふちが太くなった）
    def inside(x, y):
        return ((x - cx) / rx) ** 2 + ((y - cy) / ry) ** 2 <= 1.0 - 0.07

    for y in range(h):
        for x in range(w):
            if not inside(x, y):
                continue
            if not (inside(x - 1, y) and inside(x + 1, y) and inside(x, y - 1) and inside(x, y + 1)):
                px[x, y] = OUTLINE
                continue

            # ふちの内側を、半径 1 の玉の上の位置に直して塗る
            nx = (x - cx) / (rx - 1.0)
            ny = (y - cy) / (ry - 1.0)
            dy = ny
            half = math.sqrt(max(0.0001, 1.0 - dy * dy))
            angle = math.degrees(math.asin(max(-1.0, min(1.0, nx / half))))
            f = ((angle - phase) / SEAM_ANGLE) % 1.0

            if dy > BELLY:
                col = DARK                       # おなかの帯
            elif dy > BELLY - 0.3:
                col = MID                        # 帯のすぐ上は中間色
            else:
                # 上側。板の後ろ寄り（継ぎ目の手前）を明るくすると、板が重なって見える
                col = LIGHT if f < 0.55 else MID
                if dy < -0.55 and -nx < 0.2 and f < 0.55:
                    col = SHINE                  # てっぺんの光（左寄り）

            # 継ぎ目の白線。継ぎ目の列から半ドット以内（ドットに直して比べる）。
            # 玉の左右の端では線が詰まってつぶれるので、真ん中寄り（-70〜70 度）だけ引く
            for k in range(-6, 7):
                a = phase + k * SEAM_ANGLE
                if abs(a) < 70 and abs(nx - half * math.sin(math.radians(a))) * (rx - 1.0) < 0.5:
                    col = OUTLINE
                    break
            px[x, y] = col

    if legs:
        # 立った姿の脚（15・16 行目）と同じ「白いふち＋暗い脚」の 2 ドットを 5 ドットおきに
        for x in range(3, w - 3, LEG_PITCH):
            px[x, h] = OUTLINE
            px[x + 1, h] = DARK
            px[x, h + 1] = OUTLINE
            px[x + 1, h + 1] = MID
    # 下の行が空くことがある。足元の線にそろえるため、絵のある所だけに切る
    return im.crop(im.getbbox())

ROLL = [ball(i) for i in range(ROLL_FRAMES)]

def write_json(name, count):
    frames = {}
    for i in range(count):
        frames['f%02d' % i] = {
            "frame": {"x": i * FRAME, "y": 0, "w": FRAME, "h": FRAME},
            "rotated": False, "trimmed": False,
            "spriteSourceSize": {"x": 0, "y": 0, "w": FRAME, "h": FRAME},
            "sourceSize": {"w": FRAME, "h": FRAME}}
    doc = {"frames": frames,
           "meta": {"app": "g", "version": "1.0",
                    "image": name + ".png",
                    "format": "RGBA8888",
                    "size": {"w": FRAME * count, "h": FRAME}, "scale": "1"}}
    with open(os.path.join(OUTDIR, name + '.json'), 'w', encoding='utf-8') as f:
        json.dump(doc, f, ensure_ascii=False, indent=1)

def write_sheet(name, frames):
    """右向きと左向きのシートと JSON を書き出す"""
    right = Image.new('RGBA', (FRAME * len(frames), FRAME), (0, 0, 0, 0))
    left = Image.new('RGBA', (FRAME * len(frames), FRAME), (0, 0, 0, 0))
    for i, f in enumerate(frames):
        cell = place(f)
        right.paste(cell, (i * FRAME, 0))
        left.paste(cell.transpose(Image.FLIP_LEFT_RIGHT), (i * FRAME, 0))
    right.save(os.path.join(OUTDIR, name + '_r.png'))
    left.save(os.path.join(OUTDIR, name + '_l.png'))
    write_json(name + '_r', len(frames))
    write_json(name + '_l', len(frames))

# 1 コマの絵（ジャンプ・ダッシュ・スライディング用）
write_sheet('dango', [body])
write_sheet('dango_idle', IDLE)
write_sheet('dango_walk', WALK)
write_sheet('dango_roll', ROLL)   # 左向きは鏡写し＝逆回転になる

# 丸まりかけ・開きかけ。玉から急に虫へ（またはその逆）切り替わると唐突だったので、間に挟む。
#   OPEN_OVAL：横に開きかけた楕円の玉から、脚が出てきたところ
#   立った姿を 1 行つぶしたもの（息をするコマと同じ）：体を伸ばしきる直前
# 丸まるときはこの逆の順（ゲーム側 PlayerController の Curl / Uncurl）
OPEN_OVAL = ball(0, 26, 16, legs=True)
UNCURL = [ball(0), OPEN_OVAL, squashed(body)]
CURL = [squashed(body), OPEN_OVAL]
write_sheet('dango_uncurl', UNCURL)
write_sheet('dango_curl', CURL)

right = place(body)

# 残像はダッシュ中にしか出ず、見た目２ではダッシュ中はいつも丸まっているので、玉の形で作る
ghost_src = place(ROLL[0])

# --- 残像。build_fox.py と同じ色の段階で塗り替える ---
RAMPS = {
    '':  [(205,205,255),(236,236,255),(243,243,255),(249,249,255)],
    '_b':[(28,106,140),(39,122,158),(83,174,213),(114,204,243)],
    '_g':[(32,120,72),(44,140,86),(96,194,126),(132,222,158)],
    '_o':[(150,78,24),(176,98,34),(226,146,62),(248,182,96)],
    '_p':[(96,52,132),(118,66,156),(166,110,206),(198,150,236)],
    '_r':[(140,38,44),(166,50,54),(214,86,88),(240,124,122)],
    '_y':[(152,124,26),(180,150,36),(226,200,70),(246,228,112)],
}
for key, ramp in RAMPS.items():
    out = Image.new('RGBA', (FRAME, FRAME), (0, 0, 0, 0))
    sp, op = ghost_src.load(), out.load()
    alpha = 216 if key == '' else 255
    for y in range(FRAME):
        for x in range(FRAME):
            r, g, b, a = sp[x, y]
            if a == 0:
                continue
            lum = (0.299 * r + 0.587 * g + 0.114 * b) / 255.0
            op[x, y] = ramp[min(3, int(lum * 4))] + (alpha,)
    out.save(os.path.join(OUTDIR, 'dango_ghost%s.png' % key))

# --- 確認用：キツネの待機 1 コマと並べ、ゲームと同じ 1.3 倍の 3 倍で見る ---
fox = Image.open(os.path.join(ROOT, 'assets', 'player', 'player_idle_r.png')).convert('RGBA')
fox = fox.crop((0, 0, FRAME, FRAME))
pad = 8

# 1 段目：キツネと並べる。2 段目：待機 4 コマ。3 段目：歩き 4 コマ
# 4 段目：丸まり 4 コマ。5 段目：丸まりかけ（CURL）と開きかけ（UNCURL）
rows = [[fox, right], [place(f) for f in IDLE], [place(f) for f in WALK], [place(f) for f in ROLL],
        [place(f) for f in CURL] + [place(f) for f in UNCURL]]
cols = max(len(r) for r in rows)
sheet = Image.new('RGBA', (FRAME * cols + pad * (cols + 1), (FRAME + pad) * len(rows) + pad), (110, 170, 120, 255))

for r, row in enumerate(rows):
    top = pad + r * (FRAME + pad)
    for c, cell in enumerate(row):
        sheet.alpha_composite(cell, (pad + c * (FRAME + pad), top))

    # 足元の線（当たり判定の下端）
    for x in range(sheet.size[0]):
        sheet.putpixel((x, top + FOOT), (255, 80, 80, 255))

view = 4   # ゲームでは 1.3 倍。細部が見えるように大きめに
sheet = sheet.resize((sheet.size[0] * view, sheet.size[1] * view), Image.NEAREST)
sheet.save(os.path.join(OUTDIR, 'preview_dango.png'))

print('dango %dx%d -> %s' % (bw, bh, OUTDIR))
