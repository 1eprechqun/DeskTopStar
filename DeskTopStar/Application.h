#pragma once

#pragma comment(lib, "winmm.lib")

#include <Windows.h>
#include <cstdint>
#include <memory>
#include "system/CWindow.h"

/**
 * @brief アプリケーションクラスです。
 * @details このクラスはアプリケーションの初期化、終了処理、メインループを担当します。
 * ウィンドウそのものは CWindow に任せ、このクラスはメインウィンドウを1枚保持します。
 * 非コピーアブルなクラスとして設計しています。
 */
class Application
{
public:
    /**
     * @brief デフォルトコンストラクタ。
     */
    Application() = default;

    /**
     * @brief コピーコンストラクタを削除。
     * @details このクラスのオブジェクトのコピーは許可されていないため、コピーコンストラクタは削除されています。
     */
    Application(const Application&) = delete;

    /**
     * @brief コピー代入演算子を削除。
     * @details このクラスのオブジェクトの代入は許可されていないため、コピー代入演算子は削除されています。
     */
    Application& operator=(const Application&) = delete;
    /**
     * @brief コンストラクタです。
     * @param width メインウィンドウの横幅です。
     * @param height メインウィンドウの縦幅です。
     * @details ウィンドウのサイズを設定し、アプリケーションを初期化します。
     */
    Application(uint32_t width, uint32_t height);

    /**
     * @brief デストラクタです。
     * @details アプリケーションの終了処理を行います。
     */
    ~Application();

    /**
     * @brief アプリケーションを実行します。
     * @details メインループを開始し、アプリケーションのメイン処理を実行します。
     */
    void Run();

    /**
     * @brief メインウィンドウの横幅を取得します。
     * @return メインウィンドウのクライアント領域の横幅を返します。
     * @details ウィンドウ生成前はコンストラクタで指定した値を返します。
     */
    static uint32_t GetWidth() {
        return (m_MainWindow && m_MainWindow->IsAlive()) ? m_MainWindow->GetWidth() : m_Width;
    }
    
    /**
     * @brief メインウィンドウの縦幅を取得します。
     * @return メインウィンドウのクライアント領域の縦幅を返します。
     * @details ウィンドウ生成前はコンストラクタで指定した値を返します。
     */
    static uint32_t GetHeight() {
        return (m_MainWindow && m_MainWindow->IsAlive()) ? m_MainWindow->GetHeight() : m_Height;
    }

    /**
     * @brief メインウィンドウのハンドルを取得します。
     * @return メインウィンドウのハンドルを返します（未生成・破棄済みなら nullptr）。
     */
    static HWND GetWindow() {
        return m_MainWindow ? m_MainWindow->GetHWnd() : nullptr;
    }

    /**
     * @brief メインウィンドウを取得します。
     * @return メインウィンドウへのポインタを返します（未生成なら nullptr）。
     */
    static CWindow* GetMainWindow() {
        return m_MainWindow.get();
    }

    /**
     * @brief インスタンスハンドルを取得します。
     * @return インスタンスハンドルを返します。
     */
    static HINSTANCE GetHInstance() {
        return m_hInst;
    }

    /**
     * @brief 全体の表示モードを取得します。
     * @details 新しいウィンドウはこのモードで生成する。
     *          ※ WindowManager を作るときにそちらへ移す予定（それまでの仮置き）。
     */
    static DisplayMode GetDisplayMode() {
        return m_DisplayMode;
    }

    /**
     * @brief 全体の表示モードを変更し、既存のウィンドウへ適用します。
     * @details 今はメインウィンドウ 1 枚だけに適用する（WindowManager を作るときに全ウィンドウへ広げる）。
     */
    static void SetDisplayMode(DisplayMode mode);

private:
    static HINSTANCE                m_hInst;        // インスタンスハンドル
    static std::unique_ptr<CWindow> m_MainWindow;   // メインウィンドウ
    static uint32_t                 m_Width;        // メインウィンドウの初期横幅
    static uint32_t                 m_Height;       // メインウィンドウの初期縦幅
    static DisplayMode              m_DisplayMode;  // 全体の表示モード

    static bool InitApp();
    static void TermApp();
    static bool InitWnd();
    static void TermWnd();
    static void MainLoop();
};
