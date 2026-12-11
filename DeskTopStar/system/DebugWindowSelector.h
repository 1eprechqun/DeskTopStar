#pragma once
//==============================================================================
// DebugWindowSelector.h
//
//  Debug 用：ImGui のパネルで、操作の対象にするウィンドウを選ぶ ImGui の UI。
//  対象は WindowManager の「選んでいるウィンドウ」（最後にクリックしたウィンドウ）で、
//  名前の一覧からも選べる。Window Debug と Window Size のパネルで使う。
//==============================================================================

#include "DebugConfig.h"

#if USE_DEBUG_UI
namespace DebugWindowSelector
{
    /// 対象のウィンドウの名前と、一覧から選ぶコンボボックスを描く（ImGui::Begin〜End の間で呼ぶ）
    void Draw();
}
#endif
