#pragma once

#pragma comment(lib, "winmm.lib")

#include <Windows.h>
#include <cstdint>
#include <memory>
#include "system/CWindow.h"

/**
 * @brief アプリケーションクラスです。
 * @details このクラスはアプリケーションの初期化、終了処理、メインループを担当します。
 * ウィンドウは WindowManager が持ち、このクラスはメインウィンドウを生成窓口（WindowManager::Create）から作ります。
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
     *          処理しきれなかった例外は捕まえて理由を表示し、終了します。
     */
    void Run();

    /**
     * @brief メインウィンドウの横幅を取得します。
     * @return メインウィンドウのクライアント領域の横幅を返します。
     * @details ウィンドウ生成前はコンストラクタで指定した値を返します。
     */
    static uint32_t GetWidth();
    
    /**
     * @brief メインウィンドウの縦幅を取得します。
     * @return メインウィンドウのクライアント領域の縦幅を返します。
     * @details ウィンドウ生成前はコンストラクタで指定した値を返します。
     */
    static uint32_t GetHeight();

    /**
     * @brief メインウィンドウのハンドルを取得します。
     * @return メインウィンドウのハンドルを返します（未生成・破棄済みなら nullptr）。
     */
    static HWND GetWindow();

    /**
     * @brief メインウィンドウを取得します。
     * @return メインウィンドウへのポインタを返します（未生成なら nullptr）。
     * @details WindowManager::GetMainWindow と同じです。
     */
    static CWindow* GetMainWindow();

    /**
     * @brief インスタンスハンドルを取得します。
     * @return インスタンスハンドルを返します。
     */
    static HINSTANCE GetHInstance() {
        return m_hInst;
    }

    /// メインウィンドウの種類名（大きさの設定を引くときの名前）
    static constexpr const char* kMainWindowType = "Main";

private:
    static HINSTANCE                m_hInst;        // インスタンスハンドル
    static uint32_t                 m_Width;        // メインウィンドウの初期横幅（生成時に大きさの設定から決め直す）
    static uint32_t                 m_Height;       // メインウィンドウの初期縦幅（生成時に大きさの設定から決め直す）

    static bool InitApp();
    static void TermApp();
    static bool InitWnd();
    static void TermWnd();
    static void MainLoop();
};
