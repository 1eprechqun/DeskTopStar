#include "CWindow.h"
#include <windowsx.h>   // GET_X_LPARAM / GET_Y_LPARAM
#include <cmath>        // std::lround
#include <cstdlib>      // std::abs
#include <ShellScalingApi.h>   // GetDpiForMonitor
#include "../system/imgui/imgui.h"
#include "ui/UICanvas.h"
#include "DebugConfig.h"
#include "ui/UIDebugEditor.h"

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
//     ウィンドウモード: メインは WS_EX_APPWINDOW（Alt+Tab・タスクバーに出る）、
//                       それ以外は WS_EX_TOOLWINDOW（出ない。メインがアクティブになると一緒に前に出る）
//                       ＋ ピンありだけ最前面
//------------------------------------------------------------------------------
void CWindow::CalcStyle(DisplayMode mode, bool pinned, bool isMain, DWORD& style, DWORD& exStyle)
{
    style = WS_POPUP;

    // タスクバー・Alt+Tab に出すのは、ウィンドウモードのメインウィンドウだけ
    const bool showInTaskbar = (mode == DisplayMode::Windowed) && isMain;
    exStyle = showInTaskbar ? WS_EX_APPWINDOW : WS_EX_TOOLWINDOW;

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

    m_TypeName = (desc.typeName != nullptr) ? desc.typeName : "";
    m_Width    = desc.width;
    m_Height   = desc.height;
    m_Mode     = desc.mode;
    m_Pinned   = desc.pinned;
    m_IsMain   = desc.isMain;
    m_UseImGui = desc.useImGui;

    DWORD style = 0, exStyle = 0;
    CalcStyle(m_Mode, m_Pinned, m_IsMain, style, exStyle);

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

    // 今の DPI（ウィンドウを置いたモニターの表示スケール。DPI 対応を宣言していなければ常に 96）
    m_Dpi = GetDpiForWindow(hWnd);
    if (m_Dpi == 0)
    {
        m_Dpi = kBaseDpi;
    }

    // WS_EX_LAYERED を付けて生成したので、表示する前に不透明度 100% を指定する（呼ばないと表示されない）
    SetLayeredWindowAttributes(hWnd, 0, 255, LWA_ALPHA);
    m_Layered = true;

    // 表示する。メインウィンドウは前面に出して操作できるようにする。
    // それ以外（ボタンで開くウィンドウ・起動時に開き直すウィンドウなど）は、
    // ユーザーが使っているアプリからフォーカスを奪わないように、アクティブにせずに表示する
    if (m_IsMain)
    {
        ShowWindow(hWnd, SW_SHOWNORMAL);
        UpdateWindow(hWnd);
        SetFocus(hWnd);
    }
    else
    {
        ShowWindow(hWnd, SW_SHOWNA);
        UpdateWindow(hWnd);
    }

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
    CalcStyle(m_Mode, m_Pinned, m_IsMain, style, wantExStyle);

    // ---- 1. Alt+Tab・タスクバーへの出し方（WS_EX_TOOLWINDOW / WS_EX_APPWINDOW）----
    //   全体モードが変わったときだけ変化する。表示中に付け替えても
    //   タスクバーと Alt+Tab の一覧にすぐ反映されないため「隠す → 変更 → 再表示」で行う。
    //   隠すと Windows がほかのアプリのウィンドウをアクティブにして前面へ出すので、
    //   アクティブだったかを覚えておき、最後にアクティブへ戻す
    const LONG_PTR curExStyle = GetWindowLongPtr(m_hWnd, GWL_EXSTYLE);
    bool wasActive = false;
    if ((curExStyle & kModeExStyleMask) != (wantExStyle & kModeExStyleMask))
    {
        wasActive = (GetForegroundWindow() == m_hWnd);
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

    // ---- 3. 隠す前にアクティブだったなら、アクティブに戻す ----------------------------
    //   ユーザーが操作していたウィンドウ（全体モードを切り替えたメインウィンドウ）なので、前面に戻してよい。
    //   メインがアクティブになると、ほかのウィンドウもメインのすぐ後ろへ並び直される（WindowManager）
    if (wasActive)
    {
        SetForegroundWindow(m_hWnd);
    }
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

    // カーソルが UIElement の上にあるときは受け取る。
    //   画素の読み戻しは 1〜2 フレーム遅れるので、出たばかりのボタンに乗った直後でも
    //   クリックが下のウィンドウへ抜けないようにする（UIElement の判定は形で行うので遅れない）
    if (m_UICanvas != nullptr)
    {
        POINT cursor{};
        GetCursorPos(&cursor);
        ScreenToClient(m_hWnd, &cursor);
        const bool inside = cursor.x >= 0 && cursor.y >= 0 &&
            cursor.x < static_cast<LONG>(m_Width) && cursor.y < static_cast<LONG>(m_Height);
        if (inside && m_UICanvas->HitTest(static_cast<float>(cursor.x), static_cast<float>(cursor.y)))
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
//   ・UIElement の上で左ボタンを押したときは UI へ渡す（ドラッグしない）。
//     離すまでキャプチャして、UI へ動きと離したことを渡す。UIElement の上の右クリックは無視する
//------------------------------------------------------------------------------
bool CWindow::IsImGuiUsingMouse() const
{
    // Release では ImGui のコンテキストを作らないので、常に false
    return m_UseImGui
        && ImGui::GetCurrentContext() != nullptr
        && ImGui::GetIO().WantCaptureMouse;
}

void CWindow::SetUICanvas(UICanvas* canvas)
{
    if (m_UICanvas == canvas)
    {
        return;
    }

    // 押している最中に外す場合は、前の UI の操作をやめてから差し替える
    CancelUICapture();
    m_UICanvas = canvas;
}

void CWindow::CancelUICapture()
{
    if (!m_UICaptured)
    {
        return;
    }

    // 先にフラグを下ろす（ReleaseCapture で届く WM_CAPTURECHANGED から再び呼ばれても何もしないように）
    m_UICaptured = false;
    if (m_UICanvas != nullptr)
    {
        m_UICanvas->CancelCapture();
    }
    if (m_hWnd != nullptr && GetCapture() == m_hWnd)
    {
        ReleaseCapture();
    }
}

void CWindow::CancelUIEdit()
{
    if (!m_UIEditing)
    {
        return;
    }

    // 先にフラグを下ろす（ReleaseCapture で届く WM_CAPTURECHANGED から再び呼ばれても何もしないように）
    m_UIEditing = false;
#if USE_DEBUG_UI
    UIDebugEditor::CancelAltPress();
#endif
    if (m_hWnd != nullptr && GetCapture() == m_hWnd)
    {
        ReleaseCapture();
    }
}

void CWindow::OnLButtonDown(int x, int y)
{
    if (IsImGuiUsingMouse())
    {
        return;
    }

    // 押されたことを知らせる（UIElement の上・Alt+左ボタンでも知らせる）
    if (m_OnMouseDown)
    {
        m_OnMouseDown();
    }

#if USE_DEBUG_UI
    // Debug：Alt+左ボタンで UIElement を選ぶ・ドラッグで動かす（UI Editor。押したことにはせず、ウィンドウのドラッグもしない）
    if (m_UICanvas != nullptr && (GetKeyState(VK_MENU) & 0x8000) != 0)
    {
        if (UIDebugEditor::BeginAltPress(*m_UICanvas, static_cast<float>(x), static_cast<float>(y)))
        {
            m_UIEditing = true;
            SetCapture(m_hWnd);   // UIElement の外やウィンドウの外へ動かしても、離すまで受け取る
        }
        return;
    }
#endif

    // UIElement の上なら UI へ渡す。
    //   UIElement の判定は形で行う（画素の読み戻しを待たない）ので、出たばかりのボタンでもすぐに押せる
    if (m_UICanvas != nullptr && m_UICanvas->OnMouseDown(static_cast<float>(x), static_cast<float>(y)))
    {
        m_UICaptured = true;
        SetCapture(m_hWnd);   // ボタンの外へずらしても、離すまで受け取る
        return;
    }

    // 描画部分の上で押したときだけ（透明部分から下へ通すまでの数フレームの間に押された場合は除く）
    if (!m_CursorOnDrawn)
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

void CWindow::OnMouseMove(int x, int y)
{
#if USE_DEBUG_UI
    // Debug：UI Editor で UIElement をドラッグしている
    if (m_UIEditing)
    {
        UIDebugEditor::AltMove(static_cast<float>(x), static_cast<float>(y));
        return;
    }
#endif

    // UICanvas へカーソルの動きを渡す（押している UIElement があれば、その UIElement が動きを受け取る）
    if (m_UICanvas != nullptr)
    {
        m_UICanvas->OnMouseMove(static_cast<float>(x), static_cast<float>(y));
    }
    if (m_UICaptured)
    {
        return;   // UI を操作している間はドラッグしない
    }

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
        //   （距離はウィンドウのあるモニターの表示スケールに合わせた値。GetSystemMetrics は起動時の表示スケールの値になるため）
        if (std::abs(dx) < GetSystemMetricsForDpi(SM_CXDRAG, m_Dpi) && std::abs(dy) < GetSystemMetricsForDpi(SM_CYDRAG, m_Dpi))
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

void CWindow::OnDpiChanged(UINT dpi, const RECT& suggested)
{
    if (dpi == 0)
    {
        dpi = kBaseDpi;
    }
    // 自分で先に合わせた（RefreshDpi）後に、Windows から遅れて届いたときは何もしない
    //   （そのとき Windows が示す大きさは古い DPI から計算したものなので、使うと大きくなりすぎる）
    if (dpi == m_Dpi)
    {
        return;
    }

    const uint32_t oldDpi = m_Dpi;
    m_Dpi = dpi;

    // 基本は Windows が示す位置・大きさにする（新しい表示スケールに合わせた大きさで、モニターを行き来し続けない位置）
    int       x = suggested.left;
    int       y = suggested.top;
    const int w = suggested.right - suggested.left;
    const int h = suggested.bottom - suggested.top;

    // ドラッグで移している最中は、つかんだ点がカーソルの下に残るように位置を決め直す。
    //   ウィンドウの大きさが拡大率の比で変わるので、つかんだ点のウィンドウ内の位置も同じ比で伸び縮みさせる
    if (m_DragState == DragState::Dragging && oldDpi != 0)
    {
        const double ratio = static_cast<double>(m_Dpi) / static_cast<double>(oldDpi);
        const int grabX = static_cast<int>(std::lround((m_DragStartCursor.x - m_DragStartWindowPos.x) * ratio));
        const int grabY = static_cast<int>(std::lround((m_DragStartCursor.y - m_DragStartWindowPos.y) * ratio));

        // 続きのドラッグも同じつかみ位置で動くように、押したときのウィンドウ位置を置き換える
        m_DragStartWindowPos.x = m_DragStartCursor.x - grabX;
        m_DragStartWindowPos.y = m_DragStartCursor.y - grabY;

        POINT cursor{};
        GetCursorPos(&cursor);
        x = cursor.x - grabX;
        y = cursor.y - grabY;
    }

    // 大きさが変わると WM_SIZE が届き、m_Width / m_Height が変わる（描画先は描画の前に合わせる）
    SetWindowPos(m_hWnd, nullptr, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);

    if (m_OnDpiChanged)
    {
        m_OnDpiChanged(GetScale());
    }
}

void CWindow::RefreshDpi()
{
    if (m_hWnd == nullptr)
    {
        return;
    }

    const HMONITOR monitor = MonitorFromWindow(m_hWnd, MONITOR_DEFAULTTONEAREST);
    UINT dpiX = kBaseDpi;
    UINT dpiY = kBaseDpi;
    if (monitor == nullptr || FAILED(GetDpiForMonitor(monitor, MDT_EFFECTIVE_DPI, &dpiX, &dpiY)) || dpiX == 0 || dpiX == m_Dpi)
    {
        return;   // 変わっていない（取れないときも何もしない）
    }

    // Windows の代わりに、今の大きさを拡大率の比で伸び縮みさせた位置・大きさを示す（上端・横の中心を基準）。
    //   この後 WindowManager が設定から大きさを決め直すので、ここは目安でよい
    RECT rc{};
    GetWindowRect(m_hWnd, &rc);
    const double ratio   = static_cast<double>(dpiX) / static_cast<double>(m_Dpi);
    const LONG   w       = static_cast<LONG>(std::lround((rc.right - rc.left) * ratio));
    const LONG   h       = static_cast<LONG>(std::lround((rc.bottom - rc.top) * ratio));
    const LONG   centerX = (rc.left + rc.right) / 2;
    const RECT   suggested{ centerX - w / 2, rc.top, centerX - w / 2 + w, rc.top + h };
    OnDpiChanged(dpiX, suggested);
}

void CWindow::OnLButtonUp(int x, int y)
{
#if USE_DEBUG_UI
    // Debug：UI Editor の操作を終える
    if (m_UIEditing)
    {
        m_UIEditing = false;   // 先に下ろす（ReleaseCapture で届く WM_CAPTURECHANGED で取り消さないように）
        UIDebugEditor::AltRelease(static_cast<float>(x), static_cast<float>(y));
        ReleaseCapture();
        return;
    }
#endif

    // UIElement を押していたなら、UI へ離したことを渡す（UIElement の上で離せばクリック）
    if (m_UICaptured)
    {
        m_UICaptured = false;   // 先に下ろす（ReleaseCapture で届く WM_CAPTURECHANGED で取り消さないように）
        if (m_UICanvas != nullptr)
        {
            m_UICanvas->OnMouseUp(static_cast<float>(x), static_cast<float>(y));
        }
        ReleaseCapture();
        return;
    }

    if (m_DragState == DragState::None)
    {
        return;
    }

    // Pressed のまま離した場合は「クリック」。IWindowContent に渡す処理は必要になったときに追加する
    m_DragState = DragState::None;
    ReleaseCapture();
}

void CWindow::OnRButtonDown()
{
    if (IsImGuiUsingMouse())
    {
        return;
    }

    // 押されたことを知らせる
    if (m_OnMouseDown)
    {
        m_OnMouseDown();
    }
}

void CWindow::OnRButtonUp(int x, int y)
{
    if (!m_CursorOnDrawn || IsImGuiUsingMouse())
    {
        return;
    }

    // UIElement の上の右クリックは、簡易設定 UI を開かない
    if (m_UICanvas != nullptr && m_UICanvas->HitTest(static_cast<float>(x), static_cast<float>(y)))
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

bool CWindow::SetClientRect(int x, int y, uint32_t width, uint32_t height)
{
    if (m_hWnd == nullptr || width == 0 || height == 0)
    {
        return false;
    }

    // クライアント領域の四角形からウィンドウ全体の四角形を計算（枠なしなので同じ）
    const DWORD style   = static_cast<DWORD>(GetWindowLongPtr(m_hWnd, GWL_STYLE));
    const DWORD exStyle = static_cast<DWORD>(GetWindowLongPtr(m_hWnd, GWL_EXSTYLE));
    RECT rc = { x, y, x + static_cast<LONG>(width), y + static_cast<LONG>(height) };
    AdjustWindowRectEx(&rc, style, FALSE, exStyle);

    // 位置と大きさを同時に変える（WM_SIZE が届き、m_Width / m_Height が更新される）
    return SetWindowPos(m_hWnd, nullptr, rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top,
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
    // 左ボタンを離したときは、ImGui より先に処理する。
    //   ImGui は離したときにマウスのキャプチャを解除するため、先に ImGui へ渡すと
    //   WM_CAPTURECHANGED が届いて UI の操作が取り消され、クリックにならない。
    //   先にこちらで解除しておけば、ImGui 側の解除は何もしない（離したことは ImGui にも伝わる）。
    if (msg == WM_LBUTTONUP)
    {
        OnLButtonUp(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
    }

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
        OnLButtonDown(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
        break;

    case WM_MOUSEMOVE:
        OnMouseMove(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
        break;

    case WM_CAPTURECHANGED:
        // 別のウィンドウにキャプチャを取られた（Alt+Tab など）ときはドラッグと UI の操作をやめる
        if (reinterpret_cast<HWND>(lp) != m_hWnd)
        {
            m_DragState = DragState::None;
            CancelUICapture();
            CancelUIEdit();
        }
        break;

    case WM_RBUTTONDOWN:
        OnRButtonDown();
        break;

    case WM_RBUTTONUP:
        OnRButtonUp(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
        break;

    case WM_DPICHANGED:
        // 表示スケールの違うモニターへ移った・表示スケールの設定が変わった（Per-Monitor V2 のときだけ届く）
        //   wp の上位 16 ビットが新しい DPI（下位と同じ）、lp が Windows の示す位置・大きさ
        OnDpiChanged(HIWORD(wp), *reinterpret_cast<const RECT*>(lp));
        return 0;

    case WM_SETTINGCHANGE:   // 表示スケールの設定が変わったとき（WM_DPICHANGED がすぐには届かないことがあるため）
    case WM_DISPLAYCHANGE:   // 解像度・モニターの構成が変わったとき
        RefreshDpi();
        break;

    case WM_ACTIVATE:
        // アクティブになった（WA_ACTIVE / WA_CLICKACTIVE）。アクティブでなくなったとき（WA_INACTIVE）は何もしない
        if (LOWORD(wp) != WA_INACTIVE && m_OnActivated)
        {
            m_OnActivated();
        }
        break;

    case WM_CLOSE:
        // 閉じる処理を任されていれば、すぐには破棄しない（WindowManager が IWindowContent・描画先と一緒に破棄する）
        if (m_OnCloseRequested)
        {
            m_OnCloseRequested();
            return 0;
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
