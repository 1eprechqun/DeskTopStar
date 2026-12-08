#include "AppPaths.h"
#include <Windows.h>
#include <ShlObj.h>
#include <KnownFolders.h>
#include <system_error>
#include <vector>

#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")

std::filesystem::path AppPaths::GetExeDirectory()
{
    // パスが長い場合に備えて、足りなければ広げて取り直す
    std::wstring buffer(MAX_PATH, L'\0');
    for (;;)
    {
        const DWORD length = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
        if (length == 0)
        {
            return {};
        }
        if (length < buffer.size())
        {
            buffer.resize(length);
            break;
        }
        buffer.resize(buffer.size() * 2);
    }
    return std::filesystem::path(buffer).parent_path();
}

std::filesystem::path AppPaths::GetLocalAppDataDirectory()
{
    PWSTR raw = nullptr;
    std::filesystem::path result;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &raw)) && raw != nullptr)
    {
        result = raw;
    }
    CoTaskMemFree(raw);   // 失敗したときも呼ぶ決まり（nullptr なら何もしない）
    return result;
}

std::filesystem::path AppPaths::FindAssetsRoot()
{
    constexpr int kExeParentLevels = 2;   // exe のフォルダから上へたどる数

    // 探すフォルダの一覧（作業フォルダ → exe のフォルダ → その上 → さらに上）
    std::vector<std::filesystem::path> candidates;
    std::error_code error;
    const std::filesystem::path current = std::filesystem::current_path(error);
    if (!error && !current.empty())
    {
        candidates.push_back(current);
    }
    std::filesystem::path folder = GetExeDirectory();
    for (int level = 0; level <= kExeParentLevels && !folder.empty(); ++level)
    {
        candidates.push_back(folder);
        if (folder == folder.parent_path())
        {
            break;   // ドライブの一番上まで来た
        }
        folder = folder.parent_path();
    }

    for (const std::filesystem::path& candidate : candidates)
    {
        if (std::filesystem::is_directory(candidate / "assets", error) && !error)
        {
            return candidate;
        }
        error.clear();
    }
    return {};
}

bool AppPaths::UseAssetsRootAsWorkingDirectory()
{
    const std::filesystem::path root = FindAssetsRoot();
    if (root.empty())
    {
        return false;
    }
    return SetCurrentDirectoryW(root.c_str()) != FALSE;
}

std::string AppPaths::ToUtf8(const std::filesystem::path& path)
{
    const std::u8string text = path.u8string();
    return std::string(text.begin(), text.end());
}
