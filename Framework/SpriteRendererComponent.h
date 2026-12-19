#pragma once
#include <DirectXMath.h>
#include <string>

#include "ConstantBuffer.h"
#include "Drawable.h"
#include "IComponent.h"
#include "PixelShader.h"
#include "RenderLayer.h"
#include "Sampler.h"
#include "Texture.h"
#include "UVTransformData.h"

class SpriteRendererComponent : public IComponent
{
public:
	SpriteRendererComponent(Renderer& renderer, ID3D11ShaderResourceView* srv);

	void Update(float deltaTime) override;
	void Bind(Renderer& renderer);
	void UpdateUV(const UVTransformData& data);

	// 画像を引き伸ばさず繰り返して貼る回数（{1,1} で等倍）
	void SetTiling(DirectX::XMFLOAT2 repeat) { tiling = repeat; }
	void Render() const;

	Texture& GetTexture() { return texture; }

	// 今出しているコマの UV（タイリングを掛ける前）。
	// 編集モードでプレイの軌跡を描くとき、そのときの姿を同じコマで出すため
	const UVTransformData& GetCurrentUV() const { return currentUV; }

public:
	RenderLayer layer = RenderLayer::Default;
	int sortOrder = 0;
	bool enabled = true;

	bool flipX = false;
	bool flipY = false;

	// 色を寄せる先（xyz）と強さ（w）。w が 0 なら元の色のまま
	DirectX::XMFLOAT4 tint = { 0.f, 0.f, 0.f, 0.f };

	bool isInScreenSpace = false;

	DirectX::XMFLOAT2 tiling = { 1.f, 1.f };

private:
	Renderer& renderer;
	PixelConstantBuffer<UVTransformData> uvCBuffer;
	Texture texture;
	Sampler sampler;
	UVTransformData currentUV = { { 0.f, 0.f }, { 1.f, 1.f } };
};

