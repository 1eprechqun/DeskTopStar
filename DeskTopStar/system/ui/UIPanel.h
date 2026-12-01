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
    /// 調整色（板の色に掛ける。白なら元の色のまま）
    void SetTint(const Color& tint) { m_Tint = tint; }

    const char* GetTypeName() const override { return "UIPanel"; }
    void GetColorSlots(std::vector<UIColorSlot>& out) override
    {
        out.push_back({ "Plate", &m_Tint });
    }

protected:
    void OnDraw() override
    {
        UIRenderer::DrawBox(GetRect(), m_Corner, UIStyle::Multiply(m_Color, m_Tint));
    }

private:
    Color m_Color  = UIStyle::kPanelColor;
    float m_Corner = UIStyle::kPanelCorner;
    Color m_Tint   = UIStyle::kTintDefault;
};
