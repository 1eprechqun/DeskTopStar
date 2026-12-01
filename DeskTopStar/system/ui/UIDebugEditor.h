#pragma once
//==============================================================================
// UIDebugEditor.h
//
//  Debug 用：自前 UI の部品を Alt+左クリックで選び、ImGui のパネル「UI Color」で色を調整する。
//  色は部品ごとの調整色（元の色に掛ける色）を変える。白なら元の色のまま。
//  変えた色はまだ保存しない（アプリを閉じると元に戻る）。
//==============================================================================

#include "../DebugConfig.h"

#if USE_DEBUG_UI
class UICanvas;

namespace UIDebugEditor
{
    /// Alt+左クリックで呼ぶ。位置の部品を選ぶ
    /// （選んでいる部品をもう一度押すと親へ。何もない所なら選択を外す）
    void Pick(UICanvas& canvas, float x, float y);
    /// 選択中の部品を枠で囲む（UICanvas::Draw から、UIRenderer::Begin〜End の間で呼ぶ）
    void DrawSelection(UICanvas& canvas);
    /// ImGui のパネル「UI Color」（DebugUI に登録して呼ぶ）
    void DrawPanel();
    /// UICanvas を破棄する前に呼ぶ（そのキャンバスの部品を選んでいたら選択を外す）
    void OnCanvasDestroyed(UICanvas& canvas);
}
#endif
