#pragma once

#include <vector>

#include "AnimatorComponent.h"
#include "GameObject.h"
#include "LookSettings.h"
#include "MonoBehavior.h"
#include "PlayerController.h"
#include "RenderLayer.h"
#include "Scene.h"

// ダッシュ中に残像を置くコンポーネント。
// あらかじめ作った残像用オブジェクトを使い回すので、毎回の生成は起きない。
// 加速しているときは虹色の残像を使う。
class AfterImageComponent : public MonoBehavior
{
public:
	// 残像を置く間隔（秒）
	float interval = 0.05f;

	// 残像が消えるまでの時間（秒）
	float life = 0.22f;

	void Start() override
	{
		player = owner->GetComponent<PlayerController>();

		Scene* scene = owner->GetContext().gameScene;

		if (scene == nullptr)
		{
			return;
		}

		// 残像はプレイヤーの形なので、見た目ごとに絵を変える（LookSettings.h）
		const bool isLook2 = Look::current == 2;

		// 通常のダッシュの残像は水色。
		// ダッシュのオーブ（tools/gen_dash_orb.py）と同じ水色で、「ダッシュの力」の色をそろえる。
		// 加速しているときは、これと見分けがつくよう虹色にする（下）
		for (int i = 0; i < normalGhostCount; ++i)
		{
			CreateGhost(
				*scene,
				isLook2 ? L"../../assets/look2/player/dango_ghost_c.png" : L"../../assets/player/player_ghost_c.png",
				-1);
		}

		// ドリフト（切り返しの慣性で滑っている間）の残像は紫。
		// 水色のふつうのダッシュ・虹色の加速と見分けて、「今は滑っている」と分かるようにする。
		// 絵は虹色の紫（_p）と同じものを使い、ドリフト専用の枠（driftColorIndex）として別に持つ
		for (int i = 0; i < normalGhostCount; ++i)
		{
			CreateGhost(
				*scene,
				isLook2 ? L"../../assets/look2/player/dango_ghost_p.png" : L"../../assets/player/player_ghost_p.png",
				driftColorIndex);
		}

		// 虹色の残像。色ごとに2体ずつ用意する
		const wchar_t* foxRainbowPaths[rainbowColorCount] =
		{
			L"../../assets/player/player_ghost_r.png",
			L"../../assets/player/player_ghost_o.png",
			L"../../assets/player/player_ghost_y.png",
			L"../../assets/player/player_ghost_g.png",
			L"../../assets/player/player_ghost_b.png",
			L"../../assets/player/player_ghost_p.png"
		};

		const wchar_t* dangoRainbowPaths[rainbowColorCount] =
		{
			L"../../assets/look2/player/dango_ghost_r.png",
			L"../../assets/look2/player/dango_ghost_o.png",
			L"../../assets/look2/player/dango_ghost_y.png",
			L"../../assets/look2/player/dango_ghost_g.png",
			L"../../assets/look2/player/dango_ghost_b.png",
			L"../../assets/look2/player/dango_ghost_p.png"
		};

		const wchar_t* const* rainbowPaths = isLook2 ? dangoRainbowPaths : foxRainbowPaths;

		for (int repeat = 0; repeat < rainbowGhostPerColor; ++repeat)
		{
			for (int color = 0; color < rainbowColorCount; ++color)
			{
				CreateGhost(*scene, rainbowPaths[color], color);
			}
		}
	}

	void Update(float deltaTime) override
	{
		if (ghosts.empty())
		{
			return;
		}

		// 寿命が切れた残像を消す
		for (Ghost& ghost : ghosts)
		{
			if (ghost.timer <= 0.f)
			{
				continue;
			}

			ghost.timer -= deltaTime;

			if (ghost.timer <= 0.f)
			{
				SetGhostVisible(ghost, false);
			}
		}

		const bool isDashing = player != nullptr && player->IsDashing();

		if (!isDashing)
		{
			spawnTimer = 0.f;
			return;
		}

		spawnTimer -= deltaTime;

		if (spawnTimer > 0.f)
		{
			return;
		}

		// 加速の段階が上がるほど、残像を細かく置いて濃く見せる
		const int stack = player != nullptr ? player->GetBoostStack() : 0;

		const float density = 1.f + static_cast<float>(stack) * 0.8f;

		spawnTimer = interval / density;

		Spawn(1.f + static_cast<float>(stack) * 0.35f, stack >= 1, player != nullptr && player->IsDrifting());
	}

private:
	struct Ghost
	{
		GameObject* object = nullptr;
		float timer = 0.f;

		// -1 なら通常色、0 以上なら虹色の何番目か
		int colorIndex = -1;
	};

	static constexpr int normalGhostCount = 6;
	static constexpr int rainbowColorCount = 6;
	static constexpr int rainbowGhostPerColor = 3;

	// ドリフトの紫の残像の枠を表す番号。虹色の番号（0〜5）・水色（-1）と重ならない値
	static constexpr int driftColorIndex = 100;

	void CreateGhost(Scene& scene, const wchar_t* path, int colorIndex)
	{
		GameObject* ghost = scene.Add2DObject();

		if (ghost == nullptr)
		{
			return;
		}

		ghost->SetName("PlayerAfterImage");

		AnimatorComponent& ghostAnim =
			ghost->AddComponent<AnimatorComponent>(ghost->GetRenderer());

		ghostAnim.SetRenderLayer(RenderLayer::Default);
		ghostAnim.SetSortOrder(9);
		ghostAnim.SetStatic(path);
		ghostAnim.SetEnabled(false);

		// SetStatic が画像の大きさでスケールを上書きするので、後から合わせる
		ghost->GetTransform()->SetScale(owner->GetTransform()->GetScale());

		ghosts.push_back({ ghost, 0.f, colorIndex });
	}

	void SetGhostVisible(Ghost& ghost, bool visible) const
	{
		if (ghost.object == nullptr)
		{
			return;
		}

		if (AnimatorComponent* ghostAnim =
			ghost.object->GetComponent<AnimatorComponent>())
		{
			ghostAnim->SetEnabled(visible);
		}
	}

	void Spawn(float lifeScale, bool useRainbow, bool isDrifting)
	{
		// ドリフト中は加速中でも紫にする（滑っていることを優先して見せる）。
		// 虹色のときは色を順番に送る
		const int wantedColor =
			isDrifting ? driftColorIndex :
			useRainbow ? nextColor % rainbowColorCount : -1;

		if (useRainbow && !isDrifting)
		{
			nextColor = (nextColor + 1) % rainbowColorCount;
		}

		// 使いたい色の中から、消えているものを探す
		Ghost* target = nullptr;

		for (Ghost& ghost : ghosts)
		{
			if (ghost.colorIndex != wantedColor)
			{
				continue;
			}

			if (ghost.timer <= 0.f)
			{
				target = &ghost;
				break;
			}

			// 空きが無ければ、いちばん古いものを使う
			if (target == nullptr || ghost.timer < target->timer)
			{
				target = &ghost;
			}
		}

		if (target == nullptr || target->object == nullptr)
		{
			return;
		}

		target->object->GetTransform()->SetPosition(
			owner->GetTransform()->GetPosition());

		target->object->GetTransform()->SetScale(
			owner->GetTransform()->GetScale());

		if (AnimatorComponent* ghostAnim =
			target->object->GetComponent<AnimatorComponent>())
		{
			ghostAnim->SetFlipX(player != nullptr && !player->IsFacingRight());
			ghostAnim->SetEnabled(true);
		}

		target->timer = life * lifeScale;
	}

	PlayerController* player = nullptr;
	std::vector<Ghost> ghosts;

	float spawnTimer = 0.f;
	int nextColor = 0;
};
