#pragma once
//==============================================================================
// SpaceBackground.h
//
//  画面の後ろに敷く星空の背景。
//  ・画像（端どうしがつながるように作った星空）を、ウィンドウの大きさに合わせて縦横に並べて描く。
//    画像 1 枚の大きさは画像のピクセル数×倍率（.cpp の kTileScale。表示スケールの分は拡大）で決めるので、ウィンドウを大きくしても
//    星は引き伸ばされず、見える範囲が広がる。
//  ・並べるのは UV の繰り返しで行う（サンプラーが WRAP なので、四角 1 枚で済む）。
//  ・3D の描画の一番初めに、深度テストなし・不透明で上書きして描く。背景が不透明なので、
//    この背景を描く画面ではウィンドウ全体が不透明になる（透明な所のクリックを下へ通す動きもなくなる）。
//
//  使い方
//    SpaceBackground background;
//    background.Init(GameTextures::kSpaceBackground);
//    background.Draw(window.GetScale());   // カメラの Draw より前に呼ぶ（2D の行列に切り替えるため）
//    camera.Draw();
//==============================================================================

#include <memory>
#include <string>

class CMeshRenderer;
class CMaterial;
class CTexture;

namespace SpaceBackgroundDetail
{
    class QuadMesh;
}

class SpaceBackground
{
public:
    SpaceBackground();
    ~SpaceBackground();

    SpaceBackground(const SpaceBackground&) = delete;
    SpaceBackground& operator=(const SpaceBackground&) = delete;

    /// 画像を読み、四角とマテリアルを作る。Renderer::Init の後に呼ぶこと。読めなかったときは false。
    bool Init(const std::string& texturePath);
    /// GPU のリソースを解放する。デストラクタからも呼ばれる。
    void Dispose();

    /// 今の描画先の大きさに合わせて、画像を並べて描く。scale は表示スケール（CWindow::GetScale）。
    /// 2D の行列に切り替えるので、この後でカメラの Draw を呼ぶこと。
    void Draw(float scale);

private:
    std::unique_ptr<SpaceBackgroundDetail::QuadMesh> m_Mesh;   // 0〜1 の四角（三角形 2 つ）。
    std::unique_ptr<CMeshRenderer>                   m_Renderer;
    std::unique_ptr<CMaterial>                       m_Material;   // テクスチャを使う白のマテリアル。
    std::unique_ptr<CTexture>                        m_Texture;
    float m_TileU = 0.0f;   // 今の UV の最大値（横・縦に何枚並ぶか）。変わったときだけ頂点を書き換える。
    float m_TileV = 0.0f;
};
