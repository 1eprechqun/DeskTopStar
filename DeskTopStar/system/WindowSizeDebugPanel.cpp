#include "WindowSizeDebugPanel.h"

#if USE_DEBUG_UI
#include <algorithm>
#include <cmath>
#include "CWindow.h"
#include "WindowSizeConfig.h"
#include "DeveloperSettings.h"
#include "UserSettings.h"
#include "AppPaths.h"
#include "WindowManager.h"
#include "DebugWindowSelector.h"
#include "imgui/imgui.h"

namespace
{
    /// 幅・高さの組の入力欄の状態。
    ///   入力している間は ImGui の欄の中だけで値を持ち、確定（Enter・欄から離れる）したときに設定へ反映する
    ///   （打っている途中の値で縦横比を計算したり、大きさを変えたりしないため）
    struct PairEdit
    {
        int  values[2] = { 0, 0 };
        bool active    = false;   ///< 欄を操作している最中か
    };

    PairEdit g_minEdit;
    PairEdit g_maxEdit;

    /// value × num / den を四捨五入する
    uint32_t ScaleRound(uint32_t value, uint32_t num, uint32_t den)
    {
        if (den == 0)
        {
            return value;
        }
        return static_cast<uint32_t>(std::lround(static_cast<double>(value) * num / den));
    }

    /// 幅・高さの組を編集する。確定したら true を返し、w・h に結果を入れる。
    ///   keepAspect が true なら、片方だけ変えたときに、元の縦横比を保つようにもう片方を合わせる
    bool EditPair(const char* label, PairEdit& edit, uint32_t& w, uint32_t& h, bool keepAspect)
    {
        if (!edit.active)
        {
            edit.values[0] = static_cast<int>(w);
            edit.values[1] = static_cast<int>(h);
        }

        ImGui::InputInt2(label, edit.values);
        edit.active = ImGui::IsItemActive();
        if (!ImGui::IsItemDeactivatedAfterEdit())
        {
            return false;
        }

        uint32_t newW = static_cast<uint32_t>((std::max)(edit.values[0], 0));
        uint32_t newH = static_cast<uint32_t>((std::max)(edit.values[1], 0));
        if (keepAspect && w > 0 && h > 0)
        {
            const bool widthChanged  = (newW != w);
            const bool heightChanged = (newH != h);
            if (widthChanged && !heightChanged)
            {
                newH = ScaleRound(newW, h, w);
            }
            else if (heightChanged && !widthChanged)
            {
                newW = ScaleRound(newH, w, h);
            }
        }
        w = newW;
        h = newH;
        return true;
    }

    /// 縦横比（横 / 縦）
    float Aspect(uint32_t w, uint32_t h)
    {
        return (h > 0) ? static_cast<float>(w) / static_cast<float>(h) : 0.0f;
    }
}

void WindowSizeDebugPanel::Draw(CWindow* window)
{
    ImGui::SetNextWindowPos(ImVec2(900.0f, 120.0f), ImGuiCond_FirstUseEver);
    ImGui::Begin("Window Size");

    // 対象のウィンドウを選ぶ（ウィンドウをクリックしても選ばれる）
    DebugWindowSelector::Draw();

    if (window == nullptr || !window->IsAlive())
    {
        ImGui::TextUnformatted("No target window.");
        ImGui::End();
        return;
    }

    const std::string& typeName = window->GetTypeName();
    ImGui::Text("Target : %s", typeName.empty() ? "(no type)" : typeName.c_str());
    if (!typeName.empty() && !WindowSizeConfig::IsSavedToFile(typeName))
    {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(1.0f, 0.7f, 0.3f, 1.0f), "(debug only: not saved to the file)");
    }
    ImGui::Text("Client : %u x %u", window->GetWidth(), window->GetHeight());

    const WindowSizeSpec* current = WindowSizeConfig::GetSpec(typeName);
    if (current == nullptr)
    {
        ImGui::TextUnformatted("This type is not registered.");
        ImGui::End();
        return;
    }

    // ---- 最小・最大サイズ（開発者用の設定）----
    ImGui::Separator();
    WindowSizeSpec spec = *current;
    bool specChanged = false;   // 設定を書き換えるか
    bool sizeChanged = false;   // ウィンドウの大きさを計算し直すか

    if (ImGui::Checkbox("Keep aspect", &spec.keepAspect))
    {
        specChanged = true;
    }
    if (EditPair("Min size", g_minEdit, spec.minWidth, spec.minHeight, spec.keepAspect))
    {
        specChanged = sizeChanged = true;
    }
    if (EditPair("Max size", g_maxEdit, spec.maxWidth, spec.maxHeight, spec.keepAspect))
    {
        specChanged = sizeChanged = true;
    }

    if (specChanged)
    {
        WindowSizeConfig::SetSpec(typeName, spec);   // 下限・最小と最大の関係は補正される
        if (sizeChanged)
        {
            WindowManager::ApplySizeToType(typeName);   // 同じ種類の全ウィンドウ
        }
    }

    // 縦横比（最小と最大でそろっていないと、大きさによって縦横比が変わる）
    if (const WindowSizeSpec* s = WindowSizeConfig::GetSpec(typeName))
    {
        const float minAspect = Aspect(s->minWidth, s->minHeight);
        const float maxAspect = Aspect(s->maxWidth, s->maxHeight);
        ImGui::Text("Aspect : min %.3f  max %.3f", minAspect, maxAspect);
        if (std::fabs(minAspect - maxAspect) > 0.001f)
        {
            ImGui::TextColored(ImVec4(1.0f, 0.7f, 0.3f, 1.0f), "Min and max aspect differ.");
        }
    }

    // ---- 大きさ（ユーザーが選ぶ値）----
    //   スライダーを離したときに大きさを変える（ドラッグ中は値だけ変わる）
    ImGui::Separator();
    float percent = WindowSizeConfig::GetPercent(typeName);
    ImGui::SliderFloat("Size %", &percent, 0.0f, 100.0f, "%.1f");
    if (ImGui::IsItemEdited())
    {
        WindowSizeConfig::SetPercent(typeName, percent);
    }
    if (ImGui::IsItemDeactivatedAfterEdit())
    {
        WindowManager::ApplySizeToType(typeName);   // 同じ種類の全ウィンドウ
        UserSettings::SaveIfChanged();   // ユーザー用の設定へ保存する
    }

    uint32_t w = 0, h = 0;
    WindowSizeConfig::CalcSize(typeName, w, h);
    ImGui::Text("Size from setting : %u x %u (100 %%)", w, h);
    uint32_t sw = 0, sh = 0;
    WindowSizeConfig::CalcSizeForWindow(*window, sw, sh);
    ImGui::Text("Size on this monitor : %u x %u (%.0f %%)", sw, sh, window->GetScale() * 100.0f);

    // ---- 開発者用の設定ファイル（最小・最大サイズ）----
    //   Save：今の範囲（全種類）をファイルへ書く。Revert：ファイルの値に戻す（ファイルにない種類は初期値）
    ImGui::Separator();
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
        WindowManager::ApplySize(*window);   // 表示中の IWindowContent が大きさを決める場合（本設定画面など）も考える
    }
    ImGui::TextUnformatted(DeveloperSettings::GetLastMessage().c_str());

    // ---- ユーザー用の設定ファイル（大きさの％）----
    ImGui::Separator();
    ImGui::Text("User settings : %s", UserSettings::GetLocationName());
    const std::string userPath = UserSettings::GetPath().empty()
        ? std::string("(none)") : AppPaths::ToUtf8(UserSettings::GetPath());
    ImGui::TextWrapped("File : %s", userPath.c_str());
    ImGui::TextUnformatted(UserSettings::GetLastMessage().c_str());

    ImGui::End();
}
#endif
