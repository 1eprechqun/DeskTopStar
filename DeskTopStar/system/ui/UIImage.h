#pragma once
//==============================================================================
// UIImage.h
//
//  画像を 1 枚表示する部品（飾り用）。
//  初期設定ではクリックを受け止めない（親の部品、なければ UI の外へ渡る）。
//==============================================================================

#include <string>
#include "UIElement.h"

class UIImage : public UIElement
{
public:
    UIImage()
    {
        SetHitTestable(false);
    }

    /// 画像（UIRenderer で読み込む）
    void SetTexture(const std::string& path) { m_TexturePath = path; }
    /// 画像の色に掛ける色
    void SetColor(const Color& color) { m_Color = color; }
    /// true なら縦横比を保って収める、false なら四角形いっぱいに引き伸ばす
    void SetKeepAspect(bool keep) { m_KeepAspect = keep; }

protected:
    void OnDraw() override
    {
        CTexture* texture = UIRenderer::GetTexture(m_TexturePath);
        if (m_KeepAspect)
        {
            UIRenderer::DrawImageFit(texture, GetRect(), m_Color);
        }
        else
        {
            UIRenderer::DrawImage(texture, GetRect(), m_Color);
        }
    }

private:
    std::string m_TexturePath;
    Color       m_Color      = Color(1.0f, 1.0f, 1.0f, 1.0f);
    bool        m_KeepAspect = true;
};
