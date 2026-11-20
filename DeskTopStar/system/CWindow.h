#pragma once

#include <Windows.h>
#include <cstdint>

/**
 * @brief ウィンドウの表示モードです
 */
enum class WindowMode
{
    Normal,     ///< 通常のウィンドウ（枠・タイトルバーあり）
    Companion,  ///< コンパニオン用（枠なし・最前面・タスクバーに出さない）※透過は後の工程
};

/**
 * @brief ウィンドウ生成時の設定です.
 */
struct WindowDesc
{
    LPCTSTR    title = TEXT("");
    uint32_t   width = 0;                    ///< クライアント領域の横幅
    uint32_t   height = 0;                    ///< クライアント領域の縦幅
    WindowMode mode = WindowMode::Normal;
    bool       isMain = false;                ///< メインウィンドウか（閉じたらアプリを終了する）
    bool       useImGui = false;                ///< ImGui にメッセージを渡すか
};

/**
 * @brief ウィンドウ1枚を表すクラスです
 * @details GWLP_USERDATA に this を保存するため、コピーとムーブは禁止しています。
 */
class CWindow
{
public:
    CWindow() = default;
    ~CWindow();

    CWindow(const CWindow&) = delete;
    CWindow& operator=(const CWindow&) = delete;
    CWindow(CWindow&&) = delete;
    CWindow& operator=(CWindow&&) = delete;

    // ウィンドウクラスの登録と解除（アプリ全体で1回だけ）
    static bool RegisterWindowClass(HINSTANCE hInst);
    static void UnregisterWindowClass(HINSTANCE hInst);

    bool Create(HINSTANCE hInst, const WindowDesc& desc);
    void Destroy();

    HWND       GetHWnd()   const { return m_hWnd; }
    uint32_t   GetWidth()  const { return m_Width; }
    uint32_t   GetHeight() const { return m_Height; }
    WindowMode GetMode()   const { return m_Mode; }
    bool       IsMain()    const { return m_IsMain; }
    bool       IsAlive()   const { return m_hWnd != nullptr; }

private:
    static LRESULT CALLBACK WndProc(HWND hWnd, UINT msg, WPARAM wp, LPARAM lp);   // 入口（static）
    LRESULT HandleMessage(UINT msg, WPARAM wp, LPARAM lp);                       // 実処理（インスタンス）

    static void GetStyle(WindowMode mode, DWORD& style, DWORD& exStyle);

    HWND       m_hWnd = nullptr;
    uint32_t   m_Width = 0;
    uint32_t   m_Height = 0;
    WindowMode m_Mode = WindowMode::Normal;
    bool       m_IsMain = false;
    bool       m_UseImGui = false;
};