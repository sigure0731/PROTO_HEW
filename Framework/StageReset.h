#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <DirectXMath.h>

#include "GameObject.h"
#include "PrefabRegistry.h"
#include "Scene.h"
#include "SceneLayout.h"
#include "SpikeTrapComponent.h"

// 死んだとき・クリアしたときに、ステージのオブジェクトを読み込んだときの状態へ戻す。
//
// 壊れた壁・落ちたばね・消えた床・拾った鍵・開いた扉などは、それぞれのコンポーネントが
// 自分の状態を持っていて、1 つずつ「元に戻す」を書くと新しい仕掛けを足すたびに漏れる。
// そこで、読み込んだ直後に置き方（プレハブ名・位置・設定）を覚えておき、戻すときは
// 今あるものを消して、覚えた置き方から作り直す（編集モードの「戻る」と同じやり方）。
//
// 動かない地形（ブロック・足場・針など）は作り直さない。ステージ全体で 2500 個ほどあり、
// 全部作り直すと死ぬたびに止まるため。変わらないので作り直す必要もない
namespace StageReset
{
	struct Entry
	{
		std::string prefabName;
		std::string name;
		bool isLayoutObject = false;
		DirectX::XMFLOAT3 position{};
		DirectX::XMFLOAT3 rotation{};
		DirectX::XMFLOAT3 scale{};
		std::string state;

		// 今そのオブジェクトとしてシーンにあるもの（作り直すたびに変わる）
		std::uint64_t instanceId = 0;
	};

	inline std::vector<Entry>& Entries()
	{
		static std::vector<Entry> entries;
		return entries;
	}

	// 作り直さないもの。遊んでいる間に状態が変わらない、または変わってはいけないもの。
	//   checkpoint：戻ってきた先の旗が「まだ取っていない」見た目に戻るとおかしいので残す
	//   breakable_layout：Start で壊れる床・壁を作る古い仕組み。作り直すと二重にできる
	inline bool IsFixed(const std::string_view prefabName)
	{
		static constexpr std::array<std::string_view, 18> fixed =
		{
			"player",
			"block",
			"platform", "platform_layout",
			"one_way_platform", "one_way_platform_layout",
			"spike", "spike_down", "spike_right", "spike_left",
			"checkpoint", "checkpoint_layout",
			"breakable_layout",
			"background",
			"start_point", "goal", "warp",
			"tutorial_sign",
		};

		return prefabName.empty() ||
			std::ranges::find(fixed, prefabName) != fixed.end();
	}

	// シーンを読み込んだ直後（生成待ちが GetObjects() に入った直後、まだ 1 度も Update していない）に呼ぶ。
	// 動き出したあとに覚えると、落ち始めたばねなどがずれた位置で覚えられてしまう
	inline void Capture(const Scene& scene)
	{
		std::vector<Entry>& entries = Entries();
		entries.clear();

		//ストリーミング中はAreaStreamingSystemが全は位置情報を保持してるため別途記録しない
		if (scene.areaStream.enabled)
		{
			return;
		}

		for (const auto& object : scene.GetObjects())
		{
			if (IsFixed(object->GetPrefabName()))
			{
				continue;
			}

			const TransformComponent* transform = object->GetTransform();

			Entry entry;
			entry.prefabName = object->GetPrefabName();
			entry.name = object->GetName();
			entry.isLayoutObject = object->IsLayoutObject();
			entry.position = transform->GetPosition();
			entry.rotation = transform->GetRotation();
			entry.scale = transform->GetScale();
			entry.instanceId = object->GetInstanceId();

			// 設定を持たないものは文字列を作らない（EditorUI::TakeHistorySnapshot と同じ理由で軽くする）
			if (SceneLayout::HasObjectSettings(*object))
			{
				entry.state = SceneLayout::SaveObjectText(*object);
			}

			entries.push_back(std::move(entry));
		}
	}

	// 覚えた状態へ戻す。消す・作るはどちらも予約（次の FlushPending で反映）なので、
	// オブジェクトの Update の途中（プレイヤーの復帰処理）から呼んでよい
	inline void Reset(Scene& scene)
	{
		//ストリーミング使用時はエリア管理システムに復元を依頼
		if (scene.areaStream.enabled)
		{
			scene.areaStream.RequestReset();

			return;
		}

		std::vector<Entry>& entries = Entries();

		if (entries.empty())
		{
			return;
		}

		// ID から探すのを 1 回の走査で済ませる。1 つずつ FindByInstanceId すると
		// 覚えた数 × 全オブジェクト（2500 個ほど）たどることになる
		std::unordered_map<std::uint64_t, GameObject*> alive;
		alive.reserve(scene.GetObjects().size());

		for (const auto& object : scene.GetObjects())
		{
			if (!scene.IsPendingDestroy(object.get()))
			{
				alive.emplace(object->GetInstanceId(), object.get());
			}
		}

		for (Entry& entry : entries)
		{
			if (const auto it = alive.find(entry.instanceId); it != alive.end())
			{
				// 針の罠は、出した針を別のオブジェクトとして持っている。
				// 罠の OnDestroy では消せない（SpikeTrapComponent の OnDestroy を参照）ので、ここで消す
				if (auto* trap = it->second->GetComponent<SpikeTrapComponent>())
				{
					trap->DestroySpike();
				}

				scene.Destroy(it->second);
			}

			if (!PrefabRegistry::Instance().Find(entry.prefabName))
			{
				continue;
			}

			GameObject* object = entry.isLayoutObject
				? scene.InstantiateAsLayout(entry.prefabName, entry.position)
				: scene.Instantiate(entry.prefabName, entry.position);

			if (object == nullptr)
			{
				continue;
			}

			// 先に設定を戻し、そのあと名前と Transform を上書きする（EditorUI::ApplySnapshot と同じ順）
			if (!entry.state.empty())
			{
				SceneLayout::ApplyObjectText(*object, entry.state);
			}

			TransformComponent* transform = object->GetTransform();
			object->SetName(entry.name);
			transform->SetPosition(entry.position);
			transform->SetRotation(entry.rotation);
			transform->SetScale(entry.scale);

			entry.instanceId = object->GetInstanceId();
		}
	}
}
