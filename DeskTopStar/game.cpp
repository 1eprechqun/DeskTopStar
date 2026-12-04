#include	<iostream>
#include	<cmath>
#include	<cstdint>
#include	<memory>
#include	<stdexcept>
#include	"application.h"
#include	"system/renderer.h"
#include	"system/CRenderTarget.h"
#include    "system/DebugUI.h"
#include    "system/CDirectInput.h"
#include	"system/WindowManager.h"
#include	"system/SceneContent.h"
#include	"fpscontrol.h"
#include	"system/inputmanager.h"
#include	"system/DebugConfig.h"
#include	"system/WindowSizeConfig.h"
#include	"system/UserSettings.h"
#include	"system/ui/UIRenderer.h"
#include	"system/ui/UICanvas.h"
#include	"system/ui/UIButton.h"
#include	"system/ui/UIHoverGroup.h"
#include	"system/ui/UIOverrides.h"
#if USE_DEBUG_UI
#include	"system/imgui/imgui.h"
#include	"system/ui/UISlider.h"
#include	"system/ui/UIPanel.h"
#include	"system/ui/UIDebugEditor.h"
#include	"system/WindowSizeDebugPanel.h"
#include	"system/DeveloperSettings.h"
#endif

namespace
{
	// メインウィンドウの右上のボタン（設定・閉じる）のまとまり。
	//   持ち主はメインウィンドウの自前 UI（UICanvas。WindowManager がウィンドウごとに持つ）
	UIHoverGroup* g_mainButtons = nullptr;

#if USE_DEBUG_UI
	int g_settingsClickCount = 0;   // 設定ボタンを押した回数（確認用）
#endif

	// 設定ボタンを押したとき
	void OnSettingsButton()
	{
		// 本設定画面への切り替えは、設定 UI を作る工程で行う
#if USE_DEBUG_UI
		++g_settingsClickCount;
#endif
	}

	// メインウィンドウの右上のボタン（設定・閉じる）を作る。
	//   メインウィンドウでは常に表示する（隠さない）
	void BuildMainButtons(UICanvas& canvas)
	{
		constexpr float kMargin  = 8.0f;                    // ウィンドウの縁とボタンの間
		constexpr float kSpacing = 8.0f;                    // ボタンどうしの間
		constexpr float kButton  = UIStyle::kButtonSize;

		g_mainButtons = canvas.AddChild<UIHoverGroup>();
		g_mainButtons->SetName("MainButtons");
		g_mainButtons->SetAlwaysVisible(true);   // メインウィンドウでは隠さない
		g_mainButtons->SetAnchor(UIAnchor::TopRight);
		g_mainButtons->SetOffset(-kMargin, kMargin);
		g_mainButtons->SetSize(kButton * 2.0f + kSpacing, kButton);

		// 設定（左）
		auto* settings = g_mainButtons->AddChild<UIButton>();
		settings->SetName("MainSettings");
		settings->SetOffset(0.0f, 0.0f);
		settings->SetIcon("assets/texture/Option.png");
		settings->SetOnClick([]() { OnSettingsButton(); });

		// 閉じる（右端）：メインウィンドウを閉じるとアプリが終わる
		auto* close = g_mainButtons->AddChild<UIButton>();
		close->SetName("MainClose");
		close->SetOffset(kButton + kSpacing, 0.0f);
		close->SetIcon("assets/texture/Close.png");
		close->SetOnClick([]()
		{
			if (CWindow* window = Application::GetMainWindow(); window && window->IsAlive())
			{
				PostMessage(window->GetHWnd(), WM_CLOSE, 0, 0);
			}
		});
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
	UISlider*       g_testSlider      = nullptr;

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
		// スライダー：メインウィンドウの大きさ（0～100%）。離したときに大きさを変える
		//   （ドラッグ中に変えると、上端・横の中心を基準に左端が動き、スライダーの位置がずれて値が揺れるため）
		g_testSlider = panel->AddChild<UISlider>();
		g_testSlider->SetName("TestSlider");
		g_testSlider->SetOffset(kMargin, kMargin + kButton + kSpacing);
		g_testSlider->SetSize(kPanelW - kMargin * 2.0f, kSliderH);
		g_testSlider->SetValue(WindowSizeConfig::GetPercent(Application::kMainWindowType) / 100.0f);
		g_testSliderValue = g_testSlider->GetValue();
		g_testSlider->SetOnChanged([](float value) { g_testSliderValue = value; });
		g_testSlider->SetOnReleased([](float value)
		{
			if (CWindow* window = Application::GetMainWindow(); window && window->IsAlive())
			{
				WindowSizeConfig::SetPercent(window->GetTypeName(), value * 100.0f);
				WindowSizeConfig::ApplyTo(*window);
				UserSettings::SaveIfChanged();   // ユーザー用の設定へ保存する
			}
		});
	}

	// 確認用の切り替えボタンを、ウィンドウの実際の状態に合わせる（ImGui のパネルから変えた場合のため）
	void SyncTestUI(const CWindow& window)
	{
		if (g_testPinToggle)  { g_testPinToggle->SetOn(window.IsPinned()); }
		if (g_testLockToggle) { g_testLockToggle->SetOn(window.IsPositionLocked()); }

		// スライダーは操作していない間だけ、大きさの設定に合わせる（ImGui のパネルから変えた場合のため）
		if (g_testSlider && !g_testSlider->IsPressed())
		{
			g_testSlider->SetValue(WindowSizeConfig::GetPercent(window.GetTypeName()) / 100.0f);
			g_testSliderValue = g_testSlider->GetValue();
		}
	}

	// 中身の差し替えの確認用の中身（Debug のみ）：真ん中に色の変わる板を描くだけ。
	//   メインウィンドウのモデル表示の上に一時的に載せ、外すと元のモデル表示に戻る
	class DebugTestContent : public IWindowContent
	{
	public:
		void OnAttach(CWindow& window) override { m_Window = &window; }
		void OnDetach() override { m_Window = nullptr; }

		void Update(uint64_t deltaTime) override
		{
			// 経過時間（マイクロ秒）を秒にして足す。動いていることが分かるように色を変える
			m_Seconds += static_cast<float>(deltaTime) / 1000000.0f;
			++m_Frames;
		}

		void Draw(uint64_t /*deltaTime*/) override
		{
			const float w    = static_cast<float>(Renderer::GetTargetWidth());
			const float h    = static_cast<float>(Renderer::GetTargetHeight());
			const float wave = 0.5f + 0.5f * std::sin(m_Seconds * 2.0f);

			UIRenderer::Begin();
			UIRenderer::DrawNineSlice(UIRenderer::GetTexture(UIStyle::kBoxTexture),
				UIRect{ w * 0.25f, h * 0.25f, w * 0.5f, h * 0.5f },
				UIStyle::kBoxTextureCorner, 32.0f,
				Color(0.4f + 0.4f * wave, 0.7f, 1.0f - 0.4f * wave, 0.9f));
			UIRenderer::End();
		}

		void DrawDebugUI() override
		{
			ImGui::SetNextWindowPos(ImVec2(450.0f, 40.0f), ImGuiCond_FirstUseEver);
			ImGui::Begin("Test Content");
			ImGui::Text("Frames : %d", m_Frames);
			if (ImGui::Button("Restore (pop)") && m_Window != nullptr)
			{
				WindowManager::PopContent(m_Window);
			}
			ImGui::End();
		}

		const char* GetContentName() const override { return "DebugTestContent"; }

	private:
		CWindow* m_Window  = nullptr;   // 載せているウィンドウ
		float    m_Seconds = 0.0f;      // 載せてからの時間（隠れている間は進まない）
		int      m_Frames  = 0;         // 更新した回数
	};

	// ウィンドウの確認用パネル（Debug のみ）：全体モード・ピン・大きさ・クリックの通し方・ドラッグなどを試す。
	//   ※ このファイルは Shift_JIS なので、ImGui に渡す文字列は英語にしてある
	void DebugWindowPanel()
	{
		CWindow* window = Application::GetMainWindow();
		const CRenderTarget* target = WindowManager::GetRenderTarget(window);
		if (window == nullptr || !window->IsAlive() || target == nullptr)
		{
			return;
		}

		ImGui::SetNextWindowPos(ImVec2(450.0f, 120.0f), ImGuiCond_FirstUseEver);
		ImGui::Begin("Window Debug");

		// ---- 全体モード（全ウィンドウへ適用される） ----
		const bool topmostMode = (WindowManager::GetDisplayMode() == DisplayMode::Topmost);
		ImGui::Text("Display mode");
		if (ImGui::RadioButton("Topmost", topmostMode))   { WindowManager::SetDisplayMode(DisplayMode::Topmost); }
		ImGui::SameLine();
		if (ImGui::RadioButton("Windowed", !topmostMode)) { WindowManager::SetDisplayMode(DisplayMode::Windowed); }

		// ---- ウィンドウの数と、メインウィンドウの中身 ----
		const IWindowContent* content = WindowManager::GetContent(window);
		ImGui::Text("Windows : %d", static_cast<int>(WindowManager::GetWindowCount()));
		ImGui::Text("Content : %s (depth %d)", content ? content->GetContentName() : "(none)",
			static_cast<int>(WindowManager::GetContentDepth(window)));
		if (ImGui::Button("Push test content")) { WindowManager::PushContent(window, std::make_unique<DebugTestContent>()); }
		ImGui::SameLine();
		if (ImGui::Button("Pop content"))       { WindowManager::PopContent(window); }

		// ---- ピン ----
		bool pinned = window->IsPinned();
		if (ImGui::Checkbox("Pin", &pinned)) { window->SetPinned(pinned); }
		ImGui::Text("Topmost now: %s", window->IsTopmostEffective() ? "yes" : "no");

		// ---- 大きさの変更 ----
		ImGui::Separator();
		ImGui::Text("Client : %u x %u", window->GetWidth(), window->GetHeight());
		ImGui::Text("Target : %u x %u", target->GetWidth(), target->GetHeight());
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
		const POINT cursor = target->GetCursorClientPos();
		ImGui::Text("Cursor : %ld, %ld (%s)", cursor.x, cursor.y,
			target->IsCursorInside() ? "inside" : "outside");
		ImGui::Text("Alpha  : %.3f", target->GetCursorAlpha());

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
		ImGui::Text("Slider value  : %.1f %% (size)", g_testSliderValue * 100.0f);
		const UICanvas* canvas = WindowManager::GetCanvas(window);
		ImGui::Text("UI capturing  : %s", (canvas && canvas->IsCapturing()) ? "yes" : "no");

		// ---- メインウィンドウのボタン ----
		ImGui::Separator();
		ImGui::Text("Main buttons    : %s", (g_mainButtons && g_mainButtons->IsVisible()) ? "shown" : "hidden");
		ImGui::Text("Settings clicks : %d", g_settingsClickCount);

		ImGui::End();
	}
#endif
}

void gameinit() 
{
	// レンダラの初期化    
	Renderer::Init();

	// ウィンドウの描画先を作成（生成済みのウィンドウ＝メインウィンドウの分。これより後に生成したウィンドウは、生成時に作られる）
	if (!WindowManager::CreateRenderTargets())
	{
		throw std::runtime_error("Failed to create render targets.");
	}

	// DirectInputの初期化
	CDirectInput::GetInstance().Init(Application::GetHInstance(), 
		Application::GetWindow(),
		Application::GetWidth(),
		Application::GetHeight());

	// デバッグUIの初期化
	DebugUI::Init(Renderer::GetDevice(), Renderer::GetDeviceContext());

	// 自前 UI の初期化（UI はウィンドウを生成したときに WindowManager が作っている。メインウィンドウの UI にボタンを作る）
	if (!UIRenderer::Init())
	{
		throw std::runtime_error("Failed to initialize UI renderer.");
	}
	CWindow*  mainWindow = Application::GetMainWindow();
	UICanvas* mainCanvas = WindowManager::GetCanvas(mainWindow);
	if (mainCanvas == nullptr)
	{
		throw std::runtime_error("Main window has no UI canvas.");
	}
	BuildMainButtons(*mainCanvas);
	WindowManager::SetHoverGroup(mainWindow, g_mainButtons);

#if USE_DEBUG_UI
	DebugUI::RedistDebugFunction([]() { DebugWindowPanel(); });
	DebugUI::RedistDebugFunction([]() { UIDebugEditor::DrawPanel(); });   // UI の調整（Alt+左クリックで選ぶ・Alt+左ドラッグで動かす）
	DebugUI::RedistDebugFunction([]() { WindowSizeDebugPanel::Draw(Application::GetMainWindow()); });   // 大きさの設定の編集
	DebugUI::RedistDebugFunction([]() { WindowManager::DrawDebugUI(); });   // 各ウィンドウの中身のパネル（表示中の中身だけ）
	BuildTestUI(*mainCanvas);

	// 右クリックを受け取れたかを確認する（簡易設定 UI を作るときに、それを開く処理に置き換える）。
	mainWindow->SetOnRightClick([](int x, int y)
	{
		++g_rightClickCount;
		g_lastRightClick = { x, y };
	});
#endif

	// 開発者用の設定ファイルの UI の調整（位置・大きさ・色）を、組み立てた UI へ入れる
	UIOverrides::Attach(*mainCanvas);

#if USE_DEBUG_UI
	// 開発者用の設定ファイルを Revert したら、ウィンドウの大きさも計算し直す
	DeveloperSettings::SetOnReverted([]()
	{
		if (CWindow* window = Application::GetMainWindow(); window && window->IsAlive())
		{
			WindowSizeConfig::ApplyTo(*window);
		}
	});
#endif

	// メインウィンドウの中身：モデル表示のシーン（実際に載せるのは最初の更新の頭）
	WindowManager::SetContent(mainWindow, std::make_unique<SceneContent>("MymodelScene"));
}

void gameupdate(uint64_t deltatime)
{

	CInputManager::GetInstance().Update();

#if USE_DEBUG_UI
	// 確認用の部品を、ウィンドウの実際の状態に合わせる（ImGui のパネルから変えた場合のため）
	if (const CWindow* window = Application::GetMainWindow(); window && window->IsAlive())
	{
		SyncTestUI(*window);
	}
#endif

	// 全ウィンドウの中身の更新（予約した中身の入れ替えもここで行う）
	WindowManager::Update(deltatime);
}

void gamedraw(uint64_t deltatime) 
{
	// 全ウィンドウの描画
	//   ウィンドウごとに：大きさ合わせ → 中身 → 自前 UI → デバッグ UI → Present → クリックの判定
	WindowManager::Draw(deltatime);
}

void gamedispose() 
{
	// 部品への参照を消す（部品は自前 UI と一緒に破棄される）
#if USE_DEBUG_UI
	g_testPinToggle  = nullptr;
	g_testLockToggle = nullptr;
	g_testSlider     = nullptr;
#endif
	g_mainButtons = nullptr;

	// 全ウィンドウの中身を外し、自前 UI を破棄する（画像などはデバイスより先に解放する）
	WindowManager::DisposeContentsAndUI();
	UIRenderer::Dispose();

	// デバッグUIの終了処理
	DebugUI::DisposeUI();

	// 全ウィンドウの描画先を破棄（デバイスより先に解放する）
	WindowManager::DisposeRenderTargets();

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