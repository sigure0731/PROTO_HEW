#include "TransformComponent.h"

TransformComponent::TransformComponent(DirectX::XMFLOAT3 pos, DirectX::XMFLOAT3 rot, DirectX::XMFLOAT3 scale) :
	position(pos),
	rotation(rot),
	scale(scale)
{ 
}

DirectX::XMMATRIX TransformComponent::GetMatrix() const
{
	// 見た目だけの伸縮をかける。visualScale が {1,1} の間は何も変わらない
	const float visualX = scale.x * visualScale.x;
	const float visualY = scale.y * visualScale.y;

	// 基準点をずらさないように戻す。
	// 四角形は -0.5〜0.5 なので、基準点 p は p * visualScale へ移る。
	// その差を打ち消せば、足元を床につけたまま伸び縮みする
	const float pivotShiftX = scale.x * visualPivot.x * (1.f - visualScale.x);
	const float pivotShiftY = scale.y * visualPivot.y * (1.f - visualScale.y);

	DirectX::XMMATRIX matrix =
		DirectX::XMMatrixScaling(visualX, visualY, scale.z);

	// 見た目だけの回転。基準点（既定は足元）を軸にして倒す。
	// 伸縮をかけたあとの座標系なので、軸も伸縮後の位置で見る
	if (visualRotation != 0.f)
	{
		const float pivotX = visualX * visualPivot.x;
		const float pivotY = visualY * visualPivot.y;

		matrix = matrix
			* DirectX::XMMatrixTranslation(-pivotX, -pivotY, 0.f)
			* DirectX::XMMatrixRotationZ(visualRotation)
			* DirectX::XMMatrixTranslation(pivotX, pivotY, 0.f);
	}

	return matrix
		* DirectX::XMMatrixRotationRollPitchYaw(rotation.x, rotation.y, rotation.z)
		* DirectX::XMMatrixTranslation(
			position.x + pivotShiftX,
			position.y + pivotShiftY,
			position.z);
}

void TransformComponent::Update(float deltaTime)
{
	IComponent::Update(deltaTime);
}

void TransformComponent::SetPosition(DirectX::XMFLOAT3 inPosition)
{

	position = inPosition;
}

void TransformComponent::SetRotation(DirectX::XMFLOAT3 inRotation)
{
	rotation = inRotation;
}

void TransformComponent::SetScale(DirectX::XMFLOAT3 inScale)
{
	scale = inScale;
}

void TransformComponent::SetScale(float inScale)
{
	scale = {scale.x * inScale, scale.y * inScale, 1};
}

void TransformComponent::Rotate(DirectX::XMFLOAT3 inRotate)
{
	rotation = DirectX::XMFLOAT3(rotation.x + inRotate.x, rotation.y + inRotate.y, rotation.z + inRotate.z);
}

void TransformComponent::Translate(DirectX::XMFLOAT3 inTranslate)
{
	position = DirectX::XMFLOAT3(position.x + inTranslate.x, position.y + inTranslate.y, position.z + inTranslate.z);
}
