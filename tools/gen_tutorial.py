# gen_tutorial.py — チュートリアルの看板（画面にキー（Z など）を大きく出す）
#
#   py -3 tools/gen_tutorial.py
#
# 出力（assets/）：
#   tile_tutorial.png                        看板。横にキーの文字（GLYPH_ORDER の順）、縦に状態（SIGN_ROWS の順）
#   tile_tutorial_icon.png                   エディタのパレット用（点いている Z）
#   ui_tutorial_panel_tl.png など 9 枚       触れたときに上に出す板を 9 つに切ったもの
#                                            （角 4 つ・辺 4 つ・真ん中。辺と真ん中を伸ばして好きな大きさにする）
#   ui_keycap_l / _m / _r.png                キーの形の左・真ん中・右（真ん中を伸ばして文字の幅に合わせる）
#   ui_mark_tap.png / ui_mark_hold.png       「押す」の点 /「押し続ける」の棒
#   preview_tutorial.png                     確認用（主人公と並べたもの。ゲームでは使わない）
#
# 見た目は、角の丸い青緑の板に、左上だけ橙のふち（光が当たっている側）。
# キーの形と、その右の点（押す）・棒（押し続ける）で操作を見せる。
# 板とキーは画面に出す UI なので、地形やオブジェクトと違って白いふちは付けない。
# 看板（ステージに置く物）にはほかのオブジェクトと同じ白いふちを付ける。
#
# 板とキーを切ってあるのは、書く文字（「S or ↓」「Shift」など）の長さで幅を変えるため。
# 1 枚の絵を横に伸ばすと、左右のふちまで太くなってしまう。

from PIL import Image

import pixel
from pixel import S

# ------------------------------------------------------------ 色

PANEL      = (0x0e, 0x5a, 0x52)   # 板の中
PANEL_LIT  = (0x16, 0x76, 0x6a)   # 点いている看板の画面
EDGE       = (0x0a, 0x3a, 0x36)   # 板のふち（右下）
EDGE_LIGHT = (0xf2, 0xa6, 0x3c)   # 板のふち（左上。光が当たっている側）
INK        = pixel.BLACK          # キー・点・棒の線
CABLE      = (0x1e, 0x9a, 0x86)   # 看板から地面へ下りる線

def rounded(w, h, fill, edge, light, cut=2):
    """角を cut ドット落とした四角。ふちは 1 ドット。左上のふちだけ light で塗る"""
    im = Image.new('RGBA', (w, h), (0, 0, 0, 0))
    px = im.load()

    def inside(x, y):
        # 角を斜めに落とす
        for cx, cy in ((0, 0), (w - 1, 0), (0, h - 1), (w - 1, h - 1)):
            if abs(x - cx) + abs(y - cy) < cut:
                return False
        return True

    for y in range(h):
        for x in range(w):
            if not inside(x, y):
                continue
            on_edge = not (inside(x - 1, y) and inside(x + 1, y) and inside(x, y - 1) and inside(x, y + 1)) \
                or x in (0, w - 1) or y in (0, h - 1)
            if on_edge:
                # 上の辺と左の辺は光が当たって明るい
                px[x, y] = (light if (y <= 1 or x <= 1) and not (x >= w - 2 or y >= h - 2) else edge) + (255,)
            else:
                px[x, y] = fill + (255,)
    return im

# ------------------------------------------------------------ キー・点・棒

KEY_W, KEY_H = 24, 12

def keycap(w=KEY_W):
    """キーの形。中は空けておき、ゲーム側で文字（Z など）を書く"""
    im = Image.new('RGBA', (w, KEY_H), (0, 0, 0, 0))
    px = im.load()
    for y in range(KEY_H):
        for x in range(w):
            corner = (x in (0, w - 1)) and (y in (0, KEY_H - 1))
            if corner:
                continue
            if x in (0, w - 1) or y in (0, KEY_H - 1):
                px[x, y] = INK + (255,)
            elif y == KEY_H - 2:
                # 下に 1 行だけ影。押し込めるキーの厚みに見せる
                px[x, y] = EDGE + (255,)
            else:
                px[x, y] = PANEL_LIT + (255,)
    return im

def mark_tap():
    im = Image.new('RGBA', (4, 4), (0, 0, 0, 0))
    px = im.load()
    for y in range(4):
        for x in range(4):
            if (x, y) in ((0, 0), (3, 0), (0, 3), (3, 3)):
                continue
            px[x, y] = INK + (255,)
    return im

def mark_hold():
    im = Image.new('RGBA', (16, 4), (0, 0, 0, 0))
    px = im.load()
    for y in range(4):
        for x in range(16):
            if (x in (0, 15)) and (y in (0, 3)):
                continue
            px[x, y] = INK + (255,)
    return im

# ------------------------------------------------------------ 板（触れたときに出すもの）
#
# ゲームでは 9 枚に切った板を文字に合わせて伸ばす。ここの panel() は確認用の見本

PANEL_W = 112
ROW_H = 20
PAD_TOP = 8
PAD_BOTTOM = 4

def panel(rows):
    return rounded(PANEL_W, PAD_TOP + ROW_H * rows + PAD_BOTTOM, PANEL, EDGE, EDGE_LIGHT, cut=3)

# ------------------------------------------------------------ キーの文字（5 × 7 ドット）
#
# 看板の画面に 2 倍（10 × 14 ドット）で描く。1 マスの看板でも遠くから読めるように、
# フォントで書かずドットで描く（フォントを大きくするとぼやけ、プレイヤーより手前にも出てしまう）。
#
# 並びは TutorialSignComponent.h の GlyphIndex と同じ順にすること（横のコマの番号になる）

GLYPHS = {
    'A': ['.###.', '#...#', '#...#', '#####', '#...#', '#...#', '#...#'],
    'B': ['####.', '#...#', '#...#', '####.', '#...#', '#...#', '####.'],
    'C': ['.###.', '#...#', '#....', '#....', '#....', '#...#', '.###.'],
    'D': ['####.', '#...#', '#...#', '#...#', '#...#', '#...#', '####.'],
    'E': ['#####', '#....', '#....', '####.', '#....', '#....', '#####'],
    'F': ['#####', '#....', '#....', '####.', '#....', '#....', '#....'],
    'G': ['.###.', '#...#', '#....', '#.###', '#...#', '#...#', '.###.'],
    'H': ['#...#', '#...#', '#...#', '#####', '#...#', '#...#', '#...#'],
    'I': ['.###.', '..#..', '..#..', '..#..', '..#..', '..#..', '.###.'],
    'J': ['..###', '...#.', '...#.', '...#.', '#..#.', '#..#.', '.##..'],
    'K': ['#...#', '#..#.', '#.#..', '##...', '#.#..', '#..#.', '#...#'],
    'L': ['#....', '#....', '#....', '#....', '#....', '#....', '#####'],
    'M': ['#...#', '##.##', '#.#.#', '#.#.#', '#...#', '#...#', '#...#'],
    'N': ['#...#', '#...#', '##..#', '#.#.#', '#..##', '#...#', '#...#'],
    'O': ['.###.', '#...#', '#...#', '#...#', '#...#', '#...#', '.###.'],
    'P': ['####.', '#...#', '#...#', '####.', '#....', '#....', '#....'],
    'Q': ['.###.', '#...#', '#...#', '#...#', '#.#.#', '#..#.', '.##.#'],
    'R': ['####.', '#...#', '#...#', '####.', '#.#..', '#..#.', '#...#'],
    'S': ['.####', '#....', '#....', '.###.', '....#', '....#', '####.'],
    'T': ['#####', '..#..', '..#..', '..#..', '..#..', '..#..', '..#..'],
    'U': ['#...#', '#...#', '#...#', '#...#', '#...#', '#...#', '.###.'],
    'V': ['#...#', '#...#', '#...#', '#...#', '#...#', '.#.#.', '..#..'],
    'W': ['#...#', '#...#', '#...#', '#.#.#', '#.#.#', '#.#.#', '.#.#.'],
    'X': ['#...#', '#...#', '.#.#.', '..#..', '.#.#.', '#...#', '#...#'],
    'Y': ['#...#', '#...#', '.#.#.', '..#..', '..#..', '..#..', '..#..'],
    'Z': ['#####', '....#', '...#.', '..#..', '.#...', '#....', '#####'],
    '0': ['.###.', '#...#', '#..##', '#.#.#', '##..#', '#...#', '.###.'],
    '1': ['..#..', '.##..', '..#..', '..#..', '..#..', '..#..', '.###.'],
    '2': ['.###.', '#...#', '....#', '...#.', '..#..', '.#...', '#####'],
    '3': ['####.', '....#', '....#', '.###.', '....#', '....#', '####.'],
    '4': ['...#.', '..##.', '.#.#.', '#..#.', '#####', '...#.', '...#.'],
    '5': ['#####', '#....', '####.', '....#', '....#', '#...#', '.###.'],
    '6': ['.###.', '#....', '#....', '####.', '#...#', '#...#', '.###.'],
    '7': ['#####', '....#', '...#.', '..#..', '..#..', '..#..', '..#..'],
    '8': ['.###.', '#...#', '#...#', '.###.', '#...#', '#...#', '.###.'],
    '9': ['.###.', '#...#', '#...#', '.####', '....#', '....#', '.###.'],
    'UP':    ['..#..', '.###.', '#.#.#', '..#..', '..#..', '..#..', '..#..'],
    'DOWN':  ['..#..', '..#..', '..#..', '..#..', '#.#.#', '.###.', '..#..'],
    'LEFT':  ['.....', '..#..', '.#...', '#####', '.#...', '..#..', '.....'],
    'RIGHT': ['.....', '..#..', '...#.', '#####', '...#.', '..#..', '.....'],
    # Shift は下の FINE_GLYPHS で描く（ここに置くのは並び順を決めるため）。
    # Space は下の受け皿、Enter は折れた矢印（キーボードの刻印と同じ形）
    'SHIFT': None,
    'SPACE': ['.....', '.....', '.....', '.....', '#...#', '#...#', '#####'],
    'ENTER': ['....#', '....#', '..#.#', '.#..#', '#####', '.#...', '..#..'],
    # マウスの左クリック。中身は FINE_GLYPHS
    'CLICK': None,
    # 知らないキーの名前を書いたとき
    '?':     ['.###.', '#...#', '....#', '...#.', '..#..', '.....', '..#..'],
}
GLYPH_ORDER = list(GLYPHS.keys())
GLYPH_SCALE = 2

# 2 倍では入りきらない絵は、1 倍で細かく描く。
#
# Shift は最初、中の抜けた上向きの矢印（キーボードの刻印）だけにしていたが、
# ↑ と見分けがつかず分かりにくかったので、小さな矢印の下に「SHIFT」と字を入れる。
# 字は 3 × 5 ドット（I だけ 1 列）で、5 文字並べて 17 ドット。画面（22 ドット）に収まる
SMALL_FONT = {
    'S': ['###', '#..', '###', '..#', '###'],
    'H': ['#.#', '#.#', '###', '#.#', '#.#'],
    'I': ['#', '#', '#', '#', '#'],
    'F': ['###', '#..', '##.', '#..', '#..'],
    'T': ['###', '.#.', '.#.', '.#.', '.#.'],
}

def small_word(word):
    rows = []
    for y in range(5):
        rows.append('.'.join(SMALL_FONT[ch][y] for ch in word))
    return rows

def centered(rows, width):
    out = []
    for r in rows:
        left = (width - len(r)) // 2
        out.append('.' * left + r + '.' * (width - len(r) - left))
    return out

_shift_word = small_word('SHIFT')
_shift_arrow = ['...#...', '..#.#..', '.#...#.', '###.###', '..#.#..', '..###..']

FINE_GLYPHS = {
    'SHIFT': centered(_shift_arrow, len(_shift_word[0])) + ['.' * len(_shift_word[0])] * 2 + _shift_word,
    # マウス。左のボタンだけ塗りつぶして「左クリック」と分かるようにする
    'CLICK': [
        '..###.###..',
        '.####.#..#.',
        '#####.#...#',
        '#####.#...#',
        '#####.#...#',
        '###########',
        '#.........#',
        '#.........#',
        '#.........#',
        '#.........#',
        '.#.......#.',
        '..#######..',
    ],
}

# ------------------------------------------------------------ 看板（ステージに置く物）
#
# 小さな画面と、そこから地面へ下りる線。画面にキーの文字を大きく出す。
# 以前は触れると上に説明の板を出していたが、板を読む間は足が止まるので、看板そのものに大きく出す形にした

# 消えているときは画面を暗くするが、文字は遠くからでも読める明るさにしておく（先に何を押すか分かるように）。
# 触れている間は青く光らせて、「今これを押す」と分かるようにする
SIGN_OFF = {'screen': (0x06, 0x26, 0x24), 'edge': EDGE, 'light': EDGE,
            'shine': None, 'ink': (0x3c, 0xa8, 0x96), 'cable': (0x14, 0x5a, 0x50)}
SIGN_ON = {'screen': (0x2e, 0x8c, 0xf0), 'edge': (0x14, 0x4a, 0x9a), 'light': (0xd2, 0xf0, 0xff),
           'shine': (0x7c, 0xc8, 0xff), 'ink': (0x08, 0x22, 0x52), 'cable': (0x4e, 0xb4, 0xff)}

# 縦のコマの並び：（点いているか、押し込んでいるか、左右反転か）。
# 押し込みは文字を 1 ドット下げたもの。「押す」の看板はこれと交互に出して、押している動きに見せる。
# 反転は線を左に出したもの。絵ごと反転すると文字まで裏返るので、反転した形も描いておく。
# TutorialSignComponent.h の Row* と同じ順にすること
SIGN_ROWS = [
    (False, False, False),
    (True,  False, False),
    (True,  True,  False),
    (False, False, True),
    (True,  False, True),
    (True,  True,  True),
]

SCREEN_W, SCREEN_H = 22, 20
SCREEN_X, SCREEN_Y = 2, 2

def sign(lit, glyph='Z', pressed=False, flip=False):
    c = SIGN_ON if lit else SIGN_OFF
    im = pixel.new()
    screen = rounded(SCREEN_W, SCREEN_H, c['screen'], c['edge'], c['light'], cut=2)
    im.paste(screen, (SCREEN_X, SCREEN_Y), screen)
    px = im.load()

    def put(x, y, col):
        px[x, y] = col + (255,)

    # 光っているときは、画面の上の方を 1 行明るくして、光っている感じを出す
    if c['shine']:
        for x in range(SCREEN_X + 3, SCREEN_X + SCREEN_W - 3):
            put(x, SCREEN_Y + 2, c['shine'])

    # 画面の右から線が出て、斜めに下り、点線で地面まで。光っているときは線も青く
    right = SCREEN_X + SCREEN_W
    for y in (10, 11):
        put(right, y, c['cable'])
        put(right + 1, y, c['cable'])
    for i in range(3):
        put(right + 2 + i, 12 + i, c['cable'])
    for y in range(15, 31):
        if (y - 15) % 4 != 3:
            put(right + 4, y, c['cable'])

    # 反転するのは画面と線だけ。文字はこのあと、反転した画面の真ん中に描く
    screen_x = SCREEN_X
    if flip:
        im = im.transpose(Image.FLIP_LEFT_RIGHT)
        px = im.load()
        screen_x = S - SCREEN_X - SCREEN_W

    if glyph in FINE_GLYPHS:
        rows, scale = FINE_GLYPHS[glyph], 1
    else:
        rows, scale = GLYPHS[glyph], GLYPH_SCALE
    gw, gh = len(rows[0]) * scale, len(rows) * scale
    ox = screen_x + (SCREEN_W - gw) // 2
    oy = SCREEN_Y + (SCREEN_H - gh) // 2 + (1 if pressed else 0)
    for gy, line in enumerate(rows):
        for gx, ch in enumerate(line):
            if ch != '#':
                continue
            for dy in range(scale):
                for dx in range(scale):
                    px[ox + gx * scale + dx, oy + gy * scale + dy] = c['ink'] + (255,)

    return pixel.add_outline(im)

if __name__ == '__main__':
    sheet = pixel.new(S * len(GLYPH_ORDER), S * len(SIGN_ROWS))
    for row, (lit, pressed, flip) in enumerate(SIGN_ROWS):
        for col, glyph in enumerate(GLYPH_ORDER):
            sheet.paste(sign(lit, glyph, pressed, flip), (col * S, row * S))
    pixel.save(sheet, 'tile_tutorial.png')
    # パレットのアイコンは、置いたときの中身（ダッシュ＝左クリック）と同じにする
    pixel.save(sign(True, 'CLICK'), 'tile_tutorial_icon.png')
    frames = [sign(False, 'Z'), sign(True, 'Z'), sign(True, 'X'), sign(True, 'DOWN', flip=True), sign(True, 'SHIFT'), sign(False, 'SHIFT'), sign(True, 'CLICK'), sign(False, 'CLICK')]

    # 板：デモ版の行き止まり（DemoWallComponent）の吹き出しで使う。
    # 角を 3 ドット落とした 9 × 9 を作り、角 4 × 4・辺・真ん中 1 ドットに切る
    whole = rounded(9, 9, PANEL, EDGE, EDGE_LIGHT, cut=3)
    boxes = {
        'tl': (0, 0, 4, 4), 't': (4, 0, 5, 4), 'tr': (5, 0, 9, 4),
        'l':  (0, 4, 4, 5), 'c': (4, 4, 5, 5), 'r':  (5, 4, 9, 5),
        'bl': (0, 5, 4, 9), 'b': (4, 5, 5, 9), 'br': (5, 5, 9, 9),
    }
    for name, box in boxes.items():
        pixel.save(whole.crop(box), 'ui_tutorial_panel_%s.png' % name)

    # キー：幅 5 の形を作り、左 2・真ん中 1・右 2 に切る
    key = keycap(5)
    pixel.save(key.crop((0, 0, 2, KEY_H)), 'ui_keycap_l.png')
    pixel.save(key.crop((2, 0, 3, KEY_H)), 'ui_keycap_m.png')
    pixel.save(key.crop((3, 0, 5, KEY_H)), 'ui_keycap_r.png')

    pixel.save(mark_tap(), 'ui_mark_tap.png')
    pixel.save(mark_hold(), 'ui_mark_hold.png')

    # 確認用：消えている Z・点いている Z・X・反転した ↓・Shift を主人公と並べたもの
    pixel.preview(frames, 'preview_tutorial.png')
