#include "WindowSizeConfig.h"
#include <algorithm>
#include <cmath>
#include <map>
#include "CWindow.h"

namespace
{
    /// 種類ごとの設定
    struct TypeEntry
    {
        WindowSizeSpec spec;                  ///< 今の範囲
        WindowSizeSpec defaultSpec;           ///< コードの初期値（Revert で使う）
        float          percent    = 0.0f;     ///< 大きさ（0〜100%）
        bool           hasSpec    = false;    ///< 範囲が入っているか（ファイルまたは初期値）
        bool           hasPercent = false;    ///< 大きさが入っているか
        bool           registered = false;    ///< コードの初期値が登録されたか
        bool           savedToFile = true;    ///< 開発者用の設定ファイルへ保存するか
    };

    std::map<std::string, TypeEntry> g_types;

    /// 範囲を持っている種類だけを返す
    TypeEntry* FindEntry(const std::string& typeName)
    {
        const auto it = g_types.find(typeName);
        return (it != g_types.end() && it->second.hasSpec) ? &it->second : nullptr;
    }

    /// 最小 +（最大 − 最小）× 割合 を整数に丸める
    uint32_t Lerp(uint32_t minValue, uint32_t maxValue, float t)
    {
        const double value = static_cast<double>(minValue) +
                             (static_cast<double>(maxValue) - static_cast<double>(minValue)) * t;
        return static_cast<uint32_t>(std::lround(value));
    }
}

WindowSizeSpec WindowSizeConfig::Sanitize(const WindowSizeSpec& spec)
{
    WindowSizeSpec result = spec;
    result.minWidth  = (std::max)(result.minWidth,  kMinimumSize);
    result.minHeight = (std::max)(result.minHeight, kMinimumSize);
    result.maxWidth  = (std::max)(result.maxWidth,  result.minWidth);
    result.maxHeight = (std::max)(result.maxHeight, result.minHeight);
    return result;
}

void WindowSizeConfig::RegisterType(const std::string& typeName, const WindowSizeSpec& spec, float defaultPercent)
{
    TypeEntry& entry = g_types[typeName];
    entry.defaultSpec = Sanitize(spec);
    entry.registered  = true;

    // ファイルから読んだ値があれば、そちらを残す
    if (!entry.hasSpec)
    {
        entry.spec    = entry.defaultSpec;
        entry.hasSpec = true;
    }
    if (!entry.hasPercent)
    {
        entry.percent    = std::clamp(defaultPercent, 0.0f, 100.0f);
        entry.hasPercent = true;
    }
}

void WindowSizeConfig::LoadSpec(const std::string& typeName, const WindowSizeSpec& spec)
{
    TypeEntry& entry = g_types[typeName];
    entry.spec    = Sanitize(spec);
    entry.hasSpec = true;
}

void WindowSizeConfig::LoadPercent(const std::string& typeName, float percent)
{
    TypeEntry& entry = g_types[typeName];
    entry.percent    = std::clamp(percent, 0.0f, 100.0f);
    entry.hasPercent = true;
}

void WindowSizeConfig::ResetSpecToDefault(const std::string& typeName)
{
    const auto it = g_types.find(typeName);
    if (it != g_types.end() && it->second.registered)
    {
        it->second.spec    = it->second.defaultSpec;
        it->second.hasSpec = true;
    }
}

void WindowSizeConfig::SetSavedToFile(const std::string& typeName, bool saved)
{
    g_types[typeName].savedToFile = saved;
}

bool WindowSizeConfig::IsSavedToFile(const std::string& typeName)
{
    const auto it = g_types.find(typeName);
    return (it == g_types.end()) || it->second.savedToFile;
}

bool WindowSizeConfig::HasType(const std::string& typeName)
{
    return FindEntry(typeName) != nullptr;
}

std::vector<std::string> WindowSizeConfig::GetTypeNames()
{
    std::vector<std::string> names;
    for (const auto& [name, entry] : g_types)
    {
        if (entry.hasSpec)
        {
            names.push_back(name);
        }
    }
    return names;
}

const WindowSizeSpec* WindowSizeConfig::GetSpec(const std::string& typeName)
{
    const TypeEntry* entry = FindEntry(typeName);
    return (entry != nullptr) ? &entry->spec : nullptr;
}

void WindowSizeConfig::SetSpec(const std::string& typeName, const WindowSizeSpec& spec)
{
    if (TypeEntry* entry = FindEntry(typeName))
    {
        entry->spec = Sanitize(spec);
    }
}

float WindowSizeConfig::GetPercent(const std::string& typeName)
{
    const TypeEntry* entry = FindEntry(typeName);
    return (entry != nullptr) ? entry->percent : 0.0f;
}

void WindowSizeConfig::SetPercent(const std::string& typeName, float percent)
{
    if (TypeEntry* entry = FindEntry(typeName))
    {
        entry->percent    = std::clamp(percent, 0.0f, 100.0f);
        entry->hasPercent = true;
    }
}

void WindowSizeConfig::CalcSize(const WindowSizeSpec& spec, float percent, uint32_t& width, uint32_t& height)
{
    const WindowSizeSpec s = Sanitize(spec);
    const float t = std::clamp(percent, 0.0f, 100.0f) / 100.0f;
    width  = Lerp(s.minWidth,  s.maxWidth,  t);
    height = Lerp(s.minHeight, s.maxHeight, t);
}

bool WindowSizeConfig::CalcSize(const std::string& typeName, uint32_t& width, uint32_t& height)
{
    const TypeEntry* entry = FindEntry(typeName);
    if (entry == nullptr)
    {
        return false;
    }
    CalcSize(entry->spec, entry->percent, width, height);
    return true;
}

bool WindowSizeConfig::ApplyTo(CWindow& window)
{
    uint32_t width = 0, height = 0;
    if (!window.IsAlive() || !CalcSize(window.GetTypeName(), width, height))
    {
        return false;
    }

    // 同じ大きさなら何もしない
    if (window.GetWidth() == width && window.GetHeight() == height)
    {
        return true;
    }
    return window.ResizeClient(width, height, ResizeAnchor::TopCenter);
}
