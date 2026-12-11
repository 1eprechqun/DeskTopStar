#include "UIText.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <vector>
#include <Windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>
#include "../renderer.h"

using Microsoft::WRL::ComPtr;

namespace
{
    constexpr const wchar_t* kFontFamily = L"Yu Gothic UI";   ///< フォント（Windows に入っているもの）
    constexpr const wchar_t* kLocale     = L"ja-jp";
    constexpr float          kMinFontSize = 1.0f;
    constexpr float          kMaxFontSize = 512.0f;
    constexpr float          kMaxImageSize = 4096.0f;          ///< 画像の 1 辺の上限（ピクセル）
    constexpr float          kPadding     = 1.0f;              ///< 文字の周りの余白（はみ出しの分）

    /// 揃え方の順
    const char* const kAlignNames[] = { "Left", "Center", "Right" };
    constexpr int kAlignCount = 3;

    /// UTF-8 → UTF-16（DirectWrite に渡す形）
    std::wstring Utf8ToWide(const std::string& text)
    {
        if (text.empty())
        {
            return std::wstring();
        }
        const int length = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
        if (length <= 0)
        {
            return std::wstring();
        }
        std::wstring wide(static_cast<size_t>(length), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), wide.data(), length);
        return wide;
    }

    DWRITE_TEXT_ALIGNMENT ToTextAlignment(UIText::Align align)
    {
        switch (align)
        {
        case UIText::Align::Center: return DWRITE_TEXT_ALIGNMENT_CENTER;
        case UIText::Align::Right:  return DWRITE_TEXT_ALIGNMENT_TRAILING;
        default:                    return DWRITE_TEXT_ALIGNMENT_LEADING;
        }
    }

    /// 乗算済みアルファ（色 × 透明度）の画素を、元の色に戻す。
    /// UI の描画は「元の色と透明度」で重ねるため（乗算済みのままだと文字の縁が暗くなる）
    void Unpremultiply(const uint8_t* src, uint32_t srcStride, uint8_t* dst, uint32_t width, uint32_t height)
    {
        for (uint32_t y = 0; y < height; ++y)
        {
            const uint8_t* s = src + static_cast<size_t>(srcStride) * y;
            uint8_t*       d = dst + static_cast<size_t>(width) * 4 * y;
            for (uint32_t x = 0; x < width; ++x, s += 4, d += 4)
            {
                const uint32_t a = s[3];
                if (a == 0)
                {
                    // 透明な所も白にしておく（画像を少しずらして描いたときに、縁が黒く混ざらないように）
                    d[0] = d[1] = d[2] = 255;
                    d[3] = 0;
                    continue;
                }
                d[0] = static_cast<uint8_t>((std::min)(255u, (s[0] * 255u + a / 2) / a));
                d[1] = static_cast<uint8_t>((std::min)(255u, (s[1] * 255u + a / 2) / a));
                d[2] = static_cast<uint8_t>((std::min)(255u, (s[2] * 255u + a / 2) / a));
                d[3] = static_cast<uint8_t>(a);
            }
        }
    }
}

void UIText::SetText(const std::string& textUtf8)
{
    if (textUtf8 == m_Text)
    {
        return;   // 同じ文字なら画像を作り直さない
    }
    m_Text  = textUtf8;
    m_Dirty = true;
}

void UIText::SetText(std::u8string_view textUtf8)
{
    SetText(std::string(reinterpret_cast<const char*>(textUtf8.data()), textUtf8.size()));
}

void UIText::SetFontSize(float size)
{
    size = (std::clamp)(size, kMinFontSize, kMaxFontSize);
    if (size == m_FontSize)
    {
        return;
    }
    m_FontSize = size;
    m_Dirty    = true;
}

void UIText::SetAlign(Align align)
{
    if (align == m_Align)
    {
        return;
    }
    m_Align = align;
    m_Dirty = true;   // 複数行のときは行どうしの揃え方も変わるので描き直す
}

void UIText::OnCaptureDefaults()
{
    m_DefaultText     = m_Text;
    m_DefaultFontSize = m_FontSize;
    m_DefaultAlign    = m_Align;
}

void UIText::ResetTextToDefault()
{
    if (!HasDefaults())
    {
        return;
    }
    if (m_TextEditable)
    {
        SetText(m_DefaultText);
    }
    SetFontSize(m_DefaultFontSize);
    SetAlign(m_DefaultAlign);
}

const char* UIText::AlignToString(Align align)
{
    const int index = static_cast<int>(align);
    return (index >= 0 && index < kAlignCount) ? kAlignNames[index] : kAlignNames[0];
}

bool UIText::AlignFromString(const std::string& text, Align& align)
{
    for (int i = 0; i < kAlignCount; ++i)
    {
        if (text == kAlignNames[i])
        {
            align = static_cast<Align>(i);
            return true;
        }
    }
    return false;
}

const char* const* UIText::GetAlignNames()
{
    return kAlignNames;
}

void UIText::OnDraw()
{
    // 表示の拡大率が変わったら（表示スケールの違うモニターへ移したなど）、その大きさで作り直す
    if (UIRenderer::GetScale() != m_BuiltScale)
    {
        m_Dirty = true;
    }
    RebuildIfDirty();
    if (!m_Image)
    {
        return;
    }

    // UIElement の四角形の中で、揃え方に合わせて置く（縦は中央）。
    // 画像の画素と画面の画素がずれるとにじむので、整数のピクセルに合わせる
    // 左右の余白を除いた内側で揃え方を計算する
    const UIRect& outer = GetRect();
    const UIRect  rect{ outer.x + m_InsetLeft, outer.y,
                        (std::max)(0.0f, outer.w - m_InsetLeft - m_InsetRight), outer.h };
    float x = rect.x;
    if (m_Align == Align::Center)
    {
        x = rect.CenterX() - m_TextW * 0.5f;
    }
    else if (m_Align == Align::Right)
    {
        x = rect.Right() - m_TextW;
    }
    const float y = rect.CenterY() - m_TextH * 0.5f;

    // 画像は実際のピクセルの大きさで作ってあるので、位置を実際のピクセルで整数にそろえてから、
    // UIElement の座標（100% のときの値）に戻して渡す（UIRenderer がもう一度拡大率を掛けて同じピクセルに描く）
    const float scale = m_BuiltScale;
    const float px    = std::round(x * scale) - kPadding;
    const float py    = std::round(y * scale) - kPadding;
    UIRenderer::DrawImage(m_Image.Get(),
                          UIRect{ px / scale, py / scale, m_ImageW / scale, m_ImageH / scale },
                          UIStyle::Multiply(m_Color, m_Tint));
}

void UIText::RebuildIfDirty()
{
    if (!m_Dirty)
    {
        return;
    }
    m_Dirty = false;

    m_Image.Reset();
    m_ImageW = m_ImageH = 0.0f;
    m_TextW  = m_TextH  = 0.0f;

    // 文字は表示の拡大率を掛けた大きさで描く（実際のピクセルで作るので、拡大してもにじまない）
    m_BuiltScale = UIRenderer::GetScale();
    const float fontSize = m_FontSize * m_BuiltScale;

    const std::wstring wide = Utf8ToWide(m_Text);
    if (wide.empty())
    {
        return;   // 文字がなければ何も描かない
    }

    IDWriteFactory*     dwrite = UIRenderer::GetDWriteFactory();
    ID2D1Factory*       d2d    = UIRenderer::GetD2DFactory();
    IWICImagingFactory* wic    = UIRenderer::GetWICFactory();
    ID3D11Device*       device = Renderer::GetDevice();
    if (dwrite == nullptr || d2d == nullptr || wic == nullptr || device == nullptr)
    {
        return;
    }

    // ---- 1. 文字の並びを作り、大きさを測る ------------------------------------------------
    ComPtr<IDWriteTextFormat> format;
    if (FAILED(dwrite->CreateTextFormat(kFontFamily, nullptr,
            DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
            fontSize, kLocale, format.GetAddressOf())))
    {
        std::cerr << "UIText: CreateTextFormat failed." << std::endl;
        return;
    }
    format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);   // 改行は \n だけ

    ComPtr<IDWriteTextLayout> layout;
    if (FAILED(dwrite->CreateTextLayout(wide.c_str(), static_cast<UINT32>(wide.size()), format.Get(),
            kMaxImageSize, kMaxImageSize, layout.GetAddressOf())))
    {
        std::cerr << "UIText: CreateTextLayout failed." << std::endl;
        return;
    }

    DWRITE_TEXT_METRICS metrics{};
    layout->GetMetrics(&metrics);
    const float textW = (std::min)(std::ceil(metrics.widthIncludingTrailingWhitespace), kMaxImageSize - kPadding * 2.0f);
    const float textH = (std::min)(std::ceil(metrics.height), kMaxImageSize - kPadding * 2.0f);
    if (textW <= 0.0f || textH <= 0.0f)
    {
        return;   // 空白だけ・改行だけなど
    }

    // 測った幅に合わせてから揃え方を決める（複数行のときの行どうしの揃え方）
    layout->SetMaxWidth(textW);
    layout->SetMaxHeight(textH);
    layout->SetTextAlignment(ToTextAlignment(m_Align));

    const UINT imageW = static_cast<UINT>(textW + kPadding * 2.0f);
    const UINT imageH = static_cast<UINT>(textH + kPadding * 2.0f);

    // ---- 2. メモリ上の画像に Direct2D で白い文字を描く -------------------------------------
    //   透明な背景に描くので、文字の縁はグレースケールのなめらかさにする（ClearType は使えない）
    ComPtr<IWICBitmap> bitmap;
    if (FAILED(wic->CreateBitmap(imageW, imageH, GUID_WICPixelFormat32bppPBGRA,
            WICBitmapCacheOnLoad, bitmap.GetAddressOf())))
    {
        std::cerr << "UIText: CreateBitmap failed." << std::endl;
        return;
    }

    {
        const D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(
            D2D1_RENDER_TARGET_TYPE_SOFTWARE,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
            96.0f, 96.0f);   // 1 DIP = 1 ピクセル

        ComPtr<ID2D1RenderTarget> target;
        if (FAILED(d2d->CreateWicBitmapRenderTarget(bitmap.Get(), props, target.GetAddressOf())))
        {
            std::cerr << "UIText: CreateWicBitmapRenderTarget failed." << std::endl;
            return;
        }
        target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);

        ComPtr<ID2D1SolidColorBrush> brush;
        if (FAILED(target->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 1.0f), brush.GetAddressOf())))
        {
            return;
        }

        target->BeginDraw();
        target->Clear(D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.0f));
        target->DrawTextLayout(D2D1::Point2F(kPadding, kPadding), layout.Get(), brush.Get());
        if (FAILED(target->EndDraw()))
        {
            std::cerr << "UIText: EndDraw failed." << std::endl;
            return;
        }
    }   // 描画先はここで解放する（画像を読み出す前に）

    // ---- 3. 画素を読み出し、元の色に戻して D3D11 の画像にする ---------------------------------
    std::vector<uint8_t> pixels(static_cast<size_t>(imageW) * imageH * 4);
    {
        WICRect lockRect{ 0, 0, static_cast<INT>(imageW), static_cast<INT>(imageH) };
        ComPtr<IWICBitmapLock> lock;
        if (FAILED(bitmap->Lock(&lockRect, WICBitmapLockRead, lock.GetAddressOf())))
        {
            std::cerr << "UIText: Lock failed." << std::endl;
            return;
        }
        UINT  stride = 0;
        UINT  size   = 0;
        BYTE* data   = nullptr;
        lock->GetStride(&stride);
        if (FAILED(lock->GetDataPointer(&size, &data)) || data == nullptr)
        {
            return;
        }
        Unpremultiply(data, stride, pixels.data(), imageW, imageH);
    }

    D3D11_TEXTURE2D_DESC desc{};
    desc.Width            = imageW;
    desc.Height           = imageH;
    desc.MipLevels        = 1;
    desc.ArraySize        = 1;
    desc.Format           = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage            = D3D11_USAGE_IMMUTABLE;
    desc.BindFlags        = D3D11_BIND_SHADER_RESOURCE;

    D3D11_SUBRESOURCE_DATA init{};
    init.pSysMem     = pixels.data();
    init.SysMemPitch = imageW * 4;

    ComPtr<ID3D11Texture2D> texture;
    if (FAILED(device->CreateTexture2D(&desc, &init, texture.GetAddressOf())) ||
        FAILED(device->CreateShaderResourceView(texture.Get(), nullptr, m_Image.GetAddressOf())))
    {
        std::cerr << "UIText: CreateTexture2D failed." << std::endl;
        m_Image.Reset();
        return;
    }

    m_ImageW = static_cast<float>(imageW);
    m_ImageH = static_cast<float>(imageH);
    m_TextW  = textW / m_BuiltScale;   // 揃え方の計算は UIElement の座標（100% のときの値）で行う
    m_TextH  = textH / m_BuiltScale;
}
