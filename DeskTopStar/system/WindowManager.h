#pragma once

#include <Windows.h>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include "CWindow.h"

class IWindowContent;
class UICanvas;
class UIHoverGroup;
class CRenderTarget;

/**
 * @brief ウィンドウを生成するときの設定です（WindowManager::Create に渡す）。
 * @details 大きさ・全体モード・ピンは WindowManager が決める。
 *          ・大きさ：種類名から WindowSizeConfig で計算する（種類名は先に RegisterType しておく）
 *          ・全体モード：今の全体モード
 *          ・ピン：生成元から引き継ぐ（生成元がないときはオフ）
 *          ・位置ロック：常にオフ
 */
struct WindowCreateDesc
{
    LPCTSTR     title    = TEXT("");
    const char* typeName = "";                    ///< 種類名（WindowSizeConfig に登録した名前）
    int         x        = WindowDesc::kAutoPos;  ///< 左上の位置（スクリーン座標。省略すると作業領域の中央）
    int         y        = WindowDesc::kAutoPos;
    bool        isMain   = false;                 ///< メインウィンドウか（閉じたらアプリを終了する。1 枚だけ）
    bool        useImGui = false;                 ///< Debug の ImGui をこのウィンドウで扱うか（1 枚だけ）
};

/// ウィンドウを指す番号（0 は「なし」。破棄されても使い回さない）
using WindowId = uint32_t;
constexpr WindowId kInvalidWindowId = 0;

/**
 * @brief 登録したウィンドウを初めて開くときの位置の基準です（プライマリモニターの作業領域のどこか）。
 */
enum class WindowAnchor
{
    Center,        ///< 中央（ずらし量は右・下へのずれ）
    TopLeft,       ///< 左上の角から内側へ
    TopRight,      ///< 右上の角から内側へ
    BottomLeft,    ///< 左下の角から内側へ
    BottomRight,   ///< 右下の角から内側へ
    MainBottomLeft,   ///< メインウィンドウの左下の角から内側へ（メインウィンドウがなければ作業領域の左下）
};

/**
 * @brief 登録しておくウィンドウの定義です（WindowManager::RegisterDefinition に渡す）。
 * @details 開く位置は前回閉じた位置（ユーザー用の設定に保存する）。初めて開くときは firstAnchor・firstOffset で決める。
 *          どちらも、作業領域からはみ出すときは中に収まるようにずらす。
 */
struct WindowDefinition
{
    std::basic_string<TCHAR> title;                                    ///< タイトル（タスクバーなどに出る）
    std::string              typeName;                                 ///< 大きさの種類名（WindowSizeConfig に登録した名前）
    WindowAnchor             firstAnchor  = WindowAnchor::Center;      ///< 初めて開くときの位置の基準
    int                      firstOffsetX = 0;                         ///< 基準からのずらし量（角なら内側へ、中央なら右・下へ。表示スケール 100% のときの値）
    int                      firstOffsetY = 0;
    std::function<std::unique_ptr<IWindowContent>()> createContent;   ///< 開くたびに IWindowContent を作る（なければ IWindowContent なし）
    bool                     restoreLater = false;                     ///< true なら起動時（RestoreOpenWindows）には開かず、RestorePendingWindow で開き直す（ゲームの画面に入ってから開きたいウィンドウ用）
};

/**
 * @brief すべてのウィンドウをまとめて管理するクラスです。
 * @details ・全体モードを持ち、変えると全ウィンドウへ適用する
 *          ・生成窓口：生成元を受け取り、全体モード・ピン・大きさを決めて生成する
 *          ・生成・破棄は予約して、毎フレームの更新の頭でまとめて行う（閉じたウィンドウもここで片付ける）
 *          ・生成元が閉じられたら、そこから作ったウィンドウ（孫も含む）も一緒に閉じる
 *          ・ウィンドウの定義を名前で登録しておき、ボタンなどから開く・閉じる（同じ登録名は全体で 1 枚だけ）
 *          ・ウィンドウごとに描画先（CRenderTarget）・UICanvas・IWindowContent を持つ。
 *            IWindowContent は重ねて持てる（一番上だけを表示し、外すと下の IWindowContent に戻る）
 *          ・毎フレーム、全ウィンドウの IWindowContent を更新し、描画する
 */
class WindowManager
{
public:
    WindowManager() = delete;

    // ---- 初期化・終了 ----------------------------------------------------------
    /// 初期化（ウィンドウクラスの登録の後、最初のウィンドウを生成する前に呼ぶ）
    static void Initialize(HINSTANCE hInst, DisplayMode initialMode);
    /// 描画先を持っていないウィンドウに描画先を作る（Renderer::Init の後に呼ぶ）。
    /// これより後に生成したウィンドウは、生成したときに作る
    static bool CreateRenderTargets();
    /// 全ウィンドウの IWindowContent を外し、UICanvas を破棄する（UIRenderer::Dispose の前に呼ぶ）
    static void DisposeContentsAndUI();
    /// 全ウィンドウの描画先を破棄する（Renderer::Dispose の前に呼ぶ）
    static void DisposeRenderTargets();
    /// 全ウィンドウを破棄する（ウィンドウクラスの登録を解除する前に呼ぶ）
    static void Shutdown();

    // ---- 全体モード ------------------------------------------------------------
    static DisplayMode GetDisplayMode();
    /// 全体モードを変え、全ウィンドウへ適用する（ピンの状態は各ウィンドウが持ったまま）
    static void SetDisplayMode(DisplayMode mode);

    // ---- 生成窓口 --------------------------------------------------------------
    /**
     * @brief ウィンドウをすぐに生成します。
     * @param desc    生成の設定
     * @param creator 生成元のウィンドウ（ないときは nullptr）。ピンはここから引き継ぐ
     * @return 生成したウィンドウ（失敗したら nullptr）。持ち主は WindowManager
     * @details 起動時など、毎フレームの処理の外で使う。IWindowContent の処理やパネルの中からは RequestCreate を使う
     */
    static CWindow* Create(const WindowCreateDesc& desc, const CWindow* creator);

    // ---- 生成・破棄の予約 --------------------------------------------------------
    /**
     * @brief ウィンドウの生成を予約します（次の Update の頭で生成し、content を載せる）。
     * @param desc    生成の設定（文字列は写しておくので、呼んだ後に消えてもよい）
     * @param creator 生成元のウィンドウ（ないときは nullptr）。ピンは予約したときの状態で引き継ぐ
     * @param content 載せる IWindowContent（nullptr なら IWindowContent なし）。生成に失敗したときは破棄する
     * @return 生成するウィンドウの番号（予約した時点で決まる）
     * @details IWindowContent の処理やパネルの中からでも安全に呼べる
     */
    static WindowId RequestCreate(const WindowCreateDesc& desc, const CWindow* creator, std::unique_ptr<IWindowContent> content);
    /**
     * @brief ウィンドウの破棄を予約します（次の Update の頭で、IWindowContent・UICanvas・描画先と一緒に破棄する）。
     * @details メインウィンドウのときは閉じる操作を送り、アプリを終了する。
     *          メインウィンドウ以外を Alt+F4 などで閉じたときも、この予約になる。
     *          このウィンドウを生成元にして作ったウィンドウ（孫も含む）も一緒に閉じる
     */
    static void RequestClose(const CWindow* window);
    /// 番号でウィンドウの破棄を予約する（生成の予約中なら、予約ごと取り消す）
    static void RequestCloseById(WindowId id);

    // ---- 番号 --------------------------------------------------------------------
    /// ウィンドウの番号（管理していないウィンドウは kInvalidWindowId）
    static WindowId GetId(const CWindow* window);
    /// 番号のウィンドウ（生成の予約中・破棄した後は nullptr）
    static CWindow* GetWindowById(WindowId id);

    // ---- 登録したウィンドウ ------------------------------------------------------
    /// ウィンドウの定義を名前で登録する（起動時に呼ぶ。同じ名前なら置き換える）
    static void RegisterDefinition(const std::string& name, WindowDefinition definition);
    /// 登録したウィンドウを開く（生成を予約する）。開いていれば何もせず、その番号を返す。
    /// 生成元は、ピンを引き継ぎ、閉じられたら一緒に閉じる相手。登録されていなければ kInvalidWindowId
    static WindowId Open(const std::string& name, const CWindow* creator);
    /// 登録したウィンドウを閉じる（破棄を予約する）。開いていなければ何もしない
    static void Close(const std::string& name);
    /// 閉じていれば開き、開いていれば閉じる（ボタンを押したときに呼ぶ）
    static void Toggle(const std::string& name, const CWindow* creator);
    /// 開いているか（生成の予約中も含む。破棄を予約した時点で false）
    static bool IsOpen(const std::string& name);

    /// 前回終了時に開いていた登録ウィンドウを開き直す（ユーザー用の設定でオンのときだけ）。
    /// 起動時、定義を登録した後に呼ぶ
    static void RestoreOpenWindows();
    /// RestoreOpenWindows で後回しにした（restoreLater の）ウィンドウを開き直す。前回開いていて、まだ開いていなければ開く。
    /// 生成元はメインウィンドウ。開き直すのは 1 回だけ（2 回目からは何もしない）
    static void RestorePendingWindow(const std::string& name);
    /// 開いている登録ウィンドウの位置と、開いていることをユーザー用の設定に記録する。
    /// 終了時、ユーザー用の設定を保存する前に呼ぶ
    static void StoreWindowStates();

    // ---- IWindowContent ------------------------------------------------------------------
    //   どれも予約だけ行い、実際の入れ替えは次の Update の頭で、頼んだ順に行う
    /// IWindowContent を載せる（重なっている IWindowContent はすべて外して破棄する。nullptr なら外すだけ）
    static void SetContent(const CWindow* window, std::unique_ptr<IWindowContent> content);
    /// 今の IWindowContent の上に、別の IWindowContent を一時的に載せる（今の IWindowContent は破棄せず、状態を持ったまま止める）
    static void PushContent(const CWindow* window, std::unique_ptr<IWindowContent> content);
    /// 一番上の IWindowContent を外して破棄し、下の IWindowContent に戻す（IWindowContent が 1 つだけのときは何もしない）
    static void PopContent(const CWindow* window);
    /// 表示している IWindowContent（一番上。入れ替えを予約している間は前の IWindowContent。ないときは nullptr）
    static IWindowContent* GetContent(const CWindow* window);
    /// 重なっている IWindowContent の数（表示している IWindowContent も含む）
    static std::size_t GetContentDepth(const CWindow* window);

    // ---- ウィンドウとその持ち物 -------------------------------------------------
    static CWindow*       GetMainWindow();
    static std::size_t    GetWindowCount();
    static CWindow*       GetWindowAt(std::size_t index);
    static UICanvas*      GetCanvas(const CWindow* window);
    static CRenderTarget* GetRenderTarget(const CWindow* window);
    /// カーソルの位置に合わせて出し入れするボタンのまとまりを設定する（持ち主はそのウィンドウの UICanvas）
    static void SetHoverGroup(const CWindow* window, UIHoverGroup* group);
    /// ウィンドウの大きさを決め直す。表示中の IWindowContent が大きさを決めるならそれに任せ（本設定画面など）、
    /// そうでなければ種類の大きさの設定（最小〜最大と割合）で決める
    static void ApplySize(CWindow& window);
    /// 種類の大きさの設定を、その種類の全ウィンドウへ適用する（1 枚ずつ ApplySize を通す）
    static void ApplySizeToType(const std::string& typeName);

    // ---- 入力の振り分け ----------------------------------------------------------
    /// 選んでいるウィンドウ（最後にマウスのボタンを押したウィンドウ。SelectWindow でも選べる）。
    /// 選んだウィンドウが閉じられたときは、メインウィンドウを返す
    static CWindow* GetSelectedWindow();
    /// ウィンドウを選ぶ（Debug のパネルの一覧から選ぶときなど）
    static void SelectWindow(const CWindow* window);

    /// 全ウィンドウの描画部分の右クリックを受け取る処理（引数は、受け取ったウィンドウとクライアント座標）。
    /// 簡易設定 UI を開くのに使う
    using RightClickHandler = std::function<void(CWindow& window, int x, int y)>;
    static void SetOnRightClick(RightClickHandler handler);

    /// ウィンドウを生成したときに呼ばれる処理（そのウィンドウの UICanvas に UIElement を作るのに使う）。
    /// 設定した後に生成したウィンドウだけが対象（それより前に生成したウィンドウには、自分で同じことをする）
    using WindowCreatedHandler = std::function<void(CWindow& window, UICanvas& canvas)>;
    static void SetOnWindowCreated(WindowCreatedHandler handler);

    // ---- 毎フレーム ------------------------------------------------------------
    /// 予約を片付けてから（閉じたウィンドウの破棄 → ウィンドウの生成 → IWindowContent の入れ替え）、全ウィンドウの IWindowContent を更新する
    static void Update(uint64_t deltaTime);
    /// 全ウィンドウを描く（大きさ合わせ → IWindowContent → UICanvas → Debug の ImGui → Present → クリックの判定）。
    /// 垂直同期を待つのは、1 フレームで最初に描いたウィンドウだけ（枚数が増えても速さが落ちないように）
    static void Draw(uint64_t deltaTime);
    /// 全ウィンドウの IWindowContent の Debug の ImGui のパネルを描く（DebugUI に登録して使う）
    static void DrawDebugUI();
};
