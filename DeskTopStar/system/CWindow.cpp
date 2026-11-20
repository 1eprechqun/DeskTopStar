#include "CWindow.h"
#include "../system/imgui/imgui.h"

// ImGuiのWin32プロシージャハンドラ(マウス対応)
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace
{
    constexpr auto ClassName = TEXT("2026 GM31 ひな形");   //!< ウィンドウクラス名.
}

CWindow::~CWindow()
{
    Destroy();
}

bool CWindow::RegisterWindowClass(HINSTANCE hInst)
{
    WNDCLASSEX wc = {};
    wc.cbSize = sizeof(WNDCLASSEX);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hIcon = LoadIcon(nullptr, IDI_APPLICATION);
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
	wc.hbrBackground = nullptr;   // DirectComposition で描画するので背景色は不要
    wc.lpszMenuName = nullptr;
    wc.lpszClassName = ClassName;
    wc.hIconSm = LoadIcon(nullptr, IDI_APPLICATION);

    return RegisterClassEx(&wc) != 0;
}

void CWindow::UnregisterWindowClass(HINSTANCE hInst)
{
    UnregisterClass(ClassName, hInst);
}

void CWindow::GetStyle(WindowMode mode, DWORD& style, DWORD& exStyle)
{
    switch (mode)
    {
    case WindowMode::Companion:
        style = WS_POPUP;
        exStyle = WS_EX_TOPMOST | WS_EX_TOOLWINDOW;
        // WS_EX_NOREDIRECTIONBITMAP は DirectComposition 対応の工程で追加する
        break;

    case WindowMode::Normal:
    default:
        style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU;
        exStyle = 0;
        break;
    }

    // 透過は DirectComposition で行うため、GDI の描画面を持たせない.
    // ※ 作成後に付け外しできないので、どのモードでも必ず付ける.
    exStyle |= WS_EX_NOREDIRECTIONBITMAP;
}

bool CWindow::Create(HINSTANCE hInst, const WindowDesc& desc)
{
    if (m_hWnd != nullptr)
    {
        return false;   // 二重生成を防ぐ
    }

    m_Width = desc.width;
    m_Height = desc.height;
    m_Mode = desc.mode;
    m_IsMain = desc.isMain;
    m_UseImGui = desc.useImGui;

    DWORD style = 0, exStyle = 0;
    GetStyle(m_Mode, style, exStyle);

    // クライアントサイズからウィンドウ全体のサイズを計算.
    RECT rc = { 0, 0, static_cast<LONG>(m_Width), static_cast<LONG>(m_Height) };
    AdjustWindowRectEx(&rc, style, FALSE, exStyle);

    // 最後の引数に this を渡す → WndProc の WM_NCCREATE で受け取る.
    // ※ m_hWnd は WM_NCCREATE の中で設定される.
    HWND hWnd = CreateWindowEx(
        exStyle,
        ClassName,
        desc.title,
        style,
        CW_USEDEFAULT, CW_USEDEFAULT,   // WS_POPUP の場合は (0,0) になる
        rc.right - rc.left,
        rc.bottom - rc.top,
        nullptr,
        nullptr,
        hInst,
        this);

    if (hWnd == nullptr)
    {
        return false;
    }

    ShowWindow(hWnd, SW_SHOWNORMAL);
    UpdateWindow(hWnd);
    SetFocus(hWnd);

    return true;
}

void CWindow::Destroy()
{
    if (m_hWnd != nullptr)
    {
        DestroyWindow(m_hWnd);   // WM_DESTROY → WM_NCDESTROY が届き、m_hWnd は nullptr になる
    }
}

LRESULT CALLBACK CWindow::WndProc(HWND hWnd, UINT msg, WPARAM wp, LPARAM lp)
{
    CWindow* self = nullptr;

    if (msg == WM_NCCREATE)
    {
        auto cs = reinterpret_cast<CREATESTRUCT*>(lp);
        self = static_cast<CWindow*>(cs->lpCreateParams);
        self->m_hWnd = hWnd;   // CreateWindowEx が戻る前に WM_CREATE や WM_SIZE が来るため、ここで設定
        SetWindowLongPtr(hWnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    else
    {
        self = reinterpret_cast<CWindow*>(GetWindowLongPtr(hWnd, GWLP_USERDATA));
    }

    // WM_NCCREATE より前のメッセージ（WM_GETMINMAXINFO など）は this が取れない
    if (self == nullptr)
    {
        return DefWindowProc(hWnd, msg, wp, lp);
    }

    LRESULT result = self->HandleMessage(msg, wp, lp);

    // 最後のメッセージ. 関連付けを外す.
    if (msg == WM_NCDESTROY)
    {
        SetWindowLongPtr(hWnd, GWLP_USERDATA, 0);
        self->m_hWnd = nullptr;
    }

    return result;
}

LRESULT CWindow::HandleMessage(UINT msg, WPARAM wp, LPARAM lp)
{
    if (m_UseImGui && ImGui_ImplWin32_WndProcHandler(m_hWnd, msg, wp, lp))
    {
        return true;
    }

    switch (msg)
    {
    case WM_SIZE:
        // 最小化されると 0 になり、アスペクト比の計算が壊れるので無視する
        if (wp != SIZE_MINIMIZED)
        {
            m_Width = LOWORD(lp);
            m_Height = HIWORD(lp);
        }
        break;

    case WM_DESTROY:
        // 終了方針：メインウィンドウが閉じたらアプリを終了する
        if (m_IsMain)
        {
            PostQuitMessage(0);
        }
        break;

    default:
        break;
    }

    return DefWindowProc(m_hWnd, msg, wp, lp);
}