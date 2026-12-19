#include "PlayerController.h"

#include "Gamepad.h"

#include <algorithm>
#include <cmath>
#include <format>

#include "AnimatorComponent.h"
#include "GameObject.h"
#include "Keyboard.h"
#include "Rigidbody2DComponent.h"
#include "Scene.h"
#include "SceneManager.h"
#include "TextLabel.h"
#include "BoxCollider2D.h"
#include "Collider2D.h"
#include "RetryTransitionComponent.h"
#include "CameraController.h"
#include "BreakableObjectComponent.h"
#include "BreakEffectComponent.h"
#include "Camera2D.h"
#include "SpikeComponent.h"
#include "Mouse.h"

#include "PlayerAudioComponent.h"
#include "CheckpointComponent.h"
#include "WarpComponent.h"
#include "StartPointComponent.h"
#include "StaminaComponent.h"
#include "LookSettings.h"
#include "GoalComponent.h"
#include "StageReset.h"

namespace
{
	// 仕様書 第2章：同じ動きに複数のキーを割り当てる
	constexpr unsigned char KEY_SHIFT = 0x10;
	constexpr unsigned char KEY_SPACE = 0x20;
	constexpr unsigned char KEY_LEFT_ARROW = 0x25;
	constexpr unsigned char KEY_UP_ARROW = 0x26;
	constexpr unsigned char KEY_RIGHT_ARROW = 0x27;
	constexpr unsigned char KEY_DOWN_ARROW = 0x28;
}

void PlayerController::Awake()
{
	MonoBehavior::Awake();

	rb = owner->GetComponent<Rigidbody2DComponent>();
	anim = owner->GetComponent<AnimatorComponent>();
	playerAudio = owner->GetComponent<PlayerAudioComponent>();
	if (rb != nullptr)
	{
		UpdateJumpSettings();
	}
	hp = maxHP;
	playTimer = owner->GetContext().globalContext.playTime;

	// シーンデータから読み込まれた開始位置を保存する。
	initialPosition = owner->GetTransform()->GetPosition();

	// チェックポイントに触れるまでは、開始位置を復帰地点にする。
	lastCheckpointPosition = initialPosition;

	// プレイヤーの当たり判定を取得

	playerCollider = owner->GetComponent<BoxCollider2D>();

	if (playerCollider != nullptr)
	{
		// 通常時の当たり判定の大きさと位置を保存
		normalColliderHalfExtents =
			playerCollider->GetHalfExtents();

		normalColliderOffset =
			playerCollider->GetOffset();

		// プレイヤーの現在の当たり判定を取得
		const AABB aabb = playerCollider->GetWorldAABB();

		previousPlayerBottom = aabb.min.y;
		previousPlayerTop = aabb.max.y;
		previousPlayerLeft = aabb.min.x;
		previousPlayerRight = aabb.max.x;
	}


	//加速
	speedBoost = owner->GetComponent<SpeedBoostComponent>();
	//スタミナ。
	// 見た目２はスタミナ無しで遊ぶ案なので、持っていないことにする。
	// stamina が nullptr のときは、ダッシュの開始・継続・スライディング・壁キックとも
	// スタミナを見ずに動くように元から作ってある
	stamina = Look::current == 2 ? nullptr : owner->GetComponent<StaminaComponent>();
}



void PlayerController::UpdateJumpSettings()
{
	if (rb == nullptr)
	{
		return;
	}
	// 0以下の設定値では計算しない
	if (maxJumpHeight <= 0.f)
	{
		return;
	}

	// 重力が決まっていないときだけ、
	// 昔の設定（最高地点までの時間）から重力を求める
	if (normalGravity <= 0.f)
	{
		if (jumpToApexTime <= 0.f)
		{
			return;
		}

		normalGravity =
			(2.0f * maxJumpHeight) /
			(jumpToApexTime * jumpToApexTime);
	}

	// 重力と高さからジャンプ速度を計算する
	jumpPower = std::sqrt(2.0f * normalGravity * maxJumpHeight);

	// 最高地点までの時間は結果として決まる（表示用）
	jumpToApexTime = jumpPower / normalGravity;

	rb->SetGravity(normalGravity);
}

// ============================================================
// Celeste（Player.cs）の角の補正を移植したもの
//
//   Celeste: private const int UpwardCornerCorrection = 4;
//   Celeste: private const int DashCornerCorrection   = 4;
//
// Celeste のタイルは 8px なので、4px は「半マス」にあたる。
// こちらは 1 マス = 64px なので、同じ比率は 32px になる
// ============================================================
namespace
{
	// 判定に使う余白。
	// 立っている床や、横で触れている壁を「ぶつかっている」と数えないための厚み
	constexpr float assistFootSkin = 1.0f;
	constexpr float assistHeadSkin = 1.0f;
	constexpr float assistSideSkin = 1.0f;

	// よける量を探す刻み
	constexpr float assistSearchStep = 2.0f;

	// Celeste の MoveHExact(Math.Sign(Speed.X)) / Position += (±i, -1) にあたる、
	// 補正と同時に進行方向へ 1px 押し込む量。
	// これが無いと、同じ場所で補正を繰り返すことがある
	constexpr float assistNudge = 1.0f;

	// 1 フレームで進む距離が小さいときでも、これだけは先を見る
	constexpr float assistMinProbe = 2.0f;
}

// 指定した長方形に地形が無いか調べる。
// Celeste の CollideCheck<Solid>(Position + offset) にあたる
bool PlayerController::IsAreaFree(
	const float left,
	const float right,
	const float bottom,
	const float top) const
{
	if (owner == nullptr)
	{
		return false;
	}

	auto* scene = owner->GetContext().gameScene;

	if (scene == nullptr)
	{
		return false;
	}

	(void)scene;

	// 集めてある矩形と比べるだけ。
	// シーン全体を走査していた頃は、壁ぎわでフレーム時間が倍以上に跳ねた
	for (const AABB& box : solidBoxes)
	{
		if (left < box.max.x && right > box.min.x &&
			bottom < box.max.y && top > box.min.y)
		{
			return false;
		}
	}

	return true;
}

// 近くの地形の矩形を集め直す。
//
// プレイヤーの周り数マスぶんだけ残す。
// 遠くのタイルは、どの判定にも引っかかりようがない
void PlayerController::RefreshSolidBoxes()
{
	solidBoxes.clear();

	if (owner == nullptr)
	{
		return;
	}

	auto* scene = owner->GetContext().gameScene;

	if (scene == nullptr)
	{
		return;
	}

	const DirectX::XMFLOAT3 center = owner->GetTransform()->GetPosition();

	constexpr float range = 320.f;   // 5 マスぶん

	for (const auto& other : scene->GetObjects())
	{
		if (other.get() == owner)
		{
			continue;
		}

		// すり抜け床は下から通れるので、ふさがっているとは数えない
		const ObjectTag tag = other->GetTag();

		if (tag != ObjectTag::GROUND && tag != ObjectTag::BLOCK)
		{
			continue;
		}

		auto* otherCollider = other->GetComponent<BoxCollider2D>();

		if (otherCollider == nullptr || otherCollider->IsTrigger())
		{
			continue;
		}

		const AABB box = otherCollider->GetWorldAABB();

		if (box.max.x < center.x - range || box.min.x > center.x + range ||
			box.max.y < center.y - range || box.min.y > center.y + range)
		{
			continue;
		}

		solidBoxes.push_back(box);
	}
}

// 段差の探索を 1 フレームに 1 回だけ行う
void PlayerController::UpdateStepUpQuery(const float deltaTime)
{
	RefreshSolidBoxes();

	cachedStepUpLift = 0.f;
	cachedStepUpDirection = 0.f;

	if (dashStepUpHeight <= 0.f || !isDashing)
	{
		return;
	}

	// 見た目２（ダンゴムシ）はダッシュで段差を乗り越えない仕様。
	// ここで探索をやめれば cachedStepUpLift が 0 のままなので、
	// TryDashStepUp も壁あたりの判定（CanStepUpNow）も「乗り越えられない」として動く
	if (Look::current == 2)
	{
		return;
	}

	// 地上から踏み込んだときだけ。空中は壁のぼりの担当
	if (!isGrounded && coyoteTimer <= 0.f)
	{
		return;
	}

	if (isSliding ||
		isCrouching ||
		isDead ||
		movementMode != MovementMode::Normal ||
		isWallTopTransitioning ||
		isCeilingKnockback ||
		ceilingHangTimer > 0.f)
	{
		return;
	}

	float direction = 0.f;

	const float lift = FindStepUpLift(deltaTime, direction);

	cachedStepUpLift = lift;
	cachedStepUpDirection = direction;
}

// ダッシュ中の段差乗り越え。
//
// 1 マスまでの段差なら、ジャンプを押さなくても自動で上がる。
// 足元の角の補正（TryLedgeAssist）は半マスまでの「引っかかり取り」で、
// 一瞬で持ち上げる。こちらは移動手段そのものなので、
// 数フレームかけて上げて、よじ登っているように見せている。
//
// 空中の壁のぼりとは住み分けている。あちらは !isGrounded が条件なので、
// 地上から段差へ突っ込んだときはこちらだけが働く
void PlayerController::TryDashStepUp(const float deltaTime)
{
	if (rb == nullptr || playerCollider == nullptr || owner == nullptr)
	{
		return;
	}

	// 持ち上げ中。残りを少しずつ上げる
	if (stepUpRemaining > 0.f)
	{
		const float step =
			(std::min)(stepUpRemaining, dashStepUpSpeed * deltaTime);

		DirectX::XMFLOAT3 position = owner->GetTransform()->GetPosition();
		position.y += step;

		stepUpRemaining -= step;

		// 上がりきったら、段差の上へ少しだけ押し出す
		if (stepUpRemaining <= 0.f)
		{
			stepUpRemaining = 0.f;
			position.x += stepUpDirection * 2.f;
		}

		owner->GetTransform()->SetPosition(position);

		// 壁の記憶が残っていると、上がった直後に横速度を絞られる
		wallMemoryTimer = 0.f;
		wallMemoryNormalX = 0.f;

		float speed = speedBoost != nullptr
			? speedBoost->GetMoveSpeed(moveSpeed)
			: moveSpeed;

		if (isDashing)
		{
			speed *= GetDashMultiplier();
		}

		rb->SetVelocity({ stepUpDirection * speed, 0.f });
		rb->Wake();

		return;
	}

	(void)deltaTime;

	// 探索は UpdateStepUpQuery が 1 回だけ済ませてある
	if (cachedStepUpLift <= 0.f)
	{
		return;
	}

	stepUpRemaining = cachedStepUpLift;
	stepUpDirection = cachedStepUpDirection;
}

// 進む先に乗り越えられる段差があるか。
// あれば必要な持ち上げ量を返す
float PlayerController::FindStepUpLift(
	const float deltaTime,
	float& outDirection) const
{
	outDirection = 0.f;

	if (rb == nullptr || playerCollider == nullptr)
	{
		return 0.f;
	}

	const float direction = dashDirection != 0.f
		? (dashDirection > 0.f ? 1.f : -1.f)
		: (inputX > 0.5f ? 1.f : (inputX < -0.5f ? -1.f : 0.f));

	if (direction == 0.f)
	{
		return 0.f;
	}

	// 切り返しで滑っている最中は、新しい向きの段差へ乗り越えない（TryLedgeAssist と同じ理由）
	if (lastMoveVelocityX * direction < 0.f)
	{
		return 0.f;
	}

	const AABB box = playerCollider->GetWorldAABB();

	constexpr float stepSkin = 1.0f;
	constexpr float stepSearch = 4.0f;

	// 1 フレームで進む距離だけ先を見る
	const float probe = (std::max)(
		2.0f, std::abs(rb->GetVelocity().x) * deltaTime);

	const float left = box.min.x + direction * probe;
	const float right = box.max.x + direction * probe;
	const float bottom = box.min.y + stepSkin;
	const float top = box.max.y - stepSkin;

	// 行く先が空いているなら、乗り越える段差などない
	if (IsAreaFree(left, right, bottom, top))
	{
		return 0.f;
	}

	// 体がまるごと入る高さを下から探す。
	// dashStepUpHeight を超える壁はここで見つからないので、
	// 2 マスの壁をよじ登ってしまうことはない
	for (float lift = stepSearch;
		lift <= dashStepUpHeight;
		lift += stepSearch)
	{
		if (!IsAreaFree(left, right, bottom + lift, top + lift))
		{
			continue;
		}

		outDirection = direction;

		return lift + stepSkin;
	}

	return 0.f;
}

// 足元の角の補正（Ledge Forgiveness）
//
// Celeste: Player.OnCollideH() の「Dash corner correction」にあたる。
//
//   else if (Speed.Y == 0 && Speed.X != 0)
//       for (int i = 1; i <= DashCornerCorrection; i++)
//           if (!CollideCheck<Solid>(Position + new Vector2(Sign(Speed.X), i)))
//           { MoveVExact(i); MoveHExact(Sign(Speed.X)); return; }
//
// 大事なのは次の 2 点。
//   ・Speed.Y == 0、つまり縦にほとんど動いていないときだけ働く。
//     上昇中に持ち上げると、ジャンプが自分で越えられる段差まで
//     体が飛んで「カクッと」見えるため
//   ・補正できたら return して、Speed.X = 0 に到達させない。
//     これで横の速さを保ったまま段差へ乗る
void PlayerController::TryLedgeAssist(const float deltaTime)
{
	if (rb == nullptr || playerCollider == nullptr || owner == nullptr)
	{
		return;
	}

	if (ledgeAssistHeight <= 0.f)
	{
		return;
	}

	// 既存の特殊な動きには手を出さない
	if (isSliding ||
		isDead ||
		stepUpRemaining > 0.f ||
		movementMode != MovementMode::Normal ||
		isWallTopTransitioning ||
		isCeilingKnockback ||
		ceilingHangTimer > 0.f)
	{
		return;
	}

	const DirectX::XMFLOAT2 velocity = rb->GetVelocity();

	// Celeste の Speed.Y == 0 にあたる条件。
	// 物理が float なのでちょうど 0 にはならないため、幅を持たせる
	if (std::abs(velocity.y) > ledgeAssistMaxVerticalSpeed)
	{
		return;
	}

	// Celeste の Math.Sign(Speed.X)。
	// ダッシュ中はキーを離しても進行方向を保つので、そちらを優先して見る
	float direction = 0.f;

	if (std::abs(inputX) > 0.5f)
	{
		direction = inputX > 0.f ? 1.f : -1.f;
	}
	else if (isDashing && dashDirection != 0.f)
	{
		direction = dashDirection > 0.f ? 1.f : -1.f;
	}

	if (direction == 0.f)
	{
		return;
	}

	// 進んでいる向きと逆を見ているとき（切り返しで滑っている最中）は補正しない。
	// 着地した瞬間は足が床にわずかにめり込むので、逆を入れていると「逆側に段差がある」と見えて
	// 持ち上げ、横速度も逆向きの全速にしていた。着地と同時に逆を入れると慣性が効かなかった原因
	if (lastMoveVelocityX * direction < 0.f)
	{
		return;
	}

	const AABB box = playerCollider->GetWorldAABB();

	// 1 フレームで進む距離だけ先を見る
	const float probe =
		(std::max)(assistMinProbe, std::abs(velocity.x) * deltaTime);

	const float left = box.min.x + direction * probe;
	const float right = box.max.x + direction * probe;
	const float bottom = box.min.y + assistFootSkin;
	const float top = box.max.y - assistHeadSkin;

	// 進む先が空いているなら補正はいらない
	if (IsAreaFree(left, right, bottom, top))
	{
		return;
	}

	// 入れる高さを下から探す。
	// ledgeAssistHeight を超える段差は候補にならないので、
	// 2 マス・3 マスの段差に乗れてしまうことはない
	for (float lift = assistSearchStep;
		lift <= ledgeAssistHeight;
		lift += assistSearchStep)
	{
		if (!IsAreaFree(left, right, bottom + lift, top + lift))
		{
			continue;
		}

		// 足元の余白ぶんも足して、段差にめり込まない高さへ上げる。
		// 同時に進行方向へ 1px 押し込む（Celeste の MoveHExact）
		DirectX::XMFLOAT3 position = owner->GetTransform()->GetPosition();
		position.y += lift + assistFootSkin;
		position.x += direction * assistNudge;
		owner->GetTransform()->SetPosition(position);

		// 壁への押し付け制限を解除する。
		//
		// これが残っていると、次のフレームで HandleNormalMovement が
		// また横速度を wallPushSpeed まで落とし、
		// 段差の上へ乗ってもその場で止まってしまう
		wallMemoryTimer = 0.f;
		wallMemoryNormalX = 0.f;

		// Celeste は Speed.X = 0 に到達させないことで速さを保つ。
		// こちらは物理が先に速度を潰しているので、本来の速さへ戻す
		float restoredSpeed =
			speedBoost != nullptr
			? speedBoost->GetMoveSpeed(moveSpeed)
			: moveSpeed;

		if (isDashing)
		{
			restoredSpeed *= GetDashMultiplier();
		}

		const float restoredVelocityX = direction * restoredSpeed;

		rb->SetVelocity({ restoredVelocityX, 0.f });
		rb->Wake();

		return;
	}
}

// 頭上の角の補正（Upward Corner Correction）
//
// Celeste: Player.OnCollideV() の Speed.Y < 0（＝上昇中）の枝にあたる。
//
//   if (Speed.X <= 0)
//       for (int i = 1; i <= UpwardCornerCorrection; i++)
//           if (!CollideCheck<Solid>(Position + new Vector2(-i, -1)))
//           { Position += new Vector2(-i, -1); return; }
//   （Speed.X >= 0 なら +i 側も同じ）
//
// 大事なのは次の 2 点。
//   ・縦には 1px しか動かさない。横へずらすだけで、上昇は物理に任せる。
//     だから角を抜けるときに体が飛ばず、滑らかに見える
//   ・補正できたら return して、Speed.Y = 0 に到達させない。
//     これで上昇が止まらない
void PlayerController::TryCornerCorrection(const float deltaTime)
{
	if (rb == nullptr || playerCollider == nullptr || owner == nullptr)
	{
		return;
	}

	if (cornerCorrectionWidth <= 0.f)
	{
		return;
	}

	if (isSliding ||
		isDead ||
		movementMode != MovementMode::Normal ||
		isWallTopTransitioning ||
		isCeilingKnockback ||
		ceilingHangTimer > 0.f)
	{
		return;
	}

	const DirectX::XMFLOAT2 velocity = rb->GetVelocity();

	// y-up なので、Celeste の Speed.Y < 0（上昇中）はこちらでは y > 0
	if (velocity.y <= 0.f)
	{
		return;
	}

	const AABB box = playerCollider->GetWorldAABB();

	const float rise =
		(std::max)(assistMinProbe, velocity.y * deltaTime);

	// 頭の先を調べる範囲。横で壁に触れている分は数えない
	const float left = box.min.x + assistSideSkin;
	const float right = box.max.x - assistSideSkin;
	const float bottom = box.min.y + rise;
	const float top = box.max.y + rise;

	// 頭上が空いているなら何もしない
	if (IsAreaFree(left, right, bottom, top))
	{
		return;
	}

	// Celeste は Speed.X の符号で左右どちらを先に試すか決める
	const float firstDirection = velocity.x >= 0.f ? 1.f : -1.f;

	for (float shift = assistSearchStep;
		shift <= cornerCorrectionWidth;
		shift += assistSearchStep)
	{
		for (int i = 0; i < 2; i++)
		{
			const float offset =
				(i == 0 ? firstDirection : -firstDirection) * shift;

			// よけた先の頭上が空いているか
			if (!IsAreaFree(left + offset, right + offset, bottom, top))
			{
				continue;
			}

			// よけた先に体が入れるか（壁へ埋まらないように）
			if (!IsAreaFree(
				left + offset,
				right + offset,
				box.min.y + assistFootSkin,
				box.max.y - assistHeadSkin))
			{
				continue;
			}

			// Celeste の Position += new Vector2(±i, -1)。
			// 横へずらし、縦は 1px だけ。速度には触れないので上昇が続く
			DirectX::XMFLOAT3 position = owner->GetTransform()->GetPosition();
			position.x += offset;
			position.y += assistNudge;
			owner->GetTransform()->SetPosition(position);

			rb->Wake();

			return;
		}
	}

	// よけきれなかった ＝ 本物の天井に当たった。
	//
	// Celeste: if (varJumpTimer < VarJumpTime - CeilingVarJumpGrace)
	//              varJumpTimer = 0;
	//
	// 飛び出した直後でなければ、長押しによる伸びをここで打ち切る。
	// 天井に頭をつけたまま浮き続けるのを防ぐ
	if (isJumpHeld && jumpHoldTimer > ceilingVarJumpGrace)
	{
		isJumpHeld = false;
	}
}

// スクワッシュ＆ストレッチ（Celeste の Sprite.Scale にあたる）
//
//   Celeste Jump():      Sprite.Scale = new Vector2(.6f, 1.4f);
//   Celeste OnCollideV(): float squish = Math.Min(Speed.Y / FastMaxFall, 1);
//                         Sprite.Scale.X = MathHelper.Lerp(1, 1.6f, squish);
//                         Sprite.Scale.Y = MathHelper.Lerp(1, .4f, squish);
//   Celeste Update():    Sprite.Scale = Calc.Approach(Sprite.Scale, One, 1.75f * dt);
//
// TransformComponent::SetVisualScale は描画だけに効くので、
// 伸び縮みしても当たり判定の大きさは変わらない
void PlayerController::UpdateSquashAndStretch(const float deltaTime)
{
	if (owner == nullptr)
	{
		return;
	}

	auto* transform = owner->GetTransform();

	if (transform == nullptr)
	{
		return;
	}

	// 着地した瞬間。直前まで空中で持っていた落下速度で潰れ具合を決める
	if (isGrounded && !wasGroundedForSquash)
	{
		const float impact = std::abs(lastAirVerticalSpeed);

		if (landSquashMaxSpeed > 0.f && impact > 1.f)
		{
			const float squish =
				(std::min)(impact / landSquashMaxSpeed, 1.0f);

			squashScale.x = 1.f + (landSquashX - 1.f) * squish;
			squashScale.y = 1.f + (landSquashY - 1.f) * squish;
		}
	}

	wasGroundedForSquash = isGrounded;

	// 空中にいる間の縦速度をおぼえておく。
	// 着地したフレームでは速度が 0 に潰されているため
	if (!isGrounded && rb != nullptr)
	{
		lastAirVerticalSpeed = rb->GetVelocity().y;
		lastAirHorizontalSpeed = rb->GetVelocity().x;
	}

	// Celeste の Calc.Approach。毎秒 squashRecoverSpeed の割合で 1 に戻す
	const float recover = squashRecoverSpeed * deltaTime;

	auto approach = [recover](const float value)
		{
			if (value > 1.f)
			{
				return (std::max)(1.f, value - recover);
			}

			return (std::min)(1.f, value + recover);
		};

	squashScale.x = approach(squashScale.x);
	squashScale.y = approach(squashScale.y);

	transform->SetVisualScale(squashScale);

	// 足元を床につけたまま伸び縮みさせる。
	// 基準はコマの下端（-0.5）ではなく、足元の行（64px のコマの 57 行目）：-(57 - 32) / 64。
	// 下端を基準にすると、コマの下の 7 行ぶんの空きまで縮むので、潰れたときに絵が床へ沈んでいた
	transform->SetVisualPivot({ 0.f, -(57.f - 32.f) / 64.f });
}

// ジャンプした瞬間に縦へ伸ばす（Celeste: Sprite.Scale = new Vector2(.6f, 1.4f)）
void PlayerController::ApplyJumpStretch()
{
	squashScale.x = jumpStretchX;
	squashScale.y = jumpStretchY;
}

// 落下速度の上限
void PlayerController::ClampFallSpeed()
{
	if (rb == nullptr || maxFallSpeed <= 0.f)
	{
		return;
	}

	// Rigidbody2DComponent 側に落下速度の上限は無いので、ここでだけ止める。
	// （全ての物体にかけず、プレイヤーだけに効かせるため）
	const DirectX::XMFLOAT2 velocity = rb->GetVelocity();

	if (velocity.y < -maxFallSpeed)
	{
		rb->SetVelocity({ velocity.x, -maxFallSpeed });
	}
}

// 落ちている間だけ重力を強くする（調整値）
void PlayerController::ApplyFallGravity()
{
	if (rb == nullptr)
	{
		return;
	}

	// スライド中は重力をかけない。空中でもかけないので、
	// 崖から滑り出すと水平に飛び出す。
	//
	// ただし滑りの時間が尽きたあと（slideTimer が 0）は重力を戻す。
	// そこから先は「頭上が空くまでの延長」なので、
	// 重力を切ったままだと空中で止まり続けてしまう
	if (isSliding && slideTimer > 0.f)
	{
		rb->SetGravity(0.f);
		return;
	}

	// 重力を止めている最中は触らない
	if (ceilingHangTimer > 0.f ||
		stepUpRemaining > 0.f ||

		isWallTopTransitioning ||
		movementMode == MovementMode::Loop ||
		isDead)
	{
		return;
	}

	if (isGrounded)
	{
		rb->SetGravity(normalGravity);
		return;
	}

	const float verticalSpeed = rb->GetVelocity().y;

	// 上がっているとき・落ちているときで重力の倍率を分ける
	float multiplier =
		verticalSpeed < 0.f ? fallGravityMultiplier : riseGravityMultiplier;

	// 頂点付近はさらに別の倍率。小さくすると頂点でふわっと浮く。
	//
	// Celeste: float mult =
	//     (Math.Abs(Speed.Y) < HalfGravThreshold && Input.Jump.Check) ? .5f : 1f;
	//
	// ボタンを押している間だけ軽くなるのが大事で、
	// それで「長押しで滑空が伸び、離すとすぐ落ちる」が成り立つ
	if (std::abs(verticalSpeed) < apexThreshold && isJumpButtonHeld)
	{
		multiplier *= apexGravityMultiplier;
	}

	// ダッシュジャンプは飛びすぎるので、空中の重力を別に強められるようにする
	if (isDashing)
	{
		multiplier *= dashJumpGravityMultiplier;
	}

	rb->SetGravity(normalGravity * multiplier);
}

void PlayerController::Update(float deltaTime)
{
	MonoBehavior::Update(deltaTime);

	// プレイヤーは物理の「休止」に入れない。
	// 床の上で 0.5 秒止まっていると休止し（Rigidbody2DComponent の sleepDelay）、重力で床へ押し付けなくなる。
	// すると床とのめり込みが無くなって接触が切れ、地上なのに「空中」扱いになり、
	// 見た目２では立ち止まっただけで丸まっていた。
	// 休止はたくさんある物を軽くするための仕組みなので、1 つしかないプレイヤーは毎フレーム起こしておく
	if (rb != nullptr)
	{
		rb->Wake();
	}

	// 下の処理には途中で抜ける所が多い（死亡中・クリア演出中など）ので、色はいちばん先に決める
	UpdateDashTint(deltaTime);

	//プレイヤーの足元を記録
	auto* playerCollider = owner->GetComponent<BoxCollider2D>();
	if (playerCollider != nullptr)
	{
		auto aabb = playerCollider->GetWorldAABB();

		previousPlayerBottom = aabb.min.y;
		previousPlayerTop = aabb.max.y;
		previousPlayerLeft = aabb.min.x;
		previousPlayerRight = aabb.max.x;
	}
	invulnerabilityTimer = std::max(0.f, invulnerabilityTimer - deltaTime);
	auto* retryTransition =
		owner->GetComponent<RetryTransitionComponent>();//リトライ演出を管理するコンポーネントを取得

	// 死んだ瞬間に爆発させて、そのまま暗転へ
	UpdateDeathState();

	// 暗転の円は画面中央ではなくプレイヤーを中心にする。
	// 閉じるときは死んだ場所、開くときは復帰地点が中心になる
	UpdateTransitionCenter();

	// 落下の限界（fallLimitY）より下へ落ちきったら、開始位置へ戻す。
	// 高さは編集モードの赤い線で調整する
	if (!IsDead() &&
		playerCollider != nullptr &&
		playerCollider->GetWorldAABB().max.y < fallLimitY)
	{
		RespawnAtInitialPosition();
		return;
	}

	//トランジションが終わったタイミングで復帰
	if (retryTransition != nullptr && retryTransition->ConsumeRespawnRequest())
	{
		RespawnAtCheckPoint();
	}

	// ゴールのクリア演出中は操作を受け付けない。
	// 横には止めるが、縦の速度は残して、空中で触れても床まで落ちるようにする
	if (goalClearTimer > 0.f)
	{
		if (rb != nullptr)
		{
			rb->SetVelocity({ 0.f, rb->GetVelocity().y });
		}

		goalClearTimer -= deltaTime;

		// 何かキー・マウスボタン・コントローラーのボタンを押したら、残りを飛ばして暗転へ進む。
		// 押しっぱなしのまま触れたとき（ダッシュの左クリックなど）で飛ばないよう、押した瞬間だけ見る。
		// 触れた直後は少しだけ待つ（goalSkipLockTime）。その間に押した分も捨てずに覚えておき、
		// 待ちが明けたら飛ばす。以前は待ちの間に押すと無視され、「押したのに飛ばない」ことがあった
		const bool isMouseHeld = mouse != nullptr && (mouse->LeftPressed() || mouse->RightPressed());
		const bool isMouseTriggered = isMouseHeld && !wasGoalSkipMouseHeld;
		wasGoalSkipMouseHeld = isMouseHeld;

		const bool isAnyTriggered =
			(keyboard != nullptr && keyboard->AnyKeyTriggered()) ||
			isMouseTriggered ||
			Gamepad::Get().AnyButtonTriggered();

		if (isAnyTriggered)
		{
			isGoalSkipRequested = true;
		}

		if (isGoalSkipRequested && goalClearDuration - goalClearTimer >= goalSkipLockTime)
		{
			isGoalSkipRequested = false;
			goalClearTimer = 0.f;
			GoalComponent::SkipClearEffect();
		}

		if (goalClearTimer <= 0.f)
		{
			goalClearTimer = 0.f;
			FinishGoalClear();
		}

		return;
	}

	//死亡中はspace入力を待つ
	if (IsDead())
	{
		if (speedBoost != nullptr)//加速リセット
		{
			speedBoost->ResetBoost();
		}

		if (rb != nullptr)//プレイヤーが動かないように
		{
			rb->SetVelocity({ 0.0f,0.0f });
		}

		// 暗転は死んだ瞬間に始まっているので、ここでは何もしない
		return;
	}

	//復帰処理でトランジション（暗転）中はプレイヤーの操作を受け付けない
	if (retryTransition != nullptr && retryTransition->IsRunning())
	{
		if (rb != nullptr)
		{
			rb->SetVelocity({ 0.0f,0.0f });
		}

		return;
	}


	// 壁キック後に壁をつかみ直さない時間を減らす
	wallKickLockTimer = std::max(0.f, wallKickLockTimer - deltaTime);

	// 壁にぶつかってノックバックしている時間を減らす
	wallHitLockTimer = std::max(0.f, wallHitLockTimer - deltaTime);

	// 通常の天井衝突後の滞空時間を減らす
	if (ceilingHangTimer > 0.f)
	{
		ceilingHangTimer = std::max(
			0.f,
			ceilingHangTimer - deltaTime
		);

		// 滞空時間が終わったら重力を戻して落下させる
		if (ceilingHangTimer <= 0.f && rb != nullptr)
		{
			rb->SetGravity(normalGravity);

			// 仕様書 第7章：壁のぼり中に天井へぶつけたら、落ちるときにダッシュも解除
			if (endDashAfterCeilingHang)
			{
				endDashAfterCeilingHang = false;
				EndDash();
			}
		}
	}
	// 天井にぶつかった後、地面に着地するまで操作を禁止する
	if (isCeilingKnockback)
	{
		// 地面に着地したら操作禁止を解除
		if (isGrounded)
		{
			isCeilingKnockback = false;
		}
		else
		{
			// 落下中は操作・ジャンプを受け付けない
			HandleAnimation();

			if (playerAudio != nullptr)
			{
				playerAudio->UpdateWalk(deltaTime, false);
			}

			playTimer += deltaTime;
			return;
		}
	}

	HandleInput();//キー入力取得

	HandleDash();//ダッシュの入力

	UpdateDashRamp(deltaTime);//ダッシュの速度を少しずつ上げる

	UpdateStamina(deltaTime);//スタミナの消費と回復

	HandleSlideInput();//スライドの入力

	// しゃがみより先に見る。すり抜け床の上では、下はしゃがみではなくすり抜けに使う
	HandleDropThrough(deltaTime);

	UpdateCrouch();//しゃがみ

	// 天井にぶつかって滞空している間は急降下できない
	if (ceilingHangTimer <= 0.f)
	{
		HandleDive();
	}

	// 地形の矩形を集め直し、段差の探索も先に済ませておく。
	// 以降の判定はすべてこの結果を使い回す
	UpdateStepUpQuery(deltaTime);

	// 丸まりの空き確認は、集め直したばかりの地形の矩形を使うのでここで行う
	UpdateRoll(deltaTime);

	HandleMovement(deltaTime);//地面や壁の状態で移動方法を決める

	// 今のフレームで天井にぶつかった場合も、ジャンプを処理しない
	if (isCeilingKnockback)
	{
		HandleAnimation();

		if (playerAudio != nullptr)
		{
			playerAudio->UpdateWalk(deltaTime, false);
		}

		playTimer += deltaTime;
		return;
	}

	// 滞空中はジャンプ入力を受け付けない
	if (ceilingHangTimer <= 0.f)
	{
		HandleJump(deltaTime);
	}

	// 地上に降りたら、最後に跳ねたばねを忘れる（BounceFromSpring の「同じばねを 2 回」の数え直し）。
	// 上へ動いている間は数え直さない。跳ねた直後の数フレームはまだ地面に触れていて接地扱いになり、
	// 1 回目の記録が消えて「3 回目で解除」になっていたため
	if (isGrounded && rb != nullptr && rb->GetVelocity().y <= 0.f)
	{
		lastBouncedSpringId = 0;
	}

	UpdateSquashAndStretch(deltaTime);

	TryDashStepUp(deltaTime);

	TryLedgeAssist(deltaTime);

	TryCornerCorrection(deltaTime);

	ApplyFallGravity();

	ClampFallSpeed();

	HandleAnimation();




	// 接地中に横方向へ実際に移動している場合だけ、歩行音を鳴らす
	if (playerAudio != nullptr && rb != nullptr)
	{
		const bool isWalking =
			isGrounded &&
			std::abs(inputX) > 0.5f &&
			std::abs(rb->GetVelocity().x) > 0.1f;

		playerAudio->UpdateWalk(deltaTime, isWalking);
	}

	playTimer += deltaTime;
	
}

void PlayerController::HandleInput()//キー入力
{
	inputX = 0.f;
	inputY = 0.f;
	const Gamepad& pad = Gamepad::Get();

	// 仕様書 第2章：← → / A D。コントローラーは左スティックと十字キー
	if (keyboard->KeyIsPressed('D') ||
		keyboard->KeyIsPressed(KEY_RIGHT_ARROW) ||
		pad.IsRightPressed())
	{
		inputX += 1.f;
	}

	if (keyboard->KeyIsPressed('A') ||
		keyboard->KeyIsPressed(KEY_LEFT_ARROW) ||
		pad.IsLeftPressed())
	{
		inputX -= 1.f;
	}
	
}

// 左クリックを押しているか。
// エディターの窓の上で押したクリックは Window がマウスへ渡さない（ImGui が使う）ので、
// 窓を触ってダッシュしてしまうことは無い
bool PlayerController::IsMouseDashHeld() const
{
	return mouse != nullptr && mouse->LeftPressed();
}

void PlayerController::HandleDash()//ダッシュの入力
{
	if (keyboard == nullptr || rb == nullptr)
	{
		return;
	}
	const Gamepad& pad = Gamepad::Get();

	// 仕様書 第2章は Z / Shift だったが、Z をやめてマウスの左クリックにした。コントローラーは X / RB / RT
	const bool isMouseDashHeld = IsMouseDashHeld();
	const bool isMouseDashTriggered = isMouseDashHeld && !wasMouseDashHeld;
	wasMouseDashHeld = isMouseDashHeld;

	const bool isDashHeld =
		isMouseDashHeld ||
		keyboard->KeyIsPressed(KEY_SHIFT) ||
		pad.IsDashPressed();

	const bool isDashTriggered =
		isMouseDashTriggered ||
		keyboard->KeyIsTriggered(KEY_SHIFT) ||
		pad.IsDashTriggered();

	// しゃがみ中に押されたとき、スライディング側から見る。
	// 途中の return より前に置いて、必ず毎フレーム更新されるようにする
	dashTriggeredThisFrame = isDashTriggered;

	// まだダッシュを持っていない（オーブを取っていない）ときは、押しても何も起きない。
	// しゃがみ中のスライディングもダッシュボタンで出るので、そちらにも押したことを伝えない
	if (!HasDash())
	{
		dashTriggeredThisFrame = false;
		return;
	}

	// 仕様書 第5章：キーを離したら解除。押し直すまで再開しない
	// 仕様書 第9章：スライディング中は滑り切ってから解除する
	//
	// 空中では解除しない。離していても、地面に着いてから解除する。
	// ただし壁のぼり中は別で、離した瞬間に解除して壁から離れる
	const bool canEndDashNow = isGrounded || wasWallClimbing;

	if (isDashing && !isDashHeld && !isSliding && canEndDashNow)
	{
		EndDash();
		return;
	}

	// 仕様書 第5章：開始は地上のみ、かつ最小発動量以上のスタミナが要る
	const bool canStartDash =
		isGrounded && (stamina == nullptr || stamina->CanStartAction());

	if (!isDashing && isDashTriggered && canStartDash)
	{
		isDashing = true;

		// 押した直後は少し遅く、そこから最高速まで上げる
		dashRampTimer = 0.f;

		//新しいダッシュだから各装置を再使用可能にリセっと
		usedAccelerationDevice.clear();

		if (inputX > 0.f)
		{
			dashDirection = 1.f;
		}
		else if (inputX < 0.f)
		{
			dashDirection = -1.f;
		}
		else
		{
			if (isFacingRight)
			{
				dashDirection = 1.f;
			}
			else
			{
				dashDirection = -1.f;
			}
		}
	}
}

// ダッシュを始めてからの時間を進める
void PlayerController::UpdateDashRamp(float deltaTime)
{
	if (!isDashing)
	{
		dashRampTimer = 0.f;
		return;
	}

	dashRampTimer += deltaTime;
}

// ダッシュの倍率。押した直後は 1 倍で、dashRampTime かけて最高まで上がる
float PlayerController::GetDashMultiplier() const
{
	if (!isDashing)
	{
		return 1.f;
	}

	if (dashRampTime <= 0.f)
	{
		return dashSpeedMultiplier;
	}

	const float ratio =
		std::clamp(dashRampTimer / dashRampTime, 0.f, 1.f);

	return 1.f + (dashSpeedMultiplier - 1.f) * ratio;
}

// 今の加速段階
int PlayerController::GetBoostStack() const
{
	return speedBoost != nullptr ? speedBoost->GetStackCount() : 0;
}

// 仕様書 第5章：ダッシュの解除（加速段階も0に戻る）
float PlayerController::GetDriftSpeed() const
{
	if (dashDriftDeceleration <= 0.f || driftStartSpeed <= 0.f)
	{
		return 0.f;
	}

	// 一定の減速で止まるまでの時間。イージングをかけても、止まるまでの時間はこれにそろえる
	const float duration = driftStartSpeed / dashDriftDeceleration;
	const float p = (std::min)(driftTimer / duration, 1.f);

	// 0 から 1 へ進む「どれだけ減ったか」の割合
	float eased = p;

	if (dashDriftEasing)
	{
		switch (dashDriftEaseType)
		{
		case 1:
			// イーズアウト：最初に強く減って、最後はゆっくり
			eased = 1.f - (1.f - p) * (1.f - p);
			break;

		case 2:
			// イーズインアウト（smoothstep）：最初と最後がゆっくり
			eased = p * p * (3.f - 2.f * p);
			break;

		default:
			// イーズイン：最初はあまり減らず、最後に強く止まる
			eased = p * p;
			break;
		}
	}

	return driftStartSpeed * (1.f - eased);
}

void PlayerController::EndDash(const bool force)
{
	// 解除できない設定のときは、ボタンを離した・スタミナ切れ・壁にぶつかったなど、
	// ふだん解除する場面をすべてここで止める。呼ぶ側を 1 つずつ分けると漏れるため。
	// 復帰（RespawnAtCheckPoint など）は isDashing を直接 false にするので、ここを通らずに解除される
	if (dashCannotEnd && !force)
	{
		return;
	}

	isDashing = false;
	usedAccelerationDevice.clear();

	if (speedBoost != nullptr)
	{
		speedBoost->ResetBoost();
	}
}

// 仕様書 第6章：ダッシュ中は減り、していない間は回復する
void PlayerController::UpdateStamina(float deltaTime)
{
	if (stamina == nullptr)
	{
		return;
	}

	if (!isDashing)
	{
		// ダッシュしていない間だけ自然回復する（地上でも空中でも）
		stamina->SetRecoveryEnabled(true);
		return;
	}

	stamina->SetRecoveryEnabled(false);

	const bool hasLeft = stamina->Drain(dashStaminaPerSecond * deltaTime);

	// 0 になったらダッシュは強制解除。ただしスライディング中は滑り切ってから
	if (!hasLeft && !isSliding)
	{
		EndDash();
	}
}

// 仕様書 第8章：壁と反対側へ、毎回同じ向き・強さで飛ぶ
void PlayerController::DoWallKick(const DirectX::XMFLOAT2& wallNormal)
{
	if (rb == nullptr)
	{
		return;
	}

	// 壁の法線は壁からプレイヤーへ向く。その向きへ飛ぶ
	const float direction = wallNormal.x > 0.f ? 1.f : -1.f;

	rb->SetGravity(normalGravity);
	rb->SetVelocity({ direction * wallKickSpeedX, wallKickSpeedY });

	// Celeste の WallJump も同じく Sprite.Scale = (.6f, 1.4f) を入れる
	ApplyJumpStretch();

	dashDirection = direction;
	isFacingRight = direction > 0.f;

	// 壁のぼりの状態を解除する
	isWallTopTransitioning = false;
	hasWallTop = false;
	ceilingHangTimer = 0.f;
	endDashAfterCeilingHang = false;
	isCeilingKnockback = false;

	// 同じ壁をすぐにつかみ直さない
	wallKickLockTimer = wallKickLockDuration;

	// 接触の記憶も捨てる。残っていると蹴った直後に壁へ戻される
	wallMemoryTimer = 0.f;
	wallMemoryNormalX = 0.f;

	// 二重にジャンプしないようにする
	coyoteTimer = 0.f;
	isJumpHeld = false;

	// 仕様書 第8章：足りなくても蹴れる。足りなければ蹴った後にダッシュ解除
	bool wasShort = false;

	if (stamina != nullptr)
	{
		wasShort = stamina->GetCurrentStamina() < wallKickStaminaCost;
		stamina->Drain(wallKickStaminaCost);
	}

	if (wasShort)
	{
		EndDash();
	}
}

namespace
{
	// 床・天井とみなす高さのずれ
	constexpr float surfaceFaceMargin = 8.0f;

	// 床・天井とみなすのに必要な、横方向の重なり。
	// これが無いと、横に並んだタイルの角に触れただけで
	// 真上・真下の面だと判定してしまう
	constexpr float surfaceOverlapMargin = 8.0f;

	// 2 つの範囲が横にどれだけ重なっているか
	float HorizontalOverlap(const AABB& a, const AABB& b)
	{
		return (std::min)(a.max.x, b.max.x) - (std::max)(a.min.x, b.min.x);
	}
}

// 相手の面がプレイヤーの足元にあるか（本当に床か）
bool PlayerController::IsFloorContact(const GameObject& other) const
{
	if (playerCollider == nullptr)
	{
		return true;
	}

	const auto* otherCollider = other.GetComponent<BoxCollider2D>();

	if (otherCollider == nullptr)
	{
		return true;
	}

	const AABB playerAABB = playerCollider->GetWorldAABB();
	const AABB otherAABB = otherCollider->GetWorldAABB();

	// 真下にあるか。角に触れているだけなら床ではない
	if (HorizontalOverlap(playerAABB, otherAABB) < surfaceOverlapMargin)
	{
		return false;
	}

	// 面の上端が足より高い位置にあるなら、横の壁を踏んだことになっている
	return otherAABB.max.y <= playerAABB.min.y + surfaceFaceMargin;
}

// 相手の面がプレイヤーの頭上にあるか（本当に天井か）
bool PlayerController::IsCeilingContact(const GameObject& other) const
{
	if (playerCollider == nullptr)
	{
		return true;
	}

	const auto* otherCollider = other.GetComponent<BoxCollider2D>();

	if (otherCollider == nullptr)
	{
		return true;
	}

	const AABB playerAABB = playerCollider->GetWorldAABB();
	const AABB otherAABB = otherCollider->GetWorldAABB();

	// 真上にあるか。
	// 壁をのぼっている最中は、上のタイルと角で触れるだけなので天井ではない
	if (HorizontalOverlap(playerAABB, otherAABB) < surfaceOverlapMargin)
	{
		return false;
	}

	// 面の下端が頭より低い位置にあるなら、横の壁に頭をぶつけたことになっている
	return otherAABB.min.y >= playerAABB.max.y - surfaceFaceMargin;
}

// 死んだ瞬間に爆発させて、そのまま暗転へ入る。
//
// 入力待ちはしない。死んだら即リスタート
void PlayerController::UpdateDeathState()
{
	if (owner == nullptr)
	{
		return;
	}

	if (!isDead)
	{
		// 生き返ったら姿を戻す
		if (wasDeadLastFrame && anim != nullptr)
		{
			anim->SetEnabled(true);
		}

		wasDeadLastFrame = false;
		return;
	}

	if (wasDeadLastFrame)
	{
		return;
	}

	wasDeadLastFrame = true;

	SpawnDeathExplosion();

	// 本体は爆発と入れ替わりに消す
	if (anim != nullptr)
	{
		anim->SetEnabled(false);
	}

	if (auto* retryTransition =
		owner->GetComponent<RetryTransitionComponent>())
	{
		retryTransition->Begin();
	}
}

// 死んだ場所で弾ける破片。数は少なめにしてある
// ダッシュ中は体を少し青っぽく、ドリフト中は紫っぽくする。残像（AfterImageComponent）の色に合わせ、
// 本体を見ているだけでも「今ダッシュしている／滑っている」と分かるようにする。
// ぱっと切り替えるとちらつくので、0.06 秒ほどかけて寄せる
void PlayerController::UpdateDashTint(const float deltaTime)
{
	if (anim == nullptr)
	{
		return;
	}

	// 残像の水色（gen_ghost_cyan.py の CYAN_RAMP）と紫に近い色。強さは「ちょっと」色が乗る程度
	DirectX::XMFLOAT4 target = { 0.f, 0.f, 0.f, 0.f };

	if (!isDead && IsDrifting())
	{
		target = { 0.62f, 0.36f, 0.95f, 0.38f };
	}
	else if (!isDead && isDashing)
	{
		target = { 0.30f, 0.70f, 0.95f, 0.30f };
	}

	// 色が消えていく間は色そのものは保ち、強さだけを下げる（黒に寄って見えないように）
	if (target.w <= 0.f)
	{
		target.x = dashTint.x;
		target.y = dashTint.y;
		target.z = dashTint.z;
	}

	const float rate = 1.f - std::exp(-(std::max)(deltaTime, 0.f) / 0.06f);

	dashTint.x += (target.x - dashTint.x) * rate;
	dashTint.y += (target.y - dashTint.y) * rate;
	dashTint.z += (target.z - dashTint.z) * rate;
	dashTint.w += (target.w - dashTint.w) * rate;

	anim->SetTint(dashTint);
}

void PlayerController::SpawnTurnDust()
{
	Scene* scene = owner->GetContext().gameScene;

	if (scene == nullptr || rb == nullptr || playerCollider == nullptr)
	{
		return;
	}

	const AABB box = playerCollider->GetWorldAABB();

	// 滑っている向き（まだ残っている勢いの向き）の足もとから出す。
	// 前へつんのめるように、砂ぼこりもその向きへ飛ばす
	const float slideDirection = rb->GetVelocity().x >= 0.f ? 1.f : -1.f;

	// 1 つずつ少しずつ変える。乱数ではなく数で決めるので、毎回同じ見え方になる
	const int seed = turnDustCount++;
	const float spread = static_cast<float>(seed % 4) / 3.f;        // 0〜1
	const float lift = static_cast<float>((seed * 7) % 5) / 4.f;    // 0〜1

	GameObject* dust = scene->Add2DObject();

	if (dust == nullptr)
	{
		return;
	}

	dust->SetName("TurnDust");

	AnimatorComponent& dustAnim =
		dust->AddComponent<AnimatorComponent>(dust->GetRenderer());

	// 残像（AfterImageComponent の 9）より手前に出す。
	// 後ろに置くと、切り返しの瞬間は残像と体に隠れてほとんど見えなかった
	dustAnim.SetRenderLayer(RenderLayer::Default);
	dustAnim.SetSortOrder(10);
	dustAnim.SetStatic(L"../../assets/fx_dust.png");

	// 大きさは 1 マスの半分強（34〜46px）。
	// 20px 台では、カメラが引いている見た目２だと数ドットの粒にしか見えなかった
	const float size = 34.f + 12.f * lift;

	const float frontX = slideDirection > 0.f ? box.max.x : box.min.x;
	dust->GetTransform()->SetPosition({
		frontX - slideDirection * 10.f * spread,
		box.min.y + size * 0.3f,
		owner->GetTransform()->GetPosition().z });
	dust->GetTransform()->SetScale({ size, size, 1.f });

	BreakEffectComponent& fx = dust->AddComponent<BreakEffectComponent>();
	fx.velocity = { slideDirection * (60.f + 120.f * spread), 70.f + 110.f * lift };
	fx.SetScaleRange(size, 8.f);
	fx.life = 0.36f + 0.1f * spread;
	// ふわっと浮いてから止まる程度。重いと砂ではなく石に見える
	fx.pieceGravity = 260.f;
}

void PlayerController::SpawnDeathExplosion() const
{
	Scene* scene = owner->GetContext().gameScene;

	if (scene == nullptr)
	{
		return;
	}

	const DirectX::XMFLOAT3 center = owner->GetTransform()->GetPosition();

	const auto spawn = [&](const wchar_t* path, const float size, const int order)
		-> GameObject*
		{
			GameObject* object = scene->Add2DObject();

			if (object == nullptr)
			{
				return nullptr;
			}

			object->SetName("DeathExplosion");

			AnimatorComponent& effectAnim =
				object->AddComponent<AnimatorComponent>(object->GetRenderer());

			effectAnim.SetRenderLayer(RenderLayer::Default);
			effectAnim.SetSortOrder(order);
			effectAnim.SetStatic(path);

			object->GetTransform()->SetScale({ size, size, 1.f });
			object->GetTransform()->SetPosition(center);

			return object;
		};

	// 閃光
	if (GameObject* flash = spawn(L"../../assets/break_flash.png", 40.f, 12))
	{
		BreakEffectComponent& fx = flash->AddComponent<BreakEffectComponent>();
		fx.velocity = { 0.f, 0.f };
		fx.SetScaleRange(40.f, 220.f);
		fx.life = 0.22f;
		fx.pieceGravity = 0.f;
	}

	// 飛び散る破片
	constexpr int pieceCount = 8;

	for (int i = 0; i < pieceCount; ++i)
	{
		const float angle =
			6.2831853f * static_cast<float>(i) /
			static_cast<float>(pieceCount);

		GameObject* piece = spawn(L"../../assets/break_spark.png", 30.f, 11);

		if (piece == nullptr)
		{
			continue;
		}

		BreakEffectComponent& fx =
			piece->AddComponent<BreakEffectComponent>();

		fx.velocity =
		{
			std::cos(angle) * 420.f,
			std::sin(angle) * 420.f + 160.f
		};

		fx.SetScaleRange(30.f, 0.f);
		fx.life = 0.5f;
		fx.pieceGravity = 1600.f;
	}
}

// 暗転の円の中心を、今のプレイヤーの画面位置に合わせる
void PlayerController::UpdateTransitionCenter() const
{
	if (owner == nullptr)
	{
		return;
	}

	auto* retryTransition =
		owner->GetComponent<RetryTransitionComponent>();

	if (retryTransition == nullptr)
	{
		return;
	}

	const DirectX::XMFLOAT3 position = owner->GetTransform()->GetPosition();
	const DirectX::XMFLOAT2 cameraPosition =
		owner->GetContext().camera.GetPosition();

	const float range = CameraController::GetGameplayViewRange();

	if (range <= 0.f)
	{
		return;
	}

	// ワールド座標から、画面のどのあたりかを割合で出す。
	// 暗転の円はウィンドウ全体に描くので、縦横比を変えて帯が入っているときは
	// ゲーム画面の中心（帯の分ずれた位置）を基準にする
	const CameraController::ScreenRect rect =
		CameraController::GetGameplayScreenRect();

	const float screenX =
		(position.x - cameraPosition.x) / range +
		rect.x + rect.width * 0.5f;

	const float screenY =
		rect.y + rect.height * 0.5f -
		(position.y - cameraPosition.y) / range;

	retryTransition->SetCenterRatio(
		screenX / static_cast<float>(WIN_WIDTH),
		screenY / static_cast<float>(WIN_HEIGHT));
}

// 記憶している壁が、まだ本当に横にあるか調べる。
//
// 壁への接触は押しつけている間 1 フレームおきに切れるので、
// wallMemoryTimer で少しの間おぼえている。
// ただし壁の上端を越えたときは「本当に壁が無くなった」ので、
// おぼえたままだと足場に乗った直後まで横移動が絞られてカクつく。
// 接触が切れた理由がどちらなのかは、実際に横を調べれば分かる
bool PlayerController::IsWallStillBeside() const
{
	if (wallMemoryNormalX == 0.f || playerCollider == nullptr)
	{
		return false;
	}

	const AABB box = playerCollider->GetWorldAABB();

	constexpr float probeDepth = 3.0f;   // 体の横を 3px だけのぞく
	constexpr float inset = 2.0f;        // 上下の角は見ない

	// wallMemoryNormalX は壁から離れる向き。壁はその逆側にある
	const float left = wallMemoryNormalX < 0.f
		? box.max.x
		: box.min.x - probeDepth;

	const float right = wallMemoryNormalX < 0.f
		? box.max.x + probeDepth
		: box.min.x;

	return !IsAreaFree(left, right, box.min.y + inset, box.max.y - inset);
}

// 仕様書 第9章：立ち上がれるだけの空きが頭上にあるか
bool PlayerController::HasHeadroomToStand() const
{
	if (playerCollider == nullptr || owner == nullptr)
	{
		return true;
	}

	auto* scene = owner->GetContext().gameScene;
	if (scene == nullptr)
	{
		return true;
	}

	// 立ち上がったときに占める範囲（足元はそのまま、上へ伸ばす）
	const AABB current = playerCollider->GetWorldAABB();

	constexpr float margin = 2.0f;

	const float left = current.min.x + margin;
	const float right = current.max.x - margin;
	const float bottom = current.min.y + margin;

	// halfExtents は大きさに対する割合なので、実際の高さへ直す
	const float scaleY =
		std::abs(owner->GetTransform()->GetScale().y);
	const float standHeight = normalColliderHalfExtents.y * 2.f * scaleY;

	// ぴったり 1 マス（64px）の隙間では、立つと天井と床に
	// 挑まれて身動きが取れなくなる。
	// 少し余裕があるときだけ「立てる」と判定する。
	//
	// ここを standHeight ちょうどで見ていたとき、
	// 1 マスの隙間の行き止まりでスライディングが終わって立ち上がり、
	// そのまましゃがみになって向きが反転していた
	constexpr float standClearance = 6.0f;

	const float top = current.min.y + standHeight + standClearance;

	for (const auto& other : scene->GetObjects())
	{
		if (other.get() == owner)
		{
			continue;
		}

		const ObjectTag tag = other->GetTag();
		if (tag != ObjectTag::GROUND && tag != ObjectTag::BLOCK)
		{
			continue;
		}

		auto* otherCollider = other->GetComponent<BoxCollider2D>();
		if (otherCollider == nullptr)
		{
			continue;
		}

		const AABB box = otherCollider->GetWorldAABB();

		if (left < box.max.x && right > box.min.x &&
			bottom < box.max.y && top > box.min.y)
		{
			return false;
		}
	}

	return true;
}

// Xキーでスライドを開始する
// 通常状態で下を押している間はしゃがむ。
// 当たり判定はスライディングと同じ高さになり、ゆっくりだけ動ける
void PlayerController::UpdateCrouch()
{
	if (playerCollider == nullptr || keyboard == nullptr)
	{
		return;
	}

	const bool isDownPressed =
		keyboard->KeyIsPressed('S') ||
		keyboard->KeyIsPressed(KEY_DOWN_ARROW) ||
		Gamepad::Get().IsDownPressed();

	// 見た目２にはしゃがみが無い（スライディングと合わせて外した）。
	// しゃがんでいる途中で見た目２に切り替わっても、下の「立ち上がる」側で元に戻る
	const bool canCrouch =
		Look::current != 2 &&
		isDownPressed &&
		isGrounded &&
		!isDashing &&
		!isSliding &&
		!isRolled &&
		!isDead &&
		!isWallTopTransitioning &&
		movementMode == MovementMode::Normal;

	if (!isCrouching)
	{
		if (!canCrouch)
		{
			return;
		}

		// 縮める前の形をおぼえる（スライディングと同じ考え方）
		normalColliderHalfExtents = playerCollider->GetHalfExtents();
		normalColliderOffset = playerCollider->GetOffset();

		const float crouchHalfHeight =
			normalColliderHalfExtents.y * slideHeightRatio;

		playerCollider->SetHalfExtents({
			normalColliderHalfExtents.x,
			crouchHalfHeight
			});

		// 当たり判定の下端を維持する
		playerCollider->SetOffset({
			normalColliderOffset.x,
			normalColliderOffset.y -
				(normalColliderHalfExtents.y - crouchHalfHeight)
			});

		isCrouching = true;
		return;
	}

	// 下を離したら立ち上がる。ただし頭上が空くまではそのまま
	if (canCrouch || !HasHeadroomToStand())
	{
		return;
	}

	playerCollider->SetHalfExtents(normalColliderHalfExtents);
	playerCollider->SetOffset(normalColliderOffset);

	isCrouching = false;
}

void PlayerController::HandleDropThrough(const float deltaTime)
{
	if (rb == nullptr || playerCollider == nullptr || keyboard == nullptr)
	{
		return;
	}

	// 下を押している間は、すり抜け床をずっとすり抜ける（乗らない）。
	//
	// 以前は「押した瞬間」だけ見ていたので、ほかのキーを押していたり空中にいたりして
	// その瞬間を逃すと、押し続けていても抜けられなかった
	const bool isDownHeld =
		keyboard->KeyIsPressed('S') ||
		keyboard->KeyIsPressed(KEY_DOWN_ARROW) ||
		Gamepad::Get().IsDownPressed();

	// ダッシュ中の下入力はスライディングに使う（HandleSlideInput が先に処理している）。
	// 見た目２にはスライディングが無いので、ダッシュ中でも抜けられるようにする
	const bool isDownUsedForSlide = Look::current != 2 && (isDashing || isSliding);

	const bool wantsDrop =
		isDownHeld &&
		!isDownUsedForSlide &&
		!isDead &&
		!isWallTopTransitioning &&
		movementMode == MovementMode::Normal;

	if (wantsDrop)
	{
		// すべてのすり抜け床を無視する（上面がこの高さ以上の床を無視するので、十分に低い値にする）
		constexpr float ignoreAllLine = -1.0e30f;
		rb->BeginDropThrough(ignoreAllLine);
		isHoldingDropThrough = true;
		dropThroughTimer = 0.f;

		// すり抜け床の上に立っていたら、床から離して落とす。
		// 普通の地面にも足が掛かっているときは、そのまま地面に立っていればいいので何もしない
		bool isOnOneWay = false;
		bool isOnSolid = false;

		for (const auto& [ground, normal] : groundContacts)
		{
			if (normal.y <= 0.5f || !IsFloorContact(*ground))
			{
				continue;
			}

			(ground->GetTag() == ObjectTag::ONE_WAY_PLATFORM ? isOnOneWay : isOnSolid) = true;
		}

		if (isGrounded && isOnOneWay && !isOnSolid)
		{
			// 床の上で止まっていると休止していることがあるので、起こしてから落とす
			rb->Wake();

			// 抜けた直後にコヨーテタイムでジャンプできないようにする
			isGrounded = false;
			coyoteTimer = 0.f;
		}

		return;
	}

	// 離した瞬間。体が床の途中にあるかもしれないので、すぐには乗らない。
	// 今の足元より上に上面がある床だけを少しの間無視し、下にある床にはまた乗れるようにする
	if (isHoldingDropThrough)
	{
		isHoldingDropThrough = false;
		rb->BeginDropThrough(playerCollider->GetWorldAABB().min.y);
		dropThroughTimer = dropThroughDuration;
	}

	if (dropThroughTimer > 0.f)
	{
		dropThroughTimer -= deltaTime;

		if (dropThroughTimer <= 0.f)
		{
			rb->EndDropThrough();
		}
	}
}

// 見た目２（ダンゴムシ）：ダッシュ中と空中では丸まる（メトロイドのモーフボールのように）。
//
// 当たり判定の差し替えはしゃがみ・スライディングと同じ考え方で、
// 丸まる直前の形を normalCollider* におぼえ、解くときにそこへ戻す。
// 丸まりの形は rollCollider*（編集モードで調整、見た目ごとのシーン JSON に保存）
void PlayerController::UpdateRoll(const float deltaTime)
{
	curlTimer = (std::max)(0.f, curlTimer - deltaTime);
	uncurlTimer = (std::max)(0.f, uncurlTimer - deltaTime);

	if (playerCollider == nullptr)
	{
		return;
	}

	// 空中で丸まるのは、地面を離れてコヨーテタイム（coyoteTimer）が切れてから。
	// 段差の継ぎ目などで 1 フレームだけ接地が切れたときに、丸まって戻ってを繰り返さないため
	const bool isReallyAirborne = !isGrounded && coyoteTimer <= 0.f;

	const bool wantsRoll =
		Look::current == 2 &&
		!isDead &&
		!isSliding &&
		!isCrouching &&
		(isDashing || isReallyAirborne);

	// 当たり判定の形を変えるとき、足元（判定の下端）の高さを変えない。
	//
	// 丸まりの形と立った形で下端の高さが違うと（編集で数 px ずれるだけでも）、
	// 地上で丸まりを解いた瞬間に立った形が浮いて「空中」になり、また丸まり、
	// 丸まると地面に着いて解ける……を毎フレーム繰り返していた（待機と丸まりの絵がちらつく）。
	// 下端の差だけオブジェクトを上下に動かして、下端をいつも同じ高さに保つ
	const auto setShapeKeepingFeet =
		[this](const DirectX::XMFLOAT2 halfExtents, const DirectX::XMFLOAT2 offset)
		{
			const float scaleY = std::abs(owner->GetTransform()->GetScale().y);

			const float oldBottom =
				(playerCollider->GetOffset().y - playerCollider->GetHalfExtents().y) * scaleY;
			const float newBottom = (offset.y - halfExtents.y) * scaleY;

			DirectX::XMFLOAT3 position = owner->GetTransform()->GetPosition();
			position.y += oldBottom - newBottom;
			owner->GetTransform()->SetPosition(position);

			playerCollider->SetHalfExtents(halfExtents);
			playerCollider->SetOffset(offset);
		};

	if (!isRolled)
	{
		if (!wantsRoll)
		{
			return;
		}

		normalColliderHalfExtents = playerCollider->GetHalfExtents();
		normalColliderOffset = playerCollider->GetOffset();

		setShapeKeepingFeet(rollColliderHalfExtents, rollColliderOffset);

		isRolled = true;

		// 丸まりかけの絵を挟み、体を縮めるように横へ潰す。
		// いきなり玉に切り替わると唐突だった
		curlTimer = curlDuration;
		uncurlTimer = 0.f;
		squashScale = { 1.25f, 0.8f };
		return;
	}

	// 見た目を切り替えたなどで丸まる理由が無くなっても、
	// 立つ場所が空くまでは丸まったままにする。
	// 低い隙間の中で解くと、立った形が天井や壁に埋まって動けなくなるため
	float unrollShiftX = 0.f;

	if (wantsRoll || !HasRoomToUnroll(unrollShiftX))
	{
		return;
	}

	// 壁ぎわでは、立った形が壁に埋まらないよう壁と反対へずらしてから立つ
	if (unrollShiftX != 0.f)
	{
		DirectX::XMFLOAT3 position = owner->GetTransform()->GetPosition();
		position.x += unrollShiftX;
		owner->GetTransform()->SetPosition(position);
	}

	setShapeKeepingFeet(normalColliderHalfExtents, normalColliderOffset);

	isRolled = false;

	// 開きかけの絵を挟み、体を伸ばすように縦へ伸ばす。
	// 玉からいきなり虫に戻ると唐突だった
	uncurlTimer = uncurlDuration;
	curlTimer = 0.f;
	squashScale = { 0.85f, 1.2f };
}

bool PlayerController::HasRoomToUnroll(float& shiftX) const
{
	shiftX = 0.f;

	if (playerCollider == nullptr || owner == nullptr)
	{
		return true;
	}

	// 立ったときの形を、今の足元にそろえて置いてみる。
	// 丸まりの形より横にも広いので、頭上だけ見る HasHeadroomToStand では足りない
	const DirectX::XMFLOAT3 position = owner->GetTransform()->GetPosition();
	const DirectX::XMFLOAT3 scale = owner->GetTransform()->GetScale();

	const float scaleX = std::abs(scale.x);
	const float scaleY = std::abs(scale.y);

	const AABB current = playerCollider->GetWorldAABB();

	const float centerX = position.x + normalColliderOffset.x * scaleX;
	const float halfX = normalColliderHalfExtents.x * scaleX;
	const float height = normalColliderHalfExtents.y * 2.f * scaleY;

	// ちょうど接しているだけの地形（床・横の壁）まで「ふさがっている」と数えないための余白
	constexpr float margin = 2.0f;

	const float bottom = current.min.y + margin;
	const float top = current.min.y + height - margin;

	// まずその場で立てるか
	if (IsAreaFree(centerX - halfX + margin, centerX + halfX - margin, bottom, top))
	{
		return true;
	}

	// その場で立てないときは、玉の左端か右端に立った形の端をそろえて試す。
	// 玉は立った形より細いので、壁と床の角に入り込むと、その場で立つと壁に埋まる。
	// 以前はここで「空きなし」として、角で丸まったまま動けなくなっていた。
	// 寄せた先も IsAreaFree で確かめるので、反対側の壁へ埋まることはない
	const float candidates[] =
	{
		current.min.x + halfX,   // 左の壁ぎわ：右へ寄せる
		current.max.x - halfX,   // 右の壁ぎわ：左へ寄せる
	};

	for (const float candidateX : candidates)
	{
		if (IsAreaFree(candidateX - halfX + margin, candidateX + halfX - margin, bottom, top))
		{
			shiftX = candidateX - centerX;
			return true;
		}
	}

	return false;
}

void PlayerController::HandleSlideInput()
{
	if (keyboard == nullptr || rb == nullptr || playerCollider == nullptr)
	{
		return;
	}

	// 仕様書 第2章：X / ↓ / S。コントローラーは B と下入力
	const bool isSlideTriggered =
		keyboard->KeyIsTriggered('X') ||
		keyboard->KeyIsTriggered('S') ||
		keyboard->KeyIsTriggered(KEY_DOWN_ARROW) ||
		Gamepad::Get().IsSlideTriggered() ||
		// しゃがんだままダッシュを押したら、まずスライディングを出す
		(isCrouching && dashTriggeredThisFrame);

	// 仕様書 第9章：地上でダッシュ中のときだけ出せる
	// 丸まっている間はスライディングしない。
	// どちらも当たり判定を差し替えるので、重なると「戻す形」が食い違う
	// 見た目２にはスライディングが無い（しゃがみと合わせて外した）
	if (Look::current == 2 ||
		!isSlideTriggered ||
		isSliding || !isDashing || !isGrounded || isDead || isRolled)
	{
		return;
	}

	// スライド開始
	isSliding = true;
	slideTimer = slideDuration;

	// 仕様書 第9章：スタミナが足りなくても出せる。足りない分は0まで減らす
	slideStaminaWasShort = false;

	if (stamina != nullptr)
	{
		slideStaminaWasShort =
			stamina->GetCurrentStamina() < slideStaminaCost;

		stamina->Drain(slideStaminaCost);
	}

	// ダッシュしている向きへ進む（途中で変えられない）
	slideDirection = dashDirection;

	// スライド前の形をここでおぼえ直す。
	//
	// Awake 時点の値を使うと、シーンに保存された当たり判定
	//（Game.json の collider）や、編集モードで調整した形が
	// 反映されず、スライドが終わったときに
	// プレハブの形へ戻ってしまう。
	// 大きさやオフセットが違うと、その差の分だけ
	// 立ち位置がずれ、「下へ下がったまま戻らない」になる
	// しゃがみ中からスライドへ移るときはおぼえ直さない。
	// しゃがみの形を「通常の形」として記録してしまうため
	if (!isCrouching)
	{
		normalColliderHalfExtents = playerCollider->GetHalfExtents();
		normalColliderOffset = playerCollider->GetOffset();
	}

	isCrouching = false;

	const float slideHalfHeight =
		normalColliderHalfExtents.y * slideHeightRatio;

	playerCollider->SetHalfExtents({
		normalColliderHalfExtents.x,
		slideHalfHeight
		});

	// 当たり判定の下端を維持する
	playerCollider->SetOffset({
		normalColliderOffset.x,
		normalColliderOffset.y -
			(normalColliderHalfExtents.y - slideHalfHeight)
		});
}

// スライド中の移動
void PlayerController::HandleSlideMovement(float deltaTime)
{
	if (rb == nullptr)
	{
		EndSlide();
		return;
	}

	// スライド時間を減らす
	slideTimer -= deltaTime;

	// 仕様書 第9章：時間が終わっても、頭上が空くまで延長する。
	//
	// 頭上が無いときに立ち上がらせると、
	// 1 マスの隙間の中で天井に埋まって止まる。
	// 滞空中に滑り続ける問題は、重力側（ApplyFallGravity）で抑える
	if (slideTimer <= 0.f)
	{
		const bool hasHeadroom = HasHeadroomToStand();

		if (hasHeadroom)
		{
			EndSlide();
			return;
		}

		// 延長中は時間を0で止めるだけ。追加のスタミナ消費はしない
		slideTimer = 0.f;
	}

	// 向いている方向へ進む
	DirectX::XMFLOAT2 velocity = rb->GetVelocity();

	// スライディングの速さはダッシュ速度への倍率で決める。
	// 固定値だと、ダッシュを速くしたときに
	// スライディングのほうが遅くなってしまう
	float slideCurrentSpeed = moveSpeed;

	if (speedBoost != nullptr)
	{
		slideCurrentSpeed = speedBoost->GetMoveSpeed(moveSpeed);
	}

	slideCurrentSpeed *= dashSpeedMultiplier * slideSpeedMultiplier;

	velocity.x = slideDirection * slideCurrentSpeed;

	rb->SetVelocity(velocity);
}


// スライドを終了して当たり判定を元に戻す
void PlayerController::EndSlide()
{
	if (playerCollider != nullptr)
	{
		// 元の当たり判定の大きさに戻す
		playerCollider->SetHalfExtents(normalColliderHalfExtents);

		// 元の当たり判定の位置に戻す
		playerCollider->SetOffset(normalColliderOffset);
	}

	isSliding = false;
	slideTimer = 0.f;

	// 仕様書 第9章：滑り切ってから、ダッシュを続けるか解除するかを決める
	const bool isDashHeld =
		IsMouseDashHeld() ||
		(keyboard != nullptr && keyboard->KeyIsPressed(KEY_SHIFT));

	const bool isStaminaEmpty = stamina != nullptr && stamina->IsEmpty();

	if (isDashing && (!isDashHeld || slideStaminaWasShort || isStaminaEmpty))
	{
		EndDash();
	}

	slideStaminaWasShort = false;
}

// 空中でSキーを押すと急降下する
void PlayerController::HandleDive()
{
	if (rb == nullptr || keyboard == nullptr || speedBoost == nullptr)
	{
		return;
	}

	if (!speedBoost->HasAbility(SpeedBoostComponent::BoostAbility::Dive))
	{
		return;
	}

	// 地面や壁に接触している間は急降下できない
	if (isTouchingGround || isGrounded)
	{
		return;
	}

	if (keyboard->KeyIsTriggered('S'))
	{
		isDiving = true;

		DirectX::XMFLOAT2 velocity = rb->GetVelocity();

		// 下方向へ強い速度を与える
		velocity.y = -moveSpeed * 2.f;

		rb->SetVelocity(velocity);
	}
}


void PlayerController::HandleMovement(float deltaTime)
{
	if (rb == nullptr)
	{
		return;
	}

	// 天井に接触しているか確認
	bool isTouchingCeiling = false;
	bool isTouchingWall = false;//壁との接触

	// その壁が「ダッシュで壊せる壁」か
	bool isTouchingBreakableWall = false;

	DirectX::XMFLOAT2 wallNormal = { 0.f, 0.f };//壁の法線

	auto* playerCollider = owner->GetComponent<BoxCollider2D>();

	if (playerCollider == nullptr)
	{
		return;
	}

	// スライド中はスライド専用の移動を行う
	if (isSliding)
	{
		HandleSlideMovement(deltaTime);
		return;
	}
	const AABB playerAABB = playerCollider->GetWorldAABB();
	// 壁の上端を越えるときの移動方向
	// 仕様書 第7章：壁をのぼるのはダッシュ中だけなので、
	// 上端へ乗る処理もダッシュ中に限る。
	// （ただ壁へ向かって入力しているだけで空中に張り付いてしまうため）
	float wallTopMoveDirection = 0.f;

	if (isDashing)
	{
		wallTopMoveDirection = dashDirection;
	}
	// 壁上端への移動中に足場との接触がなくなったら通常移動に戻す
	if (isWallTopTransitioning && !isTouchingGround)
	{
		isWallTopTransitioning = false;
		hasWallTop = false;
	}

	for (const auto& contact : groundContacts)//接触中の地形を調べる


	{
		const DirectX::XMFLOAT2 normal = contact.second;//接触面の法線

		if (normal.y < -0.5f && IsCeilingContact(*contact.first))//天井接触
		{
			isTouchingCeiling = true;
		}

		// 壁かどうかは相手の位置から決める。
		// タイルが並んでいるとつなぎ目で法線が上下向きに出ることがあり、
		// 法線だけを見ていると壁のぼりに入れないことがある
		{
			const GameObject* wall = contact.first;//壁の上橋到達で、足場でいどう
			const auto* wallCollider =
				wall->GetComponent<BoxCollider2D>();

			bool isWallFace = false;
			float wallFacingX = 0.f;

			if (wallCollider != nullptr)
			{
				const AABB faceAABB = wallCollider->GetWorldAABB();

				// 足元より十分高い面でなければ、ただの床
				const bool isAboveFeet =
					faceAABB.max.y > playerAABB.min.y + surfaceFaceMargin;

				// プレイヤーの高さと重なっているか
				const bool overlapsHeight =
					playerAABB.min.y < faceAABB.max.y - 1.f &&
					playerAABB.max.y > faceAABB.min.y + 1.f;

				if (isAboveFeet && overlapsHeight)
				{
					const float playerCenterX =
						(playerAABB.min.x + playerAABB.max.x) * 0.5f;
					const float faceCenterX =
						(faceAABB.min.x + faceAABB.max.x) * 0.5f;

					// 壁から離れる向きが法線
					wallFacingX = faceCenterX > playerCenterX ? -1.f : 1.f;
					isWallFace = true;
				}
			}
			else
			{
				// 当たり判定が取れないときは法線を信じる
				isWallFace = std::abs(normal.x) > 0.5f;
				wallFacingX = normal.x > 0.f ? 1.f : -1.f;
			}

			// 壁でなければ、この下の床の処理へ進む
			if (isWallFace)
			{
				isTouchingWall = true;
				wallNormal = { wallFacingX, 0.f };

				// ダッシュで壊せる壁かどうか。
				// 壊れる壁にノックバックしてしまうと、
				// 横に並んだ壊れる壁を連続で抜けられない
				if (const auto* breakableWall =
					wall->GetComponent<BreakableObjectComponent>())
				{
					if (breakableWall->GetBreakType() ==
						BreakableObjectComponent::BreakType::Boost)
					{
						isTouchingBreakableWall = true;
					}
				}
			}

			// 上に別のタイルが積んであるなら、その上端は壁の頂上ではなく、ただのつなぎ目。
			// 縦に積んだ壁の横をばねで上がるとき、下のタイルの上端を頂上と思い込んで
			// 上端へ乗る移動（isWallTopTransitioning）に入り、上昇の速度が消えて壁の途中で止まっていた
			const bool isRealWallTop =
				wallCollider != nullptr &&
				IsAreaFree(
					wallCollider->GetWorldAABB().min.x + 2.f,
					wallCollider->GetWorldAABB().max.x - 2.f,
					wallCollider->GetWorldAABB().max.y + 1.f,
					wallCollider->GetWorldAABB().max.y + 4.f);

			if (isWallFace && isRealWallTop)
			{
				const AABB wallAABB = wallCollider->GetWorldAABB();

				// 壁の上端位置を記憶する
				wallTopY = wallAABB.max.y;
				hasWallTop = true;

				// 壁の位置から、上端を越えるときの移動方向を記憶する
				if (wallNormal.x > 0.f)
				{
					wallTopDirection = -1.f;
				}
				else
				{
					wallTopDirection = 1.f;
				}

				// 仕様書 第7章：頂上に立てる空きがあるときだけ乗る
				if (wallTopMoveDirection == wallTopDirection &&
					playerAABB.min.y >= wallTopY - 2.f &&
					HasHeadroomToStand())
				{
					isWallTopTransitioning = true;
				}
			}
		}

		// 上側の足場に乗ったか確認
		if (normal.y > 0.5f)
		{
			const GameObject* ground = contact.first;
			const auto* groundCollider =
				ground->GetComponent<BoxCollider2D>();

			if (groundCollider != nullptr)
			{
				const AABB groundAABB =
					groundCollider->GetWorldAABB();

				const float distance =
					std::abs(playerAABB.min.y - groundAABB.max.y);//プレイヤーの足元と足場の上面との距離を計算

				if (distance < 8.f)
				{
					isWallTopTransitioning = false;
					hasWallTop = false;
				}
			}
		}
	}
	// 壁への接触は 1 フレームおきに切れる。
	//
	// 壁を押している間、めり込みは wallPushSpeed で 0.2px 程度に
	// 抑えられているので、離れるフレームが必ず混ざる。
	// そのたびに壁のぼりが解除されると、登りがもたついて見える。
	// （ログでは climb 1 → climb 0 が 1 フレームごとに入れ替わっていた）
	//
	// 直前に触れていた記憶を使って、欠落したフレームを埋める
	//
	// 注意：記憶を更新できるのは「本当に触れている」ときだけ。
	// 埋めた値で記憶を更新すると、記憶が自分を延命し続けて
	// 壁から離れても永久に「壁に触れている」ことになる
	const bool isTouchingWallRaw = isTouchingWall;

	if (!isTouchingWall &&
		wallMemoryTimer > 0.f &&
		wallMemoryNormalX != 0.f)
	{
		isTouchingWall = true;
		wallNormal = { wallMemoryNormalX, 0.f };
	}

	// 壁との接触が切れても、記憶した上端位置で判定する
	if (hasWallTop &&
		isDashing &&
		wallTopMoveDirection == wallTopDirection &&
		playerAABB.min.y >= wallTopY - 2.f &&
		HasHeadroomToStand())
	{
		isWallTopTransitioning = true;
	}

	// ダッシュ中の進行方向を取得する
	float wallClimbDirection = 0.f;

	if (isDashing)
	{
		wallClimbDirection = dashDirection;
	}

	// 壁から離れる方向にダッシュしているか
	const bool isMovingAwayFromWall =
		isTouchingWall &&
		wallClimbDirection != 0.f &&
		wallClimbDirection * wallNormal.x > 0.f;

	// 仕様書 第5章：地上で壁にぶつかるとダッシュは解除され、ノックバックする。
	//
	// 以前は OnCollisionEnter2D で「ぶつかった瞬間」だけ見ていたが、
	// Enter は最初の 1 回しか来ない上に、そのフレームで
	// isGrounded が落ちていると見逃すため、ダッシュが続いてしまっていた。
	// ここで毎フレーム見る。
	//
	// isGrounded はタイルの継ぎ目で 1 フレームおきに落ちることがあるので、
	// コヨーテタイムの残りも見て「地面にいる」と判断する。
	// 上昇中（ジャンプ直後）は第7章の壁のぼりに入るので対象外
	{
		const float verticalSpeed = rb->GetVelocity().y;

		const bool isOnFloorNow =
			(isGrounded || coyoteTimer > 0.f) && verticalSpeed <= 1.f;

		// 壁へ向かって進んでいるか。
		// wallNormal は壁からプレイヤーへ向くので、積が負なら押し込んでいる
		// ここだけは記憶ではなく生の接触を見る。
		// 記憶で判定すると、壁を離れた直後の何も無い場所で
		// ノックバックしてしまう
		// 乗り越えられる段差は壁として扱わない。
		//
		// 1 マスの段差も当たり判定の上では壁なので、
		// ここで弾くとノックバックしてダッシュが切れてしまう。
		// 登れる段差かどうかを先に調べて、登れるなら見逃す
		const bool isDashingIntoWall =
			isDashing &&
			isTouchingWallRaw &&
			!isTouchingBreakableWall &&
			dashDirection * wallNormal.x < 0.f &&
			stepUpRemaining <= 0.f &&
			!CanStepUpNow();

		if (isDashingIntoWall && isOnFloorNow)
		{
			EndDash();

			// 壁から遠ざかる向きへ押し戻しつつ、少し上へも跳ね上げる。
			// max なのは、すでに上へ速いときにそれを減らさないため
			rb->SetVelocity({
				wallNormal.x * wallHitKnockbackSpeed,
				(std::max)(verticalSpeed, wallHitKnockbackUpSpeed)
				});

			// ノックバック中は横入力を受け付けない。
			// これが無いと次のフレームで HandleNormalMovement が
			// 速度を上書きし、押し戻しが消えてしまう
			wallHitLockTimer = wallHitLockDuration;
			wallMemoryTimer = 0.f;
		}
	}

	// 仕様書 第7章：空中でダッシュ中に壁へ当たると、自動で登る
	// 専用のキーも、加速の能力も要らない
	//
	// → 壁のぼりは無しにした（見た目１・２とも）。
	// 戻すときは canDashWallClimb を true にする。登る処理そのものは残してある
	constexpr bool canDashWallClimb = false;

	const bool isWallClimbInput =
		canDashWallClimb &&
		isDashing &&
		!isGrounded &&
		wallKickLockTimer <= 0.f &&
		isTouchingWall &&
		wallClimbDirection != 0.f &&
		!isMovingAwayFromWall;

	// 仕様書 第8章：壁のぼり中（天井で止まっている間も含む）に Space で壁キック
	// 見た目２（ダンゴムシ）はジャンプできないので、ジャンプボタンの壁キックも出さない
	if (isDashing && !isGrounded && isTouchingWall &&
		!isMovingAwayFromWall && keyboard != nullptr &&
		Look::current != 2)
	{
		const bool isKickTriggered =
			keyboard->KeyIsTriggered(KEY_SPACE) ||
			keyboard->KeyIsTriggered('W') ||
			keyboard->KeyIsTriggered(KEY_UP_ARROW) ||
			Gamepad::Get().IsJumpTriggered();

		if (isKickTriggered)
		{
			DoWallKick(wallNormal);
			return;
		}
	}

	// 実際に壁を登っている最中か
	const bool isWallRunning = isWallClimbInput;

	// HandleDash は次のフレームでこれを見て、壁のぼり中ならキーを離した瞬間に
	// ダッシュを解除する（HandleDash の方が先に走るので、1フレーム前の値になる）
	wasWallClimbing = isWallClimbInput;

	// 壁に触れたことを少しの間おぼえておく。
	// 壁を押している間、接触は 1 フレームおきに切れるため、
	// 「今触れているか」だけで判断すると、切れたフレームに
	// 全速で押し込んでしまう
	if (isTouchingWallRaw)
	{
		wallMemoryTimer = wallMemoryDuration;
		wallMemoryNormalX = wallNormal.x;
	}
	else if (wallMemoryTimer > 0.f)
	{
		// 1 フレームだけ切れたのか、壁の上端を越えたのかを見分ける。
		// 横に壁が残っていなければ、待たずに忘れる
		if (IsWallStillBeside())
		{
			wallMemoryTimer = std::max(0.f, wallMemoryTimer - deltaTime);
		}
		else
		{
			wallMemoryTimer = 0.f;
			wallMemoryNormalX = 0.f;
		}
	}

	// 天井に接触した瞬間だけ処理する
	if (isTouchingCeiling && !wasTouchingCeiling)
	{
		// 猶予走行を解除

		if (isWallRunning)
		{
			// 仕様書 第7章：登っている途中で天井に頭をぶつけたら落ちる
			// 落ち始めるまでの短い間は、壁キックで逃げられる
			ceilingHangTimer = ceilingHangDuration;
			endDashAfterCeilingHang = true;

			rb->SetGravity(0.f);

			auto velocity = rb->GetVelocity();
			velocity.y = 0.f;
			rb->SetVelocity(velocity);
		}
		else
		{
			// 通常ジャンプなどで天井にぶつかった場合
			const float upSpeed = rb->GetVelocity().y;

			// 上へ向かっているときだけ、少しその高さにとどまる。
			// 落ちながら天井に触れたときに張り付くと、天井を伝う動きになってしまう
			if (upSpeed > 0.f)
			{
				// ぶつかったときの勢いに応じて、とどまる時間を変える。
				// 軽く当たっただけならすぐ落ち、全力で当たると最大までとどまる
				const float ratio = jumpPower > 0.f
					? std::min(1.f, upSpeed / jumpPower)
					: 1.f;

				ceilingHangTimer = ceilingHangDuration * ratio;

				// 重力を一時停止
				rb->SetGravity(0.f);

				// 上昇速度を止める
				auto velocity = rb->GetVelocity();
				velocity.y = 0.f;
				rb->SetVelocity(velocity);
			}
		}
	}

	wasTouchingCeiling = isTouchingCeiling;

	



	
	// 地形に沿った移動へ切り替える
	const bool useSurfaceMovement =
		(
			isWallTopTransitioning ||
			(
				isWallClimbInput &&
				!isTouchingCeiling
				)
			);


	// 天井にぶつかった直後はノックバックの速度を維持する
	if (isCeilingKnockback)
	{
		return;
	}

	// 壁のぼりが可能な状態なら地形に沿った移動に切り替える
	if (useSurfaceMovement)
	{
		movementMode = MovementMode::Loop;
	}
	else
	{
		movementMode = MovementMode::Normal;
	}

	switch (movementMode)
	{
	case MovementMode::Normal://通常移動
		HandleNormalMovement(deltaTime);
		break;

	case MovementMode::Loop://地形に沿った移動
		HandleLoopMovement(deltaTime);
		break;
	}
}

void PlayerController::HandleLoopMovement(float deltaTime)
{
	if (rb == nullptr)
	{
		return;
	}
	// 仕様書 第5章：方向を変えられるのは地上だけ（壁のぼり中は変えない）。
	// 編集モードのチェック（dashTurnOnlyOnGround）を外すと空中でも変えられる
	if (isDashing && (isGrounded || !dashTurnOnlyOnGround) && inputX != 0.f)
	{
		dashDirection = inputX;
	}

	// ダッシュ中は最後に設定した方向を維持する
	float moveDirection;

	if (isDashing)
	{
		moveDirection = dashDirection;
	}
	else
	{
		moveDirection = inputX;
	}
	// 壁の上端から足場へ移動中
	if (isWallTopTransitioning)
	{
		float currentSpeed = speedBoost->GetMoveSpeed(moveSpeed);

		// ダッシュ中は速度倍率を適用する
		if (isDashing)
		{
			currentSpeed *= GetDashMultiplier();
		}

		rb->SetVelocity({
			moveDirection * currentSpeed,
			0.f
			});

		return;
	}

	if (!isTouchingGround)//地形にぶつかってないと地形に沿った移動はしない
	{
		return;
	}

	// 入力がない場合は移動を停止する
	if (moveDirection == 0.f)
	{
		rb->SetVelocity({ 0.f, 0.f });
		return;
	}

	// 現在の進行方向に適した地形の法線を選ぶ
	const DirectX::XMFLOAT2 normal = SelectSurfaceNormal();



	if (normal.x == 0.f && normal.y == 0.f)
	{
		return;
	}

	// 法線に対して直角な、地形に沿った移動方向
	DirectX::XMFLOAT2 tangent = {
		normal.y,
		-normal.x
	};

	// 左入力なら進行方向を反転
	if (moveDirection < 0.f)
	{
		tangent.x = -tangent.x;
		tangent.y = -tangent.y;
	}

	float currentSpeed = speedBoost->GetMoveSpeed(moveSpeed);

	// ダッシュ中は速度倍率を適用する
	if (isDashing)
	{
		currentSpeed *= GetDashMultiplier();
	}

	// 仕様書 第7章：壁をのぼっている間だけ、さらに倍率を掛ける
	if (std::abs(normal.x) > 0.5f)
	{
		currentSpeed *= wallClimbSpeedMultiplier;

		// 壁沿いの移動は横の速度が 0 になるため、
		// 押し戻された分だけ壁から離れて接触が切れることがある。
		// 軽く壁へ押しつけて、登っている間は触れたままにする
		rb->SetVelocity({
			-normal.x * wallStickSpeed,
			tangent.y * currentSpeed
			});

		return;
	}

	// 地形に沿って移動
	rb->SetVelocity({
		tangent.x * currentSpeed,
		tangent.y * currentSpeed
		});
}


DirectX::XMFLOAT2 PlayerController::SelectSurfaceNormal() const
{
	// 地形を選ぶときに使う移動方向を決める
	float moveDirection;

	if (isDashing)
	{
		moveDirection = dashDirection;
	}
	else
	{
		moveDirection = inputX;
	}

	if (groundContacts.empty() || moveDirection == 0.f)
	{
		return { 0.f, 0.f };
	}

	auto* playerCollider = owner->GetComponent<BoxCollider2D>();

	if (playerCollider == nullptr)
	{
		return { 0.f, 0.f };
	}

	const AABB playerAABB = playerCollider->GetWorldAABB();//現在のプレイヤーの当たり判定の範囲を取得


	// 進行方向にある壁を探す。
	// 法線はタイルのつなぎ目で当てにならないので、相手の位置から決める
	for (const auto& contact : groundContacts)
	{
		const GameObject* ground = contact.first;// 接触している地形のオブジェクトを取得

		if (ground == nullptr)
		{
			continue;
		}

		const auto* groundCollider =
			ground->GetComponent<BoxCollider2D>();

		if (groundCollider == nullptr)
		{
			continue;
		}

		const AABB groundAABB = groundCollider->GetWorldAABB();

		// 足元より十分高い面でなければ、ただの床
		if (groundAABB.max.y <= playerAABB.min.y + surfaceFaceMargin)
		{
			continue;
		}

		// プレイヤーがまだ壁の高さの範囲内にいるか
		const bool overlapsWallHeight =
			playerAABB.min.y < groundAABB.max.y - 1.f &&
			playerAABB.max.y > groundAABB.min.y + 1.f;

		if (!overlapsWallHeight)
		{
			continue;
		}

		const float playerCenterX =
			(playerAABB.min.x + playerAABB.max.x) * 0.5f;
		const float groundCenterX =
			(groundAABB.min.x + groundAABB.max.x) * 0.5f;

		// 進行方向側にある面だけを壁として選ぶ
		const float toWall = groundCenterX - playerCenterX;

		if (toWall * moveDirection <= 0.f)
		{
			continue;
		}

		// 壁から離れる向きが法線
		return { toWall > 0.f ? -1.f : 1.f, 0.f };
	}

	// 壁の上端を越えたら、上面を選ぶ
	DirectX::XMFLOAT2 bestNormal = { 0.f, 0.f };
	float bestDistance = 1000000.f;

	for (const auto& contact : groundContacts)
	{
		const GameObject* ground = contact.first;
		const DirectX::XMFLOAT2 normal = contact.second;

		if (ground == nullptr || normal.y < 0.5f)
		{
			continue;
		}

		const auto* groundCollider =
			ground->GetComponent<BoxCollider2D>();

		if (groundCollider == nullptr)
		{
			continue;
		}

		const AABB groundAABB = groundCollider->GetWorldAABB();

		// プレイヤーの足元と地形上面の距離
		const float distance =
			std::abs(playerAABB.min.y - groundAABB.max.y);

		if (distance < bestDistance)
		{
			bestDistance = distance;
			bestNormal = normal;
		}
	}

	return bestNormal;
}

void PlayerController::HandleNormalMovement(float deltaTime)
{
	if (rb == nullptr)
	{
		return;
	}

	// 壁にぶつかってノックバックしている間は、横速度に触らない。
	// 押し戻される感触を残すため
	if (wallHitLockTimer > 0.f)
	{
		// 切り返しの途中で弾かれたときに「切り返し中」が残ると、次の切り返しで音が鳴らない
		wasTurningOnGround = false;
		return;
	}

	float dirX = inputX;
	float dirY = inputY;

	const float length = std::sqrt(dirX * dirX + dirY * dirY);

	if (length > 0.f)
	{
		dirX /= length;
		dirY /= length;
	}

	float currentMoveSpeed;

	if (speedBoost != nullptr)
	{
		currentMoveSpeed = speedBoost->GetMoveSpeed(moveSpeed);
	}
	else
	{
		currentMoveSpeed = moveSpeed;
	}

	// しゃがみ中はゆっくりだけ動ける
	if (isCrouching)
	{
		currentMoveSpeed *= crouchSpeedMultiplier;
	}

	// ダッシュ中だけ速度を上げる
	if (isDashing)
	{
		currentMoveSpeed *= GetDashMultiplier();

		// ダッシュジャンプの飛距離を抑えるため、空中では別の倍率をかける
		if (!isGrounded)
		{
			currentMoveSpeed *= dashJumpAirSpeedMultiplier;
		}
	}

	// ダッシュ中はキーを離しても進行方向を維持する
	float moveDirection;

	if (isDashing)
	{
		moveDirection = dashDirection;
	}
	else
	{
		moveDirection = dirX;
	}

	// 目標となる横速度を計算
	const float targetVelocityX = moveDirection * currentMoveSpeed;

	// 地上でダッシュの向きを変えた瞬間だけ、別の慣性に切り替える。
	//
	// 速度の符号が目標と逆を向いている間が「切り返し中」。
	// ここをゆっくり追従させると、勢いが残ったまま滑ってから
	// 向きが変わるので、急停止して見えなくなる
	float inertia = horizontalInertia;

	// 今の横速度。着地したフレームだけは、空中にいた最後のフレームの横速度を使う。
	// 着地した瞬間は物理が横速度をほぼ 0 に潰す（-412 が -5 になっていた）。
	// そのまま見ると、切り返しで滑っている最中に着地したとき「もう止まった」と見えて、
	// その場で逆向きの全速になっていた（着地と同時に逆へ入れると慣性が効かない）
	const bool isLandingFrame = isGrounded && !wasGroundedForMove;
	wasGroundedForMove = isGrounded;

	const float currentVelocityX = isLandingFrame
		? lastAirHorizontalSpeed
		: rb->GetVelocity().x;

	// 接地はコヨーテタイムの残りも見る。
	// タイルの継ぎ目では isGrounded が 1 フレームだけ落ちることがあり、
	// そのフレームだけ慣性が外れて、滑っている途中で一瞬で向きが変わっていた（「時々慣性が効かない」）
	//
	// ダッシュ中だけでなく、ダッシュの勢いが残っている間も切り返しとみなす。
	// 空中ではダッシュを解除できないので、空中でボタンを離していると着地した瞬間に解除される。
	// そのとき逆へ入れていると、歩きの慣性（horizontalInertia、0）で 1 フレームで向きが変わり、
	// 着地した瞬間の切り返しだけ慣性が効かなかった。
	// 歩きの速さより速く動いている、または切り返しの途中（wasTurningOnGround）なら続ける。
	// 途中で歩きの速さを下回っても、そこで急に向きが変わらないようにするため
	const bool hasDashMomentum =
		isDashing ||
		wasTurningOnGround ||
		std::abs(currentVelocityX) > currentMoveSpeed;

	// 地上で始まった切り返しは、途中で足場の端から落ちても最後まで続ける。
	// 空中の慣性（horizontalInertia）は 0 なので、落ちた瞬間に向きが変わってしまっていた
	const bool isTurningOnGround =
		hasDashMomentum &&
		(isGrounded || coyoteTimer > 0.f || wasTurningOnGround) &&
		dashTurnInertia > 0.f &&
		currentVelocityX * moveDirection < 0.f;

	if (isTurningOnGround)
	{
		inertia = dashTurnInertia;

		// 切り返しが始まった瞬間の速さを、ドリフトの出発点にする
		if (!wasTurningOnGround)
		{
			driftStartSpeed = std::abs(currentVelocityX);
			driftTimer = 0.f;
		}
	}

	// 切り返しの慣性を、音と砂ぼこりで分かるようにする。
	// 入った瞬間に「ズザッ」と鳴らし、滑っている間は足もとから砂ぼこりを出し続ける。
	// 慣性が働いている（すぐには向きが変わらない）ことを、目と耳で感じられるようにするため
	if (isTurningOnGround)
	{
		if (!wasTurningOnGround)
		{
			if (playerAudio != nullptr)
			{
				playerAudio->PlaySkid();
			}

			// 入った瞬間はまとめて出して、急ブレーキをかけたことを強く見せる
			for (int i = 0; i < 3; ++i)
			{
				SpawnTurnDust();
			}

			turnDustTimer = 0.f;
		}

		// 滑っている間は一定の間隔で出す。速く滑っているほど多く出す
		// （止まりかけでも同じ量だと、もう止まっているのに煙だけ出て見える）
		const float speedRatio = currentMoveSpeed > 0.f
			? std::clamp(std::abs(rb->GetVelocity().x) / currentMoveSpeed, 0.f, 1.f)
			: 0.f;

		turnDustTimer += deltaTime * speedRatio;

		constexpr float turnDustInterval = 0.03f;

		while (turnDustTimer >= turnDustInterval)
		{
			turnDustTimer -= turnDustInterval;
			SpawnTurnDust();
		}
	}

	wasTurningOnGround = isTurningOnGround;

	// 慣性が0なら従来どおり即座に速度を変更
	float newVelocityX = targetVelocityX;

	if (inertia > 0.f)
	{
		// 慣性の値が大きいほど、目標速度にゆっくり近づく
		const float rate =
			1.f - std::exp(-deltaTime / inertia);

		newVelocityX = currentVelocityX
			+ (targetVelocityX - currentVelocityX) * rate;
	}

	// 切り返し中はドリフト：前に進んでいた向きのまま、減速率（とイージング）で 0 まで落とす。
	// 今の速さ（rb）から減らさないのは、地上では物理の摩擦も毎フレーム速さを削っていて、
	// それを積み重ねると思ったより強く減速してしまうため。
	// 壁にぶつかったときは物理が横速度を 0 にするので、isTurningOnGround が外れてここに来ない。
	// 0 になったら次のフレームで切り返しが終わり、新しい向きへ進む
	if (isTurningOnGround && dashDriftDeceleration > 0.f)
	{
		driftTimer += deltaTime;
		newVelocityX = -moveDirection * GetDriftSpeed();
	}

	// 体とほぼ同じ高さしかない隙間には、立ったまま入らない。
	//
	// コライダーの高さは 1 マスちょうどなので、1 マスの隙間は余裕ゼロ。
	// 入ると床と天井の両方に当たり、物理が交互に押し返してがくがくする。
	// 手前で止めれば壁に当たったのと同じ見え方になる。
	//
	// 先読みの距離は targetVelocityX から出す。
	// newVelocityX から出すと、止めた瞬間に先読みが 2px まで縮んで
	// 隙間を見失い、また動き出す。それを毎フレーム繰り返すと
	// 止めたつもりが逆にがくがくの原因になる
	if (tightGapBlockTimer > 0.f)
	{
		tightGapBlockTimer = (std::max)(0.f, tightGapBlockTimer - deltaTime);

		// 止めた向きへ進もうとしている間だけ効かせる。
		// 逆を向けばすぐ動ける
		if (tightGapBlockDirection * newVelocityX > 0.f)
		{
			newVelocityX = 0.f;
		}
	}

	if (tightGapClearance > 0.f &&
		!isSliding &&
		!isCrouching &&
		stepUpRemaining <= 0.f &&
		playerCollider != nullptr &&
		targetVelocityX != 0.f)
	{
		const float gapDirection = targetVelocityX > 0.f ? 1.f : -1.f;

		const AABB box = playerCollider->GetWorldAABB();

		// 1 フレームで進む距離。止めても縮まない値を使う
		const float gapProbe = (std::max)(
			4.0f, std::abs(targetVelocityX) * deltaTime);

		const float gapLeft = box.min.x + gapDirection * gapProbe;
		const float gapRight = box.max.x + gapDirection * gapProbe;
		const float gapBottom = box.min.y + 1.f;

		// 体そのものは入るか（ふさがった壁なら入らない＝対象外）
		const bool bodyFits =
			IsAreaFree(gapLeft, gapRight, gapBottom, box.max.y - 1.f);

		// 頭の上に余裕があるか
		const bool hasClearanceAhead = IsAreaFree(
			gapLeft, gapRight, gapBottom, box.max.y + tightGapClearance);

		// 今いる場所には余裕がある（＝まだ隙間の外にいる）
		const bool hasClearanceHere = IsAreaFree(
			box.min.x, box.max.x, gapBottom, box.max.y + tightGapClearance);

		if (bodyFits && !hasClearanceAhead && hasClearanceHere)
		{
			tightGapBlockTimer = tightGapBlockHold;
			tightGapBlockDirection = gapDirection;

			newVelocityX = 0.f;
		}
	}

	// 壁に押し付けているときは、壁へ向かう速度をごく小さくする。
	//
	// 全速で押すと 1 フレームで 3〜4px めり込む。
	// 縦に積んだタイルの境目では、その横のめり込みより
	// タイルとの縦の重なりのほうが小さくなる瞬間があり、
	// 物理が「縦に当たった」と判断して上へ押し返し、落下を打ち消す。
	// これが壁に引っかかって落ちなくなる原因。
	// めり込みを 0.2px 程度に抑えれば、必ず横として解決される
	//
	// 絞るのは空中にいる間だけ。
	// 足場に乗ってしまえば落下を打ち消される心配はないので、
	// 壁ぎわでも普通に歩ける
	if (!isGrounded &&
		wallMemoryTimer > 0.f &&
		newVelocityX * wallMemoryNormalX < 0.f)
	{
		newVelocityX = -wallMemoryNormalX * wallPushSpeed;
	}

	// 横速度だけ変更し、ジャンプや落下の速度は維持する
	rb->SetVelocity({
		newVelocityX,
		rb->GetVelocity().y
		});

	lastMoveVelocityX = newVelocityX;

	// 仕様書 第5章：方向を変えられるのは地上だけ。
	// 編集モードのチェック（dashTurnOnlyOnGround）を外すと空中でも変えられる
	if (isDashing && (isGrounded || !dashTurnOnlyOnGround) && inputX != 0.f)
	{
		dashDirection = inputX;
	}
}

void PlayerController::HandleAnimation()
{
	if (anim == nullptr)
	{
		return;
	}

	// 実際の横移動速度を取得する。
	// Rigidbodyがない場合は、停止中として扱う。
	float velocityX = 0.0f;

	if (rb != nullptr)
	{
		velocityX = rb->GetVelocity().x;
	}

	// 微小な速度で向きが頻繁に切り替わらないようにする。
	constexpr float moveThreshold = 0.1f;

	// 壁にぶつかってノックバックしている間は向きを変えない。
	//
	// 押し戻されて横速度が逆向きになるため、速度だけで決めると
	// ぶつかった瞬間に振り返ってしまう。壁を見たまま弾かれたい。
	//
	// スライディング中も同じで、行き止まりで押し戻されても向きは変えない
	const bool canTurn = wallHitLockTimer <= 0.f && !isSliding;

	if (isSliding)
	{
		isFacingRight = slideDirection >= 0.f;
	}

	// プレイヤーの移動している方向に向きを更新する。
	if (canTurn && velocityX > moveThreshold)
	{
		isFacingRight = true;
	}
	else if (canTurn && velocityX < -moveThreshold)
	{
		isFacingRight = false;
	}

	if (Look::current == 2)
	{
		HandleAnimationLook2(velocityX);
		return;
	}

	const char* nextAnimation = nullptr;

	if (isSliding)
	{
		// スライドを始めたときに向いていた方向
		nextAnimation = slideDirection >= 0.0f ? "SlideRight" : "SlideLeft";
	}

	else if (isCrouching)
	{
		// しゃがみ専用の絵は無いので、スライディングの絵を使う
		nextAnimation = isFacingRight ? "SlideRight" : "SlideLeft";
	}

	else if (isRolled)
	{
		// 見た目２の丸まり。ダッシュ中はダッシュの向き、空中は向いている方へ転がす
		const bool rollRight = isDashing ? dashDirection >= 0.0f : isFacingRight;
		nextAnimation = rollRight ? "RollRight" : "RollLeft";
	}

	else if (isDashing)
	{
		//実際の移動中ではなく、ダッシュ開始時に向いていた方向
		nextAnimation = dashDirection >= 0.0f ? "DashRight" : "DashLeft";
	}

	else if (!isGrounded)
	{
		if (isFacingRight)
		{
			nextAnimation = "JumpRight";
		}
		else
		{
			nextAnimation = "JumpLeft";
		}
	}
	else if (std::abs(velocityX) > moveThreshold)
	{
		if (isFacingRight)
		{
			nextAnimation = "WalkRight";
		}
		else
		{
			nextAnimation = "WalkLeft";
		}
	}
	else
	{
		if (isFacingRight)
		{
			nextAnimation = "StaticRight";
		}
		else
		{
			nextAnimation = "StaticLeft";
		}
	}

	if (anim->GetCurrAnimName() != nextAnimation)
	{
		anim->SetCurrAnimation(nextAnimation);
	}
}


// 見た目２（ダンゴムシ）のアニメの選び方。上から順に、当てはまった最初のものを出す。
//
//   1. 丸まっている
//        丸まりかけの途中 → Curl（1 回だけ）
//        横に動いている   → Roll（動いている向きへ転がる）
//        止まっている     → RollStill（回さない）
//   2. 開きかけの途中     → Uncurl（1 回だけ）
//   3. それ以外（立っている）
//        横に動いている   → Walk
//        止まっている     → Static
//
// キツネと同じ分岐（ダッシュ・ジャンプ・スライディング）に乗せていたときは、
// コヨーテタイムの間だけ「空中＝ジャンプの絵」になったり、
// 止まっているのに玉が回ったりして、よく分からない絵が一瞬出ていた。
// 見た目２の状態は「丸まっているか、立っているか」の 2 つだけなので、それだけで決める
void PlayerController::HandleAnimationLook2(const float velocityX)
{
	// HandleAnimation と同じ、向きを変えない程度の小さな速さ
	constexpr float moveThreshold = 0.1f;
	const bool isMoving = std::abs(velocityX) > moveThreshold;

	const char* nextAnimation = nullptr;

	if (isRolled)
	{
		if (curlTimer > 0.f)
		{
			nextAnimation = isFacingRight ? "CurlRight" : "CurlLeft";
		}
		else if (isMoving)
		{
			// 動いている向きへ転がす（左向きの絵は鏡写しなので逆回転になる）
			nextAnimation = velocityX > 0.f ? "RollRight" : "RollLeft";
		}
		else
		{
			nextAnimation = isFacingRight ? "RollStillRight" : "RollStillLeft";
		}
	}
	else if (uncurlTimer > 0.f)
	{
		nextAnimation = isFacingRight ? "UncurlRight" : "UncurlLeft";
	}
	else if (isMoving)
	{
		nextAnimation = isFacingRight ? "WalkRight" : "WalkLeft";
	}
	else
	{
		nextAnimation = isFacingRight ? "StaticRight" : "StaticLeft";
	}

	if (anim->GetCurrAnimName() != nextAnimation)
	{
		anim->SetCurrAnimation(nextAnimation);
	}
}

void PlayerController::OnCollisionEnter2D(const GameObject& other)
{

	// 針に触れたら、どの向きから当たっても死亡。
	//
	// 以前は「とがっている側から入ってきたときだけ」刺さるようにしていた
	//（横から当たる・裏から乗るのは平気）。分かりにくいので、触れたら死ぬに統一した。
	// 当たり判定は絵に合わせてあるので（CLAUDE.md の寸法の約束：21/64）、見た目どおりに当たる
	// ゴールのクリア演出中は死なない（演出の途中で針に落ちても、そのまま飛ばす）
	if (other.GetTag() == ObjectTag::SPIKE && goalClearTimer <= 0.f)
	{
		if (rb != nullptr)
		{
			isDead = true;
			rb->SetVelocity({ 0.f, 0.f });
		}
		return;
	}

}

// ダッシュで壊せる壁なら壊す。壊したら true
//
// Enter だけでなく Stay からも呼ぶ。
// Enter は組み合わせごとに 1 回しか来ないため、
// 角をかすって最初に触れた瞬間の法線が縦向きだと、
// そのブロックは二度と壊せなくなる。
// 縦に積んだ壊れる壁で途中から進めなくなる原因
bool PlayerController::TryBreakWall(const GameObject& other)
{
	const auto* breakableWall =
		other.GetComponent<BreakableObjectComponent>();

	if (breakableWall == nullptr ||
		breakableWall->GetBreakType() !=
		BreakableObjectComponent::BreakType::Boost)
	{
		return false;
	}

	if (!isDashing)
	{
		return false;
	}

	// 法線は使わず、位置で「横からぶつかっているか」を見る。
	// SAT の法線は重なりの小さい軸で決まるので、
	// 角では縦向きになり、横からぶつかっていても壊せない
	if (playerCollider == nullptr)
	{
		return false;
	}

	const auto* wallCollider = other.GetComponent<BoxCollider2D>();

	if (wallCollider == nullptr)
	{
		return false;
	}

	const AABB playerAABB = playerCollider->GetWorldAABB();
	const AABB wallAABB = wallCollider->GetWorldAABB();

	// 縦に少しでも重なっていれば、横からぶつかっているとみなす。
	//
	// ここを 8px にしていたとき、縦に積んだ壊れる壁で詰まった。
	// 下段を壊して進むと、次に行き手を塡ぐのは上段のブロックで、
	// それとの縦の重なりは頭がわずかに入るだけの 5px 程度しか無い。
	// 重なっている以上は実際に行き手を塡いでいるので、壊せないと止まる
	constexpr float breakOverlapMargin = 2.0f;

	const float overlapY =
		(std::min)(playerAABB.max.y, wallAABB.max.y) -
		(std::max)(playerAABB.min.y, wallAABB.min.y);

	if (overlapY < breakOverlapMargin)
	{
		return false;
	}

	// 進んでいる向きにある壁か
	const float playerCenterX =
		(playerAABB.min.x + playerAABB.max.x) * 0.5f;

	const float wallCenterX =
		(wallAABB.min.x + wallAABB.max.x) * 0.5f;

	const float towardWall = wallCenterX > playerCenterX ? 1.f : -1.f;

	if (dashDirection * towardWall <= 0.f)
	{
		return false;
	}

	breakableWall->Break();

	// 接触の記録からも外す。
	// 残しておくと、次のフレーム以降に
	// 破棄済みのポインタをたどってしまう
	groundContacts.erase(&other);
	isTouchingGround = !groundContacts.empty();

	return true;
}

void PlayerController::OnCollisionEnter2D(
	const GameObject& other,
	const CollisionManifold& manifold)
{
	// 相手がワープTriggerなら、指定位置へ移動する。
	if (const auto* warp = other.GetComponent<WarpComponent>())
	{
		WarpToPosition(warp->GetTargetPosition());
		return;
	}

	// 既存のトゲとの衝突処理
	OnCollisionEnter2D(other);

	if (other.GetTag() != ObjectTag::GROUND &&
		other.GetTag() != ObjectTag::ONE_WAY_PLATFORM)
	{
		return;
	}

	DirectX::XMFLOAT2 normal =
	{
		-manifold.normal.x,
		-manifold.normal.y
	};

	// 壁との衝突か確認する
	const bool isWallCollision = std::abs(normal.x) > 0.5f;

	// ダッシュしながら壊れる壁へ横からぶつかった場合は、
	// 何より先に壊す。
	//
	// 先にスライドの壁処理を通すと、最初の 1 マスを壊した時点で
	// 滑りが終わってしまい、次のマスにはダッシュでぶつかることになる。
	// その結果「壁への衝突」と判定されてノックバックする
	if (TryBreakWall(other))
	{
		return;
	}

	// スライド中に壁へぶつかったときの処理。
	//
	// 1 マスの隙間を滑るとき、天井タイルの角から
	// 横向きの法線が出て「壁にぶつかった」と誤判定され、
	// 滑りがその場で止まってしまう。天井なら無視する
	if (isSliding && isWallCollision && !IsCeilingContact(other))
	{
		// 行き止まり。滑りを打ち切って、ダッシュを解除し、しゃがみへ移る。
		//
		// EndSlide() を使わないのは、あれが当たり判定を
		// 通常の高さへ戻してしまうため。
		// しゃがみはスライディングと同じ高さなので、縮めたまま引き継ぐ。
		// 戻すべき形は normalCollider* に残っているので、
		// 下を離せば UpdateCrouch() が頭上を見て立ち上がらせる
		isSliding = false;
		slideTimer = 0.f;
		slideStaminaWasShort = false;
		isCrouching = true;

		EndDash();

		if (rb != nullptr)
		{
			auto velocity = rb->GetVelocity();
			velocity.x = 0.f;
			rb->SetVelocity(velocity);
		}
	}

	// 壁を壊す能力を持っているか記録する
	const bool canBreakBoostWall =
		speedBoost != nullptr &&
		speedBoost->HasAbility(
			SpeedBoostComponent::BoostAbility::BreakWall
		);


	// 仕様書 第5章の「地上で壁にぶつかるとダッシュ解除」は、
	// 接触の瞬間だけでは取りこぼしが出るため
	// HandleMovement 側で毎フレーム見る（HandleWallHit）

	const auto* breakable =
		other.GetComponent<BreakableObjectComponent>();


	if (breakable != nullptr)
	{
		// （横から壊す判定はこの関数の先頭で済ませている）

		// 急降下中に、壊れる床へ上からぶつかった場合
		if (breakable->GetBreakType() ==
			BreakableObjectComponent::BreakType::Dive &&
			isDiving &&
			normal.y > 0.5f)
		{
			breakable->Break();
			isDiving = false;
			return;
		}
	}


	// 通常の地形との接触処理
	groundContacts[&other] = normal;
	collisionNormal = normal;
	isTouchingGround = true;

	// OnCollisionStay2D と同じく、法線だけでなく位置も確かめる。
	// タイルの角では、横の壁なのに上向きの法線が出ることがあるため
	if (normal.y > 0.5f && IsFloorContact(other))
	{
		isGrounded = true;
		isDiving = false;

		//地面の上に新しく接触したときに着地音を鳴らす
		if (playerAudio != nullptr)
		{
			playerAudio->PlayLand();
		}

		DirectX::XMFLOAT2 normal = {
			-manifold.normal.x,
			-manifold.normal.y
		};

		groundContacts[&other] = normal;
		collisionNormal = normal;
		isTouchingGround = true;
	}
}

// プレイヤーが最後に触れたチェックポイントを登録する。
void PlayerController::SetCheckpoint(
	const DirectX::XMFLOAT3& position,
	GameObject* checkpoint)
{
	Scene* scene = owner->GetContext().gameScene;

	if (scene != NULL && scene->areaStream.enabled)
	{
		scene->areaStream.SetCheckpoint(*scene, checkpoint);

		//チェックポイントはエリア移動によって削除される可能性があるためポインタを残さない	
		lastCheckpointObject = nullptr;

		lastCheckpointPosition = position;

		return;
	}

	// 別のチェックポイントに触れたときだけ、旗の表示を切り替える。
	if (lastCheckpointObject != checkpoint)
	{
		// 以前の旗があれば、アニメーションを止めて静止画像に戻す。
		if (lastCheckpointObject != nullptr)
		{
			CheckpointComponent* previousCheckpoint =
				lastCheckpointObject->GetComponent<CheckpointComponent>();

			if (previousCheckpoint != nullptr)
			{
				previousCheckpoint->SetActivated(false);
			}
		}

		// 今回触れた旗を、最後に触れたチェックポイントとして記録する。
		lastCheckpointObject = checkpoint;

		// 新しい旗だけアニメーションさせる。
		if (lastCheckpointObject != nullptr)
		{
			CheckpointComponent* currentCheckpoint =
				lastCheckpointObject->GetComponent<CheckpointComponent>();

			if (currentCheckpoint != nullptr)
			{
				currentCheckpoint->SetActivated(true);
			}
		}
	}

	// 復帰時に使う座標を保存する。
	lastCheckpointPosition = position;
}
void PlayerController::Kill()
{
	if (goalClearTimer > 0.f || rb == nullptr)
	{
		return;
	}

	isDead = true;
	rb->SetVelocity({ 0.f, 0.f });
}

void PlayerController::RespawnAtCheckPoint()
{
	owner->GetTransform()->SetPosition(lastCheckpointPosition);

	// 死んだとき・クリアしたとき（どちらも暗転が閉じきったここに来る）は、
	// 壊した壁や落ちたばねなども含めて、ステージを読み込んだときの状態へ戻す
	if (Scene* scene = owner->GetContext().gameScene)
	{
		StageReset::Reset(*scene);
	}

	auto* cameraConroller = owner->GetComponent<CameraController>();

	if (cameraConroller != nullptr)
	{
		cameraConroller->SnapToTarget();
	}

	if (rb != nullptr)
	{
		rb->SetGravity(normalGravity);
		rb->SetVelocity({ 0.0f, 0.0f });
		rb->SetAngularVel(0.f);
		rb->Wake();
	}

	// 特殊移動や天井衝突の状態を解除
	groundContacts.clear();
	isTouchingGround = false;
	isCeilingKnockback = false;
	ceilingHangTimer = 0.f;
	wasTouchingCeiling = false;
	movementMode = MovementMode::Normal;
	// 復帰時にダッシュ状態を解除する
	isDashing = false;
	dashDirection = 0.f;
	isDead = false;
	isGrounded = false;

	hp = maxHP;
	invulnerabilityTimer = invulnerabilityDuration;

	// 復帰後のプレイヤーの位置情報を更新する
	auto* playerCollider = owner->GetComponent<BoxCollider2D>();

	if (playerCollider != nullptr)
	{
		const AABB playerAABB = playerCollider->GetWorldAABB();

		previousPlayerBottom = playerAABB.min.y;
		previousPlayerTop = playerAABB.max.y;
		previousPlayerLeft = playerAABB.min.x;
		previousPlayerRight = playerAABB.max.x;
	}
}

void PlayerController::RespawnAtInitialPosition()
{
	// プレイヤーをゲーム開始位置へ戻す。
	owner->GetTransform()->SetPosition(initialPosition);

	// 落ちきったときも、死んだときと同じくステージを元の状態へ戻す
	if (Scene* scene = owner->GetContext().gameScene)
	{
		StageReset::Reset(*scene);
	}

	// 落下中の速度や猶予移動の重力設定をリセットする。
	if (rb != nullptr)
	{
		rb->SetGravity(normalGravity);
		rb->SetVelocity({ 0.0f, 0.0f });
		rb->SetAngularVel(0.0f);
		rb->Wake();
	}

	// 落下前の接触状態や特殊移動状態を解除する。
	groundContacts.clear();
	// 復帰時にダッシュ状態を解除する
	isDashing = false;
	dashDirection = 0.f;
	isGrounded = false;
	isTouchingGround = false;
	isDiving = false;
	isCeilingKnockback = false;
	ceilingHangTimer = 0.f;
	wasTouchingCeiling = false;
	isWallTopTransitioning = false;
	hasWallTop = false;
	coyoteTimer = 0.0f;
	collisionNormal = { 0.0f, 0.0f };
	movementMode = MovementMode::Normal;

	// 落下によって加速が残らないようにする。
	if (speedBoost != nullptr)
	{
		speedBoost->ResetBoost();
	}

	// プレイヤー状態を通常に戻す。
	isDead = false;
	hp = maxHP;
	invulnerabilityTimer = invulnerabilityDuration;

	// 復帰先へカメラを合わせる。
	CameraController* cameraController =
		owner->GetComponent<CameraController>();

	if (cameraController != nullptr)
	{
		cameraController->SnapToTarget();
	}

	// 次の衝突判定で使う前フレームの位置情報も更新する。
	BoxCollider2D* playerCollider =
		owner->GetComponent<BoxCollider2D>();

	if (playerCollider != nullptr)
	{
		const AABB playerAABB = playerCollider->GetWorldAABB();

		previousPlayerBottom = playerAABB.min.y;
		previousPlayerTop = playerAABB.max.y;
		previousPlayerLeft = playerAABB.min.x;
		previousPlayerRight = playerAABB.max.x;
	}
}

void PlayerController::HandleJump(float deltaTime)
{
	if (rb == nullptr || keyboard == nullptr)
	{
		return;
	}

	// 地面にいる間はジャンプ猶予時間をリセット
	if (isGrounded)
	{
		coyoteTimer = coyoteTime;
	}
	else
	{
		coyoteTimer = std::max(0.f, coyoteTimer - deltaTime);
	}


	// 仕様書 第2章：Space / W / ↑
	const Gamepad& pad = Gamepad::Get();

	// 見た目２（ダンゴムシ）はジャンプできない仕様。
	// 入力だけを無かったことにして、猶予時間や落下の処理はそのまま通す
	const bool canJump = Look::current != 2;

	const bool isJumpTriggered = canJump && (
		keyboard->KeyIsTriggered(KEY_SPACE) ||
		keyboard->KeyIsTriggered('W') ||
		keyboard->KeyIsTriggered(KEY_UP_ARROW) ||
		pad.IsJumpTriggered());

	const bool isJumpPressed = canJump && (
		keyboard->KeyIsPressed(KEY_SPACE) ||
		keyboard->KeyIsPressed('W') ||
		keyboard->KeyIsPressed(KEY_UP_ARROW) ||
		pad.IsJumpPressed());

	// Celeste の Input.Jump.Check。頂点で重力を軽くする判定に使う
	isJumpButtonHeld = isJumpPressed;

	// Celeste の varJumpTimer にあたる、飛び出してからの時間
	if (isJumpHeld)
	{
		jumpHoldTimer += deltaTime;
	}

	// 仕様書 第4章：押している間だけ上昇し、離すと上昇が止まる
	if (isJumpHeld)
	{
		const DirectX::XMFLOAT2 velocity = rb->GetVelocity();

		if (velocity.y <= 0.f)
		{
			isJumpHeld = false;
		}
		else if (!isJumpPressed)
		{
			// 離しても、最小ジャンプ高度までは上がるように速度を残す
			float minSpeed = 0.f;

			if (minJumpHeight > 0.f && normalGravity > 0.f)
			{
				minSpeed =
					std::sqrt(2.f * normalGravity * minJumpHeight);
			}

			rb->SetVelocity(
				{ velocity.x, std::min(velocity.y, minSpeed) });

			isJumpHeld = false;
		}
		else if (isDashing && stamina != nullptr)
		{
			// 仕様書 第6章：ダッシュ中のジャンプは押していた時間に比例して減る
			stamina->Drain(jumpStaminaPerSecond * deltaTime);
		}
	}

	// 先行入力：押した瞬間を少しの間おぼえておく
	if (isJumpTriggered)
	{
		jumpBufferTimer = jumpBufferTime;
	}
	else
	{
		jumpBufferTimer = std::max(0.f, jumpBufferTimer - deltaTime);
	}

	// 通常のジャンプ
	if (coyoteTimer > 0.f && jumpBufferTimer > 0.f)
	{
		{
			DirectX::XMFLOAT2 velocity = rb->GetVelocity();

			// ダッシュ中はジャンプの高さを別に調整できる
			velocity.y = isDashing
				? jumpPower * dashJumpHeightMultiplier
				: jumpPower;

			rb->SetVelocity(velocity);

			// Celeste: varJumpTimer = VarJumpTime;
			jumpHoldTimer = 0.f;

			ApplyJumpStretch();

			//ジャンプ時にジャンプ音を鳴らす
			if (playerAudio != nullptr)
			{
				playerAudio->PlayJump();
			}

			isGrounded = false;
			coyoteTimer = 0.f;
			jumpBufferTimer = 0.f;
			isJumpHeld = true;
		}

	}
}

// ばねで跳ね上げる（SpringComponent から呼ぶ）。
//
// ジャンプと違い、ボタンを離しても上昇を止めない（isJumpHeld を立てない）。
// 見た目２のダンゴムシはジャンプできないので、ボタンに関係なく同じ高さまで上がる必要がある
void PlayerController::BounceFromSpring(const float height, const GameObject* spring)
{
	if (rb == nullptr || isDead)
	{
		return;
	}

	// 地上に降りずに同じばねをもう一度踏んだら、ダッシュを解除する。
	// 壁ぎわのばねなどで、ダッシュのまま同じばねを跳ね続けて抜けられなくなるのを防ぐ。
	// 別のばねへ渡っていくのは遊び方として残したいので、「同じばね」のときだけにする
	const std::uint64_t springId = spring != nullptr ? spring->GetInstanceId() : 0;
	const bool isSameSpringAgain = springId != 0 && springId == lastBouncedSpringId;

	lastBouncedSpringId = springId;

	if (isSameSpringAgain && isDashing && !isSliding)
	{
		EndDash();
	}

	// ばねで跳ねた瞬間は「着地した」とみなし、地上と同じようにダッシュを操作できるようにする。
	//
	// ダッシュは空中では解除できず、向きも地上でしか変えられない（dashTurnOnlyOnGround）。
	// ところがばねは床に着く前に跳ね上げるので、壁ぎわのばねへダッシュで突っ込むと
	// 「壁を押したまま跳ねる → ばねに落ちる → また跳ねる」を、スタミナが尽きるまで抜けられなかった。
	// ここで、離していればダッシュを解除し、逆へ入れていればその向きに変える
	if (isDashing && !isSliding)
	{
		const bool isDashHeld =
			IsMouseDashHeld() ||
			(keyboard != nullptr && keyboard->KeyIsPressed(KEY_SHIFT)) ||
			Gamepad::Get().IsDashPressed();

		if (!isDashHeld)
		{
			EndDash();
		}
		else if (inputX != 0.f)
		{
			dashDirection = inputX;

			// 向きを変えるだけだと、空中の慣性で前の勢いがしばらく残り、
			// 逆へ入れていても少し流されてから向きが変わっていた。
			// ばねを踏んだ瞬間は慣性を無視して、横の速度を入力の向きへすぐ切り替える。
			// 速さは空中のダッシュの速さ（HandleNormalMovement と同じ決め方）にし、
			// それより速く飛んでいたときはその速さを保つ（ばねで減速させない）
			const float baseSpeed = speedBoost != nullptr
				? speedBoost->GetMoveSpeed(moveSpeed)
				: moveSpeed;
			const float airDashSpeed =
				baseSpeed * GetDashMultiplier() * dashJumpAirSpeedMultiplier;

			DirectX::XMFLOAT2 turnedVelocity = rb->GetVelocity();
			turnedVelocity.x = dashDirection * (std::max)(std::abs(turnedVelocity.x), airDashSpeed);
			rb->SetVelocity(turnedVelocity);
		}
	}

	// v = √(2gh)
	float gravity = normalGravity * riseGravityMultiplier;

	if (isDashing)
	{
		gravity *= dashJumpGravityMultiplier;
	}

	const float speed = gravity > 0.f
		? std::sqrt(2.f * gravity * (std::max)(height, 0.f))
		: jumpPower;

	DirectX::XMFLOAT2 velocity = rb->GetVelocity();
	velocity.y = speed;
	rb->SetVelocity(velocity);

	// 地上・ジャンプまわりの状態を「飛び出した直後」にそろえる。
	// 残っていると、次のフレームで接地扱いになったり先行入力のジャンプが出たりする
	isGrounded = false;
	coyoteTimer = 0.f;
	jumpBufferTimer = 0.f;
	isJumpHeld = false;
	ceilingHangTimer = 0.f;
	stepUpRemaining = 0.f;

	ApplyJumpStretch();

	if (playerAudio != nullptr)
	{
		playerAudio->PlayJump();
	}
}

void PlayerController::LaunchFromSideSpring(const float directionX, const float speed)
{
	if (rb == nullptr || isDead || directionX == 0.f)
	{
		return;
	}

	if (isSliding)
	{
		EndSlide();
	}

	// ダッシュ中なら、弾かれた向きへダッシュを続ける（空中では向きを変えられないため、ここで変える）
	if (isDashing)
	{
		dashDirection = directionX;
	}

	// 横に飛ばすだけだと、床の上では摩擦と接地ですぐ止まって見える。
	// 少しだけ浮かせて（半マス = 32px 届く初速）、空中を飛んでいく形にする。
	// すでに上へ速いとき（上向きのばねの直後など）は、それを減らさない
	const float gravity = normalGravity * riseGravityMultiplier;
	const float hopSpeed = gravity > 0.f ? std::sqrt(2.f * gravity * 32.f) : 0.f;

	DirectX::XMFLOAT2 velocity = rb->GetVelocity();
	velocity.x = directionX * speed;
	velocity.y = (std::max)(velocity.y, hopSpeed);
	rb->SetVelocity(velocity);

	// 横の入力を少しの間止める。壁にぶつかったときのノックバックと同じ仕組み（HandleNormalMovement が見る）
	wallHitLockTimer = sideSpringLockDuration;
	wallMemoryTimer = 0.f;
	wallMemoryNormalX = 0.f;

	isGrounded = false;
	coyoteTimer = 0.f;
	jumpBufferTimer = 0.f;
	stepUpRemaining = 0.f;

	if (playerAudio != nullptr)
	{
		playerAudio->PlayJump();
	}
}

void PlayerController::BeginGoalClear(const int startId)
{
	if (isDead || goalClearTimer > 0.f || owner == nullptr)
	{
		return;
	}

	// 復帰の暗転中（死んで戻る途中など）に触れても、二重に始めない
	if (const auto* retryTransition = owner->GetComponent<RetryTransitionComponent>();
		retryTransition != nullptr && retryTransition->IsRunning())
	{
		return;
	}

	goalClearTimer = goalClearDuration;
	goalTargetStartId = startId;

	// 触れた時点で押していたマウスボタンは「押した瞬間」に数えない（早送りの判定用）
	wasGoalSkipMouseHeld = mouse != nullptr && (mouse->LeftPressed() || mouse->RightPressed());
	isGoalSkipRequested = false;

	// ゴールしたら、解除できない設定でも解除する
	EndDash(true);

	if (isSliding)
	{
		EndSlide();
	}

	// クリアの紙吹雪。死んだときの破片（SpawnDeathExplosion）と同じ部品を、上へ噴き上げる向きで使う
	Scene* scene = owner->GetContext().gameScene;

	if (scene == nullptr)
	{
		return;
	}

	const DirectX::XMFLOAT3 center = owner->GetTransform()->GetPosition();

	// 足もとから広がる光の輪。死んだときの閃光（break_flash）を大きく・ゆっくり使う。
	// 大きさと速さの違う 2 つを重ねて、1 回で終わらず「ドーン」と残るようにする
	for (int ring = 0; ring < 2; ++ring)
	{
		GameObject* flash = scene->Add2DObject();

		if (flash == nullptr)
		{
			continue;
		}

		flash->SetName("GoalFlash");

		AnimatorComponent& flashAnim =
			flash->AddComponent<AnimatorComponent>(flash->GetRenderer());

		flashAnim.SetRenderLayer(RenderLayer::Default);
		flashAnim.SetSortOrder(11);
		flashAnim.SetStatic(L"../../assets/break_flash.png");

		flash->GetTransform()->SetScale({ 60.f, 60.f, 1.f });
		flash->GetTransform()->SetPosition(center);

		BreakEffectComponent& fx = flash->AddComponent<BreakEffectComponent>();
		fx.velocity = { 0.f, 0.f };
		fx.SetScaleRange(60.f, ring == 0 ? 560.f : 340.f);
		fx.life = ring == 0 ? 0.45f : 0.7f;
		fx.pieceGravity = 0.f;
	}

	// 24 個を、真上を中心に左右 80 度ずつの扇へ広げる。
	// 横へ広げすぎると壁に埋まって見えるので、上向きにしぼる
	constexpr int pieceCount = 24;
	constexpr float spreadRad = 80.f * 3.14159265f / 180.f;

	for (int i = 0; i < pieceCount; ++i)
	{
		GameObject* piece = scene->Add2DObject();

		if (piece == nullptr)
		{
			continue;
		}

		piece->SetName("GoalSparkle");

		AnimatorComponent& effectAnim =
			piece->AddComponent<AnimatorComponent>(piece->GetRenderer());

		effectAnim.SetRenderLayer(RenderLayer::Default);
		effectAnim.SetSortOrder(12);
		effectAnim.SetStatic(L"../../assets/break_spark.png");

		piece->GetTransform()->SetScale({ 26.f, 26.f, 1.f });
		piece->GetTransform()->SetPosition(center);

		const float t = static_cast<float>(i) / static_cast<float>(pieceCount - 1);
		const float angle = 1.5707963f + (t * 2.f - 1.f) * spreadRad;

		// 3 段階に速さを変えて、輪ではなく散らばって見えるようにする
		constexpr float speeds[] = { 820.f, 620.f, 440.f };
		const float speed = speeds[i % 3];

		// 大きさも少しばらす（同じ大きさだと粒がそろいすぎて安っぽい）
		const float size = (i % 2 == 0) ? 34.f : 24.f;
		piece->GetTransform()->SetScale({ size, size, 1.f });

		BreakEffectComponent& fx = piece->AddComponent<BreakEffectComponent>();
		fx.velocity = { std::cos(angle) * speed, std::sin(angle) * speed };
		fx.SetScaleRange(size, 0.f);
		fx.life = 1.1f;
		fx.pieceGravity = 1400.f;
	}
}

void PlayerController::FinishGoalClear()
{
	Scene* scene = owner->GetContext().gameScene;

	if (scene != nullptr && scene->areaStream.enabled)
	{
		DirectX::XMFLOAT3 targetPosition = {};

		//未生成エリアのスタート地点も登録してある配置情報から取得
		if (scene->areaStream.FindStartPosition(
			goalTargetStartId,
			targetPosition))
		{
			SetCheckpoint(
				targetPosition,
				nullptr
			);
		}
		else
		{
			SetCheckpoint(
				initialPosition,
				nullptr);
		}
	}
	else
	{
		// 行き先の旗を復帰地点にして、死んだときと同じ暗転で飛ばす。
		// 暗転が閉じきった瞬間に RespawnAtCheckPoint が呼ばれ、開くときにはもう旗の前にいる。
		// 旗が見つからない（消した・番号違い）ときは、ゲームの開始位置へ戻す
		if (const StartPointComponent* start = StartPointComponent::Find(goalTargetStartId))
		{
			SetCheckpoint(start->GetSpawnPosition(), start->GetOwner());
		}
		else
		{
			SetCheckpoint(initialPosition, nullptr);
		}

		if (speedBoost != nullptr)
		{
			speedBoost->ResetBoost();
		}

		if (auto* retryTransition = owner->GetComponent<RetryTransitionComponent>())
		{
			retryTransition->Begin();
		}
		else
		{
			RespawnAtCheckPoint();
		}
	}
	
}

void PlayerController::OnCollisionStay2D(const GameObject& other)
{
	MonoBehavior::OnCollisionStay2D(other);
}

void PlayerController::OnCollisionStay2D(
	const GameObject& other,
	const CollisionManifold& manifold)
{
	// 針との接触が続いている間も、死亡判定を行う
	if (other.GetTag() == ObjectTag::SPIKE)
	{
		OnCollisionEnter2D(other);
		return;
	}

	if (other.GetTag() != ObjectTag::GROUND &&
		other.GetTag() != ObjectTag::ONE_WAY_PLATFORM)
	{
		return;
	}

	// 触れている間は毎フレーム試す。
	// Enter の 1 回だけだと、その瞬間の法線次第で永久に壊せなくなる
	if (TryBreakWall(other))
	{
		return;
	}

	DirectX::XMFLOAT2 normal =
	{
		-manifold.normal.x,
		-manifold.normal.y
	};



	groundContacts[&other] = normal;
	collisionNormal = normal;
	isTouchingGround = !groundContacts.empty();
	//接触中の地形で一つでも床があれば接地扱い
	isGrounded = std::any_of(
		groundContacts.begin(),
		groundContacts.end(),
		[this](const auto& contact)
		{
			return contact.second.y > 0.5f &&
				IsFloorContact(*contact.first);
		});

	if (isGrounded)
	{
		isDiving = false;
	}
}
void PlayerController::OnCollisionExit2D(const GameObject& other)
{
	if (other.GetTag() == ObjectTag::GROUND ||
		other.GetTag() == ObjectTag::ONE_WAY_PLATFORM)
	{
		const bool wasGrounded = isGrounded;

		groundContacts.erase(&other);

		isTouchingGround = !groundContacts.empty();

		// まだ足場に接触しているか調べる
		bool hasFloorContact = false;

		for (const auto& contact : groundContacts)
		{
			if (contact.second.y > 0.5f &&
				IsFloorContact(*contact.first))
			{
				hasFloorContact = true;
				break;
			}
		}

		isGrounded = hasFloorContact;

		if (isTouchingGround)
		{
			collisionNormal = groundContacts.begin()->second;
		}
		else
		{
			collisionNormal = { 0.f, 0.f };
		}

	}
}




void PlayerController::Respawn()
{
	owner->GetTransform()->SetPosition(lastCheckpointPosition);

	if (rb != nullptr)
	{
		rb->SetVelocity({ 0.f, 0.f });
		rb->SetAngularVel(0.f);
		rb->Wake();
	}
	isGrounded = false;
	isDead = false;
	auto* playerCollider = owner->GetComponent<BoxCollider2D>();
	if (playerCollider != nullptr)
	{
		auto aabb = playerCollider->GetWorldAABB();

		previousPlayerBottom = aabb.min.y;
		previousPlayerTop = aabb.max.y;
		previousPlayerLeft = aabb.min.x;
		previousPlayerRight = aabb.max.x;
	}
}

void PlayerController::WarpToPosition(const DirectX::XMFLOAT3& position)
{
	//スライド中なら、当たり判定を通常状態に戻す
	if (isSliding)
	{
		EndSlide();
	}

	owner->GetTransform()->SetPosition(position);

	if (rb != nullptr)
	{
		rb->SetGravity(normalGravity);
		rb->SetVelocity({ 0.0f,0.0f });
		rb->SetAngularVel(0.0f);
		rb->Wake();
	}

	//ワープ前の接触・特殊移動状態を解除する
	// ワープ前の接触・特殊移動状態を解除する。
	groundContacts.clear();
	isGrounded = false;
	isTouchingGround = false;
	isDashing = false;
	dashDirection = 0.0f;
	isDiving = false;
	isWallTopTransitioning = false;
	hasWallTop = false;
	isCeilingKnockback = false;
	ceilingHangTimer = 0.0f;
	wasTouchingCeiling = false;
	hasPreviousSurfaceNormal = false;
	movementMode = MovementMode::Normal;

	//カメラを移動先へ即合わせる
	if (auto* cameraController = owner->GetComponent<CameraController>())
	{
		cameraController->SnapToTarget();
	}

	//前フレームの当たり判定位置もワープ先に更新する
	if (auto* playerCollider = owner->GetComponent<BoxCollider2D>())
	{
		const AABB aabb = playerCollider->GetWorldAABB();

		previousPlayerBottom = aabb.min.y;
		previousPlayerTop = aabb.max.y;
		previousPlayerLeft = aabb.min.x;
		previousPlayerRight = aabb.max.x;
	}
}

//チェックポイントや加速装置に触れたとき
void PlayerController::RecoverStamina()
{
	if (stamina != nullptr)
	{
		stamina->Recover(stamina->GetMaxStamina());
	}
}

//スタミナ残量を、最大値に対しての割合で
float PlayerController::GetStaminaRatio() const
{
	if (stamina == nullptr)
	{
		return 0.0f;
	}

	return stamina->GetRatio();
}

//最小発動量を下回っていないかどうか
bool PlayerController::CanStartStaminaAction() const
{
	return stamina != nullptr && stamina->CanStartAction();
}

bool PlayerController::TryActivateAccelerationDevice(const GameObject* device)
{
	//ダッシュ中でないなら何も起こらない
	// スタミナが無い（見た目２）ときも加速はする。回復の RecoverStamina は nullptr でも安全
	if (!isDashing || IsDead() || device == nullptr || speedBoost == nullptr)
	{
		return false;
	}

	//同じ奪取中なら何も起こさない
	if (!usedAccelerationDevice.insert(device->GetInstanceId()).second)
	{
		return false;
	}

	//既存の加速処理でスタックを増やす
	speedBoost->AddStack();

	//加速と同時に一度だけスタミナ回復
	RecoverStamina();

	return true;
}