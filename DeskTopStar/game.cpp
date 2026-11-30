#include	<iostream>
#include	<cstdint>
#include	<memory>
#include	<stdexcept>
#include	"application.h"
#include	"system/renderer.h"
#include	"system/CRenderTarget.h"
#include    "system/DebugUI.h"
#include    "system/CDirectInput.h"
#include	"system/scenemanager.h"
#include	"fpscontrol.h"
#include	"system/inputmanager.h"
#include	"system/DebugConfig.h"
#if USE_DEBUG_UI
#include	"system/imgui/imgui.h"
#endif

namespace
{
	// メインウィンドウの描画先（スワップチェーン等）
	// ※ 今はメインウィンドウ 1 枚分だけ。ウィンドウ管理を作る工程でウィンドウごとに持つ形へ移す
	std::unique_ptr<CRenderTarget> g_mainTarget;

	// ウィンドウの大きさが変わっていたら、描画先（スワップチェーン）を合わせる.
	//   ウィンドウ側（WM_SIZE）では描画先に触らず、描画の直前にまとめて合わせる.
	//   こうすると描画の途中でバックバッファが作り直されることがない.
	void SyncTargetSize(const CWindow& window, CRenderTarget& target)
	{
		if (window.GetWidth() != target.GetWidth() || window.GetHeight() != target.GetHeight())
		{
			target.Resize(window.GetWidth(), window.GetHeight());
		}
	}

#if USE_DEBUG_UI
	// 右クリックを受け取れたかの確認用（手順7-4。手順11で簡易設定 UI を開く処理に置き換える）
	int   g_rightClickCount = 0;
	POINT g_lastRightClick{};

	// 手順6の確認用パネル（Debug のみ）：全体モード・ピン・大きさの変更を試す
	//   ※ このファイルは Shift_JIS なので、ImGui に渡す文字列は英語にしてある
	void DebugWindowPanel()
	{
		CWindow* window = Application::GetMainWindow();
		if (window == nullptr || !window->IsAlive())
		{
			return;
		}

		ImGui::SetNextWindowPos(ImVec2(450.0f, 120.0f), ImGuiCond_FirstUseEver);
		ImGui::Begin("Window (step6)");

		// ---- 全体モード ----
		const bool topmostMode = (Application::GetDisplayMode() == DisplayMode::Topmost);
		ImGui::Text("Display mode");
		if (ImGui::RadioButton("Topmost", topmostMode))   { Application::SetDisplayMode(DisplayMode::Topmost); }
		ImGui::SameLine();
		if (ImGui::RadioButton("Windowed", !topmostMode)) { Application::SetDisplayMode(DisplayMode::Windowed); }

		// ---- ピン ----
		bool pinned = window->IsPinned();
		if (ImGui::Checkbox("Pin", &pinned)) { window->SetPinned(pinned); }
		ImGui::Text("Topmost now: %s", window->IsTopmostEffective() ? "yes" : "no");

		// ---- 大きさの変更 ----
		ImGui::Separator();
		ImGui::Text("Client : %u x %u", window->GetWidth(), window->GetHeight());
		ImGui::Text("Target : %u x %u", g_mainTarget->GetWidth(), g_mainTarget->GetHeight());
		static int s_size[2] = { 960, 720 };
		ImGui::InputInt2("New size", s_size);
		if (ImGui::Button("Resize (top-center)"))
		{
			window->ResizeClient(static_cast<uint32_t>(s_size[0]), static_cast<uint32_t>(s_size[1]), ResizeAnchor::TopCenter);
		}
		ImGui::SameLine();
		if (ImGui::Button("Resize (top-left)"))
		{
			window->ResizeClient(static_cast<uint32_t>(s_size[0]), static_cast<uint32_t>(s_size[1]), ResizeAnchor::TopLeft);
		}

		// ---- 手順7-2/7-3：描画部分の判定とクリックの通し方 ----
		ImGui::Separator();
		ImGui::Text("Hit test / click-through (step7)");
		const POINT cursor = g_mainTarget->GetCursorClientPos();
		ImGui::Text("Cursor : %ld, %ld (%s)", cursor.x, cursor.y,
			g_mainTarget->IsCursorInside() ? "inside" : "outside");
		ImGui::Text("Alpha  : %.3f", g_mainTarget->GetCursorAlpha());

		float threshold = window->GetHitAlphaThreshold();
		if (ImGui::SliderFloat("Alpha threshold", &threshold, 0.01f, 1.0f, "%.2f"))
		{
			window->SetHitAlphaThreshold(threshold);
		}

		const bool onDrawn = window->IsCursorOnDrawn();
		ImGui::TextColored(onDrawn ? ImVec4(0.3f, 1.0f, 0.3f, 1.0f) : ImVec4(1.0f, 0.5f, 0.5f, 1.0f),
			"On drawn part: %s", onDrawn ? "YES" : "no");

		// 自動切り替えを止めると、常にクリックを受け取る（Debug での確認用）
		bool autoClickThrough = window->IsAutoClickThrough();
		if (ImGui::Checkbox("Auto click-through", &autoClickThrough))
		{
			window->SetAutoClickThrough(autoClickThrough);
		}

		// 実際にウィンドウに付いている拡張スタイル（確認用）
		const LONG_PTR ex = GetWindowLongPtr(window->GetHWnd(), GWL_EXSTYLE);
		ImGui::Text("ExStyle  LAYERED:%s  TRANSPARENT:%s",
			(ex & WS_EX_LAYERED) ? "on" : "off",
			(ex & WS_EX_TRANSPARENT) ? "on" : "off");

		// ---- 手順7-4：ドラッグでの移動と右クリック ----
		ImGui::Separator();
		ImGui::Text("Drag / right-click (step7-4)");
		bool locked = window->IsPositionLocked();
		if (ImGui::Checkbox("Position lock", &locked)) { window->SetPositionLocked(locked); }
		ImGui::Text("Dragging    : %s", window->IsDragging() ? "yes" : "no");
		ImGui::Text("Right-click : %d times  last (%ld, %ld)",
			g_rightClickCount, g_lastRightClick.x, g_lastRightClick.y);

		// ---- 閉じる（枠がないため、手順7でボタンができるまでの代わり）----
		ImGui::Separator();
		if (ImGui::Button("Close window"))
		{
			PostMessage(window->GetHWnd(), WM_CLOSE, 0, 0);
		}

		ImGui::End();
	}
#endif
}

void gameinit() 
{
	// レンダラの初期化    
	Renderer::Init();

	// メインウィンドウの描画先を作成
	g_mainTarget = std::make_unique<CRenderTarget>();
	if (!g_mainTarget->Create(Application::GetWindow(), Application::GetWidth(), Application::GetHeight()))
	{
		throw std::runtime_error("Failed to create main render target.");
	}

	// DirectInputの初期化
	CDirectInput::GetInstance().Init(Application::GetHInstance(), 
		Application::GetWindow(),
		Application::GetWidth(),
		Application::GetHeight());

	// デバッグUIの初期化
	DebugUI::Init(Renderer::GetDevice(), Renderer::GetDeviceContext());
#if USE_DEBUG_UI
	DebugUI::RedistDebugFunction([]() { DebugWindowPanel(); });

	// 右クリックを受け取れたかを確認する（手順7-4。手順11で簡易設定 UI を開く処理に置き換える）
	if (CWindow* window = Application::GetMainWindow())
	{
		window->SetOnRightClick([](int x, int y)
		{
			++g_rightClickCount;
			g_lastRightClick = { x, y };
		});
	}
#endif

	// シーンマネージャの初期化
	SceneManager::Init();

	//　シーン選択
	SceneManager::SetCurrentScene("MymodelScene");

}

void gameupdate(uint64_t deltatime)
{

	CInputManager::GetInstance().Update();

		// シーンマネージャの更新
	SceneManager::Update(deltatime);
}

void gamedraw(uint64_t deltatime) 
{
	// ウィンドウの大きさが変わっていたら描画先を合わせる（Begin より前に行う）
	if (const CWindow* window = Application::GetMainWindow(); window && window->IsAlive())
	{
		SyncTargetSize(*window, *g_mainTarget);
	}

	// レンダリング前処理
	Renderer::Begin(*g_mainTarget);

	// シーンマネージャの描画
	SceneManager::Draw(deltatime);

	// デバッグUIの描画
	DebugUI::Render();

	// レンダリング後処理
	Renderer::End(*g_mainTarget);

	// 読み戻したカーソル位置の画素から、クリックを受け取るか下へ通すかを切り替える（手順7-3）
	//   ※ 手順10でウィンドウ管理のループへ移し、ウィンドウごとに行う
	if (CWindow* window = Application::GetMainWindow(); window && window->IsAlive())
	{
		window->UpdateHitTest(g_mainTarget->IsCursorInside(), g_mainTarget->GetCursorAlpha());
	}
}

void gamedispose() 
{
	// デバッグUIの終了処理
	DebugUI::DisposeUI();

	// シーンマネージャの終了処理
	SceneManager::Dispose();

	// メインウィンドウの描画先を破棄（デバイスより先に解放する）
	g_mainTarget.reset();

	// レンダラの終了処理
	Renderer::Dispose();

}

void gameloop()
{
	// 60FPSで動かす
	static FPS fpsrate(65);

	// 前フレームからの経過時間を取得
	uint64_t delta_time = fpsrate.BeginFrame();

//	std::cout << delta_time << std::endl;

	// 更新処理
	gameupdate(delta_time);

	// 描画処理
	gamedraw(delta_time);

	// 60FPSになるように待機
	fpsrate.EndFrame();
}