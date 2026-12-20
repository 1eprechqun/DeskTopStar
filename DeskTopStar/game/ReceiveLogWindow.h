#pragma once
//==============================================================================
// ReceiveLogWindow.h
//
//  受け取りログのウィンドウ（メインとは別のウィンドウ）。
//  ・ロケットから素材を受け取ったとき、「星 1：コモン素材 2 ×2、コモンギア ×1」のような文字を数秒だけ出す。
//    背景は透明で、文字だけが出る（何も出ていないところは、クリックが下へ通る）。
//    文字が出ている間に文字をつかむと、ウィンドウを動かせる。
//  ・1 回の受け取りを 1 件として、5 秒出してから 1 秒でうすく消す。新しい件ほど下に出し、
//    行が足りなくなったら古い件から出さない。長い件は、ウィンドウの幅に入るように改行する。
//  ・カーソルがウィンドウの範囲に入ると、文字が出ていなくても、うすい背景の板と右上のボタン（ピン・位置固定）を出す
//    （板が出ている間は、いつでもつかんで動かせ、右クリックの簡易設定も開ける）。ウィンドウの外に出たら隠す。
//  ・ログの一覧はウィンドウとは別に持つ（ウィンドウが閉じている間に受け取った分も、残っていれば開いたときに出る）。
//  ・WindowManager の登録ウィンドウ（名前 kName）。ステーションと自分の星のどちらの画面に入ったときも開く（GameNavigation）。
//    本設定画面の「受け取りログ」でオフにすると閉じ、オフの間は画面を切り替えても開かない。
//    オン・オフはセーブデータに保存する（キー "receiveLog"。初めはオン）。
//    右クリックの簡易設定 UI の「閉じる」で閉じたときはオンのままなので、次に画面を切り替えたときにまた開く。
//    初めて開くときは、メインウィンドウの左下（画面の切り替えボタンの上）に置く。2 回目からは前回の位置。
//    前回開いたまま終了しても、タイトル画面の間は開かない（restoreLater）。
//
//  使い方
//    ReceiveLogWindow::Register();                          // gameinit（SaveData::Load の後、WindowManager::RestoreOpenWindows より前）
//    ReceiveLogWindow::OpenIfShown();                       // ゲームの画面に入ったとき
//    ReceiveLogWindow::SetShown(false);                     // 本設定画面のボタン
//    ReceiveLogWindow::AddReceived(star.name, items);       // 受け取ったとき（RocketFleet::Collect の結果）
//==============================================================================

#include <string>
#include <vector>
#include "Inventory.h"

namespace ReceiveLogWindow
{
    /// 登録ウィンドウの名前と、大きさの種類名。
    inline constexpr const char* kName = "ReceiveLog";

    /// 大きさの種類と登録ウィンドウを登録する。表示するか（オン・オフ）を SaveData に登録する。
    void Register();
    /// 表示する設定（オン）なら開く（もう開いていれば何もしない）。
    void OpenIfShown();
    /// 表示するかを変える（オンなら開き、オフなら閉じる）。
    void SetShown(bool shown);
    /// 開いているか（本設定画面のボタンの見た目に使う）。
    bool IsShown();
    /// 受け取った素材を 1 件、ログに足す（starName は表示名。items が空なら「何も見つからなかった」）。
    void AddReceived(const std::string& starName, const std::vector<ItemCount>& items);
}
