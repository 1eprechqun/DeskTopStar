#pragma once
//==============================================================================
// GameNavigation.h
//
//  メインウィンドウの画面の切り替え（ステーション ⇔ 自分の星）。
//  ・メインウィンドウの UICanvas の左下に切り替え用の UIButton を 1 つ置き、表示中の画面に合わせて文字を変える。
//  ・ステーションの画面のときだけ、左上に「マップへ」の UIButton を出す（星系マップのウィンドウを開く・閉じる）。
//  ・ボタンの表示・非表示は、各 IWindowContent から知らせてもらう。
//    OnAttach / OnResume で ShowScreen、OnDetach / OnSuspend で HideScreen を呼ぶ。
//    こうすると、TitleScreen や SettingsScreen（PushContent で上に載る）を表示している間はボタンが隠れる。
//==============================================================================

class CWindow;
class UICanvas;

namespace GameNavigation
{
    /// メインウィンドウに表示中の画面。
    enum class Screen
    {
        None,      ///< ゲーム画面以外（TitleScreen など）。
        Station,   ///< StationContent。
        Planet,    ///< PlanetContent。
    };

    /// 切り替えボタンを非表示で作る。SettingsScreen とメインの右上ボタンが手前に描かれるよう、それらより先に呼ぶこと。
    void Build(CWindow& mainWindow, UICanvas& canvas);

    /// メインウィンドウに StationContent を載せる（WindowManager::SetContent。実際に切り替わるのは次のフレームの Update の最初）。
    void GoToStation();
    /// メインウィンドウに PlanetContent を載せる。
    void GoToPlanet();

    /// 画面が表示されたことを知らせる（ボタンの文字と表示を合わせる）。
    void ShowScreen(Screen screen);
    /// 画面が隠れた・外れたことを知らせる。表示中の画面と同じときだけボタンを隠す。
    void HideScreen(Screen screen);
    /// 表示中の画面。
    Screen GetScreen();

    /// 持っている UIElement のポインタを捨てる。UICanvas を破棄する前に呼ぶこと。
    void Clear();
}
