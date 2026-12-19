#include "EditorUI.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <format>
#include <map>
#include <string>
#include <unordered_set>
#include <vector>

#include <imgui.h>

#include "Camera2D.h"
#include "GameObject.h"
#include "ObjectTags.h"
#include "BoxCollider2D.h"
#include "PrefabRegistry.h"
#include "Renderer.h"
#include "TextureCache.h"
#include "Scene.h"
#include "SceneManager.h"
#include "WindowSettings.h"
#include "PlayerController.h"
#include "SpeedBoostComponent.h"
#include "WarpComponent.h"
#include "StaminaComponent.h"
#include "FallingFloorComponent.h"
#include "SpringComponent.h"
#include "SpikeTrapComponent.h"
#include "AutoTileComponent.h"
#include "CameraController.h"
#include "StageAreas.h"
#include "HudLayout.h"
#include "LookSettings.h"
#include "AnimatorComponent.h"
#include "SpriteRendererComponent.h"
#include "DashOrbComponent.h"
#include "SceneLayout.h"
#include "TutorialSignComponent.h"
#include "GoalComponent.h"
#include "StartPointComponent.h"

namespace
{
	bool IsObjectScreenSpace(GameObject& obj)
	{
		auto* anim = obj.GetComponent<AnimatorComponent>();
		return anim && anim->IsScreenSpaceEnabled();
	}

	// 編集モード中の表示倍率。EditorUI::Draw から毎フレーム入れる
	float g_viewRange = 1.f;

	DirectX::XMFLOAT2 LogicPerClientPixel()
	{
		const ImVec2 display = ImGui::GetIO().DisplaySize;
		if (display.x <= 0.f || display.y <= 0.f)
		{
			return { 1.f, 1.f };
		}

		return { static_cast<float>(WIN_WIDTH) / display.x, static_cast<float>(WIN_HEIGHT) / display.y };
	}

	// スクリーン座標（左上原点・+Y 下）→ ワールド座標（画面中央原点・+Y 上）
	DirectX::XMFLOAT2 ScreenToWorld(DirectX::XMFLOAT2 screen, DirectX::XMFLOAT2 cam, bool screenSpace)
	{
		const DirectX::XMFLOAT2 ratio = LogicPerClientPixel();
		screen.x *= ratio.x;
		screen.y *= ratio.y;

		const float x = screen.x - static_cast<float>(WIN_WIDTH) * 0.5f;
		const float y = static_cast<float>(WIN_HEIGHT) * 0.5f - screen.y;
		if (screenSpace)
		{
			return { x, y };
		}

		// 表示倍率のぶんだけ、1 ピクセルが表すワールドの長さが変わる
		return { x * g_viewRange + cam.x, y * g_viewRange + cam.y };
	}

	// オブジェクトが今の画面の近くにあるか。
	// 当たり判定はオブジェクトの大きさより少しはみ出すことがあるので、大きさぶんの余裕を見る。
	// 先に位置だけで見て、外れたものだけ「画面に貼った UI か」を調べる
	// （IsObjectScreenSpace は GetComponent を使うので、2500 個全部に呼ぶと重い）
	bool IsNearView(GameObject& obj, const DirectX::XMFLOAT2 cam)
	{
		const ImVec2 display = ImGui::GetIO().DisplaySize;
		const DirectX::XMFLOAT2 a = ScreenToWorld({ 0.f, 0.f }, cam, false);
		const DirectX::XMFLOAT2 b = ScreenToWorld({ display.x, display.y }, cam, false);

		const DirectX::XMFLOAT3 p = obj.GetTransform()->GetPosition();
		const DirectX::XMFLOAT3 s = obj.GetTransform()->GetScale();
		const float margin = (std::max)(std::abs(s.x), std::abs(s.y));

		const bool isInView =
			p.x + margin >= (std::min)(a.x, b.x) && p.x - margin <= (std::max)(a.x, b.x) &&
			p.y + margin >= (std::min)(a.y, b.y) && p.y - margin <= (std::max)(a.y, b.y);

		return isInView || IsObjectScreenSpace(obj);
	}

	ImVec2 WorldToScreen(DirectX::XMFLOAT2 world, DirectX::XMFLOAT2 cam, bool screenSpace)
	{
		if (!screenSpace)
		{
			world.x = (world.x - cam.x) / g_viewRange;
			world.y = (world.y - cam.y) / g_viewRange;
		}

		const DirectX::XMFLOAT2 ratio = LogicPerClientPixel();
		return { (world.x + WIN_WIDTH * 0.5f) / ratio.x, (WIN_HEIGHT * 0.5f - world.y) / ratio.y };
	}

	// 選択中のコライダーを、ワールド上の矩形として取り出す。
	//
	// halfExtents と offset はスケールに対する比率なので、
	// 実際の大きさに直してから使う。回転は見ていない
	bool GetColliderWorldBox(
		GameObject& obj,
		DirectX::XMFLOAT2& outMin,
		DirectX::XMFLOAT2& outMax)
	{
		auto* col = obj.GetComponent<BoxCollider2D>();

		if (col == nullptr)
		{
			return false;
		}

		const DirectX::XMFLOAT3 pos = obj.GetTransform()->GetPosition();
		const DirectX::XMFLOAT3 scale = obj.GetTransform()->GetScale();
		const DirectX::XMFLOAT2 half = col->GetHalfExtents();
		const DirectX::XMFLOAT2 offset = col->GetOffset();

		const float centerX = pos.x + offset.x * scale.x;
		const float centerY = pos.y + offset.y * scale.y;
		const float halfX = std::abs(half.x * scale.x);
		const float halfY = std::abs(half.y * scale.y);

		outMin = { centerX - halfX, centerY - halfY };
		outMax = { centerX + halfX, centerY + halfY };

		return true;
	}

	// 取っ手は 8 個。左上から時計回り
	DirectX::XMFLOAT2 ColliderHandlePos(
		const DirectX::XMFLOAT2 boxMin,
		const DirectX::XMFLOAT2 boxMax,
		const int index)
	{
		const float midX = (boxMin.x + boxMax.x) * 0.5f;
		const float midY = (boxMin.y + boxMax.y) * 0.5f;

		switch (index)
		{
		case 0:  return { boxMin.x, boxMax.y };
		case 1:  return { midX,     boxMax.y };
		case 2:  return { boxMax.x, boxMax.y };
		case 3:  return { boxMax.x, midY };
		case 4:  return { boxMax.x, boxMin.y };
		case 5:  return { midX,     boxMin.y };
		case 6:  return { boxMin.x, boxMin.y };
		default: return { boxMin.x, midY };
		}
	}

	// その取っ手が、どの辺を動かすか
	void ColliderHandleDirs(const int index, int& outX, int& outY)
	{
		static const int table[8][2] = {
			{ -1,  1 }, {  0,  1 }, {  1,  1 }, {  1,  0 },
			{  1, -1 }, {  0, -1 }, { -1, -1 }, { -1,  0 }
		};

		const int clamped = (index < 0 || index > 7) ? 0 : index;

		outX = table[clamped][0];
		outY = table[clamped][1];
	}

	constexpr float colliderHandleGrab = 8.f;   // 画面上のつかみ範囲

	// オブジェクトの見た目の矩形（ワールド）。
	// スプライトは -0.5〜0.5 の四角形をスケールしたものなので、位置 ± スケール/2。
	// 回転しているものは辺が斜めになり、取っ手で辺を動かす意味が崩れるので扱わない
	bool GetObjectWorldBox(
		GameObject& obj,
		DirectX::XMFLOAT2& outMin,
		DirectX::XMFLOAT2& outMax)
	{
		const TransformComponent* transform = obj.GetTransform();

		if (transform == nullptr || std::abs(transform->GetRotation().z) > 0.001f)
		{
			return false;
		}

		const DirectX::XMFLOAT3 pos = transform->GetPosition();
		const DirectX::XMFLOAT3 scale = transform->GetScale();

		const float halfX = std::abs(scale.x) * 0.5f;
		const float halfY = std::abs(scale.y) * 0.5f;

		outMin = { pos.x - halfX, pos.y - halfY };
		outMax = { pos.x + halfX, pos.y + halfY };

		return true;
	}

	// スプライトは -0.5〜0.5 の四角形を Transform でスケール・回転したもの
	void GetObjCorners(GameObject& obj, DirectX::XMFLOAT2 outCorners[4])
	{
		const TransformComponent* objTransform = obj.GetTransform();
		const DirectX::XMFLOAT3 objPos = objTransform->GetPosition();
		const DirectX::XMFLOAT3 objRot = objTransform->GetRotation();
		const DirectX::XMFLOAT3 objScale = objTransform->GetScale();

		const float halfX = objScale.x * 0.5f;
		const float halfY = objScale.y * 0.5f;
		const float rotCos = std::cos(objRot.z);
		const float rotSin = std::sin(objRot.z);

		const DirectX::XMFLOAT2 local[4] = { { -halfX, -halfY },{ halfX, -halfY },{ halfX, halfY },{ -halfX, halfY } };
		for (int i = 0; i < 4; ++i)
			outCorners[i] = {
				objPos.x + local[i].x * rotCos - local[i].y * rotSin,
				objPos.y + local[i].x * rotSin + local[i].y * rotCos
		};
	}

	bool ObjHitTest(GameObject& obj, DirectX::XMFLOAT2 cursorPos)
	{
		const TransformComponent* t = obj.GetTransform();
		const DirectX::XMFLOAT3 pos = t->GetPosition();
		const DirectX::XMFLOAT3 rot = t->GetRotation();
		const DirectX::XMFLOAT3 sc = t->GetScale();

		// クリック位置をオブジェクトのローカル空間へ
		const float dx = cursorPos.x - pos.x;
		const float dy = cursorPos.y - pos.y;
		const float c = std::cos(-rot.z);
		const float s = std::sin(-rot.z);
		const float lx = dx * c - dy * s;
		const float ly = dx * s + dy * c;

		return std::abs(lx) <= std::abs(sc.x) * 0.5f && std::abs(ly) <= std::abs(sc.y) * 0.5f;
	}

	// エディタから動かしたらスリープ中の剛体を起こす
	void WakeObjRb(GameObject& obj, bool stop)
	{
		if (auto* rb = obj.GetComponent<Rigidbody2DComponent>())
		{
			if (stop)
			{
				rb->SetVelocity({ 0.f, 0.f });
				rb->SetAngularVel(0.f);
			}

			rb->Wake();
		}
	}

	// 見た目がない（Animator なし・非表示）オブジェクト。コライダーだけの地形など
	bool IsEmptyObject(GameObject& obj)
	{
		const auto* anim = obj.GetComponent<AnimatorComponent>();
		return !anim || !anim->IsEnabled();
	}

	// パレットで置いたものだけを探す。
	// 背景のように当たり判定のない巨大なオブジェクトは対象にしない
	GameObject* FindPlacedObjectAt(Scene& scene, const DirectX::XMFLOAT2 world)
	{
		GameObject* found = nullptr;
		float foundArea = 0.f;

		for (const auto& object : scene.GetObjects())
		{
			if (object->GetTag() == ObjectTag::PLAYER)
			{
				continue;
			}

			// 消した直後は FlushPending まで残っているので、見つけないようにする
			if (scene.IsPendingDestroy(object.get()))
			{
				continue;
			}

			if (object->GetComponent<BoxCollider2D>() == nullptr)
			{
				continue;
			}

			const DirectX::XMFLOAT3 position = object->GetTransform()->GetPosition();
			const DirectX::XMFLOAT3 scale = object->GetTransform()->GetScale();

			const float halfX = std::abs(scale.x) * 0.5f;
			const float halfY = std::abs(scale.y) * 0.5f;

			if (world.x < position.x - halfX || world.x > position.x + halfX ||
				world.y < position.y - halfY || world.y > position.y + halfY)
			{
				continue;
			}

			const float area = halfX * halfY;

			// 小さいものを優先する（大きな地形の中にある針なども選べるように）
			if (found == nullptr || area < foundArea)
			{
				found = object.get();
				foundArea = area;
			}
		}

		return found;
	}

	struct GridRect
	{
		DirectX::XMFLOAT2 min;
		DirectX::XMFLOAT2 max;
	};

	// 2 点が含まれるマスをすべて覆う矩形（クリックだけなら 1 マス）
	GridRect GetGridRect(const DirectX::XMFLOAT2 a, const DirectX::XMFLOAT2 b, const float cellSize)
	{
		// floor で切り捨てるので負の座標でも正しいマスになる
		const float minX = std::floor(std::min(a.x, b.x) / cellSize) * cellSize;
		const float minY = std::floor(std::min(a.y, b.y) / cellSize) * cellSize;
		const float maxX = (std::floor(std::max(a.x, b.x) / cellSize) + 1.f) * cellSize;
		const float maxY = (std::floor(std::max(a.y, b.y) / cellSize) + 1.f) * cellSize;

		return { { minX, minY },{ maxX, maxY } };
	}
}

void EditorUI::Draw(SceneManager& sceneManager, Camera2D& camera)
{
	// プレイ中はエディターが隠れているので、隠れているかを見る前に記録する
	RecordPlayTrail(sceneManager);

	if (!isVisible)
	{
		return;
	}

	// 座標変換に今の倍率を渡す（編集モード以外は等倍）
	g_viewRange = IsEditMode() ? editorViewRange : 1.f;

	DrawToolbar(sceneManager);

	Scene* scene = sceneManager.GetCurrScene();
	if (!scene)
	{
		return;
	}

	ValidateSelection(*scene);

	// 編集モードに入ったらプレイヤーを選んでおく。
	// シーンの読み直しが終わるまではフラグを消さずに待つ
	if (selectPlayerOnNextDraw &&
		IsEditMode() &&
		!sceneManager.IsTransitioning())
	{
		for (const auto& objPtr : scene->GetObjects())
		{
			if (objPtr->GetTag() == ObjectTag::PLAYER)
			{
				selectedObject = objPtr.get();
				selectPlayerOnNextDraw = false;
				break;
			}
		}
	}

	const bool isTransitioning = sceneManager.IsTransitioning();
	if (isTransitioning)
	{
		// シーンが作り直されるので履歴の対象はすべて無効になる
		ClearHistory();
		CancelRectTool();
		ClearGroupSelection();
	}

	ImGui::BeginDisabled(isTransitioning);
	DrawInspector(*scene);

	if (showDebugWindow)
	{
		DrawDebug(scene->GetPhysics(), scene->GetRender());
	}

	DrawPrefabPalette(*scene, camera);
	DrawAreaWindow(*scene);
	ImGui::EndDisabled();

	if (!isTransitioning)
	{
		HandleHistoryShortcuts(*scene);
		HandleClipboard(*scene, camera);
		HandleSelectionKeys(*scene);
		HandleCamPan(camera);
		HandleCamZoom();
		HandleAreaTool(camera);

		// ゲージはワールドの物より手前に見えているので、先につかめるようにする
		if (!HandleHudDrag() && !HandleFallLimitDrag(camera))
		{
			HandleViewportMouse(*scene, camera);
		}

		// 編集中はゲームが止まっていてコンポーネントの Update が来ないので、
		// タイルの繋がりはここで更新する
		if (IsEditMode() && ShouldRefreshAutoTiles(*scene))
		{
			AutoTileComponent::ApplyAll(*scene);
		}

		// このフレームの操作が全部終わってから、変わったものを履歴に積む
		UpdateEditHistory(*scene);

		DrawGrid(camera);
		DrawPlayTrail(camera);
		DrawAreas(camera);
		DrawAreaHandles(camera);
		DrawCameraView(*scene, camera);
		DrawFallLimit(camera);
		DrawHiddenBlocks(*scene, camera);
		DrawColliderOutlines(*scene, camera);
		DrawRectPreview(camera);
		DrawMarquee(camera);
		DrawBrushPreview(camera);
		DrawHudOverlay();
	}

	for (GameObject* obj : selectedObjects)
	{
		DrawSelectionOutline(*obj, camera);
	}

	if (selectedObject)
	{
		DrawSelectionOutline(*selectedObject, camera);
		DrawObjectHandles(camera);
		DrawColliderHandles(camera);
		DrawRollCollider(camera);
	}
}

// 「最初からダッシュを使える」のチェック。
// プレイヤーを選んだときと、オーブを選んだときのインスペクターの両方から使う
void EditorUI::DrawDashUnlockSetting()
{
	ImGui::Checkbox("最初からダッシュを使える", &PlayerController::dashUnlockedAtStart);

	ImGui::TextDisabled(PlayerController::dashUnlockedAtStart
		? "オーブはプレイ中は出ない（置いたままでよい）"
		: "ダッシュのオーブを取るまでダッシュできない");
}

// プレイ中、プレイヤーの姿を一定間隔で記録する（編集モードで DrawPlayTrail が並べる）
void EditorUI::RecordPlayTrail(SceneManager& sceneManager)
{
	if (mode != Mode::PLAY || isPaused || sceneManager.IsTransitioning())
	{
		return;
	}

	// 0.1 秒おき。細かくすると絵が重なって形が読めず、粗くするとジャンプの弧が分からない
	constexpr float sampleInterval = 0.1f;

	// 10 分ぶん。置きっぱなしで遊び続けても、メモリと描く量が増え続けないように
	constexpr size_t maxSamples = 6000;

	playTrailTimer -= ImGui::GetIO().DeltaTime;

	if (playTrailTimer > 0.f || playTrail.size() >= maxSamples)
	{
		return;
	}

	playTrailTimer = sampleInterval;

	Scene* scene = sceneManager.GetCurrScene();

	if (scene == nullptr)
	{
		return;
	}

	const GameObject* player = nullptr;

	for (const auto& objPtr : scene->GetObjects())
	{
		if (objPtr->GetTag() == ObjectTag::PLAYER)
		{
			player = objPtr.get();
			break;
		}
	}

	if (player == nullptr)
	{
		return;
	}

	const auto* anim = player->GetComponent<AnimatorComponent>();

	// 死んで消えている間などは記録しない
	if (anim == nullptr || !anim->IsEnabled())
	{
		return;
	}

	SpriteRendererComponent* sprite = anim->GetCurrAnimation().spriteRenderer.get();

	if (sprite == nullptr)
	{
		return;
	}

	const DirectX::XMFLOAT3 pos = player->GetTransform()->GetPosition();
	const DirectX::XMFLOAT3 scale = player->GetTransform()->GetScale();

	TrailSample sample;
	sample.position = { pos.x, pos.y };
	sample.size = { std::abs(scale.x), std::abs(scale.y) };
	sample.uvOffset = sprite->GetCurrentUV().offset;
	sample.uvScale = sprite->GetCurrentUV().scale;
	sample.texture = sprite->GetTexture().GetSRV();
	sample.flipX = sprite->flipX;

	// 0.1 秒で 4 マス（256px）以上動いたら、歩いたのではなく復帰・ワープで飛んだとみなす。
	// 線でつなぐと、ステージを横切る長い線が出てしまう
	if (playTrail.empty())
	{
		sample.startsNewStroke = true;
	}
	else
	{
		const DirectX::XMFLOAT2 last = playTrail.back().position;
		const float dx = sample.position.x - last.x;
		const float dy = sample.position.y - last.y;

		const float distanceSq = dx * dx + dy * dy;

		// 止まっている間は記録しない。同じ場所に何枚も重なると、
		// 半透明のはずの姿が濃くなって、今置いてあるプレイヤーと見分けがつかなくなる。
		// 4px は、待機アニメーションの揺れや物理の小さなぶれを「動いた」と数えない幅
		if (distanceSq < 4.f * 4.f)
		{
			return;
		}

		sample.startsNewStroke = distanceSq > 256.f * 256.f;
	}

	playTrail.push_back(std::move(sample));
}

// 前回のプレイの軌跡を、半透明のプレイヤーと線で描く（マリオメーカーの編集画面のように）
void EditorUI::DrawPlayTrail(const Camera2D& camera)
{
	if (!IsEditMode() || !showPlayTrail || playTrail.empty())
	{
		return;
	}

	const DirectX::XMFLOAT2 cam = camera.GetPosition();

	// 編集用のウィンドウより奥に描く。手前に描くと、パネルの上に姿が重なって操作の邪魔になる
	ImDrawList* drawList = ImGui::GetBackgroundDrawList();

	// 線：通った道筋
	const ImU32 lineColor = IM_COL32(255, 255, 255, 110);

	for (size_t i = 1; i < playTrail.size(); ++i)
	{
		if (playTrail[i].startsNewStroke)
		{
			continue;
		}

		drawList->AddLine(
			WorldToScreen(playTrail[i - 1].position, cam, false),
			WorldToScreen(playTrail[i].position, cam, false),
			lineColor, 2.f);
	}

	// 姿：そのときのコマをそのまま薄く出す。
	// 濃くすると今置いてあるプレイヤーと見分けがつかなくなるので、透明度は 1/3 くらい
	const ImU32 ghostColor = IM_COL32(255, 255, 255, 90);

	for (const TrailSample& sample : playTrail)
	{
		if (sample.texture == nullptr)
		{
			continue;
		}

		const float halfW = sample.size.x * 0.5f;
		const float halfH = sample.size.y * 0.5f;

		// ワールドは上が +y、画面は下が +y。左上の角はワールドの (左, 上)
		const ImVec2 topLeft = WorldToScreen(
			{ sample.position.x - halfW, sample.position.y + halfH }, cam, false);
		const ImVec2 bottomRight = WorldToScreen(
			{ sample.position.x + halfW, sample.position.y - halfH }, cam, false);

		float u0 = sample.uvOffset.x;
		float u1 = sample.uvOffset.x + sample.uvScale.x;
		const float v0 = sample.uvOffset.y;
		const float v1 = sample.uvOffset.y + sample.uvScale.y;

		// 左向きのときは、コマの中で左右を入れ替える（ゲーム中の flipX と同じ）
		if (sample.flipX)
		{
			std::swap(u0, u1);
		}

		drawList->AddImage(
			(ImTextureID)(intptr_t)sample.texture,
			topLeft, bottomRight,
			{ u0, v0 }, { u1, v1 },
			ghostColor);
	}
}

// 落ちたら戻る高さ（PlayerController::fallLimitY）を、画面の端から端まで赤い線で引く。
//
// 前はコードに数字で書いてあるだけで、ステージのどこにあるのか見えなかった。
// 線の上で左ドラッグすると上下に動かせる（HandleFallLimitDrag）
void EditorUI::DrawFallLimit(const Camera2D& camera)
{
	if (!IsEditMode())
	{
		return;
	}

	const ImGuiIO& io = ImGui::GetIO();
	const DirectX::XMFLOAT2 cam = camera.GetPosition();
	const float screenY = WorldToScreen({ cam.x, PlayerController::fallLimitY }, cam, false).y;

	// つかんでいる間・つかめる位置にあるときは太くして、動かせることを見せる
	const bool isHot = isFallLimitDragging || IsNearFallLimit(camera);
	const ImU32 color = IM_COL32(255, 70, 70, 255);

	ImDrawList* drawList = ImGui::GetForegroundDrawList();
	drawList->AddLine({ 0.f, screenY }, { io.DisplaySize.x, screenY }, color, isHot ? 4.f : 2.f);

	char label[96];
	std::snprintf(
		label, sizeof(label), "ここより下に落ちたら戻る（y = %.0f）",
		PlayerController::fallLimitY);

	drawList->AddText({ 8.f, screenY - 18.f }, color, label);
}

bool EditorUI::IsNearFallLimit(const Camera2D& camera) const
{
	const ImGuiIO& io = ImGui::GetIO();
	const DirectX::XMFLOAT2 cam = camera.GetPosition();
	const float screenY = WorldToScreen({ cam.x, PlayerController::fallLimitY }, cam, false).y;

	// 6px は、2px の線を狙わずにつかめる幅
	return std::abs(io.MousePos.y - screenY) <= 6.f;
}

bool EditorUI::HandleFallLimitDrag(const Camera2D& camera)
{
	if (!IsEditMode())
	{
		isFallLimitDragging = false;
		return false;
	}

	const ImGuiIO& io = ImGui::GetIO();

	if (isFallLimitDragging)
	{
		if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
		{
			isFallLimitDragging = false;
			return true;
		}

		ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS);

		// 1px 単位にそろえて、保存した値を読みやすくする
		const DirectX::XMFLOAT2 world = ScreenToWorld(
			{ io.MousePos.x, io.MousePos.y }, camera.GetPosition(), false);
		PlayerController::fallLimitY = std::round(world.y);
		return true;
	}

	if (io.WantCaptureMouse || !IsNearFallLimit(camera))
	{
		return false;
	}

	ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS);

	if (!ImGui::IsMouseClicked(ImGuiMouseButton_Left))
	{
		return false;
	}

	isFallLimitDragging = true;
	return true;
}

// 見た目２：選んでいるプレイヤーに、丸まったときの当たり判定を桃色の枠で重ねる。
//
// 丸まりの形は遊んでいる間しか使われないので、編集モードでは見えない。
// 数値だけでは絵とのずれが分からないため、ここで普段の形と並べて見せる
void EditorUI::DrawRollCollider(Camera2D& camera)
{
	if (!IsEditMode() || !showRollCollider || Look::current != 2 || selectedObject == nullptr)
	{
		return;
	}

	const auto* player = selectedObject->GetComponent<PlayerController>();

	if (player == nullptr)
	{
		return;
	}

	const DirectX::XMFLOAT3 pos = selectedObject->GetTransform()->GetPosition();
	const DirectX::XMFLOAT3 scale = selectedObject->GetTransform()->GetScale();

	// GetColliderWorldBox と同じ計算（halfExtents と offset はスケールに対する比率）
	const float centerX = pos.x + player->rollColliderOffset.x * scale.x;
	const float centerY = pos.y + player->rollColliderOffset.y * scale.y;
	const float halfX = std::abs(player->rollColliderHalfExtents.x * scale.x);
	const float halfY = std::abs(player->rollColliderHalfExtents.y * scale.y);

	const DirectX::XMFLOAT2 cam = camera.GetPosition();
	const bool isScreenSpace = IsObjectScreenSpace(*selectedObject);

	const ImVec2 a = WorldToScreen({ centerX - halfX, centerY - halfY }, cam, isScreenSpace);
	const ImVec2 b = WorldToScreen({ centerX + halfX, centerY + halfY }, cam, isScreenSpace);

	// ワールドは上が +y、画面は下が +y なので、角を並べ直してから描く
	const ImVec2 rectMin = { (std::min)(a.x, b.x), (std::min)(a.y, b.y) };
	const ImVec2 rectMax = { (std::max)(a.x, b.x), (std::max)(a.y, b.y) };

	ImDrawList* drawList = ImGui::GetForegroundDrawList();
	drawList->AddRect(rectMin, rectMax, IM_COL32(255, 120, 200, 255), 0.f, 0, 2.f);
	drawList->AddText({ rectMin.x, rectMin.y - 16.f }, IM_COL32(255, 120, 200, 255), "丸まり");
}

void EditorUI::ToggleVisible()
{
	isVisible = !isVisible;
	if (!isVisible)
	{
		isPaused = false;
		isDragging = false;
		stepRequested = false;
		isPanning = false;
		CancelRectTool();
		return;
	}
	isPaused = true;
}

void EditorUI::ToggleVisible(SceneManager& sceneManager)
{
	if (isVisible)
	{
		// 編集モードならプレイモードへ戻す
		if (mode == Mode::EDIT)
		{
			EnterPlayMode(sceneManager);
		}

		// EnterPlayMode は途中で抜けることがあるので、
		// 閉じる処理はこちらで必ず行う
		isVisible = false;
		isPaused = false;
		isDragging = false;
		stepRequested = false;
		isPanning = false;
		CancelRectTool();
		CancelBrush();

		return;
	}

	// 出したらそのまま編集できるようにする
	isVisible = true;
	isPaused = true;

	EnterEditMode(sceneManager);
}

bool EditorUI::ShouldTick()
{
	if (mode == Mode::EDIT)
	{
		stepRequested = false;
		return false;
	}

	if (!isPaused)
	{
		return true;
	}

	if (stepRequested)
	{
		stepRequested = false;
		return true;
	}

	return false;
}

void EditorUI::ValidateSelection(Scene& scene)
{
	if (&scene != lastScene)
	{
		lastScene = &scene;
		selectedObject = nullptr;
		ClearGroupSelection();
		isDragging = false;
		isPanning = false;
		ClearHistory();
		CancelRectTool();
		return;
	}

	// 範囲選択の中から、消えたもの・消される途中のものを外す。
	// 全オブジェクトの一覧は選んでいるときだけ作る（毎フレーム数千個を集めると重い）
	if (!selectedObjects.empty())
	{
		std::unordered_set<const GameObject*> alive;
		alive.reserve(scene.GetObjects().size());

		for (const auto& obj : scene.GetObjects())
		{
			alive.insert(obj.get());
		}

		const size_t before = selectedObjects.size();

		std::erase_if(selectedObjects, [&](GameObject* obj)
			{
				return !alive.contains(obj) || scene.IsPendingDestroy(obj);
			});

		if (selectedObjects.size() != before)
		{
			// まとめて動かしている途中で数が変わると、元の位置との対応が崩れる
			isGroupDragging = false;
			groupDragAnchor = nullptr;

			if (selectedObjects.size() < 2)
			{
				SetSelection(std::move(selectedObjects));
			}
		}
	}

	if (!selectedObject)
	{
		return;
	}

	const auto& objInScene = scene.GetObjects();
	const bool isObjAlive = std::ranges::any_of(objInScene, [this](const auto& obj)
		{
			return obj.get() == selectedObject;
		});

	if (!isObjAlive)
	{
		selectedObject = nullptr;
		isDragging = false;
	}
}

// インスペクターの中に出すオブジェクトの一覧
void EditorUI::DrawHierarchy(Scene& scene)
{
	ImGui::TextDisabled("%zu objects", scene.GetObjects().size());

	if (ImGui::BeginChild("objectList", { 0.f, 150.f }, ImGuiChildFlags_Borders))
	{
		for (auto& objPtr : scene.GetObjects())
		{
			GameObject* obj = objPtr.get();
			ImGui::PushID(obj);

			if (ImGui::Selectable(obj->GetName().c_str(), selectedObject == obj))
			{
				selectedObject = obj;
			}
			ImGui::PopID();
		}
	}

	ImGui::EndChild();
}

void EditorUI::DrawInspector(Scene& scene)
{
	ImGui::SetNextWindowPos({ 540.f, 170.f }, ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowSize({ 280.f, 520.f }, ImGuiCond_FirstUseEver);
	if (!ImGui::Begin("インスペクター"))
	{
		ImGui::End();
		return;
	}

	// オブジェクト一覧（もとは「ヒエラルキー」ウィンドウ）
	if (ImGui::CollapsingHeader("オブジェクト一覧"))
	{
		DrawHierarchy(scene);
	}

	ImGui::Separator();

	if (!selectedObject && !selectedObjects.empty())
	{
		DrawGroupInspector(scene);
		ImGui::End();
		return;
	}

	if (!selectedObject)
	{
		ImGui::TextDisabled("オブジェクト未選択");
		ImGui::TextDisabled("何もない所からドラッグすると範囲選択");
		ImGui::End();
		return;
	}

	GameObject& selectedObjRef = *selectedObject;
	ImGui::PushItemWidth(-90.f);

	// 以前はここで毎フレーム「変更前の状態」を丸ごと書き出していたが（プレイヤーだと設定が多く重い）、
	// 今の履歴は CommitEdits が前後の差から作るので要らない。
	// TrackInspectorEdit の形はそのまま使うので、空のものを渡す
	const ObjectSnapshot frameStart;

	// name & tag
	char nameBuffer[128];
	strncpy_s(nameBuffer, selectedObjRef.GetName().c_str(), _TRUNCATE);
	if (ImGui::InputText("名前", nameBuffer, sizeof(nameBuffer)))
	{
		selectedObjRef.SetName(nameBuffer);
	}
	TrackInspectorEdit(selectedObjRef, frameStart);

	int tag = static_cast<int>(selectedObjRef.GetTag());
	if (ImGui::Combo("タグ", &tag, objectTagNames, IM_ARRAYSIZE(objectTagNames)))
	{
		selectedObjRef.SetTag(static_cast<ObjectTag>(tag));
	}

	// transform
	if (ImGui::CollapsingHeader("Transform", ImGuiTreeNodeFlags_DefaultOpen))
	{
		TransformComponent* transform = selectedObjRef.GetTransform();

		DirectX::XMFLOAT3 pos = transform->GetPosition();
		if (ImGui::DragFloat2("位置", &pos.x, 1.f))
		{
			transform->SetPosition(pos);
			WakeObjRb(selectedObjRef, false);
		}
		TrackInspectorEdit(selectedObjRef, frameStart);

		DirectX::XMFLOAT3 rot = transform->GetRotation();
		float deg = DirectX::XMConvertToDegrees(rot.z);
		if (ImGui::DragFloat("回転（度）", &deg, 0.5f))
		{
			rot.z = DirectX::XMConvertToRadians(deg);
			transform->SetRotation(rot);
			WakeObjRb(selectedObjRef, false);
		}
		TrackInspectorEdit(selectedObjRef, frameStart);

		DirectX::XMFLOAT3 scale = transform->GetScale();
		if (ImGui::DragFloat2("スケール", &scale.x, 0.5f))
		{
			transform->SetScale(scale);
			WakeObjRb(selectedObjRef, false);
		}
		TrackInspectorEdit(selectedObjRef, frameStart);
	}

	// rigidbody
	if (auto* rb = selectedObjRef.GetComponent<Rigidbody2DComponent>())
	{
		if (ImGui::CollapsingHeader("Rigidbody2D", ImGuiTreeNodeFlags_DefaultOpen))
		{
			bool isStatic = rb->IsStatic();
			if (ImGui::Checkbox("Static", &isStatic))
			{
				rb->SetIsStatic(isStatic);
				rb->Wake();
			}

			bool isFreezeRot = rb->IsFreezeRotation();
			if (ImGui::Checkbox("回転を固定", &isFreezeRot))
			{
				rb->SetFreezeRotation(isFreezeRot);
			}

			DirectX::XMFLOAT2 vel = rb->GetVelocity();
			if (ImGui::DragFloat2("速度", &vel.x, 1.f))
			{
				rb->SetVelocity(vel);
				rb->Wake();
			}

			float angVel = rb->GetAngularVel();
			if (ImGui::DragFloat("角速度", &angVel, 0.05f))
			{
				rb->SetAngularVel(angVel);
				rb->Wake();
			}

			float mass = rb->GetMass();
			if (ImGui::DragFloat("質量", &mass, 0.05f, 0.01f, 10000.f))
			{
				mass = std::max(mass, 0.01f);
				rb->SetMass(mass);
				// 慣性モーメントは質量から計算されるので更新しておく
				if (auto* col = selectedObjRef.GetComponent<BoxCollider2D>())
				{
					rb->SetInertia(col->ComputeInertia(mass));
				}
			}

			// プレイヤーの重力は PlayerController 側で決まるので、ここでは触らせない
			const bool isPlayerGravity =
				selectedObjRef.GetComponent<PlayerController>() != nullptr;

			ImGui::BeginDisabled(isPlayerGravity);

			float gravity = rb->GetGravity();
			if (ImGui::DragFloat("重力", &gravity, 5.f))
			{
				rb->SetGravity(gravity);
				rb->Wake();
			}

			ImGui::EndDisabled();

			if (isPlayerGravity)
			{
				ImGui::TextDisabled("プレイヤーの重力は下の「重力」で決めます");
			}

			float restitution = rb->GetRestitution();
			if (ImGui::SliderFloat("反発係数", &restitution, 0.f, 1.f))
			{
				rb->SetRestitution(restitution);
			}

			ImGui::Text("状態: %s", rb->IsSleeping() ? "スリープ" : "動作中");
			ImGui::SameLine();
			if (ImGui::SmallButton("Wake"))
			{
				rb->Wake();
			}
		}


	}

	if (auto* warp = selectedObjRef.GetComponent<WarpComponent>())
	{
		if (ImGui::CollapsingHeader("ワープ設定", ImGuiTreeNodeFlags_DefaultOpen))
		{
			DirectX::XMFLOAT3 target = warp->GetTargetPosition();

			if (ImGui::DragFloat3("移動先", &target.x, 1.0f))
			{
				warp->SetTargetPosition(target);
			}
		}
	}

	// PlayerController
	if (auto* player = selectedObjRef.GetComponent<PlayerController>())
	{
		// ラベルが同じ項目が別のカテゴリーにもあるため、
		// カテゴリーごとに ID を分けて衝突を避ける
		int categoryId = 0;

		// ------------------------------------------------ 移動
		ImGui::PushID(categoryId++);

		if (ImGui::CollapsingHeader("移動", ImGuiTreeNodeFlags_DefaultOpen))
		{
			ImGui::DragFloat(
				"隙間に入るのに要る余裕",
				&player->tightGapClearance, 0.5f, 0.f, 32.f);
			ImGui::TextDisabled(
				"頭上にこれだけ空いていない隙間には立ったまま入らない（0 で無効）");

			ImGui::DragFloat("歩く速さ", &player->moveSpeed, 1.f, 0.f, 3000.f);
			ImGui::DragFloat("横の慣性", &player->horizontalInertia, 0.01f, 0.f, 1.f);
		}

		ImGui::PopID();

		// ------------------------------------------------ ジャンプ
		ImGui::PushID(categoryId++);

		if (ImGui::CollapsingHeader("ジャンプ", ImGuiTreeNodeFlags_DefaultOpen))
		{
			bool jumpSettingsChanged = false;

			jumpSettingsChanged |= ImGui::DragFloat(
				"最大の高さ", &player->maxJumpHeight, 1.f, 1.f, 1000.f);

			jumpSettingsChanged |= ImGui::DragFloat(
				"最小の高さ", &player->minJumpHeight, 1.f, 0.f, 1000.f);

			jumpSettingsChanged |= ImGui::DragFloat(
				"重力", &player->normalGravity, 5.f, 10.f, 20000.f);

			if (jumpSettingsChanged)
			{
				player->UpdateJumpSettings();
			}

			ImGui::DragFloat(
				"上昇中の重力倍率", &player->riseGravityMultiplier, 0.05f, 0.1f, 3.f);
			ImGui::DragFloat(
				"落下中の重力倍率", &player->fallGravityMultiplier, 0.05f, 0.5f, 5.f);
			ImGui::DragFloat(
				"頂点の重力倍率", &player->apexGravityMultiplier, 0.05f, 0.1f, 2.f);
			ImGui::DragFloat(
				"頂点とみなす速さ", &player->apexThreshold, 5.f, 0.f, 600.f);
			ImGui::DragFloat(
				"最大の落下速度", &player->maxFallSpeed, 10.f, 200.f, 3000.f);

			ImGui::Spacing();

			ImGui::DragFloat(
				"先行入力の猶予", &player->jumpBufferTime, 0.01f, 0.f, 0.5f);
			ImGui::DragFloat(
				"コヨーテタイム", &player->CoyoteTimeRef(), 0.01f, 0.f, 1.f);
			ImGui::DragFloat(
				"天井に当たってから落ちるまで", &player->ceilingHangDuration, 0.01f, 0.f, 1.f);
			ImGui::DragFloat(
				"天井で長押しを残す時間", &player->ceilingVarJumpGrace, 0.01f, 0.f, 0.5f);

			ImGui::TextDisabled(
				"初速 %.0f ／ 頂点まで %.2f 秒",
				player->jumpPower,
				player->jumpToApexTime);
		}

		ImGui::PopID();

		// ------------------------------------------------ ダッシュ
		ImGui::PushID(categoryId++);

		if (ImGui::CollapsingHeader("ダッシュ"))
		{
			DrawDashUnlockSetting();
			ImGui::Spacing();

			ImGui::DragFloat(
				"速さの倍率", &player->dashSpeedMultiplier, 0.01f, 0.1f, 10.f);
			ImGui::DragFloat(
				"最高速までの時間", &player->dashRampTime, 0.01f, 0.f, 2.f);
			ImGui::DragFloat(
				"壁のぼりの速さ（ダッシュ比）",
				&player->wallClimbSpeedMultiplier, 0.01f, 0.1f, 10.f);

			ImGui::DragFloat(
				"切り返しの慣性（地上）",
				&player->dashTurnInertia, 0.005f, 0.f, 1.f);
			ImGui::TextDisabled(
				"0 で即座に反転。大きいほど滑ってから向きが変わる");

			ImGui::DragFloat(
				"ドリフトの減速率（px/秒²）",
				&player->dashDriftDeceleration, 10.f, 0.f, 10000.f);
			ImGui::TextDisabled(player->dashDriftDeceleration > 0.f
				? "大きいほど早く止まる。上の「切り返しの慣性」は使わない"
				: "0：上の「切り返しの慣性」で減速する");

			ImGui::Checkbox("ドリフトにイージングをかける", &player->dashDriftEasing);

			if (player->dashDriftEasing)
			{
				static const char* const easeNames[] =
				{
					"イーズイン（最初は滑って、最後に強く止まる）",
					"イーズアウト（最初に強く減って、ゆっくり止まる）",
					"イーズインアウト（最初と最後がゆっくり）",
				};

				ImGui::Combo("イージングの形", &player->dashDriftEaseType,
					easeNames, IM_ARRAYSIZE(easeNames));
			}
			else
			{
				ImGui::TextDisabled("イージングなし：一定の割合で減速する");
			}

			ImGui::Checkbox("空中では向きを変えられない", &player->dashTurnOnlyOnGround);
			ImGui::TextDisabled(player->dashTurnOnlyOnGround
				? "ダッシュの向きを変えられるのは地上だけ"
				: "空中でも入力した方へ向きを変える");

			ImGui::Checkbox("一度ダッシュしたら解除できない（テスト）", &player->dashCannotEnd);
			ImGui::TextDisabled(player->dashCannotEnd
				? "ゴールするか、死んで・落ちてスタートからやり直すまで解除しない"
				: "今まで通り（離す・スタミナ切れ・壁にぶつかるなどで解除）");

			ImGui::SeparatorText("段差の乗り越え");
			ImGui::DragFloat(
				"越えられる段差の高さ",
				&player->dashStepUpHeight, 1.f, 0.f, 200.f);
			ImGui::DragFloat(
				"よじ登る速さ",
				&player->dashStepUpSpeed, 10.f, 100.f, 4000.f);
			ImGui::TextDisabled(
				"%.2f マスまで / 上がりきるまで %.0f ミリ秒",
				player->dashStepUpHeight / 64.f,
				player->dashStepUpSpeed > 0.f
					? player->dashStepUpHeight / player->dashStepUpSpeed * 1000.f
					: 0.f);
		}

		ImGui::PopID();

		// ------------------------------------------------ ダッシュジャンプ
		ImGui::PushID(categoryId++);

		if (ImGui::CollapsingHeader("ダッシュジャンプ", ImGuiTreeNodeFlags_DefaultOpen))
		{
			ImGui::DragFloat(
				"高さの倍率", &player->dashJumpHeightMultiplier, 0.01f, 0.1f, 2.f);
			ImGui::DragFloat(
				"空中の横速度の倍率", &player->dashJumpAirSpeedMultiplier, 0.01f, 0.1f, 2.f);
			ImGui::DragFloat(
				"重力の倍率", &player->dashJumpGravityMultiplier, 0.05f, 0.5f, 5.f);

			// 実際にどこまで飛ぶかを出す。
			// 1 マス = 64px なので、設計ルールと見比べながら詰められる
			const float gravity = player->normalGravity;

			if (gravity > 0.f)
			{
				const float dashGravity =
					gravity * player->dashJumpGravityMultiplier;

				const float initialSpeed =
					player->jumpPower * player->dashJumpHeightMultiplier;

				const float riseGravity =
					dashGravity * player->riseGravityMultiplier;

				const float fallGravity =
					dashGravity * player->fallGravityMultiplier;

				const float riseTime = initialSpeed / riseGravity;
				const float height =
					initialSpeed * initialSpeed / (2.f * riseGravity);
				const float fallTime = std::sqrt(2.f * height / fallGravity);

				const float horizontalSpeed =
					player->moveSpeed *
					player->dashSpeedMultiplier *
					player->dashJumpAirSpeedMultiplier;

				const float distance = horizontalSpeed * (riseTime + fallTime);

				ImGui::TextDisabled(
					"高さ %.0fpx（%.1f マス）／ 滞空 %.2f 秒",
					height, height / 64.f, riseTime + fallTime);

				ImGui::TextDisabled(
					"飛距離 %.0fpx（%.1f マス）",
					distance, distance / 64.f);
			}
		}

		ImGui::PopID();

		// ------------------------------------------------ スライディング
		ImGui::PushID(categoryId++);

		if (ImGui::CollapsingHeader("スライディング"))
		{
			ImGui::DragFloat(
				"続く時間", &player->SlideDurationRef(), 0.01f, 0.05f, 3.f);
			ImGui::DragFloat(
				"速さ（ダッシュ比）",
				&player->SlideSpeedMultiplierRef(), 0.01f, 0.1f, 3.f);
			ImGui::DragFloat(
				"中の高さ（通常比）", &player->slideHeightRatio, 0.01f, 0.1f, 1.f);
		}

		ImGui::PopID();

		// ------------------------------------------------ しゃがみ
		ImGui::PushID(categoryId++);

		if (ImGui::CollapsingHeader("しゃがみ"))
		{
			ImGui::DragFloat(
				"歩く速さ（通常比）",
				&player->crouchSpeedMultiplier, 0.01f, 0.f, 1.f);

			ImGui::TextDisabled(
				"高さはスライディングの「中の高さ」を共用");
		}

		ImGui::PopID();

		// ------------------------------------------------ 丸まり（見た目２だけ）
		// 見た目１のキツネは丸まらないので、出すと何の設定か分からなくなる
		if (Look::current == 2)
		{
			ImGui::PushID(categoryId++);

			if (ImGui::CollapsingHeader("丸まり（ダッシュ中・空中）", ImGuiTreeNodeFlags_DefaultOpen))
			{
				// 単位は普段のコライダーと同じ（スケールに対する比率）。
				// 「コライダー」欄と同じ見え方にそろえ、サイズは halfExtents の 2 倍で出す
				DirectX::XMFLOAT2 size = {
					player->rollColliderHalfExtents.x * 2.f,
					player->rollColliderHalfExtents.y * 2.f };

				if (ImGui::DragFloat2("当たり判定のサイズ", &size.x, 0.005f, 0.01f, 2.f))
				{
					player->rollColliderHalfExtents = {
						(std::max)(size.x, 0.01f) * 0.5f,
						(std::max)(size.y, 0.01f) * 0.5f };
				}

				ImGui::DragFloat2(
					"当たり判定のオフセット", &player->rollColliderOffset.x, 0.005f);

				ImGui::Checkbox("丸まりの当たり判定を表示（桃色）", &showRollCollider);

				// 実際の大きさ（px）とマス数。1 マスの通路を通れるかの目安
				const DirectX::XMFLOAT3 scale = selectedObject != nullptr
					? selectedObject->GetTransform()->GetScale()
					: DirectX::XMFLOAT3{ 1.f, 1.f, 1.f };

				const float widthPx = size.x * std::abs(scale.x);
				const float heightPx = size.y * std::abs(scale.y);

				ImGui::TextDisabled(
					"%.0f × %.0f px（%.2f × %.2f マス）",
					widthPx, heightPx, widthPx / 64.f, heightPx / 64.f);

				if (ImGui::SmallButton("絵に合わせる"))
				{
					// PlayerController.h の初期値と同じ（丸まった絵の大きさと足元の行から決めた値）
					player->rollColliderHalfExtents = { 0.15f, 0.15f };
					player->rollColliderOffset = { 0.f, -0.234f };
				}
			}

			ImGui::PopID();
		}

		// ------------------------------------------------ 壁キック
		ImGui::PushID(categoryId++);

		if (ImGui::CollapsingHeader("壁キック"))
		{
			ImGui::DragFloat("横の速さ", &player->wallKickSpeedX, 5.f, 0.f, 2000.f);
			ImGui::DragFloat("縦の速さ", &player->wallKickSpeedY, 5.f, 0.f, 2000.f);
			ImGui::DragFloat(
				"つかみ直さない時間", &player->wallKickLockDuration, 0.01f, 0.f, 1.f);
		}

		ImGui::PopID();

		// ------------------------------------------------ 壁への衝突
		ImGui::PushID(categoryId++);

		if (ImGui::CollapsingHeader("壁への衝突（ダッシュ中）"))
		{
			ImGui::DragFloat(
				"ノックバックの横の速さ",
				&player->wallHitKnockbackSpeed, 5.f, 0.f, 1500.f);
			ImGui::DragFloat(
				"ノックバックの上の速さ",
				&player->wallHitKnockbackUpSpeed, 5.f, 0.f, 1500.f);
			ImGui::DragFloat(
				"横入力を受け付けない時間",
				&player->wallHitLockDuration, 0.01f, 0.f, 1.f);
		}

		ImGui::PopID();

		// ------------------------------------------------ 角の補正
		ImGui::PushID(categoryId++);

		if (ImGui::CollapsingHeader("角の補正"))
		{
			ImGui::DragFloat(
				"足元の高さ", &player->ledgeAssistHeight, 1.f, 0.f, 64.f);
			ImGui::DragFloat(
				"足元の補正を切る縦速度",
				&player->ledgeAssistMaxVerticalSpeed, 10.f, 0.f, 2000.f);
			ImGui::DragFloat(
				"頭上の横幅", &player->cornerCorrectionWidth, 1.f, 0.f, 64.f);
		}

		ImGui::PopID();

		// ------------------------------------------------ 伸び縮み
		ImGui::PushID(categoryId++);

		if (ImGui::CollapsingHeader("伸び縮み（見た目だけ）"))
		{
			ImGui::DragFloat("ジャンプ時の横", &player->jumpStretchX, 0.01f, 0.2f, 2.f);
			ImGui::DragFloat("ジャンプ時の縦", &player->jumpStretchY, 0.01f, 0.2f, 2.f);
			ImGui::DragFloat("着地時の横", &player->landSquashX, 0.01f, 0.2f, 2.f);
			ImGui::DragFloat("着地時の縦", &player->landSquashY, 0.01f, 0.2f, 2.f);
			ImGui::DragFloat(
				"潰れが最大になる落下速度",
				&player->landSquashMaxSpeed, 10.f, 100.f, 3000.f);
			ImGui::DragFloat(
				"元に戻る速さ", &player->squashRecoverSpeed, 0.05f, 0.2f, 10.f);
		}

		ImGui::PopID();

		// ------------------------------------------------ スタミナ
		ImGui::PushID(categoryId++);

		if (ImGui::CollapsingHeader("スタミナ"))
		{
			// 仕様書 第6章：スタミナそのものの設定
			if (auto* stamina = selectedObjRef.GetComponent<StaminaComponent>())
			{
				float maxStamina = stamina->GetMaxStamina();

				if (ImGui::DragFloat("最大値", &maxStamina, 1.f, 1.f, 1000.f))
				{
					stamina->SetMaxStamina(maxStamina);
				}

				float recovery = stamina->GetRecoveryPerSecond();

				if (ImGui::DragFloat("回復（毎秒）", &recovery, 0.5f, 0.f, 500.f))
				{
					stamina->SetRecoveryPerSecond(recovery);
				}

				float minimumActivation = stamina->GetMinimumActivationAmount();

				if (ImGui::DragFloat("発動に必要な最低量", &minimumActivation, 0.5f, 0.f, 500.f))
				{
					stamina->SetMinimumActivationAmount(minimumActivation);
				}

				ImGui::Spacing();
			}

			ImGui::TextDisabled("消費");

			ImGui::DragFloat(
				"ダッシュ中（毎秒）", &player->dashStaminaPerSecond, 0.5f, 0.f, 200.f);
			ImGui::DragFloat(
				"ダッシュ中のジャンプ（毎秒）",
				&player->jumpStaminaPerSecond, 0.5f, 0.f, 200.f);
			ImGui::DragFloat(
				"スライディング 1 回", &player->slideStaminaCost, 0.5f, 0.f, 200.f);
			ImGui::DragFloat(
				"壁キック 1 回", &player->wallKickStaminaCost, 0.5f, 0.f, 200.f);
		}

		ImGui::PopID();

		// ------------------------------------------------ 加速
		ImGui::PushID(categoryId++);

		if (auto* speedBoost = selectedObjRef.GetComponent<SpeedBoostComponent>())
		{
			if (ImGui::CollapsingHeader("加速"))
			{
				float acceleration = speedBoost->GetSpeedIncreasePerStack();

				if (ImGui::DragFloat("1 段階ごとの上がり幅", &acceleration, 0.01f, 0.f, 2.f))
				{
					speedBoost->SetSpeedIncreasePerStack(acceleration);
				}

				// 仕様書 第10章：上限の段階数
				ImGui::DragInt("上限の段階数", &speedBoost->maxStackCount, 1, 1,
					SpeedBoostComponent::MaxAbilityStack);

				ImGui::Checkbox("段階制（時間で切れない）", &speedBoost->useDashStageMode);
			}
		}

		ImGui::PopID();
	}

	// ばね
	if (selectedObjRef.GetComponent<SpringComponent>() != nullptr)
	{
		if (ImGui::CollapsingHeader("ばね", ImGuiTreeNodeFlags_DefaultOpen))
		{
			ImGui::DragFloat(
				"跳ね上げる高さ（px）",
				&SpringComponent::bounceHeight, 2.f, 0.f, 2000.f);

			ImGui::TextDisabled(
				"%.1f マス ／ 置いてあるばね全部に効く",
				SpringComponent::bounceHeight / 64.f);

			ImGui::DragFloat(
				"横向きのばねの速さ（px/秒）",
				&SpringComponent::sideBounceSpeed, 5.f, 0.f, 5000.f);

			ImGui::TextDisabled("横向きのばね全部に効く");

			ImGui::DragFloat(
				"反対を押すのを待つ時間（秒）",
				&SpringComponent::turnWaitTime, 0.005f, 0.f, 1.f);

			ImGui::TextDisabled(SpringComponent::turnWaitTime > 0.f
				? "ダッシュで横から突っ込んだとき、この間は跳ねずに待つ。反対を押せばすぐ反対側へ跳ぶ"
				: "0：待たずにすぐ跳ねる");
		}
	}

	// スタート地点の旗：番号。ゴールの「行き先」とこの番号で対応づける
	if (auto* start = selectedObjRef.GetComponent<StartPointComponent>())
	{
		if (ImGui::CollapsingHeader("スタート地点", ImGuiTreeNodeFlags_DefaultOpen))
		{
			ImGui::DragInt("番号", &start->id, 0.1f, 1, 99);

			// 同じ番号の旗が 2 本あると、ゴールがどちらへ飛ぶか分からなくなるので知らせる
			int sameCount = 0;

			for (const StartPointComponent* other : StartPointComponent::All())
			{
				if (other->id == start->id)
				{
					++sameCount;
				}
			}

			if (sameCount > 1)
			{
				ImGui::TextColored({ 1.f, 0.5f, 0.4f, 1.f }, "同じ番号の旗がほかにもある");
			}

			// カメラはエリアの中しか映さないので、エリアの外の旗へ飛ぶと画面にプレイヤーが映らない
			const DirectX::XMFLOAT3 position = selectedObjRef.GetTransform()->GetPosition();

			if (StageAreas::Count() > 0 && StageAreas::FindIndex(position.x, position.y) < 0)
			{
				ImGui::TextColored({ 1.f, 0.5f, 0.4f, 1.f }, "エリアの外にある（飛んでもカメラが追えない）");
			}

			ImGui::TextDisabled("ゴールの「行き先」でこの番号を選ぶと、クリア後ここへ飛ぶ");
		}
	}

	// ゴール：クリア演出のあとに飛ぶスタート地点
	if (auto* goal = selectedObjRef.GetComponent<GoalComponent>())
	{
		if (ImGui::CollapsingHeader("ゴール", ImGuiTreeNodeFlags_DefaultOpen))
		{
			// 置いてあるスタート地点の旗から選ぶ。番号を打たせるより間違えにくい
			std::vector<int> ids;

			for (const StartPointComponent* start : StartPointComponent::All())
			{
				ids.push_back(start->id);
			}

			std::ranges::sort(ids);
			ids.erase(std::unique(ids.begin(), ids.end()), ids.end());

			const bool hasTarget = std::ranges::find(ids, goal->targetStartId) != ids.end();

			const std::string preview = hasTarget
				? std::format("スタート地点 {}", goal->targetStartId)
				: std::format("{}（旗が無い）", goal->targetStartId);

			if (ImGui::BeginCombo("行き先", preview.c_str()))
			{
				for (const int id : ids)
				{
					const std::string label = std::format("スタート地点 {}", id);

					if (ImGui::Selectable(label.c_str(), id == goal->targetStartId))
					{
						goal->targetStartId = id;
					}
				}

				ImGui::EndCombo();
			}

			if (ids.empty())
			{
				ImGui::TextColored({ 1.f, 0.5f, 0.4f, 1.f }, "スタート地点の旗が置かれていない");
				ImGui::TextDisabled("パレットの「スタート地点」を置く。無いときはゲームの開始位置へ戻る");
			}
			else if (!hasTarget)
			{
				ImGui::TextColored({ 1.f, 0.5f, 0.4f, 1.f }, "この番号の旗が無い。ゲームの開始位置へ戻る");
			}
			else
			{
				ImGui::TextDisabled("触れると「CLEAR!」のあと、この旗へ飛ぶ");
			}
		}
	}

	// チュートリアルの看板：向きと、画面に出すキー
	if (auto* sign = selectedObjRef.GetComponent<TutorialSignComponent>())
	{
		if (ImGui::CollapsingHeader("チュートリアルの看板", ImGuiTreeNodeFlags_DefaultOpen))
		{
			if (bool flip = sign->IsFlipX(); ImGui::Checkbox("左右を反転", &flip))
			{
				sign->SetFlipX(flip);
			}

			ImGui::TextDisabled("キーは / で区切ると交互に出る（例：S/↓）");
			ImGui::TextDisabled("出せるキー：A〜Z、0〜9、↑↓←→、Shift、Space、Enter、Click（左クリック）");
			ImGui::TextDisabled("そのキーを押している間、看板が光る");

			int removeIndex = -1;

			for (int i = 0; i < static_cast<int>(sign->rows.size()); ++i)
			{
				TutorialSignComponent::Row& row = sign->rows[i];
				ImGui::PushID(i);
				ImGui::SeparatorText((std::to_string(i + 1) + " 行目").c_str());

				// std::string を直接は渡せないので、一度文字の配列に写して書き戻す
				char keyBuffer[64] = {};
				std::snprintf(keyBuffer, sizeof(keyBuffer), "%s", row.keys.c_str());

				if (ImGui::InputText("キー", keyBuffer, sizeof(keyBuffer)))
				{
					row.keys = keyBuffer;
				}

				// 矢印や Shift などは日本語入力で出しにくい（全角になると読めない）ので、押せば末尾に足せるようにする。
				// すでにキーがあれば「/」を挟む。挟まないと「S↓」が 1 つのキーとみなされ「?」になっていた
				const auto addKey = [&row](const char* key)
					{
						if (!row.keys.empty() && row.keys.back() != '/')
						{
							row.keys += '/';
						}

						row.keys += key;
					};

				for (const char* arrow : { "↑", "↓", "←", "→" })
				{
					ImGui::SameLine();

					if (ImGui::SmallButton(arrow))
					{
						addKey(arrow);
					}
				}

				for (const char* named : { "Shift", "Space", "Enter", "Click" })
				{
					// 3 つ目以降は横に並べると欄からはみ出すので、矢印の下の段に置く
					if (std::string_view(named) != "Shift")
					{
						ImGui::SameLine();
					}

					if (ImGui::SmallButton(named))
					{
						addKey(named);
					}
				}

				// 「つなぎ」「説明」「押し方」は以前のもの。今は看板に出さないので欄も出さない

				// 最後の 1 行は消せない（キーが無いと「?」が出てしまう）
				if (sign->rows.size() > 1 && ImGui::SmallButton("この行を消す"))
				{
					removeIndex = i;
				}

				ImGui::PopID();
			}

			if (removeIndex >= 0)
			{
				sign->rows.erase(sign->rows.begin() + removeIndex);
			}

			if (static_cast<int>(sign->rows.size()) < TutorialSignComponent::maxRows &&
				ImGui::Button("行を足す"))
			{
				sign->rows.push_back({ "X", "or", TutorialSignComponent::Mark::Tap, "" });
			}
		}
	}

	// ダッシュのオーブ。設定はステージ全体で 1 つだが、オーブを選んだときにも出す
	if (selectedObjRef.GetComponent<DashOrbComponent>() != nullptr)
	{
		if (ImGui::CollapsingHeader("ダッシュのオーブ", ImGuiTreeNodeFlags_DefaultOpen))
		{
			DrawDashUnlockSetting();
		}
	}

	// 落ちる床
	if (auto* falling = selectedObjRef.GetComponent<FallingFloorComponent>())
	{
		if (ImGui::CollapsingHeader(
			falling->IsFast() ? "消える床（速い）" : "消える床",
			ImGuiTreeNodeFlags_DefaultOpen))
		{
			FallingFloorComponent::Settings& floorSettings = falling->GetSettings();

			ImGui::Checkbox("下からすり抜けられる（この床だけ）", &falling->isOneWay);

			ImGui::Spacing();

			ImGui::DragFloat(
				"乗ってから揺れ始めるまで",
				&floorSettings.triggerDelay, 0.05f, 0.f, 5.f);
			ImGui::DragFloat(
				"揺れてから消えるまで",
				&floorSettings.shakeDuration, 0.05f, 0.f, 5.f);
			ImGui::DragFloat(
				"揺れ幅（px）",
				&floorSettings.shakeAmount, 0.5f, 0.f, 20.f);
			ImGui::DragFloat(
				"消えてから復活まで",
				&floorSettings.respawnDelay, 0.1f, 0.f, 10.f);

			ImGui::TextDisabled(falling->IsFast()
				? "すり抜け以外は、置いてある速い消える床全部に効く（ふつうの床は別）"
				: "すり抜け以外は、置いてあるふつうの消える床全部に効く（速い床は別）");
		}
	}

	// 針の罠ブロック
	if (const auto* trap = selectedObjRef.GetComponent<SpikeTrapComponent>())
	{
		if (ImGui::CollapsingHeader(
			trap->IsFast() ? "針の罠（速い）" : "針の罠",
			ImGuiTreeNodeFlags_DefaultOpen))
		{
			SpikeTrapComponent::Settings& settings = trap->GetSettings();

			ImGui::DragFloat(
				"踏んでから針が出るまで（秒）",
				&settings.triggerDelay, 0.01f, 0.f, 5.f);
			ImGui::DragFloat(
				"針が出ている時間（秒）",
				&settings.stayDuration, 0.05f, 0.f, 10.f);

			ImGui::TextDisabled(trap->IsFast()
				? "置いてある速い罠全部に効く（ふつうの罠は別）"
				: "置いてあるふつうの罠全部に効く（速い罠は別）");
		}
	}

	// box collider
	if (auto* col = selectedObjRef.GetComponent<BoxCollider2D>())
	{
		if (ImGui::CollapsingHeader("BoxCollider2D", ImGuiTreeNodeFlags_DefaultOpen))
		{
			bool trigger = col->IsTrigger();
			if (ImGui::Checkbox("Trigger", &trigger))
			{
				col->SetTrigger(trigger);
			}

			bool active = col->IsColliderActive();
			if (ImGui::Checkbox("判定を有効", &active))
			{
				col->SetColliderActive(active);
			}

			// サイズ・オフセットはスケールに対する比率（サイズ 1 = オブジェクトと同じ大きさ）
			bool isShapeChanged = false;

			const DirectX::XMFLOAT2 halfExtents = col->GetHalfExtents();
			DirectX::XMFLOAT2 size = { halfExtents.x * 2.f, halfExtents.y * 2.f };
			if (ImGui::DragFloat2("サイズ", &size.x, 0.01f, 0.01f, 100.f))
			{
				size.x = std::max(size.x, 0.01f);
				size.y = std::max(size.y, 0.01f);
				col->SetHalfExtents({ size.x * 0.5f, size.y * 0.5f });
				isShapeChanged = true;
			}

			DirectX::XMFLOAT2 offset = col->GetOffset();
			if (ImGui::DragFloat2("オフセット", &offset.x, 0.01f))
			{
				col->SetOffset(offset);
				isShapeChanged = true;
			}

			if (ImGui::SmallButton("リセット"))
			{
				col->ResetShape();
				isShapeChanged = true;
			}

			// 実際の大きさ（ピクセル）
			const OBB obb = col->GetWorldOBB();
			ImGui::TextDisabled("実サイズ: %.1f x %.1f", obb.halfExtents.x * 2.f, obb.halfExtents.y * 2.f);

			if (isShapeChanged)
			{
				// 慣性モーメントはコライダーの大きさから計算されるので更新しておく
				if (auto* rb = selectedObjRef.GetComponent<Rigidbody2DComponent>())
				{
					rb->SetInertia(col->ComputeInertia(rb->GetMass()));
					rb->Wake();
				}
			}
		}
	}

	// Animator
	if (auto* anim = selectedObjRef.GetComponent<AnimatorComponent>())
	{
		if (ImGui::CollapsingHeader("Animator", ImGuiTreeNodeFlags_DefaultOpen))
		{
			bool enabled = anim->IsEnabled();
			if (ImGui::Checkbox("表示", &enabled))
			{
				anim->SetEnabled(enabled);
			}
			ImGui::Text("スクリーン空間: %s", anim->IsScreenSpaceEnabled() ? "ON" : "OFF");
		}
	}

	ImGui::PopItemWidth();

	ImGui::Separator();
	if (ImGui::Button("削除"))
	{
		RecordDestroy(*selectedObject);
		scene.Destroy(selectedObject); // FlushPending で実際に削除される
		selectedObject = nullptr;
		isDragging = false;
	}

	ImGui::End();
}

void EditorUI::DrawToolbar(SceneManager& sceneManager)
{
	ImGui::SetNextWindowPos({ 540.f, 10.f }, ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowSize({ 250.f, 150.f }, ImGuiCond_FirstUseEver);
	if (ImGui::Begin("エディター"))
	{
		ImGui::Text("%.1f fps", ImGui::GetIO().Framerate);

		const bool isTransitioning = sceneManager.IsTransitioning();

		ImGui::BeginDisabled(isTransitioning);
		if (mode == Mode::EDIT)
		{
			ImGui::PushStyleColor(ImGuiCol_Button, { 0.2f, 0.55f, 0.25f, 1.f });
			ImGui::PushStyleColor(ImGuiCol_ButtonHovered, { 0.2f, 0.65f, 0.3f, 1.f });
			ImGui::PushStyleColor(ImGuiCol_ButtonActive, { 0.15f, 0.45f, 0.2f, 1.f });

			const bool isPlayPressed = ImGui::Button("プレイ", { 90.f, 0.f });
			ImGui::PopStyleColor(3);

			if (isPlayPressed)
			{
				EnterPlayMode(sceneManager);
			}

			ImGui::SameLine();
			ImGui::TextColored({ 0.6f, 0.85f, 1.f, 1.f }, "編集モード中");
		}
		else
		{
			ImGui::PushStyleColor(ImGuiCol_Button, { 0.6f, 0.25f, 0.2f, 1.f });
			ImGui::PushStyleColor(ImGuiCol_ButtonHovered, { 0.7f, 0.3f, 0.25f, 1.f });
			ImGui::PushStyleColor(ImGuiCol_ButtonActive, { 0.5f, 0.2f, 0.15f, 1.f });

			const bool isStopPressed = ImGui::Button("編集モード", { 90.f, 0.f });
			ImGui::PopStyleColor(3);

			if (isStopPressed)
			{
				EnterEditMode(sceneManager);
			}

			ImGui::SameLine();
			if (isPaused)
			{
				ImGui::TextColored({ 1.f, 0.7f, 0.3f, 1.f }, "プレイ中（一時停止）");
			}
			else
			{
				ImGui::TextColored({ 1.f, 0.7f, 0.3f, 1.f }, "プレイ中");
			}
		}
		ImGui::EndDisabled();

		ImGui::BeginDisabled(mode != Mode::PLAY);
		if (ImGui::Button(isPaused ? "再開" : "一時停止", { 90.f, 0.f, }))
		{
			isPaused = !isPaused;
			isDragging = false;
		}

		ImGui::SameLine();
		ImGui::BeginDisabled(!isPaused);
		if (ImGui::Button("1フレーム進める"))
		{
			stepRequested = true;
		}
		ImGui::EndDisabled();
		ImGui::EndDisabled();

		// Undo/Redo（編集モードのみ）
		Scene* scene = sceneManager.GetCurrScene();
		ImGui::BeginDisabled(isTransitioning || !scene || mode != Mode::EDIT);

		ImGui::BeginDisabled(undoHistory.empty());
		if (ImGui::Button("元に戻す", { 90.f, 0.f }))
		{
			Undo(*scene);
		}
		ImGui::EndDisabled();

		ImGui::SameLine();
		ImGui::BeginDisabled(redoHistory.empty());
		if (ImGui::Button("やり直す", { 90.f, 0.f }))
		{
			Redo(*scene);
		}
		ImGui::EndDisabled();

		ImGui::EndDisabled();

		// エリア（ステージの区画）
		ImGui::BeginDisabled(isTransitioning || mode != Mode::EDIT);

		ImGui::PushStyleColor(ImGuiCol_Button, { 0.65f, 0.4f, 0.1f, 1.f });
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, { 0.75f, 0.5f, 0.15f, 1.f });
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, { 0.55f, 0.33f, 0.08f, 1.f });

		const bool isAreaPressed = ImGui::Button(
			isAreaToolActive ? "エリア作成中（Escで終了）" : "エリアを作る",
			{ 190.f, 0.f });

		ImGui::PopStyleColor(3);

		if (isAreaPressed)
		{
			isAreaToolActive = !isAreaToolActive;

			if (isAreaToolActive)
			{
				CancelBrush();
				CancelRectTool();
				showAreas = true;
				showAreaWindow = true;
			}
		}

		ImGui::SameLine();

		if (ImGui::Button("エリア一覧", { 90.f, 0.f }))
		{
			showAreaWindow = !showAreaWindow;
		}

		ImGui::EndDisabled();

		// 見た目（LookSettings.h）。ステージとカメラも一緒に切り替わる。
		// 編集モードだけにする。プレイ中に切り替えると、遊んでいる途中の状態を保存してしまうため
		ImGui::BeginDisabled(isTransitioning || mode != Mode::EDIT);
		ImGui::TextUnformatted("見た目");

		for (int look = 1; look <= Look::count; ++look)
		{
			ImGui::SameLine();

			if (ImGui::RadioButton(Look::Label(look).c_str(), Look::current == look) &&
				Look::current != look)
			{
				SwitchLook(sceneManager, look);
			}
		}

		ImGui::EndDisabled();

		if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
		{
			ImGui::SetTooltip("見た目ごとに、ステージとカメラの設定も別に保存されます。\n切り替える前に今の見た目を保存します");
		}

		ImGui::BeginDisabled(isTransitioning);
		const std::string currScene = sceneManager.GetCurrSceneName();
		if (ImGui::BeginCombo("シーン", currScene.c_str()))
		{
			for (const std::string& sceneName : sceneManager.GetSceneNames())
			{
				if (ImGui::Selectable(sceneName.c_str(), sceneName == currScene))
				{
					ClearHistory();
					CancelRectTool();
					sceneManager.RequestChange(sceneName);
				}
			}
			ImGui::EndCombo();
		}

		if (ImGui::Button("リロード"))
		{
			ClearHistory();
			CancelRectTool();
			sceneManager.RequestChange(currScene);
		}

		if (mode == Mode::EDIT && ImGui::IsItemHovered())
		{
			ImGui::SetTooltip("保存していない変更は破棄されます");
		}

		ImGui::EndDisabled();

		ImGui::Separator();

		// 保存（もとは「シーンセーブ」ウィンドウ）
		DrawLayoutSave(sceneManager);

		ImGui::Separator();

		ImGui::Checkbox("物理デバッグを表示", &showDebugWindow);

		ImGui::TextDisabled("F1：表示切替");
		if (mode == Mode::EDIT)
		{
			ImGui::TextDisabled("クリックで選択／ドラッグで移動");
			ImGui::TextDisabled("Alt+ドラッグでスナップなし");
			ImGui::TextDisabled("右ドラッグでカメラ移動");
			ImGui::TextDisabled("Ctrl+Z：元に戻す");
			ImGui::TextDisabled("Ctrl+Y / Ctrl+Shift+Z：やり直す");
		}
		else if (isPaused)
		{
			ImGui::TextDisabled("一時停止中：クリックで選択／ドラッグで移動");
		}
	}

	ImGui::End();
}

void EditorUI::HandleViewportMouse(Scene& scene, Camera2D& camera)
{
	// 選択・ドラッグは一時停止中のみ（ゲームのクリック操作と競合させない）
	if (!CanEditViewport())
	{
		isDragging = false;
		isRectDragging = false;
		isAreaMoving = false;
		isMarqueeDragging = false;
		isGroupDragging = false;
		return;
	}

	// エリアを作っている間は、選択もドラッグもしない
	if (isAreaToolActive)
	{
		isDragging = false;
		isRectDragging = false;
		isAreaMoving = false;
		isMarqueeDragging = false;
		isGroupDragging = false;
		return;
	}

	// エリアの取っ手を先に見る。
	// ブラシや矩形ツールを持っていても、エリアの大きさは変えられる
	{
		const ImGuiIO& areaIo = ImGui::GetIO();
		const DirectX::XMFLOAT2 areaMouse =
			{ areaIo.MousePos.x, areaIo.MousePos.y };

		if (isAreaResizing)
		{
			if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
			{
				isAreaResizing = false;
				areaHandle = -1;
			}
			else
			{
				ResizeArea(camera, areaMouse);
			}

			isDragging = false;
			isRectDragging = false;
			return;
		}

		if (isAreaMoving)
		{
			if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
			{
				isAreaMoving = false;
			}
			else
			{
				MoveArea(camera, areaMouse);
			}

			isDragging = false;
			isRectDragging = false;
			return;
		}

		// 選んでいないエリアでも、枠の線の上なら拾う
		const int edgeArea =
			(!areaIo.WantCaptureMouse &&
				PickAreaHandle(camera, areaMouse) < 0)
			? PickAreaEdge(camera, areaMouse)
			: -1;

		// 線の上では、つかんで動かせることが分かるようにする
		if (edgeArea >= 0)
		{
			ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
		}

		if (!areaIo.WantCaptureMouse &&
			ImGui::IsMouseClicked(ImGuiMouseButton_Left))
		{
			const int handle = PickAreaHandle(camera, areaMouse);

			if (handle >= 0)
			{
				isAreaResizing = true;
				areaHandle = handle;
				isDragging = false;
				isRectDragging = false;
				return;
			}

			// 取っ手でなくても、枠の線をつかめば区画ごと動かせる。
			// 選んでいないエリアなら、まずそれを選ぶ
			if (edgeArea >= 0)
			{
				selectedArea = edgeArea;

				const DirectX::XMFLOAT2 world =
					ScreenToWorld(areaMouse, camera.GetPosition(), false);

				const StageAreas::Area& area =
					StageAreas::areas[edgeArea];

				isAreaMoving = true;
				areaMoveGrab = { world.x - area.minX, world.y - area.minY };

				// エリアを選んだときは、オブジェクトの選択は外す
				selectedObject = nullptr;
				isDragging = false;
				isRectDragging = false;
				return;
			}
		}
	}

	// ブラシ選択中は、マウス位置に置く（消しゴムも同じ）
	if (IsBrushActive())
	{
		isDragging = false;
		isMarqueeDragging = false;
		isGroupDragging = false;
		isRectDragging = false;
		HandleBrush(scene, camera);
		return;
	}

	// 矩形ツール選択中は、選択・ドラッグの代わりに範囲を指定して配置する
	if (IsRectToolActive())
	{
		isDragging = false;
		isMarqueeDragging = false;
		isGroupDragging = false;
		HandleRectTool(scene, camera);
		return;
	}

	isRectDragging = false;

	const ImGuiIO& io = ImGui::GetIO();
	const DirectX::XMFLOAT2 mouse = { io.MousePos.x, io.MousePos.y };
	const DirectX::XMFLOAT2 cam = camera.GetPosition();

	// 範囲選択の四角を引いている途中・まとめて動かしている途中は、離すまでそれだけを続ける
	if (isMarqueeDragging)
	{
		if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
		{
			FinishMarquee(scene, camera);
		}

		return;
	}

	if (isGroupDragging)
	{
		if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
		{
			isGroupDragging = false;
			groupDragAnchor = nullptr;
		}
		else
		{
			MoveGroup(camera);
		}

		return;
	}

	// コライダーの取っ手を先に見る。
	// つかんでいる間は、オブジェクトの移動も選択もしない
	if (isColliderResizing)
	{
		if (selectedObject == nullptr ||
			!ImGui::IsMouseDown(ImGuiMouseButton_Left))
		{
			isColliderResizing = false;
			colliderHandle = -1;
			return;
		}

		ResizeCollider(*selectedObject, camera, mouse);
		return;
	}

	// オブジェクトの大きさの取っ手も同じ扱い。離したときに 1 回だけ履歴に積む
	if (isObjectResizing)
	{
		if (selectedObject == nullptr ||
			!ImGui::IsMouseDown(ImGuiMouseButton_Left))
		{
			if (selectedObject != nullptr)
			{
				RecordModify(*selectedObject, objectResizeStart);
			}

			isObjectResizing = false;
			objectHandle = -1;
			return;
		}

		ResizeObject(*selectedObject, camera, mouse);
		return;
	}

	if (!io.WantCaptureMouse &&
		selectedObject != nullptr &&
		ImGui::IsMouseClicked(ImGuiMouseButton_Left))
	{
		const int handle = PickColliderHandle(*selectedObject, camera, mouse);
		const int objHandle = PickObjectHandle(*selectedObject, camera, mouse);

		// 当たり判定が見た目とぴったり同じ大きさ（チュートリアルの看板など）だと、
		// 2 種類の取っ手が同じ場所に重なり、当たり判定の取っ手しかつかめなかった。
		// そのときは見た目の大きさを変える（当たり判定は見た目に対する比率なので、一緒に大きくなる）。
		// 当たり判定だけ変えたいときは Shift を押しながらつかむ
		bool isSameBox = false;

		if (handle >= 0 && handle == objHandle)
		{
			DirectX::XMFLOAT2 colMin, colMax, objMin, objMax;

			if (GetColliderWorldBox(*selectedObject, colMin, colMax) &&
				GetObjectWorldBox(*selectedObject, objMin, objMax))
			{
				// 0.5px 以内なら同じとみなす（小数の計算のずれ）
				constexpr float tolerance = 0.5f;
				isSameBox =
					std::abs(colMin.x - objMin.x) <= tolerance && std::abs(colMin.y - objMin.y) <= tolerance &&
					std::abs(colMax.x - objMax.x) <= tolerance && std::abs(colMax.y - objMax.y) <= tolerance;
			}
		}

		if (handle >= 0 && (!isSameBox || io.KeyShift))
		{
			isColliderResizing = true;
			colliderHandle = handle;
			isDragging = false;
			return;
		}

		// それ以外で当たり判定の取っ手と重なったときは、今までどおり当たり判定を優先する（上で済んでいる）

		if (objHandle >= 0)
		{
			isObjectResizing = true;
			objectHandle = objHandle;
			objectResizeStart = TakeSnapshot(*selectedObject);
			isDragging = false;
			return;
		}
	}

	if (!io.WantCaptureMouse && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
	{
		GameObject* picked = Pick(scene, camera, mouse);
		const bool isPlaced = picked != nullptr && IsRangeSelectable(scene, *picked);

		// Shift+クリック：置いたものを選びに足す／外す
		if (io.KeyShift && isPlaced)
		{
			std::vector<GameObject*> group = selectedObjects;

			if (selectedObject != nullptr && IsRangeSelectable(scene, *selectedObject))
			{
				group = { selectedObject };
			}

			if (const auto it = std::ranges::find(group, picked); it != group.end())
			{
				group.erase(it);
			}
			else
			{
				group.push_back(picked);
			}

			SetSelection(std::move(group));
			isDragging = false;
			return;
		}

		// 範囲選択したものの 1 つをつかんだ：まとめて動かす
		if (isPlaced && IsInGroupSelection(picked))
		{
			const DirectX::XMFLOAT3 anchorPos = picked->GetTransform()->GetPosition();
			const DirectX::XMFLOAT2 world = ScreenToWorld(mouse, cam, false);

			isGroupDragging = true;
			groupDragAnchor = picked;
			groupDragOffset = { anchorPos.x - world.x, anchorPos.y - world.y };

			groupDragStartPositions.clear();

			for (GameObject* obj : selectedObjects)
			{
				groupDragStartPositions.push_back(obj->GetTransform()->GetPosition());
			}

			isDragging = false;
			return;
		}

		// 置いたもののない所（何もない所・背景の上）を押したら、囲む四角を引き始める。
		// 背景は画面いっぱいにあって、ふつうに押すと必ず背景を拾ってしまうため、
		// 「ステージに置いたもの（保存されるもの）」かどうかで分ける。
		// クリックだけで離したときは今までどおりそれを選ぶ。選んでいる背景をもう一度押したときは、つかんで動かす
		const bool isBackdrop = picked == nullptr || !picked->IsLayoutObject();

		// マウスの位置が分からない（ウィンドウの外から押された）ときは始めない。
		// 位置がうんと遠い値になり、ステージ全体を囲んでしまうため
		if (isBackdrop && (picked == nullptr || picked != selectedObject) && ImGui::IsMousePosValid())
		{
			isMarqueeDragging = true;
			marqueeStartWorld = ScreenToWorld(mouse, cam, false);
			marqueeStartScreen = mouse;
			marqueeClickTarget = picked;
			isDragging = false;
			return;
		}

		ClearGroupSelection();
		selectedObject = picked;
		isDragging = selectedObject != nullptr;
		if (isDragging)
		{
			const DirectX::XMFLOAT3 pos = selectedObject->GetTransform()->GetPosition();
			const DirectX::XMFLOAT2 worldPos = ScreenToWorld(mouse, cam, IsObjectScreenSpace(*selectedObject));
			objDragOffset = { pos.x - worldPos.x, pos.y - worldPos.y };
			dragStartSnapshot = TakeSnapshot(*selectedObject);
		}
	}

	if (!isDragging)
	{
		return;
	}

	if (!selectedObject || !ImGui::IsMouseDown(ImGuiMouseButton_Left))
	{
		// ドラッグ終了時に 1 回だけ履歴に積む（動いていなければ積まない）
		if (selectedObject)
		{
			RecordModify(*selectedObject, dragStartSnapshot);
		}

		isDragging = false;
		return;
	}

	TransformComponent* transform = selectedObject->GetTransform();
	const DirectX::XMFLOAT3 pos = transform->GetPosition();
	const bool isScreenSpace = IsObjectScreenSpace(*selectedObject);
	const DirectX::XMFLOAT2 worldPos = ScreenToWorld(mouse, cam, isScreenSpace);

	DirectX::XMFLOAT2 newPos = { worldPos.x + objDragOffset.x, worldPos.y + objDragOffset.y };

	// Alt を押している間はスナップしない
	if (isGridEnabled && !io.KeyAlt && !isScreenSpace)
	{
		newPos = SnapToGrid(newPos, transform->GetScale());
	}

	transform->SetPosition({ newPos.x, newPos.y, pos.z });
	WakeObjRb(*selectedObject, true);
}

void EditorUI::DrawSelectionOutline(GameObject& obj, const Camera2D& camera)
{
	DirectX::XMFLOAT2 corners[4];
	GetObjCorners(obj, corners);

	const DirectX::XMFLOAT2 cam = camera.GetPosition();
	const bool isScreenSpace = IsObjectScreenSpace(obj);

	ImDrawList* drawList = ImGui::GetForegroundDrawList();
	drawList->AddQuad(WorldToScreen(corners[0], cam, isScreenSpace), WorldToScreen(corners[1], cam, isScreenSpace),
		WorldToScreen(corners[2], cam, isScreenSpace), WorldToScreen(corners[3], cam, isScreenSpace),
		IM_COL32(255, 200, 0, 255), 2.f);
}

// 選択中のエリアに、つかめる取っ手を描く
void EditorUI::DrawAreaHandles(const Camera2D& camera)
{
	if (!IsEditMode() || !showAreas || isAreaToolActive)
	{
		return;
	}

	if (selectedArea < 0 || selectedArea >= StageAreas::Count())
	{
		return;
	}

	const StageAreas::Area& area = StageAreas::areas[selectedArea];

	const DirectX::XMFLOAT2 boxMin{ area.minX, area.minY };
	const DirectX::XMFLOAT2 boxMax{ area.maxX, area.maxY };

	const DirectX::XMFLOAT2 cam = camera.GetPosition();

	ImDrawList* drawList = ImGui::GetForegroundDrawList();

	for (int i = 0; i < 8; ++i)
	{
		const ImVec2 screen = WorldToScreen(
			ColliderHandlePos(boxMin, boxMax, i), cam, false);

		const bool isHeld = isAreaResizing && areaHandle == i;

		const ImU32 fill = isHeld
			? IM_COL32(255, 255, 255, 255)
			: IM_COL32(255, 200, 80, 240);

		constexpr float size = 5.f;

		drawList->AddRectFilled(
			{ screen.x - size, screen.y - size },
			{ screen.x + size, screen.y + size },
			fill);

		drawList->AddRect(
			{ screen.x - size, screen.y - size },
			{ screen.x + size, screen.y + size },
			IM_COL32(0, 0, 0, 220));
	}
}

// 枠の線の上にマウスがあるか。
//
// 取っ手は角と辺の中央だけなので、それ以外の線の上でも
// つかめるようにして、区画ごと動かせるようにする
bool EditorUI::IsOnAreaEdge(
	const Camera2D& camera,
	const DirectX::XMFLOAT2 mouse,
	const int areaIndex) const
{
	if (!IsEditMode() || !showAreas || isAreaToolActive)
	{
		return false;
	}

	if (areaIndex < 0 || areaIndex >= StageAreas::Count())
	{
		return false;
	}

	const StageAreas::Area& area = StageAreas::areas[areaIndex];

	const DirectX::XMFLOAT2 cam = camera.GetPosition();

	// 画面では +Y が下なので、左上 =(minX, maxY)、右下 =(maxX, minY)
	const ImVec2 topLeft = WorldToScreen({ area.minX, area.maxY }, cam, false);
	const ImVec2 bottomRight =
		WorldToScreen({ area.maxX, area.minY }, cam, false);

	const float left = (std::min)(topLeft.x, bottomRight.x);
	const float right = (std::max)(topLeft.x, bottomRight.x);
	const float top = (std::min)(topLeft.y, bottomRight.y);
	const float bottom = (std::max)(topLeft.y, bottomRight.y);

	constexpr float grab = 6.f;

	// 枠の外側へ大きく外れていたら見ない
	if (mouse.x < left - grab || mouse.x > right + grab ||
		mouse.y < top - grab || mouse.y > bottom + grab)
	{
		return false;
	}

	const bool isNearSide =
		std::abs(mouse.x - left) <= grab ||
		std::abs(mouse.x - right) <= grab;

	const bool isNearTopBottom =
		std::abs(mouse.y - top) <= grab ||
		std::abs(mouse.y - bottom) <= grab;

	return isNearSide || isNearTopBottom;
}

// 枠の線をクリックされたエリアを探す。無ければ -1。
//
// 今選んでいるエリアを先に見る。枠どうしが重なっている所で、
// つかんでいたエリアが勝手に切り替わらないようにするため
int EditorUI::PickAreaEdge(
	const Camera2D& camera,
	const DirectX::XMFLOAT2 mouse) const
{
	if (IsOnAreaEdge(camera, mouse, selectedArea))
	{
		return selectedArea;
	}

	for (int i = 0; i < StageAreas::Count(); ++i)
	{
		if (i == selectedArea)
		{
			continue;
		}

		if (IsOnAreaEdge(camera, mouse, i))
		{
			return i;
		}
	}

	return -1;
}

// 大きさを変えずに、区画ごと動かす
void EditorUI::MoveArea(
	const Camera2D& camera,
	const DirectX::XMFLOAT2 mouse)
{
	if (selectedArea < 0 || selectedArea >= StageAreas::Count())
	{
		return;
	}

	StageAreas::Area& area = StageAreas::areas[selectedArea];

	const DirectX::XMFLOAT2 cam = camera.GetPosition();
	const DirectX::XMFLOAT2 world = ScreenToWorld(mouse, cam, false);

	const ImGuiIO& io = ImGui::GetIO();

	const auto snap = [&](const float value)
		{
			if (!isGridEnabled || io.KeyAlt || gridSize <= 0.f)
			{
				return value;
			}

			return std::round(value / gridSize) * gridSize;
		};

	// 大きさは変えたくないので、先に覚えてから動かす
	const float width = area.Width();
	const float height = area.Height();

	const float newMinX = snap(world.x - areaMoveGrab.x);
	const float newMinY = snap(world.y - areaMoveGrab.y);

	area.minX = newMinX;
	area.maxX = newMinX + width;
	area.minY = newMinY;
	area.maxY = newMinY + height;
}

// マウスの下にあるエリアの取っ手を探す。無ければ -1
int EditorUI::PickAreaHandle(
	const Camera2D& camera,
	const DirectX::XMFLOAT2 mouse) const
{
	if (!IsEditMode() || !showAreas || isAreaToolActive)
	{
		return -1;
	}

	if (selectedArea < 0 || selectedArea >= StageAreas::Count())
	{
		return -1;
	}

	const StageAreas::Area& area = StageAreas::areas[selectedArea];

	const DirectX::XMFLOAT2 boxMin{ area.minX, area.minY };
	const DirectX::XMFLOAT2 boxMax{ area.maxX, area.maxY };

	const DirectX::XMFLOAT2 cam = camera.GetPosition();

	for (int i = 0; i < 8; ++i)
	{
		const ImVec2 screen = WorldToScreen(
			ColliderHandlePos(boxMin, boxMax, i), cam, false);

		if (std::abs(screen.x - mouse.x) <= colliderHandleGrab &&
			std::abs(screen.y - mouse.y) <= colliderHandleGrab)
		{
			return i;
		}
	}

	return -1;
}

// つかんだ辺をマウスの位置まで動かす。
// マス目に合わせる（Alt を押している間は合わせない）
void EditorUI::ResizeArea(
	const Camera2D& camera,
	const DirectX::XMFLOAT2 mouse)
{
	if (selectedArea < 0 || selectedArea >= StageAreas::Count())
	{
		return;
	}

	StageAreas::Area& area = StageAreas::areas[selectedArea];

	const DirectX::XMFLOAT2 cam = camera.GetPosition();
	const DirectX::XMFLOAT2 world = ScreenToWorld(mouse, cam, false);

	int dirX = 0;
	int dirY = 0;
	ColliderHandleDirs(areaHandle, dirX, dirY);

	const ImGuiIO& io = ImGui::GetIO();

	const auto snap = [&](const float value)
		{
			if (!isGridEnabled || io.KeyAlt || gridSize <= 0.f)
			{
				return value;
			}

			return std::round(value / gridSize) * gridSize;
		};

	// 1 マスより小さくはしない
	const float least = gridSize > 0.f ? gridSize : 1.f;

	if (dirX < 0)
	{
		area.minX = (std::min)(snap(world.x), area.maxX - least);
	}
	else if (dirX > 0)
	{
		area.maxX = (std::max)(snap(world.x), area.minX + least);
	}

	if (dirY < 0)
	{
		area.minY = (std::min)(snap(world.y), area.maxY - least);
	}
	else if (dirY > 0)
	{
		area.maxY = (std::max)(snap(world.y), area.minY + least);
	}
}

// 選択中のオブジェクトのコライダーに、つかめる取っ手を描く。
//
// 「当たり判定を表示」が入っているときだけ出す。
// 常に出すと、オブジェクトを動かしたいだけのときに邪魔になる
void EditorUI::DrawColliderHandles(Camera2D& camera)
{
	if (!IsEditMode() || !showColliders || selectedObject == nullptr)
	{
		return;
	}

	DirectX::XMFLOAT2 boxMin;
	DirectX::XMFLOAT2 boxMax;

	if (!GetColliderWorldBox(*selectedObject, boxMin, boxMax))
	{
		return;
	}

	const DirectX::XMFLOAT2 cam = camera.GetPosition();
	const bool isScreenSpace = IsObjectScreenSpace(*selectedObject);

	ImDrawList* drawList = ImGui::GetForegroundDrawList();

	for (int i = 0; i < 8; ++i)
	{
		const ImVec2 screen = WorldToScreen(
			ColliderHandlePos(boxMin, boxMax, i), cam, isScreenSpace);

		const bool isHeld = isColliderResizing && colliderHandle == i;

		const ImU32 fill = isHeld
			? IM_COL32(255, 255, 255, 255)
			: IM_COL32(80, 220, 255, 230);

		constexpr float size = 4.f;

		drawList->AddRectFilled(
			{ screen.x - size, screen.y - size },
			{ screen.x + size, screen.y + size },
			fill);

		drawList->AddRect(
			{ screen.x - size, screen.y - size },
			{ screen.x + size, screen.y + size },
			IM_COL32(0, 0, 0, 220));
	}
}

// マウスの下にある取っ手を探す。無ければ -1
int EditorUI::PickColliderHandle(
	GameObject& obj,
	Camera2D& camera,
	const DirectX::XMFLOAT2 mouse)
{
	if (!showColliders)
	{
		return -1;
	}

	DirectX::XMFLOAT2 boxMin;
	DirectX::XMFLOAT2 boxMax;

	if (!GetColliderWorldBox(obj, boxMin, boxMax))
	{
		return -1;
	}

	const DirectX::XMFLOAT2 cam = camera.GetPosition();
	const bool isScreenSpace = IsObjectScreenSpace(obj);

	for (int i = 0; i < 8; ++i)
	{
		const ImVec2 screen = WorldToScreen(
			ColliderHandlePos(boxMin, boxMax, i), cam, isScreenSpace);

		if (std::abs(screen.x - mouse.x) <= colliderHandleGrab &&
			std::abs(screen.y - mouse.y) <= colliderHandleGrab)
		{
			return i;
		}
	}

	return -1;
}

// 選択中のオブジェクトの見た目の四隅と辺の中点に、大きさを変える取っ手を描く。
// 当たり判定の取っ手（水色）と見分けられるよう、こちらは橙色にする
void EditorUI::DrawObjectHandles(Camera2D& camera)
{
	if (!IsEditMode() || selectedObject == nullptr)
	{
		return;
	}

	DirectX::XMFLOAT2 boxMin;
	DirectX::XMFLOAT2 boxMax;

	if (!GetObjectWorldBox(*selectedObject, boxMin, boxMax))
	{
		return;
	}

	const DirectX::XMFLOAT2 cam = camera.GetPosition();
	const bool isScreenSpace = IsObjectScreenSpace(*selectedObject);

	ImDrawList* drawList = ImGui::GetForegroundDrawList();

	for (int i = 0; i < 8; ++i)
	{
		const ImVec2 screen = WorldToScreen(
			ColliderHandlePos(boxMin, boxMax, i), cam, isScreenSpace);

		const bool isHeld = isObjectResizing && objectHandle == i;

		const ImU32 fill = isHeld
			? IM_COL32(255, 255, 255, 255)
			: IM_COL32(255, 170, 60, 230);

		constexpr float size = 4.f;

		drawList->AddRectFilled(
			{ screen.x - size, screen.y - size },
			{ screen.x + size, screen.y + size },
			fill);

		drawList->AddRect(
			{ screen.x - size, screen.y - size },
			{ screen.x + size, screen.y + size },
			IM_COL32(0, 0, 0, 220));
	}
}

// マウスの下にある、オブジェクトの大きさの取っ手を探す。無ければ -1
int EditorUI::PickObjectHandle(
	GameObject& obj,
	Camera2D& camera,
	const DirectX::XMFLOAT2 mouse)
{
	DirectX::XMFLOAT2 boxMin;
	DirectX::XMFLOAT2 boxMax;

	if (!GetObjectWorldBox(obj, boxMin, boxMax))
	{
		return -1;
	}

	const DirectX::XMFLOAT2 cam = camera.GetPosition();
	const bool isScreenSpace = IsObjectScreenSpace(obj);

	for (int i = 0; i < 8; ++i)
	{
		const ImVec2 screen = WorldToScreen(
			ColliderHandlePos(boxMin, boxMax, i), cam, isScreenSpace);

		if (std::abs(screen.x - mouse.x) <= colliderHandleGrab &&
			std::abs(screen.y - mouse.y) <= colliderHandleGrab)
		{
			return i;
		}
	}

	return -1;
}

// つかんだ辺をマウスの位置まで動かし、反対側の辺は動かさずに大きさを変える。
// 辺はマス目に合わせる（Alt を押している間は合わせない）
void EditorUI::ResizeObject(
	GameObject& obj,
	Camera2D& camera,
	const DirectX::XMFLOAT2 mouse)
{
	DirectX::XMFLOAT2 boxMin;
	DirectX::XMFLOAT2 boxMax;

	if (!GetObjectWorldBox(obj, boxMin, boxMax))
	{
		return;
	}

	const bool isScreenSpace = IsObjectScreenSpace(obj);
	const DirectX::XMFLOAT2 world =
		ScreenToWorld(mouse, camera.GetPosition(), isScreenSpace);

	int dirX = 0;
	int dirY = 0;
	ColliderHandleDirs(objectHandle, dirX, dirY);

	const ImGuiIO& io = ImGui::GetIO();
	const bool useSnap = isGridEnabled && !io.KeyAlt && !isScreenSpace && gridSize > 0.f;

	const auto snap = [&](const float value)
		{
			return useSnap ? std::round(value / gridSize) * gridSize : value;
		};

	// マス目に合わせているときは 1 マスより小さくしない。
	// 合わせていないときも、0 にするとつかめなくなるので少しは残す
	const float least = useSnap ? gridSize : 4.f;

	if (dirX < 0)
	{
		boxMin.x = (std::min)(snap(world.x), boxMax.x - least);
	}
	else if (dirX > 0)
	{
		boxMax.x = (std::max)(snap(world.x), boxMin.x + least);
	}

	if (dirY < 0)
	{
		boxMin.y = (std::min)(snap(world.y), boxMax.y - least);
	}
	else if (dirY > 0)
	{
		boxMax.y = (std::max)(snap(world.y), boxMin.y + least);
	}

	TransformComponent* transform = obj.GetTransform();
	const DirectX::XMFLOAT3 pos = transform->GetPosition();
	const DirectX::XMFLOAT3 scale = transform->GetScale();

	// 左右・上下の反転はスケールの符号で表しているので、符号は残す
	const float signX = scale.x < 0.f ? -1.f : 1.f;
	const float signY = scale.y < 0.f ? -1.f : 1.f;

	transform->SetScale({
		(boxMax.x - boxMin.x) * signX,
		(boxMax.y - boxMin.y) * signY,
		scale.z
		});

	transform->SetPosition({
		(boxMin.x + boxMax.x) * 0.5f,
		(boxMin.y + boxMax.y) * 0.5f,
		pos.z
		});

	// 当たり判定はスケールに対する比率なので、見た目と一緒に大きさが変わる。
	// 慣性モーメントはその大きさから決まるので、作り直す
	auto* col = obj.GetComponent<BoxCollider2D>();
	auto* rb = obj.GetComponent<Rigidbody2DComponent>();

	if (col != nullptr && rb != nullptr)
	{
		rb->SetInertia(col->ComputeInertia(rb->GetMass()));
	}

	WakeObjRb(obj, true);
}

// つかんだ辺をマウスの位置まで動かし、比率へ戻して書き込む
void EditorUI::ResizeCollider(
	GameObject& obj,
	Camera2D& camera,
	const DirectX::XMFLOAT2 mouse)
{
	auto* col = obj.GetComponent<BoxCollider2D>();

	DirectX::XMFLOAT2 boxMin;
	DirectX::XMFLOAT2 boxMax;

	if (col == nullptr || !GetColliderWorldBox(obj, boxMin, boxMax))
	{
		return;
	}

	const DirectX::XMFLOAT2 cam = camera.GetPosition();
	const DirectX::XMFLOAT2 world =
		ScreenToWorld(mouse, cam, IsObjectScreenSpace(obj));

	int dirX = 0;
	int dirY = 0;
	ColliderHandleDirs(colliderHandle, dirX, dirY);

	constexpr float minSize = 2.f;

	if (dirX < 0)
	{
		boxMin.x = std::min(world.x, boxMax.x - minSize);
	}
	else if (dirX > 0)
	{
		boxMax.x = std::max(world.x, boxMin.x + minSize);
	}

	if (dirY < 0)
	{
		boxMin.y = std::min(world.y, boxMax.y - minSize);
	}
	else if (dirY > 0)
	{
		boxMax.y = std::max(world.y, boxMin.y + minSize);
	}

	// ワールドの矩形を、スケールに対する比率へ戻す
	const DirectX::XMFLOAT3 pos = obj.GetTransform()->GetPosition();
	const DirectX::XMFLOAT3 scale = obj.GetTransform()->GetScale();

	const float scaleX = std::abs(scale.x) < 0.0001f ? 1.f : scale.x;
	const float scaleY = std::abs(scale.y) < 0.0001f ? 1.f : scale.y;

	const float centerX = (boxMin.x + boxMax.x) * 0.5f;
	const float centerY = (boxMin.y + boxMax.y) * 0.5f;

	col->SetHalfExtents({
		(boxMax.x - boxMin.x) * 0.5f / std::abs(scaleX),
		(boxMax.y - boxMin.y) * 0.5f / std::abs(scaleY)
		});

	col->SetOffset({
		(centerX - pos.x) / scaleX,
		(centerY - pos.y) / scaleY
		});

	// 慣性モーメントはコライダーの大きさから決まるので、作り直す
	if (auto* rb = obj.GetComponent<Rigidbody2DComponent>())
	{
		rb->SetInertia(col->ComputeInertia(rb->GetMass()));
		rb->Wake();
	}
}

// ツールバーの中に出す保存ボタン
void EditorUI::DrawLayoutSave(SceneManager& sceneManager)
{
	Scene* scene = sceneManager.GetCurrScene();

	ImGui::BeginDisabled(!scene || mode != Mode::EDIT || sceneManager.IsTransitioning());
	if (ImGui::Button("シーンを保存"))
	{
		const SceneLayout::Result result = SceneLayout::Save(*scene, sceneManager.GetCurrSceneName());
		saveValid = result.valid;
		saveMessage = result.message;
	}

	ImGui::EndDisabled();
	if (mode != Mode::EDIT)
	{
		ImGui::SameLine();
		ImGui::TextDisabled("編集モードのみ");
	}

	const auto drawStatus = [](bool isValid, const std::string& logMessage, bool highlight = false)
		{
			ImVec4 color = { 1.f, 0.4f, 0.4f, 1.f };

			if (isValid)
			{
				if (highlight)
				{
					color = { 0.4f, 0.9f, 0.4f, 1.f };
				}
				else
				{
					color = ImGui::GetStyle().Colors[ImGuiCol_TextDisabled];
				}
			}

			ImGui::PushStyleColor(ImGuiCol_Text, color);
			ImGui::TextWrapped("%s", logMessage.c_str());
			ImGui::PopStyleColor();
		};

	const SceneLayout::Result& load = sceneManager.GetLastLayoutLoad();
	if (!load.message.empty())
	{
		drawStatus(load.valid && load.skippedCount == 0, load.message);
	}

	if (!saveMessage.empty())
	{
		drawStatus(saveValid, saveMessage, true);
	}
}

void EditorUI::DrawPrefabPalette(Scene& scene, const Camera2D& camera)
{
	(void)camera;

	// 1 つの項目の中で選べる見た目の違い（隠しブロックの「ふつう／ひび」など）。
	// 種類ごとに項目を並べるとパレットが長くなり、似たものを探しにくいので、
	// パレットには 1 つだけ出し、選んだあとに見た目を選ぶ
	struct PaletteVariant
	{
		const char* prefabName;
		const char* label;
		const wchar_t* iconPath;
	};

	static const PaletteVariant hiddenBlockVariants[] =
	{
		{ "hidden_block",         "ふつう", L"../../assets/tile_hidden.png" },
		{ "hidden_block_cracked", "ひび",   L"../../assets/tile_hidden_cracked.png" },
	};

	// 針は向きを見た目として選ぶ
	static const PaletteVariant spikeVariants[] =
	{
		{ "spike",       "床（上向き）",   L"../../assets/tile_spike.png" },
		{ "spike_down",  "天井（下向き）", L"../../assets/tile_spike_down.png" },
		{ "spike_right", "右向き",         L"../../assets/tile_spike_right.png" },
		{ "spike_left",  "左向き",         L"../../assets/tile_spike_left.png" },
	};

	// 重力つき：下に支えが無くなると落ちてくる（GravityBodyComponent）
	static const PaletteVariant breakableWallVariants[] =
	{
		{ "breakable_wall",         "ふつう", L"../../assets/tile_breakable.png" },
		{ "breakable_wall_gravity", "重力",   L"../../assets/tile_breakable_gravity.png" },
	};

	static const PaletteVariant springVariants[] =
	{
		{ "spring",         "ふつう", L"../../assets/tile_spring_icon.png" },
		{ "spring_gravity", "重力",   L"../../assets/tile_spring_gravity_icon.png" },
	};

	static const PaletteVariant fallingFloorVariants[] =
	{
		{ "falling_floor",      "ふつう", L"../../assets/tile_falling.png" },
		{ "falling_floor_fast", "速い",   L"../../assets/tile_falling_fast.png" },
	};

	static const PaletteVariant spikeTrapVariants[] =
	{
		{ "spike_trap",      "ふつう", L"../../assets/tile_spike_trap.png" },
		{ "spike_trap_fast", "速い",   L"../../assets/tile_spike_trap_fast.png" },
	};

	// パレットに並べるもの。ここに書いたものだけが出る
	struct PaletteEntry
	{
		const char* prefabName;
		const char* label;
		const wchar_t* iconPath;
		bool isRect;   // true：ドラッグした範囲に 1 つ置く（地形用）

		// 見た目を選べる項目だけ。prefabName・iconPath は使わず、選んでいる見た目のものを使う
		const PaletteVariant* variants = nullptr;
		int variantCount = 0;
	};

	static const PaletteEntry entries[] =
	{
		{ "platform",            "地面",           L"../../assets/tile_ground.png",    true  },
		{ "one_way_platform",    "片方向足場",     L"../../assets/tile_oneway.png",    true  },
		{ "falling_floor",       "消える床",       L"../../assets/tile_falling.png",   true,
			fallingFloorVariants, IM_ARRAYSIZE(fallingFloorVariants) },
		{ "breakable_wall",      "壊れる壁",       L"../../assets/tile_breakable.png", true,
			breakableWallVariants, IM_ARRAYSIZE(breakableWallVariants) },
		{ "hidden_block",        "隠しブロック",   L"../../assets/tile_hidden.png",    true,
			hiddenBlockVariants, IM_ARRAYSIZE(hiddenBlockVariants) },
		{ "spike",               "針",             L"../../assets/tile_spike.png",       true,
			spikeVariants, IM_ARRAYSIZE(spikeVariants) },
		{ "spike_trap",          "針の罠",         L"../../assets/tile_spike_trap.png",  true,
			spikeTrapVariants, IM_ARRAYSIZE(spikeTrapVariants) },
		{ "checkpoint",          "旗（復帰地点）", L"../../assets/flag.png",           false },
		{ "acceleration_device", "加速装置",       L"../../assets/tile_boost.png",     false },
		// アイコンは待機の 1 コマ（tile_spring.png は 3 コマ横並びなので、そのままだと潰れて見える）
		{ "spring",              "ばね",           L"../../assets/tile_spring_icon.png", false,
			springVariants, IM_ARRAYSIZE(springVariants) },
		{ "spring_right",        "ばね（右へ）",   L"../../assets/tile_spring_right_icon.png", false },
		{ "spring_left",         "ばね（左へ）",   L"../../assets/tile_spring_left_icon.png", false },
		// アイコンは 1 コマ目（tile_dash_orb.png は 4 コマ横並び）
		{ "dash_orb",            "ダッシュのオーブ", L"../../assets/tile_dash_orb_icon.png", false },
		{ "dash_shrine",         "オーブの台座",   L"../../assets/tile_dash_shrine.png", false },
		{ "tutorial_sign",       "チュートリアル", L"../../assets/tile_tutorial_icon.png", false },
		{ "goal",                "ゴール",         L"../../assets/tile_goal.png",      false },
		{ "start_point",         "スタート地点",   L"../../assets/tile_start.png",     false },
		{ "demo_wall",           "デモ版の行き止まり", L"../../assets/tile_demo_wall.png", true },
		{ "key",                 "鍵",             L"../../assets/tile_key.png",       false },
		// 扉は縦に積んで使うので、ドラッグで並べられるようにする
		{ "door",                "扉（鍵で開く）", L"../../assets/tile_door.png",      true },
	};

	// 絵を読み込むための Renderer を、シーンの中のオブジェクトから借りる
	Renderer* renderer = nullptr;

	for (const auto& object : scene.GetObjects())
	{
		renderer = &object->GetRenderer();
		break;
	}

	ImGui::SetNextWindowSize({ 230.f, 420.f }, ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowPos({ 10.f, 420.f }, ImGuiCond_FirstUseEver);

	if (ImGui::Begin("パレット"))
	{
		const bool canPlace = mode == Mode::EDIT;

		ImGui::Checkbox("グリッドスナップ", &isGridEnabled);
		ImGui::SameLine();
		ImGui::TextDisabled("%.0fpx", gridSize);

		ImGui::Checkbox("当たり判定を表示", &showColliders);
		ImGui::Checkbox("カメラ描画範囲を表示", &showCameraView);
		ImGui::Checkbox("隠しブロックを表示", &showHiddenBlocks);
		ImGui::Checkbox("前回のプレイの軌跡を表示", &showPlayTrail);

		ImGui::Text("表示倍率 %.2f 倍", 1.f / editorViewRange);
		ImGui::SameLine();

		if (ImGui::SmallButton("戻す"))
		{
			editorViewRange = 1.f;
		}

		ImGui::Separator();

		if (!canPlace)
		{
			ImGui::TextDisabled("編集モードのみ配置できます");
		}
		else
		{
			ImGui::TextDisabled("選んでから画面をドラッグ");
			ImGui::TextDisabled("Esc で放す");
		}

		ImGui::Separator();

		ImGui::BeginDisabled(!canPlace);

		constexpr float iconSize = 32.f;

		// 消しゴム：選ぶと左ドラッグで消せる（右ドラッグはカメラ移動のまま）
		if (ImGui::Selectable("消しゴム", isEraser, 0, ImVec2(0.f, iconSize)))
		{
			CancelRectTool();
			brushPrefab.clear();
			isEraser = !isEraser;
			hasPaintedCell = false;
		}

		// 範囲消しゴム：ドラッグした四角の中にあるものをまとめて消す
		if (ImGui::Selectable(
			"範囲消しゴム", isRectEraser, 0, ImVec2(0.f, iconSize)))
		{
			const bool wasActive = isRectEraser;

			CancelBrush();
			CancelRectTool();

			isRectEraser = !wasActive;
		}

		if (isRectEraser)
		{
			ImGui::TextColored(
				{ 1.f, 0.5f, 0.5f, 1.f },
				"ドラッグした範囲のものをまとめて消します（Escでやめる）");
			ImGui::TextDisabled("Ctrl+Z で一度に戻せます");
		}

		ImGui::Separator();

		// 見た目を選べる項目で、最後に選んだ見た目。項目を選び直したときにそれを使う
		static int chosenVariants[IM_ARRAYSIZE(entries)] = {};

		for (int i = 0; i < IM_ARRAYSIZE(entries); ++i)
		{
			const PaletteEntry& entry = entries[i];

			ImGui::PushID(i);

			// 見た目を選べる項目は、選んでいる見た目のプレハブと絵を使う
			const char* prefabName = entry.prefabName;
			const wchar_t* iconPath = entry.iconPath;
			bool isSelected = false;

			if (entry.variants != nullptr)
			{
				const std::string& current = entry.isRect ? rectPrefab : brushPrefab;

				for (int v = 0; v < entry.variantCount; ++v)
				{
					if (current == entry.variants[v].prefabName)
					{
						isSelected = true;
						chosenVariants[i] = v;
					}
				}

				prefabName = entry.variants[chosenVariants[i]].prefabName;
				iconPath = entry.variants[chosenVariants[i]].iconPath;
			}
			else
			{
				isSelected = entry.isRect
					? rectPrefab == entry.prefabName
					: brushPrefab == entry.prefabName;
			}

			// ゲーム中と同じ絵を並べる
			if (renderer != nullptr)
			{
				ID3D11ShaderResourceView* icon =
					TextureCache::Load(*renderer, iconPath);

				if (icon != nullptr)
				{
					ImGui::Image(
						(ImTextureID)(intptr_t)icon,
						ImVec2(iconSize, iconSize));

					ImGui::SameLine();
				}
			}

			// 置くものを選ぶ（選んでいたら放す）。見た目を選び直すときにも使う
			const auto choosePrefab = [&](const char* name, const bool deselect)
				{
					if (entry.isRect)
					{
						CancelBrush();
						isRectEraser = false;
						rectPrefab = deselect ? std::string{} : name;
						isRectDragging = false;
					}
					else
					{
						CancelRectTool();
						isEraser = false;
						brushPrefab = deselect ? std::string{} : name;
						hasPaintedCell = false;
					}
				};

			if (ImGui::Selectable(entry.label, isSelected, 0, ImVec2(0.f, iconSize)))
			{
				choosePrefab(prefabName, isSelected);
			}

			// 選んでいる間だけ、その下に見た目の選択肢を出す
			if (entry.variants != nullptr && isSelected)
			{
				constexpr float variantIconSize = 24.f;

				ImGui::Indent();

				for (int v = 0; v < entry.variantCount; ++v)
				{
					const PaletteVariant& variant = entry.variants[v];

					ImGui::PushID(v);

					if (renderer != nullptr)
					{
						if (ID3D11ShaderResourceView* icon =
							TextureCache::Load(*renderer, variant.iconPath))
						{
							ImGui::Image(
								(ImTextureID)(intptr_t)icon,
								ImVec2(variantIconSize, variantIconSize));

							ImGui::SameLine();
						}
					}

					if (ImGui::Selectable(
						variant.label, chosenVariants[i] == v, 0, ImVec2(0.f, variantIconSize)))
					{
						chosenVariants[i] = v;
						choosePrefab(variant.prefabName, false);
					}

					ImGui::PopID();
				}

				ImGui::Unindent();
			}

			ImGui::PopID();
		}

		ImGui::EndDisabled();
	}

	ImGui::End();
}

void EditorUI::DrawDebug(PhysicsSystem& physics, RenderSystem& render)
{
	const PhysicsSystem::DebugStats& s = physics.GetDebugStats();
	const int steps = physics.ConsumeStepCount();

	ImGui::Begin("Physics Stats");

	ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);
	ImGui::Text("Physics steps this frame: %d", steps);

	ImGui::SeparatorText("Counts");
	ImGui::Text("Bodies:          %d", s.bodies);
	ImGui::Text("Grid cells:      %d", s.gridCells);
	ImGui::Text("Max per cell:    %d", s.maxPerCell);
	ImGui::Text("Raw pair checks: %d", s.rawPairChecks);
	ImGui::Text("Candidate pairs: %d", s.candidatePairs);
	ImGui::Text("Overlaps:        %d", s.overlaps);
	ImGui::Text("Contacts:        %d", s.contacts);

	ImGui::SeparatorText("Time per step (ms)");
	ImGui::Text("Integrate:       %.3f", s.integrateMs);
	ImGui::Text("Broad phase:     %.3f", s.broadPhaseMs);
	ImGui::Text("Narrow phase:    %.3f", s.narrowPhaseMs);
	ImGui::Text("Solve:           %.3f", s.solveMs);
	ImGui::Text("Positions:       %.3f", s.positionMs);
	ImGui::Text("Sleep + events:  %.3f", s.sleepAndEventsMs);
	ImGui::Text("Total:           %.3f", s.totalMs);

	ImGui::SeparatorText("Culling");
	ImGui::Text("Drawn: %d", render.GetDrawnSpriteCount());
	ImGui::Text("Culled: %d", render.GetCulledSpriteCount());

	ImGui::End();
}

// マウスホイールで画面に映る広さを変える
void EditorUI::HandleCamZoom()
{
	if (!IsEditMode())
	{
		return;
	}

	const ImGuiIO& io = ImGui::GetIO();

	if (io.WantCaptureMouse || io.MouseWheel == 0.f)
	{
		return;
	}

	// 手前に回すと拡大（映る範囲が狭くなる）
	editorViewRange *= std::pow(1.12f, -io.MouseWheel);

	if (editorViewRange < 0.25f) { editorViewRange = 0.25f; }
	if (editorViewRange > 6.0f) { editorViewRange = 6.0f; }

	g_viewRange = editorViewRange;
}

void EditorUI::HandleCamPan(Camera2D& camera)
{
	if (!IsEditMode())
	{
		isPanning = false;
		return;
	}

	const ImGuiIO& io = ImGui::GetIO();

	if (!io.WantCaptureMouse && ImGui::IsMouseClicked(ImGuiMouseButton_Right))
	{
		isPanning = true;
	}

	if (!isPanning)
	{
		return;
	}

	if (!ImGui::IsMouseDown(ImGuiMouseButton_Right))
	{
		isPanning = false;
		return;
	}

	const DirectX::XMFLOAT2 ratio = LogicPerClientPixel();

	camera.Move({
		-io.MouseDelta.x * ratio.x * editorViewRange,
		io.MouseDelta.y * ratio.y * editorViewRange
		});
}

GameObject* EditorUI::Pick(Scene& scene, const Camera2D& camera, const DirectX::XMFLOAT2 mousePosScreen)
{
	const DirectX::XMFLOAT2 camPos = camera.GetPosition();
	std::vector<GameObject*> candidates;
	for (auto& obj : scene.GetObjects())
	{
		candidates.push_back(obj.get());
	}

	// 見た目のないオブジェクト（コライダーだけの地形など）は常に最優先。
	// その中では小さいものを優先して、大きいコライダーの中にある小さいものも選べるようにする
	// それ以外は手前のもの優先：レイヤーが上 → ソート順が上
	std::ranges::stable_sort(candidates, [](GameObject* a, GameObject* b)
		{
			const bool isEmptyA = IsEmptyObject(*a);
			const bool isEmptyB = IsEmptyObject(*b);

			if (isEmptyA != isEmptyB)
			{
				return isEmptyA;
			}

			if (isEmptyA)
			{
				const DirectX::XMFLOAT3 scaleA = a->GetTransform()->GetScale();
				const DirectX::XMFLOAT3 scaleB = b->GetTransform()->GetScale();
				return std::abs(scaleA.x * scaleA.y) < std::abs(scaleB.x * scaleB.y);
			}

			auto* animA = a->GetComponent<AnimatorComponent>();
			auto* animB = b->GetComponent<AnimatorComponent>();

			const int layerA = animA ? static_cast<int>(animA->GetRenderLayer()) : 0;
			const int layerB = animB ? static_cast<int>(animB->GetRenderLayer()) : 0;

			if (layerA != layerB)
			{
				return layerA > layerB;
			}

			const int orderA = animA ? animA->GetSortOrder() : 0;
			const int orderB = animB ? animB->GetSortOrder() : 0;
			return orderA > orderB;
		});

	for (int pass = 0; pass < 2; pass++)
	{
		const bool checkScreenSpace = pass == 0;

		for (const auto obj : candidates)
		{
			const bool isScreenSpace = IsObjectScreenSpace(*obj);
			if (isScreenSpace != checkScreenSpace)
			{
				continue;
			}

			if (ObjHitTest(*obj, ScreenToWorld(mousePosScreen, camPos, isScreenSpace)))
			{
				return obj;
			}
		}
	}

	return nullptr;
}

void EditorUI::EnterPlayMode(SceneManager& sceneManager)
{
	Scene* scene = sceneManager.GetCurrScene();
	if (!scene || sceneManager.IsTransitioning())
	{
		return;
	}

	const std::string sceneName = sceneManager.GetCurrSceneName();
	const SceneLayout::Result& load = sceneManager.GetLastLayoutLoad();

	const bool hasLayoutObj = std::ranges::any_of(scene->GetObjects(), [scene](const auto& obj)
		{
			return obj->IsLayoutObject() && !scene->IsPendingDestroy(obj.get());
		});

	if (!load.valid || load.skippedCount > 0)
	{
		saveValid = false;
		saveMessage = "自動保存をスキップ（" + sceneName + "）：読み込みエラー／スキップがあるため、ファイルを上書きしません";
	}
	else if (load.fileFound || hasLayoutObj)
	{
		const SceneLayout::Result result = SceneLayout::Save(*scene, sceneName);
		saveValid = result.valid;
		saveMessage = result.message;

		if (!result.valid)
		{
			return;
		}
	}

	ClearHistory();
	CancelRectTool();

	// 軌跡は「いちばん最近のプレイ」だけ残す。前のプレイと混ざると見分けられない
	playTrail.clear();
	playTrailTimer = 0.f;

	playModeStartScene = sceneName;
	mode = Mode::PLAY;

	// プレイ中はエディターを出しっぱなしにしない。F1 で戻せる
	isVisible = false;

	isPaused = false;
	stepRequested = false;
	isDragging = false;
	isPanning = false;
	selectedObject = nullptr;

	sceneManager.RequestChange(sceneName);
}

void EditorUI::SwitchLook(SceneManager& sceneManager, const int look)
{
	Scene* scene = sceneManager.GetCurrScene();
	if (!scene || sceneManager.IsTransitioning() || look == Look::current)
	{
		return;
	}

	// 今の見た目のステージを先に保存する。保存せずに切り替えると、
	// 読み直したときに編集した分が消える。
	// 保存の条件は EnterPlayMode と同じ（読み込みに失敗したファイルは上書きしない）
	const std::string sceneName = sceneManager.GetCurrSceneName();
	const SceneLayout::Result& load = sceneManager.GetLastLayoutLoad();

	const bool hasLayoutObj = std::ranges::any_of(scene->GetObjects(), [scene](const auto& obj)
		{
			return obj->IsLayoutObject() && !scene->IsPendingDestroy(obj.get());
		});

	if (!load.valid || load.skippedCount > 0)
	{
		saveValid = false;
		saveMessage = "見た目を切り替えられません（" + sceneName + "）：読み込みエラー／スキップがあるため、ファイルを上書きできません";
		return;
	}

	if (load.fileFound || hasLayoutObj)
	{
		const SceneLayout::Result result = SceneLayout::Save(*scene, sceneName);
		saveValid = result.valid;
		saveMessage = result.message;

		if (!result.valid)
		{
			return;
		}
	}

	Look::current = look;
	Look::Save();

	// 別のステージになるので、選択や履歴は持ち越さない
	ClearHistory();
	CancelRectTool();
	CancelBrush();
	selectedObject = nullptr;
	selectedArea = -1;
	isDragging = false;

	// 別のステージの軌跡なので、残しても意味がない
	playTrail.clear();

	// 作り直すと、新しい見た目のファイル（無ければ見た目１のファイル）を読む
	sceneManager.RequestChange(sceneName);
}

void EditorUI::EnterEditMode(SceneManager& sceneManager)
{
	if (sceneManager.IsTransitioning())
	{
		return;
	}

	ClearHistory();
	CancelRectTool();

	mode = Mode::EDIT;
	isPaused = false;
	stepRequested = false;
	isDragging = false;
	isPanning = false;
	selectedObject = nullptr;
	selectPlayerOnNextDraw = true;

	// 編集するのは「今画面に出ているシーン」を優先する。
	//
	// 以前は playModeStartScene（プレイを始めたシーン）を優先していたが、
	// タイトル画面で一度プレイモードへ戻るとそれが "Title" になり、
	// そのあとゲーム中に F1 を押すとタイトルへ戻されていた。
	//
	// ただしタイトルやリザルトのように編集する地形を持たないシーンなら、
	// プレイを始めたシーンへ戻る。
	//（死んでリザルトへ行ったあとでも、編集していたステージへ戻れる）
	const std::string currScene = sceneManager.GetCurrSceneName();

	const bool currSceneIsEditable =
		sceneManager.GetLastLayoutLoad().fileFound;

	std::string tgtScene;

	if (currSceneIsEditable || !sceneManager.IsRegistered(playModeStartScene))
	{
		tgtScene = currScene;
	}
	else
	{
		tgtScene = playModeStartScene;
	}

	sceneManager.RequestChange(tgtScene);
}

// ===== グリッド・矩形ツール =====

bool EditorUI::IsRectPrefab(const std::string& prefabName) const
{
	return std::ranges::find(rectPrefabNames, prefabName) != rectPrefabNames.end();
}

void EditorUI::HandleRectTool(Scene& scene, const Camera2D& camera)
{
	const ImGuiIO& io = ImGui::GetIO();

	// Esc：ドラッグ中ならキャンセル、そうでなければツール解除
	if (!io.WantTextInput && ImGui::IsKeyPressed(ImGuiKey_Escape, false))
	{
		if (isRectDragging)
		{
			isRectDragging = false;
		}
		else
		{
			CancelRectTool();
		}

		return;
	}

	const DirectX::XMFLOAT2 mouseWorld = ScreenToWorld({ io.MousePos.x, io.MousePos.y }, camera.GetPosition(), false);

	if (!io.WantCaptureMouse && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
	{
		isRectDragging = true;
		rectDragStart = mouseWorld;
		return;
	}

	if (!isRectDragging || ImGui::IsMouseDown(ImGuiMouseButton_Left))
	{
		return;
	}

	// ボタンを離したら、ドラッグした範囲を 1 マスずつ敷き詰める
	isRectDragging = false;

	const GridRect rect = GetGridRect(rectDragStart, mouseWorld, gridSize);

	const int columns =
		static_cast<int>(std::lround((rect.max.x - rect.min.x) / gridSize));
	const int rows =
		static_cast<int>(std::lround((rect.max.y - rect.min.y) / gridSize));

	// 一度に置きすぎないように上限を設ける
	constexpr int maxCells = 400;

	if (columns <= 0 || rows <= 0 || columns * rows > maxCells)
	{
		return;
	}

	// 範囲消しゴム：四角の中に入っているものをまとめて消す
	if (isRectEraser)
	{
		EraseInRect(scene, rect.min, rect.max);
		return;
	}

	// 横に並べたときに 1 枚の板としてつながってほしいものは、
	// マスごとに置かず 1 行をまとめて 1 つのオブジェクトにする。
	// 落ちる床をバラバラに置くと、一枚ずつ別々に落ちてしまうため
	const bool isWideObject =
		rectPrefab == "falling_floor" || rectPrefab == "falling_floor_fast";

	if (isWideObject)
	{
		const float centerX = (rect.min.x + rect.max.x) * 0.5f;
		const float width = gridSize * static_cast<float>(columns);

		for (int row = 0; row < rows; ++row)
		{
			const float centerY =
				rect.min.y + (static_cast<float>(row) + 0.5f) * gridSize;

			// 1 行ぶんのマスを先に空ける。
			// 1 枚の板になるので、途中に同じ種類が残っていると繋がらない
			bool rowBlocked = false;

			for (int column = 0; column < columns; ++column)
			{
				const DirectX::XMFLOAT2 cellCenter = {
					rect.min.x + (static_cast<float>(column) + 0.5f) * gridSize,
					centerY
				};

				if (!PrepareCell(scene, cellCenter, rectPrefab))
				{
					rowBlocked = true;
				}
			}

			if (rowBlocked)
			{
				continue;
			}

			GameObject* obj =
				scene.InstantiateAsLayout(rectPrefab, { centerX, centerY, 1.f });

			if (obj == nullptr)
			{
				continue;
			}

			// 横はドラッグしたマス数、縦は 1 マス
			obj->GetTransform()->SetScale({ width, gridSize, 1.f });
			WakeObjRb(*obj, true);

			RecordCreate(*obj);
		}

		return;
	}

	for (int row = 0; row < rows; ++row)
	{
		for (int column = 0; column < columns; ++column)
		{
			const DirectX::XMFLOAT2 center = {
				rect.min.x + (static_cast<float>(column) + 0.5f) * gridSize,
				rect.min.y + (static_cast<float>(row) + 0.5f) * gridSize
			};

			// 別の種類が置いてあれば上書きする。同じ種類なら飛ばす
			if (!PrepareCell(scene, center, rectPrefab))
			{
				continue;
			}

			GameObject* obj =
				scene.InstantiateAsLayout(rectPrefab, { center.x, center.y, 1.f });

			if (obj == nullptr)
			{
				continue;
			}

			obj->GetTransform()->SetScale({ gridSize, gridSize, 1.f });
			WakeObjRb(*obj, true);

			RecordCreate(*obj);
		}
	}
}

// 四角の中に中心が入っているものをまとめて消す。
//
// 1 マスずつ探すと、1 マスより大きいもの（落ちる床など）を
// 何度も見つけてしまうので、オブジェクトの側から見る
void EditorUI::EraseInRect(
	Scene& scene,
	const DirectX::XMFLOAT2 rectMin,
	const DirectX::XMFLOAT2 rectMax)
{
	std::vector<GameObject*> targets;

	for (const auto& object : scene.GetObjects())
	{
		if (object == nullptr ||
			object->GetTag() == ObjectTag::PLAYER ||
			scene.IsPendingDestroy(object.get()))
		{
			continue;
		}

		// 背景のように当たり判定のないものは消さない
		if (object->GetComponent<BoxCollider2D>() == nullptr)
		{
			continue;
		}

		// プレハブ名がないもの（コードで直接作ったもの）は
		// 戻せないので消さない
		if (object->GetPrefabName().empty())
		{
			continue;
		}

		const DirectX::XMFLOAT3 position =
			object->GetTransform()->GetPosition();

		if (position.x < rectMin.x || position.x > rectMax.x ||
			position.y < rectMin.y || position.y > rectMax.y)
		{
			continue;
		}

		targets.push_back(object.get());
	}

	if (targets.empty())
	{
		return;
	}

	// ここからまとめて 1 回の操作として記録する
	BeginHistoryGroup();

	for (GameObject* target : targets)
	{
		RecordDestroy(*target);
		scene.Destroy(target);   // FlushPending で実際に消える

		if (selectedObject == target)
		{
			selectedObject = nullptr;
			isDragging = false;
		}
	}

	EndHistoryGroup();
}

void EditorUI::CancelRectTool()
{
	rectPrefab.clear();
	isRectEraser = false;
	isRectDragging = false;
}

void EditorUI::CancelBrush()
{
	brushPrefab.clear();
	isEraser = false;
	hasPaintedCell = false;
}

// パレットで選んだものを、マウスの指すマスに置く（ドラッグで続けて置ける）
void EditorUI::HandleBrush(Scene& scene, const Camera2D& camera)
{
	const ImGuiIO& io = ImGui::GetIO();

	// Esc で持っているものを放す
	if (!io.WantTextInput && ImGui::IsKeyPressed(ImGuiKey_Escape, false))
	{
		CancelBrush();
		return;
	}

	if (io.WantCaptureMouse || !ImGui::IsMouseDown(ImGuiMouseButton_Left))
	{
		hasPaintedCell = false;
		return;
	}

	const DirectX::XMFLOAT2 cam = camera.GetPosition();
	const DirectX::XMFLOAT2 mouseWorld = ScreenToWorld({ io.MousePos.x, io.MousePos.y }, cam, false);

	// いま指しているマス（マス番号）
	const DirectX::XMFLOAT2 cell = {
		std::floor(mouseWorld.x / gridSize),
		std::floor(mouseWorld.y / gridSize)
	};

	// 同じマスの上でドラッグしている間は 1 回しか処理しない
	if (hasPaintedCell && cell.x == paintedCell.x && cell.y == paintedCell.y)
	{
		return;
	}

	hasPaintedCell = true;
	paintedCell = cell;

	// 消しゴム：カーソルの下のものを消す
	if (isEraser)
	{
		GameObject* target = FindPlacedObjectAt(scene, mouseWorld);
		if (!target)
		{
			return;
		}

		RecordDestroy(*target);
		scene.Destroy(target); // FlushPending で実際に削除される

		if (selectedObject == target)
		{
			selectedObject = nullptr;
			isDragging = false;
		}

		return;
	}

	const DirectX::XMFLOAT2 center = { (cell.x + 0.5f) * gridSize, (cell.y + 0.5f) * gridSize };

	// 別の種類が置いてあれば上書きする。同じ種類なら何もしない
	if (!PrepareCell(scene, center, brushPrefab))
	{
		return;
	}

	GameObject* obj = scene.InstantiateAsLayout(brushPrefab, { center.x, center.y, 1.f });
	if (!obj)
	{
		return;
	}

	TransformComponent* transform = obj->GetTransform();
	const DirectX::XMFLOAT3 pos = transform->GetPosition();
	const DirectX::XMFLOAT2 snapped = SnapToGrid({ pos.x, pos.y }, transform->GetScale());
	transform->SetPosition({ snapped.x, snapped.y, pos.z });
	WakeObjRb(*obj, true);

	RecordCreate(*obj);
}

// 置こうとしているマスを空ける。
//
// 空なら何もせず true。
// 別の種類が置いてあれば、それを消してから true（上書き）。
// 同じ種類が置いてあれば false（置き直しても見た目が変わらないので、
// ドラッグ中に消しては置くのを繰り返さない）
bool EditorUI::PrepareCell(
	Scene& scene,
	const DirectX::XMFLOAT2 point,
	const std::string& prefabName)
{
	GameObject* existing = FindPlacedObjectAt(scene, point);

	if (existing == nullptr)
	{
		return true;
	}

	if (existing->GetPrefabName() == prefabName)
	{
		return false;
	}

	RecordDestroy(*existing);
	scene.Destroy(existing);   // FlushPending で実際に削除される

	if (selectedObject == existing)
	{
		selectedObject = nullptr;
		isDragging = false;
	}

	return true;
}

// カーソルの指すマスを光らせる
void EditorUI::DrawBrushPreview(const Camera2D& camera)
{
	if (!IsBrushActive())
	{
		return;
	}

	const ImGuiIO& io = ImGui::GetIO();
	if (io.WantCaptureMouse)
	{
		return;
	}

	const DirectX::XMFLOAT2 cam = camera.GetPosition();
	const DirectX::XMFLOAT2 mouseWorld = ScreenToWorld({ io.MousePos.x, io.MousePos.y }, cam, false);
	const GridRect rect = GetGridRect(mouseWorld, mouseWorld, gridSize);

	const ImVec2 screenMin = WorldToScreen({ rect.min.x, rect.max.y }, cam, false);
	const ImVec2 screenMax = WorldToScreen({ rect.max.x, rect.min.y }, cam, false);

	const ImU32 color = isEraser ? IM_COL32(255, 90, 90, 230) : IM_COL32(120, 255, 160, 230);

	ImDrawList* drawList = ImGui::GetForegroundDrawList();
	drawList->AddRectFilled(screenMin, screenMax, (color & 0x00FFFFFF) | 0x38000000);
	drawList->AddRect(screenMin, screenMax, color, 0.f, 0, 2.f);

	const std::string label = isEraser ? std::string("消しゴム") : brushPrefab;
	drawList->AddText({ screenMin.x, screenMin.y - ImGui::GetTextLineHeight() - 2.f }, color, label.c_str());
}

void EditorUI::DrawGrid(const Camera2D& camera)
{
	if (!IsEditMode() || (!isGridEnabled && !IsRectToolActive()))
	{
		return;
	}

	const ImGuiIO& io = ImGui::GetIO();
	const DirectX::XMFLOAT2 cam = camera.GetPosition();

	// 画面の四隅をワールドに変換して、見えている範囲だけ線を引く
	const DirectX::XMFLOAT2 topLeft = ScreenToWorld({ 0.f, 0.f }, cam, false);
	const DirectX::XMFLOAT2 bottomRight = ScreenToWorld({ io.DisplaySize.x, io.DisplaySize.y }, cam, false);

	const int firstX = static_cast<int>(std::floor(topLeft.x / gridSize));
	const int lastX = static_cast<int>(std::ceil(bottomRight.x / gridSize));
	const int firstY = static_cast<int>(std::floor(bottomRight.y / gridSize));
	const int lastY = static_cast<int>(std::ceil(topLeft.y / gridSize));

	// 線が多すぎるとき（gridSize を小さくした・将来ズームアウトした場合）は描かない
	if ((lastX - firstX) + (lastY - firstY) > 600)
	{
		return;
	}

	// 背景描画リスト：ゲーム画面の上、ImGui ウィンドウの下に描かれる
	ImDrawList* drawList = ImGui::GetBackgroundDrawList();
	const ImU32 lineColor = IM_COL32(255, 255, 255, 35);
	const ImU32 axisColor = IM_COL32(255, 255, 255, 100);

	for (int x = firstX; x <= lastX; ++x)
	{
		const float worldX = static_cast<float>(x) * gridSize;
		drawList->AddLine(WorldToScreen({ worldX, topLeft.y }, cam, false),
			WorldToScreen({ worldX, bottomRight.y }, cam, false),
			x == 0 ? axisColor : lineColor);
	}

	for (int y = firstY; y <= lastY; ++y)
	{
		const float worldY = static_cast<float>(y) * gridSize;
		drawList->AddLine(WorldToScreen({ topLeft.x, worldY }, cam, false),
			WorldToScreen({ bottomRight.x, worldY }, cam, false),
			y == 0 ? axisColor : lineColor);
	}
}

void EditorUI::DrawRectPreview(const Camera2D& camera)
{
	if (!IsRectToolActive())
	{
		return;
	}

	const ImGuiIO& io = ImGui::GetIO();
	if (io.WantCaptureMouse && !isRectDragging)
	{
		return;
	}

	const DirectX::XMFLOAT2 cam = camera.GetPosition();
	const DirectX::XMFLOAT2 mouseWorld = ScreenToWorld({ io.MousePos.x, io.MousePos.y }, cam, false);

	// ドラッグ前はカーソル位置の 1 マスを表示
	const GridRect rect = GetGridRect(isRectDragging ? rectDragStart : mouseWorld, mouseWorld, gridSize);

	// 画面上では +Y が下なので、左上 = (min.x, max.y)、右下 = (max.x, min.y)
	const ImVec2 screenMin = WorldToScreen({ rect.min.x, rect.max.y }, cam, false);
	const ImVec2 screenMax = WorldToScreen({ rect.max.x, rect.min.y }, cam, false);

	// 消すときは赤、置くときは水色
	const ImU32 fillColor = isRectEraser
		? IM_COL32(255, 90, 90, isRectDragging ? 60 : 30)
		: IM_COL32(80, 200, 255, isRectDragging ? 60 : 30);

	const ImU32 lineColor = isRectEraser
		? IM_COL32(255, 90, 90, 230)
		: IM_COL32(80, 200, 255, 230);

	ImDrawList* drawList = ImGui::GetForegroundDrawList();
	drawList->AddRectFilled(screenMin, screenMax, fillColor);
	drawList->AddRect(screenMin, screenMax, lineColor, 0.f, 0, 2.f);

	const int cellsX = static_cast<int>(std::lround((rect.max.x - rect.min.x) / gridSize));
	const int cellsY = static_cast<int>(std::lround((rect.max.y - rect.min.y) / gridSize));

	const std::string label =
		(isRectEraser ? std::string("範囲消しゴム") : rectPrefab) +
		"  " + std::to_string(cellsX) + " x " + std::to_string(cellsY);

	drawList->AddText({ screenMin.x, screenMin.y - ImGui::GetTextLineHeight() - 2.f }, lineColor,
		label.c_str());
}

// エリア（ステージの区画）とカメラの設定ウィンドウ
namespace
{
	// ゲージの右下の取っ手のつかみ範囲（画面のピクセル）
	constexpr float hudHandleGrab = 10.f;
}

bool EditorUI::HandleHudDrag()
{
	// ゲージを描いていないシーン（タイトルなど）では大きさが 0 のまま。
	// 編集モード以外で動かすと、プレイ中のクリックと取り合いになる
	if (!IsEditMode() || HudLayout::staminaGaugeSize.x <= 0.f)
	{
		isHudDragging = false;
		isHudResizing = false;
		return false;
	}

	// ゲージの位置は画面の論理ピクセル（1920×1080）なので、
	// マウスの位置もウィンドウの実ピクセルからそちらへ直す
	const ImGuiIO& io = ImGui::GetIO();
	const DirectX::XMFLOAT2 ratio = LogicPerClientPixel();
	const DirectX::XMFLOAT2 mouse = { io.MousePos.x * ratio.x, io.MousePos.y * ratio.y };

	const DirectX::XMFLOAT2 pos = HudLayout::staminaGauge;
	const DirectX::XMFLOAT2 size = HudLayout::staminaGaugeSize;

	if (isHudResizing)
	{
		if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
		{
			isHudResizing = false;
			return true;
		}

		// 左上は動かさず、右下をつかんだ位置までの幅の比で倍率を決める。
		// 縦横を別々に伸ばすと ■ がつぶれるので、倍率は 1 つだけにする
		const float width = (std::max)(mouse.x - pos.x, 1.f);
		const float scale = hudResizeStartScale * width / hudResizeStartWidth;

		// 0.05 刻みにそろえて、保存した値が読みやすいようにする
		HudLayout::staminaGaugeScale = std::clamp(
			std::round(scale * 20.f) / 20.f,
			HudLayout::minScale,
			HudLayout::maxScale);
		return true;
	}

	if (isHudDragging)
	{
		if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
		{
			isHudDragging = false;
			return true;
		}

		// 画面の外へ出すと、つかみ直せなくなる。
		// 1px 単位にそろえるのは、文字が半端な位置でにじまないようにするため
		HudLayout::staminaGauge =
		{
			std::round(std::clamp(mouse.x - hudDragGrab.x, 0.f, (std::max)(WIN_WIDTH - size.x, 0.f))),
			std::round(std::clamp(mouse.y - hudDragGrab.y, 0.f, (std::max)(WIN_HEIGHT - size.y, 0.f)))
		};
		return true;
	}

	if (io.WantCaptureMouse || !ImGui::IsMouseClicked(ImGuiMouseButton_Left))
	{
		return false;
	}

	// 右下の取っ手を先に見る。枠の中でもあるので、後に見ると移動になってしまう
	const float grabX = hudHandleGrab * ratio.x;
	const float grabY = hudHandleGrab * ratio.y;

	const bool isOnHandle =
		std::abs(mouse.x - (pos.x + size.x)) <= grabX &&
		std::abs(mouse.y - (pos.y + size.y)) <= grabY;

	if (isOnHandle)
	{
		isHudResizing = true;
		hudResizeStartScale = HudLayout::staminaGaugeScale;
		hudResizeStartWidth = (std::max)(size.x, 1.f);
		return true;
	}

	const bool isInside =
		mouse.x >= pos.x && mouse.x <= pos.x + size.x &&
		mouse.y >= pos.y && mouse.y <= pos.y + size.y;

	if (!isInside)
	{
		return false;
	}

	isHudDragging = true;
	hudDragGrab = { mouse.x - pos.x, mouse.y - pos.y };
	return true;
}

void EditorUI::DrawHudOverlay()
{
	if (!IsEditMode())
	{
		return;
	}

	const DirectX::XMFLOAT2 ratio = LogicPerClientPixel();

	// 一番手前に描くとエディタの窓の上にまで線が出て邪魔なので、
	// 窓より奥（ゲーム画面のすぐ上）に描く
	ImDrawList* drawList = ImGui::GetBackgroundDrawList();

	// 縦横比を 16:9 以外にしているときは、プレイ中にゲーム画面になる範囲を示す。
	// UI はウィンドウ全体が基準なので、この枠の外に置くとプレイ中は黒い帯の上に出る
	{
		const CameraController::ScreenRect rect = CameraController::GetGameplayScreenRect();
		const bool isLetterboxed =
			rect.width < static_cast<float>(WIN_WIDTH) - 0.5f ||
			rect.height < static_cast<float>(WIN_HEIGHT) - 0.5f;

		if (isLetterboxed)
		{
			const ImVec2 topLeft = { rect.x / ratio.x, rect.y / ratio.y };
			const ImVec2 bottomRight = { (rect.x + rect.width) / ratio.x, (rect.y + rect.height) / ratio.y };

			drawList->AddRect(topLeft, bottomRight, IM_COL32(255, 255, 255, 160), 0.f, 0, 1.f);
			drawList->AddText(
				{ topLeft.x + 4.f, bottomRight.y - ImGui::GetFontSize() - 4.f },
				IM_COL32(255, 255, 255, 200),
				"プレイ中の画面");
		}
	}

	if (HudLayout::staminaGaugeSize.x <= 0.f)
	{
		return;
	}

	// どこをつかめば動くのか分かるように、ゲージを枠で囲む
	const DirectX::XMFLOAT2 pos = HudLayout::staminaGauge;
	const DirectX::XMFLOAT2 size = HudLayout::staminaGaugeSize;

	const ImVec2 topLeft = { pos.x / ratio.x, pos.y / ratio.y };
	const ImVec2 bottomRight = { (pos.x + size.x) / ratio.x, (pos.y + size.y) / ratio.y };

	const ImU32 color = (isHudDragging || isHudResizing)
		? IM_COL32(255, 255, 255, 255)
		: IM_COL32(80, 200, 255, 220);

	drawList->AddRect(topLeft, bottomRight, color, 0.f, 0, 2.f);
	drawList->AddText({ topLeft.x, topLeft.y - ImGui::GetFontSize() - 2.f }, color, "スタミナゲージ");

	// 右下の取っ手。ここをつかむと大きさが変わる
	constexpr float handleSize = 5.f;

	drawList->AddRectFilled(
		{ bottomRight.x - handleSize, bottomRight.y - handleSize },
		{ bottomRight.x + handleSize, bottomRight.y + handleSize },
		isHudResizing ? IM_COL32(255, 255, 255, 255) : IM_COL32(255, 170, 60, 230));

	drawList->AddRect(
		{ bottomRight.x - handleSize, bottomRight.y - handleSize },
		{ bottomRight.x + handleSize, bottomRight.y + handleSize },
		IM_COL32(0, 0, 0, 220));

	// 数値でも合わせられるようにする。ドラッグだけだと細かい調整がしづらい
	ImGui::SetNextWindowSize({ 300.f, 0.f }, ImGuiCond_FirstUseEver);

	if (ImGui::Begin("画面の UI"))
	{
		ImGui::TextDisabled("枠の中をドラッグで移動、右下の取っ手で大きさ");
		ImGui::DragFloat2("位置", &HudLayout::staminaGauge.x, 1.f, 0.f, static_cast<float>(WIN_WIDTH), "%.0f");
		ImGui::DragFloat(
			"大きさ",
			&HudLayout::staminaGaugeScale,
			0.01f,
			HudLayout::minScale,
			HudLayout::maxScale,
			"%.2f 倍");

		if (ImGui::Button("元の位置と大きさに戻す"))
		{
			HudLayout::staminaGauge = HudLayout::defaultStaminaGauge;
			HudLayout::staminaGaugeScale = HudLayout::defaultStaminaGaugeScale;
		}
	}

	ImGui::End();
}

namespace
{
	// まだ使われていない「AreaN」の名前を返す。
	// 「○○ のコピー」を足していくと、コピーを重ねるたびに名前が伸びていくため。
	// 数は「今の個数 + 1」から探す。途中を消していると同じ番号が残っていることがあるので、
	// かぶらなくなるまで進める
	std::string NextAreaName()
	{
		for (int number = StageAreas::Count() + 1; ; ++number)
		{
			const std::string name = "Area" + std::to_string(number);

			const bool isUsed = std::any_of(
				StageAreas::areas.begin(),
				StageAreas::areas.end(),
				[&name](const StageAreas::Area& area)
				{
					return area.name == name;
				});

			if (!isUsed)
			{
				return name;
			}
		}
	}

	// 区画の幅を上の辺の真ん中、高さを左の辺の真ん中に、どちらも枠の内側へ出す。
	// topLeft / bottomRight は画面上の左上と右下
	void DrawAreaSizeLabels(
		ImDrawList* drawList,
		const ImVec2& topLeft,
		const ImVec2& bottomRight,
		const ImU32 color,
		const int widthCells,
		const int heightCells)
	{
		// 枠の線と重ならないだけの余白
		constexpr float margin = 4.f;

		char widthLabel[32];
		std::snprintf(widthLabel, sizeof(widthLabel), "%d マス", widthCells);

		char heightLabel[32];
		std::snprintf(heightLabel, sizeof(heightLabel), "%d マス", heightCells);

		const ImVec2 widthSize = ImGui::CalcTextSize(widthLabel);
		const ImVec2 heightSize = ImGui::CalcTextSize(heightLabel);

		const float centerX = (topLeft.x + bottomRight.x) * 0.5f;
		const float centerY = (topLeft.y + bottomRight.y) * 0.5f;

		drawList->AddText(
			ImVec2(centerX - widthSize.x * 0.5f, topLeft.y + margin),
			color,
			widthLabel);

		drawList->AddText(
			ImVec2(topLeft.x + margin, centerY - heightSize.y * 0.5f),
			color,
			heightLabel);
	}
}

void EditorUI::DrawAreaWindow(Scene& scene)
{
	if (!showAreaWindow)
	{
		return;
	}

	ImGui::SetNextWindowSize({ 360.f, 420.f }, ImGuiCond_FirstUseEver);

	if (!ImGui::Begin("エリアとカメラ", &showAreaWindow))
	{
		ImGui::End();
		return;
	}

	ImGui::SeparatorText("エリア（ステージの区画）");

	ImGui::TextWrapped(
		"ステージを画面一枚分くらいに区切ったものがエリアです。"
		"プレイヤーが入っている区画が担当エリアになり、"
		"境を越えるとカメラが次のエリアへ移ります。");

	ImGui::TextDisabled(
		"枠の線をクリックで選択／そのままドラッグで移動");
	ImGui::TextDisabled("Ctrl+C でコピー、Ctrl+V でマウスの位置に貼り付け");
	ImGui::TextDisabled(
		"オブジェクトを選んでいるときは、そちらがコピーされます");

	if (ImGui::Checkbox("ドラッグで区画を作る", &isAreaToolActive) &&
		isAreaToolActive)
	{
		// 他のツールと同時には使わない
		CancelBrush();
		CancelRectTool();
		showAreas = true;
	}

	ImGui::SameLine();
	ImGui::Checkbox("枠を表示", &showAreas);

	if (isAreaToolActive)
	{
		ImGui::TextColored(
			{ 1.f, 0.8f, 0.4f, 1.f },
			"画面をドラッグすると区画になります（Escでやめる）");
	}

	if (StageAreas::areas.empty())
	{
		ImGui::TextDisabled(
			"エリアがまだありません。"
			"1つも無い間、カメラはプレイヤーをそのまま追います");
	}

	int removeIndex = -1;
	int copyIndex = -1;

	for (int i = 0; i < StageAreas::Count(); ++i)
	{
		StageAreas::Area& area = StageAreas::areas[i];

		ImGui::PushID(i);

		char label[128];
		std::snprintf(
			label, sizeof(label),
			"%d：%s（%d × %d マス）",
			i + 1,
			area.name.c_str(),
			CellCount(area.Width()),
			CellCount(area.Height()));

		const bool isOpen = ImGui::TreeNodeEx(
			label,
			selectedArea == i ? ImGuiTreeNodeFlags_DefaultOpen : 0);

		if (ImGui::IsItemClicked())
		{
			selectedArea = i;
		}

		if (isOpen)
		{
			char nameBuffer[64];
			std::snprintf(nameBuffer, sizeof(nameBuffer), "%s", area.name.c_str());

			if (ImGui::InputText("名前", nameBuffer, sizeof(nameBuffer)))
			{
				area.name = nameBuffer;
			}

			ImGui::TextDisabled("区画の範囲");
			ImGui::DragFloat("左", &area.minX, 8.f);
			ImGui::DragFloat("右", &area.maxX, 8.f);
			ImGui::DragFloat("下", &area.minY, 8.f);
			ImGui::DragFloat("上", &area.maxY, 8.f);

			ImGui::Text(
				"%.1f × %.1f マス",
				area.Width() / gridSize, area.Height() / gridSize);

			ImGui::TextDisabled("カメラが動ける範囲（区画から広げる量）");

			ImGui::DragFloat("左へ広げる", &area.cameraLeft, 8.f, 0.f, 100000.f);
			ImGui::DragFloat("右へ広げる", &area.cameraRight, 8.f, 0.f, 100000.f);
			ImGui::DragFloat("下へ広げる", &area.cameraBottom, 8.f, 0.f, 100000.f);
			ImGui::DragFloat("上へ広げる", &area.cameraTop, 8.f, 0.f, 100000.f);

			if (!area.HasCameraExtension())
			{
				ImGui::TextDisabled("今は区画と同じ範囲です");
			}

			if (ImGui::Button("マス目に合わせる"))
			{
				area.minX = std::floor(area.minX / gridSize) * gridSize;
				area.maxX = std::ceil(area.maxX / gridSize) * gridSize;
				area.minY = std::floor(area.minY / gridSize) * gridSize;
				area.maxY = std::ceil(area.maxY / gridSize) * gridSize;
			}

			ImGui::SameLine();

			if (ImGui::Button("カメラ範囲を区画に戻す"))
			{
				area.cameraLeft = 0.f;
				area.cameraRight = 0.f;
				area.cameraBottom = 0.f;
				area.cameraTop = 0.f;
			}

			ImGui::SameLine();

			if (ImGui::Button("複製"))
			{
				copyIndex = i;
			}

			ImGui::SameLine();

			if (ImGui::Button("削除"))
			{
				removeIndex = i;
			}

			ImGui::TreePop();
		}

		ImGui::PopID();
	}

	// 複製：同じ大きさのものを、すぐ右どなりに作る。
	// 区画を横に並べていくことが多いので、重ねずに置く
	if (copyIndex >= 0)
	{
		StageAreas::Area copy = StageAreas::areas[copyIndex];

		const float shift = copy.Width() > 0.f ? copy.Width() : gridSize;

		copy.minX += shift;
		copy.maxX += shift;
		copy.name = NextAreaName();

		StageAreas::areas.push_back(copy);
		selectedArea = StageAreas::Count() - 1;
	}

	if (removeIndex >= 0)
	{
		StageAreas::areas.erase(StageAreas::areas.begin() + removeIndex);
		selectedArea = -1;
	}

	ImGui::SeparatorText("落下");

	// 画面の赤い線と同じ値。線をドラッグしても、ここに数字で打っても変えられる
	ImGui::DragFloat("戻る高さ（y）", &PlayerController::fallLimitY, 1.f);
	ImGui::TextDisabled("体が全部この線より下に落ちたら、開始位置へ戻る");

	ImGui::SeparatorText("カメラ");

	// カメラの設定はプレイヤーについている
	CameraController* cameraController = nullptr;

	for (const auto& objPtr : scene.GetObjects())
	{
		if (auto* found = objPtr->GetComponent<CameraController>())
		{
			cameraController = found;
			break;
		}
	}

	// 映す広さはマス数で決める。半端な広さにすると、画面の端がマス目とそろわないため
	ImGui::DragInt(
		"横（マス）",
		&CameraController::gameplayCellsX,
		0.1f, CameraController::minCells, CameraController::maxCells);

	ImGui::DragInt(
		"縦（マス）",
		&CameraController::gameplayCellsY,
		0.1f, CameraController::minCells, CameraController::maxCells);

	// よく使う縦横比はボタンで。比率がちょうど合うマス数のうち、今の縦の広さに一番近いものにする
	{
		struct AspectPreset
		{
			const char* label;
			int ratioX;
			int ratioY;
		};

		static constexpr AspectPreset presets[] =
		{
			{ "16:9", 16, 9 },
			{ "4:3", 4, 3 },
			{ "21:9", 21, 9 },
			{ "9:7", 9, 7 },
			{ "1:1", 1, 1 },
		};

		ImGui::Text("縦横比");

		for (const AspectPreset& preset : presets)
		{
			ImGui::SameLine();

			if (ImGui::SmallButton(preset.label))
			{
				// 縦が ratioY の何倍かを、今の縦マス数から決める（最低 1 倍）
				const int times = (std::max)(
					1,
					static_cast<int>(std::lround(static_cast<float>(CameraController::gameplayCellsY) / preset.ratioY)));

				CameraController::gameplayCellsX = std::clamp(
					preset.ratioX * times, CameraController::minCells, CameraController::maxCells);
				CameraController::gameplayCellsY = std::clamp(
					preset.ratioY * times, CameraController::minCells, CameraController::maxCells);
			}
		}
	}

	ImGui::TextDisabled(
		"画面に映る広さ：%d × %d マス（縦横比 %.3f）",
		CameraController::gameplayCellsX,
		CameraController::gameplayCellsY,
		CameraController::GetGameplayAspect());

	if (cameraController != nullptr)
	{
		ImGui::DragFloat(
			"追従の速さ",
			&cameraController->followSharpness,
			0.1f, 0.5f, 50.f);

		ImGui::DragFloat(
			"エリア切り替えの時間",
			&cameraController->transitionDuration,
			0.01f, 0.f, 3.f);
	}
	else
	{
		ImGui::TextDisabled("プレイヤーが居ないので追従の設定は出せません");
	}

	ImGui::Text(
		"1マス = %.0f ／ 編集中の表示倍率 = %.2f（ホイールで変更）",
		gridSize, editorViewRange);

	ImGui::End();
}

// ドラッグで区画を作る
void EditorUI::HandleAreaTool(const Camera2D& camera)
{
	if (!IsEditMode() || !isAreaToolActive)
	{
		isAreaDragging = false;
		return;
	}

	const ImGuiIO& io = ImGui::GetIO();

	if (!io.WantTextInput && ImGui::IsKeyPressed(ImGuiKey_Escape, false))
	{
		isAreaToolActive = false;
		isAreaDragging = false;
		return;
	}

	if (io.WantCaptureMouse && !isAreaDragging)
	{
		return;
	}

	const DirectX::XMFLOAT2 cam = camera.GetPosition();
	const DirectX::XMFLOAT2 mouseWorld =
		ScreenToWorld({ io.MousePos.x, io.MousePos.y }, cam, false);

	if (!isAreaDragging)
	{
		if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
		{
			isAreaDragging = true;
			areaDragStart = mouseWorld;
		}

		return;
	}

	if (!ImGui::IsMouseReleased(ImGuiMouseButton_Left))
	{
		return;
	}

	isAreaDragging = false;

	// マス目に合わせる
	const float minX =
		std::floor((std::min)(areaDragStart.x, mouseWorld.x) / gridSize) * gridSize;
	const float maxX =
		std::ceil((std::max)(areaDragStart.x, mouseWorld.x) / gridSize) * gridSize;
	const float minY =
		std::floor((std::min)(areaDragStart.y, mouseWorld.y) / gridSize) * gridSize;
	const float maxY =
		std::ceil((std::max)(areaDragStart.y, mouseWorld.y) / gridSize) * gridSize;

	// 1マスより小さい範囲は作らない
	if (maxX - minX < gridSize || maxY - minY < gridSize)
	{
		return;
	}

	StageAreas::Area area;
	area.name = NextAreaName();
	area.minX = minX;
	area.maxX = maxX;
	area.minY = minY;
	area.maxY = maxY;

	StageAreas::areas.push_back(std::move(area));
	selectedArea = StageAreas::Count() - 1;
}

// 区画とカメラ範囲の枠を描く
// 編集モードで、プレイ中のカメラ描画範囲を枠で見せる。
//
// 編集モードはカメラを引いて（editorViewRange）広く見ているので、
// 実際のプレイでどこまで画面に入るのかが分からなくなる。
// プレイヤーの位置を中心に、本番と同じ大きさの枠を描く
void EditorUI::DrawCameraView(Scene& scene, const Camera2D& camera)
{
	if (!IsEditMode() || !showCameraView)
	{
		return;
	}

	// 中心はプレイヤー。カメラが追いかける相手と同じ
	const GameObject* player = nullptr;

	for (const auto& objPtr : scene.GetObjects())
	{
		if (objPtr->GetTag() == ObjectTag::PLAYER)
		{
			player = objPtr.get();
			break;
		}
	}

	if (player == nullptr)
	{
		return;
	}

	const DirectX::XMFLOAT3 playerPos = player->GetTransform()->GetPosition();

	// 縦横比も入れた、プレイ中に実際に映る広さ
	const DirectX::XMFLOAT2 viewSize = CameraController::GetGameplayViewSize();
	const float viewWidth = viewSize.x;
	const float viewHeight = viewSize.y;

	float centerX = playerPos.x;
	float centerY = playerPos.y;

	// 区画があるときは、CameraController と同じ式で枠を収める
	const int areaIndex = StageAreas::FindIndex(centerX, centerY);

	bool isClamped = false;

	if (areaIndex >= 0 && areaIndex < StageAreas::Count())
	{
		const StageAreas::Area& area = StageAreas::areas[areaIndex];

		const auto clampAxis = [](
			const float value,
			const float minimum,
			const float maximum,
			const float viewSize)
			{
				// 区画が画面より小さいときは、その軸の中央に固定する
				if (maximum - minimum <= viewSize)
				{
					return (minimum + maximum) * 0.5f;
				}

				return std::clamp(
					value,
					minimum + viewSize * 0.5f,
					maximum - viewSize * 0.5f);
			};

		centerX = clampAxis(
			centerX, area.CameraMinX(), area.CameraMaxX(), viewWidth);

		centerY = clampAxis(
			centerY, area.CameraMinY(), area.CameraMaxY(), viewHeight);

		isClamped = true;
	}

	const DirectX::XMFLOAT2 cam = camera.GetPosition();

	ImDrawList* drawList = ImGui::GetBackgroundDrawList();

	const ImVec2 screenMin = WorldToScreen(
		{ centerX - viewWidth * 0.5f, centerY + viewHeight * 0.5f }, cam, false);

	const ImVec2 screenMax = WorldToScreen(
		{ centerX + viewWidth * 0.5f, centerY - viewHeight * 0.5f }, cam, false);

	constexpr ImU32 lineColor = IM_COL32(255, 60, 60, 235);

	drawList->AddRect(screenMin, screenMax, lineColor, 0.f, 0, 2.f);

	// 中心の十字。カメラがどこを向いているか分かるように
	const ImVec2 center = WorldToScreen({ centerX, centerY }, cam, false);

	drawList->AddLine(
		{ center.x - 8.f, center.y }, { center.x + 8.f, center.y },
		lineColor, 1.5f);

	drawList->AddLine(
		{ center.x, center.y - 8.f }, { center.x, center.y + 8.f },
		lineColor, 1.5f);

	char label[192];

	std::snprintf(
		label, sizeof(label),
		"カメラ描画範囲 %.0f x %.0f px（%.0f x %.0f マス）%s",
		viewWidth, viewHeight,
		viewWidth / 64.f, viewHeight / 64.f,
		isClamped ? " ／ 区画で制限中" : "");

	drawList->AddText(
		ImVec2(screenMin.x + 6.f, screenMin.y - 18.f), lineColor, label);
}

// 隠しブロックの場所を示す。
//
// ゲーム中は地形とまったく同じ絵なので、どこに置いたか作者にも分からなくなる。
// 編集モードのときだけ、上から枠とバツ印を重ねる
void EditorUI::DrawHiddenBlocks(Scene& scene, const Camera2D& camera)
{
	if (!IsEditMode() || !showHiddenBlocks)
	{
		return;
	}

	const DirectX::XMFLOAT2 cam = camera.GetPosition();

	ImDrawList* drawList = ImGui::GetBackgroundDrawList();

	constexpr ImU32 markColor = IM_COL32(255, 80, 215, 255);

	for (const auto& objPtr : scene.GetObjects())
	{
		// 名前を比べるより先に、画面に入っているかを安く見る（DrawColliderOutlines と同じ理由）
		if (!IsNearView(*objPtr, cam) ||
			(objPtr->GetPrefabName() != "hidden_block" &&
				objPtr->GetPrefabName() != "hidden_block_cracked"))
		{
			continue;
		}

		const DirectX::XMFLOAT3 p = objPtr->GetTransform()->GetPosition();
		const DirectX::XMFLOAT3 s = objPtr->GetTransform()->GetScale();

		const ImVec2 markMin = WorldToScreen(
			{ p.x - s.x * 0.5f, p.y + s.y * 0.5f }, cam, false);

		const ImVec2 markMax = WorldToScreen(
			{ p.x + s.x * 0.5f, p.y - s.y * 0.5f }, cam, false);

		drawList->AddRect(markMin, markMax, markColor, 0.f, 0, 2.f);

		drawList->AddLine(markMin, markMax, markColor, 1.5f);

		drawList->AddLine(
			{ markMin.x, markMax.y }, { markMax.x, markMin.y },
			markColor, 1.5f);
	}
}

// 長さ（px）をマス数に直す。四捨五入して返す
int EditorUI::CellCount(const float length) const
{
	if (gridSize <= 0.f)
	{
		return 0;
	}

	return static_cast<int>(std::lround(length / gridSize));
}

void EditorUI::DrawAreas(const Camera2D& camera)
{
	if (!IsEditMode() || !showAreas)
	{
		return;
	}

	const DirectX::XMFLOAT2 cam = camera.GetPosition();

	ImDrawList* drawList = ImGui::GetBackgroundDrawList();

	for (int i = 0; i < StageAreas::Count(); ++i)
	{
		const StageAreas::Area& area = StageAreas::areas[i];

		const ImVec2 screenMin = WorldToScreen({ area.minX, area.maxY }, cam, false);
		const ImVec2 screenMax = WorldToScreen({ area.maxX, area.minY }, cam, false);

		const bool isSelected = i == selectedArea;

		const ImU32 lineColor = isSelected
			? IM_COL32(255, 210, 90, 255)
			: IM_COL32(255, 160, 60, 170);

		drawList->AddRectFilled(
			screenMin, screenMax,
			isSelected ? IM_COL32(255, 200, 80, 30) : IM_COL32(255, 160, 60, 14));

		drawList->AddRect(
			screenMin, screenMax, lineColor, 0.f, 0, isSelected ? 3.f : 2.f);

		char label[160];
		std::snprintf(
			label, sizeof(label),
			"%d：%s",
			i + 1,
			area.name.c_str());

		drawList->AddText(
			ImVec2(screenMin.x + 6.f, screenMin.y + 4.f), lineColor, label);

		// 幅は上の辺の真ん中、高さは左の辺の真ん中に、それぞれ内側へ出す。
		// どの辺の長さなのかが、置いた場所で分かるようにするため
		DrawAreaSizeLabels(
			drawList, screenMin, screenMax, lineColor,
			CellCount(area.Width()), CellCount(area.Height()));

		// カメラが動ける範囲（区画と違うときだけ描く）
		if (area.HasCameraExtension())
		{
			const ImVec2 cameraMin =
				WorldToScreen({ area.CameraMinX(), area.CameraMaxY() }, cam, false);
			const ImVec2 cameraMax =
				WorldToScreen({ area.CameraMaxX(), area.CameraMinY() }, cam, false);

			drawList->AddRect(
				cameraMin, cameraMax, IM_COL32(110, 200, 255, 200), 0.f, 0, 1.5f);

			drawList->AddText(
				ImVec2(cameraMin.x + 6.f, cameraMin.y + 20.f),
				IM_COL32(110, 200, 255, 200),
				"カメラ範囲");
		}
	}

	// ドラッグ中の範囲
	if (isAreaDragging)
	{
		const ImGuiIO& io = ImGui::GetIO();

		const DirectX::XMFLOAT2 mouseWorld =
			ScreenToWorld({ io.MousePos.x, io.MousePos.y }, cam, false);

		const ImVec2 a = WorldToScreen(areaDragStart, cam, false);
		const ImVec2 b = WorldToScreen(mouseWorld, cam, false);

		const ImVec2 topLeft((std::min)(a.x, b.x), (std::min)(a.y, b.y));
		const ImVec2 bottomRight((std::max)(a.x, b.x), (std::max)(a.y, b.y));

		drawList->AddRectFilled(topLeft, bottomRight, IM_COL32(255, 210, 90, 50));
		drawList->AddRect(topLeft, bottomRight, IM_COL32(255, 230, 140, 255), 0.f, 0, 2.f);

		// 作っている最中も大きさが分かるようにする（置き場所は区画と同じ）
		DrawAreaSizeLabels(
			drawList, topLeft, bottomRight, IM_COL32(255, 230, 140, 255),
			CellCount(std::abs(mouseWorld.x - areaDragStart.x)),
			CellCount(std::abs(mouseWorld.y - areaDragStart.y)));
	}
}

void EditorUI::DrawColliderOutlines(Scene& scene, const Camera2D& camera)
{
	if (!showColliders)
	{
		return;
	}

	// 見た目のない地形（platform など）も見えるように、編集モードでは全コライダーの枠を描く
	if (!IsEditMode())
	{
		return;
	}

	const DirectX::XMFLOAT2 cam = camera.GetPosition();
	ImDrawList* drawList = ImGui::GetBackgroundDrawList();

	for (const auto& objPtr : scene.GetObjects())
	{
		GameObject& obj = *objPtr;

		// 画面の外のものは描かない。2500 個ぶんの枠を毎フレーム描くと 4ms ほどかかっていた。
		// コライダーを調べる前に、位置と大きさだけで安く外すのが目的
		if (!IsNearView(obj, cam))
		{
			continue;
		}

		const BoxCollider2D* col = obj.GetComponent<BoxCollider2D>();
		if (!col || IsObjectScreenSpace(obj) || scene.IsPendingDestroy(&obj))
		{
			continue;
		}

		ImU32 color = IM_COL32(90, 255, 120, 200); // 通常
		if (!col->IsColliderActive())
		{
			color = IM_COL32(150, 150, 150, 150); // 無効
		}
		else if (col->IsTrigger())
		{
			color = IM_COL32(255, 220, 80, 200); // トリガー
		}

		const std::array<DirectX::XMFLOAT2, 4> corners = col->GetWorldOBB().GetCorners();
		drawList->AddQuad(WorldToScreen(corners[0], cam, false), WorldToScreen(corners[1], cam, false),
			WorldToScreen(corners[2], cam, false), WorldToScreen(corners[3], cam, false),
			color, 1.5f);
	}
}

DirectX::XMFLOAT2 EditorUI::SnapToGrid(const DirectX::XMFLOAT2 pos, const DirectX::XMFLOAT3& scale) const
{
	// オブジェクトが何マス分か（1 マスより小さいものは 1 マス扱い＝マスの中央に置く）
	const float cellsX = std::max(1.f, std::round(std::abs(scale.x) / gridSize));
	const float cellsY = std::max(1.f, std::round(std::abs(scale.y) / gridSize));
	const float halfX = cellsX * gridSize * 0.5f;
	const float halfY = cellsY * gridSize * 0.5f;

	// 左下の角をいちばん近いグリッド線に合わせる
	return {
		std::round((pos.x - halfX) / gridSize) * gridSize + halfX,
		std::round((pos.y - halfY) / gridSize) * gridSize + halfY
	};
}

// ===== Undo/Redo =====

EditorUI::ObjectSnapshot EditorUI::TakeSnapshot(GameObject& obj)
{
	const TransformComponent* transform = obj.GetTransform();

	ObjectSnapshot snapshot;
	snapshot.prefabName = obj.GetPrefabName();
	snapshot.name = obj.GetName();
	snapshot.isLayoutObject = obj.IsLayoutObject();
	snapshot.position = transform->GetPosition();
	snapshot.rotation = transform->GetRotation();
	snapshot.scale = transform->GetScale();
	snapshot.state = SceneLayout::SaveObjectText(obj);
	return snapshot;
}

// 履歴の比べる元に使う、軽いスナップショット。
// 設定を持たないもの（地形など）は state を作らない。名前と Transform だけで戻せるため。
// 比べるときは、前と後の両方をこれで取ること（片方だけ state があると、変わっていないのに違って見える）
EditorUI::ObjectSnapshot EditorUI::TakeHistorySnapshot(GameObject& obj)
{
	if (SceneLayout::HasObjectSettings(obj))
	{
		return TakeSnapshot(obj);
	}

	const TransformComponent* transform = obj.GetTransform();

	ObjectSnapshot snapshot;
	snapshot.prefabName = obj.GetPrefabName();
	snapshot.name = obj.GetName();
	snapshot.isLayoutObject = obj.IsLayoutObject();
	snapshot.position = transform->GetPosition();
	snapshot.rotation = transform->GetRotation();
	snapshot.scale = transform->GetScale();
	return snapshot;
}

void EditorUI::ApplySnapshot(GameObject& obj, const ObjectSnapshot& snapshot)
{
	TransformComponent* transform = obj.GetTransform();

	// 先に設定を全部戻し、そのあと名前と Transform を上書きする。
	// 貼り付けはマウスの位置へ position だけ差し替えたものを渡してくるので、こちらを優先する
	// state が空なのは、設定を持たないもの（TakeHistorySnapshot）。
	// 空の設定を当てると、変えた当たり判定の形がプレハブの形に戻る（設定が無い＝初期の形）
	SceneLayout::ApplyObjectText(obj, snapshot.state.empty() ? std::string("{}") : snapshot.state);

	obj.SetName(snapshot.name);
	transform->SetPosition(snapshot.position);
	transform->SetRotation(snapshot.rotation);
	transform->SetScale(snapshot.scale);
	WakeObjRb(obj, true);
}

bool EditorUI::IsSameState(const ObjectSnapshot& a, const ObjectSnapshot& b)
{
	const auto isSameFloat3 = [](const DirectX::XMFLOAT3& l, const DirectX::XMFLOAT3& r)
		{
			return l.x == r.x && l.y == r.y && l.z == r.z;
		};

	return a.name == b.name &&
		isSameFloat3(a.position, b.position) &&
		isSameFloat3(a.rotation, b.rotation) &&
		isSameFloat3(a.scale, b.scale) &&
		a.state == b.state;
}

GameObject* EditorUI::Respawn(Scene& scene, const ObjectSnapshot& snapshot)
{
	if (snapshot.prefabName.empty() || !PrefabRegistry::Instance().Find(snapshot.prefabName))
	{
		return nullptr;
	}

	GameObject* obj = snapshot.isLayoutObject
		? scene.InstantiateAsLayout(snapshot.prefabName, snapshot.position)
		: scene.Instantiate(snapshot.prefabName, snapshot.position);

	if (!obj)
	{
		return nullptr;
	}

	ApplySnapshot(*obj, snapshot);
	return obj;
}

void EditorUI::RemapInstanceId(const std::uint64_t oldId, const std::uint64_t newId)
{
	// 作り直したオブジェクトは ID が変わるので、履歴の中の古い ID を差し替える
	for (HistoryEntry& entry : undoHistory)
	{
		if (entry.instanceId == oldId)
		{
			entry.instanceId = newId;
		}
	}

	for (HistoryEntry& entry : redoHistory)
	{
		if (entry.instanceId == oldId)
		{
			entry.instanceId = newId;
		}
	}
}

void EditorUI::BeginHistoryGroup()
{
	historyGroup = nextHistoryGroup;
	nextHistoryGroup += 1;
}

void EditorUI::EndHistoryGroup()
{
	historyGroup = 0;
}

void EditorUI::PushHistory(HistoryEntry entry)
{
	entry.groupId = historyGroup;

	// 新しい操作をしたら、やり直しの履歴は捨てる
	redoHistory.clear();
	undoHistory.push_back(std::move(entry));

	if (undoHistory.size() > historyLimit)
	{
		undoHistory.erase(undoHistory.begin());
	}
}

// タイルのつながりを貼り直すのは、地形が変わったかもしれないフレームだけにする。
// 毎フレーム全部貼り直すと 2500 個ぶんで 17ms ほどかかり、編集モードが 30fps 台まで落ちていた。
// 地形が変わるのは、マウスの左ボタンで何かしているとき・キー（Delete、Ctrl+Z など）・
// 数値の入力・置いたものの数が変わったとき・シーンを読み直したときだけ
bool EditorUI::ShouldRefreshAutoTiles(Scene& scene)
{
	bool shouldRefresh = isAutoTileDirty;

	const size_t objectCount = scene.GetObjects().size();

	if (objectCount != autoTileObjectCount)
	{
		shouldRefresh = true;
	}

	const bool isLeftActive =
		ImGui::IsMouseDown(ImGuiMouseButton_Left) || ImGui::IsMouseReleased(ImGuiMouseButton_Left);

	// 右ボタンは画面を動かすのにも使う。動かしているだけなら地形は変わらない
	const bool isRightActive = !isPanning &&
		(ImGui::IsMouseDown(ImGuiMouseButton_Right) || ImGui::IsMouseReleased(ImGuiMouseButton_Right));

	if (isLeftActive || isRightActive || ImGui::IsAnyItemActive())
	{
		shouldRefresh = true;
	}

	for (int key = ImGuiKey_NamedKey_BEGIN; !shouldRefresh && key < ImGuiKey_NamedKey_END; ++key)
	{
		// マウスのボタンもキーの範囲に入っているので、それは上で見たものに任せる
		if (key >= ImGuiKey_MouseLeft && key <= ImGuiKey_MouseWheelY)
		{
			continue;
		}

		if (ImGui::IsKeyDown(static_cast<ImGuiKey>(key)) || ImGui::IsKeyReleased(static_cast<ImGuiKey>(key)))
		{
			shouldRefresh = true;
		}
	}

	if (shouldRefresh)
	{
		autoTileObjectCount = objectCount;
		isAutoTileDirty = false;
	}

	return shouldRefresh;
}

// 以下の 3 つは、もう履歴を直接積まない。
// 実際の記録は CommitEdits が前後の差から作る（ここで積むと二重になる）。
// 呼ばれたら「次に手が空いたとき必ず比べる」印だけ付ける
void EditorUI::RecordModify(GameObject& obj, const ObjectSnapshot& before)
{
	(void)obj;
	(void)before;
	historyDirty = true;
}

void EditorUI::RecordCreate(GameObject& obj)
{
	(void)obj;
	historyDirty = true;
}

void EditorUI::RecordDestroy(GameObject& obj)
{
	(void)obj;
	historyDirty = true;
}

void EditorUI::UpdateEditHistory(Scene& scene)
{
	if (!IsEditMode())
	{
		hasBaseline = false;
		wasEditBusy = false;
		return;
	}

	// 作ったものがまだシーンの並びに入っていない（次のフレームで入る）うちは、比べも記録もしない。
	// シーンを読み込んだ直後は、ステージの全オブジェクトがこの状態になっている。
	// ここで比べる元を取ると「何も無いステージ」が元になり、次のフレームで
	// ステージ全体が「新しく置いたもの」として履歴に積まれてしまっていた
	//（そのまま Ctrl+Z を押すとステージが全部消える。比べるのにも 1.5 秒ほどかかっていた）
	if (scene.HasPending())
	{
		historyDirty = true;
		return;
	}

	if (!hasBaseline)
	{
		CaptureBaseline(scene);
		return;
	}

	// 操作の途中（ドラッグ中・数値の入力中など）は比べない。
	// ドラッグの途中を 1 フレームずつ記録すると、1 回の操作を戻すのに何十回も押すことになる
	const bool isBusy =
		ImGui::IsAnyItemActive() ||
		ImGui::IsMouseDown(ImGuiMouseButton_Left) ||
		ImGui::IsMouseDown(ImGuiMouseButton_Right) ||
		ImGui::IsMouseDown(ImGuiMouseButton_Middle) ||
		isDragging || isRectDragging || isFallLimitDragging ||
		isHudDragging || isHudResizing || isPanning;

	// キーだけで終わる操作（Delete、Ctrl+V など）は、キーを離したときに比べる
	bool isKeyReleased = false;

	for (int key = ImGuiKey_NamedKey_BEGIN; key < ImGuiKey_NamedKey_END; ++key)
	{
		if (ImGui::IsKeyReleased(static_cast<ImGuiKey>(key)))
		{
			isKeyReleased = true;
			break;
		}
	}

	const bool shouldCommit = !isBusy && (wasEditBusy || isKeyReleased || historyDirty);
	wasEditBusy = isBusy;

	if (shouldCommit)
	{
		CommitEdits(scene);
	}
}

void EditorUI::CaptureBaseline(Scene& scene)
{
	baselineObjects.clear();

	for (const auto& objPtr : scene.GetObjects())
	{
		GameObject& obj = *objPtr;

		if (!obj.IsLayoutObject() || scene.IsPendingDestroy(&obj))
		{
			continue;
		}

		baselineObjects[obj.GetInstanceId()] = TakeHistorySnapshot(obj);
	}

	baselineStage = SceneLayout::SaveStageText(scene);
	hasBaseline = true;
	historyDirty = false;
}

void EditorUI::CommitEdits(Scene& scene)
{
	historyDirty = false;

	if (!hasBaseline)
	{
		CaptureBaseline(scene);
		return;
	}

	// 全オブジェクトの設定を毎回まるごと書き出すと重い（見た目２のステージで 2500 個ほど）。
	// 名前と Transform はどれも安く比べられるので全部見る。
	// 設定（state）まで書き出すのは、変わりうるものだけ：
	//   ・選んでいるもの（インスペクターや取っ手で変えられるのはこれだけ）
	//   ・プレイヤー（落下の線・ダッシュの設定などは「エリアとカメラ」から変えるが、保存先はプレイヤー）
	//   ・選んでいるものと同じ種類のもの（ばねの高さなど、種類で共有する値があるため）
	//   ・Transform が変わったもの
	std::string sharedPrefab;

	if (selectedObject != nullptr && !scene.IsPendingDestroy(selectedObject))
	{
		if (const auto it = baselineObjects.find(selectedObject->GetInstanceId());
			it != baselineObjects.end() &&
			it->second.state != TakeHistorySnapshot(*selectedObject).state)
		{
			sharedPrefab = selectedObject->GetPrefabName();
		}
	}

	const auto isSameTransform = [](const ObjectSnapshot& snapshot, GameObject& obj)
		{
			const TransformComponent* transform = obj.GetTransform();
			const auto same = [](const DirectX::XMFLOAT3& l, const DirectX::XMFLOAT3& r)
				{
					return l.x == r.x && l.y == r.y && l.z == r.z;
				};

			return snapshot.name == obj.GetName() &&
				same(snapshot.position, transform->GetPosition()) &&
				same(snapshot.rotation, transform->GetRotation()) &&
				same(snapshot.scale, transform->GetScale());
		};

	std::vector<HistoryEntry> entries;
	std::unordered_map<std::uint64_t, ObjectSnapshot> current;
	current.reserve(baselineObjects.size());

	for (const auto& objPtr : scene.GetObjects())
	{
		GameObject& obj = *objPtr;

		if (!obj.IsLayoutObject() || scene.IsPendingDestroy(&obj))
		{
			continue;
		}

		const std::uint64_t id = obj.GetInstanceId();
		const auto it = baselineObjects.find(id);

		// 新しく置かれた
		if (it == baselineObjects.end())
		{
			ObjectSnapshot snapshot = TakeHistorySnapshot(obj);

			HistoryEntry entry;
			entry.type = HistoryEntry::Type::CREATE;
			entry.instanceId = id;
			entry.after = snapshot;
			entries.push_back(std::move(entry));

			current[id] = std::move(snapshot);
			continue;
		}

		const bool mayHaveChanged =
			&obj == selectedObject ||
			obj.GetTag() == ObjectTag::PLAYER ||
			(!sharedPrefab.empty() && obj.GetPrefabName() == sharedPrefab) ||
			!isSameTransform(it->second, obj);

		if (!mayHaveChanged)
		{
			current[id] = it->second;
			continue;
		}

		ObjectSnapshot snapshot = TakeHistorySnapshot(obj);

		if (!IsSameState(it->second, snapshot))
		{
			HistoryEntry entry;
			entry.type = HistoryEntry::Type::MODIFY;
			entry.instanceId = id;
			entry.before = it->second;
			entry.after = snapshot;
			entries.push_back(std::move(entry));
		}

		current[id] = std::move(snapshot);
	}

	// 消された
	for (const auto& [id, snapshot] : baselineObjects)
	{
		// プレハブ名がないもの（コードで直接作ったもの）は作り直せないので記録しない
		if (current.contains(id) || snapshot.prefabName.empty())
		{
			continue;
		}

		HistoryEntry entry;
		entry.type = HistoryEntry::Type::DESTROY;
		entry.instanceId = id;
		entry.before = snapshot;
		entries.push_back(std::move(entry));
	}

	// ステージ全体（エリア・画面の UI の位置・背景）
	std::string stage;
	stage = SceneLayout::SaveStageText(scene);

	if (stage != baselineStage)
	{
		HistoryEntry entry;
		entry.type = HistoryEntry::Type::STAGE;
		entry.stageBefore = baselineStage;
		entry.stageAfter = stage;
		entries.push_back(std::move(entry));
	}

	baselineObjects = std::move(current);
	baselineStage = std::move(stage);

	if (entries.empty())
	{
		return;
	}

	// 1 回の操作で変わったものは、まとめて 1 回で戻す
	BeginHistoryGroup();

	for (HistoryEntry& entry : entries)
	{
		PushHistory(std::move(entry));
	}

	EndHistoryGroup();
}

void EditorUI::TrackInspectorEdit(GameObject& obj, const ObjectSnapshot& frameStart)
{
	// 直前のウィジェットの操作開始〜終了を 1 回の変更として記録する
	if (ImGui::IsItemActivated())
	{
		inspectorEditStart = frameStart;
	}

	if (ImGui::IsItemDeactivatedAfterEdit())
	{
		RecordModify(obj, inspectorEditStart);
	}
}

void EditorUI::Undo(Scene& scene)
{
	// まだ記録していない変更があれば、先に記録してから戻す（戻す対象がずれないように）。
	// 比べる元をまだ取っていない・生成待ちがあるときは比べられないので飛ばす
	if (hasBaseline && !scene.HasPending())
	{
		CommitEdits(scene);
	}

	if (undoHistory.empty())
	{
		return;
	}

	// まとめて消した／置いたものは、まとめて戻す
	const std::uint64_t group = undoHistory.back().groupId;

	UndoOne(scene);

	if (group != 0)
	{
		while (!undoHistory.empty() && undoHistory.back().groupId == group)
		{
			UndoOne(scene);
		}
	}

	// 戻した結果を「前回の状態」にする。これをしないと、戻したこと自体が新しい変更として記録される。
	// 作り直したものはまだ生成待ちなので、ここでは取らず、生成待ちが無くなってから
	// UpdateEditHistory に取り直してもらう
	hasBaseline = false;
}

void EditorUI::UndoOne(Scene& scene)
{
	if (undoHistory.empty())
	{
		return;
	}

	HistoryEntry entry = std::move(undoHistory.back());
	undoHistory.pop_back();
	isDragging = false;

	switch (entry.type)
	{
	case HistoryEntry::Type::MODIFY:
		if (GameObject* obj = scene.FindByInstanceId(entry.instanceId))
		{
			ApplySnapshot(*obj, entry.before);
			selectedObject = obj;
		}
		break;

	case HistoryEntry::Type::CREATE:
		if (GameObject* obj = scene.FindByInstanceId(entry.instanceId))
		{
			if (obj == selectedObject)
			{
				selectedObject = nullptr;
			}
			scene.Destroy(obj);
		}
		break;

	case HistoryEntry::Type::DESTROY:
		if (GameObject* obj = Respawn(scene, entry.before))
		{
			RemapInstanceId(entry.instanceId, obj->GetInstanceId());
			entry.instanceId = obj->GetInstanceId();
			selectedObject = obj;
		}
		break;

	case HistoryEntry::Type::STAGE:
		SceneLayout::ApplyStageText(scene, entry.stageBefore);
		selectedArea = -1;
		break;
	}

	redoHistory.push_back(std::move(entry));
}

void EditorUI::Redo(Scene& scene)
{
	if (redoHistory.empty())
	{
		return;
	}

	const std::uint64_t group = redoHistory.back().groupId;

	RedoOne(scene);

	if (group != 0)
	{
		while (!redoHistory.empty() && redoHistory.back().groupId == group)
		{
			RedoOne(scene);
		}
	}

	// Undo と同じ理由
	hasBaseline = false;
}

void EditorUI::RedoOne(Scene& scene)
{
	if (redoHistory.empty())
	{
		return;
	}

	HistoryEntry entry = std::move(redoHistory.back());
	redoHistory.pop_back();
	isDragging = false;

	switch (entry.type)
	{
	case HistoryEntry::Type::MODIFY:
		if (GameObject* obj = scene.FindByInstanceId(entry.instanceId))
		{
			ApplySnapshot(*obj, entry.after);
			selectedObject = obj;
		}
		break;

	case HistoryEntry::Type::CREATE:
		if (GameObject* obj = Respawn(scene, entry.after))
		{
			RemapInstanceId(entry.instanceId, obj->GetInstanceId());
			entry.instanceId = obj->GetInstanceId();
			selectedObject = obj;
		}
		break;

	case HistoryEntry::Type::DESTROY:
		if (GameObject* obj = scene.FindByInstanceId(entry.instanceId))
		{
			if (obj == selectedObject)
			{
				selectedObject = nullptr;
			}
			scene.Destroy(obj);
		}
		break;

	case HistoryEntry::Type::STAGE:
		SceneLayout::ApplyStageText(scene, entry.stageAfter);
		selectedArea = -1;
		break;
	}

	// PushHistory は redo を消してしまうので、ここでは直接積む
	undoHistory.push_back(std::move(entry));
}

void EditorUI::HandleHistoryShortcuts(Scene& scene)
{
	if (!IsEditMode() || isDragging || isRectDragging)
	{
		return;
	}

	const ImGuiIO& io = ImGui::GetIO();

	// テキスト入力中・ウィジェット操作中は ImGui 側の操作を優先する
	if (!io.KeyCtrl || io.WantTextInput || ImGui::IsAnyItemActive())
	{
		return;
	}

	if (ImGui::IsKeyPressed(ImGuiKey_Z))
	{
		// Ctrl+Shift+Z はやり直し
		if (io.KeyShift)
		{
			Redo(scene);
		}
		else
		{
			Undo(scene);
		}
	}
	else if (ImGui::IsKeyPressed(ImGuiKey_Y))
	{
		Redo(scene);
	}
}

// Ctrl+C で選んでいるものを覚え、Ctrl+V で貼り付ける。
//
// オブジェクトが選ばれていればそれを、
// 選ばれていなければエリアを対象にする。
// 貼り付け先はマウスの位置。続けて押せば、押した場所に次々置ける
// 範囲選択で拾うもの：ステージに置いた（保存される）もので、作り直せるもの。
// プレイヤーは 1 人しかいないので、まとめて消したり複製したりしないように外す
bool EditorUI::IsRangeSelectable(Scene& scene, GameObject& obj) const
{
	return obj.IsLayoutObject() &&
		!obj.GetPrefabName().empty() &&
		obj.GetTag() != ObjectTag::PLAYER &&
		!scene.IsPendingDestroy(&obj) &&
		!IsObjectScreenSpace(obj);
}

bool EditorUI::IsInGroupSelection(const GameObject* obj) const
{
	return std::ranges::find(selectedObjects, obj) != selectedObjects.end();
}

void EditorUI::ClearGroupSelection()
{
	selectedObjects.clear();
	isMarqueeDragging = false;
	isGroupDragging = false;
	groupDragAnchor = nullptr;
	marqueeClickTarget = nullptr;
}

void EditorUI::SetSelection(std::vector<GameObject*> objects)
{
	ClearGroupSelection();
	isDragging = false;

	if (objects.size() >= 2)
	{
		selectedObjects = std::move(objects);
		selectedObject = nullptr;
	}
	else
	{
		selectedObject = objects.empty() ? nullptr : objects.front();
	}
}

void EditorUI::FinishMarquee(Scene& scene, const Camera2D& camera)
{
	isMarqueeDragging = false;

	const ImGuiIO& io = ImGui::GetIO();

	// 離したときにマウスがウィンドウの外へ出ていたら、何も変えずにやめる
	if (!ImGui::IsMousePosValid())
	{
		marqueeClickTarget = nullptr;
		return;
	}

	const DirectX::XMFLOAT2 mouse = { io.MousePos.x, io.MousePos.y };

	// ほとんど動かさずに離したら、ただのクリックとして扱う（背景を選ぶ・選びをやめる）。
	// 4px は手ぶれでクリックが範囲選択にならない程度の幅
	constexpr float clickTolerance = 4.f;

	if (std::abs(mouse.x - marqueeStartScreen.x) < clickTolerance &&
		std::abs(mouse.y - marqueeStartScreen.y) < clickTolerance)
	{
		if (!io.KeyShift)
		{
			ClearGroupSelection();
			selectedObject = marqueeClickTarget;
		}

		marqueeClickTarget = nullptr;
		return;
	}

	marqueeClickTarget = nullptr;

	const DirectX::XMFLOAT2 end = ScreenToWorld(mouse, camera.GetPosition(), false);
	const DirectX::XMFLOAT2 rectMin = { (std::min)(marqueeStartWorld.x, end.x), (std::min)(marqueeStartWorld.y, end.y) };
	const DirectX::XMFLOAT2 rectMax = { (std::max)(marqueeStartWorld.x, end.x), (std::max)(marqueeStartWorld.y, end.y) };

	// Shift を押しながら囲んだときは、今選んでいるものに足す
	std::vector<GameObject*> result;

	if (io.KeyShift)
	{
		result = selectedObjects;

		if (selectedObject != nullptr && IsRangeSelectable(scene, *selectedObject))
		{
			result = { selectedObject };
		}
	}

	// 範囲消しゴムと同じく、真ん中が四角に入っているものを拾う。
	// 少しでもかかったものまで拾うと、横長の床などが思わぬところで入ってしまう
	for (const auto& objPtr : scene.GetObjects())
	{
		GameObject& obj = *objPtr;

		if (!IsRangeSelectable(scene, obj))
		{
			continue;
		}

		const DirectX::XMFLOAT3 position = obj.GetTransform()->GetPosition();

		if (position.x < rectMin.x || position.x > rectMax.x ||
			position.y < rectMin.y || position.y > rectMax.y)
		{
			continue;
		}

		if (std::ranges::find(result, &obj) == result.end())
		{
			result.push_back(&obj);
		}
	}

	SetSelection(std::move(result));
}

void EditorUI::MoveGroup(const Camera2D& camera)
{
	if (groupDragAnchor == nullptr ||
		groupDragStartPositions.size() != selectedObjects.size())
	{
		isGroupDragging = false;
		groupDragAnchor = nullptr;
		return;
	}

	const auto anchorIt = std::ranges::find(selectedObjects, groupDragAnchor);

	if (anchorIt == selectedObjects.end())
	{
		isGroupDragging = false;
		groupDragAnchor = nullptr;
		return;
	}

	const size_t anchorIndex = static_cast<size_t>(anchorIt - selectedObjects.begin());
	const DirectX::XMFLOAT3 anchorStart = groupDragStartPositions[anchorIndex];

	const ImGuiIO& io = ImGui::GetIO();
	const DirectX::XMFLOAT2 world = ScreenToWorld({ io.MousePos.x, io.MousePos.y }, camera.GetPosition(), false);

	DirectX::XMFLOAT2 anchorPos = { world.x + groupDragOffset.x, world.y + groupDragOffset.y };

	// つかんだものだけをマス目に合わせ、ほかは同じだけずらす。
	// 1 つずつ合わせると、大きさの違うもの（1 マスと横長の床など）の並びが崩れる
	if (isGridEnabled && !io.KeyAlt)
	{
		anchorPos = SnapToGrid(anchorPos, groupDragAnchor->GetTransform()->GetScale());
	}

	const DirectX::XMFLOAT2 delta = { anchorPos.x - anchorStart.x, anchorPos.y - anchorStart.y };

	for (size_t i = 0; i < selectedObjects.size(); ++i)
	{
		const DirectX::XMFLOAT3 start = groupDragStartPositions[i];
		selectedObjects[i]->GetTransform()->SetPosition({ start.x + delta.x, start.y + delta.y, start.z });
		WakeObjRb(*selectedObjects[i], true);
	}
}

void EditorUI::DeleteSelection(Scene& scene)
{
	std::vector<GameObject*> targets = selectedObjects;

	// 1 つだけ選んでいるときも Delete で消せるようにする（プレイヤーは消さない）
	if (targets.empty() && selectedObject != nullptr && IsRangeSelectable(scene, *selectedObject))
	{
		targets.push_back(selectedObject);
	}

	if (targets.empty())
	{
		return;
	}

	// 範囲消しゴムと同じく、Ctrl+Z 1 回でまとめて戻せるようにする
	BeginHistoryGroup();

	for (GameObject* target : targets)
	{
		RecordDestroy(*target);
		scene.Destroy(target);   // FlushPending で実際に消える
	}

	EndHistoryGroup();

	SetSelection({});
}

void EditorUI::HandleSelectionKeys(Scene& scene)
{
	if (!IsEditMode() || isDragging || isMarqueeDragging || isGroupDragging)
	{
		return;
	}

	const ImGuiIO& io = ImGui::GetIO();

	if (io.WantTextInput || ImGui::IsAnyItemActive())
	{
		return;
	}

	if (ImGui::IsKeyPressed(ImGuiKey_Delete, false))
	{
		DeleteSelection(scene);
		return;
	}

	// Esc は、ブラシや矩形ツールを持っているときは「ツールを放す」に使うので、そのときは触らない
	if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) &&
		!selectedObjects.empty() &&
		!IsBrushActive() && !IsRectToolActive() && !isAreaToolActive)
	{
		SetSelection({});
	}
}

void EditorUI::DrawMarquee(const Camera2D& camera)
{
	if (!isMarqueeDragging || !ImGui::IsMousePosValid())
	{
		return;
	}

	const ImGuiIO& io = ImGui::GetIO();
	const ImVec2 start = WorldToScreen(marqueeStartWorld, camera.GetPosition(), false);
	const ImVec2 end = io.MousePos;

	const ImVec2 boxMin = { (std::min)(start.x, end.x), (std::min)(start.y, end.y) };
	const ImVec2 boxMax = { (std::max)(start.x, end.x), (std::max)(start.y, end.y) };

	// 選んだものの枠（黄色）と同じ色にして、「これで選ぶ」と分かるようにする
	ImDrawList* drawList = ImGui::GetForegroundDrawList();
	drawList->AddRectFilled(boxMin, boxMax, IM_COL32(255, 200, 0, 40));
	drawList->AddRect(boxMin, boxMax, IM_COL32(255, 200, 0, 230), 0.f, 0, 1.5f);
}

void EditorUI::DrawGroupInspector(Scene& scene)
{
	ImGui::Text("%zu 個を選択中", selectedObjects.size());

	// 何がいくつ入っているか。思っていないものまで囲んでいないか確かめられるように
	std::map<std::string, int> counts;

	for (GameObject* obj : selectedObjects)
	{
		counts[obj->GetPrefabName()] += 1;
	}

	for (const auto& [prefabName, count] : counts)
	{
		ImGui::BulletText("%s × %d", prefabName.c_str(), count);
	}

	ImGui::Separator();

	if (ImGui::Button("まとめて消す"))
	{
		DeleteSelection(scene);
		return;
	}

	ImGui::SameLine();

	if (ImGui::Button("選択をやめる"))
	{
		SetSelection({});
		return;
	}

	ImGui::Separator();
	ImGui::TextDisabled("どれかをつかむと、まとめて動く");
	ImGui::TextDisabled("Delete で消す（Ctrl+Z で戻せる）");
	ImGui::TextDisabled("Ctrl+C / Ctrl+V で複製");
	ImGui::TextDisabled("Shift+クリック・Shift+ドラッグで足す");
	ImGui::TextDisabled("Esc で選択をやめる");
}

void EditorUI::HandleClipboard(Scene& scene, const Camera2D& camera)
{
	if (!IsEditMode() || isDragging || isRectDragging ||
		isAreaMoving || isAreaResizing || isMarqueeDragging || isGroupDragging)
	{
		return;
	}

	const ImGuiIO& io = ImGui::GetIO();

	// テキスト入力中・ウィジェット操作中は ImGui 側の操作を優先する
	if (!io.KeyCtrl || io.WantTextInput || ImGui::IsAnyItemActive())
	{
		return;
	}

	// マス目に合わせる。グリッドを切っていればそのまま
	const auto snap = [&](const float value)
		{
			if (!isGridEnabled || gridSize <= 0.f)
			{
				return value;
			}

			return std::round(value / gridSize) * gridSize;
		};

	if (ImGui::IsKeyPressed(ImGuiKey_C))
	{
		// 範囲選択しているなら、まとめて覚える。
		// 貼るときの基準にするため、全体を囲む四角の真ん中も覚えておく
		if (!selectedObjects.empty())
		{
			groupClipboard.clear();

			DirectX::XMFLOAT2 boxMin = { FLT_MAX, FLT_MAX };
			DirectX::XMFLOAT2 boxMax = { -FLT_MAX, -FLT_MAX };

			for (GameObject* obj : selectedObjects)
			{
				if (obj->GetPrefabName().empty())
				{
					continue;
				}

				groupClipboard.push_back(TakeSnapshot(*obj));

				const DirectX::XMFLOAT3 position = obj->GetTransform()->GetPosition();
				boxMin = { (std::min)(boxMin.x, position.x), (std::min)(boxMin.y, position.y) };
				boxMax = { (std::max)(boxMax.x, position.x), (std::max)(boxMax.y, position.y) };
			}

			if (!groupClipboard.empty())
			{
				groupClipboardCenter = { (boxMin.x + boxMax.x) * 0.5f, (boxMin.y + boxMax.y) * 0.5f };
				hasGroupClipboard = true;
				hasObjectClipboard = false;
				hasAreaClipboard = false;
			}

			return;
		}

		// オブジェクトが選ばれていれば、そちらを優先する。
		// プレハブ名がないものは作り直せないので覚えない
		if (selectedObject != nullptr &&
			!selectedObject->GetPrefabName().empty())
		{
			objectClipboard = TakeSnapshot(*selectedObject);
			hasObjectClipboard = true;
			hasAreaClipboard = false;
			hasGroupClipboard = false;
		}
		else if (selectedArea >= 0 && selectedArea < StageAreas::Count())
		{
			areaClipboard = StageAreas::areas[selectedArea];
			hasAreaClipboard = true;
			hasObjectClipboard = false;
			hasGroupClipboard = false;
		}

		return;
	}

	if (!ImGui::IsKeyPressed(ImGuiKey_V))
	{
		return;
	}

	// ----------------------------------------- 範囲選択したものを貼る
	if (hasGroupClipboard)
	{
		// まとまりの真ん中をマウスの位置へ。パネルの上で押したときは 1 マス右へずらす
		DirectX::XMFLOAT2 target = { groupClipboardCenter.x + gridSize, groupClipboardCenter.y };

		if (!io.WantCaptureMouse)
		{
			target = ScreenToWorld({ io.MousePos.x, io.MousePos.y }, camera.GetPosition(), false);
		}

		// ずらす量をマス目に合わせる。元がマス目にそろっていれば、貼ったものもそろったままになる
		const DirectX::XMFLOAT2 delta = {
			snap(target.x - groupClipboardCenter.x),
			snap(target.y - groupClipboardCenter.y)
		};

		std::vector<GameObject*> added;

		BeginHistoryGroup();

		for (const ObjectSnapshot& source : groupClipboard)
		{
			ObjectSnapshot paste = source;
			paste.position.x += delta.x;
			paste.position.y += delta.y;

			GameObject* obj = Respawn(scene, paste);

			if (obj == nullptr)
			{
				continue;
			}

			WakeObjRb(*obj, true);
			RecordCreate(*obj);
			added.push_back(obj);
		}

		EndHistoryGroup();

		// 貼ったものを選んでおくと、そのままつかんで位置を直せる
		SetSelection(std::move(added));
		return;
	}

	// ----------------------------------------- オブジェクトを貼る
	if (hasObjectClipboard)
	{
		ObjectSnapshot paste = objectClipboard;

		// 背景は継ぎ目ができると困るので、
		// マウスではなく元の 1 枚ぶん右へきっちり並べる
		const bool isBackground = paste.prefabName == "background";

		if (isBackground)
		{
			const float width = std::abs(paste.scale.x);

			paste.position.x +=
				width > 0.f ? width : gridSize;
		}
		else if (!io.WantCaptureMouse)
		{
			const DirectX::XMFLOAT2 world = ScreenToWorld(
				{ io.MousePos.x, io.MousePos.y },
				camera.GetPosition(),
				false);

			paste.position.x = snap(world.x);
			paste.position.y = snap(world.y);
		}
		else
		{
			paste.position.x +=
				gridSize > 0.f ? gridSize : 1.f;
		}

		GameObject* added = Respawn(scene, paste);

		if (added == nullptr)
		{
			return;
		}

		WakeObjRb(*added, true);
		RecordCreate(*added);

		selectedObject = added;
		isDragging = false;

		// 続けて押したときに、同じ場所へ重ならないようにする
		objectClipboard.position = paste.position;

		return;
	}

	// ----------------------------------------- エリアを貼る
	if (!hasAreaClipboard)
	{
		return;
	}

	StageAreas::Area paste = areaClipboard;

	// 大きさは変えないので、先に覚えておく
	const float width = areaClipboard.Width();
	const float height = areaClipboard.Height();

	if (!io.WantCaptureMouse)
	{
		// マウスの位置が区画の真ん中に来るように置く
		const DirectX::XMFLOAT2 world = ScreenToWorld(
			{ io.MousePos.x, io.MousePos.y }, camera.GetPosition(), false);

		paste.minX = snap(world.x - width * 0.5f);
		paste.minY = snap(world.y - height * 0.5f);
	}
	else
	{
		// パネルの上で押したときは、元の区画の右どなりに置く
		paste.minX = areaClipboard.minX + (width > 0.f ? width : gridSize);
		paste.minY = areaClipboard.minY;
	}

	paste.maxX = paste.minX + width;
	paste.maxY = paste.minY + height;
	paste.name = NextAreaName();

	StageAreas::areas.push_back(std::move(paste));

	// 貼ったものを選んでおくと、そのまま線をつかんで直せる
	selectedArea = StageAreas::Count() - 1;
	selectedObject = nullptr;
}

void EditorUI::ClearHistory()
{
	undoHistory.clear();
	redoHistory.clear();
	historyGroup = 0;

	// シーンが作り直されるときに呼ばれる。比べる元も、読み込み終わってから取り直す
	hasBaseline = false;
	baselineObjects.clear();

	// 読み直したあとは、タイルのつながりも貼り直す
	isAutoTileDirty = true;
}