#include "UIOverrides.h"
#include <algorithm>
#include <cmath>
#include <vector>
#include "UICanvas.h"

namespace
{
    UIOverrides::Table     g_table;
    std::vector<UICanvas*> g_canvases;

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

    /// 部品へ調整を入れる（書かれている項目だけ）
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

    /// 部品の今の値のうち、コードで決めた値と違う項目を集める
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

void UIOverrides::CollectFromCanvases()
{
    for (UICanvas* canvas : g_canvases)
    {
        canvas->GetRoot().VisitTree([](UIElement& element)
        {
            if (element.GetName().empty() || !element.HasDefaults())
            {
                return;
            }
            UIElementOverride entry = MakeOverride(element);
            if (entry.IsEmpty())
            {
                g_table.erase(element.GetName());   // コードの値のままなら書かない
            }
            else
            {
                g_table[element.GetName()] = std::move(entry);
            }
        });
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
            ApplyFromTable(element);
        });
    }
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
