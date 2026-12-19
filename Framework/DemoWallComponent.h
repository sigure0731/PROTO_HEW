#pragma once

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "AnimatorComponent.h"
#include "GameObject.h"
#include "MonoBehavior.h"
#include "ObjectTags.h"
#include "RenderLayer.h"
#include "Scene.h"
#include "TextRenderer.h"

// デモ版の行き止まりブロック（1 マス、通れない壁）。
// プレイヤーが触れると、頭の上に「今はデモ版だからいけないよ。」の板を出す。
//
// 通路をふさぐために縦に何個も積んで使う。1 個ずつが板を出すと、
// 2 個に同時に触れたときに板が 2 枚重なってしまうので、板と「出ている時間」は全部の壁で 1 つにしている。
// 板を作って動かすのは、今あるうちの先頭の壁（Leader）だけが受け持つ。
//
// 板の絵はチュートリアルの看板と同じもの（9 つに切った ui_tutorial_panel_*）を使い、見た目をそろえる
class DemoWallComponent : public MonoBehavior
{
public:
	static constexpr const char* message = "今はデモ版だからいけないよ。";

	// 離れてから板を消すまでの時間（秒）。チュートリアルの看板と同じ。
	// 壁に押し付けるのをやめた瞬間に消えると、読み終わる前に消えてしまう
	static constexpr float lingerDuration = 1.0f;

	// 板が下からせり上がって出てくる時間（秒）と距離（px）。チュートリアルの看板と同じ
	static constexpr float popDuration = 0.12f;
	static constexpr float popDistance = 12.0f;

	static std::vector<DemoWallComponent*>& All()
	{
		static std::vector<DemoWallComponent*> all;
		return all;
	}

	DemoWallComponent()
	{
		// シーンを作り直したときに、前のシーンで出ていた板の残り時間を持ち越さない
		if (All().empty())
		{
			Shared() = {};
		}

		All().push_back(this);
	}

	~DemoWallComponent() override
	{
		std::erase(All(), this);
	}

	DemoWallComponent(const DemoWallComponent&) = delete;
	DemoWallComponent& operator=(const DemoWallComponent&) = delete;

	void Update(const float deltaTime) override
	{
		if (owner == nullptr || !IsLeader())
		{
			return;
		}

		SharedState& shared = Shared();

		if (!hasPopup && isLayoutReady)
		{
			CreatePopup();
		}

		shared.showTimer = (std::max)(0.f, shared.showTimer - deltaTime);
		const bool isShown = shared.showTimer > 0.f;

		shared.popTimer = isShown ? (std::min)(popDuration, shared.popTimer + deltaTime) : 0.f;

		for (const Part& part : parts)
		{
			if (part.anim != nullptr)
			{
				part.anim->SetEnabled(isShown);
			}
		}

		if (isShown)
		{
			PlaceParts();
		}
	}

	void OnCollisionEnter2D(const GameObject& other) override
	{
		Touch(other);
	}

	void OnCollisionStay2D(const GameObject& other) override
	{
		Touch(other);
	}

	// 板の上の文字。GameScene::OnDrawUI から毎フレーム呼ぶ。
	// 文字は先頭の壁がまとめて 1 回だけ書く
	static void DrawSharedUI(TextRenderer& text)
	{
		if (!All().empty())
		{
			All().front()->DrawUI(text);
		}
	}

private:
	// ---- 板の中の並び（px）。チュートリアルの看板（gen_tutorial.py のドット数 × 2）に合わせる
	static constexpr float padSidePx = 16.f;      // 左右の余白：8 ドット
	static constexpr float padTopPx = 16.f;       // 上下の余白：8 ドット
	static constexpr float contentHeightPx = 24.f; // 文字の行の高さ。看板のキーの高さと同じ
	static constexpr float panelCornerPx = 8.f;   // 板の角：4 ドット

	// フォントは 18px。行の高さ（24px）の真ん中に置くため、上から 3px 下げる
	static constexpr float fontHeightPx = 18.f;
	static constexpr float textTopPx = (contentHeightPx - fontHeightPx) * 0.5f;

	// プレイヤーの頭の上から板の下端までのすき間（px）
	static constexpr float gapAbovePlayer = 12.f;

	struct SharedState
	{
		float showTimer = 0.f;
		float popTimer = 0.f;

		// 最後に触れたときのプレイヤーの頭の上（真ん中）
		DirectX::XMFLOAT2 anchor = {};
	};

	struct Part
	{
		GameObject* object = nullptr;
		AnimatorComponent* anim = nullptr;

		// 板の左上からの位置（px、下向きが +）と大きさ
		DirectX::XMFLOAT2 offset = {};
		DirectX::XMFLOAT2 size = {};
	};

	struct PieceRect
	{
		const wchar_t* path = nullptr;
		float x = 0.f;
		float y = 0.f;
		float w = 0.f;
		float h = 0.f;
	};

	static SharedState& Shared()
	{
		static SharedState shared;
		return shared;
	}

	bool IsLeader() const
	{
		return !All().empty() && All().front() == this;
	}

	void Touch(const GameObject& other)
	{
		if (other.GetTag() != ObjectTag::PLAYER)
		{
			return;
		}

		const TransformComponent* transform = other.GetTransform();
		const DirectX::XMFLOAT3 pos = transform->GetPosition();
		const float playerTop = pos.y + std::abs(transform->GetScale().y) * 0.5f;

		SharedState& shared = Shared();
		shared.showTimer = lingerDuration;
		shared.anchor = { pos.x, playerTop };
	}

	// 文字の幅はフォントで測るしかないので、初めて文字を書くときに板の大きさを決める。
	// 板の絵は次の Update で作る（チュートリアルの看板と同じ流れ）
	void DrawUI(TextRenderer& text)
	{
		if (!isLayoutReady)
		{
			BuildLayout(text);
		}

		if (Shared().showTimer <= 0.f || !hasPopup || owner == nullptr)
		{
			return;
		}

		// 板の線と同じ暗い色（tools/pixel.py の BLACK）
		constexpr DirectX::XMFLOAT4 ink = { 6.f / 255.f, 28.f / 255.f, 27.f / 255.f, 1.f };

		const DirectX::XMFLOAT2 topLeft = PanelTopLeft();

		text.DrawWorld(
			message,
			{ topLeft.x + panelWidthPx * 0.5f, topLeft.y - (padTopPx + textTopPx) },
			ink, 1.f, TextAlign::Center);
	}

	// 絵の継ぎ目がずれないよう、幅は 2px（1 ドット）単位にそろえる
	static float RoundUpEven(const float v)
	{
		return std::ceil(v * 0.5f) * 2.f;
	}

	void BuildLayout(TextRenderer& text)
	{
		isLayoutReady = true;

		panelWidthPx = RoundUpEven(text.Measure(message).x + padSidePx * 2.f);
		panelHeightPx = padTopPx + contentHeightPx + padTopPx;

		const float c = panelCornerPx;
		const float midW = panelWidthPx - c * 2.f;
		const float midH = panelHeightPx - c * 2.f;

		pieces =
		{
			{ L"../../assets/ui_tutorial_panel_tl.png", 0.f,               0.f,                c,    c    },
			{ L"../../assets/ui_tutorial_panel_t.png",  c,                 0.f,                midW, c    },
			{ L"../../assets/ui_tutorial_panel_tr.png", panelWidthPx - c,  0.f,                c,    c    },
			{ L"../../assets/ui_tutorial_panel_l.png",  0.f,               c,                  c,    midH },
			{ L"../../assets/ui_tutorial_panel_c.png",  c,                 c,                  midW, midH },
			{ L"../../assets/ui_tutorial_panel_r.png",  panelWidthPx - c,  c,                  c,    midH },
			{ L"../../assets/ui_tutorial_panel_bl.png", 0.f,               panelHeightPx - c,  c,    c    },
			{ L"../../assets/ui_tutorial_panel_b.png",  c,                 panelHeightPx - c,  midW, c    },
			{ L"../../assets/ui_tutorial_panel_br.png", panelWidthPx - c,  panelHeightPx - c,  c,    c    },
		};
	}

	DirectX::XMFLOAT2 PanelTopLeft() const
	{
		const SharedState& shared = Shared();

		// せり上がり：出し始めは少し下から
		const float t = popDuration > 0.f ? shared.popTimer / popDuration : 1.f;
		const float rise = (1.f - t) * popDistance;

		// 1px 単位にそろえないと、9 つに切った板の継ぎ目に細い線が出ることがある
		return {
			std::round(shared.anchor.x - panelWidthPx * 0.5f),
			std::round(shared.anchor.y + gapAbovePlayer + panelHeightPx - rise) };
	}

	void CreatePopup()
	{
		hasPopup = true;

		Scene* scene = owner->GetContext().gameScene;

		if (scene == nullptr)
		{
			return;
		}

		for (const PieceRect& piece : pieces)
		{
			GameObject* object = scene->Add2DObject();

			if (object == nullptr)
			{
				continue;
			}

			object->SetName("DemoWallPopup");

			AnimatorComponent& partAnim = object->AddComponent<AnimatorComponent>(object->GetRenderer());
			partAnim.SetRenderLayer(RenderLayer::Default);

			// プレイヤーより手前に出す（チュートリアルの看板の板と同じ）
			partAnim.SetSortOrder(20);
			partAnim.SetStatic(piece.path);
			partAnim.SetEnabled(false);

			// SetStatic は画像の大きさでスケールを入れるので、伸ばす大きさで上書きする
			object->GetTransform()->SetScale({ piece.w, piece.h, 1.f });

			parts.push_back({ object, &partAnim, { piece.x, piece.y }, { piece.w, piece.h } });
		}
	}

	void PlaceParts()
	{
		const DirectX::XMFLOAT2 topLeft = PanelTopLeft();

		for (const Part& part : parts)
		{
			if (part.object == nullptr)
			{
				continue;
			}

			// offset は左上の角の位置なので、真ん中へ直す（ワールドは上が +y）
			part.object->GetTransform()->SetPosition({
				topLeft.x + part.offset.x + part.size.x * 0.5f,
				topLeft.y - part.offset.y - part.size.y * 0.5f,
				0.f });
		}
	}

	bool isLayoutReady = false;
	float panelWidthPx = 0.f;
	float panelHeightPx = 0.f;
	std::vector<PieceRect> pieces;

	std::vector<Part> parts;
	bool hasPopup = false;
};
