#pragma once
#include <unordered_map>
#include <vector>
#include <unordered_set>
#include <cstdint>
#include "Collider2D.h"   // AABB をそのまま持つため
#include "MonoBehavior.h"
#include "SpeedBoostComponent.h"

class Rigidbody2DComponent;
class AnimatorComponent;
class PlayerAudioComponent;
class BoxCollider2D;
class StaminaComponent;

// サンプル用の基本的なプレイヤー操作
// WASDで上下左右に移動し、敵に触れるとHPが減る
class PlayerController : public MonoBehavior
{
public:
	~PlayerController() override = default;

	void Awake() override;
	void Update(float deltaTime) override;

	void OnCollisionEnter2D(const GameObject& other) override;

	void OnCollisionEnter2D(
		const GameObject& other,
		const CollisionManifold& manifold) override;

	void OnCollisionStay2D(
		const GameObject& other,
		const CollisionManifold& manifold) override;

	//チェックポイント
	void SetCheckpoint(const DirectX::XMFLOAT3& position, GameObject* checkpoint);
	DirectX::XMFLOAT3 GetCheckpointPosition() const
	{
		return lastCheckpointPosition;
	}
	//復帰処理
	void RespawnAtCheckPoint();

	// 外から死なせる。重力で落ちてきたブロックにはさまれたときなど（GravityBodyComponent）。
	// 針と同じく、クリア演出の間は死なない
	void Kill();

	// 残像などから参照する
	bool IsDashing() const { return isDashing; }
	bool IsFacingRight() const { return isFacingRight; }

	bool IsGrounded() const { return isGrounded; }
	float GetDashDirection() const { return dashDirection; }
	float GetInputX() const { return inputX; }
	float GetWallKickLockTimer() const { return wallKickLockTimer; }

	float GetHP() const { return hp; }
	float GetMaxHP() const { return maxHP; }
	bool IsDead() const { return isDead || hp <= 0.f; }

	float moveSpeed = 300.f;
	float maxHP = 100.f;
	float invulnerabilityDuration = 1.f;

	float dashSpeedMultiplier=1.5f; //ダッシュの倍率

	// ダッシュが最高速になるまでの時間。
	// 0 にすると今までどおり、押した瞬間から最高速になる
	float dashRampTime = 0.35f;

	// 今のダッシュ倍率（だんだん上がる）
	float GetDashMultiplier() const;

	// 今の加速段階（残像の濃さなどに使う）
	int GetBoostStack() const;

	// ダッシュの切り返しで、慣性で滑っている最中か（ドリフト）。残像の色を変えるのに使う（AfterImageComponent）
	bool IsDrifting() const
	{
		return isDashing && wasTurningOnGround;
	}

	// 仕様書 第7章：壁のぼりの速さ（ダッシュ速度にさらに掛ける倍率）
	float wallClimbSpeedMultiplier = 1.0f;

	// 仕様書 第6章：スタミナの消費量
	float dashStaminaPerSecond = 22.f;  // ダッシュ中（毎秒）
	float jumpStaminaPerSecond = 30.f;  // ダッシュ中ジャンプ（押している間・毎秒）
	float slideStaminaCost = 25.f;      // スライディング1回

	// 仕様書 第9章：スライディング中の高さ（通常の高さに対する比率）
	float slideHeightRatio = 0.5f;

	// しゃがみ中の歩く速さ（通常比）。
	// 当たり判定の高さはスライディングと同じ slideHeightRatio を使う
	float crouchSpeedMultiplier = 0.4f;

	// 見た目２（ダンゴムシ）：ダッシュ中と空中では丸まる。そのときの当たり判定。
	// 単位は普段のコライダーと同じ「スケールに対する比率」。編集モードから調整する。
	// 初期値は丸まった絵（直径 20 ドット、64 ドットのコマ）に合わせた：
	//   半径 0.15 ≒ 19 / 64 / 2（絵のふちより少し内側）
	//   中心 -0.234 = 足元の行（57 行目）-(57 - 32) / 64 から半径 10 / 64 だけ上
	DirectX::XMFLOAT2 rollColliderHalfExtents = { 0.15f, 0.15f };
	DirectX::XMFLOAT2 rollColliderOffset = { 0.f, -0.234f };

	// この高さ（ワールド座標の y）より体が全部下へ落ちたら、開始位置へ戻す。
	// 編集モードで赤い線として見え、つかんで上下に動かせる。シーンの JSON（見た目ごと）に保存。
	// 初期値 -1620 は、StageBackground8（中心 y -1080、高さ 1080）の下端
	static constexpr float defaultFallLimitY = -1620.f;
	static inline float fallLimitY = defaultFallLimitY;

	// 最初からダッシュを使えるか（編集モードの設定。シーンの JSON に保存）。
	// false なら、ダッシュのオーブ（DashOrbComponent）を取るまでダッシュできない。
	// 初期値 true は、この設定を入れる前の動き（いつでもダッシュできる）と同じにするため
	static inline bool dashUnlockedAtStart = true;

	// ダッシュのオーブを取ったときに呼ぶ。死んで戻っても取ったままにする
	void UnlockDash() { hasDashOrb = true; }
	bool HasDash() const { return dashUnlockedAtStart || hasDashOrb; }

	bool IsRolled() const
	{
		return isRolled;
	}

	// ばねで上へ跳ね上げる。height はその高さ（px）まで上がるように初速を決める。
	// spring は踏んだばね。地上に降りずに同じばねをもう一度踏んだら、ダッシュを解除するのに使う
	void BounceFromSpring(float height, const GameObject* spring);

	// 横向きのばねで弾き飛ばす。directionX は ±1、speed は横の速さ（px/秒）
	void LaunchFromSideSpring(float directionX, float speed);

	// 横向きのばねで弾かれてから、横の入力を受け付けない時間（秒）。
	// これが無いと次のフレームで移動の処理が横の速度を入力で上書きし、弾いた勢いが消える
	static constexpr float sideSpringLockDuration = 0.3f;

	// ゴールに触れたときに呼ぶ（GoalComponent）。
	// クリア演出の間は操作を止め、終わったら暗転して startId のスタート地点へ飛ぶ
	void BeginGoalClear(int startId);

	bool IsGoalClearing() const
	{
		return goalClearTimer > 0.f;
	}

	// ゴールに触れてから暗転を始めるまでの時間（秒）。
	// 「CLEAR!」を読んで、クリアした実感を味わえるくらいの長さ
	static constexpr float goalClearDuration = 1.6f;
	// クリア演出をキーで飛ばせるようになるまでの時間（秒）。
	// 0.3 秒（閃光の長さ）では早く押したときに飛ばないと感じたので、ほんの一瞬だけにした
	static constexpr float goalSkipLockTime = 0.1f;

	// 立っているときの当たり判定の形。
	// 丸まり・スライディング・しゃがみの間はコライダーが一時的に別の形なので、
	// 保存するときはこちらを使う（でないと縮んだ形が保存されてしまう）。
	// 一時的な形でなければ false を返す
	bool GetStandColliderShape(
		DirectX::XMFLOAT2& outHalfExtents,
		DirectX::XMFLOAT2& outOffset) const
	{
		if (!isRolled && !isSliding && !isCrouching)
		{
			return false;
		}

		outHalfExtents = normalColliderHalfExtents;
		outOffset = normalColliderOffset;
		return true;
	}

	// 仕様書 第8章：壁キック（毎回同じ向き・強さで飛ぶ）
	float wallKickSpeedX = 480.f;        // 壁と反対側へ飛ぶ速さ
	float wallKickSpeedY = 780.f;        // 上へ飛ぶ速さ
	float wallKickStaminaCost = 9.f;     // 1回の消費
	float wallKickLockDuration = 0.12f;  // 蹴った直後に壁をつかみ直さない時間

	//横方向の慣性
	float horizontalInertia = 0.f;

	// 体の上にこれだけの余裕が無い隙間には、立ったまま入らない。
	//
	// コライダーの高さは 1 マス（64px）ちょうどなので、
	// 1 マスの隙間は余裕ゼロで入ることになる。
	// 入れてしまうと床と天井に交互に押し返されて震えるので、
	// 壁と同じように手前で止める。通りたいならスライディングを使う
	float tightGapClearance = 6.f;

	// 隙間の手前で止めたあと、この間は同じ向きへ進めない。
	// 毎フレーム判定が入れ替わって震えるのを防ぐ
	float tightGapBlockHold = 0.12f;

	// 地上でダッシュの向きを変えたときだけ使う慣性。
	// 0 なら今まで通り、入力した瞬間に向きが変わる
	float dashTurnInertia = 0.18f;

	// 切り返しでドリフトのように滑るときの減速率（px/秒²）。切り返す前の速さから 0 まで、この割合で落とす。
	// 慣性（dashTurnInertia）の減り方は逆向きの全速へ近づけるので、切り返した瞬間が一番強く減速し
	// 「止まる」感じになっていた。滑ってから止まる手ざわりにするためにこちらを足した。
	// 900 は、ダッシュの速さ（690px/秒）から 0.77 秒・4 マスほど滑って止まる値。
	// 0 なら今まで通り dashTurnInertia で減速する
	float dashDriftDeceleration = 900.f;

	// ドリフトの減り方にイージングをかけるか。かけないときは一定の割合で減速する。
	// かけるときも、止まるまでの時間は減速率から決まる時間（速さ ÷ 減速率）のまま、途中の減り方だけ変える
	bool dashDriftEasing = false;

	// イージングの形。0：イーズイン（最初はあまり減らず、最後に強く止まる）
	//                 1：イーズアウト（最初に強く減って、最後はゆっくり止まる）
	//                 2：イーズインアウト（最初と最後がゆっくり）
	int dashDriftEaseType = 0;

	// 空中ではダッシュの向きを変えられないようにするか（仕様書 第5章）。
	// 編集モードのチェックで切り替えて、どちらが遊びやすいか試せるようにしている。
	// 初期値 true は、この設定を入れる前の動き（向きを変えられるのは地上だけ）と同じにするため
	bool dashTurnOnlyOnGround = true;

	// 一度ダッシュしたら、ゴールするか復帰する（スタートからやり直す）まで解除できないようにするか。
	// 試しに遊んで比べるための設定で、編集モードのチェックで切り替える。
	// 初期値 false は、この設定を入れる前の動き（離せば解除・スタミナ切れで解除など）と同じにするため
	bool dashCannotEnd = false;

	void OnCollisionStay2D(const GameObject& other) override;
	void OnCollisionExit2D(const GameObject& other) override;

	// ジャンプ設定
	//
	// 【タイル基準の設計ルール】1 マス = 64px
	//   登れる段差      : 2 マスまで。3 マス以上は壁のぼり・壁キックが必要
	//   歩きジャンプ  : 2 マスの穴まで。崖際で踏み切れば 3 マスも越える
	//   ダッシュジャンプ: 4 マスの穴まで。5 マスは越えられない
	//   滞空時間        : 約 0.6 秒（上昇 0.35 秒 + 落下 0.26 秒）
	//
	// 歩きジャンプの到達距離は 300px/秒 × 0.612 秒 = 184px（3 マス = 192px に 8px 届かない）。
	// ただし踏み切りをコヨーテタイム（0.08 秒）まで遅らせると 24px 先へ進めるため、
	// 208px まで届き 3 マスも越えられる。これはバグでなく、崖際踏み切りの
	// テクニックとして認めた仕様。通れない穴として使うなら 4 マス以上を置く。
	// （ダッシュは 450px/秒 × 0.612 = 276px。コヨーテ込み 312px でも 5 マス = 320px は無理）
float maxJumpHeight = 160.f;    // 最大ジャンプ高度（2.5 マス）

// 最小ジャンプ高度。キーを一瞬で離しても、これだけは上がる
float minJumpHeight = 40.f;

// 上昇中の重力倍率。小さいほど上がり際がふわっとする
float riseGravityMultiplier = 1.f;

// 頂点付近の重力倍率。小さいほど頂点で浮く時間が伸びる
float apexGravityMultiplier = 1.f;

// これより縦の速さが小さい間を「頂点付近」とみなす
float apexThreshold = 120.f;

// ジャンプの先行入力。着地する少し前に押しても受け付ける時間
float jumpBufferTime = 0.1f;

// 重力。編集モードから直接決める
// 2600 で jumpPower は約 912、頂点まで約 0.35 秒
float normalGravity = 2600.f;

// 落ちている間だけ重力に掛ける倍率（1 で上昇と同じ）
float fallGravityMultiplier = 1.8f;

// 落下速度の上限。高い所から落ちても床をすり抜けないようにする
// 1200 なら 60fps で 1 フレーム 20px。1 マス（64px）より十分小さい
float maxFallSpeed = 1200.f;

// ダッシュジャンプの調整。
// ダッシュ中にジャンプすると、横速度 × 滞空時間の分だけ
// そのまま飛んでしまうので、高さ・横速度・重力を別々に抑えられるようにする
//
// ジャンプの初速にかける倍率
float dashJumpHeightMultiplier = 1.f;

// ダッシュ中、空中での横速度にかける倍率
float dashJumpAirSpeedMultiplier = 0.8f;

// ダッシュ中、空中での重力にかける倍率
float dashJumpGravityMultiplier = 1.5f;

// ダッシュ中の段差乗り越え。
//
// 1 マス（64px）までの段差は、ジャンプしなくても自動で乗り越える。
// 足元の角の補正とは別物で、あちらは半マスまでの「引っかかり取り」。
// こちらは仕様としての移動手段なので、高さを分けてある
float dashStepUpHeight = 68.f;

// 乗り越えるときに体を持ち上げる速さ。
// 一瞬で瞬間移動させると飛んで見えるので、数フレームかけて上げる
float dashStepUpSpeed = 900.f;

// 足元の角の補正（Celeste: DashCornerCorrection = 4）。
// Celeste は 1 マス 8px で 4px なので、半マス。
// こちらは 1 マス 64px なので同じ比率は 32px
float ledgeAssistHeight = 32.f;

// Celeste の Speed.Y == 0 にあたる幅。
// 縦にこれより速く動いている間は、足元の補正をしない
float ledgeAssistMaxVerticalSpeed = 150.f;

// 頭上の角の補正（Celeste: UpwardCornerCorrection = 4）。
// 同じく 4px × 8 = 32px
float cornerCorrectionWidth = 32.f;

// 飛び出してからこの間に天井へ当たっても、長押しの伸びを残す
//（Celeste: CeilingVarJumpGrace = 0.05）
float ceilingVarJumpGrace = 0.05f;

// スクワッシュ＆ストレッチ（Celeste の Sprite.Scale）。
// 見た目だけが伸び縮みし、当たり判定の大きさは変わらない
//
// ジャンプした瞬間の伸び（Celeste: new Vector2(.6f, 1.4f)）
float jumpStretchX = 0.6f;
float jumpStretchY = 1.4f;

// 着地した瞬間の潰れ（Celeste: Lerp(1, 1.6f) / Lerp(1, .4f)）
float landSquashX = 1.6f;
float landSquashY = 0.4f;

// この落下速度で潰れが最大になる（Celeste: FastMaxFall）
float landSquashMaxSpeed = 1400.f;

// 1 に戻る速さ（Celeste: Calc.Approach(..., 1.75f * dt)）
float squashRecoverSpeed = 1.75f;

float jumpToApexTime = 0.625f;  // 重力と高さから決まる、最高地点までの時間

float jumpPower = 500.f;        // 重力と高さから決まるジャンプ速度

void UpdateJumpSettings();
	// プレイヤーをゲーム開始位置へ戻す。
	void RespawnAtInitialPosition();

	// 通常ジャンプで天井にぶつかった後の滞空時間
	float ceilingHangTimer = 0.f;

	// 天井にぶつかってから落下を始めるまでの時間
	float ceilingHangDuration = 0.05f;

	//加速の残り時間表示
	float GetBoostRemainingTime() const
	{
		return speedBoost != nullptr
			? speedBoost->GetRemainingTime()
			: 0.0f;
	}

	float GetBoostRemainingRatio() const
	{
		return speedBoost != nullptr
			? speedBoost -> GetRemainingRatio()
			:0.0f;
	}

	//スタミナ残量の割合取得
	float GetStaminaRatio() const;

	//最小発動量以上のスタミナがあるかどうか
	bool CanStartStaminaAction() const;

	//試用のスタミナ関連の関数など（不都合ならけして）
	void RecoverStamina();
	bool TryActivateAccelerationDevice(const GameObject* device);

private:

	enum class MovementMode
	{
		Normal, // 通常移動
		Loop    // ループ移動
	};

	MovementMode movementMode = MovementMode::Normal;
	void HandleLoopMovement(float deltaTime);

	void HandleInput();
	void HandleMovement(float deltaTime);
	void HandleAnimation();
	void HandleJump(float deltaTime);      // ジャンプ処理
	void Respawn();
	void HandleDash();
	// force：解除できない設定（dashCannotEnd）でも解除する。ゴールしたときに使う
	void EndDash(bool force = false);
	void UpdateStamina(float deltaTime);

	// ダッシュの速度を少しずつ上げる
	void UpdateDashRamp(float deltaTime);

	// 落ちている間だけ重力を強くする
	void ApplyFallGravity();

	// 立ち上がれる高さが頭上にあるか（スライディングの延長に使う）
	bool HasHeadroomToStand() const;

	// 記憶している壁が、まだ本当に横にあるか調べる
	bool IsWallStillBeside() const;

	// 死んだ瞬間の処理。爆発させて、そのまま暗転に入る
	void UpdateDeathState();

	// 死んだ場所で弾ける破片
	void SpawnDeathExplosion() const;

	// ダッシュの切り返し（慣性で滑っている間）に、足もとから砂ぼこりを 1 つ出す
	void SpawnTurnDust();

	// ダッシュ中・ドリフト中の体の色（UpdateDashTint）。xyz が寄せる色、w が強さ
	void UpdateDashTint(float deltaTime);
	DirectX::XMFLOAT4 dashTint = { 0.f, 0.f, 0.f, 0.f };

	// 前のフレームで切り返し中だったか。切り返しに入った瞬間に音を鳴らすのに使う
	bool wasTurningOnGround = false;

	// ドリフトを始めたときの横の速さと、始めてからの時間
	float driftStartSpeed = 0.f;
	float driftTimer = 0.f;

	// ドリフト中の横の速さ（減速率・イージングから決める）
	float GetDriftSpeed() const;

	// 前のフレームに HandleNormalMovement が決めた横速度。
	// 物理が段差の角で横速度を 0 に潰すことがあるので、rb の速度ではなく、こちらで「進んでいた向き」を見る
	// （TryLedgeAssist・FindStepUpLift が、切り返しで滑っている最中に逆へ持ち上げないようにするため）
	float lastMoveVelocityX = 0.f;

	// 前のフレームの HandleNormalMovement で接地していたか（着地したフレームを見分ける）
	bool wasGroundedForMove = false;

	// 次の砂ぼこりまでの時間と、出した数（飛ばし方を 1 つずつ変える種）
	float turnDustTimer = 0.f;
	int turnDustCount = 0;

	// 暗転の円の中心を、今のプレイヤーの画面位置に合わせる
	void UpdateTransitionCenter() const;

	// ダッシュ中の段差乗り越え
	void TryDashStepUp(float deltaTime);

	// 進む先に乗り越えられる段差があるか。
	// あれば必要な持ち上げ量を返す（無ければ 0）
	float FindStepUpLift(float deltaTime, float& outDirection) const;

	// 段差の探索を 1 フレームに 1 回だけ行い、結果を取っておく。
	//
	// この探索は IsAreaFree を 30 回以上呼ぶ。
	// 壁への衝突判定と持ち上げ処理の両方から毎フレーム呼ぶと、
	// それだけでフレーム時間が倍以上に跳ねる
	void UpdateStepUpQuery(float deltaTime);

	// 今まさに段差を乗り越えられる状態か
	bool CanStepUpNow() const { return cachedStepUpLift > 0.f; }

	// 周りの地形の矩形を集め直す。
	//
	// IsAreaFree はフレームあたり 100 回以上呼ばれる。
	// そのたびにシーン全体（800 個超）を走査して
	// GetComponent を引いていると、壁ぎわでだけ描画が重くなる
	void RefreshSolidBoxes();

	// 接触した相手の位置から、本当に床か天井かを確かめる。
	// タイルの角では、横の壁なのに上下向きの法線が出ることがあるため
	// ダッシュで壊せる壁なら壊す。壊したら true
	bool TryBreakWall(const GameObject& other);

	bool IsFloorContact(const GameObject& other) const;
	bool IsCeilingContact(const GameObject& other) const;

	// 落下速度を maxFallSpeed で止める
	void ClampFallSpeed();

	// 指定した長方形に地形が無いか調べる
	bool IsAreaFree(
		float left,
		float right,
		float bottom,
		float top) const;

	// 段差の補助。小さい段差に当たったら持ち上げて進む
	void TryLedgeAssist(float deltaTime);

	// 天井の角の補助。角に少し当たっただけなら横へよける
	void TryCornerCorrection(float deltaTime);

	// スクワッシュ＆ストレッチを更新し、1 へ戻す
	void UpdateSquashAndStretch(float deltaTime);

	// ジャンプや壁キックの瞬間に縦へ伸ばす
	void ApplyJumpStretch();

	// 仕様書 第8章：壁のぼり中のジャンプ
	void DoWallKick(const DirectX::XMFLOAT2& wallNormal);

	// スライド
	void HandleSlideInput();

	// 通常状態で下を押している間のしゃがみ
	void UpdateCrouch();

	// 下（S / ↓ / パッドの下）を押している間は、すり抜け床をすり抜ける
	void HandleDropThrough(float deltaTime);

	// 下を押してすり抜けている最中か（離した瞬間を知るため）
	bool isHoldingDropThrough = false;

	// 見た目２：ダッシュ中と空中で丸まり、当たり判定を丸まりの形にする
	void UpdateRoll(float deltaTime);

	// 見た目２のアニメの選び方（HandleAnimation から呼ぶ）。
	// キツネと同じ分岐に足していくと、どの状態でどの絵が出るか追えなくなったので分けた
	void HandleAnimationLook2(float velocityX);

	// 丸まりかけ・開きかけの絵を流している残り時間。
	// 長さは PrefabRegistry.cpp の Curl（2 コマ / 20fps）・Uncurl（3 コマ / 20fps）と同じ
	static constexpr float curlDuration = 0.10f;
	static constexpr float uncurlDuration = 0.15f;
	float curlTimer = 0.f;
	float uncurlTimer = 0.f;

	// 丸まりを解いて立てるだけの空きがあるか（横にも広がるので頭上だけでは足りない）
	// 空いていれば、立つために横へずらす量（px）を shiftX に入れる
	bool HasRoomToUnroll(float& shiftX) const;

	bool isRolled = false;

	// ゴールのクリア演出の残り時間と、終わったら飛ぶスタート地点の番号
	float goalClearTimer = 0.f;

	// 最後に跳ねたばね。地上に降りたら忘れる（BounceFromSpring）
	std::uint64_t lastBouncedSpringId = 0;
	int goalTargetStartId = 0;

	// クリア演出が終わったときに、行き先を復帰地点にして暗転を始める
	void FinishGoalClear();
	void HandleSlideMovement(float deltaTime);
	void EndSlide();

	void HandleNormalMovement(float deltaTime);

	void HandleDive();

	bool isDiving = false;

	bool isDashing = false;//ダッシュ中か調べる

	// スライド中か
	bool isSliding = false;

	// スライディング発動時にスタミナが足りなかったか（滑り切ったらダッシュ解除）
	bool slideStaminaWasShort = false;

	// ジャンプキーを押し続けているか（高さ可変ジャンプ用）
	bool isCrouching = false;

	// ダッシュのオーブを取ったか。シーンを作り直すと（プレイを始め直すと）取っていない状態に戻る
	bool hasDashOrb = false;

	// すり抜けの残り時間。0 になったら床の無視をやめる。
	// 0.3 秒は、止まった状態から落ち始めて足が床の上面を抜けるのに十分な長さ。
	// 抜けた後は PhysicsSystem の「足元が上面より下の床は無視」が引き継ぐ
	float dropThroughTimer = 0.f;
	static constexpr float dropThroughDuration = 0.3f;

	// このフレームにダッシュボタンが押されたか
	bool dashTriggeredThisFrame = false;

	// ダッシュは Shift か、マウスの左クリック（Z はやめた）。
	// Mouse には「押した瞬間」が無いので、前のフレームの状態と比べて出す
	bool IsMouseDashHeld() const;
	bool wasMouseDashHeld = false;
	// クリア演出の早送り用。前のフレームでマウスボタンを押していたか
	bool wasGoalSkipMouseHeld = false;
	// 待ちの間に押された早送りを覚えておく
	bool isGoalSkipRequested = false;

	bool isJumpHeld = false;

	// ジャンプしてからの時間（Celeste の varJumpTimer にあたる）
	float jumpHoldTimer = 0.f;

	// ジャンプボタンを今押しているか。
	//（Celeste の Input.Jump.Check。頂点で重力を軽くする判定に使う）
	bool isJumpButtonHeld = false;

	// 今の伸縮具合。{1,1} で等倍
	DirectX::XMFLOAT2 squashScale = { 1.f, 1.f };

	// 着地を見つけるための前フレームの接地状態と、空中での縦速度
	bool wasGroundedForSquash = false;
	float lastAirVerticalSpeed = 0.f;

	// 空中にいる間の横速度。着地したフレームは物理が横速度を潰すので、切り返しの慣性はこちらを見る
	float lastAirHorizontalSpeed = 0.f;

	// 先行入力の残り時間
	float jumpBufferTimer = 0.f;

	// 壁キック直後に同じ壁をつかみ直さないための時間
	float wallKickLockTimer = 0.f;

	// 壁に押し付けているときの、壁へ向かう速さの上限。
	// 大きいとめり込んで、タイルの境目で引っかかる
	float wallPushSpeed = 30.f;

	// 仕様書 第5章：地上でダッシュ中に壁へぶつかったときの押し戻し
public:
	float wallHitKnockbackSpeed = 260.f;

	// そのときに少しだけ上へも跡ね上げる速さ
	float wallHitKnockbackUpSpeed = 260.f;

	// その間は横入力を受け付けない時間
	float wallHitLockDuration = 0.15f;
private:
	float wallHitLockTimer = 0.f;

	// 壁に触れたことをおぼえておく時間と、そのときの法線
	// 近くの地形の矩形。1 フレームに 1 回だけ作り直す
	std::vector<AABB> solidBoxes;

	// その場で見つけた段差（0 なら乗り越えられない）
	float cachedStepUpLift = 0.f;
	float cachedStepUpDirection = 0.f;

	// 狭い隙間を止めている間のタイマーと向き
	float tightGapBlockTimer = 0.f;
	float tightGapBlockDirection = 0.f;

	// 段差乗り越えの残り高さと向き
	float stepUpRemaining = 0.f;
	float stepUpDirection = 0.f;

	float wallMemoryTimer = 0.f;
	float wallMemoryNormalX = 0.f;
	float wallMemoryDuration = 0.15f;

	// 壁のぼり中に壁へ押しつける速さ（接触を切らさないため）
	float wallStickSpeed = 60.f;

	// 直前のフレームで壁のぼりをしていたか。
	// 空中でもダッシュキーを離した瞬間に解除してよいかの判断に使う
	bool wasWallClimbing = false;

	// 壁のぼり中に天井へぶつかった：滞空が終わったらダッシュを解除する
	bool endDashAfterCeilingHang = false;

	// スライドの残り時間
	float slideTimer = 0.f;

	// スライド継続時間
	float slideDuration = 0.35f;

	// スライド速度
	float slideSpeedMultiplier = 1.f;

	// スライドする方向
	float slideDirection = 1.f;

	// 通常時の当たり判定を保存
	DirectX::XMFLOAT2 normalColliderHalfExtents = {};
	DirectX::XMFLOAT2 normalColliderOffset = {};


	BoxCollider2D* playerCollider = nullptr;

	float dashDirection = 1.f;

	// ダッシュを始めてからの時間。速度を上げていくのに使う
	float dashRampTimer = 0.f;

	bool isGrounded = false;

	// 入力がないときも最後に向いていた方向を保つ。
	bool isFacingRight = true;

	// コヨーテタイム
	float coyoteTime = 0.08f;
	float coyoteTimer = 0.f;



	

	// トゲに触れて死亡しているか
	bool isDead = false;

	// 爆発と暗転を 1 回だけ走らせるための前フレームの状態
	bool wasDeadLastFrame = false;

	// プレイヤーの足元のY座標
	float previousPlayerBottom = 0.f;
	float previousPlayerTop = 0.f;
	float previousPlayerLeft = 0.f;
	float previousPlayerRight = 0.f;

	DirectX::XMFLOAT3 lastCheckpointPosition = {};
	// 最後に触れたチェックポイントのオブジェクト。
	GameObject* lastCheckpointObject = nullptr;

	// ゲーム開始時のプレイヤー位置。
	DirectX::XMFLOAT3 initialPosition = {};

	DirectX::XMFLOAT2 SelectSurfaceNormal() const;

	Rigidbody2DComponent* rb = nullptr;
	AnimatorComponent* anim = nullptr;
	PlayerAudioComponent* playerAudio = nullptr;


	float inputX = 0.f;
	float inputY = 0.f;

	float hp = 100.f;
	float invulnerabilityTimer = 0.f;

	float playTimer = 0.f;

	DirectX::XMFLOAT2 collisionNormal = { 0.f, 0.f };

	// 前フレームで移動していた地形面
	DirectX::XMFLOAT2 previousSurfaceNormal = { 0.f, 0.f };
	bool hasPreviousSurfaceNormal = false;

	std::unordered_map<const GameObject*, DirectX::XMFLOAT2> groundContacts;

	bool isTouchingGround = false;

	bool wasTouchingCeiling = false;
	// 天井にぶつかった後、地面に着地するまで操作を禁止する
	bool isCeilingKnockback = false;

	// 壁の上端から上側の足場へ移動中か
	bool isWallTopTransitioning = false;
	// 壁の上端位置を記憶する
	float wallTopY = 0.f;
	// 壁の上端を越えるときの移動方向
	float wallTopDirection = 0.f;
	bool hasWallTop = false;
	SpeedBoostComponent* speedBoost = nullptr;

	void WarpToPosition(const DirectX::XMFLOAT3& position);

	//スタミナ用
	StaminaComponent* stamina = nullptr;

	//現在のダッシュ中に使った加速装置を記録
	std::unordered_set<std::uint64_t> usedAccelerationDevice;


public:
	// 編集モードから調整するための参照
	float& SlideDurationRef() { return slideDuration; }
	float& SlideSpeedMultiplierRef() { return slideSpeedMultiplier; }
	float& CoyoteTimeRef() { return coyoteTime; }

	// 保存するときに読むためのもの
	float GetSlideDuration() const { return slideDuration; }
	float GetSlideSpeedMultiplier() const { return slideSpeedMultiplier; }
	float GetCoyoteTime() const { return coyoteTime; }
};
