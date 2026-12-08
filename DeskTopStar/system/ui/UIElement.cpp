#include "UIElement.h"
#include <cmath>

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

void UIElement::SetAnchorKeepPosition(UIAnchor anchor)
{
    if (anchor == m_Anchor)
    {
        return;
    }
    if (m_Parent == nullptr || m_FillParent)
    {
        m_Anchor = anchor;
        return;
    }

    // 今の四角形の左上が動かないように、新しい基準位置からのずらし量を求める
    const UIRect& parent = m_Parent->GetRect();
    const float fx = AnchorFactorX(anchor);
    const float fy = AnchorFactorY(anchor);
    m_OffsetX = std::round(m_Rect.x - (parent.x + parent.w * fx - m_Width  * fx));
    m_OffsetY = std::round(m_Rect.y - (parent.y + parent.h * fy - m_Height * fy));
    m_Anchor  = anchor;
}

void UIElement::CaptureDefaults()
{
    if (m_Defaults.captured)
    {
        return;
    }
    m_Defaults.captured = true;
    m_Defaults.anchor   = m_Anchor;
    m_Defaults.offsetX  = m_OffsetX;
    m_Defaults.offsetY  = m_OffsetY;
    m_Defaults.width    = m_Width;
    m_Defaults.height   = m_Height;

    std::vector<UIColorSlot> slots;
    GetColorSlots(slots);
    m_Defaults.tints.clear();
    for (const UIColorSlot& slot : slots)
    {
        m_Defaults.tints.push_back(*slot.tint);
    }

    OnCaptureDefaults();
}

void UIElement::ResetLayoutToDefault()
{
    if (!m_Defaults.captured)
    {
        return;
    }
    m_Anchor  = m_Defaults.anchor;
    m_OffsetX = m_Defaults.offsetX;
    m_OffsetY = m_Defaults.offsetY;
    m_Width   = m_Defaults.width;
    m_Height  = m_Defaults.height;
}

void UIElement::ResetColorsToDefault()
{
    if (!m_Defaults.captured)
    {
        return;
    }
    std::vector<UIColorSlot> slots;
    GetColorSlots(slots);
    for (size_t i = 0; i < slots.size(); ++i)
    {
        *slots[i].tint = GetDefaultTint(i);
    }
}

Color UIElement::GetDefaultTint(size_t index) const
{
    if (index < m_Defaults.tints.size())
    {
        return m_Defaults.tints[index];
    }
    return Color(1.0f, 1.0f, 1.0f, 1.0f);
}

void UIElement::VisitTree(const std::function<void(UIElement&)>& visitor)
{
    visitor(*this);
    for (auto& child : m_Children)
    {
        child->VisitTree(visitor);
    }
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
