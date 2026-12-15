#pragma once
//==============================================================================
// CurveEditor.h
//
//  Debug 用：Curve を ImGui のパネルの中で編集する UI（ImGui に標準のカーブエディタがないため、ImDrawList で描く）。
//  ・点を左ドラッグで動かす（両端の点は上下だけ）
//  ・何もない所を左ダブルクリックで点を足す
//  ・点を右クリックで消す（両端の点は消せない）
//  ・選んでいる点は、下の欄で数値を直接入れられる
//==============================================================================

#include "Curve.h"

namespace CurveEditor
{
    /**
     * @brief カーブを編集する欄を描きます（ImGui::Begin〜End の間で呼ぶ）。
     * @param id     ImGui の ID（同じパネルに複数置くときに分けるため）。
     * @param curve  編集するカーブ。
     * @param width  描く枠の幅（0 以下ならパネルの幅いっぱい）。
     * @param height 描く枠の高さ。
     * @return 値を変えたら true（このフレームで変わったとき）。
     */
    bool Draw(const char* id, Curve& curve, float width, float height);
}
