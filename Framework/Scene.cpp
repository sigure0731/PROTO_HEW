#include "Scene.h"
#include "PrefabRegistry.h"
#include "SpriteVertex.h"
#include "App.h"
#include "AutoTileComponent.h"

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

GameObject* Scene::AddGroundRun(DirectX::XMFLOAT3 center, float width)
{
	auto body = std::make_unique<GameObject>(context);
	body->SetTag(ObjectTag::GROUND);
	body->SetName("GroundRun");
	body->SetPrefabName("platform");

	auto& tr = *body->GetTransform();
	tr.SetPosition(center);
	tr.SetScale({ width, 64.f, 1.f });
	auto& rb = body->AddComponent<Rigidbody2DComponent>(tr, 1.f);
	rb.SetGravity(0.f);
	rb.SetIsStatic(true);
	body->AddComponent<BoxCollider2D>(DirectX::XMFLOAT2{ 0.5f, 0.5f },
		DirectX::XMFLOAT2{ 0.f, 0.f }, false, tr);

	auto* raw = body.get();
	pendingSpawn.push_back(std::move(body));
	return raw;
}

void Scene::ShowTerrainTile(int slot, DirectX::XMFLOAT3 pos)
{
	if (static_cast<std::size_t>(slot) == terrainSprites.size())
	{
		const auto quad = MakeSpriteQuad();
		auto obj = std::make_unique<GameObject>(quad.vertices, quad.indices, context);
		auto& anim = obj->AddComponent<AnimatorComponent>(context.renderer);
		// 静止画の更新は SetTerrainMask だけで行う
		context.animationSys.Unregister(&anim);
		anim.SetRenderLayer(RenderLayer::Default);
		anim.SetSortOrder(0);
		anim.SetSheet(L"../../assets/tile_ground_auto.png",
			AutoTileComponent::sheetColumns, AutoTileComponent::sheetRows);
		anim.SetTileSize({ 0.f, 0.f });
		obj->GetTransform()->SetScale({ 64.f, 64.f, 1.f });
		terrainSprites.push_back(std::move(obj));
	}
	auto& obj = *terrainSprites.at(slot);
	obj.GetTransform()->SetPosition(pos);
	obj.GetComponent<AnimatorComponent>()->SetEnabled(true);
}

void Scene::HideTerrainTile(int slot)
{
	terrainSprites.at(slot)->GetComponent<AnimatorComponent>()->SetEnabled(false);
}

void Scene::SetTerrainMask(int slot, int mask)
{
	const int frame = AutoTileComponent::FrameForMask(mask);
	auto* anim = terrainSprites.at(slot)->GetComponent<AnimatorComponent>();
	anim->SetAnimationRange("Static", frame, frame, 1.f, false);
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

	for (const auto& sprite : terrainSprites)
		removed.insert(sprite.get());

	UnregisterManyFromSys(removed);
	terrainSprites.clear();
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