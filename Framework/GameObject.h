#pragma once
#include <cstdint>
#include <typeindex>
#include <typeinfo>
#include <vector>
#include <unordered_map>

#include "AnimationSystem.h"
#include "BoxCollider2D.h"
#include "MaterialComponent.h"
#include "MeshComponent.h"
#include "MonoBehavior.h"
#include "PhysicsSystem.h"
#include "ScriptSystem.h"
#include "RenderSystem.h"
#include "GameContext.h"
#include "ObjectTags.h"

class Rigidbody2DComponent;
class PhysicsSystem;
struct GameContext;
struct CollisionManifold;
class ModelReader;
class Renderer;

class GameObject
{
public:
	//描画リソースを作らない物理用のオブジェクト
	explicit GameObject(GameContext& ctx);

	// for 3d
	GameObject(const MaterialData& matData, const ModelReader& modelReader, GameContext& context,
		const std::wstring& vsPath = L"VertexShader.cso", const std::wstring& psPath = L"PixelShader.cso");
	// for 2d
	GameObject(const std::vector<Vertex>& vertices, const std::vector<unsigned int>& indices, GameContext& context,
		const std::wstring& vsPath = L"SpriteVertexShader.cso",
		const std::wstring& psPath = L"SpritePixelShader.cso");
	GameObject(Renderer& renderer);

	void Update(float deltaTime);

	template <typename T, typename... Args>
	T& AddComponent(Args&&... args)
	{
		std::unique_ptr<T> comp = std::make_unique<T>(std::forward<Args>(args)...);
		T& ref = *comp;
		ref.owner = this;

		if constexpr (std::is_base_of_v<MonoBehavior, T>)
		{
			scriptSystem->RegisterScript(&ref);
		}
		else if constexpr (std::is_base_of_v<AnimatorComponent, T>)
		{
			animationSystem->Register(&ref);
			renderSystem->Register(&ref);
		}
		else if constexpr (std::is_base_of_v<Rigidbody2DComponent, T>)
		{
			physicsSystem->AttachRBToEntry(this, &ref);
		}
		else if constexpr (std::is_base_of_v<Collider2D, T>)
		{
			physicsSystem->AttachColliderToEntry(this, &ref);
		}

		// 同じ種類がもうあれば差し替える（以前の map の components[typeid(T)] = と同じ動き）
		for (ComponentSlot& slot : components)
		{
			if (*slot.type == typeid(T))
			{
				slot.component = std::move(comp);
				return ref;
			}
		}

		components.push_back({ &typeid(T), std::move(comp) });
		return ref;
	}

	template <typename T>
	T* GetComponent()
	{
		for (ComponentSlot& slot : components)
		{
			if (*slot.type == typeid(T))
			{
				return static_cast<T*>(slot.component.get());
			}
		}
		return nullptr;
	}

	template <typename T>
	const T* GetComponent() const
	{
		for (const ComponentSlot& slot : components)
		{
			if (*slot.type == typeid(T))
			{
				return static_cast<const T*>(slot.component.get());
			}
		}
		return nullptr;
	}

	void NotifyColliderEnter2D(const GameObject& other) const;
	void NotifyColliderStay2D(const GameObject& other) const;
	void NotifyColliderLeave2D(const GameObject& other) const;

	void NotifyColliderEnter2D(const GameObject& other, const CollisionManifold& manifold) const;

	void NotifyColliderStay2D(const GameObject& other, const CollisionManifold& manifold) const;

	Renderer& GetRenderer() const
	{
		return *renderer;
	}

	GameContext& GetContext() const
	{
		return *context;
	}

	TransformComponent* GetTransform();
	std::vector<std::unique_ptr<MeshComponent>>& GetMeshes();

	const TransformComponent* GetTransform() const
	{
		return GetComponent<TransformComponent>();
	}

	ObjectTag GetTag() const
	{
		return tag;
	}

	void SetTag(ObjectTag inTag)
	{
		tag = inTag;
	}

	const std::string& GetName() const
	{
		return objName;
	}

	void SetName(const std::string& inName)
	{
		objName = inName;
	}

	std::string GetPrefabName() const
	{
		return prefabName;
	}

	void SetPrefabName(const std::string& inName)
	{
		prefabName = inName;
	}

	// 生成ごとに一意な ID（再利用されない）。エディタの Undo/Redo でオブジェクトを指すのに使う
	std::uint64_t GetInstanceId() const
	{
		return instanceId;
	}

	bool IsLayoutObject() const
	{
		return isLayoutObject;
	}

	void SetLayoutObject(const bool inIsLayout)
	{
		isLayoutObject = inIsLayout;
	}

private:
	ObjectTag tag = ObjectTag::DEFAULT;
	// コンポーネントは 1 つのオブジェクトに数個しかないので、並びを前から見るほうが速い。
	// 以前は unordered_map<type_index> だったが、型の名前から毎回ハッシュを作るため
	// Debug ビルドでは GetComponent 1 回が重く、全オブジェクト（2500 個ほど）に使う処理が
	// 何 ms もかかっていた。型の比べ方（type_info の ==）は前と同じ
	struct ComponentSlot
	{
		const std::type_info* type = nullptr;
		std::unique_ptr<IComponent> component;
	};

	std::vector<ComponentSlot> components;
	std::vector<std::unique_ptr<MeshComponent>> meshes;

	GameContext* context;
	Renderer* renderer = nullptr;
	ScriptSystem* scriptSystem = nullptr;
	AnimationSystem* animationSystem = nullptr;
	RenderSystem* renderSystem = nullptr;
	PhysicsSystem* physicsSystem = nullptr;

	std::string objName = "GameObject";
	std::string prefabName;
	bool isLayoutObject = false;

	inline static std::uint64_t nextInstanceId = 1;
	std::uint64_t instanceId = nextInstanceId++;
};