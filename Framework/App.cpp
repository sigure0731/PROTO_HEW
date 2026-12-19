#include "App.h"
#include "AnimatorComponent.h"
#include "CameraController.h"
#include "CollisionTests.h"
#include "GameObject.h"
#include "GameScene.h"
#include "LookSettings.h"
#include "Material.h"
#include "ModelReader.h"
#include "MonoBehavior.h"
#include "PlayerController.h"
#include "Gamepad.h"
#include "PrefabRegistry.h"
#include "ResultScene.h"
#include "SpriteRendererComponent.h"
#include "SpriteVertex.h"
#include "TextLabel.h"
#include "TitleScene.h"
#include "WindowSettings.h"
#include "StageReset.h"
#include "SceneLayout.h"

#include <Windows.h>
#include <memory>

App::App(const std::string& cmdLine) : cmdLine(cmdLine),
wnd(WIN_WIDTH, WIN_HEIGHT, L"DXPractice"),
renderer(wnd.GetRenderer()), debugRenderer(renderer),
textRenderer(renderer, L"Consolas", 18),
renderSystem(RenderSystem(renderer)),
gameContext{
	renderer, physicsSystem, scriptSystem, animationSystem, renderSystem, camera,
	wnd.keyboard, wnd.mouse,soundManager,wnd
},
sceneManager(gameContext)
{
	gameContext.sceneManager = &sceneManager;
}

App::~App()
{
	soundManager.Shutdown();
}

int App::Run()
{
	Init();

	timer.Mark();
	while (true)
	{
		if (const auto exitCode = Window::ProcessMessages())
		{
			return 0;
		}

		//const float deltaTime = timer.Mark();
		// 毎フレームの実経過時間を測る。
		const float measuredDeltaTime = timer.Mark();

		// 1フレームで進めるゲーム時間に上限を設ける。
		const float deltaTime =
			std::min(measuredDeltaTime, 1.0f / 30.0f);

		// コントローラーの入力を 1 フレームに 1 回読む
		Gamepad::Get().Update();

		HandleInput(deltaTime);
		Update(deltaTime);
		Draw(deltaTime);

		wnd.keyboard.EndFrame();
	}
}

void App::Init()
{
	//XAudio2と音声出力先を初期化
	const HRESULT soundResult = soundManager.Initialize();
	if (FAILED(soundResult))
	{
		OutputDebugStringA("SoundManagerの初期化に失敗しました");
	}

	RegisterPrefabs();
	RegisterCollisionTests();


	sceneManager.Register<TitleScene>("Title");
	sceneManager.Register<GameScene>("Game");
	sceneManager.Register<ResultScene>("Result");

	// 前回選んでいた見た目で始める。最初のシーンを読む前に決めておかないと、
	// 違う見た目のステージを読んでしまう
	Look::Load();

	sceneManager.RequestChange(sceneManager.IsRegistered(cmdLine) ? cmdLine : "Title");

	wnd.mouse.EnableRaw();
	imGui.Init(wnd.GetHwnd(), renderer.GetDevice().Get(), renderer.GetContext().Get());
}

void App::Update(float deltaTime)
{
	soundManager.Update();

	//シーンを読み込むときに編集モードかどうか判断
	SceneLayout::isEditMode = editor.IsEditMode();

	Scene* scene = sceneManager.GetCurrScene();
	if (scene && !sceneManager.IsTransitioning())
	{
		if (editor.ShouldTick())
		{
			//エリア管理用のゲーム時間を進める
			scene->areaStream.AdvanceTime(deltaTime);

			scene->Update(deltaTime);
			scene->OnUpdate(deltaTime);
			scriptSystem.Update(deltaTime);

			//リトライによってプレイヤーが移動したときは物理判定の前に移動先の地形用意
			if (scene->areaStream.enabled && scene->areaStream.resetRequested)
			{
				scene->areaStream.Update(*scene);
			}

			physicsSystem.Update(deltaTime);
			scriptSystem.LateUpdate(deltaTime);
			animationSystem.Update(deltaTime);

			//物理演算とカメラ更新後のプレイヤー座標でエリア判定
			if (scene->areaStream.enabled)
			{
				scene->areaStream.Update(*scene);
			}
		}
		scene->FlushPending();

		// 読み込んだステージのオブジェクトが入った直後（まだ 1 度も Update していない）に、
		// 死んだとき・クリアしたときに戻す状態を覚えておく
		if (sceneManager.ConsumeStageCaptureRequest())
		{
			StageReset::Capture(*scene);
		}
	}
	sceneManager.Update(deltaTime); // switch happens here
	
}

void App::HandleInput(float deltaTime)
{
	// 全画面の切替はエディタと関係なく、遊ぶ人も使うのでリリースでも効かせる
	if (wnd.keyboard.KeyIsTriggered(VK_F11))
	{
		wnd.ToggleFullscreen();
	}

#ifndef NDEBUG
	if (wnd.keyboard.KeyIsTriggered(VK_F1))
	{
		editor.ToggleVisible(sceneManager);
	}
#endif

}

void App::Draw(float deltaTime)
{
	renderer.BeginFrame(0, 0, 0);
	imGui.BeginFrame();
	textRenderer.Begin();

	debugRenderer.Begin();

	// ズームはゲームプレイ中だけにする。
	// 編集モードや一時停止中は、エディターの座標操作がずれないよう通常倍率に戻す。
	const bool useGameplayZoom =
		sceneManager.GetCurrSceneName() == "Game" &&
		!editor.IsEditMode() &&
		!editor.IsPaused();

	if (useGameplayZoom)
	{
		// プレイ中は、縦横比に合わせたゲーム画面の中だけに描く。
		// 外側は BeginFrame で黒く塗ったまま残り、帯になる
		const CameraController::ScreenRect rect = CameraController::GetGameplayScreenRect();
		const DirectX::XMFLOAT2 viewSize = CameraController::GetGameplayViewSize();

		renderer.SetViewportLogical(rect.x, rect.y, rect.width, rect.height);
		renderer.Set2DViewSize(viewSize.x, viewSize.y);
	}
	else
	{
		// 編集モードはマウスの座標変換がウィンドウ全体を前提にしているので、
		// 縦横比にかかわらずウィンドウ全体に描く
		renderer.SetViewportFull();
		renderer.Set2DViewRange(editor.GetViewRange());
	}

	renderer.SetView(camera.GetView());
	renderer.Set2DMode();
	renderSystem.Render();

	if (Scene* scene = sceneManager.GetCurrScene())
	{
		DrawTextLabels(*scene);

		// 編集モードではエディター側が枠を描くので、ここでは描かない。
		// 「当たり判定を表示」のチェックで消せるようにする
		if (editor.IsVisible() &&
			editor.ShowColliders() &&
			!editor.IsEditMode())
		{
			DebugRender(*scene);
		}

		// fps などの文字はプレイ中は邪魔になるので、F1 でエディタを
		// 開いているときだけ出す。動きがおかしいときに fps を見たければ F1
		if (editor.IsVisible())
		{
			DebugTextRender(*scene, deltaTime);
		}
		scene->OnDrawUI(textRenderer);
	}

	editor.Draw(sceneManager, camera);

	debugRenderer.Flush(renderer);
	textRenderer.Flush(renderer);

	imGui.EndFrame();
	renderer.EndFrame();
}

void App::DebugRender(Scene& scene)
{
	// 当たり判定の枠を表示
	for (auto& go : scene.GetObjects())
	{
		if (auto* col = go->GetComponent<BoxCollider2D>())
		{
			debugRenderer.DrawBox(
				col->GetWorldOBB().GetCorners(),
				{0, 1, 0, 1});
		}
	}
}

void App::DebugTextRender(Scene& scene, float deltaTime)
{
	textRenderer.DebugLine("%.1f fps  (%.2f ms)", deltaTime > 0.f ? 1.f / deltaTime : 0.f, deltaTime * 1000.f);
	textRenderer.DebugLine("scene %s", sceneManager.GetCurrSceneName().c_str());
	textRenderer.DebugLine("objects %zu", scene.GetObjects().size());



	textRenderer.DebugLine(TextColor::Cyan, "cam y %.0f", camera.GetPosition().y);
	if (editor.IsEditMode())
	{
		textRenderer.DebugLine(TextColor::Yellow, "EDIT MODE - game stopped (F1 > Play)");
	}
}

void App::DrawTextLabels(Scene& scene)
{
	const DirectX::XMFLOAT2 camPos = camera.GetPosition();

	for (const auto& obj : scene.GetObjects())
	{
		const auto& textLabel = obj->GetComponent<TextLabel>();

		if (!textLabel || textLabel->text.empty())
		{
			continue;
		}

		if (textLabel->isDrawingScreen)
		{
			textRenderer.DrawScreen(textLabel->text, textLabel->posOffset);
		}
		else
		{
			const DirectX::XMFLOAT3 pos = obj->GetTransform()->GetPosition();
			textRenderer.DrawWorld(textLabel->text, {
				                       pos.x + textLabel->posOffset.x,
				                       pos.y + textLabel->posOffset.y
			                       });
		}
	}
}
