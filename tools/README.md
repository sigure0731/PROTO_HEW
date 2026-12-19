# tools — ドット絵の生成スクリプト

`assets/` のドット絵は、手で描いたものではなく、ここのスクリプトが生成しています。
絵を直したいときは PNG を直接いじらず、**スクリプトを直して走らせ直してください。**

## 使い方

Python と Pillow が要ります。一度だけ：

```powershell
pip install pillow
```

走らせるときは、プロジェクトの直下から：

```powershell
python tools/build_fox.py        # プレイヤー（キツネ）
python tools/gen_grass.py        # 地形・壊せるブロック
python tools/gen_spike.py        # 針（上下左右）
python tools/gen_spring.py       # ばね（3 コマとパレット用アイコン。横向きも）
python tools/gen_dash_orb.py     # ダッシュのオーブ（4 コマ）と台座
python tools/gen_tutorial.py     # チュートリアルの看板と、触れたときに出す板（伸ばせるよう切ってある）
python tools/gen_ghost_cyan.py   # ダッシュの水色の残像（キツネ・ダンゴムシ）。加速中は虹色
python tools/gen_dust.py         # ダッシュの切り返しで足もとから上がる砂ぼこり（build_look2.py より先に）
python tools/gen_spike_trap.py   # 針の罠ブロック（build_look2.py より先に）
python tools/gen_crumble_floor.py  # 消える床（岩）と崩れるときのかけら（build_look2.py より先に）
python tools/gen_skid_sound.py   # ダッシュの切り返しの「ズザッ」という音（assets/sounds/Skid.wav）
python tools/gen_objects.py      # 旗・ゴール・加速装置
python tools/gen_platform2.py    # すり抜け床・旗の暗い版・エフェクト
python tools/gen_bg.py           # 背景（鳥居）
python tools/build_dango.py      # 見た目２のプレイヤー（ダンゴムシ）
python tools/build_look2.py      # 見た目２の地形・オブジェクト・背景（見た目１の絵を先に作っておく）
python tools/gen_hidden_cracked.py  # 隠しブロック（ひび入りと、パレットのアイコン。見た目１・２の地形の絵を土台にするので、最後に走らせる）
python tools/gen_gravity.py      # 重力つきのばね・壊れる壁（ばね・壊れる壁と見た目２の絵を土台にするので、それらより後に）
```

出力先は `assets/` です。スクリプトが自分で `assets/` に移動するので、
どこから呼んでも同じ場所に出ます。

**順番に意味があるのは `gen_objects.py` → `gen_platform2.py` だけです。**
`gen_platform2.py` は `flag_wave.png` を読んで、触れる前用の暗い版
（`flag_wave_dark.png`）を作ります。

何度走らせても同じ絵になるようにしてあります（確認済み）。

## それぞれが作るもの

| スクリプト | 出力 |
|---|---|
| `build_fox.py` | `assets/player/` のスプライトシート17枚と JSON（待機・歩き・ダッシュ・ジャンプ・スライディング・残像） |
| `gen_grass.py` | `tile_ground_auto.png`（オートタイル47枚）、`tile_breakable.png` |
| `gen_spike.py` | `tile_spike.png` と上下左右の4方向 |
| `gen_spring.py` | `tile_spring.png`（3 コマ：待機・伸びきり・戻りかけ）と JSON、パレット用の `tile_spring_icon.png`。横向きの `tile_spring_right.png` / `tile_spring_left.png`（上向きを回したもの、JSON は共通）とそのアイコン |
| `gen_dash_orb.py` | `tile_dash_orb.png`（4 コマ：光が脈打つ）と JSON、パレット用の `tile_dash_orb_icon.png`、台座の `tile_dash_shrine.png` |
| `gen_tutorial.py` | 看板 `tile_tutorial.png`（横：キーの文字 45 種、縦：消えている／点いている／押し込み × 左右反転）とアイコン、板を 9 つに切った `ui_tutorial_panel_*.png`、キーを 3 つに切った `ui_keycap_l/m/r.png`、点と棒 `ui_mark_tap/hold.png` |
| `gen_ghost_cyan.py` | `player/player_ghost_c.png`、`look2/player/dango_ghost_c.png`（白い残像の 4 段階を水色の 4 段階に置き換える。`build_fox.py` を走らせ直すとキツネの絵が全部変わってしまうので、別にしてある） |
| `gen_dust.py` | `fx_dust.png`（16 ドットの砂ぼこりの玉）。見た目２の色は `build_look2.py` が作る |
| `gen_spike_trap.py` | `tile_spike_trap.png`（上面に針の出る穴が 2 つある 1 マスのブロック）と、速く出る罠の `tile_spike_trap_fast.png`（黒っぽい鋼に金の縁取りと上向きの二重矢印）。出てくる針は `tile_spike.png` をそのまま使う。見た目２の色は `build_look2.py` が作る |
| `gen_skid_sound.py` | `sounds/Skid.wav`（0.25 秒。雑音を 1〜5kHz に絞り、すぐ立ち上がってゆっくり消える。毎回同じ音になる） |
| `gen_objects.py` | `flag.png`、`flag_wave.png`、`tile_goal.png`、`tile_boost.png` |
| `gen_crumble_floor.py` | `tile_falling.png`（消える床。石を 3 つ並べた岩の板）と、崩れるときに落ちるかけら `fx_rock.png`・`fx_rock2.png`。すぐ崩れる床の `tile_falling_fast.png`（赤茶けたひび入りの石）とそのかけら `fx_rock_fast.png`・`fx_rock2_fast.png` も。見た目２の色は `build_look2.py` が作る |
| `gen_platform2.py` | `tile_oneway.png`、`flag_wave_dark.png`、`fx_ring.png`、`fx_spark.png` |
| `gen_bg.py` | `haikei.png`（9600×2160） |
| `build_dango.py` | `assets/look2/player/` のダンゴムシ（待機4コマ・歩き4コマ・1コマ、左右・JSON・残像7色）。元データは `tools/src/dango.png` |
| `build_look2.py` | `assets/look2/` の地形（描き直し）、背景（描き直し）、針・足場・旗・ゴールなど（見た目１の形のまま色だけ置き換え） |
| `gen_hidden_cracked.py` | `tile_hidden_cracked_auto.png`（地形のオートタイルの全体にひびを足したもの）とアイコン `tile_hidden_cracked.png`、ふつうの隠しブロックのアイコン `tile_hidden.png`（地形のコマに点線の枠と「?」）。見た目２の分も `look2/` に作る |
| `gen_gravity.py` | `tile_breakable_gravity.png`（壊れる壁に下向きの二重の山形）、`tile_spring_gravity.png` とアイコン（ばねの土台を重りにして山形を入れたもの。JSON は `tile_spring.json` を共用）。見た目２の分も `look2/` に作る |

`assets/look2/` の絵は、見た目１と**同じ名前・同じ大きさ・同じコマの並び**にしてください。
見た目２のときはゲームが自動でこちらを読みます（無いものは見た目１の絵のまま）。
`build_look2.py` は大きさが違うと止まるようにしてあります。

`preview_*.png` も一緒に出ますが、これは目で確かめるためのもので、
ゲームでは使いません。

## 新しい絵を作るとき

`gen_template.py` をコピーして名前を変えるところから始めます。

```powershell
copy tools\gen_template.py tools\gen_mything.py
python tools/gen_mything.py
```

共通の部品は `pixel.py` にまとめてあります。import して使ってください。

```python
import pixel
from pixel import S, rd

im = pixel.new()                              # 32×32 の透明なコマ
# ... 絵を描く ...
im = pixel.add_outline(im)                    # 白いふちを足す
pixel.save(im, 'tile_mything.png')            # assets/ へ 2倍で書き出す
pixel.preview([im], 'preview_mything.png')    # 主人公と並べて確認
```

`pixel.preview()` が大事です。**作った絵を主人公と同じ縮尺で、下をそろえて
並べた画像**を作ります。浮いていないか、情報量が多すぎないかは、
単体で見ても分からないので、必ずこれで確かめてください。

`pixel.py` に入っているもの：

| | |
|---|---|
| `S` / `SCALE` / `CELL` | 32ドットで描いて2倍で書き出し、ゲームでは64px |
| `WHITE` / `BLACK` | 共通のアウトライン色 |
| `GROUND` / `BREAKABLE` / `SPIKE` / `FALLING` / `ONEWAY` / `FLAG` | 既存オブジェクトの色一式 |
| `new()` | 透明なコマを作る |
| `rd(*args)` | 同じ引数なら同じ値を返す乱数。ばらつきを付けるとき用 |
| `add_outline(im)` | シルエットの外に白い1ドットのふち |
| `clip_below(im, row)` | その行から下を消す |
| `save(im, name)` | `assets/` へ NEAREST で2倍にして保存 |
| `preview(tiles, name)` | 主人公と並べた確認用画像 |
| `player_frame()` | プレイヤーの1コマをゲームと同じ大きさで |
| `canon()` / `autotile_order()` | オートタイル47種の並び |

`random` ではなく `rd()` を使ってください。走らせるたびに絵が変わると、
差分で何が変わったのか分からなくなります。

## cut/ について

`build_fox.py` は `tools/cut/a00.png` 〜 `a23.png` を読みます。
キャラクター設定画から12ポーズを切り出したもので、**これが元データです。**
消さないでください。

ポーズの対応：

| ファイル | ポーズ |
|---|---|
| `a00`〜`a03` | 歩き4コマ（`a00` は待機の土台も兼ねる） |
| `a10`〜`a13` | 走り |
| `a20`〜`a22` | ジャンプ |
| `a23` | スライディング／しゃがみ |

## src/ について

手で描いてもらった絵の元データを置く場所です。スクリプトはここを読むだけで、
描き直しはしません。直すときはここの絵を差し替えて、スクリプトを走らせ直してください。

| ファイル | 使うスクリプト |
|---|---|
| `dango.png` | `build_dango.py`（38×17 ドット、右向き。キツネと同じく 1 ドット = 1px で置く） |

## 絵を直すときに気をつけること

**足元の行は 57 です。** 64px のコマのうち、57行目に足の裏が来るようにそろえています。
当たり判定の下端がここだからで、ずれると浮いて見えます。
`build_fox.py` の `FOOT = 57` がこれです。

**白いふちのために 1px 空けています。** `MARGIN = 1` で本体を62pxに縮め、
外側の1pxをふちに使っています。本体を大きくするとふちが枠から出ます。

**アウトラインの色は `#ffffff` でそろえています。** プレイヤーも地形も
オブジェクトも同じ純白です。片方だけ変えると浮きます。

**Pillow の `getbbox()` の下端は排他的です。** `bbox[3]` は「最終行の次」なので、
最終行は `bbox[3] - 1` です。ここを一度間違えて、尻尾が1px はみ出しました。
