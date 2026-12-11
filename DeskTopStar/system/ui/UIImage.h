#pragma once
//==============================================================================
// UIImage.h
//
//  画像を 1 枚表示する UIElement（飾り用）。
//  初期設定ではクリックを受け止めない（親の UIElement、なければ UI の外へ渡る）。
//==============================================================================

#include <string>
#include "UIElement.h"
#include "UIStyle.h"

class UIImage : public UIElement
{
public:
    UIImage()
    {
        SetHitTestable(false);
    }

    /// 画像（UIRenderer で読み込む）
    void SetTexture(const std::string& path) { m_TexturePath = path; }
    /// 表示の仕方
    enum class FitMode
    {
        Stretch,   ///< 四角形いっぱいに引き伸ばす
        Fit,       ///< 縦横比を保って、四角形に収まる一番大きい大きさにする（余りはすき間）
        Cover,     ///< 縦横比を保って、四角形をすき間なく埋める（はみ出した部分は切る）
    };

    /// 画像の色に掛ける色
    void SetColor(const Color& color) { m_Color = color; }
    /// 表示の仕方（初期値は Fit）
    void SetFitMode(FitMode mode) { m_FitMode = mode; }
    FitMode GetFitMode() const { return m_FitMode; }
    /// true なら縦横比を保って収める（Fit）、false なら四角形いっぱいに引き伸ばす（Stretch）
    void SetKeepAspect(bool keep) { m_FitMode = keep ? FitMode::Fit : FitMode::Stretch; }
    /// Cover のとき、画像のどこを中心に残すか（0〜1。0.5 なら真ん中）
    void SetFocus(float x, float y) { m_FocusX = x; m_FocusY = y; }
    /// 調整色（画像の色に掛ける。白なら元の色のまま）
    void SetTint(const Color& tint) { m_Tint = tint; }

    const char* GetTypeName() const override { return "UIImage"; }
    void GetColorSlots(std::vector<UIColorSlot>& out) override
    {
        out.push_back({ "Image", &m_Tint });
    }

protected:
    void OnDraw() override
    {
        CTexture* texture = UIRenderer::GetTexture(m_TexturePath);
        const Color color = UIStyle::Multiply(m_Color, m_Tint);
        switch (m_FitMode)
        {
        case FitMode::Fit:
            UIRenderer::DrawImageFit(texture, GetRect(), color);
            break;
        case FitMode::Cover:
            UIRenderer::DrawImageCover(texture, GetRect(), color, m_FocusX, m_FocusY);
            break;
        case FitMode::Stretch:
        default:
            UIRenderer::DrawImage(texture, GetRect(), color);
            break;
        }
    }

private:
    std::string m_TexturePath;
    Color       m_Color      = Color(1.0f, 1.0f, 1.0f, 1.0f);
    FitMode     m_FitMode    = FitMode::Fit;
    float       m_FocusX     = 0.5f;
    float       m_FocusY     = 0.5f;
    Color       m_Tint       = UIStyle::kTintDefault;
};
