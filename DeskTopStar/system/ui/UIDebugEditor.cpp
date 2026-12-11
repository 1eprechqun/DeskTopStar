#include "UIDebugEditor.h"

#if USE_DEBUG_UI
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <string>
#include <vector>
#include "UICanvas.h"
#include "UIStyle.h"
#include "UIOverrides.h"
#include "UIText.h"
#include "UIButton.h"
#include "../DeveloperSettings.h"
#include "../imgui/imgui.h"

namespace
{
    UICanvas*  g_canvas   = nullptr;   // 選んだ UIElement のキャンバス
    UIElement* g_selected = nullptr;   // 選んでいる UIElement

    const Color     kSelectionColor = Color(1.0f, 0.85f, 0.1f, 1.0f);   // 選択枠の色
    constexpr float kSelectionWidth = 2.0f;                            // 選択枠の太さ
    constexpr float kDragThreshold  = 4.0f;                            // これ以上動いたらドラッグ（ピクセル）

    /// Alt+左ボタンを押している間の状態
    struct AltPress
    {
        bool       active        = false;
        bool       dragging      = false;
        UIElement* hit           = nullptr;   ///< 押した位置の UIElement
        bool       cycleOnClick  = false;     ///< 動かさずに離したら親へ選び直すか（選んでいる UIElement の上で押した）
        float      startX        = 0.0f;
        float      startY        = 0.0f;
        float      startOffsetX  = 0.0f;      ///< ドラッグを始めたときの、選んでいる UIElement のずらし量
        float      startOffsetY  = 0.0f;
    };
    AltPress g_press;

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

    void Select(UICanvas& canvas, UIElement* element)
    {
        g_canvas   = &canvas;
        g_selected = element;
    }

    // ---- パネルの各欄 ----------------------------------------------------------------

    /// 配置の欄。値を変えたら true
    bool DrawLayoutSection(UIElement& element)
    {
        ImGui::SeparatorText("Layout");
        if (!element.IsLayoutEditable())
        {
            ImGui::TextUnformatted("Layout is not editable.");
            return false;
        }
        bool changed = false;

        // 基準位置（変えても見た目の位置は動かない）
        int anchor = static_cast<int>(element.GetAnchor());
        if (ImGui::Combo("Anchor", &anchor, UIOverrides::GetAnchorNames(), 9))
        {
            element.SetAnchorKeepPosition(static_cast<UIAnchor>(anchor));
            changed = true;
        }

        // ずらし量・大きさ（ドラッグか入力。整数のピクセルに丸める）
        float offset[2] = { element.GetOffsetX(), element.GetOffsetY() };
        if (ImGui::DragFloat2("Offset", offset, 1.0f, -10000.0f, 10000.0f, "%.0f"))
        {
            element.SetOffset(std::round(offset[0]), std::round(offset[1]));
            changed = true;
        }
        float size[2] = { element.GetWidth(), element.GetHeight() };
        if (ImGui::DragFloat2("Size", size, 1.0f, 1.0f, 10000.0f, "%.0f"))
        {
            element.SetSize((std::max)(1.0f, std::round(size[0])), (std::max)(1.0f, std::round(size[1])));
            changed = true;
        }

        if (ImGui::Button("Reset layout"))
        {
            element.ResetLayoutToDefault();
            changed = true;
        }
        ImGui::SameLine();
        ImGui::TextDisabled("(default: %s  %.0f, %.0f  %.0f x %.0f)",
            UIOverrides::AnchorToString(element.GetDefaultAnchor()),
            element.GetDefaultOffsetX(), element.GetDefaultOffsetY(),
            element.GetDefaultWidth(), element.GetDefaultHeight());
        return changed;
    }

    /// 色の欄。値を変えたら true
    bool DrawColorSection(UIElement& element)
    {
        ImGui::SeparatorText("Color");
        std::vector<UIColorSlot> slots;
        element.GetColorSlots(slots);
        if (slots.empty())
        {
            ImGui::TextUnformatted("This element has no color.");
            return false;
        }
        bool changed = false;
        for (size_t i = 0; i < slots.size(); ++i)
        {
            ImGui::PushID(slots[i].label);
            if (ImGui::ColorEdit4(slots[i].label, &slots[i].tint->x))
            {
                changed = true;
            }
            ImGui::SameLine();
            if (ImGui::Button("Reset"))
            {
                *slots[i].tint = element.GetDefaultTint(i);   // コードで決めた色に戻す
                changed = true;
            }
            ImGui::PopID();
        }
        return changed;
    }

    /// std::string をそのまま ImGui の入力欄で使うための処理（文字が増えたら領域を広げる）
    int ResizeStringCallback(ImGuiInputTextCallbackData* data)
    {
        if (data->EventFlag == ImGuiInputTextFlags_CallbackResize)
        {
            auto* str = static_cast<std::string*>(data->UserData);
            str->resize(static_cast<size_t>(data->BufTextLen));
            data->Buf = str->data();
        }
        return 0;
    }

    /// 複数行の入力欄（std::string 版）。文字が変わったら true
    bool InputTextMultiline(const char* label, std::string& str, const ImVec2& size, ImGuiInputTextFlags flags)
    {
        return ImGui::InputTextMultiline(label, str.data(), str.capacity() + 1, size,
                                         flags | ImGuiInputTextFlags_CallbackResize,
                                         ResizeStringCallback, &str);
    }

    /// 文字の欄（UIText を選んでいるときだけ出す）。値を変えたら true
    bool DrawTextSection(UIElement& element)
    {
        UIText* text = dynamic_cast<UIText*>(&element);
        if (text == nullptr)
        {
            return false;
        }
        bool changed = false;

        ImGui::SeparatorText("Text");

        // 入力中は ImGui が自分の作業領域を持つので、毎フレーム写した文字列を渡してよい
        std::string work = text->GetText();
        const ImVec2 size(-FLT_MIN, ImGui::GetTextLineHeight() * 4.0f);
        const ImGuiInputTextFlags readOnly = text->IsTextEditable() ? 0 : ImGuiInputTextFlags_ReadOnly;
        if (InputTextMultiline("##Text", work, size, readOnly))
        {
            text->SetText(work);   // 変わったときだけ画像を作り直す
            changed = true;
        }
        if (!text->IsTextEditable())
        {
            ImGui::TextDisabled("Text is set by the program.");
        }

        float fontSize = text->GetFontSize();
        if (ImGui::DragFloat("Font size", &fontSize, 0.5f, 1.0f, 512.0f, "%.1f"))
        {
            text->SetFontSize(fontSize);
            changed = true;
        }

        int align = static_cast<int>(text->GetAlign());
        if (ImGui::Combo("Align", &align, UIText::GetAlignNames(), 3))
        {
            text->SetAlign(static_cast<UIText::Align>(align));
            changed = true;
        }

        if (ImGui::Button("Reset text"))
        {
            text->ResetTextToDefault();   // コードで決めた文字・大きさ・揃え方に戻す
            changed = true;
        }
        ImGui::SameLine();
        ImGui::TextDisabled("(default: %.1f  %s)", text->GetDefaultFontSize(), UIText::AlignToString(text->GetDefaultAlign()));
        return changed;
    }

    void DrawFileSection()
    {
        ImGui::SeparatorText("File");
        const std::string path = DeveloperSettings::GetPath().generic_string();
        ImGui::Text("File : %s", path.c_str());
        if (ImGui::Button("Save"))
        {
            DeveloperSettings::Save();
        }
        ImGui::SameLine();
        if (ImGui::Button("Revert"))
        {
            DeveloperSettings::Revert();
        }
        ImGui::TextUnformatted(DeveloperSettings::GetLastMessage().c_str());
        ImGui::TextDisabled("Save / Revert also include window size settings.");
    }
}

bool UIDebugEditor::BeginAltPress(UICanvas& canvas, float x, float y)
{
    g_press = AltPress{};

    // UIElement の座標（表示スケール 100% のときの値）に直す
    x = canvas.ToCanvas(x);
    y = canvas.ToCanvas(y);

    UIElement* root = &canvas.GetRoot();
    UIElement* hit  = root->PickTest(x, y);
    if (hit == root)
    {
        hit = nullptr;   // 一番上の UIElement（ウィンドウ全体）は選ばない
    }
    if (hit == nullptr)
    {
        ClearSelection();   // 何もない所：選択を外す
        return false;
    }

    // 選んでいる UIElement（またはその子）の上なら、選択はそのまま（ドラッグなら選んでいる UIElement を動かす）。
    // それ以外なら、押した UIElement を選ぶ
    const bool onSelected = (g_canvas == &canvas && g_selected != nullptr && IsSelfOrDescendant(hit, g_selected));
    if (!onSelected)
    {
        Select(canvas, hit);
    }

    g_press.active       = true;
    g_press.hit          = hit;
    g_press.cycleOnClick = onSelected;
    g_press.startX       = x;
    g_press.startY       = y;
    g_press.startOffsetX = g_selected->GetOffsetX();
    g_press.startOffsetY = g_selected->GetOffsetY();
    return true;
}

void UIDebugEditor::AltMove(float x, float y)
{
    if (!g_press.active || g_selected == nullptr || g_canvas == nullptr)
    {
        return;
    }

    // UIElement の座標（表示スケール 100% のときの値）に直す
    x = g_canvas->ToCanvas(x);
    y = g_canvas->ToCanvas(y);

    const float dx = x - g_press.startX;
    const float dy = y - g_press.startY;
    if (!g_press.dragging)
    {
        if (std::fabs(dx) < kDragThreshold && std::fabs(dy) < kDragThreshold)
        {
            return;   // 少し動くまではドラッグにしない
        }
        g_press.dragging = true;
    }

    // ずらし量を動いた分だけ変える（どの基準位置でも、ずらし量と見た目の位置は同じだけ動く）
    if (g_selected->IsLayoutEditable())
    {
        g_selected->SetOffset(std::round(g_press.startOffsetX + dx), std::round(g_press.startOffsetY + dy));
        UIOverrides::OnElementEdited(*g_selected);   // 同じ名前の UIElement へ写す
    }
}

void UIDebugEditor::AltRelease(float /*x*/, float /*y*/)
{
    if (!g_press.active)
    {
        return;
    }

    // 動かさずに、選んでいる UIElement の上で離した：親を選ぶ。一番上まで来たら押した UIElement に戻る
    if (!g_press.dragging && g_press.cycleOnClick && g_canvas != nullptr && g_selected != nullptr)
    {
        UIElement* parent = g_selected->GetParent();
        g_selected = (parent != nullptr && parent != &g_canvas->GetRoot()) ? parent : g_press.hit;
    }
    g_press = AltPress{};
}

void UIDebugEditor::CancelAltPress()
{
    if (g_press.active && g_press.dragging && g_selected != nullptr && g_selected->IsLayoutEditable())
    {
        g_selected->SetOffset(g_press.startOffsetX, g_press.startOffsetY);   // 元の位置に戻す
        UIOverrides::OnElementEdited(*g_selected);
    }
    g_press = AltPress{};
}

void UIDebugEditor::DrawSelection(UICanvas& canvas)
{
    if (g_canvas != &canvas || g_selected == nullptr || !g_selected->IsVisible())
    {
        return;
    }

    // UIElement の外側に枠を描く（上・下・左・右）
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
    ImGui::Begin("UI Editor");

    if (g_selected == nullptr)
    {
        ImGui::TextUnformatted("Alt + left click : select");
        ImGui::TextUnformatted("Alt + left drag  : move");
    }
    else
    {
        const std::string& name = g_selected->GetName();
        ImGui::Text("Selected : %s  %s", g_selected->GetTypeName(), name.empty() ? "(no name)" : name.c_str());
        if (name.empty())
        {
            ImGui::TextColored(ImVec4(1.0f, 0.7f, 0.3f, 1.0f), "No name: changes are not saved.");
        }
        else if (!g_selected->IsSavedToFile())
        {
            ImGui::TextColored(ImVec4(1.0f, 0.7f, 0.3f, 1.0f), "Debug only: changes are not saved to the file.");
        }

        // 親を選ぶ（一番上の UIElement は選ばない）・選択を外す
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
        }

        if (g_selected != nullptr)
        {
            bool changed = false;
            changed |= DrawLayoutSection(*g_selected);
            changed |= DrawColorSection(*g_selected);
            changed |= DrawTextSection(*g_selected);
            if (changed)
            {
                UIOverrides::OnElementEdited(*g_selected);   // 同じ名前の UIElement（ほかのウィンドウの簡易設定 UI など）へ写す
            }

            // ボタンを選んでいるときは、そのボタンの文字の UIElement の欄も出す（文字の上で Alt+クリックしなくても編集できるように）
            if (const UIButton* button = dynamic_cast<const UIButton*>(g_selected); button != nullptr && button->GetLabel() != nullptr)
            {
                UIText& label = *button->GetLabel();
                ImGui::PushID("ButtonLabel");
                ImGui::Text("Button text : %s", label.GetName().empty() ? "(no name)" : label.GetName().c_str());
                if (DrawTextSection(label))
                {
                    UIOverrides::OnElementEdited(label);
                }
                ImGui::PopID();
            }
        }
    }

    DrawFileSection();
    ImGui::End();
}

void UIDebugEditor::OnCanvasDestroyed(UICanvas& canvas)
{
    if (g_canvas == &canvas)
    {
        ClearSelection();
        g_press = AltPress{};
    }
}
#endif
