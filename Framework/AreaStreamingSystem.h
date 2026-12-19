#pragma once

#include <memory>
#include <cstdint>
#include <string>
#include <vector>
#include <unordered_map>
#include <deque>

#include <DirectXMath.h>
#include <nlohmann/json.hpp>

class Scene;
class GameObject;
class TerrainStream;

//エリア外にでた消える床の状態
struct AreaFloorState
{
	int phase = 0;

	float timer = 0.0f;
	float pebbleTimer = 0.0f;

	int effectCount =0;
};

// 時間経過によって変化するオブジェクトの保存情報
struct AreaTimerState
{
	// 浮動小数点の誤差を考慮した時間判定
	static bool Reached(float time, float limit)
	{
		return time + 0.000001f >= limit;
	}

	// 読み込み範囲外になったゲーム時間
	// -1 はまだ一度も解放されていない状態
	double savedAt = -1.0;

	// 消える床
	AreaFloorState floor = {};

	// ばね
	float springCooldown = 0.f;
	float springBounce = 0.f;

	// 針の罠
	int trapPhase = 0;
	float trapTimer = 0.f;
};

//ステージに配置されたオブジェクト一個分の情報
struct AreaObjectData
{
	//プレハブ
	std::string prefab;

	//初期配置座標
	DirectX::XMFLOAT3 position = {};

	//JSONの設定情報
	nlohmann::ordered_json layout;

	//所属エリア
	//複数エリアにまたがる地形にも対応する
	std::vector<int> areaIndices;

	//現在生成されてるGameObjectのID
	std::uint64_t instanceId = 0;

	//プレイヤーによって取得・破壊されたか（鍵など）
	bool isConsumed = false;

	//チェックポイントが有効か
	bool isCheckpointActive = false;

	//時間経過によって変化するオブジェクトの状態
	AreaTimerState timed = {};
};

class AreaStreamingSystem
{
private:
	std::shared_ptr<TerrainStream> terrain;
	std::size_t terrainTileCount = 0;

	//現在のエリア
	int currentArea = -1;

	//カメラのスクロール開始地点
	int previousArea = -1;

	//現在の読み込みエリア数
	int loadedAreaCount = 0;

	//JSONから取得した全配置情報
	std::vector<AreaObjectData> objects;

	//スタート地点のＩＤと座標
	std::unordered_map<int, DirectX::XMFLOAT3> startPositions;

	//分割読み込み用の待機リスト
	std::deque<std::size_t> pendingLoads;

	//０なら隣接エリアもその場ですべて生成
	static constexpr std::size_t preloadBudget = 64;

	//ゲーム開始からの経過時間
	double gameTime = 0.0;

	//オブジェクトを生成する
	void SpawnObject(
		Scene& scene,
		AreaObjectData& data
	);

	//オブジェクトの状態を保存して解放
	void UnloadObject(
		Scene& scene,
		AreaObjectData& data,
		GameObject& object,
		bool preserveState
	);

public:
	void PrepareTerrain();

	bool enabled = false;

	//リトライ要求
	bool resetRequested = false;

	//プレイヤーのインスタンスID
	std::uint64_t playerId = 0;

	//JSONの配置情報を登録する
	void RegisterObject(
		const std::string& prefab,
		const DirectX::XMFLOAT3& position,
		const nlohmann::ordered_json& entry
	);

	//読み込む範囲を更新
	void Update(Scene& scene);

	//リトライを予約
	void RequestReset()
	{
		resetRequested = true;
	}

	//チェックポイントの状態更新
	void SetCheckpoint(
		Scene& scene,
		const GameObject* checkpint
	);

	//ゴールの移動先を取得
	bool FindStartPosition(
		int startId,
		DirectX::XMFLOAT3& position)const;


	//デバッグ表示用
	int GetCurrentArea() const
	{
		return currentArea;
	}

	int GetLoadedAreaCount() const
	{
		return loadedAreaCount;
	}

	std::size_t GetRegisteredObjectCount() const
	{
		return objects.size() + terrainTileCount;
	}

	//ゲーム内時間を進める
	void AdvanceTime(float deltaTime)
	{
		if(enabled && deltaTime > 0.1f)
		{
			gameTime += static_cast<double>(deltaTime);
		}
	}
};