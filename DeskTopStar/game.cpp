#include	<cstdint>
#include	<memory>
#include	<stdexcept>
#include	"application.h"
#include	"system/renderer.h"
#include    "system/DebugUI.h"
#include    "system/CDirectInput.h"
#include	"system/WindowManager.h"
#include	"system/SceneContent.h"
#include	"system/QuickSettingsMenu.h"
#include	"system/SettingsScreen.h"
#include	"fpscontrol.h"
#include	"system/inputmanager.h"
#include	"system/ui/UIRenderer.h"
#include	"system/ui/UICanvas.h"
#include	"system/ui/UIButton.h"
#include	"system/ui/UIHoverGroup.h"
#include	"system/ui/UIOverrides.h"
#include	"debug/GameDebug.h"
#include	"game/TitleScreen.h"
#include	"game/GameNavigation.h"
#include	"game/ModelCache.h"
#include	"game/GameAssets.h"
#include	"game/PlanetSettings.h"
#include	"game/SaveData.h"
#include	"game/IdleProgress.h"
#include	"game/PlanetProgress.h"
#include	"game/RocketFleet.h"
#include	"game/Inventory.h"
#include	"game/GameMaster.h"
#include	"game/StarMapWindow.h"
#include	"game/ReceiveLogWindow.h"
#include	"system/audio/AudioEngine.h"

namespace
{
	// メインウィンドウの右上のボタン（設定・閉じる）のまとまり。
	//   持ち主はメインウィンドウの UICanvas（WindowManager がウィンドウごとに持つ）
	UIHoverGroup* g_mainButtons = nullptr;
	// 右上の設定ボタン（タイトル画面の間は隠す）
	UIButton*     g_settingsButton = nullptr;

	// 設定ボタンを押したとき：本設定画面を開く（開いていれば元の表示に戻す）
	void OnSettingsButton()
	{
		GameDebug::OnSettingsClicked();   // 押されたことの記録（Debug のみ）
		SettingsScreen::Toggle();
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
		g_settingsButton = settings;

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

	// 「ステーションへ戻る」を押したとき：メインウィンドウの IWindowContent をステーションの画面にする
	void OnTitleStart()
	{
		GameNavigation::GoToStation();
	}

	// 先に読み込むまでに待つ更新の回数（1 回目の更新の後に、タイトル画面が描かれる）
	int g_preloadCountdown = 2;

	// タイトル画面を一度描いてから、ゲームで使うモデルを先に読み込んでおく（1 回だけ）。
	//   「ステーションへ戻る」を押したときに読み込みで止まらないようにする。
	//   読み込んでいる間は画面が止まるが、BGM は別のスレッドなので途切れない
	void PreloadModelsOnce()
	{
		if (g_preloadCountdown <= 0)
		{
			return;
		}
		if (--g_preloadCountdown > 0)
		{
			return;
		}
		ModelCache::Preload(GameModels::kStation);
		ModelCache::Preload(GameModels::kTree);
	}

	// 右上のボタンの表示を、今の画面に合わせる（タイトル画面の間は閉じるボタンだけ）
	void UpdateMainButtons()
	{
		if (g_settingsButton != nullptr)
		{
			g_settingsButton->SetVisible(!TitleScreen::IsOpen());
		}
	}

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

	// UIRenderer の初期化（UICanvas はウィンドウを生成したときに WindowManager が作っている。ここではメインウィンドウの UICanvas にボタンを作る）
	if (!UIRenderer::Init())
	{
		throw std::runtime_error("Failed to initialize UI renderer.");
	}
	// 音の初期化（失敗しても音が鳴らないだけで、ゲームは続ける）
	AudioEngine::Init();

	// 自分の星の開発者用の設定（木の量のカーブ）を読み込む（ファイルがなければ初期値のまま）
	PlanetSettings::Load();

	// ゲームのマスターデータ（開発者が決める値）を読む（星の速さ・閉じていた間の上限・自動保存の間隔もここで入る）
	GameMaster::Load();

	// ユーザーのセーブデータを読む（項目は、セーブしたい側が登録したときに反映される）
	SaveData::Load();
	// 時間で進む要素を登録する（セーブがあれば読み、なければ新しく始める。IWindowContent が Planet を作る前に）
	IdleProgressManager::Register(PlanetProgress::Get());
	IdleProgressManager::Register(RocketFleet::Get());
	// 持ち物（時間では進まないので、SaveData に直接登録する）
	Inventory::Get().Register();

	CWindow*  mainWindow = Application::GetMainWindow();
	UICanvas* mainCanvas = WindowManager::GetCanvas(mainWindow);
	if (mainCanvas == nullptr)
	{
		throw std::runtime_error("Main window has no UI canvas.");
	}
	// タイトル画面（隠した状態）。本設定画面・右上のボタンが手前に出るように、それらより先に作る
	TitleScreen::Build(*mainWindow, *mainCanvas, []() { OnTitleStart(); });
	// ステーション ⇔ 自分の星の切り替えボタン（隠した状態）。本設定画面・右上のボタンが手前に出るように、それらより先に作る
	GameNavigation::Build(*mainWindow, *mainCanvas);
	// 本設定画面に、受け取りログの表示・非表示の行を足す（Build より前に）
	SettingsScreen::AddToggleRow("SettingsReceiveLog", u8"受け取りログ",
		[]() { return ReceiveLogWindow::IsShown(); },
		[](bool on) { ReceiveLogWindow::SetShown(on); });
	// 本設定画面（隠した状態）。右上のボタンが手前に出るように、ボタンより先に作る
	SettingsScreen::Build(*mainWindow, *mainCanvas);
	BuildMainButtons(*mainCanvas);
	WindowManager::SetHoverGroup(mainWindow, g_mainButtons);

	// Debug 用の確認機能：ImGui のパネル・左上の確認用の UIElement・確認用のウィンドウの登録（Release では何もしない）
	GameDebug::Init(*mainCanvas, g_mainButtons);

	// 描画部分の右クリックで、そのウィンドウの簡易設定 UI を開く（全ウィンドウの右クリックが WindowManager を通ってここへ届く）
	WindowManager::SetOnRightClick([](CWindow& window, int x, int y)
	{
		GameDebug::OnRightClick(window, x, y);   // 受け取れたかの記録（Debug のみ）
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

	// メインウィンドウの IWindowContent：タイトル画面から始める（実際に載せるのは最初の更新の頭）
	TitleScreen::Open();
	UpdateMainButtons();

	// 星系マップ・受け取りログのウィンドウを登録する（開いていたウィンドウを開き直す処理より前に）
	StarMapWindow::Register();
	ReceiveLogWindow::Register();

	// 前回終了時に開いていた登録ウィンドウを開き直す（ユーザー用の設定でオンのときだけ。定義を登録した後に呼ぶ）
	WindowManager::RestoreOpenWindows();

	// セーブがなかった・読めなかったときは、初期の値で保存しておく（初めての自動保存の前に落ちても残るように。項目を全部登録した後に呼ぶ）
	SaveData::SaveInitialIfNeeded();

	// 閉じていた間の時間（最大 8 時間・仮）ぶん、星などを進める（項目を全部登録した後に呼ぶ）
	SaveData::ApplyOfflineProgress();
}

void gameupdate(uint64_t deltatime)
{

	CInputManager::GetInstance().Update();

	// 確認用の UIElement を、ウィンドウの実際の状態に合わせる（Debug のみ）
	GameDebug::Update();

	// 時間で進む要素（自分の星など）をまとめて進める（どの画面を出していても進むよう、ここで 1 回だけ）
	IdleProgressManager::Update(deltatime);

	// 自動保存（15 分ごと）
	SaveData::Update();

	// 全ウィンドウの IWindowContent の更新（予約した IWindowContent の入れ替えもここで行う）
	WindowManager::Update(deltatime);

	// 右上のボタンの表示を、今の画面に合わせる（IWindowContent の入れ替えの後）
	UpdateMainButtons();

	// ゲームで使うモデルを先に読み込む（タイトル画面を一度描いた後に 1 回だけ）
	PreloadModelsOnce();

	// 簡易設定 UI：外をクリックしたら閉じる・ボタンの見た目をウィンドウの状態に合わせる
	QuickSettingsMenu::Update();
}

void gamedraw(uint64_t deltatime) 
{
	// 全ウィンドウの描画
	//   ウィンドウごとに：大きさ合わせ → IWindowContent → UICanvas → デバッグ UI → Present → クリックの判定
	WindowManager::Draw(deltatime);
}

void gamedispose() 
{
	// セーブする（IWindowContent を外す前。登録した関数が値を読めるうちに）
	SaveData::Save();

	// UIElement への参照を消す（UIElement は UICanvas と一緒に破棄される）
	GameDebug::Dispose();
	g_mainButtons = nullptr;
	g_settingsButton = nullptr;
	TitleScreen::Clear();
	GameNavigation::Clear();
	QuickSettingsMenu::Clear();
	SettingsScreen::Clear();

	// 全ウィンドウの IWindowContent を外し、UICanvas を破棄する（画像などはデバイスより先に解放する）
	WindowManager::DisposeContentsAndUI();

	// 取っておいたモデルを捨てる（IWindowContent を外した後、デバイスより先に解放する）
	ModelCache::Clear();

	// 音の終了処理（音はすべて止めてある。BGM は TitleScreen::Clear で止める）
	AudioEngine::Dispose();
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
	static FPS fpsrate(60);

	// 前フレームからの経過時間を取得
	uint64_t delta_time = fpsrate.BeginFrame();

	// 更新処理
	gameupdate(delta_time);

	// 描画処理
	gamedraw(delta_time);

	// 60FPSになるように待機
	fpsrate.EndFrame();
}