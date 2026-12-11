#include "WindowSizeConfig.h"
#include <algorithm>
#include <cmath>
#include <map>
#include "CWindow.h"           // Windows.h も読む（ShellScalingApi.h より先に必要）
#include <ShellScalingApi.h>   // GetDpiForMonitor

#pragma comment(lib, "Shcore.lib")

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

    /// モニターの作業領域の大きさ（取れなければプライマリモニターの作業領域）
    void GetWorkAreaSize(HMONITOR monitor, uint32_t& width, uint32_t& height)
    {
        RECT work{};
        MONITORINFO info{};
        info.cbSize = sizeof(info);
        if (monitor == nullptr || !GetMonitorInfo(monitor, &info))
        {
            SystemParametersInfo(SPI_GETWORKAREA, 0, &info.rcWork, 0);
        }
        work   = info.rcWork;
        width  = static_cast<uint32_t>((std::max)(0L, work.right - work.left));
        height = static_cast<uint32_t>((std::max)(0L, work.bottom - work.top));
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

void WindowSizeConfig::ScaleSize(float scale, uint32_t maxWidth, uint32_t maxHeight, uint32_t& width, uint32_t& height)
{
    if (scale <= 0.0f)
    {
        scale = 1.0f;
    }
    double w = static_cast<double>(width)  * scale;
    double h = static_cast<double>(height) * scale;

    // 作業領域より大きくなるときは、縦横比を保って収める
    double fit = 1.0;
    if (maxWidth > 0 && w > static_cast<double>(maxWidth))
    {
        fit = (std::min)(fit, static_cast<double>(maxWidth) / w);
    }
    if (maxHeight > 0 && h > static_cast<double>(maxHeight))
    {
        fit = (std::min)(fit, static_cast<double>(maxHeight) / h);
    }
    w *= fit;
    h *= fit;

    width  = static_cast<uint32_t>((std::max)(1L, std::lround(w)));
    height = static_cast<uint32_t>((std::max)(1L, std::lround(h)));
    // 丸めで 1 ピクセルはみ出さないように
    if (maxWidth > 0)  { width  = (std::min)(width,  maxWidth); }
    if (maxHeight > 0) { height = (std::min)(height, maxHeight); }
}

bool WindowSizeConfig::CalcScaledSize(const std::string& typeName, float scale, uint32_t maxWidth, uint32_t maxHeight,
                                      uint32_t& width, uint32_t& height)
{
    if (!CalcSize(typeName, width, height))
    {
        return false;
    }
    ScaleSize(scale, maxWidth, maxHeight, width, height);
    return true;
}

bool WindowSizeConfig::CalcSizeForWindow(const CWindow& window, uint32_t& width, uint32_t& height)
{
    if (!window.IsAlive())
    {
        return false;
    }
    uint32_t workW = 0, workH = 0;
    GetWorkAreaSize(MonitorFromWindow(window.GetHWnd(), MONITOR_DEFAULTTONEAREST), workW, workH);
    return CalcScaledSize(window.GetTypeName(), window.GetScale(), workW, workH, width, height);
}

void WindowSizeConfig::GetMonitorMetrics(int x, int y, float& scale, uint32_t& workWidth, uint32_t& workHeight)
{
    const HMONITOR monitor = MonitorFromPoint(POINT{ x, y }, MONITOR_DEFAULTTONEAREST);

    // DPI 対応を宣言していなければ、常に 96（100%）が返る
    UINT dpiX = CWindow::kBaseDpi;
    UINT dpiY = CWindow::kBaseDpi;
    if (monitor == nullptr || FAILED(GetDpiForMonitor(monitor, MDT_EFFECTIVE_DPI, &dpiX, &dpiY)) || dpiX == 0)
    {
        dpiX = CWindow::kBaseDpi;
    }
    scale = static_cast<float>(dpiX) / static_cast<float>(CWindow::kBaseDpi);
    GetWorkAreaSize(monitor, workWidth, workHeight);
}

bool WindowSizeConfig::ApplyTo(CWindow& window)
{
    uint32_t width = 0, height = 0;
    if (!CalcSizeForWindow(window, width, height))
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
