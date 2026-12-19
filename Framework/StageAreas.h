#pragma once

#include <string>
#include <vector>

// エリア：ステージを区切った、画面一枚分くらいの区画（仕様書 第12章）
// プレイヤーがどの区画に居るかでカメラの担当エリアが決まり、
// 境を越えるとカメラが次のエリアへ移る。
//
// 「カメラが動ける範囲」は区画ごとのデータとして別に持つ。
// 既定では区画と同じで、外へ広げたいときだけ広げ幅を入れる。
namespace StageAreas
{
	struct Area
	{
		std::string name = "Area";

		// 区画そのものの範囲（ワールド座標）
		float minX = 0.0f;
		float maxX = 0.0f;
		float minY = 0.0f;
		float maxY = 0.0f;

		// カメラが動ける範囲を区画から外へ広げる量
		float cameraLeft = 0.0f;
		float cameraRight = 0.0f;
		float cameraBottom = 0.0f;
		float cameraTop = 0.0f;

		float Width() const { return maxX - minX; }
		float Height() const { return maxY - minY; }

		// 区画の中に居るか（どのエリアを担当にするかの判定）
		bool Contains(float x, float y) const
		{
			return x >= minX && x < maxX && y >= minY && y < maxY;
		}

		// カメラが動ける範囲
		float CameraMinX() const { return minX - cameraLeft; }
		float CameraMaxX() const { return maxX + cameraRight; }
		float CameraMinY() const { return minY - cameraBottom; }
		float CameraMaxY() const { return maxY + cameraTop; }

		bool HasCameraExtension() const
		{
			return cameraLeft != 0.0f || cameraRight != 0.0f ||
				cameraBottom != 0.0f || cameraTop != 0.0f;
		}
	};

	// 読み込んだエリアの一覧。空ならカメラは自由に追従する
	inline std::vector<Area> areas;

	inline int Count()
	{
		return static_cast<int>(areas.size());
	}

	// その位置が入っている区画を探す（無ければ -1）
	inline int FindIndex(float x, float y)
	{
		for (int i = 0; i < Count(); ++i)
		{
			if (areas[i].Contains(x, y))
			{
				return i;
			}
		}

		return -1;
	}
}
