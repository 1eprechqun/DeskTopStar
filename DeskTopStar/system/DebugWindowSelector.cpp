#include "DebugWindowSelector.h"

#if USE_DEBUG_UI
#include <cstdio>
#include "CWindow.h"
#include "WindowManager.h"
#include "imgui/imgui.h"

namespace
{
    /// 一覧に出す名前（"[番号] 種類名 (main)"）
    void MakeLabel(char* buffer, std::size_t size, std::size_t index, const CWindow& window)
    {
        const std::string& typeName = window.GetTypeName();
        std::snprintf(buffer, size, "[%d] %s%s", static_cast<int>(index),
            typeName.empty() ? "(no type)" : typeName.c_str(), window.IsMain() ? " (main)" : "");
    }
}

void DebugWindowSelector::Draw()
{
    const CWindow* selected = WindowManager::GetSelectedWindow();

    // 選んでいるウィンドウの名前
    char current[96] = "(none)";
    for (std::size_t i = 0; i < WindowManager::GetWindowCount(); ++i)
    {
        if (const CWindow* window = WindowManager::GetWindowAt(i); window != nullptr && window == selected)
        {
            MakeLabel(current, sizeof(current), i, *window);
            break;
        }
    }

    // 一覧から選ぶ（ウィンドウをクリックしても選ばれる）
    if (ImGui::BeginCombo("Target", current))
    {
        for (std::size_t i = 0; i < WindowManager::GetWindowCount(); ++i)
        {
            CWindow* window = WindowManager::GetWindowAt(i);
            if (window == nullptr || !window->IsAlive())
            {
                continue;
            }
            char label[96];
            MakeLabel(label, sizeof(label), i, *window);
            if (ImGui::Selectable(label, window == selected))
            {
                WindowManager::SelectWindow(window);
            }
        }
        ImGui::EndCombo();
    }
    ImGui::TextDisabled("(click a window to select it)");
}
#endif
