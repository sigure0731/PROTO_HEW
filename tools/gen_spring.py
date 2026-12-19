# gen_spring.py — ばね（1 マス）。踏む・触れると上へ跳ね上げる
#
#   py -3 tools/gen_spring.py
#
# 出力（assets/）：
#   tile_spring.png / tile_spring.json  3 コマ横並び（0：縮んだ待機、1：伸びきり、2：戻りかけ）
#   tile_spring_icon.png                 エディタのパレット用（待機の 1 コマ）
#   tile_spring_right.png / _left.png    横向きのばね（右へ・左へ弾く）。上向きの絵を回しただけで、コマの並びは同じ
#   tile_spring_right_icon.png / _left_icon.png  そのパレット用
#   preview_spring.png                   確認用（主人公と並べたもの。ゲームでは使わない）
#
# 跳ねたときは 1 → 2 → 0 と流す（ゲーム側 SpringComponent）。
# 見た目２の色は build_look2.py が、この絵の形のまま色だけ置き換えて作る。

import json
import os

import pixel
from pixel import S

# ------------------------------------------------------------ 色
#
# 上の板は「乗ると何か起きる」と分かるよう赤系にする（針の赤とは明るさを変えて見分ける）。
# ばねの線は地形の色に寄せた落ち着いた灰青

PAD_HI  = (0xff, 0x9a, 0x7a)
PAD     = (0xe2, 0x4e, 0x3c)
PAD_SH  = (0x9a, 0x2a, 0x2a)
COIL_HI = (0xc8, 0xdc, 0xe2)
COIL    = (0x7c, 0x98, 0xa6)
BASE    = (0x3a, 0x46, 0x52)
BASE_HI = (0x5c, 0x6c, 0x7a)

# ------------------------------------------------------------ 形
#
# 下から 土台（4 行）・ばね・板（4 行）。板の高さだけコマごとに変える。
# 待機で板の上面が 14 行目 → ゲーム側の当たり判定もこの高さに合わせている（SpringComponent の説明）

BASE_TOP = 27        # 土台の上の行（27〜30 行目。31 行目は白いふちの場所）
PAD_ROWS = 4

# コマごとの板の上の行。0：待機、1：伸びきり、2：戻りかけ
PAD_TOPS = [14, 2, 8]

def frame(pad_top):
    im = pixel.new()
    px = im.load()

    def put(x, y, c):
        px[x, y] = c + (255,)

    # 土台：平たい台。上の行だけ明るく
    for y in range(BASE_TOP, BASE_TOP + 4):
        for x in range(6, 26):
            put(x, y, BASE_HI if y == BASE_TOP else BASE)

    # ばね：板の下から土台の上まで。2 行の線と 1 行のすき間をくり返し、左右に少しずつずらしてねじれに見せる
    coil_top = pad_top + PAD_ROWS
    turn = 0
    y = coil_top
    while y < BASE_TOP:
        shift = 1 if turn % 2 == 0 else -1
        for x in range(10 + shift, 22 + shift):
            put(x, y, COIL_HI)
            if y + 1 < BASE_TOP:
                put(x, y + 1, COIL)
        y += 3
        turn += 1
    # 線と線のすき間でばねが切れて見えないよう、真ん中に細い芯を通す
    for yy in range(coil_top, BASE_TOP):
        if px[15, yy][3] == 0:
            put(15, yy, COIL)
            put(16, yy, COIL)

    # 板：いちばん上。上の行を明るく、下の行を暗く
    for y in range(pad_top, pad_top + PAD_ROWS):
        for x in range(3, 29):
            c = PAD_HI if y == pad_top else PAD_SH if y == pad_top + PAD_ROWS - 1 else PAD
            put(x, y, c)

    return pixel.add_outline(im)

def write_json(name, count):
    """AnimatorComponent が読むコマの並び（tools/build_dango.py と同じ形）"""
    size = S * pixel.SCALE
    frames = {}
    for i in range(count):
        frames['f%02d' % i] = {
            "frame": {"x": i * size, "y": 0, "w": size, "h": size},
            "rotated": False, "trimmed": False,
            "spriteSourceSize": {"x": 0, "y": 0, "w": size, "h": size},
            "sourceSize": {"w": size, "h": size}}
    doc = {"frames": frames,
           "meta": {"app": "g", "version": "1.0", "image": name + ".png",
                    "format": "RGBA8888", "size": {"w": size * count, "h": size}, "scale": "1"}}
    with open(pixel.asset(name + '.json'), 'w', encoding='utf-8') as f:
        json.dump(doc, f, ensure_ascii=False, indent=1)

if __name__ == '__main__':
    frames = [frame(t) for t in PAD_TOPS]

    sheet = pixel.new(S * len(frames), S)
    for i, f in enumerate(frames):
        sheet.paste(f, (i * S, 0))

    pixel.save(sheet, 'tile_spring.png')
    write_json('tile_spring', len(frames))
    pixel.save(frames[0], 'tile_spring_icon.png')

    # 横向き：上向きの絵を回す。右へ弾くばねは、土台が左（壁側）・板が右。
    # コマの並びは上向きと同じなので、JSON は tile_spring.json をそのまま使う
    from PIL import Image
    for name, turn in (('tile_spring_right', Image.Transpose.ROTATE_270),
                       ('tile_spring_left', Image.Transpose.ROTATE_90)):
        side = [f.transpose(turn) for f in frames]
        side_sheet = pixel.new(S * len(side), S)
        for i, f in enumerate(side):
            side_sheet.paste(f, (i * S, 0))
        pixel.save(side_sheet, name + '.png')
        pixel.save(side[0], name + '_icon.png')

    # 主人公と並べて、情報量が多すぎないか確かめる
    pixel.preview(frames, 'preview_spring.png')
