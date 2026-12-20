#pragma once
//==============================================================================
// UIHoverGroup.h
//
//  カーソルが描画部分に乗ると表示し、ウィンドウの四角形の外に出るまで表示し続ける UIElement のまとまり。
//  メインウィンドウの右上のボタン（設定・閉じる）と、受け取りログのウィンドウ（ピン・位置固定）に使う。
//  中の UIElement は AddChild で足す。
//  透明なところが多いウィンドウでは SetShowInWindow(true) にすると、描画部分でなくても、
//  ウィンドウの四角形に入っただけで出す。
//  自分はクリックを受け止めない（ボタンの間の隙間のクリックは UI の外へ渡る）。
//==============================================================================

#include "UIElement.h"

class UIHoverGroup : public UIElement
{
public:
    UIHoverGroup()
    {
        SetHitTestable(false);
        SetVisible(false);   // 最初は隠しておき、カーソルが描画部分に乗ったら出す
    }

    /// 常に表示するか（true なら隠さない。カーソルの位置に関係なく出したまま）
    void SetAlwaysVisible(bool always)
    {
        m_AlwaysVisible = always;
        if (always)
        {
            SetVisible(true);
        }
    }
    bool IsAlwaysVisible() const { return m_AlwaysVisible; }

    /// ウィンドウの四角形に入っただけで出すか（false なら描画部分に乗ったときだけ出す。初期値 false）
    void SetShowInWindow(bool show) { m_ShowInWindow = show; }
    bool IsShowInWindow() const { return m_ShowInWindow; }

    /// 毎フレーム、UICanvas::Update の前に呼ぶ
    /// @param cursorOnDrawn  カーソルが描画部分の上にあるか
    /// @param cursorInWindow カーソルがウィンドウの四角形の中にあるか
    /// @param holding        UIElement を押している最中か（その間は隠さない）
    void UpdateHover(bool cursorOnDrawn, bool cursorInWindow, bool holding)
    {
        // 常に表示する設定なら、出したままにする
        if (m_AlwaysVisible)
        {
            SetVisible(true);
            return;
        }

        if (!IsVisible())
        {
            // 隠れている：描画部分に乗ったら出す（SetShowInWindow なら、ウィンドウの四角形に入ったら出す）
            if (cursorInWindow && (cursorOnDrawn || m_ShowInWindow))
            {
                SetVisible(true);
            }
            return;
        }

        // 出ている：ウィンドウの外へ出たら隠す（ボタンを押したまま外へずらしている間は隠さない）
        if (!cursorInWindow && !holding)
        {
            SetVisible(false);
        }
    }

    const char* GetTypeName() const override { return "UIHoverGroup"; }

private:
    bool m_AlwaysVisible = false;   // 常に表示するか
    bool m_ShowInWindow  = false;   // ウィンドウの四角形に入っただけで出すか
};
