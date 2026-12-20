#include "PlanetSaveData.h"

#include <algorithm>
#include <random>
#include <vector>
#include "Planet.h"
#include "PlanetMotion.h"
#include "PlanetSurface.h"
#include "SaveData.h"
#include "../system/imgui/imgui.h"

namespace
{
    constexpr const char* kKey = "planet";

    /// セーブから読んだ今の状態（PlanetSurface の地形を作った後で入れる）。
    struct LoadedState
    {
        bool                    valid = false;   // セーブに星の値があったか
        bool                    hasCurrent = false;
        PlanetGrowth            current;
        std::vector<PlanetTree> trees;
    };
    LoadedState g_loaded;

    /// 0〜1 に収めて読む（ファイルを手で書き換えたときなどのため）。
    float ReadRate(const nlohmann::json& json, const char* key, float fallback)
    {
        if (!json.contains(key) || !json[key].is_number())
        {
            return fallback;
        }
        return std::clamp(json[key].get<float>(), 0.0f, 1.0f);
    }

    /// 進み具合を読む（ない値は fallback のまま）。
    PlanetGrowth ReadGrowth(const nlohmann::json& json, const PlanetGrowth& fallback)
    {
        PlanetGrowth growth = fallback;
        growth.water = ReadRate(json, "water", fallback.water);
        growth.green = ReadRate(json, "green", fallback.green);
        growth.trees = ReadRate(json, "trees", fallback.trees);
        return growth;
    }

    nlohmann::json WriteGrowth(const PlanetGrowth& growth)
    {
        return { { "water", growth.water }, { "green", growth.green }, { "trees", growth.trees } };
    }

    /// 自分の星の値を section へ書く。
    void Write(nlohmann::json& section)
    {
        const PlanetSurface& surface = PlanetSurface::Get();
        section["seed"]    = Planet::GetSharedTerrain().seed;
        section["target"]  = WriteGrowth(Planet::GetSharedGrowth());
        section["current"] = WriteGrowth(surface.GetCurrentGrowth());

        nlohmann::json trees = nlohmann::json::array();
        for (const PlanetTree& tree : surface.GetTrees())
        {
            trees.push_back({ tree.vertex, tree.progress });
        }
        section["trees"]      = std::move(trees);
        section["spinAngle"]  = PlanetMotion::GetSpinAngle();
        section["orbitAngle"] = PlanetMotion::GetOrbitAngle();
    }

    /// section から自分の星の値を読む（ない値は今の値のまま）。今の状態は g_loaded に取っておく。
    void Read(const nlohmann::json& section)
    {
        if (section.contains("seed") && section["seed"].is_number_unsigned())
        {
            Planet::GetSharedTerrain().seed = section["seed"].get<uint32_t>();
        }
        PlanetGrowth& target = Planet::GetSharedGrowth();
        if (section.contains("target") && section["target"].is_object())
        {
            target = ReadGrowth(section["target"], target);
        }
        else if (section.contains("growth") && section["growth"].is_object())
        {
            target = ReadGrowth(section["growth"], target);   // 前の形のセーブ（目標だけを "growth" に入れていた）
        }
        if (section.contains("current") && section["current"].is_object())
        {
            g_loaded.current    = ReadGrowth(section["current"], target);
            g_loaded.hasCurrent = true;
        }
        if (section.contains("trees") && section["trees"].is_array())
        {
            for (const nlohmann::json& item : section["trees"])
            {
                if (item.is_array() && item.size() >= 2 && item[0].is_number_unsigned() && item[1].is_number())
                {
                    g_loaded.trees.push_back({ item[0].get<uint32_t>(), item[1].get<float>() });
                }
            }
        }
        if (section.contains("spinAngle") && section["spinAngle"].is_number())
        {
            PlanetMotion::SetSpinAngle(section["spinAngle"].get<float>());
        }
        if (section.contains("orbitAngle") && section["orbitAngle"].is_number())
        {
            PlanetMotion::SetOrbitAngle(section["orbitAngle"].get<float>());
        }
        g_loaded.valid = true;
    }
}

void PlanetSaveData::Register()
{
    // 読んだセーブに星の値があれば、登録したときに Read が呼ばれる。
    g_loaded = LoadedState{};
    SaveData::RegisterSection(kKey, Write, Read);

    // 閉じていた間は、自転・公転の角度と、今の進み具合・木の育ち具合を進める（SaveData::ApplyOfflineProgress から呼ばれる）。
    SaveData::RegisterOfflineAdvance([](float seconds)
    {
        PlanetMotion::Advance(seconds);
        PlanetSurface::Get().AdvanceOffline(seconds);
    });
    if (!g_loaded.valid)
    {
        StartNew();   // 新しく始めるとき
        return;
    }

    // 読んだシードで地形を作ってから、今の状態を入れる（木は今の地形の候補にある頂点だけ残る）。
    //   今の進み具合がセーブにないとき（前の形のセーブ）は、目標の値で始める。
    PlanetSurface& surface = PlanetSurface::Get();
    surface.Build(Planet::GetSharedTerrain(), false);
    surface.SetState(g_loaded.hasCurrent ? g_loaded.current : Planet::GetSharedGrowth(), g_loaded.trees);
    g_loaded = LoadedState{};
}

void PlanetSaveData::StartNew()
{
    std::random_device random;
    Planet::GetSharedTerrain().seed = static_cast<uint32_t>(random());
    Planet::GetSharedGrowth()       = PlanetGrowth{};
    PlanetMotion::ResetAngles();

    PlanetSurface& surface = PlanetSurface::Get();
    surface.Build(Planet::GetSharedTerrain(), false);   // 表示中の Planet は、次の Update で頂点バッファを作り直す
    surface.SetState(PlanetGrowth{}, {});
}

void PlanetSaveData::DrawDebugUI()
{
    // SaveData::DrawDebugUI と同じ名前のパネルに続けて描く（ImGui は同じ名前の Begin を 1 つのパネルにまとめる）。
    if (ImGui::Begin("Save Data"))
    {
        ImGui::SeparatorText("Planet");
        ImGui::Text("Seed : %u", Planet::GetSharedTerrain().seed);
        if (ImGui::Button("New planet (reset and save)"))
        {
            StartNew();
            SaveData::Save();
        }
    }
    ImGui::End();
}
