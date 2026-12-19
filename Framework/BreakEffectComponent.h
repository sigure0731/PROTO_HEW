#pragma once

#include <DirectXMath.h>

#include "GameObject.h"
#include "MonoBehavior.h"
#include "TransformComponent.h"

// 壊れたブロックの破片。少し飛んでから縮んで消える
class BreakEffectComponent : public MonoBehavior
{
public:
	// 飛んでいく速さ
	DirectX::XMFLOAT2 velocity = { 0.f, 0.f };

	// 消えるまでの時間
	float life = 0.45f;

	// 破片にかかる重力
	float pieceGravity = 1600.f;

	// 始めと終わりの大きさ。縮めるにも広げるにも使える
	void SetScaleRange(float from, float to)
	{
		scaleFrom = from;
		scaleTo = to;
	}

	void Update(float deltaTime) override
	{
		MonoBehavior::Update(deltaTime);

		timer += deltaTime;

		if (timer >= life || owner == nullptr)
		{
			DestroySelf();
			return;
		}

		velocity.y -= pieceGravity * deltaTime;

		TransformComponent* transform = owner->GetTransform();

		if (transform == nullptr)
		{
			return;
		}

		const DirectX::XMFLOAT3 position = transform->GetPosition();

		transform->SetPosition(
			{
				position.x + velocity.x * deltaTime,
				position.y + velocity.y * deltaTime,
				position.z
			});

		// 時間に合わせて大きさを変える
		const float ratio = timer / life;

		const float size = scaleFrom + (scaleTo - scaleFrom) * ratio;

		transform->SetScale({ size, size, 1.f });
	}

private:
	float timer = 0.f;
	float scaleFrom = 24.f;
	float scaleTo = 0.f;
};
