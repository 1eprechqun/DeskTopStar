#pragma once
//==============================================================================
// WindowActions.h
//
//  ユーザーの操作でウィンドウの設定を変える処理をまとめたもの。
//  簡易設定 UI・本設定画面・Debug の確認用の UIElement から、同じ処理を呼ぶ（片方だけ直し忘れないように）。
//
//  ウィンドウは番号（WindowId）で受け取る。UIElement の処理は、ウィンドウが閉じられた後に
//  呼ばれることもあるので、そのときは何もしない。
//==============================================================================

#include "WindowManager.h"

namespace WindowActions
{
    /// ピンを切り替える
    void SetPinned(WindowId id, bool pinned);

    /// 位置ロックを切り替える
    void SetPositionLocked(WindowId id, bool locked);

    /// 全体モードを切り替える（true＝最前面モード、false＝ウィンドウモード）。ユーザー用の設定へ保存する
    void SetTopmostMode(bool topmost);

    /// 大きさ（0〜100%）を変える。同じ種類の全ウィンドウに適用し、ユーザー用の設定へ保存する
    void SetSizePercent(WindowId id, float percent);

    /// 前回開いていた登録ウィンドウを、次回起動時に開き直すか。ユーザー用の設定へ保存する
    void SetRestoreOpenWindows(bool restore);
}
