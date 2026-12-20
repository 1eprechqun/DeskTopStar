#include "GameMaster.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <string_view>
#include "PlanetSurface.h"
#include "SaveData.h"
#include "../system/JsonFile.h"
#include "../system/imgui/imgui.h"

namespace
{
    const std::filesystem::path kPath = "assets/config/game_master.json";

    GameMasterData g_data;
    std::string    g_message;

    constexpr const char* kTierKeys[kMaterialTierCount]   = { "common", "uncommon", "rare", "superRare", "legend", "immortal" };
    constexpr const char* kTierLabels[kMaterialTierCount] = { "Common", "Uncommon", "Rare", "Super Rare", "Legend", "Immortal" };
    // 表示名の初期値に使う Tier の名前（UTF-8）。
    constexpr std::u8string_view kTierNamesJp[kMaterialTierCount] = {
        u8"コモン", u8"アンコモン", u8"レア", u8"スーパーレア", u8"レジェンド", u8"イモータル" };

    /// float を小数 4 桁に丸めて書く（0.05 が 0.05000000074505806 のように書かれるのを防ぐ）。
    double Round4(float value)
    {
        return std::round(static_cast<double>(value) * 10000.0) / 10000.0;
    }

    /// u8"…" の文字列を std::string（UTF-8）にする（JSON・ImGui は std::string / char で扱うため）。
    std::string ToString(std::u8string_view text)
    {
        return std::string(text.begin(), text.end());
    }

    /// コードの初期値（仮）。
    GameMasterData MakeDefault()
    {
        GameMasterData data;

        // ---- 素材：Tier ごとに素材 4 種類とギア 1 種類 ----
        for (int t = 0; t < kMaterialTierCount; ++t)
        {
            const MaterialTier tier = static_cast<MaterialTier>(t);
            const std::string  jp   = ToString(kTierNamesJp[t]);
            for (int i = 1; i <= 4; ++i)
            {
                data.materials.push_back({ std::string(kTierKeys[t]) + "_" + std::to_string(i),
                                           jp + ToString(u8"素材 ") + std::to_string(i), tier, false });
            }
            data.materials.push_back({ std::string(kTierKeys[t]) + "_gear", jp + ToString(u8"ギア"), tier, true });
        }

        // ---- 星系の星：距離 1〜6。近い星ほど低い Tier、遠い星ほど高い Tier が出る ----
        //   1：コモン／2：コモン・アンコモン／3：アンコモン・レア／4：レア・スーパーレア／
        //   5：スーパーレア・レジェンド／6：レジェンド・イモータル。2 つ出る星は、低い方 60・高い方 40。
        //   ギアの数は 1 番目が 0〜1、6 番目が 10〜15 になるように増やす。
        constexpr int kGearMin[6] = { 0, 2, 4, 6, 8, 10 };
        constexpr int kGearMax[6] = { 1, 4, 6, 9, 12, 15 };
        for (int s = 0; s < 6; ++s)
        {
            StarDef star;
            star.id                  = "star_" + std::to_string(s + 1);
            star.name                = ToString(u8"星 ") + std::to_string(s + 1);
            star.distance            = s + 1;
            star.dispatchMinutes     = 15.0f;
            star.requiredRocketLevel = s;
            star.tierWeights.fill(0.0f);
            if (s == 0)
            {
                star.tierWeights[0] = 100.0f;
            }
            else
            {
                star.tierWeights[s - 1] = 60.0f;
                star.tierWeights[s]     = 40.0f;
            }
            star.materialMin = 3;
            star.materialMax = 5;
            star.gearMin     = kGearMin[s];
            star.gearMax     = kGearMax[s];
            data.stars.push_back(star);
        }
        return data;
    }

    // ---- JSON の読み書き（ない値は初期値のまま）----
    template <typename T>
    void ReadValue(const nlohmann::json& json, const char* key, T& value)
    {
        const auto it = json.find(key);
        if (it != json.end() && !it->is_null())
        {
            try
            {
                value = it->get<T>();
            }
            catch (const nlohmann::json::exception&)
            {
                // 型が違うときは初期値のまま
            }
        }
    }

    MaterialTier ReadTier(const nlohmann::json& json, MaterialTier fallback)
    {
        const auto it = json.find("tier");
        if (it == json.end() || !it->is_string())
        {
            return fallback;
        }
        const std::string key = it->get<std::string>();
        for (int t = 0; t < kMaterialTierCount; ++t)
        {
            if (key == kTierKeys[t])
            {
                return static_cast<MaterialTier>(t);
            }
        }
        return fallback;
    }

    /// [最小, 最大] の形を読む。
    void ReadRange(const nlohmann::json& json, const char* key, int& minimum, int& maximum)
    {
        const auto it = json.find(key);
        if (it != json.end() && it->is_array() && it->size() == 2 && (*it)[0].is_number_integer() && (*it)[1].is_number_integer())
        {
            minimum = (*it)[0].get<int>();
            maximum = (std::max)(minimum, (*it)[1].get<int>());
        }
    }

    void FromJson(const nlohmann::json& root, GameMasterData& data)
    {
        if (const auto it = root.find("planet"); it != root.end() && it->is_object())
        {
            ReadValue(*it, "growthSpeed", data.planet.growthSpeed);
            ReadValue(*it, "treeGrowSeconds", data.planet.treeGrowSeconds);
            ReadValue(*it, "maxOfflineHours", data.planet.maxOfflineHours);
            ReadValue(*it, "autoSaveMinutes", data.planet.autoSaveMinutes);
        }
        if (const auto it = root.find("materials"); it != root.end() && it->is_array())
        {
            std::vector<MaterialDef> materials;
            for (const nlohmann::json& item : *it)
            {
                if (!item.is_object() || !item.contains("id"))
                {
                    continue;
                }
                MaterialDef def;
                ReadValue(item, "id", def.id);
                ReadValue(item, "name", def.name);
                def.tier = ReadTier(item, def.tier);
                ReadValue(item, "gear", def.gear);
                materials.push_back(def);
            }
            data.materials = std::move(materials);
        }
        if (const auto it = root.find("stars"); it != root.end() && it->is_array())
        {
            std::vector<StarDef> stars;
            for (const nlohmann::json& item : *it)
            {
                if (!item.is_object() || !item.contains("id"))
                {
                    continue;
                }
                StarDef def;
                ReadValue(item, "id", def.id);
                ReadValue(item, "name", def.name);
                ReadValue(item, "distance", def.distance);
                ReadValue(item, "dispatchMinutes", def.dispatchMinutes);
                ReadValue(item, "requiredRocketLevel", def.requiredRocketLevel);
                if (const auto w = item.find("tierWeights"); w != item.end() && w->is_object())
                {
                    for (int t = 0; t < kMaterialTierCount; ++t)
                    {
                        ReadValue(*w, kTierKeys[t], def.tierWeights[t]);
                    }
                }
                ReadRange(item, "materialCount", def.materialMin, def.materialMax);
                ReadRange(item, "gearCount", def.gearMin, def.gearMax);
                stars.push_back(def);
            }
            data.stars = std::move(stars);
        }
        if (const auto it = root.find("rockets"); it != root.end() && it->is_object())
        {
            ReadValue(*it, "max", data.rockets.maxRockets);
            ReadValue(*it, "start", data.rockets.startRockets);
        }
    }

    nlohmann::json ToJson(const GameMasterData& data)
    {
        nlohmann::json root = nlohmann::json::object();
        root["planet"] = {
            { "growthSpeed", Round4(data.planet.growthSpeed) },
            { "treeGrowSeconds", Round4(data.planet.treeGrowSeconds) },
            { "maxOfflineHours", Round4(data.planet.maxOfflineHours) },
            { "autoSaveMinutes", Round4(data.planet.autoSaveMinutes) },
        };

        nlohmann::json materials = nlohmann::json::array();
        for (const MaterialDef& def : data.materials)
        {
            materials.push_back({
                { "id", def.id }, { "name", def.name }, { "tier", GameMaster::GetTierKey(def.tier) }, { "gear", def.gear } });
        }
        root["materials"] = std::move(materials);

        nlohmann::json stars = nlohmann::json::array();
        for (const StarDef& def : data.stars)
        {
            nlohmann::json weights = nlohmann::json::object();
            for (int t = 0; t < kMaterialTierCount; ++t)
            {
                weights[kTierKeys[t]] = Round4(def.tierWeights[t]);
            }
            stars.push_back({
                { "id", def.id }, { "name", def.name }, { "distance", def.distance },
                { "dispatchMinutes", Round4(def.dispatchMinutes) }, { "requiredRocketLevel", def.requiredRocketLevel },
                { "tierWeights", weights },
                { "materialCount", nlohmann::json::array({ def.materialMin, def.materialMax }) },
                { "gearCount", nlohmann::json::array({ def.gearMin, def.gearMax }) } });
        }
        root["stars"] = std::move(stars);

        root["rockets"] = { { "max", data.rockets.maxRockets }, { "start", data.rockets.startRockets } };
        return root;
    }

    /// std::string を ImGui の入力欄で編集する（変えたら true）。
    bool InputString(const char* label, std::string& value)
    {
        char buffer[128] = {};
        const size_t length = (std::min)(value.size(), sizeof(buffer) - 1);
        std::memcpy(buffer, value.data(), length);
        if (ImGui::InputText(label, buffer, sizeof(buffer)))
        {
            value = buffer;
            return true;
        }
        return false;
    }
}

bool GameMaster::Load()
{
    g_data = MakeDefault();

    nlohmann::json root;
    std::string    error;
    if (!JsonFile::Read(kPath, root, &error) || !root.is_object())
    {
        g_message = "Load: " + (error.empty() ? std::string("not an object") : error) + " (using defaults)";
        ApplyToGame();
        return false;
    }
    FromJson(root, g_data);
    ApplyToGame();
    g_message = "Loaded " + kPath.generic_string();
    return true;
}

bool GameMaster::Save()
{
    std::string error;
    if (!JsonFile::Write(kPath, ToJson(g_data), &error))
    {
        g_message = "Save failed: " + error;
        return false;
    }
    g_message = "Saved " + kPath.generic_string();
    return true;
}

const GameMasterData& GameMaster::Get()
{
    return g_data;
}

void GameMaster::ApplyToGame()
{
    PlanetSurface& surface = PlanetSurface::Get();
    surface.EditGrowthSpeed()     = (std::max)(g_data.planet.growthSpeed, 0.0f);
    surface.EditTreeGrowSeconds() = (std::max)(g_data.planet.treeGrowSeconds, 0.0f);
    SaveData::SetMaxOfflineSeconds((std::max)(g_data.planet.maxOfflineHours, 0.0f) * 60.0f * 60.0f);
    SaveData::SetAutoSaveInterval((std::max)(g_data.planet.autoSaveMinutes, 1.0f) * 60.0f);   // 1 分より短くはしない
}

const char* GameMaster::GetTierKey(MaterialTier tier)
{
    const int index = std::clamp(static_cast<int>(tier), 0, kMaterialTierCount - 1);
    return kTierKeys[index];
}

const char* GameMaster::GetTierLabel(MaterialTier tier)
{
    const int index = std::clamp(static_cast<int>(tier), 0, kMaterialTierCount - 1);
    return kTierLabels[index];
}

std::string GameMaster::GetTierName(MaterialTier tier)
{
    const int index = std::clamp(static_cast<int>(tier), 0, kMaterialTierCount - 1);
    return ToString(kTierNamesJp[index]);
}

void GameMaster::DrawDebugUI()
{
    ImGui::SetNextWindowSize(ImVec2(420.0f, 520.0f), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Game Master"))
    {
        if (ImGui::Button("Save"))
        {
            Save();
        }
        ImGui::SameLine();
        if (ImGui::Button("Revert"))
        {
            Load();
        }
        ImGui::SameLine();
        ImGui::TextDisabled("%s", g_message.c_str());

        if (ImGui::BeginTabBar("GameMasterTabs"))
        {
            // ---- 自分の星（変えたらすぐゲームへ入れる）----
            if (ImGui::BeginTabItem("Planet"))
            {
                PlanetMaster& p = g_data.planet;
                bool changed = false;
                changed |= ImGui::DragFloat("Growth speed (/s)", &p.growthSpeed, 0.001f, 0.0f, 1.0f, "%.3f");
                changed |= ImGui::DragFloat("Tree grow (s)", &p.treeGrowSeconds, 0.5f, 0.0f, 3600.0f, "%.1f");
                changed |= ImGui::DragFloat("Max offline (h)", &p.maxOfflineHours, 0.1f, 0.0f, 72.0f, "%.1f");
                changed |= ImGui::DragFloat("Auto save (min)", &p.autoSaveMinutes, 0.5f, 1.0f, 120.0f, "%.1f");
                if (changed)
                {
                    ApplyToGame();
                }
                ImGui::EndTabItem();
            }

            // ---- 素材（表示名だけ変えられる。番号・Tier・ギアかどうかは表示だけ）----
            if (ImGui::BeginTabItem("Materials"))
            {
                for (size_t i = 0; i < g_data.materials.size(); ++i)
                {
                    MaterialDef& def = g_data.materials[i];
                    ImGui::PushID(static_cast<int>(i));
                    ImGui::Text("%-10s %-16s", GetTierLabel(def.tier), def.id.c_str());
                    ImGui::SameLine();
                    ImGui::SetNextItemWidth(160.0f);
                    InputString("##name", def.name);
                    if (def.gear)
                    {
                        ImGui::SameLine();
                        ImGui::TextDisabled("gear");
                    }
                    ImGui::PopID();
                }
                ImGui::EndTabItem();
            }

            // ---- 星系の星 ----
            if (ImGui::BeginTabItem("Stars"))
            {
                for (size_t i = 0; i < g_data.stars.size(); ++i)
                {
                    StarDef& def = g_data.stars[i];
                    ImGui::PushID(static_cast<int>(i));
                    if (ImGui::CollapsingHeader(def.id.c_str()))
                    {
                        InputString("Name", def.name);
                        ImGui::DragInt("Distance", &def.distance, 0.1f, 1, 100);
                        ImGui::DragFloat("Dispatch (min)", &def.dispatchMinutes, 0.5f, 0.1f, 1440.0f, "%.1f");
                        ImGui::DragInt("Required rocket level", &def.requiredRocketLevel, 0.1f, 0, 100);
                        ImGui::DragIntRange2("Materials", &def.materialMin, &def.materialMax, 0.1f, 0, 100);
                        ImGui::DragIntRange2("Gears", &def.gearMin, &def.gearMax, 0.1f, 0, 100);
                        ImGui::SeparatorText("Tier weights");
                        for (int t = 0; t < kMaterialTierCount; ++t)
                        {
                            ImGui::DragFloat(kTierLabels[t], &def.tierWeights[t], 0.5f, 0.0f, 1000.0f, "%.1f");
                        }
                    }
                    ImGui::PopID();
                }
                ImGui::EndTabItem();
            }

            // ---- ロケット ----
            if (ImGui::BeginTabItem("Rockets"))
            {
                ImGui::DragInt("Max rockets", &g_data.rockets.maxRockets, 0.1f, 1, 10);
                ImGui::DragInt("Start rockets", &g_data.rockets.startRockets, 0.1f, 1, g_data.rockets.maxRockets);
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
    }
    ImGui::End();
}
