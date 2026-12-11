#pragma once
//==============================================================================
// Planet.h
//
//  自分の星の描画（仮）。
//  半径 1 の CSphereMesh に、経度・緯度から決めた海と陸の 2 色を頂点カラーで塗り、
//  頂点ライティングで描く。模様は回っているのを見えるようにするためのもので、地形の生成ではない。
//  地形の生成・テラフォーミングの進み具合・輪郭の光（リムライト）は、本物の星を作るときにこのクラスへ足す。
//
//  使い方
//    Planet planet;
//    planet.Init();
//    planet.Draw(world);   // 大きさ（半径）・回転・位置は world 行列で渡す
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

    /// メッシュ・頂点バッファ・マテリアルを作る。Renderer::Init の後に呼ぶこと。
    void Init();
    /// GPU のリソースを解放する。デストラクタからも呼ばれる。
    void Dispose();

    /// 描く。平行光源は先に GameRender::ApplySunLight で設定しておくこと。
    void Draw(const Matrix4x4& world);

private:
    std::unique_ptr<CSphereMesh>   m_Mesh;
    std::unique_ptr<CMeshRenderer> m_Renderer;
    std::unique_ptr<CMaterial>     m_Material;
};
