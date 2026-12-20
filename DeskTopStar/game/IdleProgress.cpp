#include "IdleProgress.h"

#include <algorithm>
#include <vector>
#include "SaveData.h"
#include "../system/imgui/imgui.h"

namespace
{
    constexpr float kOfflineStep = 10.0f;   // 閉じていた間を区切る時間 [s]（途中で起きたことの時刻のずれは、これ以下）。

    std::vector<IIdleProgress*> g_items;               // 登録された要素（登録した順）
    bool                        g_readFromSave = false; // Register の中で、セーブから読んだか

    /// 全部の要素が、これ以上進めても変わらないか。
    bool AllFinished()
    {
        return std::all_of(g_items.begin(), g_items.end(), [](const IIdleProgress* p) { return p->IsFinished(); });
    }
}

void IdleProgressManager::Register(IIdleProgress& progress)
{
    if (std::find(g_items.begin(), g_items.end(), &progress) != g_items.end())
    {
        return;   // 登録済み
    }
    g_items.push_back(&progress);

    const std::string key = progress.GetSaveKey();
    if (key.empty())
    {
        return;   // セーブしない要素
    }

    // SaveData に登録する。読んだセーブにこのキーがあれば、登録したときに ReadSave が呼ばれる。
    IIdleProgress* target = &progress;   // 要素は全体で 1 つなので、ずっと有効
    g_readFromSave = false;
    SaveData::RegisterSection(key,
        [target](nlohmann::json& section) { target->WriteSave(section); },
        [target](const nlohmann::json& section)
        {
            target->ReadSave(section);
            g_readFromSave = true;
        });
    if (!g_readFromSave)
    {
        progress.StartNew();   // セーブに値がない（新しく始めるとき）
    }
}

void IdleProgressManager::Update(uint64_t deltaTime)
{
    // deltaTime は [us]。読み込みなどで 1 フレームが長くかかったときに飛ばないよう、0.1 秒までに抑える。
    const float seconds = (std::min)(static_cast<float>(deltaTime) / 1000000.0f, 0.1f);
    for (IIdleProgress* p : g_items)
    {
        p->Advance(seconds);
    }
}

void IdleProgressManager::AdvanceOffline(float seconds)
{
    if (seconds <= 0.0f)
    {
        return;
    }
    for (IIdleProgress* p : g_items)
    {
        p->BeginOffline(seconds);
    }

    // 10 秒ずつ区切って配る。全部の要素が終わったら（これ以上進めても変わらないので）打ち切る。
    float rest = seconds;
    while (rest > 0.0f && !AllFinished())
    {
        const float step = (std::min)(rest, kOfflineStep);
        rest -= step;
        for (IIdleProgress* p : g_items)
        {
            if (!p->IsFinished())
            {
                p->AdvanceOffline(step);
            }
        }
    }

    for (IIdleProgress* p : g_items)
    {
        p->EndOffline();
    }
}

void IdleProgressManager::DrawDebugUI()
{
    ImGui::SetNextWindowSize(ImVec2(320.0f, 160.0f), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Idle Progress"))
    {
        ImGui::Text("Items : %d", static_cast<int>(g_items.size()));
        for (const IIdleProgress* p : g_items)
        {
            const std::string key = p->GetSaveKey();
            ImGui::BulletText("%s  (save: %s)  %s", p->GetName(), key.empty() ? "-" : key.c_str(),
                              p->IsFinished() ? "finished" : "running");
        }
    }
    ImGui::End();
}
