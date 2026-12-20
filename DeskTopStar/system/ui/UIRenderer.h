#pragma once
//==============================================================================
// UIRenderer.h
//
//  UI の描画をまとめたクラス（全ウィンドウで共通。static）。
//  1 枚の四角形（0〜1 の正方形）を、位置・大きさ・UV・色を変えながら何度も描く。
//
//  座標は表示スケール 100% のときのクライアント座標（左上が原点、右が +x、下が +y）。
//  描くときに Begin で渡した拡大率を掛け、四辺を実際のピクセルにそろえて描く
//  （表示スケール 150% なら、32 の大きさの UIElement は 48 ピクセルで描かれる）。
//
//  使い方
//    UIRenderer::Init();                 // Renderer::Init の後に 1 回
//    ...
//    Renderer::Begin(target);
//    （3D の描画）
//    UIRenderer::Begin(scale);           // UI 用の設定に切り替える（scale：表示の拡大率）
//    UIRenderer::DrawImage(...);         // UI の描画（UICanvas::Draw がまとめて行う）
//    UIRenderer::End();                  // 3D 用の設定に戻す
//    Renderer::End(target);
//    ...
//    UIRenderer::Dispose();              // Renderer::Dispose の前に 1 回
//
//  文字の画像を作るための Direct2D・DirectWrite・WIC の準備も Init で 1 回だけ行う（UIText が使う）。
//==============================================================================

#include <string>
#include "../commontypes.h"

class CTexture;
struct ID3D11ShaderResourceView;
struct ID2D1Factory;
struct IDWriteFactory;
struct IWICImagingFactory;

/**
 * @brief UI の四角形です（表示スケール 100% のときのクライアント座標）。
 */
struct UIRect
{
    float x = 0.0f;   ///< 左
    float y = 0.0f;   ///< 上
    float w = 0.0f;   ///< 横幅
    float h = 0.0f;   ///< 縦幅

    float Right()   const { return x + w; }
    float Bottom()  const { return y + h; }
    float CenterX() const { return x + w * 0.5f; }
    float CenterY() const { return y + h * 0.5f; }

    /// 点が中に入っているか（右端・下端は含まない）
    bool Contains(float px, float py) const
    {
        return px >= x && py >= y && px < x + w && py < y + h;
    }

    /// 四辺を内側へ縮めた四角形
    UIRect Inset(float amount) const
    {
        return UIRect{ x + amount, y + amount, w - amount * 2.0f, h - amount * 2.0f };
    }
};

class UIRenderer
{
public:
    /// 描画に使うシェーダー・四角形・マテリアルを作る（Renderer::Init の後に呼ぶ）
    static bool Init();
    /// 作ったものと、読み込んだ画像をすべて解放する（Renderer::Dispose の前に呼ぶ）
    static void Dispose();

    // ---- 文字の画像を作るための準備（Init で作る。作れなかったら nullptr）-------------------
    static ID2D1Factory*       GetD2DFactory();
    static IDWriteFactory*     GetDWriteFactory();
    static IWICImagingFactory* GetWICFactory();

    /// UI 用の描画設定に切り替える（深度テスト OFF・アルファブレンド・カリングなし・2D の正射影行列）。
    /// Renderer::Begin〜End の間で、UI を描く前に呼ぶ。
    /// scale は表示の拡大率（100%＝1.0）。End までの描画は、座標にこれを掛けて描く
    static void Begin(float scale = 1.0f);
    /// 今の拡大率（Begin で渡した値。UIText が文字の画像を作る大きさに使う）
    static float GetScale();
    /// 3D 用の描画設定（深度テスト ON・アルファブレンド・背面カリング）に戻す
    static void End();

    /// UI 用の画像を読み込む（ミップマップ付き）。同じパスは 1 回だけ読み込む。
    /// 失敗したら nullptr。返したポインタは Dispose まで有効
    static CTexture* GetTexture(const std::string& path);

    // ---- 描画（Begin〜End の間で呼ぶ）-----------------------------------------------
    /// 塗りつぶしの四角形
    static void DrawRect(const UIRect& rect, const Color& color);

    /// 画像を rect いっぱいに引き伸ばして描く。uv で画像の一部だけを使える（0〜1）
    static void DrawImage(CTexture* texture, const UIRect& rect,
                          const Color& tint = Color(1.0f, 1.0f, 1.0f, 1.0f),
                          const UIRect& uv = UIRect{ 0.0f, 0.0f, 1.0f, 1.0f });

    /// 作ってある画像（SRV）を rect いっぱいに引き伸ばして描く（UIText の文字の画像など）
    static void DrawImage(ID3D11ShaderResourceView* image, const UIRect& rect,
                          const Color& tint = Color(1.0f, 1.0f, 1.0f, 1.0f),
                          const UIRect& uv = UIRect{ 0.0f, 0.0f, 1.0f, 1.0f });

    /// 画像の縦横比を保ったまま、rect に収まる一番大きい大きさで中央に描く
    static void DrawImageFit(CTexture* texture, const UIRect& rect,
                             const Color& tint = Color(1.0f, 1.0f, 1.0f, 1.0f));

    /// 画像の縦横比を保ったまま、rect をすき間なく埋めて描く（はみ出した部分は切る）。
    /// @param focusX 画像の横のどこを中心に残すか（0〜1。0.5 なら真ん中）
    /// @param focusY 画像の縦のどこを中心に残すか（0〜1。0.5 なら真ん中）
    static void DrawImageCover(CTexture* texture, const UIRect& rect,
                               const Color& tint = Color(1.0f, 1.0f, 1.0f, 1.0f),
                               float focusX = 0.5f, float focusY = 0.5f);

    /// 画像を、中心 (centerX, centerY) のまわりに radians だけ回して描く（大きさは width × height）。
    /// 画面は下向きが +y なので、正の角度で時計回りに回る（画像の上向きが (sin, -cos) を向く）
    static void DrawImageRotated(CTexture* texture, float centerX, float centerY, float width, float height,
                                 float radians, const Color& tint = Color(1.0f, 1.0f, 1.0f, 1.0f));

    /// 画像を 9 分割して描く（角は大きさを変えずに描き、辺と中央だけを伸ばす）。
    /// 角丸の板を、角の丸みを崩さずに好きな大きさで描くために使う
    /// @param textureCorner 画像の角として切り取る幅（画像のピクセル）
    /// @param screenCorner  画面に描く角の大きさ（ピクセル）。rect の半分より大きければ半分にする
    static void DrawNineSlice(CTexture* texture, const UIRect& rect,
                              float textureCorner, float screenCorner,
                              const Color& tint = Color(1.0f, 1.0f, 1.0f, 1.0f));

    /// 角丸の板（UIStyle::kBoxTexture）を 9 分割で描く
    static void DrawBox(const UIRect& rect, float corner, const Color& color);

private:
    /// 四角形 1 枚を描く（UV の変更 → 行列 → マテリアル → 描画）。
    /// 画像は texture か image のどちらか（両方 nullptr なら塗りつぶし）
    static void DrawQuad(const UIRect& rect, const UIRect& uv, const Color& color, CTexture* texture,
                         ID3D11ShaderResourceView* image = nullptr);
    /// 0〜1 の正方形を world 行列（ピクセルの座標へ動かす行列）で置いて描く（DrawQuad・DrawImageRotated の共通部分）
    static void DrawQuadWorld(const Matrix4x4& world, const UIRect& uv, const Color& color, CTexture* texture,
                              ID3D11ShaderResourceView* image);
};
