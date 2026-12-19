#pragma once

#include <DirectXMath.h>

// 画面に重ねて出す UI（今はスタミナゲージだけ）の置き場所。
//
// 編集モードでドラッグして動かせるようにするため、描く側（GameScene）と
// 動かす側（EditorUI）と保存する側（SceneLayout）が同じ値を見る必要がある。
// エリア（StageAreas）と同じく、シーンに 1 組だけの値としてここに置く。
//
// 座標は画面の論理ピクセル（1920×1080、左上原点・+Y 下）。
// ウィンドウの大きさが変わっても、画面に対する位置は変わらない
namespace HudLayout
{
	// JSON に "hud" が無いときはここに戻す。
	//
	// 以前はコードに (350, 190) と書いてあったが、プレイ中のズーム（0.65）が
	// 画面の文字にもかかっていたので、実際に見えていたのは
	// 960 + (350 - 960) / 0.65 ≒ 22、540 + (190 - 540) / 0.65 ≒ 2 の位置。
	// ズームを外したので、見えていた場所のほうに合わせる
	inline constexpr DirectX::XMFLOAT2 defaultStaminaGauge = { 22.0f, 2.0f };

	// スタミナゲージの左上の位置
	inline DirectX::XMFLOAT2 staminaGauge = defaultStaminaGauge;

	// スタミナゲージの大きさの倍率。1 で元の大きさ
	inline constexpr float defaultStaminaGaugeScale = 1.0f;
	inline float staminaGaugeScale = defaultStaminaGaugeScale;

	// 倍率の下限と上限。0 にすると見えなくなってつかめなくなるため
	inline constexpr float minScale = 0.2f;
	inline constexpr float maxScale = 5.0f;

	// 直前のフレームで描いたゲージの大きさ。
	// 大きさは文字の幅から決まるので、描いた側が毎フレーム入れておき、
	// エディタはこれを使ってドラッグの当たりと枠を決める
	inline DirectX::XMFLOAT2 staminaGaugeSize = { 0.0f, 0.0f };
}
