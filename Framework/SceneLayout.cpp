#include <nlohmann/json.hpp>
#include <DirectXMath.h>
#include <fstream>
#include <cmath>
#include <algorithm>
#include <filesystem>
#include <vector>
#include <unordered_map>
#include <utility>

#include "SceneLayout.h"
#include "PrefabRegistry.h"
#include "Scene.h"
#include "PlayerController.h"
#include "StaminaComponent.h"
#include "CameraController.h"
#include "StageAreas.h"
#include "HudLayout.h"
#include "SpeedBoostComponent.h"
#include "Rigidbody2DComponent.h"
#include "WarpComponent.h"
#include "GoalComponent.h"
#include "StartPointComponent.h"
#include "FallingFloorComponent.h"
#include "SpringComponent.h"
#include "SpikeTrapComponent.h"
#include "LookSettings.h"
#include "TutorialSignComponent.h"
#include "AreaStreamingSystem.h"
#include "AutoTileComponent.h"
#include"CheckpointComponent.h"
#include "KeyComponent.h"
#include "StageReset.h"
#include "TerrainStream.h"

namespace
{
	constexpr int LAYOUT_VERSION = 1;
	constexpr auto SCENE_DIR = "../../assets/scenes/";

	// 小数点以下 3 桁に丸めて保存する（0.1f が 0.10000000149011612 にならないように。Git の差分も読みやすくなる
	double Round3(float v)
	{
		return std::round(static_cast<double>(v) * 1000.0) / 1000.0;
	}

	nlohmann::ordered_json Float3ToJson(const DirectX::XMFLOAT3& v)
	{
		return nlohmann::ordered_json::array({ Round3(v.x), Round3(v.y), Round3(v.z) });
	}

	nlohmann::ordered_json Float2ToJson(const DirectX::XMFLOAT2& v)
	{
		return nlohmann::ordered_json::array({ Round3(v.x), Round3(v.y) });
	}

	bool JsonToFloat2(const nlohmann::ordered_json& json, DirectX::XMFLOAT2& out)
	{
		if (!json.is_array() || json.size() != 2 || !json[0].is_number() || !json[1].is_number())
		{
			return false;
		}

		out = { json[0].get<float>(), json[1].get<float>() };
		return true;
	}

	bool JsonToFloat3(const nlohmann::ordered_json& json, DirectX::XMFLOAT3& out)
	{
		if (!json.is_array() || json.size() != 3)
		{
			return false;
		}

		for (const nlohmann::ordered_json element : json)
		{
			if (!element.is_number())
			{
				return false;
			}
		}

		out = { json[0].get<float>(), json[1].get<float>(), json[2].get<float>() };
		return true;
	}
}

namespace
{
	// 配置オブジェクト 1 つ分の JSON。ファイルへの保存と、編集モードの「戻る」の両方で使う。
	// 「戻る」は操作の前後でこれを比べて、何が変わったかを見つける（EditorUI の履歴）。
	// 名前・位置・回転・大きさのほかに書き出すものを足したら、HasObjectSettings にも足す
	nlohmann::ordered_json BuildObjectEntry(const GameObject& obj)
	{
		const TransformComponent* transform = obj.GetTransform();
		const DirectX::XMFLOAT3 rot = transform->GetRotation();

		nlohmann::ordered_json entry;
		entry["prefab"] = obj.GetPrefabName();
		entry["name"] = obj.GetName();
		entry["position"] = Float3ToJson(transform->GetPosition());


		// プレイヤーの設定を保存する
		if (const PlayerController* player =
			obj.GetComponent<PlayerController>())
		{
			nlohmann::ordered_json playerSettings;

			// 移動速度を保存
			playerSettings["moveSpeed"] = Round3(player->moveSpeed);

			// ジャンプ力を保存
			playerSettings["maxJumpHeight"] = Round3(player->maxJumpHeight);
			playerSettings["jumpToApexTime"] = Round3(player->jumpToApexTime);
			playerSettings["gravity"] = Round3(player->normalGravity);
			playerSettings["minJumpHeight"] = Round3(player->minJumpHeight);
			playerSettings["riseGravityMultiplier"] =
				Round3(player->riseGravityMultiplier);
			playerSettings["apexGravityMultiplier"] =
				Round3(player->apexGravityMultiplier);
			playerSettings["apexThreshold"] = Round3(player->apexThreshold);
			playerSettings["jumpBufferTime"] = Round3(player->jumpBufferTime);
			playerSettings["dashRampTime"] = Round3(player->dashRampTime);
			playerSettings["fallGravityMultiplier"] =
				Round3(player->fallGravityMultiplier);
			playerSettings["maxFallSpeed"] = Round3(player->maxFallSpeed);
			playerSettings["dashJumpHeightMultiplier"] =
				Round3(player->dashJumpHeightMultiplier);
			playerSettings["dashJumpAirSpeedMultiplier"] =
				Round3(player->dashJumpAirSpeedMultiplier);
			playerSettings["dashJumpGravityMultiplier"] =
				Round3(player->dashJumpGravityMultiplier);
			playerSettings["tightGapClearance"] =
				Round3(player->tightGapClearance);
			playerSettings["dashTurnInertia"] =
				Round3(player->dashTurnInertia);
			playerSettings["dashDriftDeceleration"] =
				Round3(player->dashDriftDeceleration);
			playerSettings["dashDriftEasing"] = player->dashDriftEasing;
			playerSettings["dashDriftEaseType"] = player->dashDriftEaseType;
			playerSettings["dashTurnOnlyOnGround"] = player->dashTurnOnlyOnGround;
			playerSettings["dashCannotEnd"] = player->dashCannotEnd;
			playerSettings["dashStepUpHeight"] =
				Round3(player->dashStepUpHeight);
			playerSettings["dashStepUpSpeed"] =
				Round3(player->dashStepUpSpeed);
			playerSettings["ledgeAssistHeight"] =
				Round3(player->ledgeAssistHeight);
			playerSettings["ledgeAssistMaxVerticalSpeed"] =
				Round3(player->ledgeAssistMaxVerticalSpeed);
			playerSettings["ceilingVarJumpGrace"] =
				Round3(player->ceilingVarJumpGrace);
			playerSettings["wallHitKnockbackSpeed"] =
				Round3(player->wallHitKnockbackSpeed);
			playerSettings["wallHitKnockbackUpSpeed"] =
				Round3(player->wallHitKnockbackUpSpeed);
			playerSettings["wallHitLockDuration"] =
				Round3(player->wallHitLockDuration);
			playerSettings["jumpStretchX"] = Round3(player->jumpStretchX);
			playerSettings["jumpStretchY"] = Round3(player->jumpStretchY);
			playerSettings["landSquashX"] = Round3(player->landSquashX);
			playerSettings["landSquashY"] = Round3(player->landSquashY);
			playerSettings["landSquashMaxSpeed"] =
				Round3(player->landSquashMaxSpeed);
			playerSettings["squashRecoverSpeed"] =
				Round3(player->squashRecoverSpeed);
			playerSettings["cornerCorrectionWidth"] =
				Round3(player->cornerCorrectionWidth);

			// 横慣性を保存
			playerSettings["horizontalInertia"] = Round3(player->horizontalInertia);

			// 編集モードで調整した値をすべて保存する
			playerSettings["dashSpeedMultiplier"] =
				Round3(player->dashSpeedMultiplier);
			playerSettings["wallClimbSpeedMultiplier"] =
				Round3(player->wallClimbSpeedMultiplier);

			playerSettings["slideDuration"] = Round3(player->GetSlideDuration());
			playerSettings["slideSpeedMultiplier"] =
				Round3(player->GetSlideSpeedMultiplier());
			playerSettings["slideHeightRatio"] = Round3(player->slideHeightRatio);
			playerSettings["crouchSpeedMultiplier"] =
				Round3(player->crouchSpeedMultiplier);

			// 見た目２の丸まりの当たり判定（シーンの JSON が見た目ごとに別なので、これも見た目ごと）
			playerSettings["rollColliderHalfExtents"] = Float2ToJson(player->rollColliderHalfExtents);
			playerSettings["rollColliderOffset"] = Float2ToJson(player->rollColliderOffset);

			// 落ちたら戻る高さ。ステージの形で決まるので、見た目ごとの JSON に置く
			playerSettings["fallLimitY"] = Round3(PlayerController::fallLimitY);

			// 最初からダッシュを使えるか（false ならダッシュのオーブを取るまで使えない）
			playerSettings["dashUnlockedAtStart"] = PlayerController::dashUnlockedAtStart;

			playerSettings["coyoteTime"] = Round3(player->GetCoyoteTime());
			playerSettings["ceilingHangDuration"] =
				Round3(player->ceilingHangDuration);

			playerSettings["dashStaminaPerSecond"] =
				Round3(player->dashStaminaPerSecond);
			playerSettings["jumpStaminaPerSecond"] =
				Round3(player->jumpStaminaPerSecond);
			playerSettings["slideStaminaCost"] =
				Round3(player->slideStaminaCost);
			playerSettings["wallKickStaminaCost"] =
				Round3(player->wallKickStaminaCost);

			playerSettings["wallKickSpeedX"] = Round3(player->wallKickSpeedX);
			playerSettings["wallKickSpeedY"] = Round3(player->wallKickSpeedY);
			playerSettings["wallKickLockDuration"] =
				Round3(player->wallKickLockDuration);

			// スタミナそのものの設定
			if (const StaminaComponent* stamina =
				obj.GetComponent<StaminaComponent>())
			{
				playerSettings["maxStamina"] =
					Round3(stamina->GetMaxStamina());
				playerSettings["staminaRecoveryPerSecond"] =
					Round3(stamina->GetRecoveryPerSecond());
				playerSettings["staminaMinimumActivation"] =
					Round3(stamina->GetMinimumActivationAmount());
			}

			// カメラの設定
			if (const CameraController* cameraController =
				obj.GetComponent<CameraController>())
			{
				// 映す広さはマス数で持つ（縦横比もここから決まる）
				playerSettings["cameraCellsX"] = CameraController::gameplayCellsX;
				playerSettings["cameraCellsY"] = CameraController::gameplayCellsY;
				playerSettings["cameraFollowSharpness"] =
					Round3(cameraController->followSharpness);
				playerSettings["cameraTransitionDuration"] =
					Round3(cameraController->transitionDuration);
			}

			// 加速能力の設定を保存
			if (const SpeedBoostComponent* speedBoost =
				obj.GetComponent<SpeedBoostComponent>())
			{
				const SpeedBoostComponent::BoostAbility abilityList[] =
				{
					SpeedBoostComponent::BoostAbility::WallClimb,
					SpeedBoostComponent::BoostAbility::BreakWall,
					SpeedBoostComponent::BoostAbility::Dive
				};

				playerSettings["abilities"] =
					nlohmann::ordered_json::array();

				// 1～3スタックの設定を保存
				for (int stack = 1;
					stack <= SpeedBoostComponent::MaxAbilityStack;
					++stack)
				{
					nlohmann::ordered_json stackAbilities =
						nlohmann::ordered_json::array();

					// 各能力のON/OFFを保存
					for (const auto ability : abilityList)
					{
						stackAbilities.push_back(
							speedBoost->IsAbilityEnabledForStack(
								stack, ability));
					}

					playerSettings["abilities"].push_back(
						std::move(stackAbilities));
				}
			}

			entry["playerSettings"] = std::move(playerSettings);
		}

		entry["rotation"] = Round3(DirectX::XMConvertToDegrees(rot.z));
		entry["scale"] = Float3ToJson(transform->GetScale());

		// コライダーの形はプレハブから変更したときだけ保存する
		if (const BoxCollider2D* col = obj.GetComponent<BoxCollider2D>(); col && col->IsShapeModified())
		{
			DirectX::XMFLOAT2 halfExtents = col->GetHalfExtents();
			DirectX::XMFLOAT2 offset = col->GetOffset();

			// プレイヤーが丸まり・スライディング・しゃがみの途中なら、立ったときの形を保存する。
			// 一時的な形を保存すると、次に読み込んだとき縮んだまま立つことになる
			if (const PlayerController* player = obj.GetComponent<PlayerController>())
			{
				player->GetStandColliderShape(halfExtents, offset);
			}

			nlohmann::ordered_json collider;
			collider["halfExtents"] = Float2ToJson(halfExtents);
			collider["offset"] = Float2ToJson(offset);
			entry["collider"] = std::move(collider);
		}

		// 針の罠の設定を保存する（同じ種類の罠で共有。ふつうと速いで別々）
		if (const SpikeTrapComponent* trap = obj.GetComponent<SpikeTrapComponent>())
		{
			const SpikeTrapComponent::Settings& settings = trap->GetSettings();
			nlohmann::ordered_json trapSettings;
			trapSettings["triggerDelay"] = Round3(settings.triggerDelay);
			trapSettings["stayDuration"] = Round3(settings.stayDuration);
			entry["spikeTrapSettings"] = std::move(trapSettings);
		}

		// 消える床の設定を保存する。
		if (const FallingFloorComponent* falling =
			obj.GetComponent<FallingFloorComponent>())
		{
			nlohmann::ordered_json fallingSettings;
			// 種類ごとに共有の値。どちらの種類の値を書くかは床自身が知っている
			const FallingFloorComponent::Settings& floorSettings = falling->GetSettings();
			fallingSettings["triggerDelay"] = Round3(floorSettings.triggerDelay);
			fallingSettings["shakeDuration"] = Round3(floorSettings.shakeDuration);
			fallingSettings["shakeAmount"] = Round3(floorSettings.shakeAmount);
			fallingSettings["respawnDelay"] = Round3(floorSettings.respawnDelay);
			fallingSettings["oneWay"] = falling->isOneWay;

			entry["fallingFloorSettings"] = std::move(fallingSettings);
		}

		// ばねの高さ（全部のばねで共有。落ちる床と同じく、各ばねに同じ値を書いておく）
		if (obj.GetComponent<SpringComponent>() != nullptr)
		{
			nlohmann::ordered_json springSettings;
			springSettings["bounceHeight"] = Round3(SpringComponent::bounceHeight);
			springSettings["sideBounceSpeed"] = Round3(SpringComponent::sideBounceSpeed);
			springSettings["turnWaitTime"] = Round3(SpringComponent::turnWaitTime);
			entry["springSettings"] = std::move(springSettings);
		}

		// ワープ先をシーンデータへ保存する。
		if (const WarpComponent* warp =
			obj.GetComponent<WarpComponent>())
		{
			nlohmann::ordered_json warpSettings;
			warpSettings["targetPosition"] =
				Float3ToJson(warp->GetTargetPosition());

			entry["warpSettings"] = std::move(warpSettings);
		}

		// スタート地点の番号と、ゴールの行き先（スタート地点の番号）
		if (const StartPointComponent* start = obj.GetComponent<StartPointComponent>())
		{
			entry["startPointSettings"] = { { "id", start->id } };
		}

		if (const GoalComponent* goal = obj.GetComponent<GoalComponent>())
		{
			entry["goalSettings"] = { { "targetStartId", goal->targetStartId } };
		}

		// チュートリアルの看板の中身（左右の反転と、行ごとに キー・つなぎ・点か棒・説明）
		if (const TutorialSignComponent* sign = obj.GetComponent<TutorialSignComponent>())
		{
			nlohmann::ordered_json rows = nlohmann::ordered_json::array();

			for (const TutorialSignComponent::Row& row : sign->rows)
			{
				nlohmann::ordered_json one;
				one["key"] = row.keys;
				one["joiner"] = row.joiner;
				one["mark"] =
					row.mark == TutorialSignComponent::Mark::Hold ? "hold" :
					row.mark == TutorialSignComponent::Mark::None ? "none" : "tap";
				one["label"] = row.label;
				rows.push_back(std::move(one));
			}

			nlohmann::ordered_json tutorialSettings;
			tutorialSettings["flipX"] = sign->IsFlipX();
			tutorialSettings["rows"] = std::move(rows);
			entry["tutorialSettings"] = std::move(tutorialSettings);
		}

		return entry;
	}

	// BuildObjectEntry で作った JSON を、すでにあるオブジェクトに当てはめる。
	// 読み込みと、編集モードの「戻る」の両方で使う
	void ApplyObjectEntry(GameObject* obj, const nlohmann::ordered_json& entry)
	{
		// 読み込みでは作るときに置いた位置と同じだが、「戻る」では動かした分をここで戻す
		if (DirectX::XMFLOAT3 position; JsonToFloat3(entry.value("position", nlohmann::ordered_json()), position))
		{
			obj->GetTransform()->SetPosition(position);
		}

		// コライダーの形は、変えたときだけ保存している（無ければプレハブの形）。
		// 「戻る」で変える前に戻したとき、保存の無い側へ戻るなら形も初期に戻す
		if (!entry.contains("collider"))
		{
			if (BoxCollider2D* col = obj->GetComponent<BoxCollider2D>(); col && col->IsShapeModified())
			{
				col->ResetShape();
			}
		}

		if (const auto it = entry.find("name"); it != entry.end() && it->is_string())
		{
			obj->SetName(it->get<std::string>());
		}

		TransformComponent* transform = obj->GetTransform();
		if (const auto it = entry.find("rotation"); it != entry.end() && it->is_number())
		{
			DirectX::XMFLOAT3 rot = transform->GetRotation();
			rot.z = DirectX::XMConvertToRadians(it->get<float>());
			transform->SetRotation(rot);
		}

		DirectX::XMFLOAT3 scale;
		if (const auto it = entry.find("scale"); it != entry.end() && JsonToFloat3(*it, scale))
		{
			transform->SetScale(scale);
		}

		// コライダーの形（保存されているときだけ）
		if (const auto colliderIt = entry.find("collider"); colliderIt != entry.end() && colliderIt->is_object())
		{
			if (BoxCollider2D* col = obj->GetComponent<BoxCollider2D>())
			{
				DirectX::XMFLOAT2 value;
				if (const auto it = colliderIt->find("halfExtents"); it != colliderIt->end() && JsonToFloat2(*it, value))
				{
					col->SetHalfExtents(value);
				}

				if (const auto it = colliderIt->find("offset"); it != colliderIt->end() && JsonToFloat2(*it, value))
				{
					col->SetOffset(value);
				}

				// 慣性モーメントはコライダーの大きさから計算されるので更新しておく
				if (auto* rb = obj->GetComponent<Rigidbody2DComponent>())
				{
					rb->SetInertia(col->ComputeInertia(rb->GetMass()));
				}
			}
		}


		// 保存されているプレイヤー設定を読み込む
		const auto playerSettingsIt = entry.find("playerSettings");

		if (playerSettingsIt != entry.end() &&
			playerSettingsIt->is_object())
		{
			if (PlayerController* player =
				obj->GetComponent<PlayerController>())
			{
				// 移動速度を復元
				const auto speedIt =
					playerSettingsIt->find("moveSpeed");

				if (speedIt != playerSettingsIt->end() &&
					speedIt->is_number())
				{
					player->moveSpeed = speedIt->get<float>();
				}

				// 最大ジャンプ高度を復元
				const auto maxJumpHeightIt =
					playerSettingsIt->find("maxJumpHeight");

				if (maxJumpHeightIt != playerSettingsIt->end() &&
					maxJumpHeightIt->is_number())
				{
					player->maxJumpHeight =
						maxJumpHeightIt->get<float>();
				}

				// 最高地点までの時間を復元
				const auto jumpToApexTimeIt =
					playerSettingsIt->find("jumpToApexTime");

				if (jumpToApexTimeIt != playerSettingsIt->end() &&
					jumpToApexTimeIt->is_number())
				{
					player->jumpToApexTime =
						jumpToApexTimeIt->get<float>();
				}

				// 重力。保存されていなければ、
				// 昔どおり高さと最高地点までの時間から計算させる
				const auto gravityIt = playerSettingsIt->find("gravity");

				if (gravityIt != playerSettingsIt->end() &&
					gravityIt->is_number())
				{
					player->normalGravity = gravityIt->get<float>();
				}
				else
				{
					player->normalGravity = 0.f;
				}

				// 保存されていれば調整値を復元する（無ければ初期値のまま）
				const auto readFloat =
					[&playerSettingsIt](const char* key, float& target)
					{
						const auto it = playerSettingsIt->find(key);

						if (it != playerSettingsIt->end() && it->is_number())
						{
							target = it->get<float>();
						}
					};

				readFloat(
					"fallGravityMultiplier",
					player->fallGravityMultiplier);

				readFloat("maxFallSpeed", player->maxFallSpeed);

				readFloat(
					"dashJumpHeightMultiplier",
					player->dashJumpHeightMultiplier);
				readFloat(
					"dashJumpAirSpeedMultiplier",
					player->dashJumpAirSpeedMultiplier);
				readFloat(
					"dashJumpGravityMultiplier",
					player->dashJumpGravityMultiplier);

				readFloat(
					"tightGapClearance",
					player->tightGapClearance);
				readFloat(
					"dashTurnInertia",
					player->dashTurnInertia);
				readFloat(
					"dashDriftDeceleration",
					player->dashDriftDeceleration);

				if (const auto it = playerSettingsIt->find("dashDriftEasing");
					it != playerSettingsIt->end() && it->is_boolean())
				{
					player->dashDriftEasing = it->get<bool>();
				}

				// 形は 0〜2 の 3 種類。範囲の外はイーズインにする
				if (const auto it = playerSettingsIt->find("dashDriftEaseType");
					it != playerSettingsIt->end() && it->is_number_integer())
				{
					player->dashDriftEaseType = std::clamp(it->get<int>(), 0, 2);
				}

				if (const auto it = playerSettingsIt->find("dashTurnOnlyOnGround");
					it != playerSettingsIt->end() && it->is_boolean())
				{
					player->dashTurnOnlyOnGround = it->get<bool>();
				}

				if (const auto it = playerSettingsIt->find("dashCannotEnd");
					it != playerSettingsIt->end() && it->is_boolean())
				{
					player->dashCannotEnd = it->get<bool>();
				}
				readFloat(
					"dashStepUpHeight",
					player->dashStepUpHeight);
				readFloat(
					"dashStepUpSpeed",
					player->dashStepUpSpeed);
				readFloat(
					"ledgeAssistHeight",
					player->ledgeAssistHeight);
				readFloat(
					"ledgeAssistMaxVerticalSpeed",
					player->ledgeAssistMaxVerticalSpeed);
				readFloat(
					"ceilingVarJumpGrace",
					player->ceilingVarJumpGrace);

				readFloat(
					"wallHitKnockbackSpeed",
					player->wallHitKnockbackSpeed);
				readFloat(
					"wallHitKnockbackUpSpeed",
					player->wallHitKnockbackUpSpeed);
				readFloat(
					"wallHitLockDuration",
					player->wallHitLockDuration);

				readFloat("jumpStretchX", player->jumpStretchX);
				readFloat("jumpStretchY", player->jumpStretchY);
				readFloat("landSquashX", player->landSquashX);
				readFloat("landSquashY", player->landSquashY);
				readFloat(
					"landSquashMaxSpeed",
					player->landSquashMaxSpeed);
				readFloat(
					"squashRecoverSpeed",
					player->squashRecoverSpeed);
				readFloat(
					"cornerCorrectionWidth",
					player->cornerCorrectionWidth);

				readFloat("minJumpHeight", player->minJumpHeight);
				readFloat(
					"riseGravityMultiplier",
					player->riseGravityMultiplier);
				readFloat(
					"apexGravityMultiplier",
					player->apexGravityMultiplier);
				readFloat("apexThreshold", player->apexThreshold);
				readFloat("jumpBufferTime", player->jumpBufferTime);
				readFloat("dashRampTime", player->dashRampTime);

				readFloat("dashSpeedMultiplier", player->dashSpeedMultiplier);
				readFloat(
					"wallClimbSpeedMultiplier",
					player->wallClimbSpeedMultiplier);

				readFloat("slideDuration", player->SlideDurationRef());
				readFloat(
					"slideSpeedMultiplier",
					player->SlideSpeedMultiplierRef());
				readFloat("slideHeightRatio", player->slideHeightRatio);
				readFloat(
					"crouchSpeedMultiplier",
					player->crouchSpeedMultiplier);

				// 丸まりの当たり判定。無い JSON ではヘッダーの初期値（絵に合わせた形）のまま
				if (const auto it = playerSettingsIt->find("rollColliderHalfExtents"); it != playerSettingsIt->end())
				{
					JsonToFloat2(*it, player->rollColliderHalfExtents);
				}

				if (const auto it = playerSettingsIt->find("rollColliderOffset"); it != playerSettingsIt->end())
				{
					JsonToFloat2(*it, player->rollColliderOffset);
				}

				// 共有の値なので、書いていない JSON では初期値に戻す。
				// でないと、見た目を切り替えたときに前の見た目の高さが残る
				PlayerController::fallLimitY = PlayerController::defaultFallLimitY;
				readFloat("fallLimitY", PlayerController::fallLimitY);

				// これも共有の値なので、書いていない JSON では初期値（使える）に戻す
				PlayerController::dashUnlockedAtStart = true;

				if (const auto it = playerSettingsIt->find("dashUnlockedAtStart");
					it != playerSettingsIt->end() && it->is_boolean())
				{
					PlayerController::dashUnlockedAtStart = it->get<bool>();
				}

				readFloat("coyoteTime", player->CoyoteTimeRef());
				readFloat("ceilingHangDuration", player->ceilingHangDuration);

				readFloat("dashStaminaPerSecond", player->dashStaminaPerSecond);
				readFloat("jumpStaminaPerSecond", player->jumpStaminaPerSecond);
				readFloat("slideStaminaCost", player->slideStaminaCost);
				readFloat("wallKickStaminaCost", player->wallKickStaminaCost);

				readFloat("wallKickSpeedX", player->wallKickSpeedX);
				readFloat("wallKickSpeedY", player->wallKickSpeedY);
				readFloat("wallKickLockDuration", player->wallKickLockDuration);

				// スタミナそのものの設定
				if (StaminaComponent* stamina =
					obj->GetComponent<StaminaComponent>())
				{
					float maxStamina = stamina->GetMaxStamina();
					readFloat("maxStamina", maxStamina);
					stamina->SetMaxStamina(maxStamina);

					float recovery = stamina->GetRecoveryPerSecond();
					readFloat("staminaRecoveryPerSecond", recovery);
					stamina->SetRecoveryPerSecond(recovery);

					float minimumActivation =
						stamina->GetMinimumActivationAmount();
					readFloat("staminaMinimumActivation", minimumActivation);
					stamina->SetMinimumActivationAmount(minimumActivation);
				}

				// カメラの設定
				if (CameraController* cameraController =
					obj->GetComponent<CameraController>())
				{
					// 映す広さ（マス数）。
					// マス数で保存する前の JSON には「倍率」と「縦横比」しか無いので、
					// そこから一番近いマス数に直す（直したものは次の保存でマス数として残る）
					float cellsX = -1.0f;
					float cellsY = -1.0f;
					readFloat("cameraCellsX", cellsX);
					readFloat("cameraCellsY", cellsY);

					if (cellsX <= 0.0f || cellsY <= 0.0f)
					{
						// 倍率が無ければ 1、縦横比が無ければウィンドウと同じ 16:9 だった
						float viewRange = 1.0f;
						float aspect = 16.0f / 9.0f;
						readFloat("cameraViewRange", viewRange);
						readFloat("cameraAspect", aspect);

						// 以前の決め方：ウィンドウ（1920×1080）に入る一番大きい縦横比 aspect の四角形 × 倍率
						aspect = std::clamp(aspect, 0.25f, 4.0f);
						const float rectHeight = (std::min)(1080.0f, 1920.0f / aspect);

						cellsY = rectHeight * viewRange / CameraController::cellSize;
						cellsX = cellsY * aspect;
					}

					CameraController::gameplayCellsX = std::clamp(
						static_cast<int>(std::lround(cellsX)), CameraController::minCells, CameraController::maxCells);
					CameraController::gameplayCellsY = std::clamp(
						static_cast<int>(std::lround(cellsY)), CameraController::minCells, CameraController::maxCells);
					readFloat(
						"cameraFollowSharpness",
						cameraController->followSharpness);
					readFloat(
						"cameraTransitionDuration",
						cameraController->transitionDuration);
				}

				// 読み込んだ設定からジャンプ速度と重力を再計算
				player->UpdateJumpSettings();

				// 加速能力の設定を復元
				if (SpeedBoostComponent* speedBoost =
					obj->GetComponent<SpeedBoostComponent>())
				{
					const SpeedBoostComponent::BoostAbility abilityList[] =
					{
						SpeedBoostComponent::BoostAbility::WallClimb,
						SpeedBoostComponent::BoostAbility::BreakWall,
						SpeedBoostComponent::BoostAbility::Dive
					};

					const auto abilitiesIt =
						playerSettingsIt->find("abilities");

					if (abilitiesIt != playerSettingsIt->end() &&
						abilitiesIt->is_array() &&
						abilitiesIt->size() >=
						SpeedBoostComponent::MaxAbilityStack)
					{
						// 1～3スタックの設定を復元
						for (int stackIndex = 0;
							stackIndex < SpeedBoostComponent::MaxAbilityStack;
							++stackIndex)
						{
							const auto& stackAbilities =
								(*abilitiesIt)[stackIndex];

							if (!stackAbilities.is_array() ||
								stackAbilities.size() < 4)
							{
								continue;
							}

							// 各能力のON/OFFを復元
							for (int abilityIndex = 0;
								abilityIndex < 4;
								++abilityIndex)
							{
								if (stackAbilities[abilityIndex].is_boolean())
								{
									speedBoost->SetAbilityEnabled(
										stackIndex + 1,
										abilityList[abilityIndex],
										stackAbilities[abilityIndex].get<bool>());
								}
							}
						}
					}

				}
				// 横慣性を復元
				const auto inertiaIt =
					playerSettingsIt->find("horizontalInertia");

				if (inertiaIt != playerSettingsIt->end() &&
					inertiaIt->is_number())
				{
					player->horizontalInertia =
						inertiaIt->get<float>();
				}
			}
		}

		// 保存された落ちる床の設定を復元する。
		// 保存された針の罠の設定を復元する。どちらの種類の設定に入れるかは、罠自身が知っている
		const auto trapIt = entry.find("spikeTrapSettings");

		if (trapIt != entry.end() && trapIt->is_object())
		{
			if (const SpikeTrapComponent* trap = obj->GetComponent<SpikeTrapComponent>())
			{
				SpikeTrapComponent::Settings& settings = trap->GetSettings();

				if (const auto it = trapIt->find("triggerDelay"); it != trapIt->end() && it->is_number())
				{
					settings.triggerDelay = it->get<float>();
				}

				if (const auto it = trapIt->find("stayDuration"); it != trapIt->end() && it->is_number())
				{
					settings.stayDuration = it->get<float>();
				}
			}
		}

		const auto fallingSettingsIt = entry.find("fallingFloorSettings");

		if (fallingSettingsIt != entry.end() &&
			fallingSettingsIt->is_object())
		{
			if (FallingFloorComponent* falling =
				obj->GetComponent<FallingFloorComponent>())
			{
				const auto readFallingFloat =
					[&fallingSettingsIt](const char* key, float& target)
					{
						const auto it = fallingSettingsIt->find(key);

						if (it != fallingSettingsIt->end() && it->is_number())
						{
							target = it->get<float>();
						}
					};

				FallingFloorComponent::Settings& floorSettings = falling->GetSettings();
				readFallingFloat("triggerDelay", floorSettings.triggerDelay);
				readFallingFloat("shakeDuration", floorSettings.shakeDuration);
				readFallingFloat("shakeAmount", floorSettings.shakeAmount);
				readFallingFloat("respawnDelay", floorSettings.respawnDelay);

				// 以前の JSON にある fallAcceleration / fallMaxSpeed は、落ちなくなったので読まない
				if (const auto it = fallingSettingsIt->find("oneWay");
					it != fallingSettingsIt->end() && it->is_boolean())
				{
					falling->isOneWay = it->get<bool>();
				}
			}
		}

		// 保存されたばねの高さを復元する。
		if (const auto springIt = entry.find("springSettings");
			springIt != entry.end() && springIt->is_object() &&
			obj->GetComponent<SpringComponent>() != nullptr)
		{
			if (const auto it = springIt->find("bounceHeight");
				it != springIt->end() && it->is_number())
			{
				SpringComponent::bounceHeight = it->get<float>();
			}

			if (const auto it = springIt->find("sideBounceSpeed");
				it != springIt->end() && it->is_number())
			{
				SpringComponent::sideBounceSpeed = it->get<float>();
			}

			if (const auto it = springIt->find("turnWaitTime");
				it != springIt->end() && it->is_number())
			{
				SpringComponent::turnWaitTime = it->get<float>();
			}
		}

		// 保存されたワープ先を復元する。
		const auto warpSettingsIt = entry.find("warpSettings");

		if (warpSettingsIt != entry.end() &&
			warpSettingsIt->is_object())
		{
			if (WarpComponent* warp =
				obj->GetComponent<WarpComponent>())
			{
				const auto targetIt =
					warpSettingsIt->find("targetPosition");

				DirectX::XMFLOAT3 targetPosition;

				if (targetIt != warpSettingsIt->end() &&
					JsonToFloat3(*targetIt, targetPosition))
				{
					warp->SetTargetPosition(targetPosition);
				}
			}
		}

		// スタート地点の番号。書いていなければ、置いたときに自動で振った番号のまま
		if (StartPointComponent* start = obj->GetComponent<StartPointComponent>())
		{
			if (const auto it = entry.find("startPointSettings");
				it != entry.end() && it->is_object())
			{
				start->id = it->value("id", start->id);
			}
		}

		// ゴールの行き先。書いていない（この仕組みより前に置いた）ゴールは 1 番へ飛ぶ
		if (GoalComponent* goal = obj->GetComponent<GoalComponent>())
		{
			if (const auto it = entry.find("goalSettings");
				it != entry.end() && it->is_object())
			{
				goal->targetStartId = it->value("targetStartId", goal->targetStartId);
			}
		}

		// チュートリアルの看板の中身。書いていなければプレハブの初期の中身のまま
		if (TutorialSignComponent* sign = obj->GetComponent<TutorialSignComponent>())
		{
			const auto tutorialIt = entry.find("tutorialSettings");

			// 反転は書いていなければ「しない」に戻す（「戻る」で反転前に戻したときのため）
			sign->SetFlipX(
				tutorialIt != entry.end() && tutorialIt->is_object() &&
				tutorialIt->value("flipX", false));

			if (tutorialIt != entry.end() && tutorialIt->is_object())
			{
				const auto rowsIt = tutorialIt->find("rows");

				if (rowsIt != tutorialIt->end() && rowsIt->is_array())
				{
					sign->rows.clear();

					for (const nlohmann::ordered_json& one : *rowsIt)
					{
						if (!one.is_object() ||
							static_cast<int>(sign->rows.size()) >= TutorialSignComponent::maxRows)
						{
							continue;
						}

						TutorialSignComponent::Row row;
						row.keys = one.value("key", std::string());
						row.joiner = one.value("joiner", std::string("or"));
						row.label = one.value("label", std::string());

						// 最初の版は "hold"（true / false）だけで保存していた。それも読めるようにしておく
						const std::string mark = one.value("mark", std::string(one.value("hold", false) ? "hold" : "tap"));
						row.mark =
							mark == "hold" ? TutorialSignComponent::Mark::Hold :
							mark == "none" ? TutorialSignComponent::Mark::None :
							TutorialSignComponent::Mark::Tap;
						sign->rows.push_back(std::move(row));
					}
				}
			}
		}
	}

	// ステージ全体の設定（画面の UI の位置・エリア・背景）。
	// 保存と、編集モードの「戻る」の両方で使う
	nlohmann::ordered_json BuildStageJson(const Scene& scene)
	{
		nlohmann::ordered_json stage;

		// 背景（StageBackground）は配置オブジェクトではないので
		// objects には入らない。位置と大きさだけ別に覚えておく。
		//
		// これが無いと、編集モードで動かしても
		// シーンに入り直した時点で GameScene::OnEnter() が
		// 作り直した位置へ戻ってしまう
		// 背景は何枚でも置けるので、まとめて配列にする
		nlohmann::ordered_json backgroundsJson = nlohmann::ordered_json::array();

		for (const auto& objPtr : scene.GetObjects())
		{
			if (objPtr == nullptr ||
				objPtr->GetPrefabName() != "background" ||
				scene.IsPendingDestroy(objPtr.get()))
			{
				continue;
			}

			const TransformComponent* transform = objPtr->GetTransform();

			if (transform == nullptr)
			{
				continue;
			}

			nlohmann::ordered_json one;
			one["position"] = Float3ToJson(transform->GetPosition());
			one["scale"] = Float3ToJson(transform->GetScale());

			backgroundsJson.push_back(std::move(one));
		}

		stage["backgrounds"] = std::move(backgroundsJson);

		// 画面に重ねる UI の位置。編集モードで動かしたものを残す
		nlohmann::ordered_json hudJson;
		hudJson["staminaGauge"] = Float2ToJson(HudLayout::staminaGauge);
		hudJson["staminaGaugeScale"] = Round3(HudLayout::staminaGaugeScale);
		stage["hud"] = std::move(hudJson);

		// カメラのエリア
		nlohmann::ordered_json areasJson = nlohmann::ordered_json::array();

		for (const StageAreas::Area& area : StageAreas::areas)
		{
			nlohmann::ordered_json areaJson;
			areaJson["name"] = area.name;
			areaJson["min"] = nlohmann::ordered_json::array(
				{ Round3(area.minX), Round3(area.minY) });
			areaJson["max"] = nlohmann::ordered_json::array(
				{ Round3(area.maxX), Round3(area.maxY) });

			// カメラが動ける範囲を区画から広げる量（左・右・下・上）
			if (area.HasCameraExtension())
			{
				areaJson["cameraPad"] = nlohmann::ordered_json::array(
					{
						Round3(area.cameraLeft),
						Round3(area.cameraRight),
						Round3(area.cameraBottom),
						Round3(area.cameraTop)
					});
			}

			areasJson.push_back(std::move(areaJson));
		}

		stage["areas"] = std::move(areasJson);
		return stage;
	}

	// BuildStageJson（またはシーンのファイル全体）をステージに当てはめる。
	// removeExtraBackgrounds：「戻る」のとき true。保存より多い背景を消す
	void ApplyStageJson(Scene& scene, const nlohmann::ordered_json& root, const bool removeExtraBackgrounds)
	{
		// 画面に重ねる UI の位置を読み込む。
		// 無ければ既定の位置に戻す（前に読んだシーンの位置を引き継がないため）
		HudLayout::staminaGauge = HudLayout::defaultStaminaGauge;
		HudLayout::staminaGaugeScale = HudLayout::defaultStaminaGaugeScale;

		if (const auto hudIt = root.find("hud");
			hudIt != root.end() && hudIt->is_object())
		{
			if (const auto it = hudIt->find("staminaGauge"); it != hudIt->end())
			{
				JsonToFloat2(*it, HudLayout::staminaGauge);
			}

			if (const auto it = hudIt->find("staminaGaugeScale");
				it != hudIt->end() && it->is_number())
			{
				HudLayout::staminaGaugeScale = std::clamp(
					it->get<float>(), HudLayout::minScale, HudLayout::maxScale);
			}
		}

		// カメラのエリアを読み込む（無ければエリア無しとして扱う）
		StageAreas::areas.clear();

		const auto areasIt = root.find("areas");

		if (areasIt != root.end() && areasIt->is_array())
		{
			for (const nlohmann::ordered_json& areaJson : *areasIt)
			{
				if (!areaJson.is_object())
				{
					continue;
				}

				DirectX::XMFLOAT2 minimum = {};
				DirectX::XMFLOAT2 maximum = {};

				const auto minIt = areaJson.find("min");
				const auto maxIt = areaJson.find("max");

				if (minIt == areaJson.end() || maxIt == areaJson.end() ||
					!JsonToFloat2(*minIt, minimum) ||
					!JsonToFloat2(*maxIt, maximum))
				{
					continue;
				}

				StageAreas::Area area;
				area.minX = (std::min)(minimum.x, maximum.x);
				area.maxX = (std::max)(minimum.x, maximum.x);
				area.minY = (std::min)(minimum.y, maximum.y);
				area.maxY = (std::max)(minimum.y, maximum.y);

				const auto nameIt = areaJson.find("name");

				if (nameIt != areaJson.end() && nameIt->is_string())
				{
					area.name = nameIt->get<std::string>();
				}

				const auto padIt = areaJson.find("cameraPad");

				if (padIt != areaJson.end() && padIt->is_array() &&
					padIt->size() == 4)
				{
					bool isNumber = true;

					for (const nlohmann::ordered_json& element : *padIt)
					{
						if (!element.is_number())
						{
							isNumber = false;
						}
					}

					if (isNumber)
					{
						area.cameraLeft = (*padIt)[0].get<float>();
						area.cameraRight = (*padIt)[1].get<float>();
						area.cameraBottom = (*padIt)[2].get<float>();
						area.cameraTop = (*padIt)[3].get<float>();
					}
				}

				StageAreas::areas.push_back(std::move(area));
			}
		}

		// 背景の位置と大きさを戻す。
		//
		// OnEnter が 1 枚だけ作った直後にここへ来るので、
		// 1 枚目はそれを動かし、2 枚目からは作り足す。
		// 古い保存形式（\"background\" に 1 枚だけ）も読めるようにしておく
		{
			std::vector<const nlohmann::ordered_json*> saved;

			if (const auto it = root.find("backgrounds");
				it != root.end() && it->is_array())
			{
				for (const nlohmann::ordered_json& one : *it)
				{
					if (one.is_object())
					{
						saved.push_back(&one);
					}
				}
			}
			else if (const auto old = root.find("background");
				old != root.end() && old->is_object())
			{
				saved.push_back(&(*old));
			}

			// 今ある背景を拾う。読み込みのときは OnEnter が作った 1 枚だけ。
			// 「戻る」のときは、編集で足した・消した分も含めて今ある全部
			std::vector<GameObject*> existing;

			for (const auto& objPtr : scene.GetObjects())
			{
				if (objPtr != nullptr &&
					objPtr->GetPrefabName() == "background" &&
					!scene.IsPendingDestroy(objPtr.get()))
				{
					existing.push_back(objPtr.get());
				}
			}

			const auto apply =
				[](GameObject& target, const nlohmann::ordered_json& one)
				{
					TransformComponent* transform = target.GetTransform();

					if (transform == nullptr)
					{
						return;
					}

					DirectX::XMFLOAT3 value = {};

					if (const auto it = one.find("position");
						it != one.end() && JsonToFloat3(*it, value))
					{
						transform->SetPosition(value);
					}

					if (const auto it = one.find("scale");
						it != one.end() && JsonToFloat3(*it, value))
					{
						transform->SetScale(value);
					}
				};

			for (size_t i = 0; i < saved.size(); ++i)
			{
				if (i < existing.size())
				{
					apply(*existing[i], *saved[i]);
					continue;
				}

				// 2 枚目から。配置オブジェクトにはしない
				GameObject* added =
					scene.Instantiate("background", { 0.f, 0.f, 50.f });

				if (added == nullptr)
				{
					continue;
				}

				added->SetName("StageBackground");
				apply(*added, *saved[i]);
			}

			// 「戻る」で背景を足す前に戻したときは、足した分を消す。
			// 読み込みのときは消さない（背景を保存していない古い JSON で、OnEnter の 1 枚が消えてしまう）
			if (removeExtraBackgrounds)
			{
				for (size_t i = saved.size(); i < existing.size(); ++i)
				{
					scene.Destroy(existing[i]);
				}
			}
		}
	}
}

namespace
{
	//座標の少数誤差を吸収する許容値
	constexpr float AREA_EPSILON = 0.01f;

	//2つの矩形の重なっている長さを取得
	float GetOverlapLength(
		float minA,
		float maxA,
		float minB,
		float maxB)
	{
		return (std::min)(maxA, maxB) - (std::max)(minA, minB);
	}

	//上下左右の辺で接しているか
	bool IsAdjacentArea(
		const StageAreas::Area& a,
		const StageAreas::Area& b
	)
	{
		const float overlapX = GetOverlapLength(
			a.minX, a.maxX,
			b.minX, b.maxX
		);

		const float overlapY = GetOverlapLength(
			a.minY, a.maxY,
			b.minY, b.maxY
		);

		//左右で接してる
		const bool horizontal =
			std::abs(overlapX) <= AREA_EPSILON && overlapY > AREA_EPSILON;

		//上下で接している
		const bool vertical =
			std::abs(overlapY) <= AREA_EPSILON &&
			overlapX > AREA_EPSILON;

		return horizontal || vertical;
	}

	// 同じ座標に重複しているエリアか
	bool IsSameArea(
		const StageAreas::Area& a,
		const StageAreas::Area& b)
	{
		return
			std::abs(a.minX - b.minX) <= AREA_EPSILON &&
			std::abs(a.maxX - b.maxX) <= AREA_EPSILON &&
			std::abs(a.minY - b.minY) <= AREA_EPSILON &&
			std::abs(a.maxY - b.maxY) <= AREA_EPSILON;
	}

	// 面積を持って重なっているか
	bool IntersectsArea(
		const StageAreas::Area& a,
		const StageAreas::Area& b)
	{
		const float overlapX = GetOverlapLength(
			a.minX, a.maxX,
			b.minX, b.maxX);

		const float overlapY = GetOverlapLength(
			a.minY, a.maxY,
			b.minY, b.maxY);

		return
			overlapX > AREA_EPSILON &&
			overlapY > AREA_EPSILON;
	}
}

void AreaStreamingSystem::RegisterObject(
	const std::string& prefab,
	const DirectX::XMFLOAT3& position,
	const nlohmann::ordered_json& entry)
{
	AreaObjectData data;

	data.prefab = prefab;
	data.position = position;
	data.layout = entry;

	//サイズ情報がない場合は1マスを試用
	DirectX::XMFLOAT3 scale =
	{
		64.0f,
		64.0f,
		1.0f
	};

	if (const auto it = entry.find("scale");it != entry.end())
	{
		JsonToFloat3(*it, scale);
	}

	float rotation = 0.0f;

	if (const auto it = entry.find("rotation");
		it != entry.end() && it->is_number())
	{
		rotation =
			DirectX::XMConvertToRadians(
				it->get<float>());
	}

	// 回転を考慮した外接矩形を求める
	const float c = std::abs(std::cos(rotation));
	const float s = std::abs(std::sin(rotation));

	const float width = std::abs(scale.x);
	const float height = std::abs(scale.y);

	const float halfWidth =
		(width * c + height * s) * 0.5f;

	const float halfHeight =
		(width * s + height * c) * 0.5f;

	StageAreas::Area bounds;

	bounds.minX = position.x - halfWidth;
	bounds.maxX = position.x + halfWidth;

	bounds.minY = position.y - halfHeight;
	bounds.maxY = position.y + halfHeight;

	// オブジェクトの範囲と重なるエリアをすべて登録する
	for (int i = 0; i < StageAreas::Count(); ++i)
	{
		const auto& area = StageAreas::areas[i];

		if (IntersectsArea(bounds, area))
		{
			data.areaIndices.push_back(i);
		}
	}

	// エリアの外側に配置された床や天井への対策。
	// 面積が重なっていない場合は接している辺で判定する
	if (data.areaIndices.empty())
	{
		for (int i = 0; i < StageAreas::Count(); ++i)
		{
			const auto& area = StageAreas::areas[i];

			if (IsAdjacentArea(bounds, area))
			{
				data.areaIndices.push_back(i);
			}
		}
	}

	// ゴールから未生成の旗へ移動できるように
	// スタート地点の座標だけは先に登録する
	if (prefab == "start_point")
	{
		const auto it = entry.find("startPointSettings");

		if (it != entry.end() && it->is_object())
		{
			const int id = it->value("id", 1);

			startPositions.try_emplace(id, position);
		}
	}

	objects.push_back(std::move(data));
}

void AreaStreamingSystem::SpawnObject(
	Scene& scene, AreaObjectData& data)
{
	//既に生成済みのものは生成しない
	if (data.instanceId != 0)
	{
		return;
	}

	//取得済み・破壊済みのものは生成しない
	if (data.isConsumed)
	{
		return;
	}

	GameObject* object = scene.InstantiateAsLayout(data.prefab, data.position);

	if (object==nullptr)
	{
		return;
	}

	//既存のJson読み込み処理を再利用
		// 既存のJSON読み込み処理を再利用する
	ApplyObjectEntry(object, data.layout);

	// 新しいインスタンスIDを記録する
	data.instanceId = object->GetInstanceId();

	// ========================================
// 読み込み範囲外での経過時間を計算する
// ========================================
	const auto& saved = data.timed;

	const float elapsed =
		saved.savedAt < 0.0
		? 0.f
		: static_cast<float>(
			(std::max)(0.0, gameTime - saved.savedAt));

	// ========================================
	// 消える床の復元
	// ========================================
	if (auto* floor =
		object->GetComponent<FallingFloorComponent>())
	{
		floor->RestoreAreaState(
			saved.floor,
			elapsed);
	}

	// ========================================
	// ばねの復元
	// ========================================
	if (auto* spring =
		object->GetComponent<SpringComponent>())
	{
		spring->RestoreAreaState(
			saved,
			elapsed);
	}

	// ========================================
	// 針の罠の復元
	// ========================================
	if (auto* trap =
		object->GetComponent<SpikeTrapComponent>())
	{
		trap->RestoreAreaState(
			saved,
			elapsed);
	}

	// チェックポイントの表示状態を復元する
	if (auto* checkpoint =
		object->GetComponent<CheckpointComponent>())
	{
		checkpoint->SetActivated(
			data.isCheckpointActive);
	}
}

void AreaStreamingSystem::UnloadObject(
	Scene& scene,
	AreaObjectData& data,
	GameObject& object,
	bool preserveState)
{
	// 通常のエリア移動なら状態を保存する
	if (preserveState)
	{
		auto& saved = data.timed;

		// 現在のゲーム時間を保存する
		saved.savedAt = gameTime;

		// ========================================
		// 消える床
		// ========================================
		if (auto* floor =
			object.GetComponent<FallingFloorComponent>())
		{
			saved.floor = floor->SaveAreaState();
		}

		// ========================================
		// ばね
		// ========================================
		if (auto* spring =
			object.GetComponent<SpringComponent>())
		{
			spring->SaveAreaState(saved);
		}

		// ========================================
		// 針の罠
		// ========================================
		if (auto* trap =
			object.GetComponent<SpikeTrapComponent>())
		{
			trap->SaveAreaState(saved);
		}
	}

	// 針の罠が別途生成しているオブジェクトも削除する
	if (auto* trap =
		object.GetComponent<SpikeTrapComponent>())
	{
		trap->DestroySpike();
	}

	// 既存のSceneの削除予約を使用する
	scene.Destroy(&object);

	// 未生成状態に戻す
	data.instanceId = 0;
}

void AreaStreamingSystem::PrepareTerrain()
{
	if (!enabled || terrain || AutoTileComponent::cellSize != 64.f) return;
	auto plan = std::make_shared<TerrainStream>();
	if (!plan->Build(objects, StageAreas::Count())) return;

	terrainTileCount = plan->TileCount();
	terrain = std::move(plan);
	std::erase_if(objects, [](const auto& d) { return d.prefab == "platform"; });
}

void AreaStreamingSystem::Update(Scene& scene)
{
	if (!enabled || playerId == 0)
	{
		return;
	}

	GameObject* player = scene.FindByInstanceId(playerId);

	if (player == nullptr)
	{
		return;
	}

	const auto position = player->GetTransform()->GetPosition();

	int nextArea = StageAreas::FindIndex(
		position.x, position.y
	);

	//エリアの隙間にいる場合は現在のエリアを維持
	if (nextArea < 0)
	{
		nextArea = currentArea;
	}

	const auto* camera = player->GetComponent<CameraController>();
	const bool transitioning = camera != nullptr && camera->IsTransitioning();

	const bool areaChanged = nextArea != currentArea;

	const bool transitionFinished =
		previousArea >= 0 &&
		!transitioning;

	const bool reset = resetRequested;

	// 同じエリアにいる間は全配置情報を調べない
	if (!areaChanged &&
		!transitionFinished &&
		!reset &&
		pendingLoads.empty()&&
		(!terrain||!terrain->HasPending()))
	{
		return;
	}

	if (areaChanged || transitionFinished || reset)
	{
		// 取得や破壊による削除を先に反映する
		scene.FlushPending();

		// スクロール中は移動元を保持する
		if (reset || !transitioning)
		{
			previousArea = -1;
		}
		else if (areaChanged && previousArea < 0)
		{
			previousArea = currentArea;
		}

		const bool firstLoad = currentArea < 0;

		const bool adjacentMove =
			currentArea >= 0 &&
			nextArea >= 0 &&
			IsAdjacentArea(
				StageAreas::areas[currentArea],
				StageAreas::areas[nextArea]);

		currentArea = nextArea;

		pendingLoads.clear();

		// 読み込むエリアを記録する
		std::vector<bool> required(
			StageAreas::Count(),
			false);

		if (currentArea >= 0)
		{
			const auto& current =
				StageAreas::areas[currentArea];

			for (int i = 0;
				i < StageAreas::Count();
				++i)
			{
				const auto& area =
					StageAreas::areas[i];

				if (i == currentArea ||
					IsAdjacentArea(current, area))
				{
					required[i] = true;
				}
			}
		}
		else
		{
			// 開始位置にエリアが無い場合の安全対策
			std::fill(
				required.begin(),
				required.end(),
				true);
		}
		if (previousArea >= 0)
		{
			required[previousArea] = true;
		}

		// 重複している区画を除外して数える
		loadedAreaCount = 0;

		for (int i = 0;
			i < StageAreas::Count();
			++i)
		{
			if (!required[i])
			{
				continue;
			}

			bool duplicate = false;

			for (int j = 0; j < i; ++j)
			{
				if (required[j] &&
					IsSameArea(
						StageAreas::areas[i],
						StageAreas::areas[j]))
				{
					duplicate = true;
					break;
				}
			}

			if (!duplicate)
			{
				++loadedAreaCount;
			}
		}

		if (terrain)
		{
			const bool immediate = firstLoad || reset || preloadBudget == 0 || (areaChanged && !adjacentMove);

			terrain->Sync(scene, required, currentArea, immediate, position);
		}

		// 現在存在するオブジェクトをIDから引けるようにする
		std::unordered_map<
			std::uint64_t,
			GameObject*> alive;

		alive.reserve(scene.GetObjects().size());

		for (const auto& object : scene.GetObjects())
		{
			alive.emplace(
				object->GetInstanceId(),
				object.get());
		}

		for (std::size_t i = 0;
			i < objects.size();
			++i)
		{
			auto& data = objects[i];

			GameObject* object = nullptr;

			// 現在生成されている実体を取得する
			if (data.instanceId != 0)
			{
				const auto it =
					alive.find(data.instanceId);

				if (it != alive.end())
				{
					object = it->second;
				}
				else
				{
					// エリア解放以外で削除された
					// 取得済みの鍵や破壊済みの壁など
					data.instanceId = 0;
					data.isConsumed = true;
				}
			}

			// リトライ時はギミックの状態を初期化する
			if (reset)
			{
				data.isConsumed = false;
				data.timed = {};

				if (object != nullptr &&
					!StageReset::IsFixed(data.prefab))
				{
					UnloadObject(
						scene,
						data,
						*object,
						false);

					object = nullptr;
				}
			}

			// 所属エリアが無いものは
			// 意図しない地形消失を防ぐため常駐させる
			bool shouldLoad =
				data.areaIndices.empty();

			bool inCurrentArea =
				data.areaIndices.empty();

			for (int areaIndex : data.areaIndices)
			{
				if (required[areaIndex])
				{
					shouldLoad = true;
				}

				if (areaIndex == currentArea)
				{
					inCurrentArea = true;
				}
			}

			// プレイヤーが持っている鍵は
			// 配置されたエリアを離れても維持する
			if (!reset && object != nullptr)
			{
				if (auto* key =
					object->GetComponent<KeyComponent>())
				{
					const auto& held =
						KeyComponent::Held();

					if (std::ranges::find(
						held, key) != held.end())
					{
						shouldLoad = true;
					}
				}
			}

			if (shouldLoad)
			{
				if (object == nullptr &&
					!data.isConsumed)
				{
					// 現在エリア・開始時・ワープ・復帰時は
					// 必要な地形を即時生成する
					if (preloadBudget == 0 ||
						inCurrentArea ||
						firstLoad ||
						reset ||
						(areaChanged&&!adjacentMove))
					{
						SpawnObject(scene, data);
					}
					else
					{
						pendingLoads.push_back(i);
					}
				}
			}
			else if (object != nullptr)
			{
				// 読み込み範囲外になった
				UnloadObject(
					scene,
					data,
					*object,
					!reset);
			}
		}

		resetRequested = false;
	}

	// 分割読み込みが有効な場合の先読み処理
	std::size_t count = 0;

	while (!pendingLoads.empty() &&
		count < preloadBudget)
	{
		const std::size_t index =
			pendingLoads.front();

		pendingLoads.pop_front();

		SpawnObject(scene, objects[index]);

		++count;
	}

	if (terrain)
	{
		terrain->Pump(scene, preloadBudget - count);
	}

	scene.FlushPending();

	if (!terrain)
	{
		AutoTileComponent::ApplyAll(scene);
	}
}

void AreaStreamingSystem::SetCheckpoint(
	Scene& scene,
	const GameObject* checkpoint)
{
	const std::uint64_t activeId =
		checkpoint != nullptr
		? checkpoint->GetInstanceId()
		: 0;

	for (auto& data : objects)
	{
		if (data.prefab != "checkpoint")
		{
			continue;
		}

		data.isCheckpointActive =
			activeId != 0 &&
			data.instanceId == activeId;

		if (data.instanceId == 0)
		{
			continue;
		}

		GameObject* object =
			scene.FindByInstanceId(data.instanceId);

		if (object == nullptr)
		{
			continue;
		}

		if (auto* component =
			object->GetComponent<CheckpointComponent>())
		{
			component->SetActivated(
				data.isCheckpointActive);
		}
	}
}

bool AreaStreamingSystem::FindStartPosition(
	int startId,
	DirectX::XMFLOAT3& position) const
{
	const auto it =
		startPositions.find(startId);

	if (it == startPositions.end())
	{
		return false;
	}

	position = it->second;

	return true;
}

std::string SceneLayout::GetPath(const std::string& sceneName)
{
	// 見た目ごとに別のファイルを読み書きする（LookSettings.h）
	return std::string(SCENE_DIR) + sceneName + Look::SceneSuffix() + ".json";
}

SceneLayout::Result SceneLayout::Save(const Scene& scene, const std::string& sceneName)
{
	Result result;

	// 一部分しか生成されていない状態で
	// JSONを上書きすることを防止する
	if (scene.areaStream.enabled)
	{
		result.valid = false;

		result.message =
			"エリアストリーミング中は保存できません。"
			"編集モードで保存してください。";

		return result;
	}


	nlohmann::ordered_json objects = nlohmann::ordered_json::array();
	for (const auto& objPtr : scene.GetObjects())
	{
		const GameObject& obj = *objPtr;

		if (!obj.IsLayoutObject() || scene.IsPendingDestroy(&obj))
		{
			continue;
		}

		objects.push_back(BuildObjectEntry(obj));
	}

	const nlohmann::ordered_json stage = BuildStageJson(scene);

	std::string text = "{\n";
	text += " \"version\": " + std::to_string(LAYOUT_VERSION) + ",\n";
	text += " \"scene\": " + nlohmann::ordered_json(sceneName).dump() + ",\n";
	text += " \"objects\": [\n";
	for (size_t i = 0; i < objects.size(); i++)
	{
		text += "  " + objects[i].dump();
		if (i + 1 < objects.size())
		{
			text += ",\n";
		}
		else
		{
			text += "\n";
		}
	}
	text += "  ],\n";

	if (!stage["backgrounds"].empty())
	{
		text += " \"backgrounds\": " + stage["backgrounds"].dump() + ",\n";
	}

	text += " \"hud\": " + stage["hud"].dump() + ",\n";

	// カメラのエリアを保存する。1 行に 1 つ（差分が読みやすいように）
	const nlohmann::ordered_json& areas = stage["areas"];
	text += " \"areas\": [\n";
	for (size_t i = 0; i < areas.size(); i++)
	{
		text += "  " + areas[i].dump();
		text += (i + 1 < areas.size()) ? ",\n" : "\n";
	}
	text += "  ]\n}\n";

	const std::filesystem::path path = GetPath(sceneName);
	std::error_code errCode;
	std::filesystem::create_directories(path.parent_path(), errCode);

	std::filesystem::path tempPath = path;
	tempPath += ".tmp";
	{
		std::ofstream out(tempPath, std::ios::binary | std::ios::trunc);
		if (!out)
		{
			result.valid = false;
			result.message = "保存失敗：" + path.string() + "を開けません";
			return result;
		}
		out << text;
		if (!out)
		{
			result.valid = false;
			result.message = "保存失敗：書き込みエラー";
			return result;
		}
	}
	std::filesystem::rename(tempPath, path, errCode);
	if (errCode)
	{
		std::filesystem::remove(tempPath, errCode);
		result.valid = false;
		result.message = "保存失敗：" + path.string() + " を置き換えられません";
		return result;
	}

	result.fileFound = true;
	result.objectCount = static_cast<int>(objects.size());
	result.message = "保存しました：" + std::to_string(result.objectCount) + " 個 → " + path.string();
	return result;
}

SceneLayout::Result SceneLayout::Load(Scene& scene, const std::string& sceneName)
{
	Result result;
	std::filesystem::path path = GetPath(sceneName);

	std::error_code errCode;

	// 見た目２以降のファイルがまだ無ければ、見た目１のファイルを読む。
	// 最初は見た目１のステージのコピーから始めて、保存したときに別のファイルにするため
	if (!std::filesystem::exists(path, errCode) && Look::current != 1)
	{
		path = std::string(SCENE_DIR) + sceneName + ".json";
	}

	if (!std::filesystem::exists(path, errCode))
	{
		result.message = "シーンJSONなし(" + path.string() + ")";
		return result;
	}

	result.fileFound = true;
	// ファイルを一度に文字列へ読んでから解析する。
	// ストリームを直接渡すと 1 文字ずつ読み出すことになり、Debug ビルドではそれだけでかなり遅い
	std::string fileText;
	{
		std::ifstream in(path, std::ios::binary);
		fileText.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
	}

	// 解析は Debug ビルドで 250ms ほどかかり、モードの切り替えでいちばん重かった。
	// プレイ → 編集 ではファイルは変わっていない（プレイ中は保存しない）し、
	// 編集 → プレイ でも何も変えていなければ同じ中身なので、前回と同じ中身なら解析し直さない
	static std::filesystem::path cachedPath;
	static std::string cachedText;
	static nlohmann::ordered_json cachedRoot;

	if (path != cachedPath || fileText != cachedText)
	{
		cachedRoot = nlohmann::ordered_json::parse(fileText, nullptr, false, true);
		cachedPath = path;
		cachedText = std::move(fileText);
	}
	const nlohmann::ordered_json& root = cachedRoot;
	if (root.is_discarded() || !root.is_object())
	{
		result.valid = false;
		result.message = "読み込み失敗：JSON の形式が不正です（" + path.string() + "）";
		return result;
	}

	ApplyStageJson(scene, root, false);

	const auto objectsIt = root.find("objects"); // iterator
	if (objectsIt == root.end() || !objectsIt->is_array())
	{
		result.valid = false;
		result.message = "読み込み失敗：\"objects\" 配列がありません";
		return result;
	}

	const PrefabRegistry& registry = PrefabRegistry::Instance();

	// エリア管理情報を初期化
	scene.areaStream = AreaStreamingSystem{};

	// プレイヤーが存在するステージだけを対象にする
	const bool hasPlayer = std::ranges::any_of(
		*objectsIt,
		[&registry](const nlohmann::ordered_json& entry)
		{
			if (!entry.is_object())
			{
				return false;
			}

			const auto it = entry.find("prefab");

			return it != entry.end() &&
				it->is_string() &&
				it->get<std::string>() == "player" &&
				registry.Find("player") != nullptr;
		});

	scene.areaStream.enabled =
		sceneName == "Game" &&
		!SceneLayout::isEditMode &&
		StageAreas::Count() > 0 &&
		hasPlayer;

	for (const nlohmann::ordered_json& entry : *objectsIt)
	{
		if (!entry.is_object())
		{
			result.skippedCount += 1;
			continue;
		}

		const auto prefabIt = entry.find("prefab");
		if (prefabIt == entry.end() || !prefabIt->is_string())
		{
			result.skippedCount += 1;
			continue;
		}

		// 未登録のプレハブ（名前変更・削除された等）は assert させずに飛ばす
		const std::string prefab = prefabIt->get<std::string>();
		if (!registry.Find(prefab))
		{
			result.skippedCount += 1;
			continue;
		}

		DirectX::XMFLOAT3 pos = { 0.f, 0.f, 1.f };
		if (const auto it = entry.find("position"); it != entry.end())
		{
			JsonToFloat3(*it, pos);
		}
		// プレイヤー以外は配置情報だけ登録する
		if (scene.areaStream.enabled &&
			prefab != "player")
		{
			scene.areaStream.RegisterObject(
				prefab,
				pos,
				entry);

			// 有効な配置データの件数
			result.objectCount += 1;

			continue;
		}

		// プレイヤーまたは編集モード中のオブジェクト
		GameObject* obj =
			scene.InstantiateAsLayout(prefab, pos);

		if (obj == nullptr)
		{
			result.skippedCount += 1;
			continue;
		}

		ApplyObjectEntry(obj, entry);

		// プレイヤーのIDを登録する
		if (scene.areaStream.enabled &&
			prefab == "player")
		{
			scene.areaStream.playerId =
				obj->GetInstanceId();
		}

		result.objectCount += 1;
	}

	// 初回の読み込み
	if (scene.areaStream.enabled)
	{
		scene.FlushPending();

		scene.areaStream.PrepareTerrain();

		// 開始位置が区画外でも初回判定を必ず行う
		scene.areaStream.RequestReset();

		scene.areaStream.Update(scene);
	}

	result.message = "読み込み：" + std::to_string(result.objectCount) + "　個";
	if (result.skippedCount > 0)
	{
		result.message += "（" + std::to_string(result.skippedCount) + "　個スキップ：未登録プレハブ）";
	}
	return result;
}

std::string SceneLayout::SaveObjectText(const GameObject& obj)
{
	return BuildObjectEntry(obj).dump();
}

// BuildObjectEntry が名前・位置・回転・大きさのほかに書き出すものと、同じ並びにしておくこと。
// 設定を足したらここにも足す（足し忘れると、その設定の変更を「戻る」で戻せない）
bool SceneLayout::HasObjectSettings(const GameObject& obj)
{
	if (const BoxCollider2D* col = obj.GetComponent<BoxCollider2D>(); col && col->IsShapeModified())
	{
		return true;
	}

	return obj.GetComponent<PlayerController>() != nullptr ||
		obj.GetComponent<FallingFloorComponent>() != nullptr ||
		obj.GetComponent<SpringComponent>() != nullptr ||
		obj.GetComponent<SpikeTrapComponent>() != nullptr ||
		obj.GetComponent<WarpComponent>() != nullptr ||
		obj.GetComponent<StartPointComponent>() != nullptr ||
		obj.GetComponent<GoalComponent>() != nullptr ||
		obj.GetComponent<TutorialSignComponent>() != nullptr;
}

void SceneLayout::ApplyObjectText(GameObject& obj, const std::string& text)
{
	const nlohmann::ordered_json entry = nlohmann::ordered_json::parse(text, nullptr, false);

	if (entry.is_object())
	{
		ApplyObjectEntry(&obj, entry);
	}
}

std::string SceneLayout::SaveStageText(const Scene& scene)
{
	return BuildStageJson(scene).dump();
}

void SceneLayout::ApplyStageText(Scene& scene, const std::string& text)
{
	const nlohmann::ordered_json root = nlohmann::ordered_json::parse(text, nullptr, false);

	if (root.is_object())
	{
		ApplyStageJson(scene, root, true);
	}
}
