#pragma once
//==============================================================================
// PlanetSurface.h
//
//  自分の星の中身（全体で 1 つ）。画面ごとの Planet は、ここで計算した結果を描くだけにする。
//  ・地形：頂点の向きをパーリンノイズ（fBm）に入れて、起伏の高さと色用の高さを決める。
//      起伏：粗い成分だけ（PlanetTerrain::shapeOctaves）。細かい成分で 1 つの頂点だけが尖るのを防ぐ。
//      色　：細かい成分まで（PlanetTerrain::colorOctaves）。模様に変化を出す。
//    どちらも隣の頂点の平均へ近づける処理（ならし）をかけ、土の色は色用の高さで 4 段階に分ける。
//    木の候補（シードで混ぜた順のうち「頂点ごとの乱数 < 木の量のカーブの値」の頂点）もここで作る。
//    地形の計算は、Build を呼んだとき（起動時・星を変えたとき・Debug の Rebuild）だけ行う。
//  ・今の状態：今の進み具合（水・緑・木）と、立っている木の一覧（頂点の番号と育ち具合）。
//    Advance で今の進み具合を目標（Planet::GetSharedGrowth）へ近づけ、木を育てる。
//    PlanetProgress（IdleProgressManager に登録した放置の要素）から毎フレーム 1 回呼ばれるので、
//    どの画面を出していても（タイトル画面の間も）進む。
//  ・頂点の位置・色・法線：今の進み具合から計算して、全体で 1 つの頂点の配列に入れる。
//      水：起伏の低い所から順にたまる（1 で星の 6 割）。水の下の頂点は水面の高さまで平らにする。
//      緑：色用の高さが高い所から順に、土が緑に変わる（割合は星全体で数えるので、水位が上がっても緑は後退しない）。
//      木：緑の頂点に、候補の順に（trees × Planet::kMaxTrees）本まで立てる。新しく生えた木は育ち具合 0 から。
//    計算し直すのは最大 kApplyInterval 秒に 1 回（目標に着いたときは待たずに反映する）。
//    計算し直すたびに GetRevision が増えるので、Planet はそれを見て頂点バッファへ書き写す。
//
//  使い方
//    PlanetSurface::Get().Build(Planet::GetSharedTerrain(), false);   // 起動時（PlanetProgress の ReadSave・StartNew の中）
//    PlanetSurface::Get().Advance(seconds);                           // 毎フレーム（PlanetProgress から。IdleProgressManager が呼ぶ）
//==============================================================================

#include <cstdint>
#include <memory>
#include <vector>
#include "Planet.h"
#include "../system/renderer.h"   // VERTEX_3D

class PlanetMesh;

/// 木 1 本の状態。
struct PlanetTree
{
    uint32_t vertex   = 0;      ///< 木を立てる頂点の番号。
    float    progress = 0.0f;   ///< 育ち具合（0〜1。1 で最大の大きさ）。
};

class PlanetSurface
{
public:
    /// 頂点を計算し直す間隔の最小 [s]（1 秒に最大 4 回。頂点バッファの書き換えを減らすため）。
    static constexpr float kApplyInterval = 0.25f;

    /// 全体で 1 つの星の中身。
    static PlanetSurface& Get();

    PlanetSurface();
    ~PlanetSurface();

    PlanetSurface(const PlanetSurface&) = delete;
    PlanetSurface& operator=(const PlanetSurface&) = delete;

    /**
     * @brief 地形を計算し、今の進み具合で頂点と木の一覧を作ります。
     * @param terrain   地形の値。
     * @param keepTrees true なら、同じ頂点に立っていた木の育ち具合を引き継ぐ（Debug の Rebuild 用）。
     *                  新しく立つ木は最大の大きさで出す。false なら木の一覧を空にしてから作る。
     */
    void Build(const PlanetTerrain& terrain, bool keepTrees);
    /// 地形を計算済みか。
    bool IsBuilt() const { return m_Mesh != nullptr; }

    /// 時間を seconds 秒進める（今の進み具合を目標へ近づけ、木を育て、必要なら頂点を計算し直す）。
    /// 毎フレーム PlanetProgress から呼ばれる（0.1 秒までに抑えてある）。
    void Advance(float seconds);
    /// 閉じていた間を区切った 1 回ぶん（最大 10 秒）進める。今の値・木の一覧・育ち具合だけで、頂点は計算しない。
    /// 途中で生えた木も、生えた後の時間だけ育つ。
    void AdvanceOfflineStep(float seconds);
    /// 閉じていた間を進め終わったときに呼ぶ（頂点を 1 回だけ計算する）。
    void FinishOffline();
    /// これ以上進めても変わらないか（今の値が目標に着いていて、全部の木が育ちきっている）。
    bool IsSettled() const;

    /// 今の状態を入れる（セーブから読んだとき）。木は今の地形の候補にある頂点だけ残し、すぐに反映する。
    void SetState(const PlanetGrowth& current, const std::vector<PlanetTree>& trees);
    /// 今の進み具合を目標にそろえて、すぐに反映する（Debug の Jump to target 用。新しい木は 0 から育つ）。
    void JumpToTarget();

    /// 地形の値（最後に Build したもの）。
    const PlanetTerrain& GetTerrain() const { return m_Terrain; }
    /// 今の進み具合（目標へ近づいている途中の値）。
    const PlanetGrowth& GetCurrentGrowth() const { return m_Current; }
    /// 立っている木の一覧（候補の順）。
    const std::vector<PlanetTree>& GetTrees() const { return m_Trees; }

    /// 頂点バッファを作るためのメッシュ（CMeshRenderer::Init に渡す）。Build の前は nullptr。
    PlanetMesh* GetMesh() { return m_Mesh.get(); }
    /// 位置・色・法線を入れた頂点（頂点バッファへ書き写す）。
    const std::vector<VERTEX_3D>& GetVertices() const;
    /// 頂点の向き（半径 1 の球面上の位置）。
    const Vector3& GetDirection(size_t vertex) const;
    /// 頂点の数。
    size_t GetVertexCount() const { return m_ShapeHeights.size(); }
    /// 木の候補の数（Debug の表示用）。
    size_t GetCandidateCount() const { return m_TreeCandidates.size(); }

    /// 頂点を計算し直すたびに増える（Planet が頂点バッファへ書き写すかを決める）。
    int GetRevision() const { return m_Revision; }
    /// 地形を作り直すたびに増える（頂点の数が変わることがあるので、Planet は頂点バッファを作り直す）。
    int GetBuildRevision() const { return m_BuildRevision; }

    /// 今の進み具合が目標へ近づく速さ（1 秒あたり）。Debug で変える。
    float& EditGrowthSpeed() { return m_GrowthSpeed; }
    /// 新しく生えた木が最大の大きさになるまでの時間 [s]。Debug で変える。
    float& EditTreeGrowSeconds() { return m_TreeGrowSeconds; }

private:
    /// 今の進み具合から求める、水位と緑の境目。
    struct Levels
    {
        float seaLevel       = -2.0f;   ///< これより低い頂点は水の下（-2 で水なし）。
        float lowest         = -1.0f;   ///< 一番低い起伏（水の深さの色に使う）。
        bool  hasGreen       = false;
        float greenThreshold = 2.0f;    ///< 色用の高さがこれより高い頂点は緑（2 で緑なし）。
    };

    /// 地形（起伏・色用の高さ・土の色・木を調べる順と乱数）を計算する。
    void BuildTerrain();
    /// 木の候補の一覧を、今の木の量のカーブで作り直す。
    void RebuildTreeCandidates();
    /// 今の進み具合から、水位と緑の境目を求める（並べた表から引くだけなので軽い）。
    Levels ComputeLevels() const;
    /// 今の進み具合を、頂点の位置・色・法線と木の一覧に反映する。
    void ApplyGrowth();
    /// 木の一覧だけを選び直す（頂点は計算しない。閉じていた間を進めるときに使う）。
    void SelectTrees(const Levels& levels);
    /// 頂点の位置から法線を作り直す。
    void ComputeNormals();

    PlanetTerrain                 m_Terrain;
    std::unique_ptr<PlanetMesh>   m_Mesh;
    std::vector<float>            m_ShapeHeights;     // 起伏の高さ（-1〜1）。
    std::vector<float>            m_ColorHeights;     // 色用の高さ（0〜1）。
    std::vector<float>            m_SortedShape;      // 起伏の高さを小さい順に並べたもの（水位を割合から求めるため）。
    std::vector<float>            m_SortedColor;      // 色用の高さを小さい順に並べたもの（緑の境目を割合から求めるため）。
    std::vector<Color>            m_SoilColors;       // 頂点ごとの土の色。
    std::vector<uint32_t>         m_TreeOrder;        // 木を置く頂点を調べる順番（シードで混ぜてある）。
    std::vector<float>            m_TreeRandom;       // 頂点ごとの乱数（0〜1）。地形を作るときに 1 回だけ求める。
    std::vector<uint32_t>         m_TreeCandidates;   // 木の候補（m_TreeOrder の順のうち、乱数 < カーブの値の頂点）。
    int                           m_CurveRevision = -1;   // 候補を作ったときのカーブの版（変わったら作り直す）。

    PlanetGrowth                  m_Current;          // 今の進み具合。
    PlanetGrowth                  m_Applied;          // 最後に頂点へ反映した進み具合。
    bool                          m_HasApplied = false;
    std::vector<PlanetTree>       m_Trees;            // 立っている木。
    bool                          m_SpawnTreesGrown = false;   // true の間に新しく立った木は、最初から最大の大きさにする。
    float                         m_ApplyTimer = 0.0f;         // 前に頂点を計算してからの時間 [s]。

    int                           m_Revision      = 0;
    int                           m_BuildRevision = 0;
    float                         m_GrowthSpeed     = 0.05f;   // 0→1 で 20 秒。
    float                         m_TreeGrowSeconds = Planet::kTreeGrowSeconds;
};
