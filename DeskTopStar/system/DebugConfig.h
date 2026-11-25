#pragma once
//==============================================================================
// DebugConfig.h
//
//  デバッグ機能（ImGui のデバッグ UI・デバッグ用の描画）を使うかどうかの切り替え。
//    Debug ビルド   : USE_DEBUG_UI = 1（使う）
//    Release ビルド : USE_DEBUG_UI = 0（使わない。ゲームの画面だけを表示する）
//
//  Release でもデバッグ UI を出して確認したいときは、プロジェクトの
//  プリプロセッサ定義に USE_DEBUG_UI=1 を追加する（ここの既定値より優先される）。
//
//  使い方
//    #include "DebugConfig.h"
//    #if USE_DEBUG_UI            // コードごと外したいとき
//    if (USE_DEBUG_UI && ...)    // 処理だけ止めたいとき
//==============================================================================

#ifndef USE_DEBUG_UI
#  if defined(_DEBUG)
#    define USE_DEBUG_UI 1
#  else
#    define USE_DEBUG_UI 0
#  endif
#endif
