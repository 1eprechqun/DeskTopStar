#pragma once
//==============================================================================
// PlanetSettings.h
//
//  自分の星の開発者用の設定ファイル（assets/config/planet_settings.json。Release に同梱する）。
//  今は木の量のカーブ（色用の高さ → 木の生えやすさ）だけを持つ。
//  ・起動時に Load で読み込み、Planet::GetSharedTreeCurve へ入れる
//  ・Debug の「Planet Terrain」パネルの Save・Revert から書き込み・読み直しをする
//
//  ファイルの形
//    {
//      "treeDensityCurve": [ [0.0, 0.2], [0.6, 0.6], [1.0, 1.0] ]   // [x, y] の並び
//    }
//==============================================================================

#include <string>

namespace PlanetSettings
{
    /// 読み込んで、Planet の共有の値へ入れる。ファイルがない・壊れているときは今の値のまま false。
    bool Load();
    /// Planet の共有の値を書き込む。失敗したら false。
    bool Save();
    /// 最後の Load・Save の結果（Debug のパネルに表示する）。
    const std::string& GetStatusMessage();
}
