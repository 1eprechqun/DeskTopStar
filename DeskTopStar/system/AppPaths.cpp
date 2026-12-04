#include "AppPaths.h"
#include <Windows.h>
#include <ShlObj.h>
#include <KnownFolders.h>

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

std::string AppPaths::ToUtf8(const std::filesystem::path& path)
{
    const std::u8string text = path.u8string();
    return std::string(text.begin(), text.end());
}
