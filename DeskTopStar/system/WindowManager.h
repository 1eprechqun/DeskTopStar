#pragma once

#include <Windows.h>
#include <cstddef>
#include <cstdint>
#include <memory>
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

/**
 * @brief すべてのウィンドウをまとめて管理するクラスです。
 * @details ・全体モードを持ち、変えると全ウィンドウへ適用する
 *          ・生成窓口：生成元を受け取り、全体モード・ピン・大きさを決めて生成する
 *          ・ウィンドウごとに描画先（CRenderTarget）・自前 UI（UICanvas）・中身（IWindowContent）を持つ。
 *            中身は重ねて持てる（一番上だけを表示し、外すと下の中身に戻る）
 *          ・毎フレーム、全ウィンドウの中身を更新し、描画する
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
    /// 全ウィンドウの中身を外し、自前 UI を破棄する（UIRenderer::Dispose の前に呼ぶ）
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
     * @brief ウィンドウを生成します。
     * @param desc    生成の設定
     * @param creator 生成元のウィンドウ（ないときは nullptr）。ピンはここから引き継ぐ
     * @return 生成したウィンドウ（失敗したら nullptr）。持ち主は WindowManager
     */
    static CWindow* Create(const WindowCreateDesc& desc, const CWindow* creator);

    // ---- 中身 ------------------------------------------------------------------
    //   どれも予約だけ行い、実際の入れ替えは次の Update の頭で、頼んだ順に行う
    /// 中身を載せる（重なっている中身はすべて外して破棄する。nullptr なら外すだけ）
    static void SetContent(const CWindow* window, std::unique_ptr<IWindowContent> content);
    /// 今の中身の上に、別の中身を一時的に載せる（今の中身は破棄せず、状態を持ったまま止める）
    static void PushContent(const CWindow* window, std::unique_ptr<IWindowContent> content);
    /// 一番上の中身を外して破棄し、下の中身に戻す（中身が 1 つだけのときは何もしない）
    static void PopContent(const CWindow* window);
    /// 表示している中身（一番上。入れ替えを予約している間は前の中身。ないときは nullptr）
    static IWindowContent* GetContent(const CWindow* window);
    /// 重なっている中身の数（表示している中身も含む）
    static std::size_t GetContentDepth(const CWindow* window);

    // ---- ウィンドウとその持ち物 -------------------------------------------------
    static CWindow*       GetMainWindow();
    static std::size_t    GetWindowCount();
    static CWindow*       GetWindowAt(std::size_t index);
    static UICanvas*      GetCanvas(const CWindow* window);
    static CRenderTarget* GetRenderTarget(const CWindow* window);
    /// カーソルの位置に合わせて出し入れするボタンのまとまりを設定する（持ち主はそのウィンドウの UICanvas）
    static void SetHoverGroup(const CWindow* window, UIHoverGroup* group);

    // ---- 毎フレーム ------------------------------------------------------------
    /// 予約した中身の入れ替えを行ってから、全ウィンドウの中身を更新する
    static void Update(uint64_t deltaTime);
    /// 全ウィンドウを描く（大きさ合わせ → 中身 → 自前 UI → Debug の ImGui → Present → クリックの判定）
    static void Draw(uint64_t deltaTime);
    /// 全ウィンドウの中身の Debug の ImGui のパネルを描く（DebugUI に登録して使う）
    static void DrawDebugUI();
};
