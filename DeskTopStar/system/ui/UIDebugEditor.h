#pragma once
//==============================================================================
// UIDebugEditor.h
//
//  Debug 用： UIElement を選んで、位置・大きさ・色を調整する（ImGui のパネル「UI Editor」）。
//  ・Alt+左クリック：その位置の UIElement を選ぶ（選んでいる UIElement をもう一度押すと親へ。何もない所なら選択を外す）
//  ・Alt+左ドラッグ：選んでいる UIElement を動かす（選んでいない UIElement の上で始めたら、その UIElement を選んで動かす）
//  ・パネル：基準位置・ずらし量・大きさ・調整色の変更、UIText の文字・文字の大きさ・揃え方の変更、
//            コードの値に戻す、ファイルへの保存・戻し
//==============================================================================

#include "../DebugConfig.h"

#if USE_DEBUG_UI
class UICanvas;

namespace UIDebugEditor
{
    /// Alt+左ボタンを押したときに呼ぶ。UIElement を選んで操作を始めたら true（離すまでマウスを受け取ること）。
    /// 位置はクライアント座標（実際のピクセル。中で UIElement の座標に直す）
    bool BeginAltPress(UICanvas& canvas, float x, float y);
    /// 押している間にカーソルが動いた（少し動いたら、選んでいる UIElement のドラッグになる。位置は実際のピクセル）
    void AltMove(float x, float y);
    /// 左ボタンを離した（動かさずに離したら、選び方の決まりに従って選び直す）
    void AltRelease(float x, float y);
    /// 押している途中でキャプチャを失った（ドラッグしていたら元の位置に戻す）
    void CancelAltPress();

    /// 選択中の UIElement を枠で囲む（UICanvas::Draw から、UIRenderer::Begin〜End の間で呼ぶ）
    void DrawSelection(UICanvas& canvas);
    /// ImGui のパネル「UI Editor」（DebugUI に登録して呼ぶ）
    void DrawPanel();
    /// UICanvas を破棄する前に呼ぶ（そのキャンバスの UIElement を選んでいたら選択を外す）
    void OnCanvasDestroyed(UICanvas& canvas);
}
#endif
