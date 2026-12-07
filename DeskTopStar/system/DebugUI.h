#pragma once

#include <d3d11.h>
#include <vector>
#include <functional>
#include "../Application.h"
#include "DebugConfig.h"

#include "imGui/imgui.h"
#include "imgui/imgui_impl_dx11.h"
#include "imgui/imgui_impl_win32.h"

// デバッグ UI（ImGui）
//   USE_DEBUG_UI が 0（Release）のときは、すべての関数が何もしない。
//   ImGui のコンテキストも作らないので、ImGui の描画・入力・imgui.ini の作成は一切行われない。
class DebugUI {
    static std::vector<std::function<void(void)>> m_debugfunction;
public:
    // デバッグ UI が有効か（Debug で true、Release で false）
    static constexpr bool IsEnabled() { return USE_DEBUG_UI != 0; }

    static void Init(ID3D11Device* device, ID3D11DeviceContext* context);

    // デバッグ表示関数の登録
    static void RedistDebugFunction(std::function<void(void)> f);

    static void Render();

    // 画面の外にある ImGui のパネルを、画面の中へ戻すように頼む（次の Render の終わりに行う）。
    //   起動して最初のフレームでも 1 回行う（前回の位置が、今はないモニターの上だった場合など）
    static void RequestBringPanelsOnScreen();

    static void DisposeUI();
};

