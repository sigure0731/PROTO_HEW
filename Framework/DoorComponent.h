#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

#include "BreakableObjectComponent.h"
#include "GameObject.h"
#include "KeyComponent.h"
#include "MonoBehavior.h"
#include "ObjectTags.h"

// 鍵で開く扉（1 マス、通れない）。鍵（KeyComponent）を持って触れると、鍵を 1 つ使って消える。
//
// 扉は床から天井まで縦に積んで使うので、1 つ開けたら、つながっている扉（上下左右に隣り合うもの）も
// まとめて開ける。1 マスずつ鍵が要ると、積んだ数だけ鍵を置くことになってしまう。
//
// 消え方は壊れる壁と同じ（BreakableObjectComponent::Break：破片・火花・音を出して消える）
class DoorComponent : public MonoBehavior
{
public:
	// 今あるすべての扉。つながっている扉を探すのに使う
	static std::vector<DoorComponent*>& All()
	{
		static std::vector<DoorComponent*> all;
		return all;
	}

	DoorComponent()
	{
		All().push_back(this);
	}

	~DoorComponent() override
	{
		std::erase(All(), this);
	}

	DoorComponent(const DoorComponent&) = delete;
	DoorComponent& operator=(const DoorComponent&) = delete;

	void OnCollisionEnter2D(const GameObject& other) override
	{
		TryOpen(other);
	}

	// 押し付けたまま鍵を拾って戻ってきたときなど、触れ続けている間も見る
	void OnCollisionStay2D(const GameObject& other) override
	{
		TryOpen(other);
	}

private:
	void TryOpen(const GameObject& other)
	{
		if (isOpen || other.GetTag() != ObjectTag::PLAYER)
		{
			return;
		}

		if (!KeyComponent::UseHeldKey())
		{
			return;
		}

		OpenConnected();
	}

	// この扉と、つながっている扉を全部開ける
	void OpenConnected()
	{
		std::vector<DoorComponent*> toOpen = { this };
		isOpen = true;

		for (size_t i = 0; i < toOpen.size(); ++i)
		{
			for (DoorComponent* door : All())
			{
				if (!door->isOpen && toOpen[i]->IsNextTo(*door))
				{
					door->isOpen = true;
					toOpen.push_back(door);
				}
			}
		}

		for (DoorComponent* door : toOpen)
		{
			if (door->owner == nullptr)
			{
				continue;
			}

			if (const auto* breakable = door->owner->GetComponent<BreakableObjectComponent>())
			{
				breakable->Break();
			}
		}
	}

	// 上下左右に隣り合っているか。斜めはつながっていないとみなす（別の扉を巻き込まないように）
	bool IsNextTo(const DoorComponent& other) const
	{
		if (owner == nullptr || other.owner == nullptr)
		{
			return false;
		}

		const DirectX::XMFLOAT3 a = owner->GetTransform()->GetPosition();
		const DirectX::XMFLOAT3 b = other.owner->GetTransform()->GetPosition();
		const DirectX::XMFLOAT3 sizeA = owner->GetTransform()->GetScale();
		const DirectX::XMFLOAT3 sizeB = other.owner->GetTransform()->GetScale();

		const float dx = std::abs(a.x - b.x);
		const float dy = std::abs(a.y - b.y);

		// 隣り合うときの中心の間 = 半分ずつの大きさの和。1px の余裕は小数の計算のずれ
		constexpr float tolerance = 1.f;
		const float touchX = (std::abs(sizeA.x) + std::abs(sizeB.x)) * 0.5f + tolerance;
		const float touchY = (std::abs(sizeA.y) + std::abs(sizeB.y)) * 0.5f + tolerance;

		const bool sideBySide = dx <= touchX && dy < tolerance;
		const bool stacked = dy <= touchY && dx < tolerance;

		return sideBySide || stacked;
	}

	bool isOpen = false;
};
