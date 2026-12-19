#include "Scene.h"
#include "PrefabRegistry.h"
#include "SpriteVertex.h"
#include "App.h"

GameObject* Scene::Instantiate(const std::string& prefab, const DirectX::XMFLOAT3& pos)
{
	if (isClearing)
	{
		return nullptr;
	}

	const PrefabFn* prefabFunction = PrefabRegistry::Instance().Find(prefab);
	if (!prefabFunction)
	{
		assert(false && "Scene::Instantiate: unknown prefab");
		return nullptr;
	}

	MeshData quad = MakeSpriteQuad();
	auto object = std::make_unique<GameObject>(
		quad.vertices, quad.indices, context);

	object->SetName(prefab);
	object->SetPrefabName(prefab);
	object->GetTransform()->SetPosition(pos);
	(*prefabFunction)(*object);

	GameObject* raw = object.get();
	pendingSpawn.push_back(std::move(object));
	return raw;
}

GameObject* Scene::InstantiateAsLayout(const std::string& prefab, const DirectX::XMFLOAT3& pos)
{
	GameObject* object = Instantiate(prefab, pos);
	if (object)
	{
		object->SetLayoutObject(true);
	}

	return object;
}

GameObject* Scene::Add2DObject()
{
	if (isClearing)
	{
		return nullptr;
	}

	MeshData quad = MakeSpriteQuad();
	auto object = std::make_unique<GameObject>(quad.vertices, quad.indices, context);
	objects.push_back(std::move(object));

	return objects.back().get();
}

void Scene::Destroy(GameObject* object)
{
	if (!object)
	{
		return;
	}

	if (std::ranges::find(pendingDestroy, object) != pendingDestroy.end())
	{
		return;
	}

	pendingDestroy.push_back(object);
}

void Scene::Update(float deltaTime)
{
	for (auto& object : objects)
		object->Update(deltaTime);
}

void Scene::Clear()
{
	isClearing = true;

	// 1 つずつ UnregisterFromSys すると、各システムの並びを毎回全部見直すので、
	// ステージ全体（2500 個ほど）で 2500 × 2500 回になり、モードの切り替えが重かった。
	// まとめて 1 回で消す
	std::unordered_set<GameObject*> removed;
	removed.reserve(objects.size() + pendingSpawn.size());

	for (auto& obj : objects)
	{
		removed.insert(obj.get());
	}

	for (auto& obj : pendingSpawn)
	{
		removed.insert(obj.get());
	}

	UnregisterManyFromSys(removed);
	objects.clear();
	pendingSpawn.clear();
	pendingDestroy.clear();
	areaStream = AreaStreamingSystem{};
	isClearing = false;
	++structureVersion;
}

void Scene::FlushPending()
{
	// 消すものも増やすものも無いフレームがほとんど。
	// それでも下の erase_if は全オブジェクト（2500 個ほど）を毎フレーム見てしまうので、先に抜ける
	if (pendingDestroy.empty() && pendingSpawn.empty())
	{
		return;
	}

	++structureVersion;

	// 消しゴムでまとめて消したときなどに、1 つずつ消すと重い（Clear と同じ理由）。
	// 探すのも並びを毎回たどらず、集合で見る
	if (!pendingDestroy.empty())
	{
		const std::unordered_set<GameObject*> removed(pendingDestroy.begin(), pendingDestroy.end());

		if (removed.size() == 1)
		{
			UnregisterFromSys(*removed.begin());
		}
		else
		{
			UnregisterManyFromSys(removed);
		}

		std::erase_if(objects, [&removed](const std::unique_ptr<GameObject>& p)
			{
				return removed.contains(p.get());
			});

		// A pickup can be collected on the same frame it was instantiated.
		std::erase_if(pendingSpawn, [&removed](const std::unique_ptr<GameObject>& p)
			{
				return removed.contains(p.get());
			});
	}

	pendingDestroy.clear();

	for (auto& object : pendingSpawn)
	{
		objects.push_back(std::move(object));
	}
	pendingSpawn.clear();
}

bool Scene::IsPendingDestroy(const GameObject* obj) const
{
	return std::ranges::find(pendingDestroy, obj) != pendingDestroy.end();
}

GameObject* Scene::FindByInstanceId(const std::uint64_t id) const
{
	const auto matches = [id](const std::unique_ptr<GameObject>& obj)
		{
			return obj->GetInstanceId() == id;
		};

	GameObject* found = nullptr;
	if (const auto it = std::ranges::find_if(objects, matches); it != objects.end())
	{
		found = it->get();
	}
	else if (const auto spawnIt = std::ranges::find_if(pendingSpawn, matches); spawnIt != pendingSpawn.end())
	{
		found = spawnIt->get();
	}

	if (!found || IsPendingDestroy(found))
	{
		return nullptr;
	}

	return found;
}

void Scene::UnregisterFromSys(GameObject* object)
{
	context.physicsSys.Unregister(object);
	context.scriptSys.Unregister(object);

	if (auto* anim = object->GetComponent<AnimatorComponent>())
	{
		context.animationSys.Unregister(anim);
	}

	context.renderSys.Unregister(object);
}

void Scene::UnregisterManyFromSys(const std::unordered_set<GameObject*>& removed)
{
	context.physicsSys.UnregisterMany(removed);
	context.scriptSys.UnregisterMany(removed);
	context.animationSys.UnregisterMany(removed);
	context.renderSys.UnregisterMany(removed);
}