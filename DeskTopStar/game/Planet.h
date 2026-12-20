#pragma once
//==============================================================================
// Planet.h
//
//  自分の星の描画（画面ごとに 1 つ）。
//  ・地形・進み具合・木の一覧の計算は、全体で 1 つの PlanetSurface が行う。Planet はその結果を描くだけにする。
//    PlanetSurface が頂点を計算し直したら（GetRevision が増えたら）、頂点バッファへ書き写す。
//    地形を作り直したら（GetBuildRevision が増えたら）、頂点の数が変わることがあるので頂点バッファを作り直す。
//  ・地面：頂点カラーと頂点ライティングで描く（色・位置・法線は PlanetSurface が決める）。
//  ・木：PlanetSurface の木の一覧の頂点に、星の外向きを上にして立てる（PBR）。
//        育ち具合（0〜1）から大きさを決める（最初に速く伸び、最後はゆっくり止まる ease-out）。
//  ・輪郭の光（リムライト）：恒星が星の向こう側にあり、輪郭から光が漏れ出る位置関係のときだけ付ける。
//    星より少し大きい球（シェル）を、深度テストを切って加算合成で描き、その後に星の本体で真ん中を上書きする。
//    シェルの頂点の明るさは毎フレーム CPU で求める（輪郭に近いほど明るく、外へ向かって弱く、恒星の側ほど強く）。
//  ・地形の値（PlanetTerrain）・進み具合の目標（PlanetGrowth）・木の量のカーブ・輪郭の光の値は全体で共有する
//    （GetSharedTerrain など）。Debug の ImGui パネル「Planet Terrain」で変えられる。
//
//  使い方
//    Planet planet;
//    planet.Init();                   // PlanetSurface がまだ地形を作っていなければ、共有の地形の値で作る
//    planet.Update(seconds);          // PlanetSurface の変化を頂点バッファへ反映する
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
class PlanetSurface;

/// 地形の作り方の値。
struct PlanetTerrain
{
    uint32_t seed          = 20261214;   ///< シード（同じ値なら同じ地形になる）。ゲームではセーブの値か、新しく始めるときのランダムな値を使う。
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
    float green = 0.0f;   ///< 緑（星全体のうち、色用の高い方から緑にする割合。水の下は水の色）。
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
    /// 全体で共有する進み具合の目標。今の進み具合（PlanetSurface）はこの値へゆっくり近づく。
    static PlanetGrowth& GetSharedGrowth();
    /// 全体で共有する木の量のカーブ（横軸：色用の高さ 0〜1、縦軸：木の生えやすさ 0〜1）。
    static Curve& GetSharedTreeCurve();
    /// 木の量のカーブを変えたときに呼ぶ（PlanetSurface が次の Update で木の候補を作り直す）。
    static void NotifyTreeCurveChanged();
    /// 木の量のカーブの版（NotifyTreeCurveChanged のたびに増える）。
    static int GetTreeCurveRevision();
    /// 全体で共有する輪郭の光の値。
    static PlanetRimLight& GetSharedRimLight();

    /// 頂点バッファ・マテリアルを作る。Renderer::Init の後に呼ぶこと。
    /// PlanetSurface がまだ地形を作っていなければ、共有の地形の値で作る。
    void Init();
    /// GPU のリソースを解放する。デストラクタからも呼ばれる。
    void Dispose();

    /// PlanetSurface の変化（頂点の計算し直し・地形の作り直し）を頂点バッファへ反映する。
    /// 進み具合を進めるのは PlanetSurface::Update（game.cpp）なので、seconds は使わない。
    void Update(float seconds);

    /// 描く（輪郭の光 → 地面 → 木）。平行光源は先に GameRender::ApplySunLight で設定しておくこと
    /// （恒星の向きは Renderer の平行光源から読む）。
    /// camera は輪郭の光の計算と、木を PBR で描くときの定数バッファ（b7）に使う。
    /// sunColor は恒星の色（輪郭の光の色に使う）。
    void Draw(const Matrix4x4& world, const Camera& camera, const Color& sunColor);

    /// Debug の ImGui パネル「Planet Terrain」（共有の値を変えて、PlanetSurface で作り直す）。
    void DrawDebugUI();

private:
    /// PlanetSurface の今の頂点で、頂点バッファを作る。
    void CreateBodyRenderer(PlanetSurface& surface);
    /// PlanetSurface の版を見て、頂点バッファを作り直す・書き写す。
    void SyncWithSurface();
    /// 木を描く。
    void DrawTrees(const Matrix4x4& world, const Camera& camera);
    /// 輪郭の光を描く（逆光でないときは何もしない）。
    void DrawRimLight(const Matrix4x4& world, const Camera& camera, const Color& sunColor);

    std::unique_ptr<CMeshRenderer>    m_Renderer;       // 地面の頂点バッファ（PlanetSurface の頂点を書き写す）。
    std::unique_ptr<CMaterial>        m_Material;
    std::unique_ptr<CEnvironmentCube> m_Env;            // 木を PBR で描くときの定数バッファ（b7 カメラ・b9 露出）。
    std::unique_ptr<PlanetMesh>       m_ShellMesh;      // 輪郭の光に使う球（半径 1。描くときに広げる）。
    std::unique_ptr<CMeshRenderer>    m_ShellRenderer;
    std::unique_ptr<CMaterial>        m_ShellMaterial;
    int                               m_Revision      = -1;   // 書き写したときの PlanetSurface の版。
    int                               m_BuildRevision = -1;   // 頂点バッファを作ったときの PlanetSurface の地形の版。
};
