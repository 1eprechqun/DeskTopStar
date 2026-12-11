#pragma once
//==============================================================================
// DeveloperSettings.h
//
//  開発者用の設定ファイル（assets/config/window_settings.json。Release に同梱する）の読み書き。
//  ・ウィンドウの種類ごとの大きさの範囲（最小・最大・縦横比を保つか）
//  ・UIElement の名前ごとの調整（基準位置・ずらし量・大きさ・調整色。コードの値から変えた項目だけ）
//  ・本設定画面の縦横比（幅 ÷ 高さ）
//
//    {
//      "windowTypes": {
//        "Main": { "minWidth": 640, "minHeight": 360, "maxWidth": 1920, "maxHeight": 1080, "keepAspect": true }
//      },
//      "uiElements": {
//        "MainClose": { "anchor": "TopRight", "offset": [-8, 8], "size": [32, 32],
//                       "colors": { "Plate": [1.0, 0.6, 0.6, 1.0] } }
//      },
//      "settingsScreen": { "aspect": 0.75 }
//    }
//
//  ・起動時（ウィンドウを作る前）に Load する。ファイルの値はコードの初期値より優先する
//  ・Debug の「Window Size」「UI Editor」パネルから Save / Revert する（どちらも両方の項目をまとめて扱う）
//  ・保存するときは、ファイルにあるほかの項目はそのまま残す
//  ・保存しない印の付いた種類（WindowSizeConfig::SetSavedToFile）と UIElement（UIElement::SetSavedToFile）は書かない
//    （Debug でだけ使うものを Release に同梱するファイルに残さないため。ファイルに書かれていれば、次の Save で消える）
//==============================================================================

#include <filesystem>
#include <functional>
#include <string>

namespace DeveloperSettings
{
    /// 設定ファイルのパス（作業フォルダからの相対パス。assets と同じ場所から読む）
    const std::filesystem::path& GetPath();

    /// 読み込む。ファイルがない・壊れているときは何もせず false（コードの初期値のまま）
    bool Load();
    /// 今の設定を保存する（UI の調整は、登録された UI から集めてから書く）。失敗したら false
    bool Save();
    /// ファイルの値に戻す。ファイルにない項目（ファイルがないときは全部）はコードの初期値に戻す
    void Revert();

    /// Revert の後に呼ぶ処理（ウィンドウの大きさを計算し直すなど）
    void SetOnReverted(std::function<void()> handler);

    /// 最後の読み込み・保存・戻しの結果（Debug の表示用）
    const std::string& GetLastMessage();
}
