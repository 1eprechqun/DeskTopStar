#include	<iostream>
#include	<cmath>
#include	<cstdint>
#include	<cstdio>
#include	<memory>
#include	<set>
#include	<stdexcept>
#include	"application.h"
#include	"system/renderer.h"
#include	"system/CRenderTarget.h"
#include    "system/DebugUI.h"
#include    "system/CDirectInput.h"
#include	"system/WindowManager.h"
#include	"system/SceneContent.h"
#include	"system/QuickSettingsMenu.h"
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
#include	"system/DebugWindowSelector.h"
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
	// 登録したウィンドウの開閉の確認用の登録名（Debug のみ）
	constexpr const char* kDebugPanelA = "DebugPanelA";
	constexpr const char* kDebugPanelB = "DebugPanelB";

	// 右クリックを受け取れたかの確認用（簡易設定 UI を作るときに、それを開く処理に置き換える）。
	//   全ウィンドウの右クリックを数え、最後に受け取ったウィンドウの種類名も覚えておく
	int         g_rightClickCount = 0;
	POINT       g_lastRightClick{};
	std::string g_lastRightClickType;

	// 自前 UI の確認用の部品（Debug のみ。メインウィンドウのボタンを作るときに取り除く）
	int             g_testClickCount  = 0;
	float           g_testSliderValue = 0.5f;
	UIToggleButton* g_testPinToggle   = nullptr;
	UIToggleButton* g_testLockToggle  = nullptr;
	UISlider*       g_testSlider      = nullptr;
	UIToggleButton* g_testOpenToggle  = nullptr;   // 登録したウィンドウ（パネル A）を開く・閉じる

	// 確認用の部品を作る：左上のパネルに、ボタン・切り替えボタン 2 つ・無効のボタン・開閉の切り替えボタン・スライダー
	void BuildTestUI(UICanvas& canvas)
	{
		constexpr float kMargin  = 8.0f;                    // パネルの縁と部品の間
		constexpr float kSpacing = 8.0f;                    // 部品どうしの間
		constexpr float kButton  = UIStyle::kButtonSize;
		constexpr float kSliderH = 20.0f;
		constexpr int   kButtonCount = 5;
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

		// 登録したウィンドウ（パネル A）を開く・閉じる。
		//   見た目のオン・オフは、開いているかに毎フレーム合わせる（開いた側で閉じられたらオフに戻る）
		g_testOpenToggle = panel->AddChild<UIToggleButton>();
		g_testOpenToggle->SetName("TestOpen");
		g_testOpenToggle->SetOffset(buttonX(4), kMargin);
		g_testOpenToggle->SetIcon("assets/texture/Option.png");
		g_testOpenToggle->SetOnChanged([](bool)
		{
			WindowManager::Toggle(kDebugPanelA, Application::GetMainWindow());
		});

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
		if (g_testOpenToggle) { g_testOpenToggle->SetOn(WindowManager::IsOpen(kDebugPanelA)); }

		// スライダーは操作していない間だけ、大きさの設定に合わせる（ImGui のパネルから変えた場合のため）
		if (g_testSlider && !g_testSlider->IsPressed())
		{
			g_testSlider->SetValue(WindowSizeConfig::GetPercent(window.GetTypeName()) / 100.0f);
			g_testSliderValue = g_testSlider->GetValue();
		}
	}

	// 確認用のウィンドウの種類名と大きさ（Debug のみ。開発者用の設定ファイルの Save で一緒に保存される）
	constexpr const char*    kDebugTestWindowType = "DebugTest";
	constexpr WindowSizeSpec kDebugTestWindowSize = { 160, 120, 960, 720, true };
	constexpr float          kDebugTestWindowDefaultPercent = 40.0f;

	// 確認用のウィンドウの生成の設定。生成元があれば、その左上から少しずらした位置に出す
	WindowCreateDesc MakeDebugTestWindowDesc(const CWindow* creator)
	{
		WindowCreateDesc desc{};
		desc.title    = TEXT("DeskTopStar Debug Test");
		desc.typeName = kDebugTestWindowType;
		if (creator != nullptr && creator->IsAlive())
		{
			RECT rc{};
			GetWindowRect(creator->GetHWnd(), &rc);
			desc.x = rc.left + 40;
			desc.y = rc.top + 40;
		}
		return desc;
	}

	// 確認用の中身（Debug のみ）：真ん中に色の変わる板を描くだけ。
	//   メインウィンドウのモデル表示の上に一時的に載せたり（外すと元のモデル表示に戻る）、
	//   確認用のウィンドウに載せたりする
	class DebugTestContent : public IWindowContent
	{
	public:
		DebugTestContent() : m_Id(AcquireId()) {}
		~DebugTestContent() override { s_UsedIds.erase(m_Id); }   // 破棄されたら番号を返す

		// 番号を持つのでコピーしない（コピーすると同じ番号を二重に返してしまう）
		DebugTestContent(const DebugTestContent&) = delete;
		DebugTestContent& operator=(const DebugTestContent&) = delete;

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
			if (m_Window == nullptr)
			{
				return;
			}

			// パネルの名前は中身ごとに分ける（同じ名前だと 1 つのパネルにまとまってしまう）
			char title[64];
			std::snprintf(title, sizeof(title), "Test Content #%d", m_Id);
			const float offset = 30.0f * static_cast<float>(m_Id % 8);
			ImGui::SetNextWindowPos(ImVec2(450.0f + offset, 40.0f + offset), ImGuiCond_FirstUseEver);
			ImGui::Begin(title);

			ImGui::Text("Window : %s%s", m_Window->GetTypeName().c_str(), m_Window->IsMain() ? " (main)" : "");
			ImGui::Text("Frames : %d", m_Frames);

			// このウィンドウのピンと位置ロック
			bool pinned = m_Window->IsPinned();
			if (ImGui::Checkbox("Pin", &pinned)) { m_Window->SetPinned(pinned); }
			ImGui::SameLine();
			bool locked = m_Window->IsPositionLocked();
			if (ImGui::Checkbox("Position lock", &locked)) { m_Window->SetPositionLocked(locked); }

			// このウィンドウを生成元にして、確認用のウィンドウを作る（ピンを引き継ぐかの確認）
			if (ImGui::Button("Create child window"))
			{
				WindowManager::RequestCreate(MakeDebugTestWindowDesc(m_Window), m_Window, std::make_unique<DebugTestContent>());
			}

			// このウィンドウを生成元にして、登録したウィンドウ（パネル B）を開く・閉じる
			//   （このウィンドウを閉じると、パネル B も一緒に閉じるかの確認）
			if (ImGui::Button("Toggle panel B"))
			{
				WindowManager::Toggle(kDebugPanelB, m_Window);
			}
			ImGui::SameLine();
			ImGui::Text("%s", WindowManager::IsOpen(kDebugPanelB) ? "open" : "closed");

			// 下に中身があるときは元に戻せる
			if (WindowManager::GetContentDepth(m_Window) > 1)
			{
				if (ImGui::Button("Restore (pop)")) { WindowManager::PopContent(m_Window); }
			}

			// メインウィンドウ以外は閉じられる
			if (!m_Window->IsMain())
			{
				if (ImGui::Button("Close window")) { WindowManager::RequestClose(m_Window); }
			}

			ImGui::End();
		}

		const char* GetContentName() const override { return "DebugTestContent"; }

	private:
		// 今ある確認用の中身が使っていない、一番小さい番号を返す（閉じた番号は次に使い回す）
		static int AcquireId()
		{
			int id = 1;
			while (s_UsedIds.count(id) != 0)
			{
				++id;
			}
			s_UsedIds.insert(id);
			return id;
		}

		static inline std::set<int> s_UsedIds;   // 今ある確認用の中身が使っている番号

		int      m_Id      = 0;         // パネルの名前に付ける番号
		CWindow* m_Window  = nullptr;   // 載せているウィンドウ
		float    m_Seconds = 0.0f;      // 載せてからの時間（隠れている間は進まない）
		int      m_Frames  = 0;         // 更新した回数
	};

	// ウィンドウの確認用パネル（Debug のみ）：全体モード・ピン・大きさ・クリックの通し方・ドラッグなどを試す。
	//   ※ このファイルは Shift_JIS なので、ImGui に渡す文字列は英語にしてある
	void DebugWindowPanel()
	{
		// 操作の対象は、選んでいるウィンドウ（最後にクリックしたウィンドウ。一覧からも選べる）
		CWindow* mainWindow = Application::GetMainWindow();
		CWindow* window     = WindowManager::GetSelectedWindow();
		const CRenderTarget* target = WindowManager::GetRenderTarget(window);
		if (mainWindow == nullptr || window == nullptr || !window->IsAlive() || target == nullptr)
		{
			return;
		}

		ImGui::SetNextWindowPos(ImVec2(450.0f, 120.0f), ImGuiCond_FirstUseEver);
		ImGui::Begin("Window Debug");

		// 画面の外にある ImGui のパネルを、メインウィンドウの左上へ戻す
		if (ImGui::Button("Bring panels on screen")) { DebugUI::RequestBringPanelsOnScreen(); }

		// ---- 全体モード（全ウィンドウへ適用される） ----
		const bool topmostMode = (WindowManager::GetDisplayMode() == DisplayMode::Topmost);
		ImGui::Text("Display mode");
		if (ImGui::RadioButton("Topmost", topmostMode))   { WindowManager::SetDisplayMode(DisplayMode::Topmost); }
		ImGui::SameLine();
		if (ImGui::RadioButton("Windowed", !topmostMode)) { WindowManager::SetDisplayMode(DisplayMode::Windowed); }

		// ---- ウィンドウの一覧と、確認用のウィンドウの生成・破棄 ----
		ImGui::Separator();
		ImGui::Text("Windows : %d", static_cast<int>(WindowManager::GetWindowCount()));
		for (std::size_t i = 0; i < WindowManager::GetWindowCount(); ++i)
		{
			CWindow* listed = WindowManager::GetWindowAt(i);
			if (listed == nullptr)
			{
				continue;
			}
			const IWindowContent* listedContent = WindowManager::GetContent(listed);
			ImGui::Text("[%d] %s%s  pin:%s lock:%s  %s", static_cast<int>(i),
				listed->GetTypeName().c_str(), listed->IsMain() ? "(main)" : "",
				listed->IsPinned() ? "on" : "off", listed->IsPositionLocked() ? "on" : "off",
				listedContent ? listedContent->GetContentName() : "(none)");
			if (!listed->IsMain())
			{
				ImGui::SameLine();
				ImGui::PushID(static_cast<int>(i));
				if (ImGui::Button("Close")) { WindowManager::RequestClose(listed); }
				ImGui::PopID();
			}
		}

		// ---- ここから下は、選んでいるウィンドウが対象 ----
		ImGui::Separator();
		DebugWindowSelector::Draw();

		// 確認用のウィンドウを、選んでいるウィンドウを生成元にして作る（ピンを引き継ぐ）
		if (ImGui::Button("Create test window"))
		{
			WindowManager::RequestCreate(MakeDebugTestWindowDesc(window), window, std::make_unique<DebugTestContent>());
		}

		// ---- 登録したウィンドウの開閉（選んでいるウィンドウを生成元にする） ----
		ImGui::Text("Registered windows (id of target : %u)", static_cast<unsigned>(WindowManager::GetId(window)));
		for (const char* name : { kDebugPanelA, kDebugPanelB })
		{
			ImGui::PushID(name);
			if (ImGui::Button("Toggle")) { WindowManager::Toggle(name, window); }
			ImGui::SameLine();
			ImGui::Text("%s : %s", name, WindowManager::IsOpen(name) ? "open" : "closed");
			ImGui::PopID();
		}

		// 前回終了時に開いていた登録ウィンドウを、次回起動時に開き直すか（ユーザー用の設定）
		bool restore = UserSettings::GetRestoreOpenWindows();
		if (ImGui::Checkbox("Restore open windows at startup", &restore))
		{
			UserSettings::SetRestoreOpenWindows(restore);
			UserSettings::SaveIfChanged();
		}

		// ---- 中身 ----
		const IWindowContent* content = WindowManager::GetContent(window);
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
		// 右クリックは全ウィンドウ分を数える（どのウィンドウで受け取ったかも出す）
		ImGui::Text("Right-click : %d times  last (%ld, %ld) on %s",
			g_rightClickCount, g_lastRightClick.x, g_lastRightClick.y,
			g_lastRightClickType.empty() ? "-" : g_lastRightClickType.c_str());

		// ---- 自前 UI の確認（メインウィンドウ） ----
		ImGui::Separator();
		ImGui::Text("Custom UI test (main window)");
		ImGui::Text("Button clicks : %d", g_testClickCount);
		ImGui::Text("Slider value  : %.1f %% (size)", g_testSliderValue * 100.0f);
		const UICanvas* canvas = WindowManager::GetCanvas(mainWindow);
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
	DebugUI::RedistDebugFunction([]() { WindowSizeDebugPanel::Draw(WindowManager::GetSelectedWindow()); });   // 大きさの設定の編集（選んでいるウィンドウの種類）
	DebugUI::RedistDebugFunction([]() { WindowManager::DrawDebugUI(); });   // 各ウィンドウの中身のパネル（表示中の中身だけ）
	BuildTestUI(*mainCanvas);

	// 確認用のウィンドウの種類を登録する。
	//   登録しただけで終了時にユーザー用の設定ファイルを作らないように、変更の記録をここで取り直す
	WindowSizeConfig::RegisterType(kDebugTestWindowType, kDebugTestWindowSize, kDebugTestWindowDefaultPercent);
	UserSettings::ResetChangeTracking();

	// 登録したウィンドウの開閉の確認用（Debug のみ）：初めて開くとき、A は右下、B は右上に出す
	{
		WindowDefinition panelA;
		panelA.title         = TEXT("DeskTopStar Debug Panel A");
		panelA.typeName      = kDebugTestWindowType;
		panelA.firstAnchor   = WindowAnchor::BottomRight;
		panelA.firstOffsetX  = 40;
		panelA.firstOffsetY  = 40;
		panelA.createContent = []() -> std::unique_ptr<IWindowContent> { return std::make_unique<DebugTestContent>(); };
		WindowManager::RegisterDefinition(kDebugPanelA, std::move(panelA));

		WindowDefinition panelB;
		panelB.title         = TEXT("DeskTopStar Debug Panel B");
		panelB.typeName      = kDebugTestWindowType;
		panelB.firstAnchor   = WindowAnchor::TopRight;
		panelB.firstOffsetX  = 40;
		panelB.firstOffsetY  = 40;
		panelB.createContent = []() -> std::unique_ptr<IWindowContent> { return std::make_unique<DebugTestContent>(); };
		WindowManager::RegisterDefinition(kDebugPanelB, std::move(panelB));
	}

#endif

	// 描画部分の右クリックで、そのウィンドウの簡易設定 UI を開く（全ウィンドウの右クリックが WindowManager を通ってここへ届く）
	WindowManager::SetOnRightClick([](CWindow& window, int x, int y)
	{
#if USE_DEBUG_UI
		// 右クリックを受け取れたかの確認用
		++g_rightClickCount;
		g_lastRightClick     = { x, y };
		g_lastRightClickType = window.GetTypeName();
#endif
		QuickSettingsMenu::Open(window, x, y);
	});

	// メインウィンドウの簡易設定 UI を作っておく（隠した状態。ほかの UI より手前に出るように最後に作る）
	QuickSettingsMenu::Build(*mainWindow, *mainCanvas);

	// 開発者用の設定ファイルの UI の調整（位置・大きさ・色）を、組み立てた UI へ入れる
	UIOverrides::Attach(*mainCanvas);

	// これから生成するウィンドウにも、簡易設定 UI を作っておき、UI の調整を入れる
	WindowManager::SetOnWindowCreated([](CWindow& window, UICanvas& canvas)
	{
		QuickSettingsMenu::Build(window, canvas);
		UIOverrides::Attach(canvas);
	});

#if USE_DEBUG_UI
	// 開発者用の設定ファイルを Revert したら、全ウィンドウの大きさを計算し直す
	DeveloperSettings::SetOnReverted([]()
	{
		for (std::size_t i = 0; i < WindowManager::GetWindowCount(); ++i)
		{
			if (CWindow* window = WindowManager::GetWindowAt(i); window && window->IsAlive())
			{
				WindowSizeConfig::ApplyTo(*window);
			}
		}
	});
#endif

	// メインウィンドウの中身：モデル表示のシーン（実際に載せるのは最初の更新の頭）
	WindowManager::SetContent(mainWindow, std::make_unique<SceneContent>("MymodelScene"));

	// 前回終了時に開いていた登録ウィンドウを開き直す（ユーザー用の設定でオンのときだけ。定義を登録した後に呼ぶ）
	WindowManager::RestoreOpenWindows();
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

	// 簡易設定 UI：外をクリックしたら閉じる・ボタンの見た目をウィンドウの状態に合わせる
	QuickSettingsMenu::Update();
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
	g_testOpenToggle = nullptr;
#endif
	g_mainButtons = nullptr;
	QuickSettingsMenu::Clear();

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