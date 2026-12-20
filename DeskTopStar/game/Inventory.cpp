#include "Inventory.h"

#include <algorithm>
#include "GameMaster.h"
#include "SaveData.h"
#include "../system/imgui/imgui.h"

namespace
{
    constexpr const char* kSaveKey = "inventory";

    /// 素材の表示名（マスターデータになければ id のまま）。
    std::string GetMaterialName(const std::string& materialId)
    {
        for (const MaterialDef& def : GameMaster::Get().materials)
        {
            if (def.id == materialId)
            {
                return def.name;
            }
        }
        return materialId;
    }
}

Inventory& Inventory::Get()
{
    static Inventory s_inventory;
    return s_inventory;
}

void Inventory::Register()
{
    SaveData::RegisterSection(kSaveKey,
        [this](nlohmann::json& section)
        {
            nlohmann::json items = nlohmann::json::object();
            for (const auto& [id, count] : m_Items)
            {
                items[id] = count;
            }
            section["items"] = std::move(items);
        },
        [this](const nlohmann::json& section)
        {
            m_Items.clear();
            if (section.contains("items") && section["items"].is_object())
            {
                for (const auto& [id, value] : section["items"].items())
                {
                    if (value.is_number_integer())
                    {
                        m_Items[id] = (std::max)(value.get<int>(), 0);
                    }
                }
            }
        });
}

void Inventory::Add(const std::string& materialId, int count)
{
    if (materialId.empty() || count <= 0)
    {
        return;
    }
    m_Items[materialId] += count;   // 入っていなければ 0 から（ここで拾った印が付く）
}

void Inventory::AddItems(const std::vector<ItemCount>& items)
{
    for (const ItemCount& item : items)
    {
        Add(item.id, item.count);
    }
    m_LastAdded = items;
}

int Inventory::GetCount(const std::string& materialId) const
{
    const auto it = m_Items.find(materialId);
    return (it != m_Items.end()) ? it->second : 0;
}

bool Inventory::IsDiscovered(const std::string& materialId) const
{
    return m_Items.find(materialId) != m_Items.end();
}

void Inventory::Clear()
{
    m_Items.clear();
    m_LastAdded.clear();
}

void Inventory::DrawDebugUI()
{
    ImGui::SetNextWindowSize(ImVec2(360.0f, 480.0f), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Inventory"))
    {
        if (ImGui::Button("Clear (reset and save)"))
        {
            Clear();
            SaveData::Save();
        }

        // 最後に受け取った素材（ロケットの抽選の結果を確かめる）。
        ImGui::SeparatorText("Last received");
        if (m_LastAdded.empty())
        {
            ImGui::TextDisabled("(none)");
        }
        for (const ItemCount& item : m_LastAdded)
        {
            ImGui::Text("%s  x%d", GetMaterialName(item.id).c_str(), item.count);
        }

        // Tier ごとの個数。拾ったことのない素材は暗く出す。
        ImGui::SeparatorText("Items");
        const GameMasterData& master = GameMaster::Get();
        for (int t = 0; t < kMaterialTierCount; ++t)
        {
            const MaterialTier tier = static_cast<MaterialTier>(t);
            if (!ImGui::TreeNodeEx(GameMaster::GetTierLabel(tier), ImGuiTreeNodeFlags_DefaultOpen))
            {
                continue;
            }
            if (ImGui::BeginTable("##Items", 2, ImGuiTableFlags_SizingStretchProp))
            {
                for (const MaterialDef& def : master.materials)
                {
                    if (def.tier != tier)
                    {
                        continue;
                    }
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    if (IsDiscovered(def.id))
                    {
                        ImGui::TextUnformatted(def.name.c_str());
                        ImGui::TableNextColumn();
                        ImGui::Text("x%d", GetCount(def.id));
                    }
                    else
                    {
                        ImGui::TextDisabled("%s", def.name.c_str());
                        ImGui::TableNextColumn();
                        ImGui::TextDisabled("---");
                    }
                }
                ImGui::EndTable();
            }
            ImGui::TreePop();
        }
    }
    ImGui::End();
}
