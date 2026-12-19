#pragma once

#include <algorithm>
#include <chrono>
#include <cmath>
#include <imgui.h>

#include "CameraController.h"
#include "GameObject.h"
#include "MonoBehavior.h"
#include "ObjectTags.h"
#include "PlayerController.h"
#include "Win.h"
#include "WindowSettings.h"

// ゴール。プレイヤーが触れると「CLEAR!」を出し、そのあと暗転して
// 対応づけたスタート地点（StartPointComponent）へ飛ばす。
//
// 以前はタイトルへ戻していたが、ステージを続けて遊べるよう、スタート地点へ戻す形に変えた。
// 行き先は番号（targetStartId）で持つ。スタート地点の旗の番号と同じものへ飛ぶ
class GoalComponent :public MonoBehavior
{
public:
	// 飛ぶ先のスタート地点の番号。編集モードのインスペクターで選び、シーンの JSON に保存する
	int targetStartId = 1;

	void OnCollisionEnter2D(const GameObject& other)override
	{
		TryClear(other);
	}

	// 最初から重なっていた（ゴールの上に開始位置がある）ときも反応するように
	void OnCollisionStay2D(const GameObject& other)override
	{
		TryClear(other);
	}

	// クリアの画面演出（閃光・光の筋・帯・「CLEAR!」・きらめき）。GameScene::OnDrawUI から毎フレーム呼ぶ。
	//
	// 以前は TextRenderer で「CLEAR!」を 1 行出すだけで、地味で気づきにくかった。
	// 帯や光の筋は TextRenderer では描けず、ImGui は TextRenderer より後に描かれるので、
	// 文字も含めて全部 ImGui の一番手前のリストに描く（暗転の円と同じ描き方）。
	// 暗転の円（RetryTransitionComponent::Draw）より先に呼ぶので、円が閉じると上から隠れる
	static void DrawClearEffect()
	{
		const double elapsed = Now() - clearStartTime;

		if (clearStartTime <= 0.0 || elapsed < 0.0 || elapsed > messageDuration)
		{
			return;
		}

		ImGuiViewport* viewport = ImGui::GetMainViewport();

		if (viewport == nullptr || viewport->PlatformHandleRaw == nullptr)
		{
			return;
		}

		RECT clientRect{};

		if (!GetClientRect(static_cast<HWND>(viewport->PlatformHandleRaw), &clientRect))
		{
			return;
		}

		const float width = static_cast<float>(clientRect.right - clientRect.left);
		const float height = static_cast<float>(clientRect.bottom - clientRect.top);

		if (width <= 0.f || height <= 0.f)
		{
			return;
		}

		const float time = static_cast<float>(elapsed);

		// プレイ中は縦横比に合わせて左右（か上下）に黒い帯が入るので、
		// ウィンドウ全体ではなくゲーム画面の中に収める。でないと文字が画面の真ん中からずれる。
		// 四角は論理ピクセル（WIN_WIDTH × WIN_HEIGHT）なので、実際のウィンドウの大きさへ直す
		const CameraController::ScreenRect gameRect = CameraController::GetGameplayScreenRect();
		const float toPixelX = width / static_cast<float>(WIN_WIDTH);
		const float toPixelY = height / static_cast<float>(WIN_HEIGHT);

		const ImVec2 origin = {
			viewport->Pos.x + gameRect.x * toPixelX,
			viewport->Pos.y + gameRect.y * toPixelY
		};
		const float gameWidth = gameRect.width * toPixelX;
		const float gameHeight = gameRect.height * toPixelY;

		ImDrawList* drawList = ImGui::GetForegroundDrawList();
		drawList->PushClipRect(origin, { origin.x + gameWidth, origin.y + gameHeight }, false);

		// 最後の 0.3 秒で全体を薄くする（暗転の円が閉じきる前に消え始める）
		const float fadeOut = Clamp01((static_cast<float>(messageDuration) - time) / 0.3f);

		// 文字の真ん中。画面の上から 3 割ほど（プレイヤーに重ならない高さ）。
		// 大きさは画面の高さに合わせる。ウィンドウの大きさが変わっても見た目の割合が同じになる
		const ImVec2 center = { origin.x + gameWidth * 0.5f, origin.y + gameHeight * 0.3f };
		const float letterSize = gameHeight * 0.17f;

		DrawRays(*drawList, center, std::hypot(gameWidth, gameHeight), time, fadeOut);
		DrawBand(*drawList, origin.x, gameWidth, center.y, letterSize, time, fadeOut);
		const ImVec2 textHalf = DrawLetters(*drawList, center, letterSize, time, fadeOut);
		DrawTwinkles(*drawList, center, textHalf, letterSize, time, fadeOut);

		// 触れた瞬間の白い閃光。一番手前に重ね、0.3 秒で消す
		const float flash = 1.f - Clamp01(time / 0.3f);

		if (flash > 0.f)
		{
			drawList->AddRectFilled(
				origin, { origin.x + gameWidth, origin.y + gameHeight },
				ToColor(1.f, 1.f, 1.f, 0.75f * flash * flash));
		}

		drawList->PopClipRect();
	}

	// キーで早送りしたとき、演出の時刻をクリア演出の終わりまで進める。
	// 残りは暗転の閉じる 0.45 秒だけになり、暗転と一緒に薄くなって消える
	static void SkipClearEffect()
	{
		clearStartTime = (std::min)(clearStartTime, Now() - static_cast<double>(PlayerController::goalClearDuration));
	}

private:
	// 文字を出しておく時間。暗転が閉じきるまで（クリア演出 + 暗転の閉じる時間 0.45 秒）出しておく
	static constexpr double messageDuration = PlayerController::goalClearDuration + 0.45;

	void TryClear(const GameObject& other)
	{
		if (other.GetTag() != ObjectTag::PLAYER || owner == nullptr)
		{
			return;
		}

		auto* player = const_cast<PlayerController*>(other.GetComponent<PlayerController>());

		// 演出中や暗転中にまた触れても始め直さない。
		// 飛んだあとは旗の前にいるので、もう一度ゴールまで来れば何度でもクリアできる
		if (player == nullptr || player->IsGoalClearing())
		{
			return;
		}

		player->BeginGoalClear(targetStartId);

		if (player->IsGoalClearing())
		{
			clearStartTime = Now();
		}
	}

	// 文字の表示はゴールごとの Update ではなく時刻で数える（DashOrbComponent と同じ）
	static double Now()
	{
		using namespace std::chrono;
		return duration<double>(steady_clock::now().time_since_epoch()).count();
	}

	static inline double clearStartTime = 0.0;

	// ------------------------------------------------ 画面演出の部品
	static float Clamp01(const float value)
	{
		return std::clamp(value, 0.f, 1.f);
	}

	static float EaseOutCubic(const float p)
	{
		const float inv = 1.f - p;
		return 1.f - inv * inv * inv;
	}

	// 行き過ぎてから戻る動き。上から落ちてきた文字が「ドン」と止まって見える
	static float EaseOutBack(const float p)
	{
		constexpr float overshoot = 1.70158f;
		const float q = p - 1.f;
		return 1.f + (overshoot + 1.f) * q * q * q + overshoot * q * q;
	}

	static ImU32 ToColor(const float r, const float g, const float b, const float a)
	{
		return ImGui::ColorConvertFloat4ToU32({ r, g, b, std::clamp(a, 0.f, 1.f) });
	}

	// 文字の後ろでゆっくり回る光の筋
	static void DrawRays(
		ImDrawList& drawList, const ImVec2 center, const float length,
		const float time, const float fadeOut)
	{
		const float alpha = 0.28f * EaseOutCubic(Clamp01(time / 0.35f)) * fadeOut;

		if (alpha <= 0.f)
		{
			return;
		}

		constexpr float pi = 3.14159265f;
		constexpr int rayCount = 14;

		// 筋 1 本の太さは、筋と筋の間の 45%。隙間のほうを広くして、筋に見えるようにする
		constexpr float halfAngle = pi / rayCount * 0.45f;
		const float spin = time * 0.6f;
		const ImU32 color = ToColor(1.f, 0.85f, 0.35f, alpha);

		for (int i = 0; i < rayCount; ++i)
		{
			const float angle = spin + 2.f * pi * static_cast<float>(i) / rayCount;

			drawList.AddTriangleFilled(
				center,
				{ center.x + std::cos(angle - halfAngle) * length, center.y + std::sin(angle - halfAngle) * length },
				{ center.x + std::cos(angle + halfAngle) * length, center.y + std::sin(angle + halfAngle) * length },
				color);
		}
	}

	// 文字の後ろの横長の帯。上下に開いて出てくる
	static void DrawBand(
		ImDrawList& drawList, const float left, const float width,
		const float centerY, const float letterSize, const float time, const float fadeOut)
	{
		const float halfHeight = letterSize * 0.75f * EaseOutCubic(Clamp01((time - 0.05f) / 0.22f));

		if (halfHeight < 0.5f)
		{
			return;
		}

		const float top = centerY - halfHeight;
		const float bottom = centerY + halfHeight;

		drawList.AddRectFilled({ left, top }, { left + width, bottom }, ToColor(0.f, 0.f, 0.f, 0.55f * fadeOut));

		// 上下のふちに金の線。帯の形をはっきりさせる
		const float lineWidth = (std::max)(2.f, letterSize * 0.04f);
		const ImU32 lineColor = ToColor(1.f, 0.83f, 0.3f, fadeOut);

		drawList.AddRectFilled({ left, top }, { left + width, top + lineWidth }, lineColor);
		drawList.AddRectFilled({ left, bottom - lineWidth }, { left + width, bottom }, lineColor);
	}

	// 「CLEAR!」を 1 文字ずつ上から落とす。返すのは文字全体の大きさの半分（きらめきの置き場所に使う）
	static ImVec2 DrawLetters(
		ImDrawList& drawList, const ImVec2 center, const float letterSize,
		const float time, const float fadeOut)
	{
		static constexpr const char* letters[] = { "C", "L", "E", "A", "R", "!" };
		constexpr int letterCount = static_cast<int>(std::size(letters));

		ImFont* font = ImGui::GetFont();

		if (font == nullptr)
		{
			return { 0.f, 0.f };
		}

		float widths[letterCount] = {};
		const float spacing = letterSize * 0.04f;
		float totalWidth = spacing * static_cast<float>(letterCount - 1);

		for (int i = 0; i < letterCount; ++i)
		{
			widths[i] = font->CalcTextSizeA(letterSize, FLT_MAX, 0.f, letters[i]).x;
			totalWidth += widths[i];
		}

		// ふち取りの太さ。背景がどんな色でも文字が読めるように太めにする
		const float outline = letterSize * 0.06f;

		// 1 文字が落ちてくる時間と、次の文字までの間
		constexpr float dropDuration = 0.28f;
		constexpr float stagger = 0.06f;

		float x = center.x - totalWidth * 0.5f;

		for (int i = 0; i < letterCount; ++i)
		{
			const float start = 0.08f + stagger * static_cast<float>(i);
			const float p = Clamp01((time - start) / dropDuration);
			const float letterX = x;

			x += widths[i] + spacing;

			if (p <= 0.f)
			{
				continue;
			}

			// 着地したあとは、文字ごとに少しずらしてゆらゆら揺らす
			const float landed = time - (start + dropDuration);
			const float bob = landed > 0.f ? std::sin(landed * 6.f + static_cast<float>(i) * 0.8f) * letterSize * 0.03f : 0.f;

			const float drop = (1.f - EaseOutBack(p)) * letterSize * 1.2f;
			const ImVec2 pos = { letterX, center.y - letterSize * 0.5f - drop + bob };

			const float alpha = Clamp01(p * 4.f) * fadeOut;

			// 着地した瞬間は白く光らせ、0.15 秒で金色に戻す
			const float white = landed > 0.f ? 1.f - Clamp01(landed / 0.15f) : 0.f;

			// 影 → ふち → 本体の順に重ねる
			const ImU32 shadowColor = ToColor(0.f, 0.f, 0.f, 0.5f * alpha);
			drawList.AddText(font, letterSize, { pos.x + outline * 1.5f, pos.y + outline * 1.8f }, shadowColor, letters[i]);

			const ImU32 outlineColor = ToColor(0.28f, 0.13f, 0.04f, alpha);
			constexpr int outlineSteps = 12;

			for (int k = 0; k < outlineSteps; ++k)
			{
				const float angle = 6.2831853f * static_cast<float>(k) / outlineSteps;
				drawList.AddText(
					font, letterSize,
					{ pos.x + std::cos(angle) * outline, pos.y + std::sin(angle) * outline },
					outlineColor, letters[i]);
			}

			const ImU32 fillColor = ToColor(
				1.f,
				0.83f + 0.17f * white,
				0.3f + 0.7f * white,
				alpha);

			drawList.AddText(font, letterSize, pos, fillColor, letters[i]);
		}

		return { totalWidth * 0.5f, letterSize * 0.5f };
	}

	// 文字のまわりで瞬く星。文字が出そろってから出す
	static void DrawTwinkles(
		ImDrawList& drawList, const ImVec2 center, const ImVec2 textHalf,
		const float letterSize, const float time, const float fadeOut)
	{
		// 置き場所は文字の箱に対する割合で決め打ちにする。
		// 乱数にすると毎回位置が変わり、文字に重なることがある
		struct Twinkle
		{
			float x;
			float y;
			float phase;
		};

		static constexpr Twinkle twinkles[] = {
			{ -1.12f, -0.9f, 0.0f }, { -0.55f, -1.35f, 1.7f }, { 0.25f, -1.3f, 3.1f },
			{ 0.9f, -1.0f, 4.4f }, { 1.15f, 0.6f, 2.2f }, { 0.6f, 1.25f, 5.3f },
			{ -0.3f, 1.3f, 0.9f }, { -1.0f, 0.95f, 3.8f },
		};

		const float appear = Clamp01((time - 0.45f) / 0.2f) * fadeOut;

		if (appear <= 0.f)
		{
			return;
		}

		for (const Twinkle& twinkle : twinkles)
		{
			const float pulse = std::sin(time * 5.f + twinkle.phase);

			if (pulse <= 0.f)
			{
				continue;
			}

			const ImVec2 pos = { center.x + twinkle.x * textHalf.x, center.y + twinkle.y * textHalf.y };
			const float size = letterSize * 0.16f * pulse;
			const float thin = size * 0.22f;
			const ImU32 color = ToColor(1.f, 0.97f, 0.8f, appear);

			// 縦と横のひし形を重ねて、4 本とげの星にする
			drawList.AddQuadFilled(
				{ pos.x, pos.y - size }, { pos.x + thin, pos.y }, { pos.x, pos.y + size }, { pos.x - thin, pos.y }, color);
			drawList.AddQuadFilled(
				{ pos.x - size, pos.y }, { pos.x, pos.y - thin }, { pos.x + size, pos.y }, { pos.x, pos.y + thin }, color);
		}
	}
};
