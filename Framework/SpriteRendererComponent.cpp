#include "SpriteRendererComponent.h"

#include "MaterialComponent.h"
#include "GameObject.h"

SpriteRendererComponent::SpriteRendererComponent(Renderer& renderer, ID3D11ShaderResourceView* srv)
    : renderer(renderer)
    , uvCBuffer(renderer, UVTransformData{ {0.f, 0.f}, {1.f, 1.f} }, 2) // b2
    , texture(srv, 0)    // t0
    , sampler(renderer, 0) // s0

{
}

void SpriteRendererComponent::Update(float deltaTime)
{
	IComponent::Update(deltaTime);
}

void SpriteRendererComponent::Bind(Renderer& renderer)
{
    uvCBuffer.Bind(renderer);
    texture.Bind(renderer);
    sampler.Bind(renderer);
}

void SpriteRendererComponent::UpdateUV(const UVTransformData& data)
{
    currentUV = data;

    // タイリング：UV の大きさを掛けて、画像を繰り返す
    UVTransformData tiled = data;
    tiled.scale.x *= tiling.x;
    tiled.scale.y *= tiling.y;

    uvCBuffer.Update(renderer, tiled);
}

void SpriteRendererComponent::Render() const
{
    MaterialComponent* comp = owner->GetComponent<MaterialComponent>();
    comp->Bind(renderer);
    renderer.SetSpriteFlip(flipX, flipY, tint);
    renderer.SetEnableScreenSpace(isInScreenSpace);

    for (auto& mesh : owner->GetMeshes())
    {
        mesh->Draw(renderer);
    }

    renderer.SetEnableScreenSpace(false);
}
