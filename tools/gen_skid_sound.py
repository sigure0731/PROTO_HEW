# gen_skid_sound.py — ダッシュの切り返しで鳴らす「ズザッ」という滑る音
#
#   py -3 tools/gen_skid_sound.py
#
# 出力：assets/sounds/Skid.wav（モノラル・16bit・44100Hz、0.25 秒）
#
# 絵と同じく、手で作らずスクリプトで作る。乱数は固定の式なので、何度走らせても同じ音になる。
# 作り方：ざらざらした雑音を、こすれる音の高さ（だいたい 1〜5kHz）だけ残して、
# 立ち上がりを速く・終わりをゆっくり小さくする。粒を少し混ぜて、地面を削っている感じを出す

import math
import os
import struct
import wave

RATE = 44100
LENGTH = 0.25    # 秒。切り返しの慣性（dashTurnInertia 0.18 秒）より少し長く、止まりきるまで聞こえるように
VOLUME = 0.55    # 最大の大きさ。ほかの効果音（Jump / Land）より前に出すぎないように

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'assets', 'sounds', 'Skid.wav')

def noise():
    """毎回同じ並びになる -1〜1 の雑音（線形合同法）"""
    state = 12345
    while True:
        state = (state * 1103515245 + 12345) & 0x7fffffff
        yield state / 0x3fffffff - 1.0

def one_pole(cutoff):
    """1 次のフィルターの係数。cutoff Hz より上（低域通過）を弱める"""
    return 1.0 - math.exp(-2.0 * math.pi * cutoff / RATE)

def make():
    n = int(RATE * LENGTH)
    src = noise()
    grain = noise()

    low_a = one_pole(5000.0)     # これより高い所を落とす（シャーという耳に痛い成分）
    high_a = one_pole(900.0)     # これより低い所を落とす（ボーという鈍い成分）
    low = 0.0
    high_base = 0.0

    samples = []
    grain_gain = 1.0
    for i in range(n):
        t = i / RATE

        x = next(src)
        low += (x - low) * low_a
        high_base += (low - high_base) * high_a
        band = low - high_base

        # 0.6 ミリ秒ごとに強さを少し変えて、ざらざらの粒にする
        if i % 26 == 0:
            grain_gain = 0.55 + 0.45 * abs(next(grain))

        # 5 ミリ秒で立ち上がり、あとはゆっくり小さくなる。終わり際も滑らかに 0 へ
        attack = min(1.0, t / 0.005)
        decay = math.exp(-t / 0.09)
        tail = min(1.0, (LENGTH - t) / 0.02)
        samples.append(band * grain_gain * attack * decay * tail)

    peak = max(abs(s) for s in samples) or 1.0
    return [s / peak * VOLUME for s in samples]

if __name__ == '__main__':
    data = make()
    with wave.open(OUT, 'wb') as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(b''.join(struct.pack('<h', int(max(-1.0, min(1.0, s)) * 32767)) for s in data))
    print('  →', os.path.relpath(OUT), len(data), 'samples')
