#pragma once
//==============================================================================
// UserSettings.h
//
//  ユーザー用の設定ファイル（settings.json）の読み書き。
//    ・全体モード（最前面モード／ウィンドウモード）
//    ・ウィンドウの種類ごとの大きさ（0〜100%）
//    ・登録したウィンドウ（WindowManager::RegisterDefinition）ごとの、前回の位置と開いていたか
//    ・開いていたウィンドウを次回起動時に開き直すか（全体のオン・オフ）
//
//    {
//      "displayMode": "Windowed",
//      "windowSizes": { "Main": 50.0 },
//      "restoreOpenWindows": false,
//      "windows": { "Settings": { "x": 100, "y": 200, "open": true, "parent": "" } }
//    }
//
//  保存先は、同梱する assets/config/app_config.json の "userSettingsLocation" で決める。
//    "Portable"：exe と同じフォルダの UserData\settings.json（設定がない・読めないときもこちら）
//    "AppData" ：%LOCALAPPDATA%\DeskTopStar\settings.json
//  保存できなかったときは、ほかの場所へは逃がさず保存しない（ダウンロードした人の意図しない場所に書かないため）。
//
//  ・起動時：Initialize → Load（種類を登録する前）→ 種類を登録 → ResetChangeTracking
//  ・大きさのバーを離したとき・全体モードを切り替えたとき・終了時：SaveIfChanged（読み込み・保存の後から変わったときだけ書く）
//    終了時は、先に WindowManager::StoreWindowStates で開いているウィンドウの位置を記録する
//==============================================================================

#include <filesystem>
#include <string>
#include <vector>

enum class DisplayMode;   // 全体モード（system/CWindow.h）

/**
 * @brief ユーザー用の設定ファイルの保存先です。
 */
enum class UserSettingsLocation
{
    Portable,   ///< exe と同じフォルダの UserData
    AppData,    ///< %LOCALAPPDATA%\DeskTopStar
};

/**
 * @brief 登録したウィンドウ 1 つぶんの、前回の状態です。
 */
struct UserWindowState
{
    bool        hasPosition = false;   ///< 位置を覚えているか（一度でも閉じた・終了時に開いていた）
    int         x           = 0;       ///< 左上の位置（スクリーン座標）
    int         y           = 0;
    bool        open        = false;   ///< 終了時に開いていたか
    std::string parent;                ///< 開いたときの生成元の登録名（メインウィンドウなどから開いたときは空）

    bool operator==(const UserWindowState&) const = default;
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

    // ---- 全体モード ----------------------------------------------------------------
    /// 保存した全体モード（保存していない・読めないときは defaultMode）
    DisplayMode GetDisplayMode(DisplayMode defaultMode);
    /// 全体モードを覚える（保存は SaveIfChanged などで行う）
    void SetDisplayMode(DisplayMode mode);

    // ---- 登録したウィンドウ --------------------------------------------------------
    /// 開いていたウィンドウを次回起動時に開き直すか（初期値はオフ）
    bool GetRestoreOpenWindows();
    void SetRestoreOpenWindows(bool restore);

    /// 登録名ごとの前回の状態（覚えていなければ nullptr）
    const UserWindowState* GetWindowState(const std::string& name);
    void SetWindowState(const std::string& name, const UserWindowState& state);
    /// 状態を覚えている登録名の一覧
    std::vector<std::string> GetWindowStateNames();
}
