#pragma once
#include <DirectXMath.h>
#include <memory>
#include <string>
#include <unordered_map>

#include "IComponent.h"
#include "RenderLayer.h"
#include "SpriteAnimatorComponent.h"
class GameObject;
struct ViewRect2D;

struct AnimationEntry
{
	std::string animName;
	std::unique_ptr<SpriteRendererComponent> spriteRenderer;
	std::unique_ptr<SpriteAnimatorComponent> spriteAnimator;
};

class AnimatorComponent : public IComponent
{
public:
	AnimatorComponent(Renderer& renderer);
	void AddAnimation(const std::string& animName, const std::wstring& spritePath, const std::wstring& spriteJson);
	void SetStatic(const std::wstring& spritePath);

	// タイルセット：縦横に並んだ絵から 1 コマだけ出す。
	// コマの選択は SetAnimationRange("Static", n, n, 1.f, false) で行う
	void SetSheet(const std::wstring& spritePath, int cols, int rows);

	// 地形など：画像を引き伸ばさず、この大きさで繰り返して貼る（{0,0} で無効）
	void SetTileSize(DirectX::XMFLOAT2 sizeInPixels) { tileSize = sizeInPixels; }
	AnimationEntry& GetCurrAnimation() const;
	std::string& GetCurrAnimName() const;
	bool SetCurrAnimation(const std::string& animName);
	void Update(float deltaTime) override;
	void Render();

	// カメラに映る範囲と重なっているか（スクリーン空間のものは常に true）
	bool IsInView(const ViewRect2D& view) const;

	bool IsEnabled() const { return enabled; }
	void SetEnabled(bool inEnabled);

	void SetRenderLayer(RenderLayer inLayer);
	void SetSortOrder(int inOrder);

	// 名前で指定したアニメーションの再生範囲・速度・ループを設定する。
	bool SetAnimationRange(
		const std::string& animName,
		int startFrame,
		int endFrame,
		float fps,
		bool loop = true);

	RenderLayer GetRenderLayer() const
	{
		return renderLayer;
	}

	int GetSortOrder() const
	{
		return sortOrder;
	}

	void SetFlipX(bool inFlip) const;
	void SetFlipY(bool inFlip) const;

	// 全部のアニメーションの絵の色を、color（xyz）へ強さ w だけ寄せる。w が 0 で元の色
	void SetTint(const DirectX::XMFLOAT4& color) const;

	void SetEnableScreenSpace(const bool enabled);
	bool IsScreenSpaceEnabled() const
	{
		return isInScreenSpace;
	}

public:
	GameObject* parent = nullptr;

private:
	Renderer& renderer;

	std::unordered_map<std::string, AnimationEntry> animations;
	AnimationEntry* currAnimation;

	RenderLayer renderLayer = RenderLayer::Default;
	int sortOrder = 0;

	// 1 タイルの大きさ（px）。{0,0} なら引き伸ばし
	DirectX::XMFLOAT2 tileSize = { 0.f, 0.f };

	bool enabled = true;

	bool isInScreenSpace = false;
};