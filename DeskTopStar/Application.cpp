//-----------------------------------------------------------------------------
// Includes
//-----------------------------------------------------------------------------
#include <Windows.h>
#include <cstdint>
#include <exception>
#include <memory>
#include <string>
#include "Application.h"
#include "system/AppPaths.h"
#include "system/CWindow.h"
#include "system/DebugConfig.h"
#include "system/WindowSizeConfig.h"
#include "system/DeveloperSettings.h"
#include "system/UserSettings.h"
#include "system/WindowManager.h"
#include "system/renderer.h"
#include "game.h"

//-----------------------------------------------------------------------------
// Constant Values.
//-----------------------------------------------------------------------------
constexpr auto WindowName = TEXT("2026 GM31 ひな形window");        //!< メインウィンドウ名。

//-----------------------------------------------------------------------------
// Class Static
//-----------------------------------------------------------------------------
HINSTANCE                Application::m_hInst;          //!< インスタンスハンドル
uint32_t                 Application::m_Width;          //!< メインウィンドウの初期横幅
uint32_t                 Application::m_Height;         //!< メインウィンドウの初期縦幅

namespace
{
    // メインウィンドウの大きさの初期値（開発者用の設定ファイルがないときに使う）
    //   16:9。50% で 1280x720（これまでの起動時の大きさ）になる
    constexpr WindowSizeSpec kMainWindowSize = { 640, 360, 1920, 1080, true };
    constexpr float          kMainWindowDefaultPercent = 50.0f;

    // 全体の表示モードの初期値（ユーザー用の設定に保存していないときに使う。持ち主は WindowManager）
    //   開発中は Visual Studio と並べやすいようにウィンドウモードで起動する
    constexpr DisplayMode    kInitialDisplayMode = DisplayMode::Windowed;

    /// 例外の文字列（char）を、MessageBoxW で出せる文字列にする。
    /// UTF-8 として読めなければ、Windows の既定の文字コード（日本語の Windows なら Shift_JIS）として読む
    std::wstring ToWide(const char* text)
    {
        if (text == nullptr || text[0] == '\0')
        {
            return L"(no message)";
        }
        for (const UINT codePage : { static_cast<UINT>(CP_UTF8), static_cast<UINT>(CP_ACP) })
        {
            const DWORD flags  = (codePage == CP_UTF8) ? MB_ERR_INVALID_CHARS : 0;
            const int   length = MultiByteToWideChar(codePage, flags, text, -1, nullptr, 0);
            if (length > 0)
            {
                std::wstring result(static_cast<size_t>(length), L'\0');
                MultiByteToWideChar(codePage, flags, text, -1, result.data(), length);
                result.resize(static_cast<size_t>(length - 1));   // 最後の '\0' を除く
                return result;
            }
        }
        return L"(message could not be converted)";
    }

    /// 処理しきれなかった例外の理由を表示する（この後アプリは終了する）
    void ShowFatalError(const std::wstring& reason)
    {
        const std::wstring message =
            L"予期しないエラーが起きたため、終了します。\n\n理由：" + reason;
        OutputDebugStringW((L"[Application] " + message + L"\n").c_str());
        MessageBoxW(nullptr, message.c_str(), L"DeskTopStar", MB_OK | MB_ICONERROR | MB_TOPMOST);
    }
}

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
    // 処理しきれなかった例外は、ここで捕まえて理由を表示してから終了する
    //   （捕まえないと、何も表示されずにアプリが消える。Release はコンソールもないので理由が分からない）。
    //   例外のときは終了処理（TermApp）を行わない。途中で止まった状態の値を設定ファイルへ保存しないため
    try
    {
        if (InitApp())
        {
            MainLoop();
        }

        TermApp();
    }
    catch (const std::exception& e)
    {
        ShowFatalError(ToWide(e.what()));
    }
    catch (...)
    {
        ShowFatalError(L"(unknown exception)");
    }
}

/**
 * @brief アプリケーションの初期化を行います。
 * @return 初期化が成功した場合にtrueを返します。
 * @details ウィンドウの初期化が含まれます。
 */
bool Application::InitApp()
{
    // 高 DPI 対応：モニターごとの表示スケールに合わせて、自分で実際のピクセル数で描く（Per-Monitor V2）。
    //   宣言しないと、Windows が 100% の大きさで描いた画像を引き伸ばすので、表示スケールが 100% より大きいモニターでぼやける。
    //   ウィンドウを作る前に呼ぶ（作った後では変えられない）。失敗したら今まで通り（Windows が引き伸ばす）で動く
    if (!SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2))
    {
        OutputDebugStringW(L"[Application] SetProcessDpiAwarenessContext failed. The app runs without DPI awareness.\n");
    }

    // 作業フォルダを assets のあるフォルダにする（設定ファイル・画像・シェーダーは作業フォルダからの相対パスで読む）。
    //   見つからなければ作業フォルダは変えない（読み込みに失敗した所で分かる）。
    //   ユーザー用の設定の保存先は exe のフォルダ基準なので、ここでは変わらない
    if (!AppPaths::UseAssetsRootAsWorkingDirectory())
    {
        OutputDebugStringW(L"[Application] assets folder was not found. The working directory is unchanged.\n");
    }

    // ウィンドウの初期化。
    if (!InitWnd())
    {
        return false;
    }

    // 正常終了。
    return true;
}

/**
 * @brief アプリケーションの終了処理を行います。
 * @details ウィンドウの終了処理が含まれます。
 */
void Application::TermApp()
{
    // 開いている登録ウィンドウの位置と、開いていることを記録する（次回起動時に開き直すため）
    WindowManager::StoreWindowStates();

    // 大きさ・ウィンドウの状態が変わっていれば保存する（保存済みなら何もしない）
    UserSettings::SaveIfChanged();

    // ウィンドウの終了処理。
    TermWnd();
}

/**
 * @brief ウィンドウを初期化します。
 * @return 初期化に成功した場合にtrueを返します。
 * @details ウィンドウクラスの登録は CWindow、メインウィンドウの生成は WindowManager に任せます。
 */
bool Application::InitWnd()
{
    // インスタンスハンドルを取得。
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

    // 開発者用の設定ファイル（ウィンドウの種類ごとの大きさの範囲）を読む。
    //   ファイルの値はコードの初期値より優先するので、種類を登録する前に読む
    DeveloperSettings::Load();

    // ユーザー用の設定（ウィンドウの大きさの％）を読む。保存先は assets/config/app_config.json で決める。
    //   ファイルの値はコードの初期値より優先するので、これも種類を登録する前に読む
    UserSettings::Initialize();
    UserSettings::Load();

    // メインウィンドウの大きさ：種類の初期値を登録し、今の設定（最小〜最大と割合）から決める
    WindowSizeConfig::RegisterType(kMainWindowType, kMainWindowSize, kMainWindowDefaultPercent);
    WindowSizeConfig::CalcSize(kMainWindowType, m_Width, m_Height);

    // ここまでの値を保存済みとみなす（変えなければ、終了時にファイルを作らない）
    UserSettings::ResetChangeTracking();

    // ウィンドウの管理を始める（全体モードは、ユーザー用の設定に保存した値。なければ初期値）
    WindowManager::Initialize(m_hInst, UserSettings::GetDisplayMode(kInitialDisplayMode));

    // メインウィンドウの設定。
    //   大きさは種類名から、全体モードは今の全体モードから WindowManager が決める。
    //   生成元はないので、ピンはオフで生成される
    WindowCreateDesc desc{};
    desc.title    = WindowName;
    desc.typeName = kMainWindowType;
    desc.isMain   = true;                 // 閉じたらアプリを終了する
    desc.useImGui = (USE_DEBUG_UI != 0);  // デバッグUI（ImGui）はメインウィンドウで受け取る（Debug のみ）

    // メインウィンドウを生成（表示・更新・フォーカスまで CWindow::Create が行う）
    if (WindowManager::Create(desc, nullptr) == nullptr)
    {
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
    // 全ウィンドウを破棄（既に閉じられていれば何もしない）
    WindowManager::Shutdown();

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
    gameinit();

    bool running = true;
    while (running)
    {
        // 溜まっているメッセージをすべて処理してから、1 フレーム進める
        //   （1 件ずつ処理すると、ドラッグ中などメッセージが続くときにフレームの間隔が乱れるため）
        MSG msg = {};
        while (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE))
        {
            if (msg.message == WM_QUIT)
            {
                running = false;
                break;
            }
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
        if (!running)
        {
            break;
        }

        // ゲームループ
        gameloop();

        // 描画デバイスが失われたら（グラフィックドライバーの更新・GPU のリセットなど）、
        // 作り直しはせず、知らせて終了する
        if (Renderer::IsDeviceLost())
        {
            MessageBoxW(nullptr,
                L"描画デバイスが失われたため、終了します。\n"
                L"（グラフィックドライバーの更新や GPU のリセットなどで起きます）",
                L"DeskTopStar", MB_OK | MB_ICONERROR | MB_TOPMOST);
            break;
        }
    }

    gamedispose();
}

/**
 * @brief メインウィンドウの横幅を取得します。
 */
uint32_t Application::GetWidth()
{
    const CWindow* window = WindowManager::GetMainWindow();
    return (window && window->IsAlive()) ? window->GetWidth() : m_Width;
}

/**
 * @brief メインウィンドウの縦幅を取得します。
 */
uint32_t Application::GetHeight()
{
    const CWindow* window = WindowManager::GetMainWindow();
    return (window && window->IsAlive()) ? window->GetHeight() : m_Height;
}

/**
 * @brief メインウィンドウのハンドルを取得します。
 */
HWND Application::GetWindow()
{
    const CWindow* window = WindowManager::GetMainWindow();
    return window ? window->GetHWnd() : nullptr;
}

/**
 * @brief メインウィンドウを取得します。
 */
CWindow* Application::GetMainWindow()
{
    return WindowManager::GetMainWindow();
}
