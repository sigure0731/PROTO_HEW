#pragma once

#include "Win.h"

#include <Xinput.h>

#include <cmath>

#pragma comment(lib, "xinput.lib")

// Xbox コントローラー（XInput）の入力。
// 1 フレームに 1 回 Update() を呼ぶと、押した瞬間も取れる。
//
// 対応の割り当て
//   移動            左スティック / 十字キー
//   ジャンプ・壁キック  A
//   ダッシュ          X / RB / RT
//   スライディング      B / 下入力
//   決定・リトライ      A / START
class Gamepad
{
public:
	static Gamepad& Get()
	{
		static Gamepad instance;
		return instance;
	}

	// 1 フレームに 1 回呼ぶ
	void Update()
	{
		previousButtons = currentButtons;
		previousAxisX = axisX;
		previousAxisY = axisY;
		previousRightTrigger = rightTrigger;

		XINPUT_STATE state = {};

		// 1 台目だけを見る
		isConnected = XInputGetState(0, &state) == ERROR_SUCCESS;

		if (!isConnected)
		{
			currentButtons = 0;
			axisX = 0.f;
			axisY = 0.f;
			leftTrigger = 0.f;
			rightTrigger = 0.f;
			return;
		}

		currentButtons = state.Gamepad.wButtons;

		axisX = ApplyDeadZone(state.Gamepad.sThumbLX);
		axisY = ApplyDeadZone(state.Gamepad.sThumbLY);

		leftTrigger =
			static_cast<float>(state.Gamepad.bLeftTrigger) / 255.f;

		rightTrigger =
			static_cast<float>(state.Gamepad.bRightTrigger) / 255.f;
	}

	bool IsConnected() const
	{
		return isConnected;
	}

	// 押している間
	bool IsPressed(WORD button) const
	{
		return (currentButtons & button) != 0;
	}

	// 押した瞬間
	bool IsTriggered(WORD button) const
	{
		return (currentButtons & button) != 0 &&
			(previousButtons & button) == 0;
	}

	// どれかのボタンをこのフレームで押したか（クリア演出の早送りなど「何か押したら」用）
	bool AnyButtonTriggered() const
	{
		return (currentButtons & ~previousButtons) != 0;
	}

	float GetAxisX() const { return axisX; }
	float GetAxisY() const { return axisY; }
	float GetLeftTrigger() const { return leftTrigger; }
	float GetRightTrigger() const { return rightTrigger; }

	// --- 方向。スティックと十字キーのどちらでも効く ---

	bool IsLeftPressed() const
	{
		return axisX <= -stickThreshold ||
			IsPressed(XINPUT_GAMEPAD_DPAD_LEFT);
	}

	bool IsRightPressed() const
	{
		return axisX >= stickThreshold ||
			IsPressed(XINPUT_GAMEPAD_DPAD_RIGHT);
	}

	bool IsDownPressed() const
	{
		return axisY <= -stickThreshold ||
			IsPressed(XINPUT_GAMEPAD_DPAD_DOWN);
	}

	bool IsUpPressed() const
	{
		return axisY >= stickThreshold ||
			IsPressed(XINPUT_GAMEPAD_DPAD_UP);
	}

	// 下へ倒した瞬間（十字キーを含む）
	bool IsDownTriggered() const
	{
		const bool stickDown =
			axisY <= -stickThreshold && previousAxisY > -stickThreshold;

		return stickDown || IsTriggered(XINPUT_GAMEPAD_DPAD_DOWN);
	}

	// --- ゲーム側の操作にまとめたもの ---

	// ジャンプ・壁キック
	bool IsJumpPressed() const
	{
		return IsPressed(XINPUT_GAMEPAD_A);
	}

	bool IsJumpTriggered() const
	{
		return IsTriggered(XINPUT_GAMEPAD_A);
	}

	// ダッシュ
	bool IsDashPressed() const
	{
		return IsPressed(XINPUT_GAMEPAD_X) ||
			IsPressed(XINPUT_GAMEPAD_RIGHT_SHOULDER) ||
			rightTrigger >= triggerThreshold;
	}

	bool IsDashTriggered() const
	{
		const bool triggerPulled =
			rightTrigger >= triggerThreshold &&
			previousRightTrigger < triggerThreshold;

		return IsTriggered(XINPUT_GAMEPAD_X) ||
			IsTriggered(XINPUT_GAMEPAD_RIGHT_SHOULDER) ||
			triggerPulled;
	}

	// スライディング
	bool IsSlideTriggered() const
	{
		return IsTriggered(XINPUT_GAMEPAD_B) || IsDownTriggered();
	}

	// 決定・リトライ
	bool IsConfirmTriggered() const
	{
		return IsTriggered(XINPUT_GAMEPAD_A) ||
			IsTriggered(XINPUT_GAMEPAD_START);
	}

private:
	Gamepad() = default;

	// スティックの遊び。これ以下は 0 として扱う
	static constexpr float deadZone = 0.28f;

	// 方向キーとして扱うときのしきい値
	static constexpr float stickThreshold = 0.45f;

	// トリガーを押したとみなすしきい値
	static constexpr float triggerThreshold = 0.5f;

	static float ApplyDeadZone(SHORT value)
	{
		float result = static_cast<float>(value) / 32767.f;

		if (result > 1.f)
		{
			result = 1.f;
		}
		else if (result < -1.f)
		{
			result = -1.f;
		}

		if (result > -deadZone && result < deadZone)
		{
			return 0.f;
		}

		// 遊びの分を詰めて、0 から滑らかに増えるようにする
		const float sign = result > 0.f ? 1.f : -1.f;

		return sign * (std::abs(result) - deadZone) / (1.f - deadZone);
	}

	bool isConnected = false;

	WORD currentButtons = 0;
	WORD previousButtons = 0;

	float axisX = 0.f;
	float axisY = 0.f;
	float previousAxisX = 0.f;
	float previousAxisY = 0.f;

	float leftTrigger = 0.f;
	float rightTrigger = 0.f;
	float previousRightTrigger = 0.f;
};
