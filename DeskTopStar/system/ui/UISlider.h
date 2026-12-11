#pragma once
//==============================================================================
// UISlider.h
//
//  横向きのスライダー（値は 0〜1）。
//  溝のどこを押してもつまみがそこへ動き、押したまま左右へ動かすと値が変わる。
//  見た目：角丸の溝・値までの塗り・丸いつまみ（大きさは UIElement の高さ）。
//==============================================================================

#include <functional>
#include "UIElement.h"
#include "UIStyle.h"

class UISlider : public UIElement
{
public:
    UISlider();

    /// 値を設定する（0〜1 に収める）。notify が true なら、変わったときの処理も呼ぶ
    void  SetValue(float value, bool notify = false);
    float GetValue() const { return m_Value; }

    /// 操作で値が変わったときの処理（引数は変わった後の値。ドラッグ中も呼ばれる）
    void SetOnChanged(std::function<void(float)> handler) { m_OnChanged = std::move(handler); }
    /// 左ボタンを離したときの処理（引数は離したときの値）。
    /// ドラッグ中ではなく、操作を終えたときに一度だけ反映したい処理に使う。
    /// 操作の途中で中断されたとき（Alt+Tab など）は呼ばない（値は押す前に戻る）
    void SetOnReleased(std::function<void(float)> handler) { m_OnReleased = std::move(handler); }

    /// 色（溝・値までの塗り・つまみ）
    void SetColors(const Color& track, const Color& fill, const Color& knob);

    const char* GetTypeName() const override { return "UISlider"; }
    void GetColorSlots(std::vector<UIColorSlot>& out) override
    {
        out.push_back({ "Track", &m_TrackTint });
        out.push_back({ "Fill",  &m_FillTint });
        out.push_back({ "Knob",  &m_KnobTint });
    }

protected:
    void OnDraw() override;
    void OnMouseDown(float x, float y) override;
    void OnMouseMove(float x, float y) override;
    void OnMouseUp(float x, float y, bool inside) override;
    void OnCaptureCancelled() override;

private:
    /// カーソルの横の位置から値を決める
    void SetValueFromX(float x);
    /// つまみの中心が動ける範囲（左端と右端の x）
    void GetKnobRange(float& left, float& right) const;

    float                      m_Value = 0.0f;
    float                      m_PressStartValue = 0.0f;   ///< 押したときの値（中断されたら戻す）
    std::function<void(float)> m_OnChanged;
    std::function<void(float)> m_OnReleased;

    Color m_ColorTrack = UIStyle::kSliderTrack;
    Color m_ColorFill  = UIStyle::kSliderFill;
    Color m_ColorKnob  = UIStyle::kSliderKnob;

    // 調整色（溝・塗り・つまみの色に掛ける。白なら元の色のまま）
    Color m_TrackTint = UIStyle::kTintDefault;
    Color m_FillTint  = UIStyle::kTintDefault;
    Color m_KnobTint  = UIStyle::kTintDefault;
};
