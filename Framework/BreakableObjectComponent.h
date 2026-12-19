#pragma once

#include <memory>
#include <random>

#include "AnimatorComponent.h"
#include "BreakEffectComponent.h"
#include "GameObject.h"
#include "MonoBehavior.h"
#include "RenderLayer.h"
#include "Scene.h"
#include "SoundManager.h"
#include "TransformComponent.h"
#include "WaveData.h"

class BreakableObjectComponent : public MonoBehavior
{
public:
    // 壊れる条件の種類
    enum class BreakType
    {
        Dive,   // 急降下で壊す
        Boost,  // 加速で壊す
        None    // プレイヤーの動きでは壊れない。ほかの仕組みから Break() を呼んで消す（鍵の扉）
    };

    void SetBreakType(BreakType type)
    {
        breakType = type;
    }

    BreakType GetBreakType() const
    {
        return breakType;
    }

    // 壊れたときに飛び散る破片の絵。
    // 隠しブロックは地形のふりをしているので、地形の破片を飛ばす
    void SetPieceTexture(const wchar_t* path)
    {
        pieceTexture = path;
    }

    void Break() const
    {
        if (isBroken)
        {
            return;
        }

        isBroken = true;

        SpawnPieces();
        PlayBreakSound();

        DestroySelf();
    }

private:
    // 壊れた瞬間に破片と火花を飛ばす
    void SpawnPieces() const
    {
        if (owner == nullptr)
        {
            return;
        }

        Scene* scene = owner->GetContext().gameScene;

        if (scene == nullptr)
        {
            return;
        }

        const DirectX::XMFLOAT3 center =
            owner->GetTransform()->GetPosition();

        // 1. 瓦礫。八方へ飛んで落ちる
        for (int i = 0; i < pieceCount; ++i)
        {
            const float angle =
                3.14159265f * 2.f * static_cast<float>(i) /
                static_cast<float>(pieceCount);

            const float speed = 260.f + 90.f * static_cast<float>(i % 3);

            const float size = 30.f - 4.f * static_cast<float>(i % 3);

            GameObject* piece = CreateEffectObject(
                *scene,
                pieceTexture,
                {
                    center.x + std::cos(angle) * 14.f,
                    center.y + std::sin(angle) * 14.f,
                    center.z
                },
                size,
                8);

            if (piece == nullptr)
            {
                continue;
            }

            BreakEffectComponent& effect =
                piece->AddComponent<BreakEffectComponent>();

            effect.velocity =
            {
                std::cos(angle) * speed,
                std::sin(angle) * speed + 180.f
            };

            effect.SetScaleRange(size, 0.f);
            effect.life = 0.45f + 0.12f * static_cast<float>(i % 3);
            effect.pieceGravity = 1700.f;
        }

        // 2. 火花。重力を受けずにまっすぐ散る
        for (int i = 0; i < sparkCount; ++i)
        {
            const float angle =
                3.14159265f * 2.f * (static_cast<float>(i) + 0.5f) /
                static_cast<float>(sparkCount);

            GameObject* spark = CreateEffectObject(
                *scene,
                L"../../assets/break_spark.png",
                center,
                34.f,
                10);

            if (spark == nullptr)
            {
                continue;
            }

            BreakEffectComponent& effect =
                spark->AddComponent<BreakEffectComponent>();

            effect.velocity =
            {
                std::cos(angle) * 520.f,
                std::sin(angle) * 520.f
            };

            effect.SetScaleRange(40.f, 0.f);
            effect.life = 0.26f;
            effect.pieceGravity = 0.f;
        }

        // 3. 衝撃の輪。一瞬だけ広がって消える
        GameObject* flash = CreateEffectObject(
            *scene,
            L"../../assets/break_flash.png",
            center,
            24.f,
            11);

        if (flash != nullptr)
        {
            BreakEffectComponent& effect =
                flash->AddComponent<BreakEffectComponent>();

            effect.velocity = { 0.f, 0.f };
            effect.SetScaleRange(24.f, 150.f);
            effect.life = 0.18f;
            effect.pieceGravity = 0.f;
        }
    }

    // エフェクト用のオブジェクトを 1 つ作る
    GameObject* CreateEffectObject(
        Scene& scene,
        const wchar_t* texturePath,
        const DirectX::XMFLOAT3& position,
        float size,
        int sortOrder) const
    {
        GameObject* object = scene.Add2DObject();

        if (object == nullptr)
        {
            return nullptr;
        }

        object->SetName("BreakEffect");

        AnimatorComponent& anim =
            object->AddComponent<AnimatorComponent>(object->GetRenderer());

        anim.SetRenderLayer(RenderLayer::Default);
        anim.SetSortOrder(sortOrder);
        anim.SetStatic(texturePath);

        object->GetTransform()->SetScale({ size, size, 1.f });
        object->GetTransform()->SetPosition(position);

        return object;
    }

    // 壊れた音を鳴らす
    void PlayBreakSound() const
    {
        if (owner == nullptr)
        {
            return;
        }

        // 読み込みは最初の1回だけ
        static std::shared_ptr<WaveData> breakSound = []()
            {
                auto sound = std::make_shared<WaveData>();

                std::string errorMessage;

                if (!sound->Load(L"../../assets/sounds/Break.wav", errorMessage))
                {
                    sound.reset();
                }

                return sound;
            }();

        if (breakSound == nullptr || !breakSound->IsLoaded())
        {
            return;
        }

        owner->GetContext().soundManager.PlaySE(breakSound, 0.9f);
    }

    static constexpr int pieceCount = 8;
    static constexpr int sparkCount = 6;

    const wchar_t* pieceTexture = L"../../assets/tile_breakable.png";

    BreakType breakType = BreakType::Dive;
    mutable bool isBroken = false;
};
