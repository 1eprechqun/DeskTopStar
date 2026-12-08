#pragma once
//==============================================================================
// AppPaths.h
//
//  Windows のフォルダの場所を調べる。
//  起動時に assets のあるフォルダを探して作業フォルダにする（exe をダブルクリックで起動しても、
//  "assets/..." "shader/..." の相対パスで読めるように）。
//==============================================================================

#include <filesystem>
#include <string>

namespace AppPaths
{
    /// exe のあるフォルダ（取得できなければ空）
    std::filesystem::path GetExeDirectory();
    /// %LOCALAPPDATA%（C:\Users\<ユーザー名>\AppData\Local。取得できなければ空）
    std::filesystem::path GetLocalAppDataDirectory();

    /// assets フォルダを持つフォルダを探す（見つからなければ空）。
    /// 探す順：今の作業フォルダ → exe のフォルダ → exe のフォルダから上へ 2 つまで
    /// （Visual Studio の出力先 x64\Debug・x64\Release の exe を直接起動したときは、2 つ上がプロジェクトのフォルダ）
    std::filesystem::path FindAssetsRoot();
    /// FindAssetsRoot で見つけたフォルダを作業フォルダにする。見つからなければ作業フォルダは変えずに false
    bool UseAssetsRootAsWorkingDirectory();
    /// パスを UTF-8 の文字列にする（ImGui の表示用）
    std::string ToUtf8(const std::filesystem::path& path);
}
