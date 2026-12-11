#pragma once
//==============================================================================
// Planet.h
//
//  自分の星の描画（今は仮の星）。
//  半径 1 の球に、海と陸のような色を頂点カラーで塗り分け、頂点ライティングで描く
//  （回っているのが見えるように、模様を付けてある）。
//  地形の生成・テラフォーミングの進み具合・輪郭の光などは、本物の星を作るときにここへ足す。
//
//  使い方
//    Planet planet;
//    planet.Init();
//    planet.Draw(world);   // world で大きさ・向き・位置を決める
//==============================================================================

#include <memory>
#include "../system/commontypes.h"

class CSphereMesh;
class CMeshRenderer;
class CMaterial;

class Planet
{
public:
    Planet();
    ~Planet();

    Planet(const Planet&) = delete;
    Planet& operator=(const Planet&) = delete;

    /// 球のメッシュとマテリアルを作る（Renderer::Init の後に呼ぶ）
    void Init();
    /// 破棄する（デストラクタでも行う）
    void Dispose();

    /// 描く（平行光源は先に GameRender::ApplySunLight で設定しておく）
    void Draw(const Matrix4x4& world);

private:
    std::unique_ptr<CSphereMesh>   m_Mesh;
    std::unique_ptr<CMeshRenderer> m_Renderer;
    std::unique_ptr<CMaterial>     m_Material;
};
