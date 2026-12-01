#include "UIDebugEditor.h"

#if USE_DEBUG_UI
#include <vector>
#include "UICanvas.h"
#include "UIStyle.h"
#include "../imgui/imgui.h"

namespace
{
    UICanvas*  g_canvas   = nullptr;   // 選んだ部品のキャンバス
    UIElement* g_selected = nullptr;   // 選んでいる部品

    const Color     kSelectionColor = Color(1.0f, 0.85f, 0.1f, 1.0f);   // 選択枠の色
    constexpr float kSelectionWidth = 2.0f;                            // 選択枠の太さ

    /// element が ancestor と同じか、その子孫か
    bool IsSelfOrDescendant(const UIElement* element, const UIElement* ancestor)
    {
        for (const UIElement* e = element; e != nullptr; e = e->GetParent())
        {
            if (e == ancestor)
            {
                return true;
            }
        }
        return false;
    }

    void ClearSelection()
    {
        g_canvas   = nullptr;
        g_selected = nullptr;
    }
}

void UIDebugEditor::Pick(UICanvas& canvas, float x, float y)
{
    UIElement* root = &canvas.GetRoot();
    UIElement* hit  = root->PickTest(x, y);
    if (hit == root)
    {
        hit = nullptr;   // 一番上の部品（ウィンドウ全体）は選ばない
    }

    // 選んでいる部品（またはその子）をもう一度押したら、親を選ぶ。一番上まで来たら押した部品に戻る
    if (hit != nullptr && g_canvas == &canvas && g_selected != nullptr &&
        IsSelfOrDescendant(hit, g_selected))
    {
        UIElement* parent = g_selected->GetParent();
        if (parent != nullptr && parent != root)
        {
            hit = parent;
        }
    }

    if (hit == nullptr)
    {
        ClearSelection();
        return;
    }
    g_canvas   = &canvas;
    g_selected = hit;
}

void UIDebugEditor::DrawSelection(UICanvas& canvas)
{
    if (g_canvas != &canvas || g_selected == nullptr || !g_selected->IsVisible())
    {
        return;
    }

    // 部品の外側に枠を描く（上・下・左・右）
    const UIRect& r = g_selected->GetRect();
    const float   t = kSelectionWidth;
    UIRenderer::DrawRect(UIRect{ r.x - t,   r.y - t,    r.w + t * 2.0f, t }, kSelectionColor);
    UIRenderer::DrawRect(UIRect{ r.x - t,   r.Bottom(), r.w + t * 2.0f, t }, kSelectionColor);
    UIRenderer::DrawRect(UIRect{ r.x - t,   r.y,        t,              r.h }, kSelectionColor);
    UIRenderer::DrawRect(UIRect{ r.Right(), r.y,        t,              r.h }, kSelectionColor);
}

void UIDebugEditor::DrawPanel()
{
    ImGui::SetNextWindowPos(ImVec2(450.0f, 520.0f), ImGuiCond_FirstUseEver);
    ImGui::Begin("UI Color");

    if (g_selected == nullptr)
    {
        ImGui::TextUnformatted("Alt + left click a UI element to select it.");
        ImGui::End();
        return;
    }

    const std::string& name = g_selected->GetName();
    ImGui::Text("Selected : %s  %s", g_selected->GetTypeName(), name.empty() ? "(no name)" : name.c_str());

    // 親を選ぶ（一番上の部品は選ばない）・選択を外す
    UIElement* parent = g_selected->GetParent();
    if (parent != nullptr && g_canvas != nullptr && parent != &g_canvas->GetRoot())
    {
        if (ImGui::Button("Select parent"))
        {
            g_selected = parent;
        }
        ImGui::SameLine();
    }
    if (ImGui::Button("Deselect"))
    {
        ClearSelection();
        ImGui::End();
        return;
    }

    // 色の調整項目（元の色に掛ける色。透明度も変えられる）
    ImGui::Separator();
    std::vector<UIColorSlot> slots;
    g_selected->GetColorSlots(slots);
    if (slots.empty())
    {
        ImGui::TextUnformatted("This element has no color.");
    }
    for (const UIColorSlot& slot : slots)
    {
        ImGui::PushID(slot.label);
        ImGui::ColorEdit4(slot.label, &slot.tint->x);
        ImGui::SameLine();
        if (ImGui::Button("Reset"))
        {
            *slot.tint = UIStyle::kTintDefault;
        }
        ImGui::PopID();
    }

    ImGui::End();
}

void UIDebugEditor::OnCanvasDestroyed(UICanvas& canvas)
{
    if (g_canvas == &canvas)
    {
        ClearSelection();
    }
}
#endif
