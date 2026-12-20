#include "SaveData.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <system_error>
#include <utility>
#include <vector>
#include "../system/JsonFile.h"
#include "../system/UserSettings.h"
#include "../system/AppPaths.h"
#include "../system/imgui/imgui.h"

namespace
{
    constexpr int         kVersion          = 1;
    constexpr const char* kFileName         = "save.json";
    constexpr const char* kBrokenFileName   = "save.broken.json";   // 読めなかったセーブのコピー
    constexpr float       kDefaultAutoSaveSeconds  = 15.0f * 60.0f;        // 自動保存の間隔の初期値（GameMaster から入れる）
    constexpr float       kDefaultMaxOfflineSeconds = 8.0f * 60.0f * 60.0f; // 閉じていた間の上限の初期値（GameMaster から入れる）

    /// 登録された項目 1 つ。
    struct Section
    {
        std::string         key;
        SaveData::WriteFunc write;
        SaveData::ReadFunc  read;
    };

    std::vector<Section> g_sections;
    std::vector<SaveData::AdvanceFunc> g_offlineAdvances;   // 閉じていた間の時間ぶん進める関数
    float                g_appliedOfflineSeconds = 0.0f;    // 起動時に進めた時間（Debug の表示用）
    nlohmann::json       g_loaded;                   // 起動時に読んだ中身（登録されたときに読む関数へ渡す）
    int64_t              g_loadedSavedAt   = 0;
    bool                 g_needInitialSave = false;  // セーブがなかった・読めなかった
    float                g_autoSaveSeconds   = kDefaultAutoSaveSeconds;
    float                g_maxOfflineSeconds = kDefaultMaxOfflineSeconds;

    /// 今から seconds 秒後の時刻。
    std::chrono::steady_clock::time_point After(float seconds)
    {
        return std::chrono::steady_clock::now() +
               std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<float>(seconds));
    }

    std::chrono::steady_clock::time_point g_nextAutoSave = After(kDefaultAutoSaveSeconds);
    std::string          g_lastMessage     = "Not loaded.";

    /// save.json のパス（settings.json と同じフォルダ。保存先が決められなかったときは空）。
    std::filesystem::path GetPath()
    {
        const std::filesystem::path& settings = UserSettings::GetPath();
        return settings.empty() ? std::filesystem::path() : settings.parent_path() / kFileName;
    }
}

bool SaveData::Load()
{
    g_loaded        = nlohmann::json();
    g_loadedSavedAt = 0;

    const std::filesystem::path path = GetPath();
    if (path.empty())
    {
        g_lastMessage = "No save location.";
        return false;   // 保存先がないときは初期の値で始める（保存もしない）
    }

    std::error_code ec;
    if (!std::filesystem::exists(path, ec))
    {
        g_needInitialSave = true;
        g_lastMessage     = "No save file. Starting new.";
        return false;
    }

    std::string    error;
    nlohmann::json json;
    if (!JsonFile::Read(path, json, &error) || !json.is_object())
    {
        // 上書きする前に、読めなかったファイルをコピーしておく（後から直せるように。元のファイルは消さない）。
        std::filesystem::copy_file(path, path.parent_path() / kBrokenFileName,
                                   std::filesystem::copy_options::overwrite_existing, ec);
        g_needInitialSave = true;
        g_lastMessage     = "Save file is broken. Copied to " + std::string(kBrokenFileName) + ". " + error;
        return false;
    }

    g_loaded = std::move(json);
    if (g_loaded.contains("savedAt") && g_loaded["savedAt"].is_number_integer())
    {
        g_loadedSavedAt = g_loaded["savedAt"].get<int64_t>();
    }
    g_lastMessage = "Loaded.";
    return true;
}

void SaveData::RegisterSection(const std::string& key, WriteFunc write, ReadFunc read)
{
    if (read && g_loaded.is_object() && g_loaded.contains(key) && g_loaded[key].is_object())
    {
        read(g_loaded[key]);   // 読んだ中身があれば、すぐに反映する
    }
    g_sections.push_back({ key, std::move(write), std::move(read) });
}

void SaveData::SaveInitialIfNeeded()
{
    if (g_needInitialSave)
    {
        g_needInitialSave = false;
        Save();
    }
}

bool SaveData::Save()
{
    // 次の自動保存は、成功しても失敗しても自動保存の間隔の後（失敗したときに毎フレーム書こうとしないため）。
    g_nextAutoSave = After(g_autoSaveSeconds);

    const std::filesystem::path path = GetPath();
    if (path.empty())
    {
        g_lastMessage = "No save location.";
        return false;
    }

    nlohmann::json json = nlohmann::json::object();
    json["version"] = kVersion;
    json["savedAt"] = GetNow();
    for (const Section& section : g_sections)
    {
        nlohmann::json value = nlohmann::json::object();
        if (section.write)
        {
            section.write(value);
        }
        json[section.key] = std::move(value);
    }

    std::string error;
    const bool ok = JsonFile::Write(path, json, &error);
    g_lastMessage = ok ? "Saved." : ("Save failed: " + error);
    return ok;
}

void SaveData::Update()
{
    if (std::chrono::steady_clock::now() >= g_nextAutoSave)
    {
        Save();
    }
}

void SaveData::SetMaxOfflineSeconds(float seconds)
{
    g_maxOfflineSeconds = (std::max)(seconds, 0.0f);
}

float SaveData::GetMaxOfflineSeconds()
{
    return g_maxOfflineSeconds;
}

void SaveData::SetAutoSaveInterval(float seconds)
{
    const float next = (std::max)(seconds, 1.0f);
    if (next != g_autoSaveSeconds)
    {
        g_autoSaveSeconds = next;
        g_nextAutoSave    = After(g_autoSaveSeconds);
    }
}

void SaveData::RegisterOfflineAdvance(AdvanceFunc advance)
{
    if (advance)
    {
        g_offlineAdvances.push_back(std::move(advance));
    }
}

void SaveData::ApplyOfflineProgress()
{
    g_appliedOfflineSeconds = 0.0f;
    if (g_loadedSavedAt <= 0)
    {
        return;   // セーブがなかった・読めなかった（新しく始めるとき）
    }
    // 前回保存した時刻から今まで。PC の時計が戻っていてマイナスのときは進めない。上限は GetMaxOfflineSeconds。
    const int64_t elapsed = GetNow() - g_loadedSavedAt;
    if (elapsed <= 0)
    {
        return;
    }
    const float seconds = (std::min)(static_cast<float>(elapsed), g_maxOfflineSeconds);
    AdvanceOffline(seconds);
    g_appliedOfflineSeconds = seconds;
}

void SaveData::AdvanceOffline(float seconds)
{
    for (const AdvanceFunc& advance : g_offlineAdvances)
    {
        advance(seconds);
    }
}

float SaveData::GetAppliedOfflineSeconds()
{
    return g_appliedOfflineSeconds;
}

int64_t SaveData::GetLoadedSavedAt()
{
    return g_loadedSavedAt;
}

int64_t SaveData::GetNow()
{
    return std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
}

void SaveData::DrawDebugUI()
{
    ImGui::SetNextWindowSize(ImVec2(360.0f, 160.0f), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Save Data"))
    {
        ImGui::TextWrapped("Path : %s", AppPaths::ToUtf8(GetPath()).c_str());
        ImGui::Text("Sections : %d", static_cast<int>(g_sections.size()));
        ImGui::Text("Loaded savedAt : %lld", static_cast<long long>(g_loadedSavedAt));
        ImGui::Text("Offline at startup : %.0f s (max %.0f s)", g_appliedOfflineSeconds, g_maxOfflineSeconds);

        const auto left = std::chrono::duration_cast<std::chrono::seconds>(
            g_nextAutoSave - std::chrono::steady_clock::now()).count();
        ImGui::Text("Next auto save : %lld s", static_cast<long long>((left > 0) ? left : 0));

        if (ImGui::Button("Save now"))
        {
            Save();
        }

        // 閉じていた間の進みを確かめる（登録した関数で、その時間ぶん進める）。
        ImGui::SameLine();
        if (ImGui::Button("+1 hour"))
        {
            AdvanceOffline(60.0f * 60.0f);
        }
        ImGui::SameLine();
        if (ImGui::Button("+8 hours"))
        {
            AdvanceOffline(8.0f * 60.0f * 60.0f);
        }
        ImGui::TextWrapped("%s", g_lastMessage.c_str());
    }
    ImGui::End();
}
