#pragma once

#include <algorithm>
#include <cmath>

#include "AnimatorComponent.h"
#include "GameObject.h"
#include "MonoBehavior.h"
#include "ObjectTags.h"
#include "PlayerController.h"
#include "Rigidbody2DComponent.h"
#include "AreaStreamingSystem.h"

// ばね（1 マス）。プレイヤーが触れると上へ跳ね上げる。
// directionX を ±1 にすると横向きのばねになり、その向きへ弾き飛ばす（プレハブ spring_right / spring_left）。
//
// 上から踏んだときだけでなく、横から触れても跳ねる。
// 見た目２のダンゴムシはジャンプできないので、上からしか効かないと
// 地面に置いたばねに乗る手段がない。
//
// 当たり判定はトリガー（すり抜ける）。地形として受け止めると、
// 着地した瞬間に速度が 0 にされてから跳ね上げることになり、1 フレーム止まって見える
class SpringComponent : public MonoBehavior
{
public:
	// 跳ね上げる高さ（px）。全てのばねで共有する（落ちる床と同じ考え方）。
	// 4 マス：ジャンプ（最大 200px 前後）では届かない高さへ行けるようにする
	static inline float bounceHeight = 256.0f;

	// 横向きのばねで弾き飛ばす横の速さ（px/秒）。これも全ての横向きのばねで共有する。
	// ダッシュの速さ（300 × 2.3 ≒ 690）より速くして、弾かれたと分かるようにする
	static inline float sideBounceSpeed = 1100.0f;

	// ダッシュで横から上向きのばねへ突っ込んだとき、反対方向が押されるのを待つ時間（秒）。全てのばねで共有する。
	// 当たる瞬間に反対を押すと反対側へ大きく跳べる技があり、押すのが早すぎる分は切り返しのドリフトで救えている。
	// 遅すぎる分を救うため、触れてからこの時間だけ当たり判定が無いものとして通り抜けさせ、
	// その間に反対を押せば、その場ですぐ跳ねる（もうばねを通り過ぎていても跳ねる）。
	// 押さなければ、時間が切れたときにまだ触れていれば今まで通り跳ね、通り過ぎていればそのまま抜ける。
	// 止めて待たせると引っかかったように見えたので、透ける形にしている。0 なら待たない
	static inline float turnWaitTime = 0.15f;

	// 弾く向き。0 は上向きのばね、+1 は右へ、-1 は左へ。プレハブが決める
	float directionX = 0.f;

	// 跳ねたときの絵（伸びきり → 戻りかけ）を出している時間。
	// PrefabRegistry.cpp の Bounce（2 コマ / 15fps）と同じ長さ
	static constexpr float bounceAnimDuration = 2.0f / 15.0f;

	// 1 回跳ねてから次に跳ねられるまで。
	// 触れている間は毎フレーム呼ばれるので、無いと上がり始めの数フレームで何度も跳ねる
	static constexpr float cooldown = 0.15f;

	// エリア解放時にばねの状態を保存する
	void SaveAreaState(AreaTimerState& out) const
	{
		out.springCooldown = cooldownTimer;
		out.springBounce = bounceAnimTimer;
	}

	// 再生成時に経過時間を反映する
	void RestoreAreaState(
		const AreaTimerState& saved,
		float elapsed)
	{
		// 再使用までの残り時間
		cooldownTimer = (std::max)(
			0.f,
			saved.springCooldown - elapsed);

		// アニメーションの残り時間
		bounceAnimTimer = (std::max)(
			0.f,
			saved.springBounce - elapsed);

		// まだアニメーション中なら途中から再開する
		if (anim && bounceAnimTimer > 0.f)
		{
			anim->SetCurrAnimation("Bounce");

			anim->Update(
				bounceAnimDuration - bounceAnimTimer);
		}
	}

	void Awake() override
	{
		if (owner != nullptr)
		{
			anim = owner->GetComponent<AnimatorComponent>();
		}

		if (anim != nullptr)
		{
			anim->SetCurrAnimation("Idle");
		}
	}

	void Update(const float deltaTime) override
	{
		cooldownTimer = (std::max)(0.f, cooldownTimer - deltaTime);

		// 反対方向を待っている間：押されたら、もう離れていてもその場ですぐ跳ねる。
		// 時間が切れたら、まだ触れていれば跳ね、通り過ぎていればそのまま見送る
		sinceTouch += deltaTime;

		if (holdingPlayer != nullptr)
		{
			holdTimer -= deltaTime;

			if (holdingPlayer->IsDead())
			{
				ReleaseHold(false);
			}
			else if (IsHeldTurnPressed())
			{
				ReleaseHold(true);
			}
			else if (holdTimer <= 0.f)
			{
				ReleaseHold(sinceTouch <= touchGraceTime);
			}
		}

		if (bounceAnimTimer > 0.f)
		{
			bounceAnimTimer -= deltaTime;

			if (bounceAnimTimer <= 0.f && anim != nullptr)
			{
				anim->SetCurrAnimation("Idle");
			}
		}
	}

	void OnCollisionEnter2D(const GameObject& other) override
	{
		TryBounce(other);
	}

	// 触れたまま落ちてきた・止まっていたときも跳ねる
	void OnCollisionStay2D(const GameObject& other) override
	{
		TryBounce(other);
	}

private:
	void TryBounce(const GameObject& other)
	{
		if (other.GetTag() != ObjectTag::PLAYER || cooldownTimer > 0.f)
		{
			return;
		}

		auto* player = const_cast<PlayerController*>(other.GetComponent<PlayerController>());
		const auto* rb = other.GetComponent<Rigidbody2DComponent>();

		if (player == nullptr || rb == nullptr)
		{
			return;
		}

		// 今も触れている（待ち時間が切れたときに、まだばねの上にいるかを見るため）
		sinceTouch = 0.f;

		if (directionX != 0.f)
		{
			// 横向き：すでにその向きへ十分速く飛んでいるとき（弾いた直後など）は何もしない
			if (rb->GetVelocity().x * directionX > sideBounceSpeed * 0.8f)
			{
				return;
			}

			player->LaunchFromSideSpring(directionX, sideBounceSpeed);
			StartBounceAnim();
			return;
		}

		// すでに上へ動いているとき（跳ね上げた直後など）は何もしない。
		// 少しの上向き速度（坂や段差の持ち上げ）では止めないよう、ゆとりを持たせる
		constexpr float risingSpeed = 50.0f;

		if (rb->GetVelocity().y > risingSpeed)
		{
			return;
		}

		// ダッシュで横から突っ込んできて、まだ反対方向を押していないなら、少しだけ待つ。
		// 進んでいる向きは dashDirection ではなく速度で見る。地上で先に反対を押していると、
		// dashDirection はもう新しい向きで、まだ滑ってきている最中のため
		const float movingX = rb->GetVelocity().x;
		const bool isTurnPressed = player->GetInputX() * movingX < 0.f;

		// 「横から」：横に速く動いていて、縦にはほとんど動いていない。
		// 上から落ちてきて踏んだとき（ダッシュジャンプで乗ったときなど）や、歩いて触れたときは待たない。
		// 空中で止めて待たせると、落ちてきた勢いが急に消えて引っかかったように見えるため
		constexpr float sideApproachSpeed = 400.0f;
		constexpr float sideApproachMaxFallSpeed = 150.0f;

		if (holdingPlayer == nullptr &&
			turnWaitTime > 0.f &&
			player->IsDashing() &&
			std::abs(movingX) > sideApproachSpeed &&
			std::abs(rb->GetVelocity().y) < sideApproachMaxFallSpeed &&
			!isTurnPressed)
		{
			holdingPlayer = player;
			holdTimer = turnWaitTime;
			holdApproachX = movingX > 0.f ? 1.f : -1.f;
			return;
		}

		// 待っている間は透ける。反対を押すか時間が切れるまで跳ねない（どちらも Update で見る）
		if (holdingPlayer == player)
		{
			return;
		}

		player->BounceFromSpring(bounceHeight, owner);
		StartBounceAnim();
	}

	// 待っているプレイヤーが、突っ込んできた向きと反対を押しているか。
	// dashDirection は地上で反対を押すとすぐ新しい向きになるので、突っ込んできたときの向きと比べる
	bool IsHeldTurnPressed() const
	{
		if (holdingPlayer == nullptr)
		{
			return false;
		}

		const float input = holdingPlayer->GetInputX();
		return input != 0.f && input * holdApproachX < 0.f;
	}

	// 待つのをやめて跳ね上げる。bounce が false なら跳ねずに離すだけ（死んだときなど）
	void ReleaseHold(const bool bounce)
	{
		PlayerController* player = holdingPlayer;
		holdingPlayer = nullptr;
		holdTimer = 0.f;

		if (player == nullptr)
		{
			return;
		}

		if (bounce && !player->IsDead())
		{
			// 反対を押していれば、BounceFromSpring の中でその向きへすぐ切り返す
			player->BounceFromSpring(bounceHeight, owner);
			StartBounceAnim();
		}
	}

	void StartBounceAnim()
	{
		cooldownTimer = cooldown;
		bounceAnimTimer = bounceAnimDuration;

		if (anim != nullptr)
		{
			anim->SetCurrAnimation("Bounce");
		}
	}

	AnimatorComponent* anim = nullptr;
	float cooldownTimer = 0.f;

	// 反対方向が押されるのを待っているプレイヤーと、待つ残り時間、突っ込んできた向き（±1）
	PlayerController* holdingPlayer = nullptr;
	float holdTimer = 0.f;
	float holdApproachX = 0.f;

	// 最後にプレイヤーが触れてからの時間。これ以内なら「まだ触れている」とみなす。
	// 触れている間は毎フレーム TryBounce が呼ばれるので、2 フレームぶん（60fps）のゆとりにしている
	static constexpr float touchGraceTime = 0.034f;
	float sinceTouch = 1.f;
	float bounceAnimTimer = 0.f;
};
