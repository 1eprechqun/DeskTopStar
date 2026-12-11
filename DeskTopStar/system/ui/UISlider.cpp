#include "UISlider.h"
#include <algorithm>

namespace
{
    constexpr float kTrackHeightRatio = 0.35f;   ///< 溝の太さ（UIElement の高さに対する割合）
    constexpr float kKnobHoverScale   = 1.0f;    ///< つまみの大きさ（UIElement の高さに対する割合）
    constexpr float kKnobIdleScale    = 0.85f;   ///< カーソルが乗っていないときのつまみの大きさ
}

UISlider::UISlider()
{
    SetSize(160.0f, 20.0f);
}

void UISlider::SetValue(float value, bool notify)
{
    value = std::clamp(value, 0.0f, 1.0f);
    if (value == m_Value)
    {
        return;
    }
    m_Value = value;
    if (notify && m_OnChanged)
    {
        m_OnChanged(m_Value);
    }
}

void UISlider::SetColors(const Color& track, const Color& fill, const Color& knob)
{
    m_ColorTrack = track;
    m_ColorFill  = fill;
    m_ColorKnob  = knob;
}

void UISlider::GetKnobRange(float& left, float& right) const
{
    // つまみが UIElement の外へはみ出さないよう、両端はつまみの半径ぶん内側
    const UIRect& rect = GetRect();
    const float radius = rect.h * 0.5f;
    left  = rect.x + radius;
    right = rect.Right() - radius;
}

void UISlider::SetValueFromX(float x)
{
    float left = 0.0f, right = 0.0f;
    GetKnobRange(left, right);
    const float range = right - left;
    SetValue(range > 0.0f ? (x - left) / range : 0.0f, true);
}

void UISlider::OnMouseDown(float x, float /*y*/)
{
    m_PressStartValue = m_Value;   // 中断されたときに戻す値
    SetValueFromX(x);
}

void UISlider::OnMouseMove(float x, float /*y*/)
{
    if (IsPressed())
    {
        SetValueFromX(x);
    }
}

void UISlider::OnMouseUp(float /*x*/, float /*y*/, bool /*inside*/)
{
    // スライダーは外で離しても、そこまで動かした値で確定する
    if (m_OnReleased)
    {
        m_OnReleased(m_Value);
    }
}

void UISlider::OnCaptureCancelled()
{
    // 操作が中断されたら、押す前の値に戻す（確定の処理は呼ばない）
    SetValue(m_PressStartValue, true);
}

void UISlider::OnDraw()
{
    const UIRect& rect = GetRect();
    const bool enabled = IsEffectivelyEnabled();

    float left = 0.0f, right = 0.0f;
    GetKnobRange(left, right);
    const float knobX = left + (right - left) * m_Value;

    // 溝（両端が丸い細い板）
    const float trackH = rect.h * kTrackHeightRatio;
    const UIRect track{ rect.x, rect.CenterY() - trackH * 0.5f, rect.w, trackH };
    UIRenderer::DrawBox(track, trackH * 0.5f, UIStyle::Multiply(m_ColorTrack, m_TrackTint));

    // 値までの塗り（左端からつまみの中心まで）
    if (enabled)
    {
        const UIRect fill{ track.x, track.y, knobX - track.x, track.h };
        UIRenderer::DrawBox(fill, trackH * 0.5f, UIStyle::Multiply(m_ColorFill, m_FillTint));
    }

    // つまみ（角の丸みを大きさの半分にした板 = 円）
    const float scale = (IsHovered() || IsPressed()) ? kKnobHoverScale : kKnobIdleScale;
    const float knobSize = rect.h * scale;
    const UIRect knob{ knobX - knobSize * 0.5f, rect.CenterY() - knobSize * 0.5f, knobSize, knobSize };
    Color knobColor = m_ColorKnob;
    if (!enabled)
    {
        knobColor.A(knobColor.A() * 0.4f);
    }
    UIRenderer::DrawBox(knob, knobSize * 0.5f, UIStyle::Multiply(knobColor, m_KnobTint));
}
