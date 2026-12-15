#pragma once
//==============================================================================
// Planet.h
//
//  自分の星の描画。
//  ・形は icosphere（PlanetMesh）。頂点の向きをパーリンノイズ（fBm）に入れて、地形の高さを決める。
//  ・起伏用と色用で、重ねるノイズの枚数（オクターブ）を分ける。
//      起伏：粗い成分だけ（初期値 3 枚）。細かい成分で 1 つの頂点だけが持ち上がって尖るのを防ぐ。
//      色　：細かい成分まで（初期値 5 枚）。模様に変化を出す。
//  ・どちらの高さも、隣の頂点の平均へ近づける処理（ならし）をかけてから使う。
//  ・土の色は高さで 4 段階（暗い土・土・明るい土・乾いた土）に分ける。
//  ・テラフォーミングの進み具合（PlanetGrowth：水・緑・木。それぞれ 0〜1）を見た目に反映する。
//      水：起伏の低い所から順にたまる（1 で星の 6 割）。水の下の頂点は水面の高さまで平らにする。
//      緑：陸の高い所から順に、土が緑に変わる。
//      木：緑の頂点からシードで決めた順に選んで立てる（1 で kMaxTrees 本）。
//          高さ（色用の高さ）ごとの生えやすさを木の量のカーブ（GetSharedTreeCurve）で決める。
//          頂点ごとの乱数は地形を作るときに 1 回だけ求めて取っておき、「乱数 < カーブの値」の頂点だけを候補にする。
//          候補の一覧は、地形を作ったときとカーブを変えたときだけ作り直す。
//          新しく生えた木は大きさ 0 から kTreeGrowSeconds 秒かけて最大まで大きくなる（ease-out）。
//          木が減るときはすぐに消す。画面を開いたとき（Init）に立っている木は、最大の大きさで出す。
//    表示する値は目標の値へゆっくり近づけ、変わったときだけ頂点バッファ（位置・色・法線）を書き換える。
//  ・輪郭の光（リムライト）：恒星が星の向こう側にあり、輪郭から光が漏れ出る位置関係のときだけ付ける。
//    星より少し大きい球（シェル）を、深度テストを切って加算合成で描き、その後に星の本体で真ん中を上書きする。
//    シェルの頂点の明るさは毎フレーム CPU で求める（輪郭に近いほど明るく、外へ向かって弱く、恒星の側ほど強く）。
//  ・地形の値（PlanetTerrain）と進み具合の目標（PlanetGrowth）は全体で共有する
//    （GetSharedTerrain・GetSharedGrowth）。自分の星の画面とステーションの背景で同じ星にするため。
//    Debug の ImGui パネル「Planet Terrain」で変えられる（保存はしない）。
//
//  使い方
//    Planet planet;
//    planet.Init(Planet::GetSharedTerrain());
//    planet.Update(seconds);          // 進み具合を目標へ近づける
//    planet.Draw(world, camera, Sun::GetSharedLook().color);   // 大きさ（半径）・回転・位置は world 行列で渡す。camera は木（PBR）に使う
//==============================================================================

#include <cstdint>
#include <memory>
#include <vector>
#include "Curve.h"
#include "../system/commontypes.h"

class PlanetMesh;
class CMeshRenderer;
class CMaterial;
class CEnvironmentCube;
class Camera;

/// 地形の作り方の値。
struct PlanetTerrain
{
    uint32_t seed          = 20261214;   ///< シード（同じ値なら同じ地形になる）。セーブデータを作るときにプレイヤーごとの値にする。
    int      subdivision   = 5;          ///< icosphere の分割回数（5 で頂点 10,242）。
    float    frequency     = 1.6f;       ///< ノイズの細かさ（大きいほど模様が小さくなる）。
    int      shapeOctaves  = 3;          ///< 起伏に使うノイズの枚数。
    int      colorOctaves  = 5;          ///< 色に使うノイズの枚数。
    float    heightScale   = 0.055f;     ///< 起伏の大きさ（半径に対する割合。高さ -1〜1 にこれを掛ける）。
    int      smoothPasses  = 2;          ///< ならしの回数。
    float    smoothAmount  = 0.5f;       ///< ならしの強さ（1 回で隣の平均へ近づける割合。0〜1）。
    bool     terrace       = true;       ///< 起伏を色の段に合わせて段々にするか（段丘）。
};

/// 輪郭の光（リムライト）の値。光の色は恒星の色（Planet::Draw の sunColor）を使う。
struct PlanetRimLight
{
    float thickness = 0.06f;   ///< 光の厚み（地形の一番高い所から外へ。半径に対する割合）。
    float strength  = 1.2f;    ///< 光の強さ。
    float falloff   = 2.0f;    ///< 外へ向かって弱まる速さ（大きいほど輪郭の近くに集まる）。
    float sunSide   = 2.0f;    ///< 恒星の側への寄り方（大きいほど恒星の側だけが光る）。
    float threshold = 0.2f;    ///< 逆光の度合い（-1〜1。1 で恒星が真後ろ）がこれを超えたら光り始める。
};

/// テラフォーミングの進み具合（どれも 0〜1）。
struct PlanetGrowth
{
    float water = 0.0f;   ///< 水（1 で星の 6 割が海）。
    float green = 0.0f;   ///< 緑（陸のうち緑になった割合）。
    float trees = 0.0f;   ///< 木（1 で Planet::kMaxTrees 本）。
};

class Planet
{
public:
    /// 色の段階の数（暗い土・土・明るい土・乾いた土）。
    static constexpr int   kSoilBands     = 4;
    /// water が 1 のときに海になる割合（星の頂点のうち、起伏の低い方から）。
    static constexpr float kMaxSeaFraction = 0.6f;
    /// trees が 1 のときの木の本数（仮）。
    static constexpr int   kMaxTrees      = 250;
    /// 木の高さ（星の半径に対する割合。仮）。
    static constexpr float kTreeHeight    = 0.08f;
    /// 新しく生えた木が最大の大きさになるまでの時間 [s]（初期値。Debug で変えられる）。
    static constexpr float kTreeGrowSeconds = 300.0f;

    Planet();
    ~Planet();

    Planet(const Planet&) = delete;
    Planet& operator=(const Planet&) = delete;

    /// 全体で共有する地形の値（自分の星の画面とステーションの背景で同じ星にするため）。
    static PlanetTerrain& GetSharedTerrain();
    /// 全体で共有する進み具合の目標。表示はこの値へゆっくり近づく。
    static PlanetGrowth& GetSharedGrowth();
    /// 全体で共有する木の量のカーブ（横軸：色用の高さ 0〜1、縦軸：木の生えやすさ 0〜1）。
    static Curve& GetSharedTreeCurve();
    /// 木の量のカーブを変えたときに呼ぶ（各 Planet が次の Update で木の候補を作り直す）。
    static void NotifyTreeCurveChanged();
    /// 全体で共有する輪郭の光の値。
    static PlanetRimLight& GetSharedRimLight();

    /// 地形を作り、頂点バッファ・マテリアルを作る。Renderer::Init の後に呼ぶこと。
    void Init(const PlanetTerrain& terrain);
    /// 地形の値を変えて作り直す。
    void Rebuild(const PlanetTerrain& terrain);
    /// GPU のリソースを解放する。デストラクタからも呼ばれる。
    void Dispose();

    /// 表示している進み具合を、目標へ近づける（変わったら頂点バッファと木の置き場所を作り直す）。
    void Update(float seconds);

    /// 描く（輪郭の光 → 地面 → 木）。平行光源は先に GameRender::ApplySunLight で設定しておくこと
    /// （恒星の向きは Renderer の平行光源から読む）。
    /// camera は輪郭の光の計算と、木を PBR で描くときの定数バッファ（b7）に使う。
    /// sunColor は恒星の色（輪郭の光の色に使う）。
    void Draw(const Matrix4x4& world, const Camera& camera, const Color& sunColor);

    /// Debug の ImGui パネル「Planet Terrain」（共有の地形の値を変えて、この星を作り直す）。
    void DrawDebugUI();

    /// 頂点の数。
    size_t GetVertexCount() const { return m_ShapeHeights.size(); }
    /// 頂点の向き（半径 1 の球面上の位置）。
    const Vector3& GetDirection(size_t vertex) const;
    /// 頂点の起伏の高さ（-1〜1）。
    float GetShapeHeight(size_t vertex) const { return m_ShapeHeights[vertex]; }
    /// 頂点の色用の高さ（0〜1。星全体の一番低い所が 0、一番高い所が 1）。
    float GetColorHeight(size_t vertex) const { return m_ColorHeights[vertex]; }
    /// 表示している進み具合（目標へ近づいている途中の値）。
    const PlanetGrowth& GetGrowth() const { return m_Growth; }

private:
    /// 地形（起伏・色用の高さ・土の色）を計算する。進み具合の反映は ApplyGrowth で行う。
    void BuildTerrain();
    /// 表示している進み具合を、頂点の位置・色・法線と木の置き場所に反映する。
    void ApplyGrowth();
    /// 頂点の位置から法線を作り直す。
    void ComputeNormals();
    /// 木を描く。
    void DrawTrees(const Matrix4x4& world, const Camera& camera);
    /// 木の候補の一覧を、今の木の量のカーブで作り直す。
    void RebuildTreeCandidates();
    /// 輪郭の光を描く（逆光でないときは何もしない）。
    void DrawRimLight(const Matrix4x4& world, const Camera& camera, const Color& sunColor);

    PlanetTerrain                  m_Terrain;
    std::unique_ptr<PlanetMesh>    m_Mesh;
    std::unique_ptr<CMeshRenderer> m_Renderer;
    std::unique_ptr<CMaterial>     m_Material;
    std::unique_ptr<CEnvironmentCube> m_Env;         // 木を PBR で描くときの定数バッファ（b7 カメラ・b9 露出）。
    std::unique_ptr<PlanetMesh>    m_ShellMesh;      // 輪郭の光に使う球（半径 1。描くときに広げる）。
    std::unique_ptr<CMeshRenderer> m_ShellRenderer;
    std::unique_ptr<CMaterial>     m_ShellMaterial;
    std::vector<float>             m_ShapeHeights;   // 起伏の高さ（-1〜1）。
    std::vector<float>             m_ColorHeights;   // 色用の高さ（0〜1）。
    std::vector<float>             m_SortedShape;    // 起伏の高さを小さい順に並べたもの（水位を割合から求めるため）。
    std::vector<Color>             m_SoilColors;     // 頂点ごとの土の色。
    std::vector<uint32_t>          m_TreeOrder;      // 木を置く頂点を調べる順番（シードで混ぜてある）。
    std::vector<float>             m_TreeRandom;     // 頂点ごとの乱数（0〜1）。地形を作るときに 1 回だけ求める。
    std::vector<uint32_t>          m_TreeCandidates; // 木の候補（m_TreeOrder の順のうち、乱数 < カーブの値の頂点）。
    int                            m_CurveRevision = -1;   // 候補を作ったときのカーブの版（変わったら作り直す）。
    std::vector<uint32_t>          m_TreeVertices;   // 今、木を立てている頂点。
    std::vector<float>             m_TreeProgress;   // m_TreeVertices と同じ順の、木の育ち具合（0〜1）。
    PlanetGrowth                   m_Growth;         // 表示している進み具合。
    PlanetGrowth                   m_AppliedGrowth;  // 最後に頂点バッファへ反映した進み具合。
    bool                           m_GrowthApplied = false;
    bool                           m_SpawnTreesGrown = false;   // true の間に生えた木は、最初から最大の大きさにする（Init のとき）。
};
