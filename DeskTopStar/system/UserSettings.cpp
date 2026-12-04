#include "UserSettings.h"
#include <cmath>
#include <iostream>
#include <map>
#include "JsonFile.h"
#include "AppPaths.h"
#include "WindowSizeConfig.h"

namespace
{
    const std::filesystem::path kAppConfigPath = "assets/config/app_config.json";   // 同梱する設定（作業フォルダから）
    constexpr const char* kLocationKey    = "userSettingsLocation";
    constexpr const char* kWindowSizesKey = "windowSizes";
    constexpr const char* kAppFolderName  = "DeskTopStar";     // AppData の下に作るフォルダ
    constexpr const char* kPortableFolder = "UserData";        // exe の横に作るフォルダ
    constexpr const char* kFileName       = "settings.json";

    UserSettingsLocation  g_location = UserSettingsLocation::Portable;
    std::filesystem::path g_path;
    std::string           g_lastMessage = "Not loaded yet.";

    /// 最後に読み込んだ・保存した（とみなした）値。変わったかどうかの比較に使う
    std::map<std::string, float> g_savedPercents;

    void SetMessage(const std::string& message)
    {
        g_lastMessage = message;
        std::cerr << "[UserSettings] " << message << std::endl;
    }

    /// 今の大きさ（種類名 → %）
    std::map<std::string, float> CurrentPercents()
    {
        std::map<std::string, float> percents;
        for (const std::string& name : WindowSizeConfig::GetTypeNames())
        {
            percents[name] = WindowSizeConfig::GetPercent(name);
        }
        return percents;
    }

    /// 保存する値（小数第 1 位まで）
    double RoundPercent(float percent)
    {
        return std::round(static_cast<double>(percent) * 10.0) / 10.0;
    }
}

void UserSettings::Initialize()
{
    // 保存先の設定を読む（なければ・読めなければ Portable）
    g_location = UserSettingsLocation::Portable;
    std::string note;

    nlohmann::json config;
    if (JsonFile::Read(kAppConfigPath, config) && config.is_object())
    {
        const auto it = config.find(kLocationKey);
        if (it != config.end() && it->is_string())
        {
            const std::string value = it->get<std::string>();
            if (value == "AppData")
            {
                g_location = UserSettingsLocation::AppData;
            }
            else if (value != "Portable")
            {
                note = " (unknown value, using Portable)";
            }
        }
        else
        {
            note = " (no setting, using Portable)";
        }
    }
    else
    {
        note = " (no app_config, using Portable)";
    }

    // 保存先のフォルダ
    std::filesystem::path folder;
    if (g_location == UserSettingsLocation::AppData)
    {
        const std::filesystem::path base = AppPaths::GetLocalAppDataDirectory();
        if (!base.empty())
        {
            folder = base / kAppFolderName;
        }
    }
    else
    {
        const std::filesystem::path base = AppPaths::GetExeDirectory();
        if (!base.empty())
        {
            folder = base / kPortableFolder;
        }
    }

    // フォルダが分からなければ、どこにも保存しない（作業フォルダなどへ逃がさない）
    g_path = folder.empty() ? std::filesystem::path() : folder / kFileName;
    SetMessage(std::string("Location: ") + GetLocationName() + note +
               (g_path.empty() ? " / folder not found (not saved)" : ""));
}

UserSettingsLocation UserSettings::GetLocation()
{
    return g_location;
}

const char* UserSettings::GetLocationName()
{
    return (g_location == UserSettingsLocation::AppData) ? "AppData" : "Portable";
}

const std::filesystem::path& UserSettings::GetPath()
{
    return g_path;
}

bool UserSettings::Load()
{
    if (g_path.empty())
    {
        SetMessage("Load: no location (using defaults)");
        return false;
    }

    nlohmann::json root;
    std::string error;
    if (!JsonFile::Read(g_path, root, &error))
    {
        SetMessage("Load: " + error + " (using defaults)");
        return false;
    }

    int count = 0;
    if (root.is_object())
    {
        const auto sizes = root.find(kWindowSizesKey);
        if (sizes != root.end() && sizes->is_object())
        {
            for (const auto& [name, value] : sizes->items())
            {
                if (value.is_number())
                {
                    WindowSizeConfig::LoadPercent(name, static_cast<float>(value.get<double>()));
                    ++count;
                }
            }
        }
    }

    SetMessage("Loaded " + std::to_string(count) + " window size(s).");
    return true;
}

bool UserSettings::Save()
{
    if (g_path.empty())
    {
        SetMessage("Save: no location (not saved)");
        return false;
    }

    // ファイルにあるほかの値（今回使っていない種類など）は残したまま書き換える
    nlohmann::json root;
    if (!JsonFile::Read(g_path, root) || !root.is_object())
    {
        root = nlohmann::json::object();
    }
    nlohmann::json& sizes = root[kWindowSizesKey];
    if (!sizes.is_object())
    {
        sizes = nlohmann::json::object();
    }

    const std::map<std::string, float> percents = CurrentPercents();
    for (const auto& [name, percent] : percents)
    {
        sizes[name] = RoundPercent(percent);
    }

    std::string error;
    if (!JsonFile::Write(g_path, root, &error))
    {
        // 書き込めなくても、ほかの場所へは保存しない（値はメモリ上だけで持つ）
        SetMessage("Save failed: " + error + " (not saved)");
        return false;
    }

    g_savedPercents = percents;
    SetMessage("Saved.");
    return true;
}

bool UserSettings::SaveIfChanged()
{
    if (CurrentPercents() == g_savedPercents)
    {
        return true;
    }
    return Save();
}

void UserSettings::ResetChangeTracking()
{
    g_savedPercents = CurrentPercents();
}

const std::string& UserSettings::GetLastMessage()
{
    return g_lastMessage;
}
