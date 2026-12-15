#include "PlanetMesh.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace
{
    /// 2 つの頂点の番号から、辺を表すキーを作る（小さい方を上位に入れて、向きによらず同じキーにする）。
    uint64_t EdgeKey(uint32_t a, uint32_t b)
    {
        const uint32_t lo = (std::min)(a, b);
        const uint32_t hi = (std::max)(a, b);
        return (static_cast<uint64_t>(lo) << 32) | hi;
    }

    Vector3 Normalized(const Vector3& v)
    {
        Vector3 n = v;
        n.Normalize();
        return n;
    }
}

void PlanetMesh::Build(int subdivision)
{
    subdivision = std::clamp(subdivision, 0, 6);

    // ---- 正二十面体（12 頂点・20 面）----
    //   黄金比 t を使った (0, ±1, ±t) の巡回で 12 頂点を作る。
    const float t = (1.0f + std::sqrt(5.0f)) * 0.5f;
    std::vector<Vector3> positions = {
        Normalized(Vector3(-1,  t,  0)), Normalized(Vector3( 1,  t,  0)), Normalized(Vector3(-1, -t,  0)), Normalized(Vector3( 1, -t,  0)),
        Normalized(Vector3( 0, -1,  t)), Normalized(Vector3( 0,  1,  t)), Normalized(Vector3( 0, -1, -t)), Normalized(Vector3( 0,  1, -t)),
        Normalized(Vector3( t,  0, -1)), Normalized(Vector3( t,  0,  1)), Normalized(Vector3(-t,  0, -1)), Normalized(Vector3(-t,  0,  1)),
    };
    std::vector<uint32_t> indices = {
        0, 11, 5,   0, 5, 1,    0, 1, 7,    0, 7, 10,   0, 10, 11,
        1, 5, 9,    5, 11, 4,   11, 10, 2,  10, 7, 6,   7, 1, 8,
        3, 9, 4,    3, 4, 2,    3, 2, 6,    3, 6, 8,    3, 8, 9,
        4, 9, 5,    2, 4, 11,   6, 2, 10,   8, 6, 7,    9, 8, 1,
    };

    // ---- 分割：三角形を辺の中点で 4 つに分け、中点を球面へ押し出す ----
    for (int level = 0; level < subdivision; ++level)
    {
        std::unordered_map<uint64_t, uint32_t> midpoints;   // 辺 → 中点の番号（隣の三角形と同じ中点を使うため）
        midpoints.reserve(indices.size());

        auto midpoint = [&](uint32_t a, uint32_t b) -> uint32_t
        {
            const uint64_t key = EdgeKey(a, b);
            if (auto it = midpoints.find(key); it != midpoints.end())
            {
                return it->second;
            }
            const uint32_t index = static_cast<uint32_t>(positions.size());
            positions.push_back(Normalized((positions[a] + positions[b]) * 0.5f));
            midpoints.emplace(key, index);
            return index;
        };

        std::vector<uint32_t> next;
        next.reserve(indices.size() * 4);
        for (size_t i = 0; i < indices.size(); i += 3)
        {
            const uint32_t a  = indices[i];
            const uint32_t b  = indices[i + 1];
            const uint32_t c  = indices[i + 2];
            const uint32_t ab = midpoint(a, b);
            const uint32_t bc = midpoint(b, c);
            const uint32_t ca = midpoint(c, a);
            next.insert(next.end(), { a, ab, ca,   b, bc, ab,   c, ca, bc,   ab, bc, ca });
        }
        indices.swap(next);
    }

    // ---- 隣の頂点の一覧（三角形の辺から作り、重なりを消す）----
    m_Neighbors.assign(positions.size(), {});
    for (size_t i = 0; i < indices.size(); i += 3)
    {
        const uint32_t v[3] = { indices[i], indices[i + 1], indices[i + 2] };
        for (int k = 0; k < 3; ++k)
        {
            m_Neighbors[v[k]].push_back(v[(k + 1) % 3]);
            m_Neighbors[v[k]].push_back(v[(k + 2) % 3]);
        }
    }
    for (auto& list : m_Neighbors)
    {
        std::sort(list.begin(), list.end());
        list.erase(std::unique(list.begin(), list.end()), list.end());
    }

    // ---- CMesh の頂点・インデックスへ ----
    m_Directions = positions;
    m_vertices.resize(positions.size());
    for (size_t i = 0; i < positions.size(); ++i)
    {
        VERTEX_3D& v = m_vertices[i];
        v = VERTEX_3D{};
        v.Position = positions[i];
        v.Normal   = positions[i];
        v.Diffuse  = Color(1.0f, 1.0f, 1.0f, 1.0f);
        v.TexCoord = Vector2(0.0f, 0.0f);
    }
    m_indices.assign(indices.begin(), indices.end());
}
