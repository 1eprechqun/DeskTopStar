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
#include	"system/ui/UIRenderer.h"
#include	"system/ui/UICanvas.h"
#if USE_DEBUG_UI
#include	"system/imgui/imgui.h"
#include	"system/ui/UIButton.h"
#include	"system/ui/UISlider.h"
#include	"system/ui/UIPanel.h"
#include	"system/ui/UIDebugEditor.h"
#endif

namespace
{
	// メインウィンドウの描画先（スワップチェーン等）
	// ※ 今はメインウィンドウ 1 枚分だけ。ウィンドウ管理を作る工程でウィンドウごとに持つ形へ移す
	std::unique_ptr<CRenderTarget> g_mainTarget;

	// メインウィンドウの自前 UI
	// ※ 今はメインウィンドウ 1 枚分だけ。ウィンドウ管理を作る工程でウィンドウごとに持つ形へ移す
	std::unique_ptr<UICanvas> g_mainCanvas;

	// 自前 UI の配置・カーソルの判定を行って描く（3D の描画の後、デバッグ UI の前に呼ぶ）
	void UpdateAndDrawUI(const CWindow& window, CRenderTarget& target, UICanvas& canvas)
	{
		// カーソルの位置は今の位置を使う（読み戻しの結果を待たない）
		POINT cursor{};
		GetCursorPos(&cursor);
		ScreenToClient(window.GetHWnd(), &cursor);
		const bool inside = cursor.x >= 0 && cursor.y >= 0 &&
			cursor.x < static_cast<LONG>(target.GetWidth()) && cursor.y < static_cast<LONG>(target.GetHeight());

		canvas.Update(static_cast<float>(cursor.x), static_cast<float>(cursor.y), inside,
			static_cast<float>(target.GetWidth()), static_cast<float>(target.GetHeight()));
		canvas.Draw();
	}

	// ウィンドウの大きさが変わっていたら、描画先（スワップチェーン）を合わせる。
	//   ウィンドウ側（WM_SIZE）では描画先に触らず、描画の直前にまとめて合わせる。
	//   こうすると描画の途中でバックバッファが作り直されることがない。
	void SyncTargetSize(const CWindow& window, CRenderTarget& target)
	{
		if (window.GetWidth() != target.GetWidth() || window.GetHeight() != target.GetHeight())
		{
			target.Resize(window.GetWidth(), window.GetHeight());
		}
	}

#if USE_DEBUG_UI
	// 右クリックを受け取れたかの確認用（簡易設定 UI を作るときに、それを開く処理に置き換える）。
	int   g_rightClickCount = 0;
	POINT g_lastRightClick{};

	// 自前 UI の確認用の部品（Debug のみ。メインウィンドウのボタンを作るときに取り除く）
	int             g_testClickCount  = 0;
	float           g_testSliderValue = 0.5f;
	UIToggleButton* g_testPinToggle   = nullptr;
	UIToggleButton* g_testLockToggle  = nullptr;

	// 確認用の部品を作る：左上のパネルに、ボタン・切り替えボタン 2 つ・無効のボタン・スライダー
	void BuildTestUI(UICanvas& canvas)
	{
		constexpr float kMargin  = 8.0f;                    // パネルの縁と部品の間
		constexpr float kSpacing = 8.0f;                    // 部品どうしの間
		constexpr float kButton  = UIStyle::kButtonSize;
		constexpr float kSliderH = 20.0f;
		constexpr int   kButtonCount = 4;
		constexpr float kPanelW = kMargin * 2.0f + kButton * kButtonCount + kSpacing * (kButtonCount - 1);
		constexpr float kPanelH = kMargin * 2.0f + kButton + kSpacing + kSliderH;

		auto* panel = canvas.AddChild<UIPanel>();
		panel->SetName("TestPanel");
		panel->SetAnchor(UIAnchor::TopLeft);
		panel->SetOffset(16.0f, 16.0f);
		panel->SetSize(kPanelW, kPanelH);

		const auto buttonX = [&](int index) { return kMargin + (kButton + kSpacing) * static_cast<float>(index); };

		// 押した回数を数えるボタン
		auto* counter = panel->AddChild<UIButton>();
		counter->SetName("TestCounter");
		counter->SetOffset(buttonX(0), kMargin);
		counter->SetIcon("assets/texture/Option.png");
		counter->SetOnClick([]() { ++g_testClickCount; });

		// ピンの切り替え
		g_testPinToggle = panel->AddChild<UIToggleButton>();
		g_testPinToggle->SetName("TestPin");
		g_testPinToggle->SetOffset(buttonX(1), kMargin);
		g_testPinToggle->SetIcon("assets/texture/WindowLock.png");
		g_testPinToggle->SetOnChanged([](bool on)
		{
			if (CWindow* window = Application::GetMainWindow()) { window->SetPinned(on); }
		});

		// 位置ロックの切り替え
		g_testLockToggle = panel->AddChild<UIToggleButton>();
		g_testLockToggle->SetName("TestLock");
		g_testLockToggle->SetOffset(buttonX(2), kMargin);
		g_testLockToggle->SetIcon("assets/texture/PosLock.png");
		g_testLockToggle->SetOnChanged([](bool on)
		{
			if (CWindow* window = Application::GetMainWindow()) { window->SetPositionLocked(on); }
		});

		// 無効のボタン（見た目の確認用。押しても何も起きない）
		auto* disabled = panel->AddChild<UIButton>();
		disabled->SetName("TestDisabled");
		disabled->SetOffset(buttonX(3), kMargin);
		disabled->SetIcon("assets/texture/Close.png");
		disabled->SetEnabled(false);

		// スライダー
		auto* slider = panel->AddChild<UISlider>();
		slider->SetName("TestSlider");
		slider->SetOffset(kMargin, kMargin + kButton + kSpacing);
		slider->SetSize(kPanelW - kMargin * 2.0f, kSliderH);
		slider->SetValue(g_testSliderValue);
		slider->SetOnChanged([](float value) { g_testSliderValue = value; });
	}

	// 確認用の切り替えボタンを、ウィンドウの実際の状態に合わせる（ImGui のパネルから変えた場合のため）
	void SyncTestUI(const CWindow& window)
	{
		if (g_testPinToggle)  { g_testPinToggle->SetOn(window.IsPinned()); }
		if (g_testLockToggle) { g_testLockToggle->SetOn(window.IsPositionLocked()); }
	}

	// ウィンドウの確認用パネル（Debug のみ）：全体モード・ピン・大きさ・クリックの通し方・ドラッグなどを試す。
	//   ※ このファイルは Shift_JIS なので、ImGui に渡す文字列は英語にしてある
	void DebugWindowPanel()
	{
		CWindow* window = Application::GetMainWindow();
		if (window == nullptr || !window->IsAlive())
		{
			return;
		}

		ImGui::SetNextWindowPos(ImVec2(450.0f, 120.0f), ImGuiCond_FirstUseEver);
		ImGui::Begin("Window Debug");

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

		// ---- 描画部分の判定とクリックの通し方 ----
		ImGui::Separator();
		ImGui::Text("Hit test / click-through");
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

		// ---- ドラッグでの移動と右クリック ----
		ImGui::Separator();
		ImGui::Text("Drag / right-click");
		bool locked = window->IsPositionLocked();
		if (ImGui::Checkbox("Position lock", &locked)) { window->SetPositionLocked(locked); }
		ImGui::Text("Dragging    : %s", window->IsDragging() ? "yes" : "no");
		ImGui::Text("Right-click : %d times  last (%ld, %ld)",
			g_rightClickCount, g_lastRightClick.x, g_lastRightClick.y);

		// ---- 自前 UI の確認 ----
		ImGui::Separator();
		ImGui::Text("Custom UI test");
		ImGui::Text("Button clicks : %d", g_testClickCount);
		ImGui::Text("Slider value  : %.3f", g_testSliderValue);
		ImGui::Text("UI capturing  : %s", (g_mainCanvas && g_mainCanvas->IsCapturing()) ? "yes" : "no");

		// ---- 閉じる（枠がないため、メインウィンドウの閉じるボタンができるまでの代わり）----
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

	// 自前 UI の初期化（メインウィンドウの UI を作って、マウスの入力を渡すようにする）
	if (!UIRenderer::Init())
	{
		throw std::runtime_error("Failed to initialize UI renderer.");
	}
	g_mainCanvas = std::make_unique<UICanvas>();
	if (CWindow* window = Application::GetMainWindow())
	{
		window->SetUICanvas(g_mainCanvas.get());
	}

#if USE_DEBUG_UI
	DebugUI::RedistDebugFunction([]() { DebugWindowPanel(); });
	DebugUI::RedistDebugFunction([]() { UIDebugEditor::DrawPanel(); });   // UI の色の調整（Alt+左クリックで選ぶ）
	BuildTestUI(*g_mainCanvas);

	// 右クリックを受け取れたかを確認する（簡易設定 UI を作るときに、それを開く処理に置き換える）。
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

	// 自前 UI の描画（3D の上、デバッグ UI の下に重ねる）
	if (const CWindow* window = Application::GetMainWindow(); window && window->IsAlive() && g_mainCanvas)
	{
#if USE_DEBUG_UI
		SyncTestUI(*window);
#endif
		UpdateAndDrawUI(*window, *g_mainTarget, *g_mainCanvas);
	}

	// デバッグUIの描画
	DebugUI::Render();

	// レンダリング後処理
	Renderer::End(*g_mainTarget);

	// 読み戻したカーソル位置の画素から、クリックを受け取るか下へ通すかを切り替える。
	//   ※ ウィンドウ管理を作るときにそのループへ移し、ウィンドウごとに行う。
	if (CWindow* window = Application::GetMainWindow(); window && window->IsAlive())
	{
		window->UpdateHitTest(g_mainTarget->IsCursorInside(), g_mainTarget->GetCursorAlpha());
	}
}

void gamedispose() 
{
	// 自前 UI の終了処理（ウィンドウから外してから破棄する。画像などはデバイスより先に解放する）
	if (CWindow* window = Application::GetMainWindow())
	{
		window->SetUICanvas(nullptr);
	}
#if USE_DEBUG_UI
	g_testPinToggle  = nullptr;
	g_testLockToggle = nullptr;
	if (g_mainCanvas)
	{
		UIDebugEditor::OnCanvasDestroyed(*g_mainCanvas);
	}
#endif
	g_mainCanvas.reset();
	UIRenderer::Dispose();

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