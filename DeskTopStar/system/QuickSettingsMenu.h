#pragma once
//==============================================================================
// QuickSettingsMenu.h
//
//  簡易設定 UI：ウィンドウの描画部分を右クリックすると、右クリックした位置の近くに出る小さなパネル。
//    メインウィンドウ：ピン・位置ロック・全体モードの切り替え・大きさのバー
//    それ以外        ：ピン・位置ロック・閉じる・大きさのバー
//  外（ほかのウィンドウやデスクトップも含む）をクリックすると消える。開いているのは全体で 1 つだけ。
//
//  ・ウィンドウを生成したとき：Build で隠した状態で作っておく（WindowManager::SetOnWindowCreated から呼ぶ）
//  ・右クリックされたとき    ：Open
//  ・毎フレーム              ：Update（外をクリックしたら閉じる・ボタンの見た目をウィンドウの状態に合わせる）
//==============================================================================

class CWindow;
class UICanvas;

namespace QuickSettingsMenu
{
    /// ウィンドウの UICanvas に簡易設定 UI を作っておく（隠した状態。ウィンドウごとに 1 回）
    void Build(CWindow& window, UICanvas& canvas);
    /// 右クリックした位置（クライアント座標）の近くに開く（ほかのウィンドウで開いていれば閉じる）
    void Open(CWindow& window, int x, int y);
    /// 閉じる
    void Close();
    /// 開いているか
    bool IsOpen();
    /// 毎フレーム呼ぶ（WindowManager::Update の後）
    void Update();
    /// 覚えている UIElement をすべて忘れる（UICanvas を破棄する前に呼ぶ）
    void Clear();
}
