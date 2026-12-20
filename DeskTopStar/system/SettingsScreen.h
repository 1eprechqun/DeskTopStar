#pragma once
//==============================================================================
// SettingsScreen.h
//
//  本設定画面：メインウィンドウの右上の設定ボタンで、メインウィンドウの表示をこの画面に切り替える
//  （新しいウィンドウではない）。
//    ・全体モード・ピン・位置ロック・大きさ・開いていたウィンドウを次回も開くか、を変えられる
//    ・ゲームの側から AddToggleRow で行を足せる（受け取りログの表示・非表示など。「ウィンドウ復元」の下に並ぶ）
//    ・戻るボタン、または設定ボタンをもう一度押すと元の表示に戻る
//
//  切り替えたときの大きさと位置
//    ・高さはそのまま、幅を「高さ × 縦横比（幅 ÷ 高さ）」にする（上端・横の中心を基準）
//    ・作業領域から横にはみ出すときは、ウィンドウの横の中心が作業領域の中心より右なら右端を、
//      左（中心ちょうども含む）なら左端を作業領域に揃える（幅が作業領域より広いときも同じ）
//    ・位置ロック中でも、この幅の変更とずらしは行う
//    ・戻るときは元の幅と位置に戻す（画面を開いている間に大きさを変えたときは、元の上端・横の中心を基準にする）
//  縦横比は Debug の「Window Debug」から変えられ、開発者用の設定ファイルに保存する。
//
//  仕組み：画面の UIElement はメインウィンドウの UICanvas に隠した状態で作っておき、
//  画面を開くとき、IWindowContent をメインウィンドウに重ねて載せ、UIElement を表示する
//  （モデルの表示は下で止まり、閉じると続きから動く）。
//==============================================================================

#include <functional>
#include <string>
#include <string_view>

class CWindow;
class UICanvas;

namespace SettingsScreen
{
    /// 縦横比（幅 ÷ 高さ）の初期値（3:4）と、変えられる範囲
    constexpr float kDefaultAspect = 3.0f / 4.0f;
    constexpr float kMinAspect     = 0.25f;
    constexpr float kMaxAspect     = 4.0f;

    /// 行を 1 つ足す（Build より前に呼ぶ）。「ウィンドウ復元」の下に、切り替えボタンと「オン／オフ」の文字で出す。
    /// name は UIElement の名前（項目名は name + "Label"、状態の文字は name + "State"）。
    /// isOn は見た目を合わせるたびに呼び、setOn はボタンを押したときに呼ぶ。
    void AddToggleRow(const std::string& name, std::u8string_view label,
                      std::function<bool()> isOn, std::function<void(bool)> setOn);

    /// メインウィンドウの UICanvas に画面の UIElement を作っておく（隠した状態。右上のボタンより先に作ること）
    void Build(CWindow& mainWindow, UICanvas& canvas);

    /// 開く（メインウィンドウの表示を本設定画面に切り替える。実際に切り替わるのは次の更新の頭）
    void Open();
    /// 閉じる（元の表示に戻す）
    void Close();
    /// 閉じていれば開き、開いていれば閉じる（設定ボタン）
    void Toggle();
    /// 開いているか（開くのを予約した時点で true）
    bool IsOpen();

    /// 縦横比（幅 ÷ 高さ）
    float GetAspect();
    /// 縦横比を変える（範囲に収める）。開いていれば、すぐに幅を合わせ直す
    void SetAspect(float aspect);

    /// 覚えている UIElement をすべて忘れる（UICanvas を破棄する前に呼ぶ）
    void Clear();
}
