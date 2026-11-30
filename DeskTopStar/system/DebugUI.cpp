#include "DebugUI.h"

std::vector<std::function<void(void)>> DebugUI::m_debugfunction;

void DebugUI::Init(ID3D11Device* device, ID3D11DeviceContext* context) 
{
#if USE_DEBUG_UI
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;     // Enable Keyboard Controls
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;      // Enable Gamepad Controls
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;         // ドッキング（パネル同士をタブにまとめたり並べたりできる）。
    io.ConfigFlags |= ImGuiConfigFlags_ViewportsEnable;       // マルチビューポート（パネルをウィンドウの外へ出せる）。
    // ※ 2つのフラグはバックエンドの初期化（ImGui_ImplWin32_Init / ImGui_ImplDX11_Init）より前に設定する。

    // Setup Dear ImGui style
    ImGui::StyleColorsDark();
    //ImGui::StyleColorsLight();

    io.Fonts->Clear();

    ImFontConfig cfg;
    cfg.OversampleH = 2;
    cfg.OversampleV = 1;
    cfg.MergeMode = false;

    // メイリオ or Yu Gothic を推奨（Windows 11 標準搭載）
    io.Fonts->AddFontFromFileTTF(
        "C:\\Windows\\Fonts\\meiryo.ttc",
        18.0f,
        &cfg,
        io.Fonts->GetGlyphRangesJapanese()   // ← ここが重要
    );
    io.Fonts->Build();

    // Setup Platform/Renderer backends
    ImGui_ImplWin32_Init(Application::GetWindow());
    ImGui_ImplDX11_Init(device, context);
#else
    // Release：ImGui のコンテキストを作らない
    (void)device;
    (void)context;
#endif
}

void DebugUI::DisposeUI() {
#if USE_DEBUG_UI
    // Cleanup
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
#endif
    m_debugfunction.clear();
}

// デバッグ表示関数の登録
void DebugUI::RedistDebugFunction(std::function<void(void)> f) {
#if USE_DEBUG_UI
    m_debugfunction.push_back(std::move(f));
#else
    // Release：登録しない（デバッグ関数の中の ImGui 呼び出しが実行されないようにする）
    (void)f;
#endif
}

void DebugUI::Render() {
#if USE_DEBUG_UI
    // ImGuiの新しいフレームを開始
    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();

    // ウィンドウとデバッグ情報の描画
    ImGui::Begin("Debug Information");
    ImGuiIO& io = ImGui::GetIO();
    ImGui::Text("Application average %.3f ms/frame (%.1f FPS)", 1000.0f / io.Framerate, io.Framerate);

    ImGui::End();

    // デバッグ関数の実行
    for (auto& f : m_debugfunction)
    {
        f();
    }

    // フレームのレンダリングを完了
    ImGui::Render();
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

    // ウィンドウの外へ出したパネルを更新・描画する（マルチビューポート）。
    // 外のパネルを描くときに描画先（OMSetRenderTargets）とビューポートが差し替わるが、
    // Renderer::Begin が毎フレーム自分の描画先を設定し直すので、ここで元に戻す必要はない。
    if (io.ConfigFlags & ImGuiConfigFlags_ViewportsEnable)
    {
        ImGui::UpdatePlatformWindows();
        ImGui::RenderPlatformWindowsDefault();
    }
#endif
}
