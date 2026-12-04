#pragma once
//==============================================================================
// AppPaths.h
//
//  Windows のフォルダの場所を調べる。
//==============================================================================

#include <filesystem>
#include <string>

namespace AppPaths
{
    /// exe のあるフォルダ（取得できなければ空）
    std::filesystem::path GetExeDirectory();
    /// %LOCALAPPDATA%（C:\Users\<ユーザー名>\AppData\Local。取得できなければ空）
    std::filesystem::path GetLocalAppDataDirectory();
    /// パスを UTF-8 の文字列にする（ImGui の表示用）
    std::string ToUtf8(const std::filesystem::path& path);
}
