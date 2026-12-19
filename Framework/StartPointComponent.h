#pragma once

#include <algorithm>
#include <vector>

#include "GameObject.h"
#include "IComponent.h"

// スタート地点の旗。ゴールに触れると、クリア演出のあと対応づけたスタート地点へ飛ぶ。
//
// ゴールとは「番号」で対応づける（GoalComponent::targetStartId）。
// オブジェクトのポインタや名前で持たないのは、シーンの JSON に保存して読み直しても、
// 旗を消して置き直しても、番号さえ合わせれば対応が切れないようにするため。
//
// 置いた旗には、今ある旗と重ならない番号を自動で振る（読み込んだときは JSON の番号で上書きされる）
class StartPointComponent : public IComponent
{
public:
	int id = 1;

	static std::vector<StartPointComponent*>& All()
	{
		static std::vector<StartPointComponent*> all;
		return all;
	}

	StartPointComponent()
	{
		id = NextFreeId();
		All().push_back(this);
	}

	~StartPointComponent() override
	{
		std::erase(All(), this);
	}

	StartPointComponent(const StartPointComponent&) = delete;
	StartPointComponent& operator=(const StartPointComponent&) = delete;

	// 番号の旗を探す。無ければ nullptr
	static StartPointComponent* Find(const int startId)
	{
		const auto it = std::ranges::find_if(All(),
			[startId](const StartPointComponent* start)
			{
				return start->id == startId;
			});

		return it != All().end() ? *it : nullptr;
	}

	// プレイヤーが飛んでくる位置。旗のマスの真ん中
	DirectX::XMFLOAT3 GetSpawnPosition() const
	{
		return owner != nullptr ? owner->GetTransform()->GetPosition() : DirectX::XMFLOAT3{};
	}

	GameObject* GetOwner() const
	{
		return owner;
	}

private:
	static int NextFreeId()
	{
		int maxId = 0;

		for (const StartPointComponent* start : All())
		{
			maxId = (std::max)(maxId, start->id);
		}

		return maxId + 1;
	}
};
