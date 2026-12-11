#include "UIOverrides.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <set>
#include <vector>
#include "UICanvas.h"

namespace
{
    UIOverrides::Table     g_table;
    std::vector<UICanvas*> g_canvases;
    std::set<std::string>  g_unsavedNames;   // 開発者用の設定ファイルへ保存しない UIElement の名前

    /// 保存しない印の付いた UIElement なら、名前を覚える
    void RememberUnsaved(const UIElement& element)
    {
        if (!element.GetName().empty() && !element.IsSavedToFile())
        {
            g_unsavedNames.insert(element.GetName());
        }
    }

    /// UIAnchor の順
    const char* const kAnchorNames[] =
    {
        "TopLeft",    "TopCenter",    "TopRight",
        "MiddleLeft", "Center",       "MiddleRight",
        "BottomLeft", "BottomCenter", "BottomRight",
    };
    constexpr int kAnchorCount = 9;

    bool SameValue(float a, float b)
    {
        return std::fabs(a - b) < 0.0005f;
    }

    bool SameColor(const Color& a, const Color& b)
    {
        return SameValue(a.R(), b.R()) && SameValue(a.G(), b.G()) &&
               SameValue(a.B(), b.B()) && SameValue(a.A(), b.A());
    }

    /// UIElement へ調整を入れる（書かれている項目だけ）
    void ApplyOverride(UIElement& element, const UIElementOverride& entry)
    {
        if (element.IsLayoutEditable())
        {
            if (entry.anchor)
            {
                element.SetAnchor(*entry.anchor);
            }
            if (entry.offset)
            {
                element.SetOffset((*entry.offset)[0], (*entry.offset)[1]);
            }
            if (entry.size)
            {
                element.SetSize((*entry.size)[0], (*entry.size)[1]);
            }
        }

        if (!entry.colors.empty())
        {
            std::vector<UIColorSlot> slots;
            element.GetColorSlots(slots);
            for (const UIColorSlot& slot : slots)
            {
                const auto it = entry.colors.find(slot.label);
                if (it != entry.colors.end())
                {
                    *slot.tint = it->second;
                }
            }
        }

        if (UIText* label = dynamic_cast<UIText*>(&element))
        {
            if (entry.text && label->IsTextEditable())
            {
                label->SetText(*entry.text);
            }
            if (entry.fontSize)
            {
                label->SetFontSize(*entry.fontSize);
            }
            if (entry.align)
            {
                label->SetAlign(*entry.align);
            }
        }
    }

    /// from の調整できる値（配置・調整色・文字）を、to へ写す（同じ名前の UIElement をそろえるため）
    void CopyEditableValues(UIElement& from, UIElement& to)
    {
        if (from.IsLayoutEditable() && to.IsLayoutEditable())
        {
            to.SetAnchor(from.GetAnchor());
            to.SetOffset(from.GetOffsetX(), from.GetOffsetY());
            to.SetSize(from.GetWidth(), from.GetHeight());
        }

        // 調整色は項目名の合うものだけ
        std::vector<UIColorSlot> fromSlots;
        std::vector<UIColorSlot> toSlots;
        from.GetColorSlots(fromSlots);
        to.GetColorSlots(toSlots);
        for (const UIColorSlot& dst : toSlots)
        {
            for (const UIColorSlot& src : fromSlots)
            {
                if (std::strcmp(dst.label, src.label) == 0)
                {
                    *dst.tint = *src.tint;
                    break;
                }
            }
        }

        UIText* fromText = dynamic_cast<UIText*>(&from);
        UIText* toText   = dynamic_cast<UIText*>(&to);
        if (fromText != nullptr && toText != nullptr)
        {
            if (fromText->IsTextEditable() && toText->IsTextEditable())
            {
                toText->SetText(fromText->GetText());
            }
            toText->SetFontSize(fromText->GetFontSize());
            toText->SetAlign(fromText->GetAlign());
        }
    }

    /// 名前の合う表の値を入れる
    void ApplyFromTable(UIElement& element)
    {
        if (element.GetName().empty())
        {
            return;
        }
        const auto it = g_table.find(element.GetName());
        if (it != g_table.end())
        {
            ApplyOverride(element, it->second);
        }
    }

    /// UIElement の今の値のうち、コードで決めた値と違う項目を集める
    UIElementOverride MakeOverride(UIElement& element)
    {
        UIElementOverride entry;
        if (element.IsLayoutEditable())
        {
            if (element.GetAnchor() != element.GetDefaultAnchor())
            {
                entry.anchor = element.GetAnchor();
            }
            if (!SameValue(element.GetOffsetX(), element.GetDefaultOffsetX()) ||
                !SameValue(element.GetOffsetY(), element.GetDefaultOffsetY()))
            {
                entry.offset = std::array<float, 2>{ element.GetOffsetX(), element.GetOffsetY() };
            }
            if (!SameValue(element.GetWidth(),  element.GetDefaultWidth()) ||
                !SameValue(element.GetHeight(), element.GetDefaultHeight()))
            {
                entry.size = std::array<float, 2>{ element.GetWidth(), element.GetHeight() };
            }
        }

        std::vector<UIColorSlot> slots;
        element.GetColorSlots(slots);
        for (size_t i = 0; i < slots.size(); ++i)
        {
            if (!SameColor(*slots[i].tint, element.GetDefaultTint(i)))
            {
                entry.colors[slots[i].label] = *slots[i].tint;
            }
        }

        if (UIText* label = dynamic_cast<UIText*>(&element))
        {
            if (label->IsTextEditable() && label->GetText() != label->GetDefaultText())
            {
                entry.text = label->GetText();
            }
            if (!SameValue(label->GetFontSize(), label->GetDefaultFontSize()))
            {
                entry.fontSize = label->GetFontSize();
            }
            if (label->GetAlign() != label->GetDefaultAlign())
            {
                entry.align = label->GetAlign();
            }
        }
        return entry;
    }
}

UIOverrides::Table& UIOverrides::GetTable()
{
    return g_table;
}

void UIOverrides::Attach(UICanvas& canvas)
{
    canvas.GetRoot().VisitTree([](UIElement& element)
    {
        element.CaptureDefaults();   // コードで決めた値を覚えてから
        ApplyFromTable(element);     // 表の値を入れる
        RememberUnsaved(element);
    });

    if (std::find(g_canvases.begin(), g_canvases.end(), &canvas) == g_canvases.end())
    {
        g_canvases.push_back(&canvas);
    }
}

void UIOverrides::Detach(UICanvas& canvas)
{
    g_canvases.erase(std::remove(g_canvases.begin(), g_canvases.end(), &canvas), g_canvases.end());
}

void UIOverrides::OnElementEdited(UIElement& source)
{
    const std::string& name = source.GetName();
    if (name.empty() || !source.HasDefaults())
    {
        return;   // 名前のない UIElement は保存の対象外なので、ほかへも写さない
    }

    // 表を今の値にする（コードの値のままなら消す）
    UIElementOverride entry = MakeOverride(source);
    if (entry.IsEmpty())
    {
        g_table.erase(name);
    }
    else
    {
        g_table[name] = std::move(entry);
    }

    // 同じ名前のほかの UIElement へ、同じ値を写す
    for (UICanvas* canvas : g_canvases)
    {
        canvas->GetRoot().VisitTree([&](UIElement& element)
        {
            if (&element != &source && element.GetName() == name && element.HasDefaults())
            {
                CopyEditableValues(source, element);
            }
        });
    }
}

void UIOverrides::CollectFromCanvases()
{
    // 名前ごとに、コードの値から変わっている UIElement を探す。
    //   同じ名前の UIElement が複数あるときは、1 つでも変わっていればその値を残す
    //   （後から見た UIElement がコードの値のままでも、消さないように）
    std::map<std::string, UIElementOverride> changed;
    std::set<std::string>                    seen;
    for (UICanvas* canvas : g_canvases)
    {
        canvas->GetRoot().VisitTree([&](UIElement& element)
        {
            if (element.GetName().empty() || !element.HasDefaults())
            {
                return;
            }
            RememberUnsaved(element);   // Attach の後に印を付けた場合のため
            seen.insert(element.GetName());
            if (changed.count(element.GetName()) != 0)
            {
                return;   // 同じ名前で、変わっている UIElement を見つけ済み
            }
            UIElementOverride entry = MakeOverride(element);
            if (!entry.IsEmpty())
            {
                changed[element.GetName()] = std::move(entry);
            }
        });
    }

    for (const std::string& name : seen)
    {
        if (const auto it = changed.find(name); it != changed.end())
        {
            g_table[name] = std::move(it->second);
        }
        else
        {
            g_table.erase(name);   // コードの値のままなら書かない
        }
    }
}

void UIOverrides::ReapplyToCanvases()
{
    for (UICanvas* canvas : g_canvases)
    {
        canvas->GetRoot().VisitTree([](UIElement& element)
        {
            element.ResetLayoutToDefault();
            element.ResetColorsToDefault();
            if (UIText* label = dynamic_cast<UIText*>(&element))
            {
                label->ResetTextToDefault();
            }
            ApplyFromTable(element);
        });
    }
}

bool UIOverrides::IsSavedToFile(const std::string& name)
{
    return g_unsavedNames.count(name) == 0;
}

const char* UIOverrides::AnchorToString(UIAnchor anchor)
{
    const int index = static_cast<int>(anchor);
    return (index >= 0 && index < kAnchorCount) ? kAnchorNames[index] : kAnchorNames[0];
}

bool UIOverrides::AnchorFromString(const std::string& text, UIAnchor& anchor)
{
    for (int i = 0; i < kAnchorCount; ++i)
    {
        if (text == kAnchorNames[i])
        {
            anchor = static_cast<UIAnchor>(i);
            return true;
        }
    }
    return false;
}

const char* const* UIOverrides::GetAnchorNames()
{
    return kAnchorNames;
}
