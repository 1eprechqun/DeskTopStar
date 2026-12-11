#pragma once

#include <Windows.h>
#include <cstdint>
#include <functional>
#include <string>

class UICanvas;   // system/ui/UICanvas.h

/**
 * @brief 全体の表示モードです。
 * @details アプリ全体で 1 つだけ持つ設定。ウィンドウは「全体モード＋自分のピン」から状態を決める。
 */
enum class DisplayMode
{
    Topmost,    ///< 最前面モード：全ウィンドウが最前面・Alt+Tab とタスクバーに出ない
    Windowed,   ///< ウィンドウモード：メインだけ Alt+Tab とタスクバーに出る・最前面ではない（ピンありだけ最前面）
};

/**
 * @brief ウィンドウの大きさを変えるときに、動かさない位置（基準）です。
 */
enum class ResizeAnchor
{
    TopLeft,    ///< 左上を固定（右と下へ伸び縮み）
    TopCenter,  ///< 上端と横の中心を固定（左右へ同じだけ伸び縮み、下へ伸び縮み）
};

/**
 * @brief ウィンドウ生成時の設定です。
 */
struct WindowDesc
{
    static constexpr int kAutoPos = INT32_MIN;  ///< 位置の自動指定（プライマリモニターの作業領域の中央）

    LPCTSTR     title    = TEXT("");
    const char* typeName = "";                   ///< 種類名（大きさの設定を引くときの名前。WindowSizeConfig）
    uint32_t    width    = 0;                    ///< クライアント領域の横幅
    uint32_t    height   = 0;                    ///< クライアント領域の縦幅
    int         x        = kAutoPos;             ///< 左上の位置（スクリーン座標）
    int         y        = kAutoPos;
    DisplayMode mode     = DisplayMode::Windowed;///< 生成時の全体モード（呼び出し側が現在の全体モードを渡す）
    bool        pinned   = false;                ///< 生成時のピン状態
    bool        isMain   = false;                ///< メインウィンドウか（閉じたらアプリを終了する）
    bool        useImGui = false;                ///< ImGui にメッセージを渡すか
};

/**
 * @brief ウィンドウ1枚を表すクラスです
 * @details GWLP_USERDATA に this を保存するため、コピーとムーブは禁止しています。
 *          枠・タイトルバーは持たない（どちらのモードも WS_POPUP）。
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

    // ---- 表示状態（全体モード＋ピン） ------------------------------------------
    /// 全体モードを設定して状態を適用する（全体モードが変わったときに呼ばれる）
    void SetDisplayMode(DisplayMode mode);
    /// ピンを設定して状態を適用する
    void SetPinned(bool pinned);

    // ---- クリックの通し方 --------------------------------------------------------
    /// WS_EX_LAYERED の付け外し（クリックを下に通すために必要な前提のスタイル）。
    /// 生成時に付けるので、通常は呼ぶ必要はない
    void SetLayered(bool enable);
    /// WS_EX_TRANSPARENT の付け外し。
    /// 付けるとマウスがこのウィンドウを素通りして、下のウィンドウに届く（WS_EX_LAYERED と組み合わせたときだけ効く）
    void SetClickThrough(bool enable);

    // ---- 描画部分の判定とクリックの自動切り替え ------------------------------------
    /// 毎フレーム呼ぶ。カーソル位置の画素（CRenderTarget が読み戻した結果）から
    /// 「描画部分の上にいるか」を判定し、クリックを受け取るか下へ通すかを切り替える
    void UpdateHitTest(bool cursorInside, float cursorAlpha);
    /// 最後の判定で、カーソルが描画部分の上にあったか
    bool  IsCursorOnDrawn()      const { return m_CursorOnDrawn; }
    /// 「描画部分」とみなすアルファのしきい値（0〜1）
    void  SetHitAlphaThreshold(float threshold) { m_HitAlphaThreshold = threshold; }
    float GetHitAlphaThreshold() const { return m_HitAlphaThreshold; }
    /// 自動切り替えの有効・無効（Debug 用。無効にすると常にクリックを受け取る）
    void  SetAutoClickThrough(bool enable);
    bool  IsAutoClickThrough()   const { return m_AutoClickThrough; }

    // ---- マウス操作：ドラッグでの移動と右クリック ----------------------------------
    /// 位置ロック。ロック中はドラッグで動かない
    /// （大きさの変更や本設定画面への切り替えなど、プログラムからの移動は行う）
    void SetPositionLocked(bool locked) { m_PositionLocked = locked; }
    bool IsPositionLocked() const { return m_PositionLocked; }
    /// ドラッグでウィンドウを移動している最中か
    bool IsDragging() const { return m_DragState == DragState::Dragging; }

    /// 描画部分が右クリックされたときに呼ばれる処理（引数はクライアント座標）
    using RightClickHandler = std::function<void(int x, int y)>;
    void SetOnRightClick(RightClickHandler handler) { m_OnRightClick = std::move(handler); }

    /// このウィンドウでマウスの左・右ボタンが押されたときに呼ばれる処理
    /// （ImGui のパネルの上で押したときは呼ばない。WindowManager が「選んでいるウィンドウ」を決めるのに使う）
    using MouseDownHandler = std::function<void()>;
    void SetOnMouseDown(MouseDownHandler handler) { m_OnMouseDown = std::move(handler); }

    /// このウィンドウがアクティブになったときに呼ばれる処理（タスクバー・Alt+Tab・クリックなど。WM_ACTIVATE）
    using ActivatedHandler = std::function<void()>;
    void SetOnActivated(ActivatedHandler handler) { m_OnActivated = std::move(handler); }

    // ---- 表示スケール（高 DPI）----------------------------------------------------
    /// 表示スケールの違うモニターへ移った・表示スケールの設定が変わったときに呼ばれる処理（WM_DPICHANGED）。
    /// 呼ばれた時点で、位置・大きさは Windows が示したもの（新しい表示スケールに合わせた値）に変わっている。
    /// 引数は新しい拡大率（GetScale と同じ）
    using DpiChangedHandler = std::function<void(float scale)>;
    void SetOnDpiChanged(DpiChangedHandler handler) { m_OnDpiChanged = std::move(handler); }

    /// 表示スケール 100% のときの DPI
    static constexpr uint32_t kBaseDpi = 96;
    /// 今の DPI（96＝100%、120＝125%、144＝150%）。ウィンドウのあるモニターの表示スケールで決まる
    uint32_t GetDpi()   const { return m_Dpi; }
    /// 今の拡大率（DPI ÷ 96。100%＝1.0、150%＝1.5）
    float    GetScale() const { return static_cast<float>(m_Dpi) / static_cast<float>(kBaseDpi); }

    // ---- 閉じる ------------------------------------------------------------------
    /// 閉じる操作（Alt+F4 など。WM_CLOSE）を受けたときに呼ばれる処理。
    /// 設定すると、すぐには破棄せずにこの処理へ任せる（WindowManager が破棄を予約する）。
    /// 設定しないときは、すぐに破棄する（メインウィンドウはアプリを終了する）
    using CloseHandler = std::function<void()>;
    void SetOnCloseRequested(CloseHandler handler) { m_OnCloseRequested = std::move(handler); }

    // ---- UICanvas -----------------------------------------------------------------
    /// マウスの入力を渡す UICanvas（nullptr で外す。UI を破棄する前に外すこと）。
    /// UIElement の上で押した左ボタンは UI へ渡し、ドラッグにはしない。UIElement の上の右クリックは無視する
    void SetUICanvas(UICanvas* canvas);
    UICanvas* GetUICanvas() const { return m_UICanvas; }

    // ---- 大きさの変更 ----------------------------------------------------------
    /// クライアント領域の大きさを変える。anchor の位置は動かさない
    /// @details 実際のサイズは WM_SIZE で m_Width / m_Height に入る。
    ///          描画先（スワップチェーン）は、描画の前にサイズの違いを見て合わせる（WindowManager）
    bool ResizeClient(uint32_t width, uint32_t height, ResizeAnchor anchor);
    /// クライアント領域の左上の位置（スクリーン座標）と大きさを変える。
    /// プログラムからの移動なので、位置ロック中でも動かす（本設定画面への切り替えなど）
    bool SetClientRect(int x, int y, uint32_t width, uint32_t height);

    HWND        GetHWnd()        const { return m_hWnd; }
    /// 種類名（大きさの設定を引くときの名前）
    const std::string& GetTypeName() const { return m_TypeName; }
    uint32_t    GetWidth()       const { return m_Width; }
    uint32_t    GetHeight()      const { return m_Height; }
    DisplayMode GetDisplayMode() const { return m_Mode; }
    bool        IsPinned()       const { return m_Pinned; }
    bool        IsLayered()      const { return m_Layered; }
    bool        IsClickThrough() const { return m_ClickThrough; }
    bool        IsMain()         const { return m_IsMain; }
    /// ImGui にメッセージを渡し、Debug の ImGui をこのウィンドウに描くか
    bool        UsesImGui()      const { return m_UseImGui; }
    bool        IsAlive()        const { return m_hWnd != nullptr; }

    /// 実際に最前面に置かれる条件：最前面モード、またはピンあり
    bool IsTopmostEffective() const { return m_Mode == DisplayMode::Topmost || m_Pinned; }

private:
    static LRESULT CALLBACK WndProc(HWND hWnd, UINT msg, WPARAM wp, LPARAM lp);   // 入口（static）
    LRESULT HandleMessage(UINT msg, WPARAM wp, LPARAM lp);                       // 実処理（インスタンス）

    /// 全体モードとピンから、スタイル・拡張スタイルを計算する（isMain：メインウィンドウか）
    static void CalcStyle(DisplayMode mode, bool pinned, bool isMain, DWORD& style, DWORD& exStyle);

    /// 「全体モード＋ピン」から実際の状態（Alt+Tab・タスクバー表示、最前面）を適用する。
    /// モード変更・ピン変更のどちらもこの 1 つの関数を通す。
    void ApplyState();

    /// 透明な部分にカーソルがあっても、クリックを受け取り続ける条件。
    /// （このウィンドウがマウスをキャプチャ中・ボタンを押したまま・UIElement の上にある）
    bool ShouldKeepReceiving() const;

    /// 透明な部分に出てから、クリックを下に通すまでのフレーム数（縁でのちらつき防止）
    static constexpr int kPassThroughDelayFrames = 3;

    /// ドラッグの状態
    enum class DragState
    {
        None,       ///< 何もしていない
        Pressed,    ///< 描画部分で左ボタンを押した（まだ動いていない。ここで離せばクリック）
        Dragging,   ///< 一定以上動いたので、ウィンドウを移動中
    };

    // マウスのメッセージ処理（座標はクライアント座標）
    void OnLButtonDown(int x, int y);
    void OnMouseMove(int x, int y);
    void OnLButtonUp(int x, int y);
    void OnRButtonDown();
    void OnRButtonUp(int x, int y);
    /// UICanvas に渡していた左ボタンの操作を、クリックにせずにやめる（キャプチャを失ったときなど）
    void CancelUICapture();
    /// Debug の UI Editor の操作（Alt+左ボタン）をやめる（キャプチャを失ったときなど）
    void CancelUIEdit();

    /// Debug で ImGui のパネルがマウスを使っているか（そのときはドラッグ・右クリックをしない）
    bool IsImGuiUsingMouse() const;

    /// 表示スケールが変わった（WM_DPICHANGED）。dpi は新しい DPI、suggested は Windows が示す位置・大きさ
    void OnDpiChanged(UINT dpi, const RECT& suggested);
    /// ウィンドウのいるモニターの DPI を調べ、変わっていれば WM_DPICHANGED と同じ処理をする。
    /// 設定アプリで表示スケールを変えたとき、WM_DPICHANGED がすぐには届かないことがあるため
    /// （次にウィンドウを動かしたときに遅れて届く）、設定が変わった知らせを受けたときに呼ぶ
    void RefreshDpi();

    HWND        m_hWnd     = nullptr;
    std::string m_TypeName;              // 種類名
    uint32_t    m_Width    = 0;
    uint32_t    m_Height   = 0;
    DisplayMode m_Mode     = DisplayMode::Windowed;
    bool        m_Pinned   = false;
    bool        m_Layered      = false;  // WS_EX_LAYERED が付いているか
    bool        m_ClickThrough = false;  // WS_EX_TRANSPARENT が付いているか

    float       m_HitAlphaThreshold = 0.1f;  // 「描画部分」とみなすアルファ
    bool        m_CursorOnDrawn     = false; // 最後の判定でカーソルが描画部分の上にあったか
    bool        m_AutoClickThrough  = true;  // クリックの自動切り替えを行うか
    int         m_OffDrawnFrames    = 0;     // 描画部分から外れて何フレームたったか

    bool        m_PositionLocked    = false;            // 位置ロック（生成時は常にオフ）
    DragState   m_DragState         = DragState::None;  // ドラッグの状態
    POINT       m_DragStartCursor{};                    // 押したときのカーソル位置（スクリーン座標）
    POINT       m_DragStartWindowPos{};                 // 押したときのウィンドウ左上（スクリーン座標）
    RightClickHandler m_OnRightClick;                   // 右クリックされたときの処理
    MouseDownHandler  m_OnMouseDown;                    // マウスのボタンが押されたときの処理
    ActivatedHandler  m_OnActivated;                    // アクティブになったときの処理
    DpiChangedHandler m_OnDpiChanged;                   // 表示スケールが変わったときの処理
    uint32_t    m_Dpi               = kBaseDpi;         // 今の DPI（生成時と WM_DPICHANGED で決める）
    CloseHandler m_OnCloseRequested;                    // 閉じる操作を受けたときの処理（ないときはすぐに破棄する）
    UICanvas*   m_UICanvas          = nullptr;          // マウスの入力を渡す UICanvas（持ち主は外側）
    bool        m_UICaptured        = false;            // UIElement を左ボタンで押している最中か
    bool        m_UIEditing         = false;            // Debug：UI Editor の操作（Alt+左ボタン）の最中か
    bool        m_IsMain   = false;
    bool        m_UseImGui = false;
};