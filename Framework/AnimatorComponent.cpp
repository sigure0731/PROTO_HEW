#include "AnimatorComponent.h"

#include <cmath>
#include <stdexcept>

#include "GameObject.h"
#include "PixelShader.h"
#include "Renderer.h"
#include "SpriteRendererComponent.h"
#include "TextureCache.h"
#include "LookSettings.h"

AnimatorComponent::AnimatorComponent(Renderer& renderer) : renderer(renderer), currAnimation(nullptr)
{
}

void AnimatorComponent::AddAnimation(const std::string& animName, const std::wstring& spritePath,
	const std::wstring& spriteJson)
{
	auto it = animations.find(animName);
	// stop if animation name already exists
	if (it != animations.end())
	{
		throw std::runtime_error("Animation name [" + animName + "] already used");
	}

	Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srv = TextureCache::Load(renderer, spritePath);
	auto spriteRenderer = std::make_unique<SpriteRendererComponent>(renderer, srv.Get());
	spriteRenderer->layer = renderLayer;
	spriteRenderer->sortOrder = sortOrder;
	spriteRenderer->isInScreenSpace = isInScreenSpace;

	spriteRenderer->owner = owner;
	// コマの並び（JSON）も、見た目２の版があればそちらを使う。
	// 絵だけ差し替わって並びが古いままだと、コマがずれるため
	auto spriteAnimator = std::make_unique<SpriteAnimatorComponent>(*spriteRenderer, Look::ResolveAsset(spriteJson));
	spriteAnimator->owner = owner;

	owner->GetTransform()->SetScale({ spriteAnimator->GetFrameSize().x, spriteAnimator->GetFrameSize().y, 1 });
	animations[animName] = { animName, std::move(spriteRenderer), std::move(spriteAnimator) };
}

void AnimatorComponent::SetStatic(const std::wstring& spritePath)
{
	Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srv = TextureCache::Load(renderer, spritePath);
	auto spriteRenderer = std::make_unique<SpriteRendererComponent>(renderer, srv.Get());
	spriteRenderer->layer = renderLayer;
	spriteRenderer->sortOrder = sortOrder;
	spriteRenderer->isInScreenSpace = isInScreenSpace;

	spriteRenderer->owner = owner;
	auto spriteAnimator = std::make_unique<SpriteAnimatorComponent>(*spriteRenderer, 1, 1, 1);
	spriteAnimator->owner = owner;

	owner->GetTransform()->SetScale({ spriteAnimator->GetFrameSize().x, spriteAnimator->GetFrameSize().y, 1 });
	animations["Static"] = { "Static", std::move(spriteRenderer), std::move(spriteAnimator) };

	SetCurrAnimation("Static");
}

AnimationEntry& AnimatorComponent::GetCurrAnimation() const
{
	return *currAnimation;
}

std::string& AnimatorComponent::GetCurrAnimName() const
{
	return currAnimation->animName;
}

bool AnimatorComponent::SetCurrAnimation(const std::string& animName)
{
	auto it = animations.find(animName);
	if (it == animations.end())
	{
		return false;
	}

	// 別のアニメーションに切り替わったときは、先頭から再生する。
	if (currAnimation != &it->second)
	{
		currAnimation = &it->second;

		if (currAnimation->spriteAnimator != nullptr)
		{
			currAnimation->spriteAnimator->Restart();
		}
	}

	return true;
}
void AnimatorComponent::SetSheet(
	const std::wstring& spritePath,
	const int cols,
	const int rows)
{
	if (cols <= 0 || rows <= 0)
	{
		return;
	}

	Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srv =
		TextureCache::Load(renderer, spritePath);

	auto spriteRenderer =
		std::make_unique<SpriteRendererComponent>(renderer, srv.Get());

	spriteRenderer->layer = renderLayer;
	spriteRenderer->sortOrder = sortOrder;
	spriteRenderer->isInScreenSpace = isInScreenSpace;
	spriteRenderer->owner = owner;

	auto spriteAnimator = std::make_unique<SpriteAnimatorComponent>(
		*spriteRenderer, cols, rows, cols * rows);

	spriteAnimator->owner = owner;

	// GetFrameSize() はこの経路だと画像全体の大きさなので、
	// 割って 1 コマの大きさにする
	const DirectX::XMFLOAT2 sheetSize = spriteAnimator->GetFrameSize();

	owner->GetTransform()->SetScale({
		sheetSize.x / static_cast<float>(cols),
		sheetSize.y / static_cast<float>(rows),
		1.f
		});

	animations["Static"] =
	{ "Static", std::move(spriteRenderer), std::move(spriteAnimator) };

	SetCurrAnimation("Static");
}

void AnimatorComponent::Update(float deltaTime)
{
	// タイリング：オブジェクトの大きさに合わせて繰り返す回数を決める
	if (tileSize.x > 0.f && tileSize.y > 0.f && owner != nullptr)
	{
		const DirectX::XMFLOAT3 scale = owner->GetTransform()->GetScale();

		float repeatX = scale.x < 0.f ? -scale.x : scale.x;
		float repeatY = scale.y < 0.f ? -scale.y : scale.y;
		repeatX /= tileSize.x;
		repeatY /= tileSize.y;

		if (repeatX < 0.01f) { repeatX = 0.01f; }
		if (repeatY < 0.01f) { repeatY = 0.01f; }

		currAnimation->spriteRenderer->SetTiling({ repeatX, repeatY });
	}

	currAnimation->spriteRenderer->Update(deltaTime);
	currAnimation->spriteAnimator->Update(deltaTime);
}

void AnimatorComponent::Render()
{
	if (!enabled)
	{
		return;
	}


	if (currAnimation->spriteRenderer.get() == nullptr)
	{
		return;
	}

	currAnimation->spriteRenderer->Bind(renderer); // b1 UV, t0 texture, s0 sampler
	currAnimation->spriteRenderer->Render();
}

bool AnimatorComponent::IsInView(const ViewRect2D& view) const
{
	// UI などスクリーン空間のものはカメラに関係なく常に描画する
	if (isInScreenSpace || !owner)
	{
		return true;
	}

	const TransformComponent* transform = owner->GetTransform();
	const DirectX::XMFLOAT3 pos = transform->GetPosition();
	const DirectX::XMFLOAT3 rot = transform->GetRotation();
	const DirectX::XMFLOAT3 scale = transform->GetScale();

	// スプライトは -0.5〜0.5 の四角形をスケール・回転したもの。回転後の四角形を囲む AABB の半分の大きさを求める
	const float halfX = std::abs(scale.x) * 0.5f;
	const float halfY = std::abs(scale.y) * 0.5f;
	const float c = std::abs(std::cos(rot.z));
	const float s = std::abs(std::sin(rot.z));
	const float extentX = halfX * c + halfY * s;
	const float extentY = halfX * s + halfY * c;

	return pos.x + extentX >= view.min.x && pos.x - extentX <= view.max.x &&
		pos.y + extentY >= view.min.y && pos.y - extentY <= view.max.y;
}

void AnimatorComponent::SetEnabled(bool inEnabled)
{
	enabled = inEnabled;
}

void AnimatorComponent::SetRenderLayer(const RenderLayer inLayer)
{
	renderLayer = inLayer;
	for (auto& entry : animations)
	{
		entry.second.spriteRenderer->layer = inLayer;
	}
}

void AnimatorComponent::SetSortOrder(const int inOrder)
{
	sortOrder = inOrder;
	for (auto& entry : animations)
	{
		entry.second.spriteRenderer->sortOrder = inOrder;
	}
}

void AnimatorComponent::SetFlipX(const bool inFlip) const
{
	for (auto& entry : animations)
	{
		entry.second.spriteRenderer->flipX = inFlip;
	}
}

void AnimatorComponent::SetTint(const DirectX::XMFLOAT4& color) const
{
	for (auto& entry : animations)
	{
		entry.second.spriteRenderer->tint = color;
	}
}

void AnimatorComponent::SetFlipY(const bool inFlip) const
{
	for (auto& entry : animations)
	{
		entry.second.spriteRenderer->flipY = inFlip;
	}
}

void AnimatorComponent::SetEnableScreenSpace(const bool enabled)
{
	isInScreenSpace = enabled;

	for (auto& [name, entry] : animations)
	{
		entry.spriteRenderer->isInScreenSpace = isInScreenSpace;
	}
}


bool AnimatorComponent::SetAnimationRange(
	const std::string& animName,
	int startFrame,
	int endFrame,
	float fps,
	bool loop)
{
	auto it = animations.find(animName);
	if (it == animations.end() || it->second.spriteAnimator == nullptr)
	{
		return false;
	}

	it->second.spriteAnimator->SetAnimation(
		startFrame,
		endFrame,
		fps,
		loop);

	return true;
}