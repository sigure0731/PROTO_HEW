#pragma once

#include <algorithm>
#include <cmath>
#include <imgui.h>
#include "MonoBehavior.h"
#include "WindowSettings.h"
#include "Window.h"
#include "Win.h"

class RetryTransitionComponent :public MonoBehavior 
{
public:
	enum class State
	{
		IDLE,
		CLOSING,
		HOLD,      // 真っ暗なまま少し止める
		OPENING
	};

	// 円の中心。クライアント領域に対する割合（0〜1）。
	// 画面中央ではなくプレイヤーの位置を中心にするために使う
	void SetCenterRatio(const float x, const float y)
	{
		centerRatioX = std::clamp(x, -1.0f, 2.0f);
		centerRatioY = std::clamp(y, -1.0f, 2.0f);
	}

	void Begin()
	{
		if (state != State::IDLE)
		{
			return;
		}

		state = State::CLOSING;
		timer = 0.0f;
	}

	void Update(float deltaTime) override
	{
		if (state == State::IDLE)
		{
			return;
		}

		timer += deltaTime;

		const float limit =
			state == State::HOLD ? holdDuration : transitionDuration;

		if (timer < limit)
		{
			return;
		}

		timer = 0.0f;

		if (state == State::CLOSING)
		{
			// 真っ暗になった瞬間に復帰させる。
			// 円が開くときには、もう復帰地点が中心になっている
			state = State::HOLD;
			respawnRequested = true;
		}
		else if (state == State::HOLD)
		{
			state = State::OPENING;
		}
		else
		{
			state = State::IDLE;
		}
	}
	
	bool IsRunning() const
	{
		return state != State::IDLE;
	}

	bool ConsumeRespawnRequest()
	{
		const bool requested = respawnRequested;
		respawnRequested = false;
		return requested;
	}

	void Draw() const
	{
		if (state == State::IDLE)
		{
			return;
		}

		// ImGuiのメインウィンドウに対応するHWNDを取得する。
		ImGuiViewport* viewport = ImGui::GetMainViewport();
		if (viewport == nullptr || viewport->PlatformHandleRaw == nullptr)
		{
			return;
		}

		const HWND windowHandle =
			static_cast<HWND>(viewport->PlatformHandleRaw);

		// タイトルバーを除いた、ゲームの描画領域を取得する。
		RECT clientRect{};
		if (!GetClientRect(windowHandle, &clientRect))
		{
			return;
		}

		const float width =
			static_cast<float>(clientRect.right - clientRect.left);
		const float height =
			static_cast<float>(clientRect.bottom - clientRect.top);

		if (width <= 0.0f || height <= 0.0f)
		{
			return;
		}

		// 円の中心を、指定された割合の位置にする。
		const ImVec2 topLeft = viewport->Pos;
		const ImVec2 bottomRight{
			topLeft.x + width,
			topLeft.y + height
		};
		const ImVec2 center{
			topLeft.x + width * centerRatioX,
			topLeft.y + height * centerRatioY
		};

		// 中心がどこにあっても四隅を覆えるだけの半径を取る。
		// 画面中央から外れるほど、必要な半径は大きくなる
		const float farX =
			(std::max)(centerRatioX, 1.0f - centerRatioX) * width;
		const float farY =
			(std::max)(centerRatioY, 1.0f - centerRatioY) * height;

		const float outerRadius =
			static_cast<float>(std::sqrt(
				static_cast<double>(farX * farX + farY * farY)))
			+ 4.0f;

		// アニメーションの進行度を0～1にし、動きをなめらかにする。
		float progress = std::clamp(
			timer / transitionDuration,
			0.0f,
			1.0f);

		progress = progress * progress * (3.0f - 2.0f * progress);

		// 暗転時は円を縮め、復帰時は円を広げる。真っ暗な間は閉じたまま
		float openRadius = outerRadius * progress;

		if (state == State::CLOSING)
		{
			openRadius = outerRadius * (1.0f - progress);
		}
		else if (state == State::HOLD)
		{
			openRadius = 0.0f;
		}

		ImDrawList* drawList = ImGui::GetForegroundDrawList();

		// トランジションをクライアント領域内に描画する。
		drawList->PushClipRect(topLeft, bottomRight, false);

		constexpr int segmentCount = 128;
		constexpr float pi = 3.14159265f;
		const ImU32 transitionColor = IM_COL32(0, 0, 0, 255);

		// 円周を細かい扇形に分け、円の外側を塗る。
		for (int i = 0; i < segmentCount; ++i)
		{
			const float angleA =
				2.0f * pi * static_cast<float>(i)
				/ static_cast<float>(segmentCount);

			const float angleB =
				2.0f * pi * static_cast<float>(i + 1)
				/ static_cast<float>(segmentCount);

			const float cosA = std::cos(angleA);
			const float sinA = std::sin(angleA);
			const float cosB = std::cos(angleB);
			const float sinB = std::sin(angleB);

			const ImVec2 innerA{
				center.x + cosA * openRadius,
				center.y + sinA * openRadius
			};

			const ImVec2 outerA{
				center.x + cosA * outerRadius,
				center.y + sinA * outerRadius
			};

			const ImVec2 outerB{
				center.x + cosB * outerRadius,
				center.y + sinB * outerRadius
			};

			const ImVec2 innerB{
				center.x + cosB * openRadius,
				center.y + sinB * openRadius
			};

			drawList->AddQuadFilled(
				innerA,
				outerA,
				outerB,
				innerB,
				transitionColor);
		}

		drawList->PopClipRect();
	}

private:
	State state = State::IDLE;
	float timer = 0.0f;
	float transitionDuration = 0.45f;

	// 真っ暗なまま止める時間
	float holdDuration = 0.18f;

	// 円の中心（クライアント領域に対する割合）
	float centerRatioX = 0.5f;
	float centerRatioY = 0.5f;

	bool respawnRequested = false;
};