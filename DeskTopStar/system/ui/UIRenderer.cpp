#include "UIRenderer.h"
#include "UIStyle.h"
#include <memory>
#include <unordered_map>
#include <vector>
#include <algorithm>
#include <cmath>
#include <iostream>
#include "../renderer.h"
#include "../CRenderTarget.h"
#include "../CTexture.h"
#include "../CShader.h"
#include "../CMaterial.h"
#include "../CVertexBuffer.h"
#include "../CIndexBuffer.h"
#include <wrl/client.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>

#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")

namespace
{
    /// UI の描画に使うもの一式（Init で作り、Dispose で丸ごと解放する）
    struct UIResources
    {
        CShader                   shader;
        CMaterial                 material;
        CVertexBuffer<VERTEX_3D>  vertexBuffer;
        CIndexBuffer              indexBuffer;
        std::vector<VERTEX_3D>    vertices;          ///< 0〜1 の正方形（左上・右上・左下・右下）
        UIRect                    currentUV{ 0.0f, 0.0f, 1.0f, 1.0f };  ///< 頂点バッファに今入っている UV

        /// 読み込んだ UI 用の画像（パス → 画像）
        std::unordered_map<std::string, std::unique_ptr<CTexture>> textures;

        /// 文字の画像を作るためのもの（UIText が使う）
        Microsoft::WRL::ComPtr<ID2D1Factory>       d2dFactory;
        Microsoft::WRL::ComPtr<IDWriteFactory>     dwriteFactory;
        Microsoft::WRL::ComPtr<IWICImagingFactory> wicFactory;
    };

    std::unique_ptr<UIResources> g_resources;
    float g_scale = 1.0f;   ///< 表示の拡大率（Begin で決める）
    bool g_comInitialized = false;   ///< Init で COM を初期化した（Dispose で終了する）

    /// 文字の画像を作るための Direct2D・DirectWrite・WIC を作る（失敗しても UI のほかの描画は続ける）
    void CreateTextFactories(UIResources& res)
    {
        // WIC は COM を使う。ほかで別の方式で初期化済みなら、その初期化のまま使う
        const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        g_comInitialized = SUCCEEDED(com);

        if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, res.d2dFactory.GetAddressOf())))
        {
            std::cerr << "UIRenderer: D2D1CreateFactory failed." << std::endl;
        }
        if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                reinterpret_cast<IUnknown**>(res.dwriteFactory.GetAddressOf()))))
        {
            std::cerr << "UIRenderer: DWriteCreateFactory failed." << std::endl;
        }
        if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                IID_PPV_ARGS(res.wicFactory.GetAddressOf()))))
        {
            std::cerr << "UIRenderer: WIC factory failed." << std::endl;
        }
    }

    /// UV が同じか（同じなら頂点バッファを書き換えない）
    bool SameUV(const UIRect& a, const UIRect& b)
    {
        return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h;
    }
}

bool UIRenderer::Init()
{
    if (g_resources)
    {
        return true;   // 二重に初期化しない
    }

    auto res = std::make_unique<UIResources>();

    // CSprite と同じ、ライティングなしでテクスチャの色 × マテリアルの色を出すシェーダー
    res->shader.Create("shader/unlitTextureVS.hlsl", "shader/unlitTexturePS.hlsl");

    MATERIAL mtrl{};
    mtrl.Diffuse       = Color(1.0f, 1.0f, 1.0f, 1.0f);
    mtrl.TextureEnable = TRUE;
    if (!res->material.Create(mtrl))
    {
        return false;
    }

    // 0〜1 の正方形。大きさと位置はワールド行列で決める（頂点の並びは CSprite と同じ）
    res->vertices.resize(4);
    res->vertices[0].Position = Vector3(0.0f, 0.0f, 0.0f);   // 左上
    res->vertices[1].Position = Vector3(1.0f, 0.0f, 0.0f);   // 右上
    res->vertices[2].Position = Vector3(0.0f, 1.0f, 0.0f);   // 左下
    res->vertices[3].Position = Vector3(1.0f, 1.0f, 0.0f);   // 右下
    res->vertices[0].TexCoord = Vector2(0.0f, 0.0f);
    res->vertices[1].TexCoord = Vector2(1.0f, 0.0f);
    res->vertices[2].TexCoord = Vector2(0.0f, 1.0f);
    res->vertices[3].TexCoord = Vector2(1.0f, 1.0f);
    for (VERTEX_3D& v : res->vertices)
    {
        v.Normal  = Vector3(0.0f, 0.0f, -1.0f);
        v.Diffuse = Color(1.0f, 1.0f, 1.0f, 1.0f);
    }
    res->vertexBuffer.Create(res->vertices);   // 書き換えできる頂点バッファ（UV を描くたびに変える）

    std::vector<unsigned int> indices = { 0, 1, 2, 3 };
    res->indexBuffer.Create(indices);

    CreateTextFactories(*res);

    g_resources = std::move(res);
    return true;
}

void UIRenderer::Dispose()
{
    g_resources.reset();

    if (g_comInitialized)
    {
        CoUninitialize();
        g_comInitialized = false;
    }
}

ID2D1Factory* UIRenderer::GetD2DFactory()
{
    return g_resources ? g_resources->d2dFactory.Get() : nullptr;
}

IDWriteFactory* UIRenderer::GetDWriteFactory()
{
    return g_resources ? g_resources->dwriteFactory.Get() : nullptr;
}

IWICImagingFactory* UIRenderer::GetWICFactory()
{
    return g_resources ? g_resources->wicFactory.Get() : nullptr;
}

void UIRenderer::Begin(float scale)
{
    g_scale = (scale > 0.0f) ? scale : 1.0f;

    if (!g_resources)
    {
        return;
    }

    ID3D11DeviceContext* context = Renderer::GetDeviceContext();

    // 3D の描画の途中で描画先やビューポートが変えられていても UI が崩れないように、今の描画先へ合わせ直す
    if (CRenderTarget* target = Renderer::GetCurrentTarget())
    {
        ID3D11RenderTargetView* rtv = target->GetRenderTargetView();
        context->OMSetRenderTargets(1, &rtv, target->GetDepthStencilView());
        context->RSSetViewports(1, &target->GetViewport());
    }

    // 画面のピクセルと同じ単位の 2D の行列（左上が原点）
    Renderer::SetWorldViewProjection2D();

    // UI は描いた順に重ねたいので深度テストを切る。板の縁は半透明なのでアルファブレンドにする。
    // 四角形の頂点の並び（表か裏か）を気にしなくて済むように、カリングを切る
    Renderer::SetDepthEnable(false);
    Renderer::SetBlendState(BS_ALPHABLEND);
    Renderer::DisableCulling(false);

    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    g_resources->shader.SetGPU();
    g_resources->vertexBuffer.SetGPU();
    g_resources->indexBuffer.SetGPU();
}

float UIRenderer::GetScale()
{
    return g_scale;
}

void UIRenderer::End()
{
    // Renderer::Init で設定した状態（深度テスト ON・アルファブレンド・背面カリング）へ戻す
    Renderer::SetDepthEnable(true);
    Renderer::SetBlendState(BS_ALPHABLEND);
    Renderer::DisableCulling(true);
}

CTexture* UIRenderer::GetTexture(const std::string& path)
{
    if (!g_resources || path.empty())
    {
        return nullptr;
    }

    auto& textures = g_resources->textures;
    // 読み込み済み（読み込めなかったパスも nullptr として覚えておき、毎回読み直さない）
    if (const auto it = textures.find(path); it != textures.end())
    {
        return it->second.get();
    }

    auto texture = std::make_unique<CTexture>();
    if (!texture->Load(path, true))
    {
        std::cerr << "UIRenderer: 画像を読み込めませんでした: " << path << std::endl;
        textures.emplace(path, nullptr);
        return nullptr;
    }

    CTexture* result = texture.get();
    textures.emplace(path, std::move(texture));
    return result;
}

void UIRenderer::DrawRect(const UIRect& rect, const Color& color)
{
    DrawQuad(rect, UIRect{ 0.0f, 0.0f, 1.0f, 1.0f }, color, nullptr);
}

void UIRenderer::DrawImage(CTexture* texture, const UIRect& rect, const Color& tint, const UIRect& uv)
{
    if (texture == nullptr)
    {
        return;
    }
    DrawQuad(rect, uv, tint, texture);
}

void UIRenderer::DrawImage(ID3D11ShaderResourceView* image, const UIRect& rect, const Color& tint, const UIRect& uv)
{
    if (image == nullptr)
    {
        return;
    }
    DrawQuad(rect, uv, tint, nullptr, image);
}

void UIRenderer::DrawImageFit(CTexture* texture, const UIRect& rect, const Color& tint)
{
    if (texture == nullptr || texture->GetWidth() <= 0 || texture->GetHeight() <= 0)
    {
        return;
    }

    const float texW  = static_cast<float>(texture->GetWidth());
    const float texH  = static_cast<float>(texture->GetHeight());
    const float scale = (std::min)(rect.w / texW, rect.h / texH);
    const float w = texW * scale;
    const float h = texH * scale;

    DrawQuad(UIRect{ rect.CenterX() - w * 0.5f, rect.CenterY() - h * 0.5f, w, h },
             UIRect{ 0.0f, 0.0f, 1.0f, 1.0f }, tint, texture);
}

void UIRenderer::DrawImageCover(CTexture* texture, const UIRect& rect, const Color& tint, float focusX, float focusY)
{
    if (texture == nullptr || texture->GetWidth() <= 0 || texture->GetHeight() <= 0 ||
        rect.w <= 0.0f || rect.h <= 0.0f)
    {
        return;
    }

    const float texAspect  = static_cast<float>(texture->GetWidth()) / static_cast<float>(texture->GetHeight());
    const float rectAspect = rect.w / rect.h;

    // 使う部分の大きさ（UV）。画像より横長の枠なら上下を、縦長の枠なら左右を切る
    float useW = 1.0f;
    float useH = 1.0f;
    if (rectAspect > texAspect)
    {
        useH = texAspect / rectAspect;
    }
    else
    {
        useW = rectAspect / texAspect;
    }

    // 切り取る位置：残す中心の指定に合わせて、余った分を前後に振り分ける
    const float u0 = (1.0f - useW) * std::clamp(focusX, 0.0f, 1.0f);
    const float v0 = (1.0f - useH) * std::clamp(focusY, 0.0f, 1.0f);

    DrawQuad(rect, UIRect{ u0, v0, useW, useH }, tint, texture);
}

void UIRenderer::DrawNineSlice(CTexture* texture, const UIRect& rect,
                               float textureCorner, float screenCorner, const Color& tint)
{
    if (texture == nullptr || texture->GetWidth() <= 0 || texture->GetHeight() <= 0 ||
        rect.w <= 0.0f || rect.h <= 0.0f)
    {
        return;
    }

    // 画面の角の大きさ：小さい板では角どうしが重ならないよう、短い辺の半分までにする
    const float corner = (std::max)(0.0f, (std::min)({ screenCorner, rect.w * 0.5f, rect.h * 0.5f }));

    // 画像の角として切り取る幅（UV）
    const float cornerU = (std::min)(textureCorner / static_cast<float>(texture->GetWidth()),  0.5f);
    const float cornerV = (std::min)(textureCorner / static_cast<float>(texture->GetHeight()), 0.5f);

    // 横・縦それぞれ 3 つに分ける境目（画面の位置と UV）
    const float xs[4] = { rect.x, rect.x + corner, rect.Right()  - corner, rect.Right()  };
    const float ys[4] = { rect.y, rect.y + corner, rect.Bottom() - corner, rect.Bottom() };
    const float us[4] = { 0.0f, cornerU, 1.0f - cornerU, 1.0f };
    const float vs[4] = { 0.0f, cornerV, 1.0f - cornerV, 1.0f };

    for (int row = 0; row < 3; ++row)
    {
        for (int col = 0; col < 3; ++col)
        {
            const UIRect part{ xs[col], ys[row], xs[col + 1] - xs[col], ys[row + 1] - ys[row] };
            const UIRect uv{ us[col], vs[row], us[col + 1] - us[col], vs[row + 1] - vs[row] };
            DrawQuad(part, uv, tint, texture);
        }
    }
}

void UIRenderer::DrawBox(const UIRect& rect, float corner, const Color& color)
{
    DrawNineSlice(GetTexture(UIStyle::kBoxTexture), rect, UIStyle::kBoxTextureCorner, corner, color);
}

void UIRenderer::DrawQuad(const UIRect& rect, const UIRect& uv, const Color& color, CTexture* texture,
                          ID3D11ShaderResourceView* image)
{
    if (!g_resources || rect.w <= 0.0f || rect.h <= 0.0f)
    {
        return;
    }

    // UIElement の座標（100% のときの値）に拡大率を掛け、四辺を整数のピクセルにそろえる
    //   （画像の画素と画面の画素がずれるとにじむため。隣り合う四角形は同じ辺の値から丸めるので隙間はできない）
    const float left   = std::round(rect.x        * g_scale);
    const float top    = std::round(rect.y        * g_scale);
    const float right  = std::round(rect.Right()  * g_scale);
    const float bottom = std::round(rect.Bottom() * g_scale);
    if (right <= left || bottom <= top)
    {
        return;   // 1 ピクセルに満たない
    }

    // 0〜1 の正方形を、大きさに伸ばして左上へ動かす
    const Matrix4x4 world = Matrix4x4::CreateScale(right - left, bottom - top, 1.0f)
                          * Matrix4x4::CreateTranslation(left, top, 0.0f);
    DrawQuadWorld(world, uv, color, texture, image);
}

void UIRenderer::DrawImageRotated(CTexture* texture, float centerX, float centerY, float width, float height,
                                  float radians, const Color& tint)
{
    if (!g_resources || texture == nullptr || width <= 0.0f || height <= 0.0f)
    {
        return;
    }

    // 0〜1 の正方形の中心を原点へ動かし、大きさに伸ばしてから回し、中心の位置へ動かす（座標は拡大率を掛けたピクセル）。
    //   回すと辺が斜めになるので、DrawQuad のような整数のピクセルへのそろえはしない
    const Matrix4x4 world = Matrix4x4::CreateTranslation(-0.5f, -0.5f, 0.0f)
                          * Matrix4x4::CreateScale(width * g_scale, height * g_scale, 1.0f)
                          * Matrix4x4::CreateRotationZ(radians)
                          * Matrix4x4::CreateTranslation(centerX * g_scale, centerY * g_scale, 0.0f);
    DrawQuadWorld(world, UIRect{ 0.0f, 0.0f, 1.0f, 1.0f }, tint, texture, nullptr);
}

void UIRenderer::DrawQuadWorld(const Matrix4x4& world, const UIRect& uv, const Color& color, CTexture* texture,
                               ID3D11ShaderResourceView* image)
{
    // UV が前と違うときだけ頂点バッファを書き換える
    if (!SameUV(uv, g_resources->currentUV))
    {
        auto& v = g_resources->vertices;
        v[0].TexCoord = Vector2(uv.x,        uv.y);
        v[1].TexCoord = Vector2(uv.Right(),  uv.y);
        v[2].TexCoord = Vector2(uv.x,        uv.Bottom());
        v[3].TexCoord = Vector2(uv.Right(),  uv.Bottom());
        g_resources->vertexBuffer.Modify(v);
        g_resources->currentUV = uv;
    }

    Matrix4x4 worldForGPU = world;   // Renderer::SetWorldMatrix は const でないポインタを受け取るので、コピーして渡す
    Renderer::SetWorldMatrix(&worldForGPU);

    // 色はマテリアルで渡す（テクスチャなしなら色そのまま、ありなら画像の色 × 色）
    MATERIAL mtrl{};
    mtrl.Diffuse       = color;
    mtrl.TextureEnable = (texture != nullptr || image != nullptr) ? TRUE : FALSE;
    g_resources->material.SetMaterial(mtrl);   // b3 へのセットも行う

    if (texture != nullptr)
    {
        texture->SetGPU();
    }
    else if (image != nullptr)
    {
        Renderer::GetDeviceContext()->PSSetShaderResources(0, 1, &image);   // CTexture::SetGPU と同じ t0
    }

    Renderer::GetDeviceContext()->DrawIndexed(4, 0, 0);
}
