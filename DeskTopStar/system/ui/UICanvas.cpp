#include "UICanvas.h"
#include "UIDebugEditor.h"

UICanvas::UICanvas()
{
    // 一番上の UIElement はクライアント領域と同じ大きさ。UIElement のない所のクリックは UI の外（ドラッグ・下へ通す）へ渡す
    m_Root.SetFillParent(true);
    m_Root.SetHitTestable(false);
    m_Root.SetLayoutEditable(false);   // ウィンドウ全体なので、位置・大きさは調整しない
}

void UICanvas::Update(float cursorX, float cursorY, bool cursorInside, float width, float height)
{
    // 配置は 100% のときの大きさで計算する（描くときに拡大率を掛ける）
    m_Root.UpdateLayout(UIRect{ 0.0f, 0.0f, ToCanvas(width), ToCanvas(height) });

    // UIElement が増えた・動いた・表示が変わったときのために、毎フレームも決め直す
    // （クリックを下へ通している間はマウスのメッセージが届かないので、これがないとカーソルが乗ったことが分からない）
    RefreshHover(ToCanvas(cursorX), ToCanvas(cursorY), cursorInside);
}

void UICanvas::Draw()
{
    UIRenderer::Begin(m_Scale);
    m_Root.Draw();
#if USE_DEBUG_UI
    UIDebugEditor::DrawSelection(*this);   // Debug：選択中の UIElement の枠（一番手前に描く）
#endif
    UIRenderer::End();
}

bool UICanvas::OnMouseDown(float x, float y)
{
    x = ToCanvas(x);
    y = ToCanvas(y);
    UIElement* hit = m_Root.HitTest(x, y);
    if (hit == nullptr)
    {
        return false;   // UI の外：ウィンドウのドラッグなどへ
    }

    // 無効な UIElement は反応しないが、クリックは受け止める
    if (hit->IsEffectivelyEnabled())
    {
        m_Captured = hit;
        hit->m_Pressed = true;
        SetHovered(hit);
        hit->OnMouseDown(x, y);
    }
    return true;
}

void UICanvas::OnMouseMove(float x, float y)
{
    x = ToCanvas(x);
    y = ToCanvas(y);
    if (m_Captured != nullptr)
    {
        m_Captured->OnMouseMove(x, y);
    }
    RefreshHover(x, y, true);
}

void UICanvas::OnMouseUp(float x, float y)
{
    if (m_Captured == nullptr)
    {
        return;
    }
    x = ToCanvas(x);
    y = ToCanvas(y);

    // 先に押している状態を解いてから知らせる（知らせた先で UIElement の表示が変わっても困らないように）
    UIElement* element = m_Captured;
    m_Captured = nullptr;
    element->m_Pressed = false;

    const bool inside = element->IsVisible() && element->GetRect().Contains(x, y);
    element->OnMouseUp(x, y, inside);

    RefreshHover(x, y, true);
}

void UICanvas::CancelCapture()
{
    if (m_Captured == nullptr)
    {
        return;
    }

    UIElement* element = m_Captured;
    m_Captured = nullptr;
    element->m_Pressed = false;
    element->OnCaptureCancelled();   // UIElement ごとの中断の扱い（初期設定は外で離したことにする）
    SetHovered(nullptr);
}

bool UICanvas::HitTest(float x, float y)
{
    return m_Root.HitTest(ToCanvas(x), ToCanvas(y)) != nullptr;
}

void UICanvas::SetHovered(UIElement* element)
{
    if (element == m_Hovered)
    {
        return;
    }
    if (m_Hovered != nullptr)
    {
        m_Hovered->m_Hovered = false;
        m_Hovered->OnMouseLeave();
    }
    m_Hovered = element;
    if (m_Hovered != nullptr)
    {
        m_Hovered->m_Hovered = true;
        m_Hovered->OnMouseEnter();
    }
}

void UICanvas::RefreshHover(float x, float y, bool inside)
{
    UIElement* target = inside ? m_Root.HitTest(x, y) : nullptr;

    // 無効な UIElement にはカーソルが乗った扱いをしない
    if (target != nullptr && !target->IsEffectivelyEnabled())
    {
        target = nullptr;
    }

    // 押している間は、押した UIElement だけが「乗っている」になれる（ほかのボタンが光らないように）
    if (m_Captured != nullptr)
    {
        const bool onCaptured = m_Captured->IsVisible() && m_Captured->GetRect().Contains(x, y);
        target = onCaptured ? m_Captured : nullptr;
    }

    SetHovered(target);
}
