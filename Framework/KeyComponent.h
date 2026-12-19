#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

#include "AnimatorComponent.h"
#include "BreakEffectComponent.h"
#include "GameObject.h"
#include "MonoBehavior.h"
#include "ObjectTags.h"
#include "Rigidbody2DComponent.h"
#include "Scene.h"

// 鍵（1 マス）。プレイヤーが触れると拾い、プレイヤーの後ろについてくる。
// 鍵を持ったまま扉（DoorComponent）に触れると、鍵を 1 つ使って扉が消える。
//
// 拾った鍵を消さずについてこさせるのは、「今、鍵を持っている」が画面を見て分かるようにするため。
// 数を画面の隅に出すだけだと、走っている間は目に入らない。
// 2 つ以上持っているときは、列になってついてくる（1 つ前の鍵を追いかける）。
//
// 死んだとき・クリアしたときは、扉と一緒に置いた場所へ戻る（StageReset）。拾い直しになる
class KeyComponent : public MonoBehavior
{
public:
	// 置いてあるときの浮き沈み（ダッシュのオーブと同じ幅と速さ）
	static constexpr float bobAmplitude = 6.0f;
	static constexpr float bobSpeed = 2.4f;

	// ついてくるときの位置：前の物（プレイヤーか 1 つ前の鍵）から、進む向きの後ろへ 44px、上へ 24px。
	// 44px はプレイヤーの当たり判定の幅（56px）より少し短く、体に半分重なるくらい。
	// 上へずらすのは、地面に埋まって見えないようにするため
	static constexpr float followBack = 44.0f;
	static constexpr float followLift = 24.0f;

	// 追いかける速さ。大きいほどぴったりつく。10 は 0.1 秒で 6 割ほど縮まる、ふわっとした遅れ
	static constexpr float followSharpness = 10.0f;

	// 持っている鍵（拾った順）。扉はこの先頭から使う
	static std::vector<KeyComponent*>& Held()
	{
		static std::vector<KeyComponent*> held;
		return held;
	}

	KeyComponent() = default;

	~KeyComponent() override
	{
		std::erase(Held(), this);
	}

	KeyComponent(const KeyComponent&) = delete;
	KeyComponent& operator=(const KeyComponent&) = delete;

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
		// Awake の時点ではまだシーンの JSON の位置が入っていないため（DashOrbComponent と同じ）
		if (!hasBase)
		{
			base = owner->GetTransform()->GetPosition();
			hasBase = true;
		}

		if (!isHeld)
		{
			bobTime += deltaTime;

			DirectX::XMFLOAT3 position = base;
			position.y += std::sin(bobTime * bobSpeed) * bobAmplitude;
			owner->GetTransform()->SetPosition(position);
			return;
		}

		Follow(deltaTime);
	}

	void OnCollisionEnter2D(const GameObject& other) override
	{
		TryPick(other);
	}

	// 最初から重なっていた（鍵の上に開始位置がある）ときも拾えるように
	void OnCollisionStay2D(const GameObject& other) override
	{
		TryPick(other);
	}

	// 持っている鍵を 1 つ使う。使えたら true。
	// 使った鍵は光って消える
	static bool UseHeldKey()
	{
		if (Held().empty())
		{
			return false;
		}

		KeyComponent* key = Held().front();
		Held().erase(Held().begin());
		key->Consume();
		return true;
	}

private:
	void TryPick(const GameObject& other)
	{
		if (isHeld || isUsed || other.GetTag() != ObjectTag::PLAYER)
		{
			return;
		}

		isHeld = true;
		player = &other;
		Held().push_back(this);

		SpawnSparkle(8, 320.f);
	}

	void Follow(const float deltaTime)
	{
		if (player == nullptr)
		{
			return;
		}

		// プレイヤーの進む向き。止まっている間は前の向きのまま（止まるたびに鍵が反対へ回り込まないように）
		if (const auto* rb = player->GetComponent<Rigidbody2DComponent>())
		{
			const float vx = rb->GetVelocity().x;

			// 10px/秒 より遅いのは、止まりかけの揺れとみなして向きを変えない
			if (std::abs(vx) > 10.f)
			{
				facing = vx > 0.f ? 1.f : -1.f;
			}
		}

		// 追いかける相手：先頭の鍵はプレイヤー、2 つ目からは 1 つ前の鍵
		DirectX::XMFLOAT3 leader = player->GetTransform()->GetPosition();
		const auto it = std::ranges::find(Held(), this);

		if (it != Held().end() && it != Held().begin())
		{
			leader = (*(it - 1))->owner->GetTransform()->GetPosition();
		}

		const DirectX::XMFLOAT3 position = owner->GetTransform()->GetPosition();
		const float targetX = leader.x - facing * followBack;
		const float targetY = leader.y + followLift;

		// 1 - e^(-k t)：fps が変わっても同じ速さで追いつく
		const float t = 1.f - std::exp(-followSharpness * deltaTime);

		owner->GetTransform()->SetPosition({
			position.x + (targetX - position.x) * t,
			position.y + (targetY - position.y) * t,
			position.z });
	}

	void Consume()
	{
		isHeld = false;
		isUsed = true;

		if (anim != nullptr)
		{
			anim->SetEnabled(false);
		}

		SpawnSparkle(10, 420.f);
		DestroySelf();
	}

	// 拾ったとき・使ったときの光の粒（壊れる壁の火花と同じ部品）
	void SpawnSparkle(const int count, const float speed) const
	{
		if (owner == nullptr)
		{
			return;
		}

		Scene* scene = owner->GetContext().gameScene;

		if (scene == nullptr)
		{
			return;
		}

		const DirectX::XMFLOAT3 center = owner->GetTransform()->GetPosition();

		for (int i = 0; i < count; ++i)
		{
			GameObject* spark = scene->Add2DObject();

			if (spark == nullptr)
			{
				continue;
			}

			spark->SetName("KeySparkle");

			AnimatorComponent& sparkAnim = spark->AddComponent<AnimatorComponent>(spark->GetRenderer());
			sparkAnim.SetRenderLayer(RenderLayer::Default);
			sparkAnim.SetSortOrder(10);
			sparkAnim.SetStatic(L"../../assets/break_spark.png");

			spark->GetTransform()->SetScale({ 24.f, 24.f, 1.f });
			spark->GetTransform()->SetPosition(center);

			const float angle = 6.2831853f * (static_cast<float>(i) + 0.5f) / static_cast<float>(count);

			BreakEffectComponent& fx = spark->AddComponent<BreakEffectComponent>();
			fx.velocity = { std::cos(angle) * speed, std::sin(angle) * speed };
			fx.SetScaleRange(24.f, 0.f);
			fx.life = 0.3f;
			fx.pieceGravity = 0.f;
		}
	}

	AnimatorComponent* anim = nullptr;
	const GameObject* player = nullptr;

	DirectX::XMFLOAT3 base = {};
	bool hasBase = false;
	float bobTime = 0.f;

	bool isHeld = false;
	bool isUsed = false;

	// プレイヤーの進む向き（1 = 右、-1 = 左）。鍵はこの反対側（後ろ）につく
	float facing = 1.f;
};
