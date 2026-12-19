#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

#include "BoxCollider2D.h"
#include "GameObject.h"
#include "MonoBehavior.h"
#include "ObjectTags.h"
#include "PlayerController.h"
#include "Rigidbody2DComponent.h"
#include "Scene.h"
#include "TransformComponent.h"

// 重力で落ちる 1 マスのもの（重力つきのばね・重力つきの壊れる壁）。
//
// 下に支えが無くなったら（下のブロックが壊れた、消える床が消えた）真下へ落ち、
// 下の地形に乗ったら止まる。横へは一切動かない（横の力は受けない）。
// 落ちてきてプレイヤーに当たったとき、プレイヤーが地面に立っていれば
// はさまれたとして死なせる。空中なら一緒に下へ押していき、着地したところではさむ。
//
// 物理（Rigidbody2D）の重力は使わない。
// 剛体を動かすと、プレイヤーとぶつかったときに横へ押し合ってしまうため、
// 静的な剛体のまま、ここで位置を直接動かす。
//
// 支えを探すとき、シーン全体（2500 個ほど）を毎フレーム見ると重いので、
// 自分の真下の列にあるものだけを集めておき、それだけを見る。
// 集めたものはオブジェクトが増えたり消えたりしたら集め直す（Scene::GetStructureVersion）
class GravityBodyComponent : public MonoBehavior
{
public:
	// 落ちる速さ。プレイヤーの重力（2600）にそろえ、一緒に落ちたときに離れすぎないようにする
	static constexpr float gravity = 2600.0f;
	static constexpr float maxFallSpeed = 1200.0f;

	void Update(const float deltaTime) override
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

		RefreshCacheIfNeeded(*scene);

		TransformComponent* transform = owner->GetTransform();
		DirectX::XMFLOAT3 position = transform->GetPosition();
		const float halfHeight = transform->GetScale().y * 0.5f;
		const float bottom = position.y - halfHeight;

		// 止まっている間は、支えがあるかだけ見る
		if (!isFalling)
		{
			// シーンを読み込んだ直後は、ステージのオブジェクトがまだ生成待ちで GetObjects() に入っていない。
			// そのまま調べると支えが見つからず、最初のフレームで落ち始めて下のブロックにめり込んでいた。
			// 生成待ちがある間は落ち始めない（入ったら番号が変わって集め直される）
			if (scene->HasPending())
			{
				return;
			}

			if (FindHighestTop(bottom, bottom) != noTop)
			{
				return;
			}

			isFalling = true;
			fallSpeed = 0.f;
		}

		fallSpeed = (std::min)(fallSpeed + gravity * deltaTime, maxFallSpeed);

		float newBottom = bottom - fallSpeed * deltaTime;

		// この 1 フレームで通り過ぎる範囲に、地形の上面があればそこで止まる
		const float groundTop = FindHighestTop(bottom, newBottom);

		// プレイヤーの頭が通り過ぎる範囲にあれば、そこで止める（めり込ませない）。
		// 一度つぶしたあとは、地面に着くまでプレイヤーを無視する。
		// 頭の上で止まったままだと、同じ場所に復帰したプレイヤーがまたつぶされ続けたため
		GameObject* hitPlayer = nullptr;
		const float playerTop = hasCrushed ? noTop : FindPlayerTop(bottom, newBottom, hitPlayer);

		if (groundTop != noTop && groundTop >= playerTop)
		{
			// 着地
			newBottom = groundTop;
			isFalling = false;
			fallSpeed = 0.f;
			hasCrushed = false;
		}
		else if (hitPlayer != nullptr)
		{
			newBottom = playerTop;
			CrushOrPush(*hitPlayer);
		}

		position.y = newBottom + halfHeight;
		transform->SetPosition(position);
	}

private:
	// 「上面が見つからなかった」の印
	static constexpr float noTop = -1.0e30f;

	// 支えに乗っているとみなす誤差（px）
	static constexpr float contactEpsilon = 1.0f;

	// 横の判定を内側へ狭める幅（px）。
	// 隣の列のブロックの角に引っかかって、支えがあると勘違いしないように
	static constexpr float sideInset = 2.0f;

	// 自分の列の左右（px）
	void GetColumn(float& left, float& right) const
	{
		const TransformComponent* transform = owner->GetTransform();
		const float halfWidth = transform->GetScale().x * 0.5f;
		const float centerX = transform->GetPosition().x;

		left = centerX - halfWidth + sideInset;
		right = centerX + halfWidth - sideInset;
	}

	// 支えになるもの。地形・ブロック・すり抜け床（上からは乗れる）・針（針の上に乗る）
	static bool IsSupportTag(const ObjectTag tag)
	{
		return tag == ObjectTag::GROUND ||
			tag == ObjectTag::BLOCK ||
			tag == ObjectTag::ONE_WAY_PLATFORM ||
			tag == ObjectTag::SPIKE;
	}

	void RefreshCacheIfNeeded(Scene& scene)
	{
		if (hasCache && cachedVersion == scene.GetStructureVersion())
		{
			return;
		}

		hasCache = true;
		cachedVersion = scene.GetStructureVersion();
		columnObjects.clear();
		player = nullptr;

		float left = 0.f;
		float right = 0.f;
		GetColumn(left, right);

		for (const auto& other : scene.GetObjects())
		{
			if (other.get() == owner)
			{
				continue;
			}

			const ObjectTag tag = other->GetTag();

			if (tag == ObjectTag::PLAYER)
			{
				player = other.get();
				continue;
			}

			if (!IsSupportTag(tag))
			{
				continue;
			}

			const auto* collider = other->GetComponent<BoxCollider2D>();

			// 針は当たり判定がトリガーなので、トリガーでも支えに数える
			if (collider == nullptr || (collider->IsTrigger() && tag != ObjectTag::SPIKE))
			{
				continue;
			}

			// 自分の列に掛かっているものだけ取っておく。
			// 自分は横へ動かないので、列から外れたものが支えになることはない
			const AABB box = collider->GetWorldAABB();

			if (box.max.x <= left || box.min.x >= right)
			{
				continue;
			}

			columnObjects.push_back(other.get());
		}
	}

	// 下の端が from から to へ下りる間に触れる上面のうち、いちばん高いもの。無ければ noTop。
	// from == to なら「今そこに支えがあるか」になる
	float FindHighestTop(const float from, const float to) const
	{
		float left = 0.f;
		float right = 0.f;
		GetColumn(left, right);

		float best = noTop;

		for (GameObject* other : columnObjects)
		{
			const auto* collider = other->GetComponent<BoxCollider2D>();

			// 消えている消える床などは支えにならない
			if (collider == nullptr || !collider->IsColliderActive())
			{
				continue;
			}

			const AABB box = collider->GetWorldAABB();

			// 重力つきのものどうしが積み重なっているときは、相手も動くので毎回横も確かめる
			if (box.max.x <= left || box.min.x >= right)
			{
				continue;
			}

			const float top = box.max.y;

			if (top <= from + contactEpsilon && top >= to - contactEpsilon && top > best)
			{
				best = top;
			}
		}

		return best;
	}

	// 下の端が from から to へ下りる間にプレイヤーの頭があれば、その高さ。無ければ noTop
	float FindPlayerTop(const float from, const float to, GameObject*& outPlayer) const
	{
		outPlayer = nullptr;

		if (player == nullptr)
		{
			return noTop;
		}

		const auto* collider = player->GetComponent<BoxCollider2D>();

		if (collider == nullptr)
		{
			return noTop;
		}

		float left = 0.f;
		float right = 0.f;
		GetColumn(left, right);

		const AABB box = collider->GetWorldAABB();

		if (box.max.x <= left || box.min.x >= right)
		{
			return noTop;
		}

		const float top = box.max.y;

		// 体の中まで入り込んでいる（横から入ってきた）ときも、頭で止める
		if (top >= to && box.min.y <= from)
		{
			outPlayer = player;
			return (std::min)(top, from);
		}

		return noTop;
	}

	// 落ちてきて当たったプレイヤーを、地面に立っていればつぶし、空中なら一緒に下へ押す
	void CrushOrPush(GameObject& target)
	{
		auto* controller = target.GetComponent<PlayerController>();
		auto* targetRb = target.GetComponent<Rigidbody2DComponent>();

		if (controller == nullptr || controller->IsDead())
		{
			return;
		}

		if (controller->IsGrounded())
		{
			hasCrushed = true;
			controller->Kill();
			return;
		}

		if (targetRb != nullptr)
		{
			// 横の速さには触らない（横の力は加えない）
			const DirectX::XMFLOAT2 velocity = targetRb->GetVelocity();
			targetRb->SetVelocity({ velocity.x, (std::min)(velocity.y, -fallSpeed) });
			targetRb->Wake();
		}
	}

	bool isFalling = false;
	float fallSpeed = 0.f;

	// プレイヤーをつぶしてから、まだ地面に着いていない
	bool hasCrushed = false;

	bool hasCache = false;
	unsigned int cachedVersion = 0;
	std::vector<GameObject*> columnObjects;
	GameObject* player = nullptr;
};
