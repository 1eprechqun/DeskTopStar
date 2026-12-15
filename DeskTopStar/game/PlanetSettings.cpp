#ifndef NOMINMAX
#define NOMINMAX   // Windows.h の min / max マクロを作らない（json.hpp と同じファイルで使うため）
#endif
#include "PlanetSettings.h"

#include <filesystem>
#include <vector>
#include "Curve.h"
#include "Planet.h"
#include "../system/JsonFile.h"

namespace
{
    const std::filesystem::path kPath = "assets/config/planet_settings.json";
    constexpr const char* kTreeCurveKey = "treeDensityCurve";

    std::string g_message;
}

bool PlanetSettings::Load()
{
    nlohmann::json root;
    std::string    error;
    if (!JsonFile::Read(kPath, root, &error) || !root.is_object())
    {
        g_message = "Load: " + (error.empty() ? std::string("not an object") : error) + " (using defaults)";
        return false;
    }

    const auto it = root.find(kTreeCurveKey);
    if (it != root.end() && it->is_array())
    {
        std::vector<CurvePoint> points;
        for (const nlohmann::json& item : *it)
        {
            // [x, y] の形の要素だけ使う（ほかの形は読み飛ばす）。
            if (item.is_array() && item.size() == 2 && item[0].is_number() && item[1].is_number())
            {
                points.push_back(CurvePoint{ item[0].get<float>(), item[1].get<float>() });
            }
        }
        if (points.size() >= 2)
        {
            Planet::GetSharedTreeCurve().SetPoints(points);
            Planet::NotifyTreeCurveChanged();
        }
    }
    g_message = "Loaded " + kPath.generic_string();
    return true;
}

bool PlanetSettings::Save()
{
    // ほかの項目を足したときに消さないよう、今のファイルを読んでから書き換える。
    nlohmann::json root;
    if (!JsonFile::Read(kPath, root) || !root.is_object())
    {
        root = nlohmann::json::object();
    }

    nlohmann::json points = nlohmann::json::array();
    for (const CurvePoint& p : Planet::GetSharedTreeCurve().GetPoints())
    {
        points.push_back(nlohmann::json::array({ p.x, p.y }));
    }
    root[kTreeCurveKey] = points;

    std::string error;
    if (!JsonFile::Write(kPath, root, &error))
    {
        g_message = "Save failed: " + error;
        return false;
    }
    g_message = "Saved " + kPath.generic_string();
    return true;
}

const std::string& PlanetSettings::GetStatusMessage()
{
    return g_message;
}
