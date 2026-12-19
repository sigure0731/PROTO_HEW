#pragma once

#include "MonoBehavior.h"

// 針がどちらを向いているか。
//
// 「とがった先が出ている方向」を持つ。
// 絵と当たり判定は向きごとに PrefabRegistry でそろえてあるので、
// このコンポーネントは「どちら側から入ると刺さるか」を
// PlayerController に知らせるためだけにある
class SpikeComponent : public MonoBehavior
{
public:
    enum class Direction
    {
        Up,     // 床から生えて上を向く
        Down,   // 天井から生えて下を向く
        Left,   // 右の壁から生えて左を向く
        Right   // 左の壁から生えて右を向く
    };

    void SetDirection(const Direction value)
    {
        direction = value;
    }

    Direction GetDirection() const
    {
        return direction;
    }

private:
    Direction direction = Direction::Up;
};
