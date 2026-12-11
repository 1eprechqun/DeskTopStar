#pragma once
//==============================================================================
// TitleScreen.h
//
//  タイトル画面。起動してすぐにメインウィンドウへ載せる IWindowContent。
//  ・UI はタイトル（UIText）・「ステーションへ戻る」（UIButton）・背景の画像（UIImage）でできている。
//  ・表示中は右上の設定ボタンを隠す（game.cpp 側で IsOpen を見て切り替える）。
//  ・「ステーションへ戻る」で Build に渡したコールバックを 1 回だけ呼ぶ。タイトルへは戻らない。
//  ・表示中は BGM をストリーミングでループ再生し、TitleContent が外れたらフェードアウトする。
//
//  仕組み：UIElement はメインウィンドウの UICanvas に非表示で作っておき、TitleContent が
//  載っている間だけ表示する（SettingsScreen と同じ作り）。背景の UIPanel はクリックを受け止めないので、
//  画面の上のドラッグ・右クリックは CWindow 側（ウィンドウの移動・QuickSettingsMenu）に届く。
//==============================================================================

#include <functional>

class CWindow;
class UICanvas;

namespace TitleScreen
{
    /**
     * @brief タイトル画面の UIElement を非表示で作ります。
     * @param onStart 「ステーションへ戻る」押下時に 1 回だけ呼ぶコールバック。
     * @note SettingsScreen とメインの右上ボタンが手前に描かれるよう、それらより先に呼ぶこと。
     */
    void Build(CWindow& mainWindow, UICanvas& canvas, std::function<void()> onStart);

    /// メインウィンドウに TitleContent を載せる（実際に切り替わるのは次のフレームの Update の最初）。
    void Open();
    /// 表示中か。Open を呼んだ時点で true になり、TitleContent::OnDetach で false になる。
    bool IsOpen();

    /// BGM をすぐに止め、UIElement のポインタを捨てる。UICanvas の破棄と AudioEngine::Dispose より前に呼ぶこと。
    void Clear();
}
