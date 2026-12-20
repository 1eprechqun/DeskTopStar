#include "PlanetSurface.h"

#include <algorithm>
#include <cmath>
#include <random>
#include <unordered_map>
#include <unordered_set>
#include "PlanetMesh.h"
#include "../system/stb_perlin.h"

namespace
{
    constexpr float kLacunarity  = 2.0f;   // fBm で 1 枚ごとに細かさを何倍にするか。
    constexpr float kGain        = 0.5f;   // fBm で 1 枚ごとに強さを何倍にするか。
    constexpr float kTerraceEdge = 0.3f;   // 段丘の段の境目の幅（段の高さに対する割合）。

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
    constexpr float kApplyEpsilon = 0.001f;  // これより小さい変化では頂点を計算し直さない。
    constexpr float kOfflineStep  = 10.0f;   // 閉じていた間を進めるときに区切る時間 [s]（途中で生えた木の育ち始めのずれは、これ以下）。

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

    /// 2 つの進み具合が同じか。
    bool SameGrowth(const PlanetGrowth& a, const PlanetGrowth& b)
    {
        return a.water == b.water && a.green == b.green && a.trees == b.trees;
    }

    /// 見た目が変わるほど動いたか。
    bool MovedEnough(const PlanetGrowth& a, const PlanetGrowth& b)
    {
        return std::fabs(a.water - b.water) > kApplyEpsilon ||
               std::fabs(a.green - b.green) > kApplyEpsilon ||
               std::fabs(a.trees - b.trees) > kApplyEpsilon;
    }
}

PlanetSurface& PlanetSurface::Get()
{
    // 関数の中の static 変数にして、初めて呼ばれたときに作る（グローバル変数の初期化順の問題を避けるため）。
    static PlanetSurface s_surface;
    return s_surface;
}

PlanetSurface::PlanetSurface() = default;
PlanetSurface::~PlanetSurface() = default;

void PlanetSurface::Build(const PlanetTerrain& terrain, bool keepTrees)
{
    if (!keepTrees)
    {
        m_Trees.clear();
    }
    m_Terrain = terrain;

    m_Mesh = std::make_unique<PlanetMesh>();
    m_Mesh->Build(m_Terrain.subdivision);
    BuildTerrain();

    // 分割回数が変わると頂点の番号が変わるので、範囲の外の木は捨てる（残った木も ApplyGrowth で選び直す）。
    const uint32_t count = static_cast<uint32_t>(m_ShapeHeights.size());
    m_Trees.erase(std::remove_if(m_Trees.begin(), m_Trees.end(),
                                 [count](const PlanetTree& tree) { return tree.vertex >= count; }),
                  m_Trees.end());

    // 地形を作り直したときに新しく立つ木は、最初から最大の大きさで出す。
    m_SpawnTreesGrown = true;
    ApplyGrowth();
    m_SpawnTreesGrown = false;

    ++m_BuildRevision;
    ++m_Revision;
}

void PlanetSurface::Update(uint64_t deltaTime)
{
    Advance((std::min)(static_cast<float>(deltaTime) / 1000000.0f, 0.1f));
}

void PlanetSurface::Advance(float seconds)
{
    if (!m_Mesh)
    {
        return;
    }
    seconds = (std::max)(seconds, 0.0f);

    // 木を育てる（大きさの倍率は描くときに求めるので、ここでは育ち具合を進めるだけ）。
    const float growStep = (m_TreeGrowSeconds > 0.0f) ? seconds / m_TreeGrowSeconds : 1.0f;
    for (PlanetTree& tree : m_Trees)
    {
        tree.progress = (std::min)(tree.progress + growStep, 1.0f);
    }

    // 今の進み具合を目標へ近づける。
    const PlanetGrowth& target = Planet::GetSharedGrowth();
    const float step = m_GrowthSpeed * seconds;
    m_Current.water = MoveTowards(m_Current.water, target.water, step);
    m_Current.green = MoveTowards(m_Current.green, target.green, step);
    m_Current.trees = MoveTowards(m_Current.trees, target.trees, step);

    // 木の量のカーブが変わっていたら、候補を作り直す（待たずに反映する）。
    const bool curveChanged = (m_CurveRevision != Planet::GetTreeCurveRevision());
    if (curveChanged)
    {
        RebuildTreeCandidates();
    }

    // 頂点の計算し直しは最大 kApplyInterval 秒に 1 回。目標に着いたとき（最後の値）は待たずに反映する。
    m_ApplyTimer += seconds;
    const bool moved   = !m_HasApplied || MovedEnough(m_Current, m_Applied);
    const bool reached = SameGrowth(m_Current, target) && !SameGrowth(m_Applied, target);
    if (curveChanged || reached || (moved && m_ApplyTimer >= kApplyInterval))
    {
        ApplyGrowth();
        ++m_Revision;
    }
}

void PlanetSurface::AdvanceOffline(float seconds)
{
    if (!m_Mesh || seconds <= 0.0f)
    {
        return;
    }
    // kOfflineStep 秒ずつ区切って進める。途中で新しく生えた木も、生えた後の時間だけ育つようにするため。
    //   区切りごとに行うのは今の値・木の一覧・育ち具合だけ（軽い）。頂点の計算（重い）は最後に 1 回だけ行う。
    const PlanetGrowth& target   = Planet::GetSharedGrowth();
    const float         growRate = (m_TreeGrowSeconds > 0.0f) ? 1.0f / m_TreeGrowSeconds : 0.0f;
    while (seconds > 0.0f)
    {
        const float step = (std::min)(seconds, kOfflineStep);
        seconds -= step;

        // 立っている木を育てる（木が育つ時間が 0 のときは、すぐ最大）。
        for (PlanetTree& tree : m_Trees)
        {
            tree.progress = (growRate > 0.0f) ? (std::min)(tree.progress + step * growRate, 1.0f) : 1.0f;
        }

        // 今の進み具合を目標へ近づけ、木の一覧を選び直す（新しく生えた木は 0 から）。
        const float        move   = m_GrowthSpeed * step;
        const PlanetGrowth before = m_Current;
        m_Current.water = MoveTowards(m_Current.water, target.water, move);
        m_Current.green = MoveTowards(m_Current.green, target.green, move);
        m_Current.trees = MoveTowards(m_Current.trees, target.trees, move);

        // 今の値が動いたときだけ、木の一覧を選び直す（動いていなければ、選ばれる木は変わらない）。
        if (!SameGrowth(before, m_Current))
        {
            SelectTrees(ComputeLevels());
        }
        // 目標に着いていて、全部の木が育ちきっていれば、残りの時間で変わるものはないので打ち切る。
        else if (SameGrowth(m_Current, target) &&
                 std::all_of(m_Trees.begin(), m_Trees.end(), [](const PlanetTree& t) { return t.progress >= 1.0f; }))
        {
            break;
        }
    }
    ApplyGrowth();
    ++m_Revision;
}

void PlanetSurface::SetState(const PlanetGrowth& current, const std::vector<PlanetTree>& trees)
{
    m_Current.water = std::clamp(current.water, 0.0f, 1.0f);
    m_Current.green = std::clamp(current.green, 0.0f, 1.0f);
    m_Current.trees = std::clamp(current.trees, 0.0f, 1.0f);

    // 今の地形の候補にある頂点だけ残す（分割回数や木の量のカーブを変えて番号が合わなくなったときのため）。
    const std::unordered_set<uint32_t> candidates(m_TreeCandidates.begin(), m_TreeCandidates.end());
    m_Trees.clear();
    for (const PlanetTree& tree : trees)
    {
        if (candidates.count(tree.vertex) != 0)
        {
            m_Trees.push_back({ tree.vertex, std::clamp(tree.progress, 0.0f, 1.0f) });
        }
    }
    ApplyGrowth();
    ++m_Revision;
}

void PlanetSurface::JumpToTarget()
{
    m_Current = Planet::GetSharedGrowth();
    ApplyGrowth();
    ++m_Revision;
}

const std::vector<VERTEX_3D>& PlanetSurface::GetVertices() const
{
    return m_Mesh->GetVertices();
}

const Vector3& PlanetSurface::GetDirection(size_t vertex) const
{
    return m_Mesh->GetDirections()[vertex];
}

void PlanetSurface::BuildTerrain()
{
    const std::vector<Vector3>&               directions = m_Mesh->GetDirections();
    const std::vector<std::vector<uint32_t>>& neighbors  = m_Mesh->GetNeighbors();
    const size_t  count  = directions.size();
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
            h = Terrace(h, Planet::kSoilBands, kTerraceEdge);
        }
    }

    // ---- 進み具合の反映で使うものを用意する ----
    //   水位は「下から何割」で決めるので、起伏の高さを小さい順に並べておく。
    m_SortedShape = m_ShapeHeights;
    std::sort(m_SortedShape.begin(), m_SortedShape.end());
    //   緑の境目も「上から何割」で決めるので、色用の高さを小さい順に並べておく（水位に左右されないよう、星全体で）。
    m_SortedColor = m_ColorHeights;
    std::sort(m_SortedColor.begin(), m_SortedColor.end());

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

void PlanetSurface::RebuildTreeCandidates()
{
    const Curve& curve = Planet::GetSharedTreeCurve();
    m_TreeCandidates.clear();
    for (uint32_t v : m_TreeOrder)
    {
        if (m_TreeRandom[v] < curve.Evaluate(m_ColorHeights[v]))
        {
            m_TreeCandidates.push_back(v);
        }
    }
    m_CurveRevision = Planet::GetTreeCurveRevision();
}

PlanetSurface::Levels PlanetSurface::ComputeLevels() const
{
    Levels levels;

    // ---- 水位：起伏の低い方から、星の (water × 6 割) が水の下になる高さ ----
    const float seaFraction = std::clamp(m_Current.water, 0.0f, 1.0f) * Planet::kMaxSeaFraction;
    levels.seaLevel = (seaFraction > 0.0f) ? Quantile(m_SortedShape, seaFraction) : -2.0f;   // -2 は「どこも水の下にならない」
    levels.lowest   = m_SortedShape.empty() ? -1.0f : m_SortedShape.front();

    // ---- 緑の境目：星全体の頂点のうち、色用の高さが高い方から (green) の割合が緑になる高さ ----
    //   陸だけで決めると、水位が上がって陸が減ったときに緑の数も減り、緑が後退して見えるので、星全体で決める
    //   （水の下になった所は水の色になる）。
    const float greenFraction = std::clamp(m_Current.green, 0.0f, 1.0f);
    levels.hasGreen       = greenFraction > 0.0f && !m_SortedColor.empty();
    levels.greenThreshold = levels.hasGreen ? Quantile(m_SortedColor, 1.0f - greenFraction) : 2.0f;   // 2 は「どこも緑にならない」
    return levels;
}

void PlanetSurface::ApplyGrowth()
{
    if (!m_Mesh)
    {
        return;
    }
    const std::vector<Vector3>& directions = m_Mesh->GetDirections();
    std::vector<VERTEX_3D>&     vertices   = m_Mesh->EditVertices();
    const size_t count  = directions.size();
    const Levels levels = ComputeLevels();

    // ---- 頂点の位置と色 ----
    for (size_t i = 0; i < count; ++i)
    {
        const float h          = m_ShapeHeights[i];
        const bool  underwater = h < levels.seaLevel;

        // 水の下は水面の高さまで平らにする。
        vertices[i].Position = directions[i] * (1.0f + (underwater ? levels.seaLevel : h) * m_Terrain.heightScale);

        if (underwater)
        {
            // 水面から深いほど濃い青にする。
            const float depth = (levels.seaLevel - h) / (std::max)(levels.seaLevel - levels.lowest, 1e-4f);
            vertices[i].Diffuse = LerpColor(kShallowWater, kDeepWater, std::clamp(depth, 0.0f, 1.0f));
        }
        else
        {
            // 緑の境目付近は土と緑をまぜる（境目は値の変化に合わせて少しずつ動く）。
            const float g = levels.hasGreen
                ? Smoothstep(levels.greenThreshold - kGreenEdge, levels.greenThreshold + kGreenEdge, m_ColorHeights[i]) : 0.0f;
            vertices[i].Diffuse = LerpColor(m_SoilColors[i], kGreenColors[SoilBand(m_ColorHeights[i])], g);
        }
    }
    ComputeNormals();
    SelectTrees(levels);

    m_Applied    = m_Current;
    m_HasApplied = true;
    m_ApplyTimer = 0.0f;
}

void PlanetSurface::SelectTrees(const Levels& levels)
{
    // ---- 木：候補の一覧を順に見ていき、緑になっている頂点に (trees × kMaxTrees) 本まで立てる ----
    const int treeCount = static_cast<int>(std::lround(std::clamp(m_Current.trees, 0.0f, 1.0f) * static_cast<float>(Planet::kMaxTrees)));

    // 今立っている木の育ち具合を覚えておき、選び直した後も立ち続ける木はその続きから育てる。
    std::unordered_map<uint32_t, float> previous;
    previous.reserve(m_Trees.size());
    for (const PlanetTree& tree : m_Trees)
    {
        previous.emplace(tree.vertex, tree.progress);
    }

    // 続けて立っている木はそのまま、新しく生えた木は 0 から（地形を作り直したときは最大）。
    //   選ばれなくなった木は previous に残るだけなので、そのまま消える。
    m_Trees.clear();
    if (levels.hasGreen)
    {
        for (uint32_t v : m_TreeCandidates)
        {
            if (static_cast<int>(m_Trees.size()) >= treeCount)
            {
                break;
            }
            // 緑がしっかり付いている頂点だけ（境目の、まだ土に近い頂点には立てない）。
            if (m_ShapeHeights[v] >= levels.seaLevel && m_ColorHeights[v] >= levels.greenThreshold + kGreenEdge * 0.5f)
            {
                const auto it = previous.find(v);
                const float progress = (it != previous.end()) ? it->second : (m_SpawnTreesGrown ? 1.0f : 0.0f);
                m_Trees.push_back({ v, progress });
            }
        }
    }
}

void PlanetSurface::ComputeNormals()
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
