#pragma once
//==============================================================================
// UserSettings.h
//
//  ユーザー用の設定ファイル（settings.json）の読み書き。今はウィンドウの種類ごとの大きさ（0〜100%）を持つ。
//
//    { "windowSizes": { "Main": 50.0 } }
//
//  保存先は、同梱する assets/config/app_config.json の "userSettingsLocation" で決める。
//    "Portable"：exe と同じフォルダの UserData\settings.json（設定がない・読めないときもこちら）
//    "AppData" ：%LOCALAPPDATA%\DeskTopStar\settings.json
//  保存できなかったときは、ほかの場所へは逃がさず保存しない（ダウンロードした人の意図しない場所に書かないため）。
//
//  ・起動時：Initialize → Load（種類を登録する前）→ 種類を登録 → ResetChangeTracking
//  ・大きさのバーを離したとき・終了時：SaveIfChanged（読み込み・保存の後から変わったときだけ書く）
//==============================================================================

#include <filesystem>
#include <string>

/**
 * @brief ユーザー用の設定ファイルの保存先です。
 */
enum class UserSettingsLocation
{
    Portable,   ///< exe と同じフォルダの UserData
    AppData,    ///< %LOCALAPPDATA%\DeskTopStar
};

namespace UserSettings
{
    /// 保存先を決める（app_config.json を読む）。Load・Save より先に 1 回呼ぶ
    void Initialize();

    /// 保存先
    UserSettingsLocation GetLocation();
    /// 保存先の名前（"Portable" / "AppData"）
    const char* GetLocationName();
    /// 設定ファイルのパス（決められなかったときは空）
    const std::filesystem::path& GetPath();

    /// 読み込む。ファイルがない・壊れているときは何もせず false（コードの初期値のまま）
    bool Load();
    /// 今の値を保存する。失敗したら false（ほかの場所へは保存しない）
    bool Save();
    /// 読み込み・保存の後（または ResetChangeTracking の後）から値が変わっていれば保存する
    bool SaveIfChanged();
    /// 今の値を「保存済み」とみなす（起動時、種類を登録した後に呼ぶ。初期値のままならファイルを作らない）
    void ResetChangeTracking();

    /// 最後の読み込み・保存の結果（Debug の表示用）
    const std::string& GetLastMessage();
}
