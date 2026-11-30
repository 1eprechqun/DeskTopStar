#include "CWindow.h"
#include <windowsx.h>   // GET_X_LPARAM / GET_Y_LPARAM
#include <cstdlib>      // std::abs
#include "../system/imgui/imgui.h"

// ImGuiのWin32プロシージャハンドラ(マウス対応)
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace
{
    constexpr auto ClassName = TEXT("2026 GM31 ひな形");   //!< ウィンドウクラス名。

    /// モードで付け外しする拡張スタイル（Alt+Tab・タスクバーへの出し方）
    constexpr DWORD kModeExStyleMask = WS_EX_TOOLWINDOW | WS_EX_APPWINDOW;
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

//------------------------------------------------------------------------------
// スタイルの計算
//   どちらのモードも枠なし（WS_POPUP）。モードで変わるのは拡張スタイルだけ。
//     最前面モード   : WS_EX_TOOLWINDOW（Alt+Tab・タスクバーに出ない）＋ 最前面
//     ウィンドウモード: WS_EX_APPWINDOW （Alt+Tab・タスクバーに出る）  ＋ ピンありだけ最前面
//------------------------------------------------------------------------------
void CWindow::CalcStyle(DisplayMode mode, bool pinned, DWORD& style, DWORD& exStyle)
{
    style = WS_POPUP;

    exStyle = (mode == DisplayMode::Topmost) ? WS_EX_TOOLWINDOW : WS_EX_APPWINDOW;

    // 最前面かどうかは、生成時だけ拡張スタイルで指定する
    // （生成後の切り替えは SetWindowPos で行う。SetWindowLongPtr では変えられない）
    if (mode == DisplayMode::Topmost || pinned)
    {
        exStyle |= WS_EX_TOPMOST;
    }

    // 透過は DirectComposition で行うため、GDI の描画面を持たせない。
    // ※ 作成後に付け外しできないので、どのモードでも必ず付ける。
    exStyle |= WS_EX_NOREDIRECTIONBITMAP;

    // クリックを下に通す（WS_EX_TRANSPARENT）ための前提。常に付けておく（DirectComposition の表示と組み合わせて崩れないことは確認済み）。
    // ※ 付けたウィンドウは SetLayeredWindowAttributes を呼ぶまで表示されない（Create で呼ぶ）
    exStyle |= WS_EX_LAYERED;
}

bool CWindow::Create(HINSTANCE hInst, const WindowDesc& desc)
{
    if (m_hWnd != nullptr)
    {
        return false;   // 二重生成を防ぐ
    }

    m_Width    = desc.width;
    m_Height   = desc.height;
    m_Mode     = desc.mode;
    m_Pinned   = desc.pinned;
    m_IsMain   = desc.isMain;
    m_UseImGui = desc.useImGui;

    DWORD style = 0, exStyle = 0;
    CalcStyle(m_Mode, m_Pinned, style, exStyle);

    // クライアントサイズからウィンドウ全体のサイズを計算（枠なしなので同じ大きさになる）。
    RECT rc = { 0, 0, static_cast<LONG>(m_Width), static_cast<LONG>(m_Height) };
    AdjustWindowRectEx(&rc, style, FALSE, exStyle);
    const int windowW = rc.right - rc.left;
    const int windowH = rc.bottom - rc.top;

    // 位置：指定がなければプライマリモニターの作業領域の中央
    //   ※ WS_POPUP に CW_USEDEFAULT を渡すと (0,0) になるため、自分で計算する
    int x = desc.x;
    int y = desc.y;
    if (x == WindowDesc::kAutoPos || y == WindowDesc::kAutoPos)
    {
        RECT work{};
        SystemParametersInfo(SPI_GETWORKAREA, 0, &work, 0);
        if (x == WindowDesc::kAutoPos) { x = work.left + ((work.right - work.left) - windowW) / 2; }
        if (y == WindowDesc::kAutoPos) { y = work.top + ((work.bottom - work.top) - windowH) / 2; }
    }

    // 最後の引数に this を渡す → WndProc の WM_NCCREATE で受け取る。
    // ※ m_hWnd は WM_NCCREATE の中で設定される。
    HWND hWnd = CreateWindowEx(
        exStyle,
        ClassName,
        desc.title,
        style,
        x, y,
        windowW,
        windowH,
        nullptr,
        nullptr,
        hInst,
        this);

    if (hWnd == nullptr)
    {
        return false;
    }

    // WS_EX_LAYERED を付けて生成したので、表示する前に不透明度 100% を指定する（呼ばないと表示されない）
    SetLayeredWindowAttributes(hWnd, 0, 255, LWA_ALPHA);
    m_Layered = true;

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

//------------------------------------------------------------------------------
// 表示状態（全体モード＋ピン）
//------------------------------------------------------------------------------
void CWindow::SetDisplayMode(DisplayMode mode)
{
    if (m_Mode == mode)
    {
        return;
    }
    m_Mode = mode;
    ApplyState();
}

void CWindow::SetPinned(bool pinned)
{
    if (m_Pinned == pinned)
    {
        return;
    }
    m_Pinned = pinned;
    ApplyState();
}

void CWindow::ApplyState()
{
    if (m_hWnd == nullptr)
    {
        return;
    }

    DWORD style = 0, wantExStyle = 0;
    CalcStyle(m_Mode, m_Pinned, style, wantExStyle);

    // ---- 1. Alt+Tab・タスクバーへの出し方（WS_EX_TOOLWINDOW / WS_EX_APPWINDOW）----
    //   全体モードが変わったときだけ変化する。表示中に付け替えても
    //   タスクバーと Alt+Tab の一覧にすぐ反映されないため「隠す → 変更 → 再表示」で行う。
    const LONG_PTR curExStyle = GetWindowLongPtr(m_hWnd, GWL_EXSTYLE);
    if ((curExStyle & kModeExStyleMask) != (wantExStyle & kModeExStyleMask))
    {
        const bool visible = IsWindowVisible(m_hWnd) != FALSE;
        if (visible)
        {
            ShowWindow(m_hWnd, SW_HIDE);
        }

        const LONG_PTR newExStyle = (curExStyle & ~static_cast<LONG_PTR>(kModeExStyleMask))
                                  | (wantExStyle & kModeExStyleMask);
        SetWindowLongPtr(m_hWnd, GWL_EXSTYLE, newExStyle);

        // スタイル変更をウィンドウに反映させる（位置・大きさ・重なり順はそのまま）
        SetWindowPos(m_hWnd, nullptr, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);

        if (visible)
        {
            ShowWindow(m_hWnd, SW_SHOWNA);   // 再表示（フォーカスは奪わない）
        }
    }

    // ---- 2. 最前面かどうか（ピンの切り替えはここだけで済む）----------------------
    //   HWND_TOPMOST   : 最前面グループの一番上へ
    //   HWND_NOTOPMOST : 最前面グループから外し、通常のウィンドウの一番上へ
    SetWindowPos(m_hWnd,
                 IsTopmostEffective() ? HWND_TOPMOST : HWND_NOTOPMOST,
                 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

//------------------------------------------------------------------------------
// クリックの通し方
//   ・WS_EX_LAYERED    : クリックを下に通すための前提。生成時から常に付けておく
//                        （DirectComposition の表示と組み合わせて崩れないことは確認済み）
//   ・WS_EX_TRANSPARENT: マウスがこのウィンドウを素通りする（LAYERED と組み合わせたときだけ）
//   ApplyState はこの 2 つのビットを変えないので、モード・ピンの切り替えと共存できる。
//------------------------------------------------------------------------------
void CWindow::SetLayered(bool enable)
{
    if (m_hWnd == nullptr || m_Layered == enable)
    {
        return;
    }

    LONG_PTR ex = GetWindowLongPtr(m_hWnd, GWL_EXSTYLE);
    if (enable)
    {
        ex |= WS_EX_LAYERED;
    }
    else
    {
        ex &= ~static_cast<LONG_PTR>(WS_EX_LAYERED);
    }
    SetWindowLongPtr(m_hWnd, GWL_EXSTYLE, ex);

    if (enable)
    {
        // WS_EX_LAYERED を付けたウィンドウは、この設定を一度呼ばないと表示されない（不透明度 100% を指定）
        SetLayeredWindowAttributes(m_hWnd, 0, 255, LWA_ALPHA);
    }

    m_Layered = enable;
}

void CWindow::SetClickThrough(bool enable)
{
    if (m_hWnd == nullptr || m_ClickThrough == enable)
    {
        return;
    }

    LONG_PTR ex = GetWindowLongPtr(m_hWnd, GWL_EXSTYLE);
    if (enable)
    {
        ex |= WS_EX_TRANSPARENT;
    }
    else
    {
        ex &= ~static_cast<LONG_PTR>(WS_EX_TRANSPARENT);
    }
    SetWindowLongPtr(m_hWnd, GWL_EXSTYLE, ex);

    m_ClickThrough = enable;
}

//------------------------------------------------------------------------------
// 描画部分の判定とクリックの自動切り替え
//
//   カーソルの下に何か描かれている  → クリックを受け取る（WS_EX_TRANSPARENT を外す）
//   カーソルの下が透明・ウィンドウ外 → クリックを下に通す（WS_EX_TRANSPARENT を付ける）
//
//   ・受け取る側へは「すぐ」切り替える（描画部分を押したクリックを取りこぼさないため）
//   ・通す側へは「数フレーム続いてから」切り替える（縁でカーソルが細かく出入りしたときのちらつき防止）
//   ・WS_EX_TRANSPARENT の間はマウスのメッセージが届かないので、判定はメッセージに頼らず
//     毎フレームの読み戻し結果（GetCursorPos ＋ 画素のアルファ）で行う
//------------------------------------------------------------------------------
void CWindow::UpdateHitTest(bool cursorInside, float cursorAlpha)
{
    if (m_hWnd == nullptr)
    {
        return;
    }

    m_CursorOnDrawn = cursorInside && (cursorAlpha >= m_HitAlphaThreshold);

    // 自動切り替えが無効（Debug）なら、常にクリックを受け取る
    if (!m_AutoClickThrough)
    {
        m_OffDrawnFrames = 0;
        SetClickThrough(false);
        return;
    }

    // 描画部分の上、または受け取り続ける条件があるとき：すぐに受け取る状態へ
    if (m_CursorOnDrawn || ShouldKeepReceiving())
    {
        m_OffDrawnFrames = 0;
        SetClickThrough(false);
        return;
    }

    // 透明な部分・ウィンドウの外：数フレーム続いてから下へ通す
    if (m_OffDrawnFrames < kPassThroughDelayFrames)
    {
        ++m_OffDrawnFrames;
        return;
    }
    SetClickThrough(true);
}

void CWindow::SetAutoClickThrough(bool enable)
{
    m_AutoClickThrough = enable;
    if (!enable)
    {
        SetClickThrough(false);     // 無効にしたらすぐに受け取る状態へ戻す
    }
}

bool CWindow::ShouldKeepReceiving() const
{
    // このウィンドウがマウスをキャプチャしている間（描画部分で左ボタンを押してから離すまで）は切り替えない
    if (GetCapture() == m_hWnd)
    {
        return true;
    }

    // 受け取っている状態で、マウスのボタンが押されたままなら切り替えない
    // （描画部分で押して透明部分へずれた場合に、押している途中でクリックが下へ抜けないように）
    if (!m_ClickThrough)
    {
        const bool anyButtonDown =
            (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0 ||
            (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0 ||
            (GetAsyncKeyState(VK_MBUTTON) & 0x8000) != 0;
        if (anyButtonDown)
        {
            return true;
        }
    }

    return false;
}

//------------------------------------------------------------------------------
// マウス操作：ドラッグでの移動と右クリック
//
//   ・描画部分で左ボタンを押す → マウスをキャプチャして、押した位置を覚える
//   ・一定以上動いたらドラッグ開始。以降はカーソルの動いた分だけウィンドウを動かす
//     （動き始めの判定は Windows の設定値 SM_CXDRAG / SM_CYDRAG を使う。
//       少し動いただけではドラッグにしないので、将来の「クリック」と区別できる）
//   ・位置ロック中はウィンドウを動かさない
//   ・左ボタンを離す → キャプチャを解除
//   ・描画部分で右クリック → 登録された処理を呼ぶ（簡易設定 UI を開く処理を登録する予定）
//   ・Debug で ImGui のパネルを操作しているときは、どちらも行わない
//------------------------------------------------------------------------------
bool CWindow::IsImGuiUsingMouse() const
{
    // Release では ImGui のコンテキストを作らないので、常に false
    return m_UseImGui
        && ImGui::GetCurrentContext() != nullptr
        && ImGui::GetIO().WantCaptureMouse;
}

void CWindow::OnLButtonDown()
{
    // 描画部分の上で押したときだけ（透明部分から下へ通すまでの数フレームの間に押された場合は除く）
    if (!m_CursorOnDrawn || IsImGuiUsingMouse())
    {
        return;
    }

    // 押したときのカーソル位置とウィンドウの左上（どちらもスクリーン座標）
    GetCursorPos(&m_DragStartCursor);
    RECT rc{};
    GetWindowRect(m_hWnd, &rc);
    m_DragStartWindowPos = { rc.left, rc.top };

    m_DragState = DragState::Pressed;

    // カーソルがウィンドウの外へ出ても、離すまでメッセージを受け取る
    SetCapture(m_hWnd);
}

void CWindow::OnMouseMove()
{
    if (m_DragState == DragState::None)
    {
        return;
    }

    // ウィンドウ自体が動くので、クライアント座標ではなくスクリーン座標で差を取る
    POINT cur{};
    GetCursorPos(&cur);
    const int dx = cur.x - m_DragStartCursor.x;
    const int dy = cur.y - m_DragStartCursor.y;

    if (m_DragState == DragState::Pressed)
    {
        // 少し動くまではドラッグとみなさない
        if (std::abs(dx) < GetSystemMetrics(SM_CXDRAG) && std::abs(dy) < GetSystemMetrics(SM_CYDRAG))
        {
            return;
        }
        m_DragState = DragState::Dragging;
    }

    // 位置ロック中は動かさない（ドラッグ中にロックされた場合もここで止まる）
    if (m_PositionLocked)
    {
        return;
    }

    SetWindowPos(m_hWnd, nullptr,
                 m_DragStartWindowPos.x + dx,
                 m_DragStartWindowPos.y + dy,
                 0, 0,
                 SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

void CWindow::OnLButtonUp()
{
    if (m_DragState == DragState::None)
    {
        return;
    }

    // Pressed のまま離した場合は「クリック」。中身に渡す処理は必要になったときに追加する
    m_DragState = DragState::None;
    ReleaseCapture();
}

void CWindow::OnRButtonUp(int x, int y)
{
    if (!m_CursorOnDrawn || IsImGuiUsingMouse())
    {
        return;
    }

    if (m_OnRightClick)
    {
        m_OnRightClick(x, y);
    }
}

//------------------------------------------------------------------------------
// 大きさの変更
//------------------------------------------------------------------------------
bool CWindow::ResizeClient(uint32_t width, uint32_t height, ResizeAnchor anchor)
{
    if (m_hWnd == nullptr || width == 0 || height == 0)
    {
        return false;
    }

    // 今のウィンドウの位置と大きさ（スクリーン座標）
    RECT cur{};
    GetWindowRect(m_hWnd, &cur);

    // 新しいクライアントサイズからウィンドウ全体のサイズを計算（枠なしなので同じ大きさ）
    const DWORD style   = static_cast<DWORD>(GetWindowLongPtr(m_hWnd, GWL_STYLE));
    const DWORD exStyle = static_cast<DWORD>(GetWindowLongPtr(m_hWnd, GWL_EXSTYLE));
    RECT rc = { 0, 0, static_cast<LONG>(width), static_cast<LONG>(height) };
    AdjustWindowRectEx(&rc, style, FALSE, exStyle);
    const int newW = rc.right - rc.left;
    const int newH = rc.bottom - rc.top;

    // 基準位置から新しい左上を決める
    int x = cur.left;
    const int y = cur.top;    // どちらの基準も上端は動かさない
    switch (anchor)
    {
    case ResizeAnchor::TopCenter:
    {
        const int centerX = (cur.left + cur.right) / 2;
        x = centerX - newW / 2;
        break;
    }
    case ResizeAnchor::TopLeft:
    default:
        break;
    }

    // 位置と大きさを同時に変える（WM_SIZE が届き、m_Width / m_Height が更新される）
    return SetWindowPos(m_hWnd, nullptr, x, y, newW, newH,
                        SWP_NOZORDER | SWP_NOACTIVATE) != FALSE;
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

    // 最後のメッセージ。関連付けを外す。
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

    // ---- マウス操作 ----
    case WM_LBUTTONDOWN:
        OnLButtonDown();
        break;

    case WM_MOUSEMOVE:
        OnMouseMove();
        break;

    case WM_LBUTTONUP:
        OnLButtonUp();
        break;

    case WM_CAPTURECHANGED:
        // 別のウィンドウにキャプチャを取られた（Alt+Tab など）ときはドラッグをやめる
        if (reinterpret_cast<HWND>(lp) != m_hWnd)
        {
            m_DragState = DragState::None;
        }
        break;

    case WM_RBUTTONUP:
        OnRButtonUp(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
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
