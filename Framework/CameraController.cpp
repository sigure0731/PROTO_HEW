#include "CameraController.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "Camera2D.h"
#include "GameObject.h"
#include "WindowSettings.h"
#include "StageLayout.h"
#include "StageAreas.h"

namespace
{
	struct Room
	{
		float minX;
		float maxX;
		float minY;
		float maxY;
	};

	// 編集モードで作ったエリアがあればそれを使い、
	// 無ければ従来どおり背景画像の範囲を部屋として使う。
	int GetRoomCount()
	{
		if (!StageAreas::areas.empty())
		{
			return StageAreas::Count();
		}

		return StageLayout::imageCount;
	}

	// その部屋でカメラが動ける範囲
	Room GetRoom(int roomIndex)
	{
		if (!StageAreas::areas.empty())
		{
			const StageAreas::Area& area = StageAreas::areas[roomIndex];

			return
			{
				area.CameraMinX(),
				area.CameraMaxX(),
				area.CameraMinY(),
				area.CameraMaxY()
			};
		}

		const StageLayout::ImageData& image =
			StageLayout::images[roomIndex];

		return
		{
			image.centerX - image.width * 0.5f - image.cameraLeftExtension,
			image.centerX + image.width * 0.5f + image.cameraRightExtension,
			image.centerY - image.height * 0.5f - image.cameraBottomExtension,
			image.centerY + image.height * 0.5f + image.cameraTopExtension
		};
	}

	float ClampAxis(
		float value,
		float minimum,
		float maximum,
		float viewSize)
	{
		// 部屋が画面より小さい場合は、その軸の中央に固定する。
		if (maximum - minimum <= viewSize)
		{
			return (minimum + maximum) * 0.5f;
		}

		// 画面が部屋の外へはみ出さない範囲にカメラ位置を収める。
		return std::clamp(
			value,
			minimum + viewSize * 0.5f,
			maximum - viewSize * 0.5f);
	}
}

CameraController::ScreenRect CameraController::GetGameplayScreenRect()
{
	constexpr float windowWidth = static_cast<float>(WIN_WIDTH);
	constexpr float windowHeight = static_cast<float>(WIN_HEIGHT);

	const float aspect = GetGameplayAspect();

	// ウィンドウより横長なら横いっぱい（上下に帯）、縦長なら縦いっぱい（左右に帯）
	float width = windowWidth;
	float height = windowWidth / aspect;

	if (height > windowHeight)
	{
		height = windowHeight;
		width = windowHeight * aspect;
	}

	return
	{
		(windowWidth - width) * 0.5f,
		(windowHeight - height) * 0.5f,
		width,
		height
	};
}

float CameraController::GetGameplayAspect()
{
	// 0 マスで割らないように、ありえる範囲に収めてから割る
	const int cellsX = std::clamp(gameplayCellsX, minCells, maxCells);
	const int cellsY = std::clamp(gameplayCellsY, minCells, maxCells);
	return static_cast<float>(cellsX) / static_cast<float>(cellsY);
}

DirectX::XMFLOAT2 CameraController::GetGameplayViewSize()
{
	// 映る広さはマス数そのもの。画面の四角形は同じ縦横比なので、絵は縦横同じ倍率で拡大される
	return
	{
		static_cast<float>(std::clamp(gameplayCellsX, minCells, maxCells)) * cellSize,
		static_cast<float>(std::clamp(gameplayCellsY, minCells, maxCells)) * cellSize
	};
}

float CameraController::GetGameplayViewRange()
{
	const ScreenRect rect = GetGameplayScreenRect();
	return GetGameplayViewSize().y / rect.height;
}

void CameraController::Awake()
{
	MonoBehavior::Awake();
	camera = &owner->GetContext().camera;

	//viewWidth = static_cast<float>(WIN_WIDTH);
	//viewHeight = static_cast<float>(WIN_HEIGHT);

	// ズーム後に画面へ映るワールドサイズを計算する。
	const DirectX::XMFLOAT2 viewSize = GetGameplayViewSize();
	viewWidth = viewSize.x;
	viewHeight = viewSize.y;

	//開始時はカメラをプレイヤーに合わせる
	SnapToTarget();
}

int CameraController::FindRoom(const DirectX::XMFLOAT3& position) const
{
	// 編集モードで作ったエリアがあるときは、区画そのもので判定する。
	// カメラが動ける範囲は区画より広いことがあるので、ここには使わない
	if (!StageAreas::areas.empty())
	{
		return StageAreas::FindIndex(position.x, position.y);
	}

	for (int i = 0;i < GetRoomCount();++i)
	{
		const Room room = GetRoom(i);

		//共有する教会で所属する部屋が重ならないようにする
		if (position.x >= room.minX && position.x < room.maxX && position.y >= room.minY && position.y < room.maxY)
		{
			return i;
		}
	}

	return -1;
}

DirectX::XMFLOAT2 CameraController::ClampToRoom(
	DirectX::XMFLOAT2 position,
	int roomIndex) const
{
	// エリアが 1 つも無いときは制限しない
	if (roomIndex < 0 || roomIndex >= GetRoomCount())
	{
		return position;
	}

	const Room room = GetRoom(roomIndex);

	return
	{
		ClampAxis(position.x, room.minX, room.maxX, viewWidth),
		ClampAxis(position.y, room.minY, room.maxY, viewHeight)
	};
}
void CameraController::LateUpdate(float deltaTime)
{
	if (camera == nullptr)
	{
		return;
	}

	// 編集モードで表示範囲を変えられるので、毎フレーム計算し直す
	const DirectX::XMFLOAT2 viewSize = GetGameplayViewSize();
	viewWidth = viewSize.x;
	viewHeight = viewSize.y;

	const auto playerPosition = owner->GetTransform()->GetPosition();
	const float dt = (std::max)(0.0f, deltaTime);

	// エリアが 1 つも無いときは、ただプレイヤーを追いかける
	if (GetRoomCount() == 0)
	{
		const auto current = camera->GetPosition();
		const float amount = 1.0f - std::exp(-followSharpness * dt);

		camera->SetPosition(
			{
				current.x + (playerPosition.x - current.x) * amount,
				current.y + (playerPosition.y - current.y) * amount
			});

		currentRoom = -1;
		isTransitioning = false;
		return;
	}

	if (currentRoom < 0)
	{
		SnapToTarget();
		return;
	}

	if (!isTransitioning)
	{
		const int nextRoom = FindRoom(playerPosition);

		// 未配置の領域に出た場合は現在の部屋を維持する。
		if (nextRoom >= 0 && nextRoom != currentRoom)
		{
			transitionStart = camera->GetPosition();
			currentRoom = nextRoom;

			transitionTarget = ClampToRoom(
				{ playerPosition.x, playerPosition.y },
				currentRoom);

			// 上下の移動は、スクロールさせずにその場で切り替える。
			// 縦のスクロールは落下中・上昇中に画面が遅れてついてくる形になり、
			// 着地先や次の足場が見えないまま動くことになるため。
			// 横と縦が混ざるときは、動く量の多いほうを向きとみなす
			const float moveX = std::abs(transitionTarget.x - transitionStart.x);
			const float moveY = std::abs(transitionTarget.y - transitionStart.y);

			if (moveY > moveX)
			{
				camera->SetPosition(transitionTarget);
				return;
			}

			transitionTimer = 0.0f;
			isTransitioning = true;
		}
	}

	if (isTransitioning)
	{
		// 切り替え中は通常の追従処理を実行しない。
		if (transitionDuration <= 0.0f)
		{
			camera->SetPosition(transitionTarget);
			isTransitioning = false;
			return;
		}

		transitionTimer = (std::min)(
			transitionTimer + dt, transitionDuration);

		float progress = transitionTimer / transitionDuration;

		// スクロール開始・終了を滑らかにする。
		progress = progress * progress * (3.0f - 2.0f * progress);

		camera->SetPosition(
			{
				transitionStart.x +
					(transitionTarget.x - transitionStart.x) * progress,
				transitionStart.y +
					(transitionTarget.y - transitionStart.y) * progress
			});

		if (transitionTimer >= transitionDuration)
		{
			camera->SetPosition(transitionTarget);
			isTransitioning = false;
		}

		return;
	}

	// 通常時は、現在の部屋の中だけでプレイヤーを追う。
	const auto target = ClampToRoom(
		{ playerPosition.x, playerPosition.y },
		currentRoom);

	const auto current = camera->GetPosition();
	const float amount = 1.0f - std::exp(-followSharpness * dt);

	camera->SetPosition(ClampToRoom(
		{
			current.x + (target.x - current.x) * amount,
			current.y + (target.y - current.y) * amount
		}, currentRoom));
}

void CameraController::SnapToTarget()
{
	if (camera == nullptr)
	{
		return;
	}

	const auto position = owner->GetTransform()->GetPosition();

	// エリアが 1 つも無いときはプレイヤーの位置へ合わせるだけ
	if (GetRoomCount() == 0)
	{
		currentRoom = -1;
		camera->SetPosition({ position.x, position.y });
		transitionStart = { position.x, position.y };
		transitionTarget = transitionStart;
		transitionTimer = 0.0f;
		isTransitioning = false;
		return;
	}

	currentRoom = FindRoom(position);

	//復帰位置が部屋の外なら、一番近い部屋へ
	if (currentRoom < 0)
	{
		float nearestDistance = (std::numeric_limits<float>::max)();

		for (int i = 0;i < GetRoomCount();++i)
		{
			const Room room = GetRoom(i);
			
			const float dx = position.x - std::clamp(position.x, room.minX, room.maxX);

			const float dy = position.y - std::clamp(position.y, room.minY, room.maxY);

			const float distance = dx * dx + dy * dy;

			if (distance < nearestDistance)
			{
				nearestDistance = distance;
				currentRoom = i;
			}
		}
	}

	const auto target = ClampToRoom({ position.x,position.y }, currentRoom);

	camera->SetPosition(target);

	transitionStart = target;
	transitionTarget = target;
	transitionTimer = 0.0f;
	isTransitioning = false;
}