#include "DebugUI.h"

#if USE_DEBUG_UI
#include "imgui/imgui_internal.h"   // パネルの一覧とドッキングの情報（画面の外のパネルを戻すのに使う）
#endif

std::vector<std::function<void(void)>> DebugUI::m_debugfunction;

#if USE_DEBUG_UI
namespace
{
    bool g_bringOnScreenRequested = true;   // 画面の外のパネルを戻すか（起動して最初のフレームで 1 回行う）
    int  g_lastMovedCount         = -1;     // 最後に戻したパネルの数（まだ行っていなければ -1）

    // パネル（左上 pos・大きさ size）のタイトルバーが、どのモニターの作業領域にも十分に入っていないか。
    //   タイトルバーが見えていれば、つかんで動かせるのでそのままにする
    bool IsTitleBarOffScreen(const ImVec2& pos, const ImVec2& size)
    {
        const ImGuiPlatformIO& platformIO = ImGui::GetPlatformIO();
        if (platformIO.Monitors.empty())
        {
            return false;   // モニターが分からないときは動かさない
        }

        constexpr float kMinVisibleWidth = 40.0f;   // 横にこれだけ見えていれば画面の中とみなす
        const float     titleHeight      = ImGui::GetFrameHeight();
        for (const ImGuiPlatformMonitor& monitor : platformIO.Monitors)
        {
            const float left   = ImMax(pos.x, monitor.WorkPos.x);
            const float right  = ImMin(pos.x + size.x, monitor.WorkPos.x + monitor.WorkSize.x);
            const float top    = ImMax(pos.y, monitor.WorkPos.y);
            const float bottom = ImMin(pos.y + titleHeight, monitor.WorkPos.y + monitor.WorkSize.y);
            if (right - left >= kMinVisibleWidth && bottom - top >= titleHeight * 0.5f)
            {
                return false;
            }
        }
        return true;
    }

    // 画面の外にあるパネルを、メインウィンドウの左上から少しずつずらして並べ直す。戻したパネルの数を返す。
    //   今のフレームで出しているパネルだけが対象（すべてのパネルの Begin が終わった後に呼ぶ）
    int BringPanelsOnScreenNow()
    {
        ImGuiContext&        g            = *GImGui;
        const ImGuiViewport* mainViewport = ImGui::GetMainViewport();
        constexpr float      kStart       = 16.0f;   // メインウィンドウの左上からの位置
        constexpr float      kStep        = 24.0f;   // 1 枚ごとにずらす量
        constexpr ImGuiWindowFlags kSkipFlags =
            ImGuiWindowFlags_ChildWindow | ImGuiWindowFlags_Tooltip | ImGuiWindowFlags_Popup | ImGuiWindowFlags_DockNodeHost;

        int moved = 0;
        const auto nextPos = [&]()
        {
            const float offset = kStart + kStep * static_cast<float>(moved);
            return ImVec2(mainViewport->WorkPos.x + offset, mainViewport->WorkPos.y + offset);
        };

        ImVector<ImGuiDockNode*> movedNodes;   // 同じドッキングのまとまりを二度動かさないように
        for (ImGuiWindow* window : g.Windows)
        {
            if (!window->Active || (window->Flags & kSkipFlags) != 0)
            {
                continue;   // 今は出していないパネル・パネルの中のウィジェット・ドッキングの土台
            }

            if (window->DockIsActive)
            {
                // ドッキングしているパネルは、まとまり（一番上のノード）ごと動かす
                ImGuiDockNode* root = ImGui::DockNodeGetRootNode(window->DockNode);
                if (!root->IsFloatingNode() || movedNodes.contains(root) || !IsTitleBarOffScreen(root->Pos, root->Size))
                {
                    continue;
                }
                movedNodes.push_back(root);
                const ImVec2 pos = nextPos();
                root->Pos = pos;
                if (root->HostWindow != nullptr)
                {
                    ImGui::SetWindowPos(root->HostWindow, pos);
                }
                ++moved;
                continue;
            }

            if (!IsTitleBarOffScreen(window->Pos, window->Size))
            {
                continue;
            }
            ImGui::SetWindowPos(window, nextPos());
            ImGui::SetWindowCollapsed(window, false);   // 折りたたまれていたら開く
            ++moved;
        }
        return moved;
    }
}
#endif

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
	io.ConfigViewportsNoTaskBarIcon = true;  // マルチビューポートのウィンドウをタスクバーに出さない。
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

void DebugUI::RequestBringPanelsOnScreen() {
#if USE_DEBUG_UI
    g_bringOnScreenRequested = true;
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

    // 画面の外にあるパネルを戻す（起動して最初のフレームでも 1 回行う）
    if (ImGui::Button("Bring panels on screen"))
    {
        g_bringOnScreenRequested = true;
    }
    if (g_lastMovedCount >= 0)
    {
        ImGui::SameLine();
        ImGui::Text("moved: %d", g_lastMovedCount);
    }

    ImGui::End();

    // デバッグ関数の実行
    for (auto& f : m_debugfunction)
    {
        f();
    }

    // 画面の外にあるパネルを戻す（すべてのパネルを出し終わった後に行う）
    if (g_bringOnScreenRequested)
    {
        g_bringOnScreenRequested = false;
        g_lastMovedCount = BringPanelsOnScreenNow();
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
