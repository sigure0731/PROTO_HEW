#pragma once

#include <algorithm>
#include <cmath>

#include "AnimatorComponent.h"
#include "BoxCollider2D.h"
#include "GameObject.h"
#include "MonoBehavior.h"
#include "ObjectTags.h"
#include "RenderLayer.h"
#include "Rigidbody2DComponent.h"
#include "Scene.h"
#include "SpikeComponent.h"
#include "TransformComponent.h"
#include "AreaStreamingSystem.h"

// 針の罠ブロック（1 マス、プレハブ spike_trap と、速く出る spike_trap_fast）。
//
// ふつうの地形として乗れる。プレイヤーが踏んだ瞬間に予兆が始まり、
// 少し待ってからブロックの上に針が出てきて、しばらくすると引っ込む。
// 予兆の間に走り抜ければ平気だが、止まっていると刺さる。
// （最初は「離れてから出る」だったが、踏んだ瞬間に始まるほうが罠らしいので変えた）
//
// 針はふつうの針（tile_spike.png）と同じ絵・同じ当たり判定のオブジェクトを、
// 最初に出すときに作る（シーンの JSON には保存されない）。
// ブロックより奥に描くので、引っ込んでいる間はブロックに隠れて見えない
class SpikeTrapComponent : public MonoBehavior
{
public:
	// 調整値。同じ種類（見た目）の罠どうしで共有する（落ちる床と同じ考え方）。
	// ふつうの罠と速い罠で別々に持ち、片方を変えてももう片方は変わらない
	struct Settings
	{
		// プレイヤーが踏んでから、針が出始めるまで（秒）。この間が予兆の演出
		float triggerDelay;

		// 針が出きってから、引っ込み始めるまで（秒）
		float stayDuration;
	};

	// ふつうの罠。0.25 秒だと点滅が 1〜2 回しか見えず気づきにくかったので、0.4 秒にした
	static inline Settings normalSettings = { 0.4f, 1.5f };

	// 速い罠。予兆は半分。点滅が 2 回は見える長さ
	static inline Settings fastSettings = { 0.2f, 1.5f };

	// 速い罠にする。プレハブを作るときに呼ぶ
	void SetFast(const bool fast)
	{
		isFast = fast;
	}

	bool IsFast() const
	{
		return isFast;
	}

	// この罠が使う調整値（種類ごとに共有）
	Settings& GetSettings() const
	{
		return isFast ? fastSettings : normalSettings;
	}

	// エリア解放時に針の罠の状態を保存する
	void SaveAreaState(AreaTimerState& out) const
	{
		out.trapPhase = static_cast<int>(state);
		out.trapTimer = timer;
	}

	// 再生成時に経過時間を反映する
	void RestoreAreaState(
		const AreaTimerState& saved,
		float elapsed)
	{
		state = static_cast<State>(saved.trapPhase);

		timer = saved.trapTimer + elapsed;

		// 指定時間を超えていたら次の状態へ進める
		const auto step = [&](
			State from,
			float duration,
			State to)
			{
				if (state == from &&
					AreaTimerState::Reached(timer, duration))
				{
					timer = (std::max)(
						0.f,
						timer - duration);

					state = to;
				}
			};

		// 予兆中 → 針が出始める
		step(
			State::Warning,
			GetSettings().triggerDelay,
			State::Rising);

		// 針が出始める → 完全に出る
		step(
			State::Rising,
			riseDuration,
			State::Out);

		// 完全に出る → 引っ込み始める
		step(
			State::Out,
			GetSettings().stayDuration,
			State::Retracting);

		// 引っ込み始める → 待機状態
		step(
			State::Retracting,
			retractDuration,
			State::Idle);

		// 現在の状態に応じて見た目を復元する
		if (state == State::Idle)
		{
			timer = 0.f;
		}
		else if (state == State::Out)
		{
			SetSpikeRise(1.f);
		}
		else
		{
			Update(0.f);
		}
	}

	void Update(const float deltaTime) override
	{
		if (owner == nullptr)
		{
			return;
		}

		const bool isPlayerOnTop = IsPlayerOnTop();

		switch (state)
		{
		case State::Idle:
			// 踏まれた瞬間に予兆を始める
			if (isPlayerOnTop)
			{
				state = State::Warning;
				timer = 0.f;
			}
			break;

		case State::Warning:
		{
			// 予兆。出る前に「来る」と分からせる。
			// ・ブロックが赤く点滅する（だんだん速く）
			// ・針の先を少しのぞかせて、カタカタ左右に震わせる
			timer += deltaTime;

			const float triggerDelay = GetSettings().triggerDelay;
			const float progress = std::min(1.f, timer / (std::max)(triggerDelay, 0.001f));
			const float rattle = std::sin(timer * rattleSpeed) * rattleAmount;

			SetSpikeRise(warningPeek * progress, rattle);
			UpdateWarningFlash(progress, triggerDelay);

			if (timer >= triggerDelay)
			{
				SetBlockTint({ 0.f, 0.f, 0.f, 0.f });

				state = State::Rising;
				timer = 0.f;
			}
			break;
		}

		case State::Rising:
			timer += deltaTime;
			SetSpikeRise(warningPeek + (1.f - warningPeek) * std::min(1.f, timer / riseDuration));

			if (timer >= riseDuration)
			{
				state = State::Out;
				timer = 0.f;
			}
			break;

		case State::Out:
			timer += deltaTime;

			if (timer >= GetSettings().stayDuration)
			{
				state = State::Retracting;
				timer = 0.f;
			}
			break;

		case State::Retracting:
			timer += deltaTime;
			SetSpikeRise(1.f - std::min(1.f, timer / retractDuration));

			if (timer >= retractDuration)
			{
				// 引っ込んだあとにまた乗っていれば、次のフレームで Idle からもう一度始まる
				state = State::Idle;
				timer = 0.f;
			}
			break;
		}
	}

	void OnDestroy() override
	{
		// 編集モードで罠を消したときに、出しておいた針だけが残って刺さらないようにする。
		// ここで Destroy は呼ばない。OnDestroy は Scene::FlushPending の途中で呼ばれ、
		// そこで足した「消す予約」はその直後にまとめて捨てられてしまうため。隠して判定を切るだけにする
		if (spike != nullptr)
		{
			SetSpikeRise(0.f);
			spike = nullptr;
		}

		SetBlockTint({ 0.f, 0.f, 0.f, 0.f });
	}

	// 出した針のオブジェクトを消す。罠を消す前に、FlushPending の外から呼ぶ（StageReset）。
	// OnDestroy では消せずに隠すだけなので、死ぬたびに作り直すと隠れた針が溜まっていくため
	void DestroySpike()
	{
		if (spike == nullptr || owner == nullptr)
		{
			return;
		}

		if (Scene* scene = owner->GetContext().gameScene)
		{
			scene->Destroy(spike);
		}

		spike = nullptr;
	}

private:
	enum class State
	{
		Idle,        // 針は引っ込んでいる。乗られるのを待つ
		Warning,     // 踏まれた。予兆を見せて、出るのを待つ
		Rising,      // 出ている途中
		Out,         // 出きっている
		Retracting   // 引っ込んでいる途中
	};

	// 足元がこれだけ近ければ「乗っている」とみなす（落ちる床と同じ）
	static constexpr float contactMargin = 6.0f;

	// 出るのと引っ込むのにかける時間（秒）。出るのは一瞬、引っ込むのは見える速さ
	static constexpr float riseDuration = 0.06f;
	static constexpr float retractDuration = 0.2f;

	// 待っている間にのぞかせる割合（1 マスのうち）。針の先 2 割ほど
	static constexpr float warningPeek = 0.2f;

	// 予兆の点滅。1 秒あたりの点滅の回数（予兆の間ずっと同じ速さだと単調なので、後ろほど速くする）と色。
	// 回数を予兆の長さから決めるのは、速い罠で 4 回を詰め込むとちらつきにしか見えなかったため。
	// 0.4 秒で 4 回、0.2 秒で 2 回。色は針と同じ赤（gen_spike_trap.py の WARN）
	static constexpr float flashCyclesPerSecond = 10.0f;
	static constexpr DirectX::XMFLOAT4 flashColor = { 0xe0 / 255.f, 0x5a / 255.f, 0x4a / 255.f, 0.6f };

	// 予兆で針の先を震わせる速さ（ラジアン毎秒）と幅（px）。落ちる床の揺れと同じくらい
	static constexpr float rattleSpeed = 60.0f;
	static constexpr float rattleAmount = 2.0f;

	// 針の当たり判定を有効にする出具合。半分以上出たら刺さる。
	// のぞかせている間（warningPeek）は刺さらない
	static constexpr float activeRise = 0.5f;

	bool IsPlayerOnTop() const
	{
		const auto* selfCollider = owner->GetComponent<BoxCollider2D>();
		auto* scene = owner->GetContext().gameScene;

		if (selfCollider == nullptr || scene == nullptr)
		{
			return false;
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

			const float overlapX =
				(std::min)(selfAABB.max.x, playerAABB.max.x) -
				(std::max)(selfAABB.min.x, playerAABB.min.x);

			if (overlapX > 0.f &&
				std::abs(playerAABB.min.y - selfAABB.max.y) <= contactMargin)
			{
				return true;
			}
		}

		return false;
	}

	// 予兆の点滅。progress は 0〜1（予兆の始まりから終わりまで）。
	// progress の 2 乗で位相を進めると、終わりに近いほど点滅が速くなる
	void UpdateWarningFlash(const float progress, const float triggerDelay) const
	{
		const float cycles = (std::max)(1.f, triggerDelay * flashCyclesPerSecond);
		const float phase = progress * progress * cycles;
		const bool isLit = phase - std::floor(phase) < 0.5f;

		SetBlockTint(isLit ? flashColor : DirectX::XMFLOAT4{ 0.f, 0.f, 0.f, 0.f });
	}

	void SetBlockTint(const DirectX::XMFLOAT4& color) const
	{
		if (owner == nullptr)
		{
			return;
		}

		if (auto* anim = owner->GetComponent<AnimatorComponent>())
		{
			anim->SetTint(color);
		}
	}

	// 針の出具合を決める。0 で完全に引っ込み（ブロックに隠れる）、1 でブロックの上に出きる。
	// offsetX は予兆で震わせる分。見た目だけで、この間は当たり判定も切れている
	void SetSpikeRise(const float rise, const float offsetX = 0.f)
	{
		GameObject* target = GetOrCreateSpike();

		if (target == nullptr)
		{
			return;
		}

		// 毎回ブロックの位置から決める。編集モードでブロックを動かしても、針がついてくる
		const DirectX::XMFLOAT3 base = owner->GetTransform()->GetPosition();
		const float tileSize = owner->GetTransform()->GetScale().y;

		target->GetTransform()->SetPosition({ base.x + offsetX, base.y + tileSize * rise, base.z });

		if (auto* anim = target->GetComponent<AnimatorComponent>())
		{
			anim->SetEnabled(rise > 0.f);
		}

		if (auto* collider = target->GetComponent<BoxCollider2D>())
		{
			collider->SetColliderActive(rise >= activeRise);
		}
	}

	GameObject* GetOrCreateSpike()
	{
		if (spike != nullptr)
		{
			return spike;
		}

		auto* scene = owner->GetContext().gameScene;

		if (scene == nullptr)
		{
			return nullptr;
		}

		spike = scene->Add2DObject();

		if (spike == nullptr)
		{
			return nullptr;
		}

		spike->SetName("SpikeTrapSpike");
		spike->SetTag(ObjectTag::SPIKE);

		// ブロック（並び順 0）より奥に描く。引っ込んでいる間はブロックの後ろに隠れる
		auto& anim = spike->AddComponent<AnimatorComponent>(spike->GetRenderer());
		anim.SetRenderLayer(RenderLayer::Default);
		anim.SetSortOrder(-1);
		anim.SetStatic(L"../../assets/tile_spike.png");

		spike->GetTransform()->SetScale(owner->GetTransform()->GetScale());

		auto& rb = spike->AddComponent<Rigidbody2DComponent>(*spike->GetTransform(), 1.0f);
		rb.SetGravity(0.0f);
		rb.SetIsStatic(true);

		// ふつうの針（PrefabRegistry の spike）と同じ当たり判定。絵とぴったり同じ大きさ
		spike->AddComponent<BoxCollider2D>(
			DirectX::XMFLOAT2(0.5f, 21.0f / 64.0f),
			DirectX::XMFLOAT2(0.0f, -11.0f / 64.0f),
			true,
			*spike->GetTransform());

		spike->AddComponent<SpikeComponent>().SetDirection(SpikeComponent::Direction::Up);

		return spike;
	}

	State state = State::Idle;
	float timer = 0.f;
	GameObject* spike = nullptr;
	bool isFast = false;
};
