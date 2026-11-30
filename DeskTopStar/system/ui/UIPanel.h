#pragma once
//==============================================================================
// UIPanel.h
//
//  角丸の板（背景）。ボタンなどをまとめて置く台に使う。
//  板の上のクリックは受け止める（下のウィンドウへ通したり、ウィンドウのドラッグにしたりしない）。
//==============================================================================

#include "UIElement.h"
#include "UIStyle.h"

class UIPanel : public UIElement
{
public:
    void SetColor(const Color& color) { m_Color = color; }
    void SetCorner(float corner) { m_Corner = corner; }

protected:
    void OnDraw() override
    {
        UIRenderer::DrawBox(GetRect(), m_Corner, m_Color);
    }

private:
    Color m_Color  = UIStyle::kPanelColor;
    float m_Corner = UIStyle::kPanelCorner;
};
