#pragma once
//==============================================================================
// GameNavigation.h
//
//  メインウィンドウの画面の切り替え（ステーション ⇔ 自分の星）。
//  ・メインウィンドウの左下に切り替えボタンを 1 つ置く
//    （ステーションでは「自分の星へ」、自分の星では「ステーションへ」）
//  ・ボタンは、ステーション・自分の星の中身が表示されている間だけ出す
//    （タイトル画面・本設定画面の間は出さない）
//  ・中身は OnAttach / OnResume で ShowScreen、OnDetach / OnSuspend で HideScreen を呼んで知らせる
//==============================================================================

class CWindow;
class UICanvas;

namespace GameNavigation
{
    /// メインウィンドウの画面
    enum class Screen
    {
        None,      ///< ゲームの画面ではない（タイトル画面など）
        Station,   ///< 宇宙ステーション
        Planet,    ///< 自分の星
    };

    /// メインウィンドウの自前 UI に切り替えボタンを作っておく（隠した状態。右上のボタンより先に作ること）
    void Build(CWindow& mainWindow, UICanvas& canvas);

    /// メインウィンドウの中身をステーションにする（実際に切り替わるのは次の更新の頭）
    void GoToStation();
    /// メインウィンドウの中身を自分の星にする
    void GoToPlanet();

    /// 中身が表示されたことを知らせる（ボタンの文字と表示を合わせる）
    void ShowScreen(Screen screen);
    /// 中身が隠れた・外れたことを知らせる（表示中の画面と同じときだけボタンを隠す）
    void HideScreen(Screen screen);
    /// 表示中の画面
    Screen GetScreen();

    /// 覚えている部品をすべて忘れる（自前 UI を破棄する前に呼ぶ）
    void Clear();
}
