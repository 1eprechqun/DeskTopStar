#pragma once
//==============================================================================
// WindowSizeDebugPanel.h
//
//  Debug 用：ウィンドウの大きさの設定を編集する ImGui のパネル「Window Size」。
//  対象ウィンドウの種類の最小・最大サイズ（縦横比を保つかを切り替え可能）と、大きさ（0〜100%）を変える。
//==============================================================================

#include "DebugConfig.h"

#if USE_DEBUG_UI
class CWindow;

namespace WindowSizeDebugPanel
{
    /// パネルを描く（DebugUI に登録して呼ぶ）。window は編集の対象（nullptr なら対象なしと表示）
    void Draw(CWindow* window);
}
#endif
