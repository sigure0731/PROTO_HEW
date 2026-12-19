#pragma once
#include "IComponent.h"
#include "DrawableBase.h"

class TransformComponent : public IComponent
{
public:
	TransformComponent(DirectX::XMFLOAT3 pos = {0, 0, 0},
	                   DirectX::XMFLOAT3 rot = {0, 0, 0},
	                   DirectX::XMFLOAT3 scale = {1, 1, 1});

	void SetPosition(DirectX::XMFLOAT3 inPosition);
	void SetRotation(DirectX::XMFLOAT3 inRotation);

	/**
	 * forcibly set current scale, ignoring former aspect ratio
	 * 
	 * @param inScale scale to set
	 */
	void SetScale(DirectX::XMFLOAT3 inScale);

	/**
	 * used to change current scale with sprites' current aspect ratio 
	 * 
	 * @param inScale scale to scale up or down
	 */
	void SetScale(float inScale);

	void Rotate(DirectX::XMFLOAT3 inRotate);
	void Translate(DirectX::XMFLOAT3 inTranslate);

	DirectX::XMFLOAT3 GetPosition() const { return position; }
	DirectX::XMFLOAT3 GetRotation() const { return rotation; }
	DirectX::XMFLOAT3 GetScale() const { return scale; }

	DirectX::XMMATRIX GetMatrix() const;

	// 見た目だけの伸縮（スクワッシュ＆ストレッチ）。
	//
	// GetMatrix（描画）だけにかかり、GetScale を見ている
	// 当たり判定（BoxCollider2D）には影響しない。
	// visualPivot は伸縮の基準点で、{0, -0.5} なら足元が固定される
	void SetVisualScale(const DirectX::XMFLOAT2 inScale) { visualScale = inScale; }
	DirectX::XMFLOAT2 GetVisualScale() const { return visualScale; }

	// 見た目だけの回転（ラジアン）。visualPivot を軸に回る。
	// 当たり判定は GetRotation を見ているので影響しない
	void SetVisualRotation(const float inRotation) { visualRotation = inRotation; }
	float GetVisualRotation() const { return visualRotation; }

	void SetVisualPivot(const DirectX::XMFLOAT2 inPivot) { visualPivot = inPivot; }
	DirectX::XMFLOAT2 GetVisualPivot() const { return visualPivot; }

	void Update(float deltaTime) override;

private:
	DirectX::XMFLOAT3 position = {0, 0, 0};
	DirectX::XMFLOAT3 rotation = {0, 0, 0};
	DirectX::XMFLOAT3 scale = {0, 0, 0};

	// 既定は {1, 1}。このとき GetMatrix は以前と完全に同じ結果になる
	DirectX::XMFLOAT2 visualScale = {1.f, 1.f};
	DirectX::XMFLOAT2 visualPivot = {0.f, -0.5f};

	// 既定は 0。このとき GetMatrix は以前と完全に同じ結果になる
	float visualRotation = 0.f;
};
