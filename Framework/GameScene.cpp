#include "GameScene.h"

#include <algorithm>
#include <format>
#include <memory>
#include <string>
#include <Windows.h>
#include <cstdio>

#include "CameraController.h"
#include "PlayerController.h"
#include "SceneManager.h"
#include "TextRenderer.h"
#include "WindowSettings.h"
#include "RetryTransitionComponent.h"
#include "SoundManager.h"
#include "WaveData.h"
#include "AnimatorComponent.h"
#include "GameObject.h"
#include "RenderLayer.h"
#include "SpeedBoostComponent.h"
#include "PlayerController.h"
#include "StageLayout.h"
#include "HudLayout.h"
#include "DashOrbComponent.h"
#include "TutorialSignComponent.h"
#include "DemoWallComponent.h"
#include "GoalComponent.h"
#include "LookSettings.h"

void GameScene::OnEnter()
{
	// ゲーム用BGMを読み込む。
	auto gameBgm = std::make_shared<WaveData>();
	std::string errorMessage;

	if (!gameBgm->Load(
		L"../../assets/sounds/Game_BGM.wav",
		errorMessage))
	{
		OutputDebugStringA("Game_BGM.wavの読み込みに失敗しました\n");
		OutputDebugStringA(errorMessage.c_str());
		OutputDebugStringA("\n");
	}
	else if (!context.soundManager.PlayBGM(gameBgm, 0.3f))
	{
		OutputDebugStringA("Game_BGM.wavの再生に失敗しました\n");
	}

	Scene::OnEnter();

	// ステージ全体の背景画像を生成する。
	//背景なので、当たり判定やRigidbodyは付けない。
	GameObject* back = Add2DObject();

	if (back != nullptr)
	{
		back->SetName("StageBackground");

		// 編集モードでコピーできるように、プレハブ名を持たせる。
		// 配置オブジェクトにはしない（JSON の objects とは別枠で保存する）
		back->SetPrefabName("background");

		auto& animator =
			back->AddComponent<AnimatorComponent>(back->GetRenderer());

		animator.SetRenderLayer(RenderLayer::BackGround);
		animator.SetSortOrder(0);
		animator.SetStatic(L"../../assets/haikei.png");

		// 5画面分の幅、2画面分の高さに合わせて配置する。
		// ステージ1の画面中心が (0, 0) の場合の座標。
		back->GetTransform()->SetPosition({ 3840.0f, -540.0f, 50.0f });
		back->GetTransform()->SetScale({ 9600.0f, 2160.0f, 1.0f });
	}
	// データに従ってステージオブジェクトを1枚ずつ生成する。
		// StageLayoutの配置データから、既存ステージとmapdesign2を生成する。
	// 地形の裏に敷いていたステージ設計図の下絵
	// （mapdesign_s / mapdesign2）は、背景を描き直したので出さない。
	// 配置の目安として戻したいときは false にする
	constexpr bool hideStageDesignImages = true;

	for (const StageLayout::ImageData& stageData : StageLayout::images)
	{
		if (hideStageDesignImages)
		{
			break;
		}

		GameObject* background = Add2DObject();

		if (background == nullptr)
		{
			continue;
		}

		background->SetName(stageData.objectName);
		background->GetTransform()->SetPosition(
			{ stageData.centerX, stageData.centerY, 1.0f });

		auto& animator =
			background->AddComponent<AnimatorComponent>(
				background->GetRenderer());

		animator.SetRenderLayer(RenderLayer::BackGround);
		animator.SetSortOrder(0);
		animator.SetStatic(stageData.texturePath);

		// 隣り合う画像の描画端にできる細い隙間を埋めるため、
		// 表示サイズだけ左右・上下に少し重ねる。
		constexpr float seamOverlap = 8.1f;

		background->GetTransform()->SetScale(
			{
				stageData.width + seamOverlap,
				stageData.height + seamOverlap,
				1.0f
			});
	}
}
void GameScene::OnUpdate(float deltaTime)
{
	//シーン遷移中に追加で出さない
	if (context.sceneManager == nullptr || context.sceneManager->IsTransitioning())
	{
		return;
	}

	//プレイ中に１キーを押すとタイトル画面へ
	if (context.keyboard.KeyIsTriggered('1'))
	{
		context.sceneManager->RequestChange("Title");
	}
}

void GameScene::OnDrawUI(TextRenderer& text)
{
	Scene::OnDrawUI(text);

	// ダッシュのオーブを取ったときの「ダッシュを手に入れた！」
	DashOrbComponent::DrawPickupMessage(text);

	// チュートリアルの看板の画面（出すキーと光り方）
	for (TutorialSignComponent* sign : TutorialSignComponent::All())
	{
		sign->UpdateScreen();
	}

	// デモ版の行き止まりの「今はデモ版だからいけないよ。」
	DemoWallComponent::DrawSharedUI(text);

	// ゴールに触れたときの演出（「CLEAR!」・帯・光の筋）。
	// 下の暗転の円より先に描いて、円が閉じたら上から隠れるようにする
	GoalComponent::DrawClearEffect();

	// リトライの暗転もスタミナも、持っているのはプレイヤーだけ（PrefabRegistry の player）。
	// 以前は全オブジェクトに GetComponent していて、それだけで毎フレーム 1ms ほどかかっていた。
	// タグを見るのは安いので、まずタグでプレイヤーを探す
	GameObject* playerObject = nullptr;

	for (const auto& object : GetObjects())
	{
		if (object->GetTag() == ObjectTag::PLAYER)
		{
			playerObject = object.get();
			break;
		}
	}

	if (playerObject != nullptr)
	{
		if (auto* retryTransition = playerObject->GetComponent<RetryTransitionComponent>())
		{
			retryTransition->Draw();
		}
	}

	// 見た目２はスタミナ無し（PlayerController::Start）なので、ゲージも出さない。
	// 大きさを 0 にしておくと、編集モードでもゲージをつかめなくなる（EditorUI がそれを見ている）
	if (Look::current == 2)
	{
		HudLayout::staminaGaugeSize = { 0.f, 0.f };
		return;
	}

	float staminaRatio = 0.0f;
	bool isBelowMinimum = false;

	if (playerObject != nullptr)
	{
		if (auto* player = playerObject->GetComponent<PlayerController>())
		{
			staminaRatio = player->GetStaminaRatio();
			isBelowMinimum = !player->CanStartStaminaAction();
		}
	}

	constexpr int segmentCount = 20;

	//UTF-8の「■」
	constexpr char segment[] = "\xE2\x96\xA0";
	// 以前は 2.0 倍で描いていたが、画面の文字にもプレイ中のズーム（0.65）が
	// かかっていたので、実際には 2.0 / 0.65 ≒ 3.08 倍に見えていた。
	// ズームを外したので、見た目の大きさをそろえて 3 倍にする
	constexpr float baseScale = 3.0f;

	// 編集モードで変えた倍率をかける
	const float scale = baseScale * HudLayout::staminaGaugeScale;

	const DirectX::XMFLOAT2 segmentSize = text.Measure(segment, scale);
	const float segmentWidth = segmentSize.x;
	const float spacing = 3.0f * HudLayout::staminaGaugeScale;

	// 位置は編集モードで動かせるように HudLayout から取る。
	// 大きさはエディタがドラッグの当たりに使うので、描くたびに知らせておく
	const DirectX::XMFLOAT2 gaugePos = HudLayout::staminaGauge;
	HudLayout::staminaGaugeSize =
	{
		segmentCount * (segmentWidth + spacing) - spacing,
		segmentSize.y
	};

	const DirectX::XMFLOAT4 emptyColor = { 0.2f,0.2f,0.2f,1.0f };

	//最小発動量を下回ると赤、それ以上なら緑で表示
	const DirectX::XMFLOAT4 staminaColor = isBelowMinimum ? TextColor::Red : TextColor::Green;


	//ゲージは毎フレーム描画　残量に応じて点灯する区間が変化
	for (int i = 0;i < segmentCount;++i)
	{
		//残っている区間を点灯
		const bool filled = staminaRatio > static_cast<float>(i) / segmentCount;

		text.DrawScreen(
			segment,
			{ gaugePos.x+i*(segmentWidth+spacing),gaugePos.y},
			filled?staminaColor:emptyColor,
			scale,
			TextAlign::Left
		);
	}
}

void GameScene::OnExit()
{
	context.soundManager.StopBGM();
	Scene::OnExit();
}
