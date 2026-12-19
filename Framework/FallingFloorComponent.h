#pragma once

#include <algorithm>
#include <cmath>

#include "AnimatorComponent.h"
#include "BoxCollider2D.h"
#include "BreakEffectComponent.h"
#include "GameObject.h"
#include "MonoBehavior.h"
#include "ObjectTags.h"
#include "RenderLayer.h"
#include "Rigidbody2DComponent.h"
#include "Scene.h"
#include "TransformComponent.h"
#include "AreaStreamingSystem.h"

// 消える床（プレハブ名は以前のまま falling_floor）。
//
// プレイヤーが乗ると少し待ってから揺れ始め、そのあとその場で消える。
// しばらくすると元の場所に戻る。
//
// 岩を並べた床で、揺れている間は下から小石がこぼれ、消えるときは岩のかけらになって崩れ落ちる。
// かけらは見た目だけのオブジェクト（BreakEffectComponent）で、当たり判定は持たない
//
// 以前は揺れたあと下へ落ちていき、地面にぶつかって消えていたが、
// 「落ちる」のではなく「消える」床にした。
//
// isOneWay を入れると、すり抜け床と同じく下から通り抜けられる（床ごとに選ぶ）
//
// すぐ崩れる床（プレハブ falling_floor_fast）もこのコンポーネント。
// 違うのは絵（赤茶けたひび入りの石）と、調整値（種類ごとに共有）だけ
class FallingFloorComponent : public MonoBehavior
{
public:
	// 調整値。同じ種類の床どうしで共有する。
	// 1 つ変えれば、置いてある同じ種類の床がまとめて変わる。ふつうの床とすぐ崩れる床は別
	struct Settings
	{
		// 乗ってから揺れ始めるまで
		float triggerDelay;

		// 揺れてから消えるまで
		float shakeDuration;

		// 揺れ幅（px）
		float shakeAmount;

		// 消えてから元の場所へ戻るまで
		float respawnDelay;
	};

	static inline Settings normalSettings = { 0.5f, 0.5f, 3.0f, 1.5f };

	// すぐ崩れる床。乗ってから消えるまでがふつうの床（1 秒）の 3 割ほど。
	// 揺れが短いぶん、揺れ幅を少し大きくして気づけるようにする
	static inline Settings fastSettings = { 0.1f, 0.2f, 4.0f, 1.5f };

	// すぐ崩れる床にする。プレハブを作るときに呼ぶ
	void SetFast(const bool fast)
	{
		isFast = fast;
	}

	bool IsFast() const
	{
		return isFast;
	}

	// この床が使う調整値（種類ごとに共有）
	Settings& GetSettings() const
	{
		return isFast ? fastSettings : normalSettings;
	}

	// すり抜け床と同じく、下から通り抜けられるか。これだけは床ごとに選ぶ（シーンに保存）
	bool isOneWay = false;

	// エリア解放時の状態保存
	AreaFloorState SaveAreaState() const
	{
		return
		{
			static_cast<int>(state),
			timer,
			pebbleTimer,
			effectCount
		};
	}

	// 再生成されたときに状態と経過時間を復元する
	void RestoreAreaState(
		const AreaFloorState& data,
		float elapsed)
	{
		// 解放されたときの状態を復元する
		state = static_cast<State>(data.phase);

		timer = data.timer;
		pebbleTimer = data.pebbleTimer;
		effectCount = data.effectCount;

		// 床のタグを復元する
		owner->SetTag(
			isOneWay
			? ObjectTag::ONE_WAY_PLATFORM
			: ObjectTag::GROUND);

		const auto& settings = GetSettings();

		// 通常状態以外なら範囲外での経過時間を加算する
		if (state != State::Idle)
		{
			timer += elapsed;
		}

		// ========================================
		// 待機状態
		// ========================================
		if (state == State::Waiting &&
			AreaTimerState::Reached(timer, settings.triggerDelay))
		{
			// 待機時間を消費して余った時間を引き継ぐ
			timer = (std::max)(
				0.f,
				timer - settings.triggerDelay);

			state = State::Shaking;
			pebbleTimer = 0.f;
		}

		// ========================================
		// 揺れている状態
		// ========================================
		if (state == State::Shaking)
		{
			if (AreaTimerState::Reached(
				timer, settings.shakeDuration))
			{
				// 揺れていた時間を消費する
				timer = (std::max)(
					0.f,
					timer - settings.shakeDuration);

				state = State::Broken;
				pebbleTimer = 0.f;
			}
			else
			{
				// 小石の発生タイミングを復元する
				pebbleTimer = std::fmod(
					timer,
					pebbleInterval);

				// 現在の揺れ位置を復元する
				auto pos = originalPosition;

				pos.x += std::sin(timer * shakeSpeed)
					* settings.shakeAmount;

				owner->GetTransform()->SetPosition(pos);
			}
		}

		// ========================================
		// 見た目と当たり判定を復元する
		// ========================================
		SetVisible(state != State::Broken);

		// ========================================
		// 消えている状態
		// ========================================
		if (state == State::Broken &&
			AreaTimerState::Reached(
				timer, settings.respawnDelay))
		{
			timer = (std::max)(
				timer,
				settings.respawnDelay);

			// 既存の復活処理を使用する
			UpdateBroken(0.f);
		}
	}

	void Awake() override
	{
		if (owner == nullptr)
		{
			return;
		}

		originalPosition = owner->GetTransform()->GetPosition();
	}

	void Update(const float deltaTime) override
	{
		if (owner == nullptr)
		{
			return;
		}

		// すり抜けるかどうかはタグで決まる（プレイヤーも物理も ONE_WAY_PLATFORM を見ている）。
		// インスペクターでいつ切り替えてもすぐ効くよう、毎フレーム合わせる
		const ObjectTag wantedTag = isOneWay ? ObjectTag::ONE_WAY_PLATFORM : ObjectTag::GROUND;

		if (owner->GetTag() != wantedTag)
		{
			owner->SetTag(wantedTag);
		}

		switch (state)
		{
		case State::Idle:
			UpdateIdle();
			break;

		case State::Waiting:
			UpdateWaiting(deltaTime);
			break;

		case State::Shaking:
			UpdateShaking(deltaTime);
			break;

		case State::Broken:
			UpdateBroken(deltaTime);
			break;
		}
	}

private:
	enum class State
	{
		Idle,      // 待機
		Waiting,   // 乗られた。揺れ始めるまでの間
		Shaking,   // 揺れている
		Broken     // 消えている
	};

	// この床の上に立っているプレイヤーを返す。いなければ nullptr
	GameObject* FindPlayerOnTop() const
	{
		const auto* selfCollider = owner->GetComponent<BoxCollider2D>();

		if (selfCollider == nullptr)
		{
			return nullptr;
		}

		auto* scene = owner->GetContext().gameScene;

		if (scene == nullptr)
		{
			return nullptr;
		}

		const AABB selfAABB = selfCollider->GetWorldAABB();

		for (const auto& other : scene->GetObjects())
		{
			if (other->GetTag() != ObjectTag::PLAYER)
			{
				continue;
			}

			const auto* playerCollider = other->GetComponent<BoxCollider2D>();

			if (playerCollider == nullptr)
			{
				continue;
			}

			const AABB playerAABB = playerCollider->GetWorldAABB();

			// 横に重なっていて、足元が床の上面の近くにあるか
			const float overlapX =
				(std::min)(selfAABB.max.x, playerAABB.max.x) -
				(std::max)(selfAABB.min.x, playerAABB.min.x);

			if (overlapX <= 0.f)
			{
				continue;
			}

			const float footDistance =
				std::abs(playerAABB.min.y - selfAABB.max.y);

			if (footDistance <= contactMargin)
			{
				return other.get();
			}
		}

		return nullptr;
	}

	void UpdateIdle()
	{
		if (FindPlayerOnTop() != nullptr)
		{
			state = State::Waiting;
			timer = 0.f;
		}
	}

	void UpdateWaiting(const float deltaTime)
	{
		timer += deltaTime;

		if (timer >= GetSettings().triggerDelay)
		{
			state = State::Shaking;
			timer = 0.f;
			pebbleTimer = 0.f;
		}
	}

	void UpdateShaking(const float deltaTime)
	{
		timer += deltaTime;

		// 細かく左右に震わせる。見た目だけなので当たり判定はずらさない
		const float phase = timer * shakeSpeed;
		const float offsetX = std::sin(phase) * GetSettings().shakeAmount;

		DirectX::XMFLOAT3 position = originalPosition;
		position.x += offsetX;
		owner->GetTransform()->SetPosition(position);

		// 下から小石をこぼして、崩れかけていることを見せる
		pebbleTimer += deltaTime;

		while (pebbleTimer >= pebbleInterval)
		{
			pebbleTimer -= pebbleInterval;
			SpawnPebbles();
		}

		if (timer >= GetSettings().shakeDuration)
		{
			// その場で消える。乗っているプレイヤーは足場が無くなるので、そのまま落ちる。
			// 床は消して、代わりに岩のかけらを落とす
			owner->GetTransform()->SetPosition(originalPosition);
			Hide();
			SpawnCrumble();

			state = State::Broken;
			timer = 0.f;
		}
	}

	void UpdateBroken(const float deltaTime)
	{
		timer += deltaTime;

		if (timer < GetSettings().respawnDelay)
		{
			return;
		}

		// 元の場所へ戻す。
		// プレイヤーが場所にいる間は戻さない（埋まってしまうため）
		owner->GetTransform()->SetPosition(originalPosition);

		if (FindPlayerOnTop() != nullptr)
		{
			return;
		}

		Show();

		state = State::Idle;
		timer = 0.f;
	}

	void SetVisible(const bool visible) const
	{
		if (auto* anim = owner->GetComponent<AnimatorComponent>())
		{
			anim->SetEnabled(visible);
		}

		if (auto* collider = owner->GetComponent<BoxCollider2D>())
		{
			collider->SetColliderActive(visible);
		}
	}

	void Hide() const
	{
		SetVisible(false);
	}

	void Show() const
	{
		SetVisible(true);
	}

	// 0〜1 の決まった値を返す。かけらの大きさや向きを少しずつばらけさせるため。
	// 毎回同じになるので、同じ床は同じ崩れ方をする（見比べやすい）
	static float Hash01(const int a, const int b)
	{
		unsigned int h = 2166136261u;
		h = (h ^ static_cast<unsigned int>(a)) * 16777619u;
		h = (h ^ static_cast<unsigned int>(b)) * 16777619u;
		return static_cast<float>((h ^ (h >> 15)) & 0xffffu) / 65535.f;
	}

	// 床の横幅が何マスぶんか。横に並べた消える床は 1 つのオブジェクトなので、幅で数える
	int GetColumnCount() const
	{
		const float width = owner->GetTransform()->GetScale().x;
		return (std::max)(1, static_cast<int>(std::lround(width / tileSize)));
	}

	// 見た目だけのかけらを 1 つ作る
	GameObject* SpawnEffect(
		const wchar_t* texturePath,
		const DirectX::XMFLOAT3& position,
		const float size,
		const int sortOrder,
		const DirectX::XMFLOAT2& velocity,
		const float life,
		const float gravity,
		const float endSize) const
	{
		Scene* scene = owner->GetContext().gameScene;

		if (scene == nullptr)
		{
			return nullptr;
		}

		GameObject* object = scene->Add2DObject();

		if (object == nullptr)
		{
			return nullptr;
		}

		object->SetName("CrumbleEffect");

		AnimatorComponent& anim =
			object->AddComponent<AnimatorComponent>(object->GetRenderer());
		anim.SetRenderLayer(RenderLayer::Default);
		anim.SetSortOrder(sortOrder);
		anim.SetStatic(texturePath);

		object->GetTransform()->SetScale({ size, size, 1.f });
		object->GetTransform()->SetPosition(position);

		BreakEffectComponent& effect = object->AddComponent<BreakEffectComponent>();
		effect.velocity = velocity;
		effect.life = life;
		effect.pieceGravity = gravity;
		effect.SetScaleRange(size, endSize);

		return object;
	}

	// かけらの絵。床と同じ色の石にする
	const wchar_t* GetRockTexture() const
	{
		return isFast ? L"../../assets/fx_rock_fast.png" : L"../../assets/fx_rock.png";
	}

	const wchar_t* GetSmallRockTexture() const
	{
		return isFast ? L"../../assets/fx_rock2_fast.png" : L"../../assets/fx_rock2.png";
	}

	// 揺れている間、床の裏から小石を 1 マスにつき 1 つこぼす
	void SpawnPebbles()
	{
		const int columns = GetColumnCount();
		const float left = originalPosition.x - tileSize * 0.5f * static_cast<float>(columns);

		for (int c = 0; c < columns; ++c)
		{
			++effectCount;

			const float x = left + tileSize * (static_cast<float>(c) + 0.15f + 0.7f * Hash01(effectCount, 1));
			const float size = 10.f + 5.f * Hash01(effectCount, 2);

			SpawnEffect(
				GetSmallRockTexture(),
				{ x, originalPosition.y + floorBottom, originalPosition.z },
				size,
				8,
				{ (Hash01(effectCount, 3) - 0.5f) * 40.f, 0.f },
				0.45f,
				1400.f,
				size * 0.7f);
		}
	}

	// 消えるとき、1 マスにつき岩のかけら 3 つと砂ぼこり 1 つを出す
	void SpawnCrumble()
	{
		const int columns = GetColumnCount();
		const float left = originalPosition.x - tileSize * 0.5f * static_cast<float>(columns);
		const float centerY = originalPosition.y + floorCenter;

		// かけら 3 つの、マスの中心からの横のずれと大きさ（px）。
		// 床の絵は 1 マスに石 3 つなので、それぞれの石が 1 つずつ落ちていくように見せる
		static constexpr float pieceOffsets[3] = { -18.f, 2.f, 20.f };
		static constexpr float pieceSizes[3] = { 30.f, 24.f, 28.f };

		for (int c = 0; c < columns; ++c)
		{
			const float columnX = left + tileSize * (static_cast<float>(c) + 0.5f);

			for (int i = 0; i < 3; ++i)
			{
				++effectCount;

				const float x = columnX + pieceOffsets[i];

				// 少しだけ跳ね上がってから落ちる。横には石の位置の向きへ少し広がる
				const DirectX::XMFLOAT2 velocity =
				{
					pieceOffsets[i] * 2.5f + (Hash01(effectCount, 4) - 0.5f) * 60.f,
					60.f + 110.f * Hash01(effectCount, 5)
				};

				SpawnEffect(
					i == 1 ? GetSmallRockTexture() : GetRockTexture(),
					{ x, centerY, originalPosition.z },
					pieceSizes[i],
					8,
					velocity,
					0.6f + 0.15f * Hash01(effectCount, 6),
					1900.f,
					pieceSizes[i] * 0.75f);
			}

			// 砂ぼこり。床の下からふわっと広がってすぐ消える。
			// 最初は 1 マスに 2 つ、大きく出したら、岩より目立って横一列のきのこに見えたので、
			// 1 つだけ小さく短くして、岩の後ろに置いた
			SpawnEffect(
				L"../../assets/fx_dust.png",
				{ columnX, originalPosition.y + floorBottom, originalPosition.z },
				20.f,
				7,
				{ 0.f, 20.f },
				0.25f,
				0.f,
				30.f);
		}
	}

	// 足元がこれだけ近ければ「乗っている」とみなす
	static constexpr float contactMargin = 6.0f;

	// 1 マスの大きさ（px）
	static constexpr float tileSize = 64.0f;

	// 床の絵の位置。オブジェクトの中心（マスの中心）からの高さ（px）。
	// 床はマスの上 24px（当たり判定と同じ）なので、真ん中が +20、下の辺が +8
	static constexpr float floorCenter = 20.0f;
	static constexpr float floorBottom = 8.0f;

	// 揺れている間に小石をこぼす間隔（秒）。揺れ 0.5 秒で 1 マスあたり 5〜6 個
	static constexpr float pebbleInterval = 0.09f;

	// 揺れの速さ（ラジアン毎秒）
	static constexpr float shakeSpeed = 40.0f;

	State state = State::Idle;
	float timer = 0.f;
	float pebbleTimer = 0.f;

	// かけらを出した数。ばらつきの種にする
	int effectCount = 0;

	bool isFast = false;

	DirectX::XMFLOAT3 originalPosition = { 0.f, 0.f, 0.f };
};
