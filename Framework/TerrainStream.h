#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <deque>
#include <unordered_map>
#include <vector>
#include "AreaStreamingSystem.h"

// 通常床の配置は不変。Scene が描画スロットと物理オブジェクトを所有する。
class TerrainStream
{
private:
    static constexpr int side = 64;
    static constexpr int none = -1;
    struct Tile
    {
        DirectX::XMFLOAT3 pos{};
        std::array<int, 8> neighbors{};
        int slot = none;
        int mask = -1;
        bool dirty = false;
    };

    struct Run
    {
        DirectX::XMFLOAT3 center{};
        float width = 0.f;
        GameObject* body = nullptr;
    };

    struct Area
    {
        std::vector<int> cells;
        std::vector<Run> runs;
        bool active = false;
    };

    std::vector<Area> areas;
    std::vector<Tile> tiles;
    std::vector<int> freeSlots;
    std::vector<int> changes;
    std::deque<int> pending;
    int capacity = 0;

    static std::uint64_t Key(int x, int y)
    {
        return (std::uint64_t(std::uint32_t(x)) << 32) | std::uint32_t(y);
    }

    static bool Aligned(float v)
    {
        return std::abs(v) < 10000000.f &&
            std::fmod(std::abs(v), float(side)) == side / 2;
    }

    void Mark(int i)
    {
        if (i == none || tiles[i].dirty) return;
        tiles[i].dirty = true;
        changes.push_back(i);
    }

    void MarkAround(int i)
    {
        Mark(i);
        for (const int n : tiles[i].neighbors) Mark(n);
    }

    template<class World>
    void Show(World& world, int i)
    {
        Tile& t = tiles[i];
        if (t.slot != none) return;
        if (freeSlots.empty())
            t.slot = capacity++;
        else
        {
            t.slot = freeSlots.back();
            freeSlots.pop_back();
        }
        t.mask = -1;
        world.ShowTerrainTile(t.slot, t.pos);
        MarkAround(i);
    }

    template<class World>
    void Hide(World& world, int i)
    {
        Tile& t = tiles[i];
        if (t.slot == none) return;
        world.HideTerrainTile(t.slot);
        freeSlots.push_back(t.slot);
        t.slot = none;
        MarkAround(i);
    }

public:
    // 初回に1回だけ呼ぶ。混在や重複があれば従来の生成経路を維持。
    bool Build(const std::vector<AreaObjectData>& data, int count)
    {
        if (count <= 0 || !areas.empty()) return false;
        areas.resize(count);
        std::unordered_map<std::uint64_t, int> lookup;
        for (const auto& d : data)
        {
            if (d.prefab == "hidden_block" || d.prefab == "hidden_block_cracked")
                return false;
            if (d.prefab != "platform") continue;
            const auto& j = d.layout;
            const auto& p = d.position;
            if (d.areaIndices.size() != 1 || d.areaIndices.front() < 0 ||
                d.areaIndices.front() >= count || !Aligned(p.x) || !Aligned(p.y) ||
                p.z != 1.f || j.size() != 5 || !j.contains("position") ||
                !j.contains("prefab") || !j.contains("rotation") ||
                j["rotation"] != 0 || !j.contains("name") || j["name"] != "platform" ||
                !j.contains("scale")) return false;
            const auto& scale = j["scale"];
            if (!scale.is_array() || scale.size() != 3 ||
                scale[0] != side || scale[1] != side || scale[2] != 1) return false;

            const int i = static_cast<int>(tiles.size());
            if (!lookup.emplace(Key(int(p.x), int(p.y)), i).second) return false;
            tiles.push_back(Tile{ p });
            areas[d.areaIndices.front()].cells.push_back(i);
        }
        if (tiles.empty()) return false;

        // ビット順は AutoTileComponent と同じ。上、右、下、左、左上、右上、右下、左下。
        constexpr int dx[8] = { 0, 1, 0, -1, -1, 1, 1, -1 };
        constexpr int dy[8] = { 1, 0, -1, 0, 1, 1, -1, -1 };
        for (auto& t : tiles)
        {
            for (int k = 0; k < 8; ++k)
            {
                const auto it = lookup.find(Key(int(t.pos.x) + dx[k] * side,
                    int(t.pos.y) + dy[k] * side));
                t.neighbors[k] = it == lookup.end() ? none : it->second;
            }
        }

        // 同じエリアで高さが等しく、隙間のない床をまとめる。
        for (auto& a : areas)
        {
            auto& ids = a.cells;
            std::sort(ids.begin(), ids.end(), [&](int i, int j)
                {
                    const auto& l = tiles[i].pos;
                    const auto& r = tiles[j].pos;
                    return l.y != r.y ? l.y < r.y : l.x < r.x;
                });
            for (std::size_t i = 0; i < ids.size();)
            {
                const auto& first = tiles[ids[i]].pos;
                std::size_t j = i + 1;
                while (j < ids.size() && tiles[ids[j]].pos.y == first.y &&
                    tiles[ids[j]].pos.x == tiles[ids[j - 1]].pos.x + side)
                    ++j;

                const float width = float(j - i) * side;
                const float center = first.x + (width - side) * 0.5f;
                a.runs.push_back({ { center, first.y, first.z }, width });
                i = j;
            }
        }
        return true;
    }

    bool HasPending() const { return !pending.empty(); }
    std::size_t TileCount() const { return tiles.size(); }
    int Allocated() const { return capacity; }
    int VisibleSlots() const { return capacity - static_cast<int>(freeSlots.size()); }

    // 旧エリア分を先に返却。必要な当たり判定はこの呼び出しで全て登録する。
    template<class World>
    void Sync(World& world, const std::vector<bool>& required,
        int current, bool immediate, const DirectX::XMFLOAT3& player)
    {
        pending.clear();
        for (std::size_t i = 0; i < areas.size(); ++i)
        {
            auto& a = areas[i];
            if (!a.active || required[i]) continue;
            for (int id : a.cells) Hide(world, id);
            for (auto& r : a.runs)
            {
                world.Destroy(r.body);
                r.body = nullptr;
            }
            a.active = false;
        }
        for (std::size_t i = 0; i < areas.size(); ++i)
        {
            if (!required[i]) continue;
            auto& a = areas[i];
            if (!a.active)
            {
                for (auto& r : a.runs)
                    r.body = world.AddGroundRun(r.center, r.width);
                a.active = true;
            }
            for (int id : a.cells)
            {
                const auto& t = tiles[id];
                if (t.slot != none) continue;
                if (immediate || int(i) == current ||
                    (std::abs(t.pos.x - player.x) <= 3 * side &&
                        std::abs(t.pos.y - player.y) <= 3 * side))
                    Show(world, id);
                else
                    pending.push_back(id);
            }
        }
    }

    template<class World>
    void Pump(World& world, std::size_t budget)
    {
        while (budget > 0 && !pending.empty())
        {
            Show(world, pending.front());
            pending.pop_front();
            --budget;
        }
        for (const int id : changes)
        {
            auto& t = tiles[id];
            t.dirty = false;
            if (t.slot == none) continue;

            int mask = 0;
            for (int k = 0; k < 8; ++k)
            {
                const int j = t.neighbors[k];
                if (j != none && tiles[j].slot != none) mask |= 1 << k;
            }
            if (mask == t.mask) continue;
            world.SetTerrainMask(t.slot, mask);
            t.mask = mask;
        }
        changes.clear();
    }
};