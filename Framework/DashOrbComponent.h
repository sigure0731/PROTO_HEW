#pragma once

#include <algorithm>
#include <chrono>
#include <cmath>

#include "AnimatorComponent.h"
#include "GameObject.h"
#include "MonoBehavior.h"
#include "ObjectTags.h"
#include "PlayerController.h"
#include "TextRenderer.h"
#include "WindowSettings.h"

// ダッシュのオーブ（1 マス）。プレイヤーが触れるとダッシュが使えるようになる。
//
// ふわふわ上下に浮く。光る動き（絵の 4 コマ）は PrefabRegistry のアニメーション。
// 取ったら消えて、画面に「ダッシュを手に入れた！」を少しの間出す。
//
// 編集モードで「最初からダッシュを使える」にしているときは、プレイ中は出さない
//（ステージはそのままで、オーブ有り／無しを切り替えて遊び比べられるようにするため）
class DashOrbComponent : public MonoBehavior
{
public:
	// 浮き沈みの幅（px）と速さ（1 秒あたりの角度、ラジアン）。
	// 6px は 1 マス（64px）の 1 割ほど。大きいと当たり判定から外れて見え、小さいと止まって見える。
	// 2.4 は 1 往復 2.6 秒ほどの、ゆっくりした呼吸くらいの速さ
	static constexpr float bobAmplitude = 6.0f;
	static constexpr float bobSpeed = 2.4f;

	// 取ったときの文字を出しておく時間（秒）
	static constexpr float messageDuration = 3.0f;

	void Awake() override
	{
		if (owner != nullptr)
		{
			anim = owner->GetComponent<AnimatorComponent>();
		}
	}

	void Update(const float deltaTime) override
	{
		if (owner == nullptr)
		{
			return;
		}

		// 最初の Update で元の高さをおぼえる。
		// Awake の時点ではまだシーンの JSON の位置が入っていないため
		if (!hasBase)
		{
			base = owner->GetTransform()->GetPosition();
			hasBase = true;
		}

		const bool isHidden = isTaken || PlayerController::dashUnlockedAtStart;

		if (anim != nullptr)
		{
			anim->SetEnabled(!isHidden);
		}

		if (isHidden)
		{
			return;
		}

		bobTime += deltaTime;

		DirectX::XMFLOAT3 position = base;
		position.y += std::sin(bobTime * bobSpeed) * bobAmplitude;
		owner->GetTransform()->SetPosition(position);
	}

	void OnCollisionEnter2D(const GameObject& other) override
	{
		TryTake(other);
	}

	// 最初から重なっていた（オーブの上に開始位置がある）ときも取れるように
	void OnCollisionStay2D(const GameObject& other) override
	{
		TryTake(other);
	}

	// 取ったときの文字。GameScene::OnDrawUI から毎フレーム呼ぶ
	static void DrawPickupMessage(TextRenderer& text)
	{
		const double remaining = messageEndTime - Now();

		if (remaining <= 0.0)
		{
			return;
		}

		// 最後の 0.5 秒で薄くして消す
		const float alpha = static_cast<float>((std::min)(1.0, remaining / 0.5));

		// 画面の上から 3 割ほど。プレイヤー（画面の真ん中あたり）に重ならない高さ
		text.DrawScreen(
			"ダッシュを手に入れた！",
			{ WIN_WIDTH * 0.5f, WIN_HEIGHT * 0.28f },
			{ 0.4f, 1.f, 1.f, alpha }, 3.f, TextAlign::Center);

		text.DrawScreen(
			"左クリック / Shift（コントローラーは X / RB）で走る",
			{ WIN_WIDTH * 0.5f, WIN_HEIGHT * 0.28f + 70.f },
			{ 1.f, 1.f, 1.f, alpha }, 1.5f, TextAlign::Center);
	}

private:
	void TryTake(const GameObject& other)
	{
		if (isTaken || PlayerController::dashUnlockedAtStart ||
			other.GetTag() != ObjectTag::PLAYER)
		{
			return;
		}

		auto* player = const_cast<PlayerController*>(other.GetComponent<PlayerController>());

		if (player == nullptr)
		{
			return;
		}

		player->UnlockDash();
		isTaken = true;

		if (anim != nullptr)
		{
			anim->SetEnabled(false);
		}

		messageEndTime = Now() + messageDuration;
	}

	// 文字の表示はオーブが消えた後も続くので、オーブごとの Update ではなく時刻で数える
	static double Now()
	{
		using namespace std::chrono;
		return duration<double>(steady_clock::now().time_since_epoch()).count();
	}

	static inline double messageEndTime = 0.0;

	AnimatorComponent* anim = nullptr;
	DirectX::XMFLOAT3 base = {};
	bool hasBase = false;
	bool isTaken = false;
	float bobTime = 0.f;
};
