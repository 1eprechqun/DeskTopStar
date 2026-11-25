//-----------------------------------------------------------------------------
// Includes
//-----------------------------------------------------------------------------
#include <Windows.h>
#include <cstdint>
#include <memory>
#include "Application.h"
#include "system/CWindow.h"
#include "system/DebugConfig.h"
#include "game.h"

//-----------------------------------------------------------------------------
// Constant Values.
//-----------------------------------------------------------------------------
constexpr auto WindowName = TEXT("2026 GM31 ひな形window");        //!< メインウィンドウ名.

//-----------------------------------------------------------------------------
// Class Static
//-----------------------------------------------------------------------------
HINSTANCE                Application::m_hInst;          //!< インスタンスハンドル
std::unique_ptr<CWindow> Application::m_MainWindow;     //!< メインウィンドウ
uint32_t                 Application::m_Width;          //!< メインウィンドウの初期横幅
uint32_t                 Application::m_Height;         //!< メインウィンドウの初期縦幅

// 全体の表示モード（起動時の値）
//   開発中は Visual Studio と並べやすいようにウィンドウモードで起動する
DisplayMode              Application::m_DisplayMode = DisplayMode::Windowed;

///////////////////////////////////////////////////////////////////////////////
// Application class
///////////////////////////////////////////////////////////////////////////////

/**
 * @brief コンストラクタ
 * @param width メインウィンドウの横幅
 * @param height メインウィンドウの縦幅
 * @details ウィンドウのサイズを初期化し、タイマー精度を設定
 */
Application::Application(uint32_t width, uint32_t height)
{
    m_Height = height;
    m_Width = width;

    timeBeginPeriod(1);
}

/**
 * @brief デストラクタ
 * @details タイマー精度を元に戻す。
 */
Application::~Application()
{
    timeEndPeriod(1);
}

/**
 * @brief アプリケーションを実行
 * @details 初期化に成功した場合、メインループを開始
 */
void Application::Run()
{
    if (InitApp())
    {
        MainLoop();
    }

    TermApp();
}

/**
 * @brief アプリケーションの初期化を行います。
 * @return 初期化が成功した場合にtrueを返します。
 * @details ウィンドウの初期化が含まれます。
 */
bool Application::InitApp()
{
    // ウィンドウの初期化.
    if (!InitWnd())
    {
        return false;
    }

    // 正常終了.
    return true;
}

/**
 * @brief アプリケーションの終了処理を行います.
 * @details ウィンドウの終了処理が含まれます。
 */
void Application::TermApp()
{
    // ウィンドウの終了処理.
    TermWnd();
}

/**
 * @brief ウィンドウを初期化します.
 * @return 初期化に成功した場合にtrueを返します。
 * @details ウィンドウクラスの登録とメインウィンドウの生成を CWindow に任せます。
 */
bool Application::InitWnd()
{
    // インスタンスハンドルを取得.
    auto hInst = GetModuleHandle(nullptr);
    if (hInst == nullptr)
    {
        return false;
    }

    // インスタンスハンドル設定
    m_hInst = hInst;

    // ウィンドウクラスの登録（アプリ全体で1回だけ）
    if (!CWindow::RegisterWindowClass(m_hInst))
    {
        return false;
    }

    // メインウィンドウの設定.
    WindowDesc desc{};
    desc.title    = WindowName;
    desc.width    = m_Width;
    desc.height   = m_Height;
    desc.mode     = m_DisplayMode;        // 現在の全体モードで生成する
    desc.pinned   = false;                // ピンは既定オフ
    desc.isMain   = true;                 // 閉じたらアプリを終了する
    desc.useImGui = (USE_DEBUG_UI != 0);  // デバッグUI（ImGui）はメインウィンドウで受け取る（Debug のみ）

    // メインウィンドウを生成（表示・更新・フォーカスまで CWindow::Create が行う）
    m_MainWindow = std::make_unique<CWindow>();
    if (!m_MainWindow->Create(m_hInst, desc))
    {
        m_MainWindow.reset();
        return false;
    }

    return true;
}

/**
 * @brief ウィンドウの終了処理
 * @details メインウィンドウを破棄してから、ウィンドウクラスの登録解除
 */
void Application::TermWnd()
{
    // メインウィンドウを破棄（既に閉じられていれば何もしない）
    m_MainWindow.reset();

    // ウィンドウの登録を解除
    if (m_hInst != nullptr)
    {
        CWindow::UnregisterWindowClass(m_hInst);
    }

    m_hInst = nullptr;
}

/**
 * @brief メインループを実
 * @details メッセージを処理 WM_QUITメッセージを受け取るまで
 */
void Application::MainLoop()
{
    MSG msg = {};

    gameinit();

    while (WM_QUIT != msg.message)
    {
        if (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE) == TRUE)
        {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
        else {
            // ゲームループ
            gameloop();
        }
    }

    gamedispose();

}

/**
 * @brief 全体の表示モードを変更し、既存のウィンドウへ適用します.
 */
void Application::SetDisplayMode(DisplayMode mode)
{
    m_DisplayMode = mode;

    // 既存のウィンドウへ適用（ピンの状態は各ウィンドウが持ったまま）
    if (m_MainWindow && m_MainWindow->IsAlive())
    {
        m_MainWindow->SetDisplayMode(mode);
    }
}
