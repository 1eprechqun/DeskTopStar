#ifndef NOMINMAX
#define NOMINMAX   // Windows.h の min / max マクロを作らない（json.hpp と同じファイルで使うため）
#endif
#include "DeveloperSettings.h"
#include <cmath>
#include <iostream>
#include "JsonFile.h"
#include "WindowSizeConfig.h"
#include "ui/UIOverrides.h"
#include "SettingsScreen.h"

namespace
{
    const std::filesystem::path kPath = "assets/config/window_settings.json";

    constexpr const char* kWindowTypesKey = "windowTypes";
    constexpr const char* kUIElementsKey  = "uiElements";
    constexpr const char* kSettingsScreenKey = "settingsScreen";

    std::string           g_lastMessage = "Not loaded yet.";
    std::function<void()> g_onReverted;

    void SetMessage(const std::string& message)
    {
        g_lastMessage = message;
        std::cerr << "[DeveloperSettings] " << message << std::endl;
    }

    // ---- ウィンドウの大きさの範囲 ------------------------------------------------------

    /// 0 以上の整数なら読む（型が違えば元の値のまま）
    void ReadUInt(const nlohmann::json& obj, const char* key, uint32_t& value)
    {
        const auto it = obj.find(key);
        if (it != obj.end() && it->is_number_integer() && it->get<long long>() >= 0)
        {
            value = static_cast<uint32_t>(it->get<long long>());
        }
    }

    void ReadBool(const nlohmann::json& obj, const char* key, bool& value)
    {
        const auto it = obj.find(key);
        if (it != obj.end() && it->is_boolean())
        {
            value = it->get<bool>();
        }
    }

    /// ファイルの 1 種類ぶんを読む。base はファイルに書かれていない項目に使う値
    WindowSizeSpec ReadSpec(const nlohmann::json& obj, const WindowSizeSpec& base)
    {
        WindowSizeSpec spec = base;
        ReadUInt(obj, "minWidth",  spec.minWidth);
        ReadUInt(obj, "minHeight", spec.minHeight);
        ReadUInt(obj, "maxWidth",  spec.maxWidth);
        ReadUInt(obj, "maxHeight", spec.maxHeight);
        ReadBool(obj, "keepAspect", spec.keepAspect);
        return spec;
    }

    nlohmann::json WriteSpec(const WindowSizeSpec& spec)
    {
        return nlohmann::json{
            { "minWidth",   spec.minWidth },
            { "minHeight",  spec.minHeight },
            { "maxWidth",   spec.maxWidth },
            { "maxHeight",  spec.maxHeight },
            { "keepAspect", spec.keepAspect },
        };
    }

    /// root の中の key のオブジェクトを取り出す（なければ nullptr）
    const nlohmann::json* FindObject(const nlohmann::json& root, const char* key)
    {
        if (!root.is_object())
        {
            return nullptr;
        }
        const auto it = root.find(key);
        return (it != root.end() && it->is_object()) ? &*it : nullptr;
    }

    // ---- UI の調整 -----------------------------------------------------------------------

    /// 数の配列（count 個）を読む
    template <size_t N>
    bool ReadFloats(const nlohmann::json& value, std::array<float, N>& out)
    {
        if (!value.is_array() || value.size() < N)
        {
            return false;
        }
        for (size_t i = 0; i < N; ++i)
        {
            if (!value[i].is_number())
            {
                return false;
            }
            out[i] = static_cast<float>(value[i].get<double>());
        }
        return true;
    }

    UIElementOverride ReadOverride(const nlohmann::json& obj)
    {
        UIElementOverride entry;

        if (const auto it = obj.find("anchor"); it != obj.end() && it->is_string())
        {
            UIAnchor anchor = UIAnchor::TopLeft;
            if (UIOverrides::AnchorFromString(it->get<std::string>(), anchor))
            {
                entry.anchor = anchor;
            }
        }
        if (const auto it = obj.find("offset"); it != obj.end())
        {
            std::array<float, 2> values{};
            if (ReadFloats(*it, values))
            {
                entry.offset = values;
            }
        }
        if (const auto it = obj.find("size"); it != obj.end())
        {
            std::array<float, 2> values{};
            if (ReadFloats(*it, values))
            {
                entry.size = values;
            }
        }
        if (const auto it = obj.find("colors"); it != obj.end() && it->is_object())
        {
            for (const auto& [label, value] : it->items())
            {
                std::array<float, 4> rgba{ 1.0f, 1.0f, 1.0f, 1.0f };
                std::array<float, 3> rgb{};
                if (ReadFloats(value, rgba))
                {
                    entry.colors[label] = Color(rgba[0], rgba[1], rgba[2], rgba[3]);
                }
                else if (ReadFloats(value, rgb))   // アルファを省いた書き方も読む
                {
                    entry.colors[label] = Color(rgb[0], rgb[1], rgb[2], 1.0f);
                }
            }
        }
        if (const auto it = obj.find("text"); it != obj.end() && it->is_string())
        {
            entry.text = it->get<std::string>();
        }
        if (const auto it = obj.find("fontSize"); it != obj.end() && it->is_number() && it->get<double>() > 0.0)
        {
            entry.fontSize = static_cast<float>(it->get<double>());
        }
        if (const auto it = obj.find("align"); it != obj.end() && it->is_string())
        {
            UIText::Align align = UIText::Align::Left;
            if (UIText::AlignFromString(it->get<std::string>(), align))
            {
                entry.align = align;
            }
        }
        return entry;
    }

    /// 小数第 3 位まで
    double Round3(float value)
    {
        return std::round(static_cast<double>(value) * 1000.0) / 1000.0;
    }

    nlohmann::json WriteOverride(const UIElementOverride& entry)
    {
        nlohmann::json obj = nlohmann::json::object();
        if (entry.anchor)
        {
            obj["anchor"] = UIOverrides::AnchorToString(*entry.anchor);
        }
        if (entry.offset)
        {
            obj["offset"] = { std::lround((*entry.offset)[0]), std::lround((*entry.offset)[1]) };
        }
        if (entry.size)
        {
            obj["size"] = { std::lround((*entry.size)[0]), std::lround((*entry.size)[1]) };
        }
        if (!entry.colors.empty())
        {
            nlohmann::json colors = nlohmann::json::object();
            for (const auto& [label, color] : entry.colors)
            {
                colors[label] = { Round3(color.R()), Round3(color.G()), Round3(color.B()), Round3(color.A()) };
            }
            obj["colors"] = std::move(colors);
        }
        if (entry.text)
        {
            obj["text"] = *entry.text;
        }
        if (entry.fontSize)
        {
            obj["fontSize"] = Round3(*entry.fontSize);
        }
        if (entry.align)
        {
            obj["align"] = UIText::AlignToString(*entry.align);
        }
        return obj;
    }

    /// ファイルの "settingsScreen" を読む（書かれていない項目は今の値のまま）
    void ReadSettingsScreen(const nlohmann::json* obj)
    {
        if (obj == nullptr)
        {
            return;
        }
        if (const auto it = obj->find("aspect"); it != obj->end() && it->is_number() && it->get<double>() > 0.0)
        {
            SettingsScreen::SetAspect(static_cast<float>(it->get<double>()));
        }
    }

    /// ファイルの "uiElements" を表へ入れる（表は入れ替える）
    void ReadUIElements(const nlohmann::json* elements)
    {
        UIOverrides::Table& table = UIOverrides::GetTable();
        table.clear();
        if (elements == nullptr)
        {
            return;
        }
        for (const auto& [name, obj] : elements->items())
        {
            if (!obj.is_object())
            {
                continue;
            }
            UIElementOverride entry = ReadOverride(obj);
            if (!entry.IsEmpty())
            {
                table[name] = std::move(entry);
            }
        }
    }
}

const std::filesystem::path& DeveloperSettings::GetPath()
{
    return kPath;
}

bool DeveloperSettings::Load()
{
    nlohmann::json root;
    std::string error;
    if (!JsonFile::Read(kPath, root, &error))
    {
        SetMessage("Load: " + error + " (using defaults)");
        return false;
    }

    int typeCount = 0;
    if (const nlohmann::json* types = FindObject(root, kWindowTypesKey))
    {
        for (const auto& [name, obj] : types->items())
        {
            if (!obj.is_object())
            {
                continue;
            }
            // ファイルに書かれていない項目は、今の値（なければ 0。補正で下限になる）を使う
            const WindowSizeSpec* current = WindowSizeConfig::GetSpec(name);
            WindowSizeConfig::LoadSpec(name, ReadSpec(obj, current ? *current : WindowSizeSpec{}));
            ++typeCount;
        }
    }

    ReadUIElements(FindObject(root, kUIElementsKey));
    ReadSettingsScreen(FindObject(root, kSettingsScreenKey));

    SetMessage("Loaded " + std::to_string(typeCount) + " window type(s), " +
               std::to_string(UIOverrides::GetTable().size()) + " UI element(s).");
    return true;
}

bool DeveloperSettings::Save()
{
    // ファイルにあるほかの項目は残したまま、ウィンドウの大きさと UI の調整を書き換える
    nlohmann::json root;
    if (!JsonFile::Read(kPath, root) || !root.is_object())
    {
        root = nlohmann::json::object();
    }

    // 保存しない印の付いた種類・UIElement（Debug でだけ使うもの）は書かない
    int skipped = 0;

    nlohmann::json types = nlohmann::json::object();
    for (const std::string& name : WindowSizeConfig::GetTypeNames())
    {
        if (!WindowSizeConfig::IsSavedToFile(name))
        {
            ++skipped;
            continue;
        }
        if (const WindowSizeSpec* spec = WindowSizeConfig::GetSpec(name))
        {
            types[name] = WriteSpec(*spec);
        }
    }
    root[kWindowTypesKey] = std::move(types);

    // UI の今の値を表へ集めてから書く（コードの値から変えた項目だけ）
    UIOverrides::CollectFromCanvases();
    nlohmann::json elements = nlohmann::json::object();
    for (const auto& [name, entry] : UIOverrides::GetTable())
    {
        if (!UIOverrides::IsSavedToFile(name))
        {
            ++skipped;
            continue;
        }
        elements[name] = WriteOverride(entry);
    }
    root[kUIElementsKey] = std::move(elements);

    root[kSettingsScreenKey] = nlohmann::json{ { "aspect", Round3(SettingsScreen::GetAspect()) } };

    std::string error;
    if (!JsonFile::Write(kPath, root, &error))
    {
        SetMessage("Save failed: " + error);
        return false;
    }
    SetMessage(skipped > 0 ? "Saved. (" + std::to_string(skipped) + " debug-only item(s) not saved)" : std::string("Saved."));
    return true;
}

void DeveloperSettings::Revert()
{
    nlohmann::json root;
    const bool loaded = JsonFile::Read(kPath, root);
    const nlohmann::json* types = loaded ? FindObject(root, kWindowTypesKey) : nullptr;

    // ウィンドウの大きさの範囲：まずコードの初期値に戻し、ファイルにあればその値で上書きする
    for (const std::string& name : WindowSizeConfig::GetTypeNames())
    {
        WindowSizeConfig::ResetSpecToDefault(name);
        if (types != nullptr)
        {
            const auto it = types->find(name);
            if (it != types->end() && it->is_object())
            {
                const WindowSizeSpec* current = WindowSizeConfig::GetSpec(name);
                WindowSizeConfig::LoadSpec(name, ReadSpec(*it, current ? *current : WindowSizeSpec{}));
            }
        }
    }

    // UI の調整：表を読み直し、UI をコードの値に戻してから入れ直す
    ReadUIElements(loaded ? FindObject(root, kUIElementsKey) : nullptr);
    UIOverrides::ReapplyToCanvases();

    // 本設定画面の縦横比：コードの初期値に戻してから、ファイルにあればその値にする
    SettingsScreen::SetAspect(SettingsScreen::kDefaultAspect);
    ReadSettingsScreen(loaded ? FindObject(root, kSettingsScreenKey) : nullptr);

    SetMessage(loaded ? "Reverted to file." : "Reverted to defaults (no file).");

    if (g_onReverted)
    {
        g_onReverted();
    }
}

void DeveloperSettings::SetOnReverted(std::function<void()> handler)
{
    g_onReverted = std::move(handler);
}

const std::string& DeveloperSettings::GetLastMessage()
{
    return g_lastMessage;
}
