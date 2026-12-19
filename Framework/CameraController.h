#pragma once
#include "MonoBehavior.h"

class Camera2D;


class CameraController : public MonoBehavior
{
public:
	// プレイ中に画面へ映す広さを、マスの数で決める。編集モードから調整する。
	//
	// 以前は「倍率」と「縦横比」で決めていたが、それだと 1080px ÷ 64 = 16.875 マスのような
	// 半端な広さになり、画面の端がマス目とそろわなかった。
	// 横と縦のマス数を直接持てば、広さはいつもマスぴったりになり、縦横比もそこから決まる。
	// ウィンドウ（16:9）と違う比率になる分は、入りきらない側に黒い帯が入る
	static inline int gameplayCellsX = 30;
	static inline int gameplayCellsY = 17;

	// 1 マスの大きさ（px）。CLAUDE.md の寸法の約束と同じ
	static constexpr float cellSize = 64.0f;

	// マス数の下限と上限。0 マスでは割り算が壊れ、大きすぎると何も見えなくなる
	static constexpr int minCells = 4;
	static constexpr int maxCells = 80;

	// 縦横比（横 ÷ 縦）。マス数から決まる
	static float GetGameplayAspect();

	// 画面の 1 論理ピクセルに映るワールドの長さ（以前の「倍率」にあたる）
	static float GetGameplayViewRange();

	// ウィンドウ（論理 1920×1080、左上原点）の中で、
	// プレイ中のゲーム画面が占める四角形。縦横比を保ったまま入る一番大きいもの
	struct ScreenRect
	{
		float x;
		float y;
		float width;
		float height;
	};

	static ScreenRect GetGameplayScreenRect();

	// プレイ中に画面へ映るワールドの広さ（ズームと縦横比の両方を入れたもの）
	static DirectX::XMFLOAT2 GetGameplayViewSize();

	// カメラが追従する速さ。大きくすると速く、小さくするとゆっくり動く
	float followSharpness = 8.0f;

	// 部屋が切り替わるときにかける時間
	float transitionDuration = 0.60f;


	void Awake() override;
	void LateUpdate(float deltaTime) override;

	////シーン遷移注かどうかの確認
	bool IsTransitioning() const
	{
		return isTransitioning;
	}

	//リトライなどのときプレイヤーへカメラを即座に合わせる
	void SnapToTarget();

private:
	int FindRoom(const DirectX::XMFLOAT3& position)  const;

	DirectX::XMFLOAT2 ClampToRoom(DirectX::XMFLOAT2 position, int roomIndex) const;

	Camera2D* camera = nullptr;
	int currentRoom = -1;

	DirectX::XMFLOAT2 transitionStart = {};
	DirectX::XMFLOAT2 transitionTarget = {};

	float viewWidth = 1366.0f;
	float viewHeight = 768.0f;

	float transitionTimer = 0.0f;

	bool isTransitioning = false;
};
