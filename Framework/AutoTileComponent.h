#pragma once

#include <algorithm>
#include <cmath>
#include <unordered_set>
#include <vector>

#include "AnimatorComponent.h"
#include "GameObject.h"
#include "MonoBehavior.h"
#include "Scene.h"
#include "TransformComponent.h"

// 地形のオートタイル。
//
// マリオメーカーと同じ考え方で、周囲 8 マスに仲間がいるかどうかで
// 絵を切り替える。1 枚のタイルセット（8 列 x 6 行）から 1 コマを選ぶ。
//
// 斜めは「その両脇が繋がっているとき」だけ意味を持つので、
// 256 通りは 47 種類に畳める。どの組み合わせがどのコマかは
// tileIndexFromMask が持っている（絵を作ったスクリプトと同じ表）
class AutoTileComponent : public MonoBehavior
{
public:
	static int FrameForMask(int mask)
	{
		return tileIndexFromMask[mask & 255];
	}

	// タイルセットの並び
	static constexpr int sheetColumns = 8;
	static constexpr int sheetRows = 6;

	// 1 マスの大きさ
	static inline float cellSize = 64.0f;

	// 今あるすべてのオートタイル。
	// 全オブジェクト（2500 個ほど）から GetComponent で探し直すのが重かったので、
	// 作られたとき・消えたときにここへ出し入れする
	AutoTileComponent()
	{
		All().push_back(this);
		Invalidate();
	}

	~AutoTileComponent() override
	{
		// std::erase は見つけたあとも最後まで全部を調べるので、ステージ全体を消すときに
		// 2000 × 2000 回になる。シーンは作った順に消すので、前から探せばすぐ見つかる
		std::vector<AutoTileComponent*>& all = All();
		if (const auto it = std::ranges::find(all, this); it != all.end())
		{
			all.erase(it);
		}
		Invalidate();
	}

	AutoTileComponent(const AutoTileComponent&) = delete;
	AutoTileComponent& operator=(const AutoTileComponent&) = delete;

	void Start() override
	{
		// 置かれた直後は、周りも自分も貼り直す必要がある
		Invalidate();
	}

	void Update(float deltaTime) override
	{
		(void)deltaTime;

		if (owner == nullptr)
		{
			return;
		}

		Scene* scene = owner->GetContext().gameScene;

		if (scene == nullptr)
		{
			return;
		}

		// 置かれた・消された・動かされたときだけ作り直す
		RefreshCells(*scene);

		if (appliedGeneration == generation)
		{
			return;
		}

		appliedGeneration = generation;

		Apply();
	}

	// 地形が変わったことを知らせる（編集モードから呼ぶ）
	static void Invalidate()
	{
		cellsValid = false;
	}

	// シーン中のタイルをまとめて貼り直す。
	//
	// 編集モード中はゲームが止まっていて Update() が来ないので、
	// エディター側から、何か変わったかもしれないフレームにこれを呼ぶ
	// （毎フレーム呼ぶと、2500 個ぶんで 17ms ほどかかっていた）
	static void ApplyAll(Scene& scene)
	{
		Invalidate();
		RefreshCells(scene);

		for (AutoTileComponent* tile : All())
		{
			if (tile->owner != nullptr)
			{
				tile->Apply();
			}
		}
	}

private:
	static long long MakeKey(const float x, const float y)
	{
		const long long ix =
			static_cast<long long>(std::lround(x / cellSize));

		const long long iy =
			static_cast<long long>(std::lround(y / cellSize));

		return (ix << 24) ^ (iy & 0xffffff);
	}

	static std::vector<AutoTileComponent*>& All()
	{
		static std::vector<AutoTileComponent*> all;
		return all;
	}

	// オートタイルの位置を集め直す
	static void RefreshCells(Scene& scene)
	{
		const size_t objectCount = scene.GetObjects().size();

		if (cellsValid && objectCount == lastObjectCount)
		{
			return;
		}

		lastObjectCount = objectCount;
		cellsValid = true;

		cells.clear();

		for (const AutoTileComponent* tile : All())
		{
			if (tile->owner == nullptr)
			{
				continue;
			}

			const DirectX::XMFLOAT3 position =
				tile->owner->GetTransform()->GetPosition();

			cells.insert(MakeKey(position.x, position.y));
		}

		++generation;
	}

	static bool HasCell(const float x, const float y)
	{
		return cells.find(MakeKey(x, y)) != cells.end();
	}

	void Apply()
	{
		auto* anim = owner->GetComponent<AnimatorComponent>();

		if (anim == nullptr)
		{
			return;
		}

		const DirectX::XMFLOAT3 p = owner->GetTransform()->GetPosition();

		const float s = cellSize;

		// y-up なので、上は +y
		int mask = 0;

		if (HasCell(p.x, p.y + s))         { mask |= 1; }    // 上
		if (HasCell(p.x + s, p.y))         { mask |= 2; }    // 右
		if (HasCell(p.x, p.y - s))         { mask |= 4; }    // 下
		if (HasCell(p.x - s, p.y))         { mask |= 8; }    // 左
		if (HasCell(p.x - s, p.y + s))     { mask |= 16; }   // 左上
		if (HasCell(p.x + s, p.y + s))     { mask |= 32; }   // 右上
		if (HasCell(p.x + s, p.y - s))     { mask |= 64; }   // 右下
		if (HasCell(p.x - s, p.y - s))     { mask |= 128; }  // 左下

		const int frame = tileIndexFromMask[mask];

		// 前と同じコマなら貼り直さない。
		// SetAnimationRange は名前で探すので、2500 個ぶん毎回呼ぶと重い
		if (frame == appliedFrame)
		{
			return;
		}

		appliedFrame = frame;

		// 1 コマで止める
		anim->SetAnimationRange("Static", frame, frame, 1.0f, false);
	}

	// 周囲の組み合わせ（8 ビット）から、タイルセットのコマ番号へ
	static constexpr int tileIndexFromMask[256] =
	{
		 0, 1, 2, 3, 4, 5, 6, 7, 8, 9,10,11,12,13,14,15,
		 0, 1, 2, 3, 4, 5, 6, 7, 8,16,10,17,12,18,14,19,
		 0, 1, 2,20, 4, 5, 6,21, 8, 9,10,22,12,13,14,23,
		 0, 1, 2,20, 4, 5, 6,21, 8,16,10,24,12,18,14,25,
		 0, 1, 2, 3, 4, 5,26,27, 8, 9,10,11,12,13,28,29,
		 0, 1, 2, 3, 4, 5,26,27, 8,16,10,17,12,18,28,30,
		 0, 1, 2,20, 4, 5,26,31, 8, 9,10,22,12,13,28,32,
		 0, 1, 2,20, 4, 5,26,31, 8,16,10,24,12,18,28,33,
		 0, 1, 2, 3, 4, 5, 6, 7, 8, 9,10,11,34,35,36,37,
		 0, 1, 2, 3, 4, 5, 6, 7, 8,16,10,17,34,38,36,39,
		 0, 1, 2,20, 4, 5, 6,21, 8, 9,10,22,34,35,36,40,
		 0, 1, 2,20, 4, 5, 6,21, 8,16,10,24,34,38,36,41,
		 0, 1, 2, 3, 4, 5,26,27, 8, 9,10,11,34,35,42,43,
		 0, 1, 2, 3, 4, 5,26,27, 8,16,10,17,34,38,42,44,
		 0, 1, 2,20, 4, 5,26,31, 8, 9,10,22,34,35,42,45,
		 0, 1, 2,20, 4, 5,26,31, 8,16,10,24,34,38,42,46,
	};

	static inline std::unordered_set<long long> cells;
	static inline bool cellsValid = false;
	static inline size_t lastObjectCount = 0;
	static inline int generation = 0;

	int appliedGeneration = -1;
	int appliedFrame = -1;
};
