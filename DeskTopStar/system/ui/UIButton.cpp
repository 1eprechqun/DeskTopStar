#include "UIButton.h"
#include <algorithm>

//------------------------------------------------------------------------------
// ボタン
//------------------------------------------------------------------------------
UIButton::UIButton()
{
    SetSize(UIStyle::kButtonSize, UIStyle::kButtonSize);
}

void UIButton::SetIcon(const std::string& path)
{
    m_IconPath = path;
}

void UIButton::SetPlateColors(const Color& normal, const Color& hover, const Color& pressed, const Color& disabled)
{
    m_ColorNormal   = normal;
    m_ColorHover    = hover;
    m_ColorPressed  = pressed;
    m_ColorDisabled = disabled;
}

Color UIButton::GetPlateColor() const
{
    if (!IsEffectivelyEnabled())
    {
        return m_ColorDisabled;
    }
    // 押していても、カーソルがボタンから外れていれば通常の色（離してもクリックにならないことを見せる）
    if (IsPressed())
    {
        return IsHovered() ? m_ColorPressed : m_ColorNormal;
    }
    if (IsHovered())
    {
        return m_ColorHover;
    }
    return m_ColorNormal;
}

void UIButton::OnDraw()
{
    const UIRect& rect = GetRect();

    // 角丸の板（状態ごとの色 × 調整色。どの状態の色にも同じ調整色を掛ける）
    UIRenderer::DrawBox(rect, m_Corner, UIStyle::Multiply(GetPlateColor(), m_PlateTint));

    // アイコン（縦横比を保って、余白の内側に収める）
    if (!m_IconPath.empty())
    {
        const Color iconColor = IsEffectivelyEnabled() ? m_IconColor : UIStyle::kIconDisabled;
        UIRenderer::DrawImageFit(UIRenderer::GetTexture(m_IconPath), rect.Inset(m_IconPadding),
                                 UIStyle::Multiply(iconColor, m_IconTint));
    }
}

void UIButton::OnMouseUp(float /*x*/, float /*y*/, bool inside)
{
    // ボタンの上で離したときだけクリック（外へずらして離せば取り消しになる）
    if (inside)
    {
        OnClicked();
    }
}

void UIButton::OnClicked()
{
    if (m_OnClick)
    {
        m_OnClick();
    }
}

//------------------------------------------------------------------------------
// 切り替えボタン
//------------------------------------------------------------------------------
void UIToggleButton::SetOn(bool on, bool notify)
{
    if (m_On == on)
    {
        return;
    }
    m_On = on;
    if (notify && m_OnChanged)
    {
        m_OnChanged(m_On);
    }
}

void UIToggleButton::OnClicked()
{
    SetOn(!m_On, true);
    UIButton::OnClicked();   // SetOnClick も登録されていれば呼ぶ
}

Color UIToggleButton::GetPlateColor() const
{
    if (!m_On || !IsEffectivelyEnabled())
    {
        return UIButton::GetPlateColor();
    }

    // オンの色を、押している・カーソルが乗っているときは少し変える
    Color color = m_ColorOn;
    if (IsPressed() && IsHovered())
    {
        color = Color(color.R() * 0.8f, color.G() * 0.8f, color.B() * 0.8f, color.A());
    }
    else if (IsHovered() && !IsPressed())
    {
        color = Color((std::min)(color.R() * 1.1f, 1.0f), (std::min)(color.G() * 1.1f, 1.0f),
                      (std::min)(color.B() * 1.1f, 1.0f), color.A());
    }
    return color;
}
