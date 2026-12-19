#pragma once
#include <unordered_set>
#include <vector>

#include "AnimatorComponent.h"

class AnimationSystem
{
public:
	void Register(AnimatorComponent* animator)
	{
		animators.push_back(animator);
	}

	void Unregister(AnimatorComponent* animator)
	{
		std::erase(animators, animator);
	}

	// まとめて消す（PhysicsSystem::UnregisterMany と同じ理由）
	void UnregisterMany(const std::unordered_set<GameObject*>& removed)
	{
		std::erase_if(animators, [&removed](const AnimatorComponent* a)
			{
				return removed.contains(a->owner);
			});
	}

	void Update(float deltaTime)
	{
		for (auto* anim : animators)
		{
			if (anim->IsEnabled())
			{
				anim->Update(deltaTime);
			}
		}
	}

private:
	std::vector<AnimatorComponent*> animators;
};
