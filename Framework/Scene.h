#pragma once
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>
#include <DirectXMath.h>

#include "GameObject.h"
#include "GameContext.h"
#include "AreaStreamingSystem.h"

class TextRenderer;

class Scene
{
public:
	explicit Scene(GameContext& inCtx) : context(inCtx)
	{
	}

	virtual ~Scene() = default;

	//シーンごとにエリアの読み込み状態を管理
	AreaStreamingSystem areaStream;

	Scene& operator=(const Scene&) = delete;

	GameObject* Instantiate(const std::string& prefab, const DirectX::XMFLOAT3& pos);
	GameObject* InstantiateAsLayout(const std::string& prefab, const DirectX::XMFLOAT3& pos);

	//エリア管理専用
	GameObject* AddGroundRun(DirectX::XMFLOAT3 center, float width);
	void ShowTerrainTile(int slot, DirectX::XMFLOAT3 pos);
	void HideTerrainTile(int slot);
	void SetTerrainMask(int slot, int mask);

	GameObject* Add2DObject();
	void Destroy(GameObject* object);

	virtual void OnEnter()
	{
	}

	virtual void OnUpdate(float deltaTime)
	{
	}

	virtual void OnExit()
	{
	}

	virtual void OnDrawUI(TextRenderer& text)
	{
	}

	void Update(float deltaTime);

	void Clear();

	void FlushPending();

	bool IsPendingDestroy(const GameObject* obj) const;

	// オブジェクトが増えたり消えたりするたびに 1 つ進む番号。
	// 周りのオブジェクトへのポインタを取っておくもの（GravityBodyComponent）が、
	// 番号が変わったら集め直すのに使う。消えたオブジェクトを指したままにしないため
	unsigned int GetStructureVersion() const
	{
		return structureVersion;
	}

	// 作ったがまだ GetObjects() に入っていないもの（次の FlushPending で入る）や、
	// 消す予定のものがあるか
	bool HasPending() const
	{
		return !pendingSpawn.empty() || !pendingDestroy.empty();
	}

	// 生成待ち（pendingSpawn）も含めて探す。削除待ちのオブジェクトは nullptr
	GameObject* FindByInstanceId(std::uint64_t id) const;

	const std::vector<std::unique_ptr<GameObject>>& GetObjects() const
	{
		return objects;
	}

	std::vector<std::unique_ptr<GameObject>>& GetObjects()
	{
		return objects;
	}

	PhysicsSystem& GetPhysics() const
	{
		return context.physicsSys;
	}

	RenderSystem& GetRender() const
	{
		return context.renderSys;
	}

protected:
	GameContext& context;

private:
	void UnregisterFromSys(GameObject* obj);
	void UnregisterManyFromSys(const std::unordered_set<GameObject*>& removed);

	std::vector<std::unique_ptr<GameObject>> objects;
	std::vector<std::unique_ptr<GameObject>> pendingSpawn;
	//プレイ中の通常床の絵だけを保持
	std::vector<std::unique_ptr<GameObject>> terrainSprites;
	std::vector<GameObject*> pendingDestroy;
	bool isClearing = false;
	unsigned int structureVersion = 0;
};