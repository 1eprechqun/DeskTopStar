#include "Planet.h"

#include <algorithm>
#include <cmath>
#include <random>
#include <unordered_map>
#include <vector>
#include "GameAssets.h"
#include "GameRender.h"
#include "ModelCache.h"
#include "PlanetMesh.h"
#include "PlanetSettings.h"
#include "CurveEditor.h"
#include "../system/camera.h"
#include "../system/CEnvironmentCube.h"
#include "../system/CGmdlMeshRenderer.h"
#include "../system/renderer.h"
#include "../system/CShader.h"
#include "../system/CMeshRenderer.h"
#include "../system/CMaterial.h"
#include "../system/stb_perlin.h"
#include "../system/imgui/imgui.h"

namespace
{
    constexpr float kLacunarity = 2.0f;   // fBm で 1 枚ごとに細かさを何倍にするか。
    constexpr float kGain       = 0.5f;   // fBm で 1 枚ごとに強さを何倍にするか。
    constexpr float kTerraceEdge = 0.3f;  // 段丘の段の境目の幅（段の高さに対する割合）。

    /// 土の色（低い所から順に）。
    const Color kSoilColors[Planet::kSoilBands] = {
        Color(0.30f, 0.21f, 0.15f, 1.0f),   // 暗い土
        Color(0.45f, 0.32f, 0.22f, 1.0f),   // 土
        Color(0.60f, 0.46f, 0.32f, 1.0f),   // 明るい土
        Color(0.74f, 0.62f, 0.45f, 1.0f),   // 乾いた土
    };

    /// 緑の色（土の段階ごと。低い所ほど濃い緑）。
    const Color kGreenColors[Planet::kSoilBands] = {
        Color(0.18f, 0.40f, 0.20f, 1.0f),
        Color(0.25f, 0.50f, 0.24f, 1.0f),
        Color(0.34f, 0.60f, 0.28f, 1.0f),
        Color(0.46f, 0.68f, 0.32f, 1.0f),
    };
    const Color kShallowWater = Color(0.26f, 0.55f, 0.80f, 1.0f);   // 浅い水
    const Color kDeepWater    = Color(0.10f, 0.26f, 0.56f, 1.0f);   // 深い水

    constexpr float kGreenEdge    = 0.03f;   // 緑の境目をまぜる幅（色用の高さ 0〜1 に対して）。
    constexpr float kGrowthSpeed  = 0.05f;   // 表示している進み具合が目標へ近づく速さ（1 秒あたり。0→1 で 20 秒）。
    constexpr float kApplyEpsilon = 0.001f;  // これより小さい変化では頂点バッファを書き換えない。

    PlanetTerrain g_sharedTerrain;   // 全体で共有する地形の値。
    PlanetGrowth  g_sharedGrowth;    // 全体で共有する進み具合の目標。
    PlanetRimLight g_rimLight;       // 全体で共有する輪郭の光の値。
    constexpr int  kShellSubdivision = 4;   // 輪郭の光の球の分割回数（頂点 2,562。なめらかに見えれば十分）。
    float         g_growthSpeed = kGrowthSpeed;   // Debug のパネルで変えられるようにする。
    float         g_treeGrowSeconds = Planet::kTreeGrowSeconds;   // 木が大きくなるまでの時間。Debug のパネルで変えられるようにする。
    Curve         g_treeCurve({ { 0.0f, 0.2f }, { 0.6f, 0.6f }, { 1.0f, 1.0f } });   // 木の量のカーブ（初期値：低い所 0.2 → 高い所 1.0）。
    int           g_treeCurveRevision = 0;        // カーブを変えるたびに増やす。

    /// 整数をかき混ぜる（シードから、ばらばらに見える値を作るため）。
    uint32_t Hash(uint32_t x)
    {
        x ^= x >> 16; x *= 0x7feb352dU;
        x ^= x >> 15; x *= 0x846ca68bU;
        x ^= x >> 16;
        return x;
    }

    /// シードから、ノイズを読む位置のずらし量を作る（同じシードなら同じ地形になる）。
    Vector3 SeedOffset(uint32_t seed)
    {
        return Vector3(static_cast<float>(Hash(seed * 3 + 0) % 10000) * 0.1f,
                       static_cast<float>(Hash(seed * 3 + 1) % 10000) * 0.1f,
                       static_cast<float>(Hash(seed * 3 + 2) % 10000) * 0.1f);
    }

    /// 向き dir の地点のノイズ（fBm）を求める。
    float SampleNoise(const Vector3& dir, float frequency, int octaves, const Vector3& offset)
    {
        const Vector3 p = dir * frequency + offset;
        return stb_perlin_fbm_noise3(p.x, p.y, p.z, kLacunarity, kGain, (std::max)(octaves, 1));
    }

    /// 隣の頂点の平均へ近づける（ならし）。1 つだけ飛び出た頂点をなだらかにする。
    void Smooth(std::vector<float>& values, const std::vector<std::vector<uint32_t>>& neighbors, int passes, float amount)
    {
        std::vector<float> next(values.size());
        for (int pass = 0; pass < passes; ++pass)
        {
            for (size_t i = 0; i < values.size(); ++i)
            {
                const auto& list = neighbors[i];
                if (list.empty())
                {
                    next[i] = values[i];
                    continue;
                }
                float sum = 0.0f;
                for (uint32_t n : list)
                {
                    sum += values[n];
                }
                const float average = sum / static_cast<float>(list.size());
                next[i] = values[i] + (average - values[i]) * amount;
            }
            values.swap(next);
        }
    }

    /// 値を、一番小さい値が from・一番大きい値が to になるように引き伸ばす。
    void Remap(std::vector<float>& values, float from, float to)
    {
        if (values.empty())
        {
            return;
        }
        const auto [minIt, maxIt] = std::minmax_element(values.begin(), values.end());
        const float minimum = *minIt;
        const float range   = *maxIt - minimum;
        for (float& v : values)
        {
            const float t = (range > 1e-6f) ? (v - minimum) / range : 0.5f;
            v = from + (to - from) * t;
        }
    }

    /// 高さ（-1〜1）を bands 段の段々にする。段の終わりの edge の幅だけ smoothstep でつなぐ。
    float Terrace(float h, int bands, float edge)
    {
        const float t     = (h * 0.5f + 0.5f) * static_cast<float>(bands);   // 0〜bands
        const float level = std::floor(t);
        const float frac  = t - level;
        const float s     = std::clamp((frac - (1.0f - edge)) / edge, 0.0f, 1.0f);
        const float step  = level + s * s * (3.0f - 2.0f * s);
        return std::clamp((step / static_cast<float>(bands)) * 2.0f - 1.0f, -1.0f, 1.0f);
    }

    /// 色用の高さ（0〜1）から土の段階を決める。
    int SoilBand(float colorHeight)
    {
        return std::clamp(static_cast<int>(colorHeight * Planet::kSoilBands), 0, Planet::kSoilBands - 1);
    }

    Color LerpColor(const Color& a, const Color& b, float t)
    {
        return Color(a.R() + (b.R() - a.R()) * t, a.G() + (b.G() - a.G()) * t,
                     a.B() + (b.B() - a.B()) * t, a.A() + (b.A() - a.A()) * t);
    }

    float Smoothstep(float edge0, float edge1, float x)
    {
        const float t = std::clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }

    /// 小さい順に並んだ values のうち、下から fraction の割合の所の値（0 なら一番小さい値）。
    float Quantile(const std::vector<float>& sorted, float fraction)
    {
        if (sorted.empty())
        {
            return 0.0f;
        }
        const size_t last  = sorted.size() - 1;
        const size_t index = (std::min)(static_cast<size_t>(std::clamp(fraction, 0.0f, 1.0f) * static_cast<float>(last)), last);
        return sorted[index];
    }

    /// current を target へ、最大 step だけ近づける。
    float MoveTowards(float current, float target, float step)
    {
        if (current < target) { return (std::min)(current + step, target); }
        return (std::max)(current - step, target);
    }

    /// 木の育ち具合（0〜1）から大きさの倍率を求める。最初に速く伸び、最後はゆっくり止まる（ease-out）。
    float TreeGrowScale(float progress)
    {
        const float t = 1.0f - std::clamp(progress, 0.0f, 1.0f);
        return 1.0f - t * t * t;
    }

    /// Y 軸を up に向ける回転行列（up のまわりの向きは yaw で決める）。
    Matrix4x4 AlignUp(const Vector3& up, float yaw)
    {
        // up とほぼ平行にならない軸を選んで、up に直交する 2 本の軸を作る。
        const Vector3 helper = (std::fabs(up.y) < 0.99f) ? Vector3(0.0f, 1.0f, 0.0f) : Vector3(1.0f, 0.0f, 0.0f);
        Vector3 right = helper.Cross(up);
        right.Normalize();
        Vector3 forward = right.Cross(up);
        forward.Normalize();

        // 行ベクトル（SimpleMath）の回転行列は、各行がローカルの X・Y・Z 軸になる。
        Matrix4x4 basis = Matrix4x4::Identity;
        basis._11 = right.x;   basis._12 = right.y;   basis._13 = right.z;
        basis._21 = up.x;      basis._22 = up.y;      basis._23 = up.z;
        basis._31 = forward.x; basis._32 = forward.y; basis._33 = forward.z;
        return Matrix4x4::CreateRotationY(yaw) * basis;
    }
}

Planet::Planet() = default;

Planet::~Planet()
{
    Dispose();
}

PlanetTerrain& Planet::GetSharedTerrain()
{
    return g_sharedTerrain;
}

PlanetGrowth& Planet::GetSharedGrowth()
{
    return g_sharedGrowth;
}

Curve& Planet::GetSharedTreeCurve()
{
    return g_treeCurve;
}

void Planet::NotifyTreeCurveChanged()
{
    ++g_treeCurveRevision;
}

PlanetRimLight& Planet::GetSharedRimLight()
{
    return g_rimLight;
}

void Planet::Init(const PlanetTerrain& terrain)
{
    Dispose();
    m_Terrain = terrain;

    m_Mesh = std::make_unique<PlanetMesh>();
    m_Mesh->Build(m_Terrain.subdivision);
    BuildTerrain();

    // 画面を開いたときは、途中から伸びていくのではなく、今の目標の姿で出す（木も最大の大きさで出す）。
    m_Growth          = g_sharedGrowth;
    m_GrowthApplied   = false;
    m_SpawnTreesGrown = true;
    ApplyGrowth();
    m_SpawnTreesGrown = false;

    m_Renderer = std::make_unique<CMeshRenderer>();
    m_Renderer->Init(*m_Mesh);

    // 色は頂点カラーで決めるので MATERIAL は白。vertexLightingVS は環境光にも頂点カラー × Ambient を使うので、Ambient も白にする。
    MATERIAL material{};
    material.Ambient       = Color(1.0f, 1.0f, 1.0f, 1.0f);
    material.Diffuse       = Color(1.0f, 1.0f, 1.0f, 1.0f);
    material.Specular      = Color(0.0f, 0.0f, 0.0f, 0.0f);
    material.Emission      = Color(0.0f, 0.0f, 0.0f, 0.0f);
    material.TextureEnable = FALSE;
    m_Material = std::make_unique<CMaterial>();
    m_Material->Create(material);

    m_Env = std::make_unique<CEnvironmentCube>();
    m_Env->Init();

    // 輪郭の光の球。色は毎フレーム頂点カラーで決めるので、マテリアルは白。
    m_ShellMesh = std::make_unique<PlanetMesh>();
    m_ShellMesh->Build(kShellSubdivision);
    m_ShellRenderer = std::make_unique<CMeshRenderer>();
    m_ShellRenderer->Init(*m_ShellMesh);
    MATERIAL shellMaterial{};
    shellMaterial.Diffuse       = Color(1.0f, 1.0f, 1.0f, 1.0f);
    shellMaterial.TextureEnable = FALSE;
    m_ShellMaterial = std::make_unique<CMaterial>();
    m_ShellMaterial->Create(shellMaterial);
}

void Planet::Rebuild(const PlanetTerrain& terrain)
{
    // 分割回数が変わると頂点の数が変わり、頂点バッファの大きさも変わるので、丸ごと作り直す。
    //   進み具合は作り直す前の表示のまま続ける。
    const PlanetGrowth growth = m_Growth;
    Init(terrain);
    m_Growth          = growth;
    m_GrowthApplied   = false;
    m_SpawnTreesGrown = true;   // 地形を作り直したときは、木も最大の大きさで出す
    ApplyGrowth();
    m_SpawnTreesGrown = false;
    if (m_Renderer)
    {
        m_Renderer->Modify(m_Mesh->GetVertices());
    }
}

void Planet::Dispose()
{
    m_ShellMaterial.reset();
    m_ShellRenderer.reset();
    m_ShellMesh.reset();
    m_Env.reset();
    m_Material.reset();
    m_Renderer.reset();
    m_Mesh.reset();
    m_ShapeHeights.clear();
    m_ColorHeights.clear();
    m_SortedShape.clear();
    m_SoilColors.clear();
    m_TreeOrder.clear();
    m_TreeRandom.clear();
    m_TreeCandidates.clear();
    m_CurveRevision = -1;
    m_TreeVertices.clear();
    m_TreeProgress.clear();
    m_GrowthApplied = false;
}

const Vector3& Planet::GetDirection(size_t vertex) const
{
    return m_Mesh->GetDirections()[vertex];
}

void Planet::BuildTerrain()
{
    const std::vector<Vector3>&               directions = m_Mesh->GetDirections();
    const std::vector<std::vector<uint32_t>>& neighbors  = m_Mesh->GetNeighbors();
    const size_t count  = directions.size();
    const Vector3 offset = SeedOffset(m_Terrain.seed);

    // ---- 起伏と色の高さ（ノイズ → ならし → 範囲をそろえる）----
    //   色用は起伏用と同じ地点を読むが、重ねる枚数を増やして細かい模様を足す。
    m_ShapeHeights.resize(count);
    m_ColorHeights.resize(count);
    for (size_t i = 0; i < count; ++i)
    {
        m_ShapeHeights[i] = SampleNoise(directions[i], m_Terrain.frequency, m_Terrain.shapeOctaves, offset);
        m_ColorHeights[i] = SampleNoise(directions[i], m_Terrain.frequency, m_Terrain.colorOctaves, offset);
    }
    Smooth(m_ShapeHeights, neighbors, m_Terrain.smoothPasses, m_Terrain.smoothAmount);
    Smooth(m_ColorHeights, neighbors, m_Terrain.smoothPasses, m_Terrain.smoothAmount);

    // fBm の値はシードによって範囲が変わる（おおよそ -0.7〜0.7）ので、星ごとに範囲をそろえる。
    //   起伏は -1〜1 にして heightScale を掛けるので、一番高い所がちょうど heightScale になる。
    //   色は 0〜1 にして、4 段階がどの星でも同じくらいの割合で出るようにする。
    Remap(m_ShapeHeights, -1.0f, 1.0f);
    Remap(m_ColorHeights, 0.0f, 1.0f);

    if (m_Terrain.terrace)
    {
        for (float& h : m_ShapeHeights)
        {
            h = Terrace(h, kSoilBands, kTerraceEdge);
        }
    }

    // ---- 進み具合の反映で使うものを用意する ----
    //   水位は「下から何割」で決めるので、起伏の高さを小さい順に並べておく。
    m_SortedShape = m_ShapeHeights;
    std::sort(m_SortedShape.begin(), m_SortedShape.end());

    m_SoilColors.resize(count);
    for (size_t i = 0; i < count; ++i)
    {
        m_SoilColors[i] = kSoilColors[SoilBand(m_ColorHeights[i])];
    }

    // 木を置く候補の順番。シードで混ぜておくと、本数が少なくても星全体にばらける
    //   （icosphere の頂点は作った順に場所が偏っているため、そのままの順番では使わない）。
    m_TreeOrder.resize(count);
    for (size_t i = 0; i < count; ++i)
    {
        m_TreeOrder[i] = static_cast<uint32_t>(i);
    }
    std::mt19937 random(Hash(m_Terrain.seed ^ 0x5eed7eeU));
    std::shuffle(m_TreeOrder.begin(), m_TreeOrder.end(), random);

    // 頂点ごとの乱数（0〜1）。毎回求めずに済むよう、ここで 1 回だけ求めて取っておく。
    m_TreeRandom.resize(count);
    for (size_t i = 0; i < count; ++i)
    {
        m_TreeRandom[i] = static_cast<float>(Hash(m_Terrain.seed ^ (static_cast<uint32_t>(i) * 0x9e3779b9U)) & 0xFFFFFFu) / 16777216.0f;
    }
    RebuildTreeCandidates();
}

void Planet::RebuildTreeCandidates()
{
    m_TreeCandidates.clear();
    for (uint32_t v : m_TreeOrder)
    {
        if (m_TreeRandom[v] < g_treeCurve.Evaluate(m_ColorHeights[v]))
        {
            m_TreeCandidates.push_back(v);
        }
    }
    m_CurveRevision = g_treeCurveRevision;
}

void Planet::ApplyGrowth()
{
    if (!m_Mesh)
    {
        return;
    }
    const std::vector<Vector3>& directions = m_Mesh->GetDirections();
    std::vector<VERTEX_3D>&     vertices   = m_Mesh->EditVertices();
    const size_t count = directions.size();

    // ---- 水位：起伏の低い方から、星の (water × 6 割) が水の下になる高さ ----
    const float seaFraction = std::clamp(m_Growth.water, 0.0f, 1.0f) * kMaxSeaFraction;
    const bool  hasSea      = seaFraction > 0.0f;
    const float seaLevel    = hasSea ? Quantile(m_SortedShape, seaFraction) : -2.0f;   // -2 は「どこも水の下にならない」
    const float lowest      = m_SortedShape.empty() ? -1.0f : m_SortedShape.front();

    // ---- 緑の境目：陸の頂点のうち、色用の高さが高い方から (green) の割合が緑になる高さ ----
    std::vector<float> landHeights;
    landHeights.reserve(count);
    for (size_t i = 0; i < count; ++i)
    {
        if (m_ShapeHeights[i] >= seaLevel)
        {
            landHeights.push_back(m_ColorHeights[i]);
        }
    }
    std::sort(landHeights.begin(), landHeights.end());
    const float greenFraction  = std::clamp(m_Growth.green, 0.0f, 1.0f);
    const bool  hasGreen       = greenFraction > 0.0f && !landHeights.empty();
    const float greenThreshold = hasGreen ? Quantile(landHeights, 1.0f - greenFraction) : 2.0f;   // 2 は「どこも緑にならない」

    // ---- 頂点の位置と色 ----
    for (size_t i = 0; i < count; ++i)
    {
        const float h          = m_ShapeHeights[i];
        const bool  underwater = h < seaLevel;

        // 水の下は水面の高さまで平らにする。
        vertices[i].Position = directions[i] * (1.0f + (underwater ? seaLevel : h) * m_Terrain.heightScale);

        if (underwater)
        {
            // 水面から深いほど濃い青にする。
            const float depth = (seaLevel - h) / (std::max)(seaLevel - lowest, 1e-4f);
            vertices[i].Diffuse = LerpColor(kShallowWater, kDeepWater, std::clamp(depth, 0.0f, 1.0f));
        }
        else
        {
            // 緑の境目付近は土と緑をまぜる（境目は値の変化に合わせて少しずつ動く）。
            const float g = hasGreen ? Smoothstep(greenThreshold - kGreenEdge, greenThreshold + kGreenEdge, m_ColorHeights[i]) : 0.0f;
            vertices[i].Diffuse = LerpColor(m_SoilColors[i], kGreenColors[SoilBand(m_ColorHeights[i])], g);
        }
    }
    ComputeNormals();

    // ---- 木：候補の一覧を順に見ていき、緑になっている頂点に (trees × kMaxTrees) 本まで立てる ----
    const int treeCount = static_cast<int>(std::lround(std::clamp(m_Growth.trees, 0.0f, 1.0f) * static_cast<float>(kMaxTrees)));

    // 今立っている木の育ち具合を覚えておき、選び直した後も立ち続ける木はその続きから育てる。
    std::unordered_map<uint32_t, float> previous;
    previous.reserve(m_TreeVertices.size());
    for (size_t i = 0; i < m_TreeVertices.size() && i < m_TreeProgress.size(); ++i)
    {
        previous.emplace(m_TreeVertices[i], m_TreeProgress[i]);
    }
    m_TreeVertices.clear();
    if (hasGreen)
    {
        for (uint32_t v : m_TreeCandidates)
        {
            if (static_cast<int>(m_TreeVertices.size()) >= treeCount)
            {
                break;
            }
            // 緑がしっかり付いている頂点だけ（境目の、まだ土に近い頂点には立てない）。
            if (m_ShapeHeights[v] >= seaLevel && m_ColorHeights[v] >= greenThreshold + kGreenEdge * 0.5f)
            {
                m_TreeVertices.push_back(v);
            }
        }
    }

    // 育ち具合：続けて立っている木はそのまま、新しく生えた木は 0 から（Init のときは最大）。
    //   選ばれなくなった木は previous に残るだけなので、そのまま消える。
    m_TreeProgress.resize(m_TreeVertices.size());
    for (size_t i = 0; i < m_TreeVertices.size(); ++i)
    {
        const auto it = previous.find(m_TreeVertices[i]);
        m_TreeProgress[i] = (it != previous.end()) ? it->second : (m_SpawnTreesGrown ? 1.0f : 0.0f);
    }

    m_AppliedGrowth = m_Growth;
    m_GrowthApplied = true;
}

void Planet::ComputeNormals()
{
    const std::vector<Vector3>& directions = m_Mesh->GetDirections();
    std::vector<VERTEX_3D>&     vertices   = m_Mesh->EditVertices();
    const size_t count = directions.size();

    // ---- 法線：周りの三角形の向きを足して平均する ----
    //   三角形の向き（巻き方）に頼らないよう、外向き（頂点の向きと同じ側）にそろえる。
    std::vector<Vector3> normals(count, Vector3(0.0f, 0.0f, 0.0f));
    const std::vector<unsigned int>& indices = m_Mesh->GetIndices();
    for (size_t i = 0; i + 2 < indices.size(); i += 3)
    {
        const uint32_t a = indices[i];
        const uint32_t b = indices[i + 1];
        const uint32_t c = indices[i + 2];
        Vector3 face = (vertices[b].Position - vertices[a].Position).Cross(vertices[c].Position - vertices[a].Position);
        if (face.Dot(directions[a]) < 0.0f)
        {
            face = -face;
        }
        normals[a] += face;   // 面積の大きい三角形ほど強く効く（外積の長さ＝面積の 2 倍）。
        normals[b] += face;
        normals[c] += face;
    }
    for (size_t i = 0; i < count; ++i)
    {
        Vector3 n = normals[i];
        n = (n.LengthSquared() > 1e-12f) ? n : directions[i];
        n.Normalize();
        vertices[i].Normal = n;
    }
}

void Planet::Update(float seconds)
{
    if (!m_Mesh || !m_Renderer)
    {
        return;
    }
    // 木を育てる（大きさの倍率は描くときに求めるので、ここでは育ち具合を進めるだけ）。
    const float growStep = (g_treeGrowSeconds > 0.0f) ? (std::max)(seconds, 0.0f) / g_treeGrowSeconds : 1.0f;
    for (float& progress : m_TreeProgress)
    {
        progress = (std::min)(progress + growStep, 1.0f);
    }

    const float step = g_growthSpeed * (std::max)(seconds, 0.0f);
    m_Growth.water = MoveTowards(m_Growth.water, g_sharedGrowth.water, step);
    m_Growth.green = MoveTowards(m_Growth.green, g_sharedGrowth.green, step);
    m_Growth.trees = MoveTowards(m_Growth.trees, g_sharedGrowth.trees, step);

    // 木の量のカーブが変わっていたら、候補を作り直してから反映する。
    const bool curveChanged = (m_CurveRevision != g_treeCurveRevision);
    if (curveChanged)
    {
        RebuildTreeCandidates();
    }

    // 見た目が変わるほど動いたときだけ、頂点バッファを書き換える（毎フレーム書き換えないため）。
    const bool changed = curveChanged || !m_GrowthApplied ||
        std::fabs(m_Growth.water - m_AppliedGrowth.water) > kApplyEpsilon ||
        std::fabs(m_Growth.green - m_AppliedGrowth.green) > kApplyEpsilon ||
        std::fabs(m_Growth.trees - m_AppliedGrowth.trees) > kApplyEpsilon ||
        (m_Growth.water == g_sharedGrowth.water && m_AppliedGrowth.water != g_sharedGrowth.water) ||
        (m_Growth.green == g_sharedGrowth.green && m_AppliedGrowth.green != g_sharedGrowth.green) ||
        (m_Growth.trees == g_sharedGrowth.trees && m_AppliedGrowth.trees != g_sharedGrowth.trees);
    if (changed)
    {
        ApplyGrowth();
        m_Renderer->Modify(m_Mesh->GetVertices());
    }
}

void Planet::Draw(const Matrix4x4& world, const Camera& camera, const Color& sunColor)
{
    if (!m_Renderer || !m_Material)
    {
        return;
    }
    CShader* shader = GameRender::GetVertexLightingShader();
    if (shader == nullptr)
    {
        return;
    }

    // 輪郭の光を先に描く（深度テストを切って描くので、この後の本体が真ん中を上書きし、輪郭の外側だけが残る）。
    DrawRimLight(world, camera, sunColor);

    Matrix4x4 worldForGPU = world;   // Renderer::SetWorldMatrix は const でないポインタを受け取るので、コピーして渡す。
    Renderer::SetWorldMatrix(&worldForGPU);
    shader->SetGPU();
    m_Material->SetGPU();
    m_Renderer->Draw();

    DrawTrees(world, camera);
}

void Planet::DrawRimLight(const Matrix4x4& world, const Camera& camera, const Color& sunColor)
{
    if (!m_ShellRenderer || !m_ShellMaterial)
    {
        return;
    }
    CShader* shader = GameRender::GetUnlitShader();
    if (shader == nullptr)
    {
        return;
    }
    const PlanetRimLight& rim = g_rimLight;

    // ---- 逆光の度合い：カメラから星への向き・星から恒星への向きの内積（1 で恒星が星の真後ろ）----
    //   恒星の向きは、平行光源（光が進む向き）の逆。
    const LIGHT   light  = Renderer::GetLight();
    Vector3       toSun  = -Vector3(light.Direction.x, light.Direction.y, light.Direction.z);
    toSun.Normalize();
    const Vector3 center = world.Translation();
    Vector3       toPlanet = center - camera.GetPosition();
    toPlanet.Normalize();
    const float   backlight = Smoothstep(rim.threshold, 1.0f, toPlanet.Dot(toSun));
    if (backlight <= 0.001f)
    {
        return;   // 恒星がカメラ側や横にある：輪郭から光は漏れないので描かない
    }

    // ---- 星の座標（半径 1 の球が星の大きさ）へ、カメラの位置と恒星の向きを直す ----
    Matrix4x4 inverse;
    world.Invert(inverse);
    const Vector3 cameraLocal = Vector3::Transform(camera.GetPosition(), inverse);
    Vector3       sunLocal    = Vector3::TransformNormal(toSun, inverse);
    sunLocal.Normalize();

    // ---- シェルの頂点の明るさ ----
    //   画面上で星の中心からどれだけ離れて見えるか（s）を、シェルの半径 rs で求め、
    //   星の輪郭（半径 1）で一番明るく、シェルの縁（半径 rs）で 0 になるように弱める。
    const float shellRadius = 1.0f + m_Terrain.heightScale + rim.thickness;
    std::vector<VERTEX_3D>&     vertices   = m_ShellMesh->EditVertices();
    const std::vector<Vector3>& directions = m_ShellMesh->GetDirections();
    for (size_t i = 0; i < vertices.size(); ++i)
    {
        const Vector3& n        = directions[i];
        Vector3        toCamera = cameraLocal - n * shellRadius;
        toCamera.Normalize();
        const float facing = std::fabs(n.Dot(toCamera));                           // 1：カメラに正面を向いている、0：輪郭
        const float s      = std::sqrt((std::max)(0.0f, 1.0f - facing * facing)) * shellRadius;
        const float t      = std::clamp((shellRadius - s) / (shellRadius - 1.0f), 0.0f, 1.0f);
        const float glow   = std::pow(t, rim.falloff);
        const float side   = std::pow(std::clamp(0.5f + 0.5f * n.Dot(sunLocal), 0.0f, 1.0f), rim.sunSide);
        const float k      = glow * side * backlight * rim.strength;
        vertices[i].Position = n;   // 大きさはワールド行列で広げる
        vertices[i].Diffuse  = Color(sunColor.R() * k, sunColor.G() * k, sunColor.B() * k, 1.0f);   // 恒星の色で光らせる
    }
    m_ShellRenderer->Modify(vertices);

    // ---- 描く：深度テストなし・加算合成（色だけ足し、透明度は変えない）・裏面も描く ----
    Matrix4x4 shellWorld = Matrix4x4::CreateScale(shellRadius) * world;
    Renderer::SetWorldMatrix(&shellWorld);
    Renderer::SetDepthEnable(false);
    Renderer::SetBlendState(BS_ADDITIVE);
    Renderer::DisableCulling(false);   // 名前と逆で、false が D3D11_CULL_NONE（裏面も描く）
    shader->SetGPU();
    m_ShellMaterial->SetGPU();
    m_ShellRenderer->Draw();
    Renderer::SetBlendState(BS_ALPHABLEND);
    Renderer::SetDepthEnable(true);
}

void Planet::DrawTrees(const Matrix4x4& world, const Camera& camera)
{
    if (m_TreeVertices.empty() || !m_Env)
    {
        return;
    }
    const std::shared_ptr<const CachedModel> tree = ModelCache::Get(GameModels::kTree);
    CShader* shader = GameRender::GetPbrShader();
    if (!tree || shader == nullptr)
    {
        return;
    }

    // 木のモデルの根元（AABB の底面の中心）を原点に移し、一番長い辺（高さ）を kTreeHeight にする。
    const float     scale = (tree->extent > 1e-6f) ? (kTreeHeight / tree->extent) : kTreeHeight;
    const Matrix4x4 fit   = Matrix4x4::CreateTranslation(-tree->center.x, -tree->boundsMin.y, -tree->center.z) *
                            Matrix4x4::CreateScale(scale);

    shader->SetGPU();
    m_Env->Update(camera);
    m_Env->Bind();

    const std::vector<VERTEX_3D>& vertices = m_Mesh->GetVertices();
    for (size_t i = 0; i < m_TreeVertices.size(); ++i)
    {
        const uint32_t v    = m_TreeVertices[i];
        const float    grow = TreeGrowScale(i < m_TreeProgress.size() ? m_TreeProgress[i] : 1.0f);
        if (grow <= 0.001f)
        {
            continue;   // 生えたばかりで、まだ見えないほど小さい
        }

        // 星の中心から外向き（頂点の向き）を木の上にして、地面の位置に立てる。
        //   木ごとの向きは、頂点の番号から決めた角度で回す（毎フレーム同じ向きになる）。
        const Vector3& up  = m_Mesh->GetDirections()[v];
        const float    yaw = static_cast<float>(Hash(v) % 6283u) * 0.001f;   // 0〜2π
        Matrix4x4 treeWorld = fit * Matrix4x4::CreateScale(grow) * AlignUp(up, yaw) *
                              Matrix4x4::CreateTranslation(vertices[v].Position) * world;
        Renderer::SetWorldMatrix(&treeWorld);
        tree->renderer->DrawPbr();
    }
}

void Planet::DrawDebugUI()
{
    ImGui::SetNextWindowSize(ImVec2(380.0f, 720.0f), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Planet Terrain"))
    {
        PlanetTerrain& t = g_sharedTerrain;

        int seed = static_cast<int>(t.seed);
        if (ImGui::InputInt("Seed", &seed))
        {
            t.seed = static_cast<uint32_t>(seed);
        }
        ImGui::SliderInt("Subdivision", &t.subdivision, 0, 6);
        ImGui::DragFloat("Frequency", &t.frequency, 0.01f, 0.1f, 10.0f);
        ImGui::SliderInt("Shape octaves", &t.shapeOctaves, 1, 8);
        ImGui::SliderInt("Color octaves", &t.colorOctaves, 1, 8);
        ImGui::DragFloat("Height scale", &t.heightScale, 0.001f, 0.0f, 0.2f, "%.3f");
        ImGui::SliderInt("Smooth passes", &t.smoothPasses, 0, 8);
        ImGui::SliderFloat("Smooth amount", &t.smoothAmount, 0.0f, 1.0f);
        ImGui::Checkbox("Terrace", &t.terrace);
        ImGui::Text("Vertices : %d", static_cast<int>(GetVertexCount()));

        ImGui::SeparatorText("Rim light (backlit only)");
        ImGui::DragFloat("Rim thickness", &g_rimLight.thickness, 0.001f, 0.005f, 0.5f, "%.3f");
        ImGui::DragFloat("Rim strength", &g_rimLight.strength, 0.01f, 0.0f, 10.0f);
        ImGui::DragFloat("Rim falloff", &g_rimLight.falloff, 0.05f, 0.1f, 10.0f);
        ImGui::DragFloat("Rim sun side", &g_rimLight.sunSide, 0.05f, 0.0f, 10.0f);
        ImGui::SliderFloat("Rim threshold", &g_rimLight.threshold, -1.0f, 0.99f);

        ImGui::SeparatorText("Growth (target)");
        PlanetGrowth& g = g_sharedGrowth;
        ImGui::SliderFloat("Water", &g.water, 0.0f, 1.0f);
        ImGui::SliderFloat("Green", &g.green, 0.0f, 1.0f);
        ImGui::SliderFloat("Trees", &g.trees, 0.0f, 1.0f);
        ImGui::SliderFloat("Speed (/s)", &g_growthSpeed, 0.0f, 1.0f);
        ImGui::DragFloat("Tree grow (s)", &g_treeGrowSeconds, 0.5f, 0.0f, 600.0f, "%.1f");
        ImGui::Text("Shown : water %.3f  green %.3f  trees %.3f", m_Growth.water, m_Growth.green, m_Growth.trees);
        ImGui::Text("Trees : %d", static_cast<int>(m_TreeVertices.size()));
        if (ImGui::Button("Jump to target"))
        {
            m_Growth        = g;
            m_GrowthApplied = false;   // 次の Update で反映する
        }

        ImGui::SeparatorText("Tree density (color height -> density)");
        if (CurveEditor::Draw("TreeDensity", g_treeCurve, 0.0f, 140.0f))
        {
            NotifyTreeCurveChanged();
        }
        ImGui::Text("Tree candidates : %d", static_cast<int>(m_TreeCandidates.size()));
        if (ImGui::Button("Save curve"))
        {
            PlanetSettings::Save();
        }
        ImGui::SameLine();
        if (ImGui::Button("Revert curve"))
        {
            PlanetSettings::Load();
        }
        if (!PlanetSettings::GetStatusMessage().empty())
        {
            ImGui::TextDisabled("%s", PlanetSettings::GetStatusMessage().c_str());
        }

        ImGui::SeparatorText("Terrain");
        if (ImGui::Button("Rebuild"))
        {
            Rebuild(t);
        }
        ImGui::SameLine();
        if (ImGui::Button("Random seed"))
        {
            t.seed = Hash(t.seed + 0x9e3779b9U);
            Rebuild(t);
        }
        ImGui::SameLine();
        if (ImGui::Button("Reset"))
        {
            t = PlanetTerrain{};
            Rebuild(t);
        }
    }
    ImGui::End();
}
