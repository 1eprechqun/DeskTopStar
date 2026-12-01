#include "UIElement.h"

namespace
{
    /// 基準位置の横の割合（左 0・中央 0.5・右 1）
    float AnchorFactorX(UIAnchor anchor)
    {
        switch (anchor)
        {
        case UIAnchor::TopCenter:
        case UIAnchor::Center:
        case UIAnchor::BottomCenter:
            return 0.5f;
        case UIAnchor::TopRight:
        case UIAnchor::MiddleRight:
        case UIAnchor::BottomRight:
            return 1.0f;
        default:
            return 0.0f;
        }
    }

    /// 基準位置の縦の割合（上 0・中央 0.5・下 1）
    float AnchorFactorY(UIAnchor anchor)
    {
        switch (anchor)
        {
        case UIAnchor::MiddleLeft:
        case UIAnchor::Center:
        case UIAnchor::MiddleRight:
            return 0.5f;
        case UIAnchor::BottomLeft:
        case UIAnchor::BottomCenter:
        case UIAnchor::BottomRight:
            return 1.0f;
        default:
            return 0.0f;
        }
    }
}

void UIElement::UpdateLayout(const UIRect& parentRect)
{
    if (m_FillParent)
    {
        m_Rect = parentRect;
    }
    else
    {
        // 親の基準点に、自分の基準点を重ねる
        const float fx = AnchorFactorX(m_Anchor);
        const float fy = AnchorFactorY(m_Anchor);
        m_Rect.x = parentRect.x + parentRect.w * fx - m_Width  * fx + m_OffsetX;
        m_Rect.y = parentRect.y + parentRect.h * fy - m_Height * fy + m_OffsetY;
        m_Rect.w = m_Width;
        m_Rect.h = m_Height;
    }

    for (auto& child : m_Children)
    {
        child->UpdateLayout(m_Rect);
    }
}

void UIElement::Draw()
{
    if (!m_Visible)
    {
        return;
    }

    OnDraw();

    // 後に足した子ほど手前に描く
    for (auto& child : m_Children)
    {
        child->Draw();
    }
}

UIElement* UIElement::HitTest(float x, float y)
{
    if (!m_Visible)
    {
        return nullptr;
    }

    // 手前（後に足したもの）から調べる
    for (auto it = m_Children.rbegin(); it != m_Children.rend(); ++it)
    {
        if (UIElement* hit = (*it)->HitTest(x, y))
        {
            return hit;
        }
    }

    if (m_HitTestable && m_Rect.Contains(x, y))
    {
        return this;
    }
    return nullptr;
}

UIElement* UIElement::PickTest(float x, float y)
{
    if (!m_Visible)
    {
        return nullptr;
    }

    // 手前（後に足したもの）から調べる
    for (auto it = m_Children.rbegin(); it != m_Children.rend(); ++it)
    {
        if (UIElement* hit = (*it)->PickTest(x, y))
        {
            return hit;
        }
    }

    return m_Rect.Contains(x, y) ? this : nullptr;
}

bool UIElement::IsEffectivelyEnabled() const
{
    for (const UIElement* e = this; e != nullptr; e = e->m_Parent)
    {
        if (!e->m_Visible || !e->m_Enabled)
        {
            return false;
        }
    }
    return true;
}
