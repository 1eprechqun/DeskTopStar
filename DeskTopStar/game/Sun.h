#pragma once
//==============================================================================
// Sun.h
//
//  恒星の描画（光って見える星）。
//  ・本体：球をライティングなしのシェーダで、決めた色（エミッシブカラー）のまま描く。
//  ・光のにじみ（グロー）：本体のまわりに、カメラのほうを向いた円盤を加算合成で重ねる。
//    円盤は中心の頂点を明るく、外側の頂点ほど暗くしてあるので、頂点カラーの補間だけで
//    中心から外へなめらかに暗くなる（画像はいらない）。
//  ・恒星はどの物よりも奥にある前提で、深度テストを切って描く。描いた後に星・ISS を描けば、
//    手前にある物が上から描かれて恒星を隠す。
//  ・加算合成は透明度を変えないので、にじみはウィンドウの透過の上（デスクトップの上）にも光として乗る。
//
//  使い方
//    Sun sun;
//    sun.Init();
//    sun.Draw(position, camera, Sun::GetSharedLook());   // 星・ISS を描く前に呼ぶ
//==============================================================================

#include <memory>
#include "../system/commontypes.h"

class Camera;
class CMesh;
class CMeshRenderer;
class CMaterial;
class PlanetMesh;

/// 恒星の見た目の値。
struct SunLook
{
    Color color        = Color(1.0f, 0.92f, 0.75f, 1.0f);   ///< エミッシブカラー（本体とにじみの色。少し黄色みのある白）。
    float size         = 30.0f;                            ///< 本体の半径。
    float glowSize     = 450.0f;                            ///< にじみの半径。
    float glowStrength = 1.0f;                              ///< にじみの強さ。
};

class Sun
{
public:
    Sun();
    ~Sun();

    Sun(const Sun&) = delete;
    Sun& operator=(const Sun&) = delete;

    /// 本体の球・にじみの円盤・マテリアルを作る。Renderer::Init の後に呼ぶこと。
    void Init();
    /// GPU のリソースを解放する。デストラクタからも呼ばれる。
    void Dispose();

    /// 全体で共有する恒星の見た目（ステーションの画面と自分の星の画面で同じ恒星にするため）。
    /// 光源の色・星の輪郭の光の色にも、この color を使う。
    static SunLook& GetSharedLook();

    /// position に恒星を描く（深度テストなし。星・ISS より先に呼ぶ）。
    void Draw(const Vector3& position, const Camera& camera, const SunLook& look);

private:
    std::unique_ptr<PlanetMesh>    m_BodyMesh;       // 本体の球（半径 1）。
    std::unique_ptr<CMeshRenderer> m_BodyRenderer;
    std::unique_ptr<CMesh>         m_GlowMesh;       // にじみの円盤（半径 1。XY 平面）。
    std::unique_ptr<CMeshRenderer> m_GlowRenderer;
    std::unique_ptr<CMaterial>     m_Material;       // 色は描くたびに Diffuse で渡す。
};
