#include "UserSettings.h"
#include <cmath>
#include <iostream>
#include <map>
#include "JsonFile.h"
#include "AppPaths.h"
#include "WindowSizeConfig.h"
#include "CWindow.h"

namespace
{
    const std::filesystem::path kAppConfigPath = "assets/config/app_config.json";   // 同梱する設定（作業フォルダから）
    constexpr const char* kLocationKey    = "userSettingsLocation";
    constexpr const char* kWindowSizesKey = "windowSizes";
    constexpr const char* kRestoreKey     = "restoreOpenWindows";
    constexpr const char* kDisplayModeKey = "displayMode";
    constexpr const char* kTopmostName    = "Topmost";    // 全体モードの保存名：最前面モード
    constexpr const char* kWindowedName   = "Windowed";   // 全体モードの保存名：ウィンドウモード
    constexpr const char* kWindowsKey     = "windows";
    constexpr const char* kAppFolderName  = "DeskTopStar";     // AppData の下に作るフォルダ
    constexpr const char* kPortableFolder = "UserData";        // exe の横に作るフォルダ
    constexpr const char* kFileName       = "settings.json";

    UserSettingsLocation  g_location = UserSettingsLocation::Portable;
    std::filesystem::path g_path;
    std::string           g_lastMessage = "Not loaded yet.";

    /// 保存する値をまとめたもの（変わったかどうかの比較に使う）
    struct Snapshot
    {
        std::map<std::string, float>           percents;   // 種類名 → 大きさの %
        std::string                            displayMode;   // 全体モードの保存名（保存していなければ空）
        bool                                   restore = false;
        std::map<std::string, UserWindowState> windows;    // 登録名 → 前回の状態

        bool operator==(const Snapshot&) const = default;
    };

    std::string                            g_displayMode;                  // 全体モードの保存名（保存していなければ空）
    bool                                   g_restoreOpenWindows = false;   // 開いていたウィンドウを開き直すか
    std::map<std::string, UserWindowState> g_windowStates;                 // 登録名 → 前回の状態

    /// 最後に読み込んだ・保存した（とみなした）値
    Snapshot g_saved;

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

    /// 今の値
    Snapshot CurrentSnapshot()
    {
        Snapshot snapshot;
        snapshot.percents    = CurrentPercents();
        snapshot.displayMode = g_displayMode;
        snapshot.restore     = g_restoreOpenWindows;
        snapshot.windows  = g_windowStates;
        return snapshot;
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
    int windowCount = 0;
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

        // 全体モード（知らない値なら読まない）
        const auto mode = root.find(kDisplayModeKey);
        if (mode != root.end() && mode->is_string())
        {
            const std::string name = mode->get<std::string>();
            if (name == kTopmostName || name == kWindowedName)
            {
                g_displayMode = name;
            }
        }

        // 開いていたウィンドウを開き直すか
        const auto restore = root.find(kRestoreKey);
        if (restore != root.end() && restore->is_boolean())
        {
            g_restoreOpenWindows = restore->get<bool>();
        }

        // 登録したウィンドウの前回の状態（足りない項目は初期値のまま）
        const auto windows = root.find(kWindowsKey);
        if (windows != root.end() && windows->is_object())
        {
            for (const auto& [name, value] : windows->items())
            {
                if (!value.is_object())
                {
                    continue;
                }
                UserWindowState state;
                const auto x = value.find("x");
                const auto y = value.find("y");
                if (x != value.end() && y != value.end() && x->is_number_integer() && y->is_number_integer())
                {
                    state.hasPosition = true;
                    state.x = x->get<int>();
                    state.y = y->get<int>();
                }
                const auto open = value.find("open");
                if (open != value.end() && open->is_boolean())
                {
                    state.open = open->get<bool>();
                }
                const auto parent = value.find("parent");
                if (parent != value.end() && parent->is_string())
                {
                    state.parent = parent->get<std::string>();
                }
                g_windowStates[name] = state;
                ++windowCount;
            }
        }
    }

    SetMessage("Loaded " + std::to_string(count) + " window size(s), " + std::to_string(windowCount) + " window state(s).");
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

    const Snapshot snapshot = CurrentSnapshot();
    for (const auto& [name, percent] : snapshot.percents)
    {
        sizes[name] = RoundPercent(percent);
    }

    // 全体モード（切り替えたことがなければ書かない）
    if (!snapshot.displayMode.empty())
    {
        root[kDisplayModeKey] = snapshot.displayMode;
    }

    // 開いていたウィンドウを開き直すか・登録したウィンドウの前回の状態
    root[kRestoreKey] = snapshot.restore;
    nlohmann::json& windows = root[kWindowsKey];
    if (!windows.is_object())
    {
        windows = nlohmann::json::object();
    }
    for (const auto& [name, state] : snapshot.windows)
    {
        nlohmann::json entry = nlohmann::json::object();
        if (state.hasPosition)
        {
            entry["x"] = state.x;
            entry["y"] = state.y;
        }
        entry["open"]   = state.open;
        entry["parent"] = state.parent;
        windows[name] = entry;
    }

    std::string error;
    if (!JsonFile::Write(g_path, root, &error))
    {
        // 書き込めなくても、ほかの場所へは保存しない（値はメモリ上だけで持つ）
        SetMessage("Save failed: " + error + " (not saved)");
        return false;
    }

    g_saved = snapshot;
    SetMessage("Saved.");
    return true;
}

bool UserSettings::SaveIfChanged()
{
    if (CurrentSnapshot() == g_saved)
    {
        return true;
    }
    return Save();
}

void UserSettings::ResetChangeTracking()
{
    g_saved = CurrentSnapshot();
}

const std::string& UserSettings::GetLastMessage()
{
    return g_lastMessage;
}

DisplayMode UserSettings::GetDisplayMode(DisplayMode defaultMode)
{
    if (g_displayMode == kTopmostName)
    {
        return DisplayMode::Topmost;
    }
    if (g_displayMode == kWindowedName)
    {
        return DisplayMode::Windowed;
    }
    return defaultMode;
}

void UserSettings::SetDisplayMode(DisplayMode mode)
{
    g_displayMode = (mode == DisplayMode::Topmost) ? kTopmostName : kWindowedName;
}

bool UserSettings::GetRestoreOpenWindows()
{
    return g_restoreOpenWindows;
}

void UserSettings::SetRestoreOpenWindows(bool restore)
{
    g_restoreOpenWindows = restore;
}

const UserWindowState* UserSettings::GetWindowState(const std::string& name)
{
    const auto it = g_windowStates.find(name);
    return (it != g_windowStates.end()) ? &it->second : nullptr;
}

void UserSettings::SetWindowState(const std::string& name, const UserWindowState& state)
{
    g_windowStates[name] = state;
}

std::vector<std::string> UserSettings::GetWindowStateNames()
{
    std::vector<std::string> names;
    names.reserve(g_windowStates.size());
    for (const auto& [name, state] : g_windowStates)
    {
        names.push_back(name);
    }
    return names;
}
