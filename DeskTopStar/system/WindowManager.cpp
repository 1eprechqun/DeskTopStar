#include "WindowManager.h"

#include <string>
#include <utility>
#include <vector>
#include "CRenderTarget.h"
#include "renderer.h"
#include "DebugConfig.h"
#include "DebugUI.h"
#include "IWindowContent.h"
#include "WindowSizeConfig.h"
#include "ui/UICanvas.h"
#include "ui/UIHoverGroup.h"
#include "ui/UIOverrides.h"
#if USE_DEBUG_UI
#include "ui/UIDebugEditor.h"
#endif

namespace
{
    // 中身の入れ替えの予約 1 つぶん
    struct ContentRequest
    {
        enum class Kind
        {
            Set,    // すべて外してから載せる
            Push,   // 今の中身の上に載せる
            Pop,    // 一番上を外して、下の中身に戻す
        };
        Kind                            kind = Kind::Set;
        std::unique_ptr<IWindowContent> content;   // Set・Push で載せる中身
    };

    // ウィンドウ 1 枚ぶんの持ち物。
    //   破棄する順番：中身 → 自前 UI → 描画先 → ウィンドウ
    struct WindowSlot
    {
        std::unique_ptr<CWindow>                     window;
        std::unique_ptr<CRenderTarget>               target;                 // 描画先（Renderer::Init の後に作る）
        std::unique_ptr<UICanvas>                    canvas;                 // 自前 UI（生成したときに作る）
        UIHoverGroup*                                hoverGroup = nullptr;   // 出し入れするボタンのまとまり（持ち主は canvas）
        std::vector<std::unique_ptr<IWindowContent>> contents;               // 重なっている中身（最後が一番上＝表示している中身）
        std::vector<ContentRequest>                  requests;               // 次の更新の頭で行う入れ替え（頼んだ順）

        IWindowContent* Top() const { return contents.empty() ? nullptr : contents.back().get(); }
    };

    HINSTANCE                                g_hInst       = nullptr;
    DisplayMode                              g_displayMode = DisplayMode::Windowed;
    std::vector<std::unique_ptr<WindowSlot>> g_slots;

    WindowSlot* FindSlot(const CWindow* window)
    {
        if (window == nullptr)
        {
            return nullptr;
        }
        for (const auto& slot : g_slots)
        {
            if (slot->window.get() == window)
            {
                return slot.get();
            }
        }
        return nullptr;
    }

    // 描画先を作る（Renderer::Init の後でなければ作れない）
    bool CreateTarget(WindowSlot& slot)
    {
        auto target = std::make_unique<CRenderTarget>();
        if (!target->Create(slot.window->GetHWnd(), slot.window->GetWidth(), slot.window->GetHeight()))
        {
            return false;
        }
        slot.target = std::move(target);
        return true;
    }

    // 重なっている中身をすべて外して破棄する（上から順に）
    void DetachAllContents(WindowSlot& slot)
    {
        while (!slot.contents.empty())
        {
            slot.contents.back()->OnDetach();
            slot.contents.pop_back();
        }
    }

    // 中身を一番上に載せる（今の一番上は止める）
    void PushContentNow(WindowSlot& slot, std::unique_ptr<IWindowContent> content)
    {
        if (!content)
        {
            return;
        }
        if (IWindowContent* top = slot.Top())
        {
            top->OnSuspend();
        }
        slot.contents.push_back(std::move(content));
        slot.contents.back()->OnAttach(*slot.window);
    }

    // 一番上の中身を外し、下の中身に戻す（1 つだけのときは何もしない）
    void PopContentNow(WindowSlot& slot)
    {
        if (slot.contents.size() <= 1)
        {
            return;
        }
        slot.contents.back()->OnDetach();
        slot.contents.pop_back();
        slot.contents.back()->OnResume();
    }

    // 予約した中身の入れ替えを、頼んだ順に行う
    void ApplyContentRequests(WindowSlot& slot)
    {
        if (slot.requests.empty())
        {
            return;
        }

        // 入れ替えの途中で新しく頼まれた分は、次の更新で行う
        std::vector<ContentRequest> requests;
        requests.swap(slot.requests);

        for (ContentRequest& request : requests)
        {
            switch (request.kind)
            {
            case ContentRequest::Kind::Set:
                DetachAllContents(slot);
                PushContentNow(slot, std::move(request.content));
                break;
            case ContentRequest::Kind::Push:
                PushContentNow(slot, std::move(request.content));
                break;
            case ContentRequest::Kind::Pop:
                PopContentNow(slot);
                break;
            }
        }
    }

    // 入れ替えを予約する
    void AddContentRequest(const CWindow* window, ContentRequest::Kind kind, std::unique_ptr<IWindowContent> content)
    {
        WindowSlot* slot = FindSlot(window);
        if (slot == nullptr)
        {
            return;   // 管理していないウィンドウ（content はここで破棄される）
        }
        ContentRequest request;
        request.kind    = kind;
        request.content = std::move(content);
        slot->requests.push_back(std::move(request));
    }

    // 自前 UI を破棄する（ウィンドウから外してから破棄する）
    void DisposeCanvas(WindowSlot& slot)
    {
        if (!slot.canvas)
        {
            return;
        }
        slot.window->SetUICanvas(nullptr);
#if USE_DEBUG_UI
        UIDebugEditor::OnCanvasDestroyed(*slot.canvas);
#endif
        UIOverrides::Detach(*slot.canvas);
        slot.hoverGroup = nullptr;
        slot.canvas.reset();
    }

    // ウィンドウの大きさが変わっていたら、描画先（スワップチェーン）を合わせる。
    //   ウィンドウ側（WM_SIZE）では描画先に触らず、描画の直前にまとめて合わせる。
    //   こうすると描画の途中でバックバッファが作り直されることがない。
    void SyncTargetSize(const CWindow& window, CRenderTarget& target)
    {
        if (window.GetWidth() != target.GetWidth() || window.GetHeight() != target.GetHeight())
        {
            target.Resize(window.GetWidth(), window.GetHeight());
        }
    }

    // 自前 UI の配置・カーソルの判定を行って描く（中身の描画の後、デバッグ UI の前に呼ぶ）
    //   hoverGroup があれば、カーソルの位置に合わせて出し入れする
    void UpdateAndDrawUI(const CWindow& window, const CRenderTarget& target, UICanvas& canvas, UIHoverGroup* hoverGroup)
    {
        // カーソルの位置は今の位置を使う（読み戻しの結果を待たない）
        POINT cursor{};
        GetCursorPos(&cursor);
        ScreenToClient(window.GetHWnd(), &cursor);
        const bool inside = cursor.x >= 0 && cursor.y >= 0 &&
            cursor.x < static_cast<LONG>(target.GetWidth()) && cursor.y < static_cast<LONG>(target.GetHeight());

        // ボタンの出し入れ（描画部分の判定は前のフレームの読み戻しの結果）
        if (hoverGroup != nullptr)
        {
            hoverGroup->UpdateHover(window.IsCursorOnDrawn(), inside, canvas.IsCapturing());
        }

        canvas.Update(static_cast<float>(cursor.x), static_cast<float>(cursor.y), inside,
            static_cast<float>(target.GetWidth()), static_cast<float>(target.GetHeight()));
        canvas.Draw();
    }
}

//-----------------------------------------------------------------------------
// 初期化・終了
//-----------------------------------------------------------------------------
void WindowManager::Initialize(HINSTANCE hInst, DisplayMode initialMode)
{
    g_hInst       = hInst;
    g_displayMode = initialMode;
}

bool WindowManager::CreateRenderTargets()
{
    for (const auto& slot : g_slots)
    {
        if (!slot->target && slot->window->IsAlive())
        {
            if (!CreateTarget(*slot))
            {
                return false;
            }
        }
    }
    return true;
}

void WindowManager::DisposeContentsAndUI()
{
    for (const auto& slot : g_slots)
    {
        // 予約だけの中身はまだ載せていないので、外さずに破棄する
        slot->requests.clear();

        DetachAllContents(*slot);
        DisposeCanvas(*slot);
    }
}

void WindowManager::DisposeRenderTargets()
{
    for (const auto& slot : g_slots)
    {
        slot->target.reset();
    }
}

void WindowManager::Shutdown()
{
    // 通常は終了処理で片付け済み。初期化の途中で失敗したときなどのために、残っていれば片付ける
    DisposeContentsAndUI();
    DisposeRenderTargets();

    for (const auto& slot : g_slots)
    {
        slot->window.reset();   // ウィンドウを破棄（閉じられていれば何もしない）
    }
    g_slots.clear();
    g_hInst = nullptr;
}

//-----------------------------------------------------------------------------
// 全体モード
//-----------------------------------------------------------------------------
DisplayMode WindowManager::GetDisplayMode()
{
    return g_displayMode;
}

void WindowManager::SetDisplayMode(DisplayMode mode)
{
    g_displayMode = mode;

    for (const auto& slot : g_slots)
    {
        if (slot->window->IsAlive())
        {
            slot->window->SetDisplayMode(mode);
        }
    }
}

//-----------------------------------------------------------------------------
// 生成窓口
//-----------------------------------------------------------------------------
CWindow* WindowManager::Create(const WindowCreateDesc& desc, const CWindow* creator)
{
    if (g_hInst == nullptr)
    {
        return nullptr;   // Initialize の前
    }

    // メインウィンドウと ImGui を扱うウィンドウは 1 枚だけ
    for (const auto& slot : g_slots)
    {
        if (!slot->window->IsAlive())
        {
            continue;
        }
        if ((desc.isMain && slot->window->IsMain()) || (desc.useImGui && slot->window->UsesImGui()))
        {
            return nullptr;
        }
    }

    // 大きさは種類ごとの設定（最小〜最大と割合）から決める
    const std::string typeName = (desc.typeName != nullptr) ? desc.typeName : "";
    uint32_t width = 0, height = 0;
    if (!WindowSizeConfig::CalcSize(typeName, width, height))
    {
        return nullptr;   // 種類名が登録されていない
    }

    WindowDesc windowDesc{};
    windowDesc.title    = desc.title;
    windowDesc.typeName = typeName.c_str();
    windowDesc.width    = width;
    windowDesc.height   = height;
    windowDesc.x        = desc.x;
    windowDesc.y        = desc.y;
    windowDesc.mode     = g_displayMode;                                  // 今の全体モードで生成する
    windowDesc.pinned   = (creator != nullptr) && creator->IsPinned();    // ピンは生成元から引き継ぐ
    windowDesc.isMain   = desc.isMain;
    windowDesc.useImGui = desc.useImGui;
    // 位置ロックは CWindow の初期値（オフ）のまま

    auto slot = std::make_unique<WindowSlot>();
    slot->window = std::make_unique<CWindow>();
    if (!slot->window->Create(g_hInst, windowDesc))
    {
        return nullptr;
    }

    // 自前 UI（中身がなくても、ウィンドウごとに 1 つ持つ）
    slot->canvas = std::make_unique<UICanvas>();
    slot->window->SetUICanvas(slot->canvas.get());

    // 描画先：Renderer::Init の後なら今作る（前なら CreateRenderTargets で作る）
    if (Renderer::GetDevice() != nullptr && !CreateTarget(*slot))
    {
        DisposeCanvas(*slot);
        return nullptr;   // slot と一緒にウィンドウも破棄される
    }

    CWindow* window = slot->window.get();
    g_slots.push_back(std::move(slot));
    return window;
}

//-----------------------------------------------------------------------------
// 中身
//-----------------------------------------------------------------------------
void WindowManager::SetContent(const CWindow* window, std::unique_ptr<IWindowContent> content)
{
    AddContentRequest(window, ContentRequest::Kind::Set, std::move(content));
}

void WindowManager::PushContent(const CWindow* window, std::unique_ptr<IWindowContent> content)
{
    if (content)
    {
        AddContentRequest(window, ContentRequest::Kind::Push, std::move(content));
    }
}

void WindowManager::PopContent(const CWindow* window)
{
    AddContentRequest(window, ContentRequest::Kind::Pop, nullptr);
}

IWindowContent* WindowManager::GetContent(const CWindow* window)
{
    const WindowSlot* slot = FindSlot(window);
    return slot ? slot->Top() : nullptr;
}

std::size_t WindowManager::GetContentDepth(const CWindow* window)
{
    const WindowSlot* slot = FindSlot(window);
    return slot ? slot->contents.size() : 0;
}

//-----------------------------------------------------------------------------
// ウィンドウとその持ち物
//-----------------------------------------------------------------------------
CWindow* WindowManager::GetMainWindow()
{
    for (const auto& slot : g_slots)
    {
        if (slot->window->IsMain())
        {
            return slot->window.get();
        }
    }
    return nullptr;
}

std::size_t WindowManager::GetWindowCount()
{
    return g_slots.size();
}

CWindow* WindowManager::GetWindowAt(std::size_t index)
{
    return (index < g_slots.size()) ? g_slots[index]->window.get() : nullptr;
}

UICanvas* WindowManager::GetCanvas(const CWindow* window)
{
    const WindowSlot* slot = FindSlot(window);
    return slot ? slot->canvas.get() : nullptr;
}

CRenderTarget* WindowManager::GetRenderTarget(const CWindow* window)
{
    const WindowSlot* slot = FindSlot(window);
    return slot ? slot->target.get() : nullptr;
}

void WindowManager::SetHoverGroup(const CWindow* window, UIHoverGroup* group)
{
    if (WindowSlot* slot = FindSlot(window))
    {
        slot->hoverGroup = group;
    }
}

//-----------------------------------------------------------------------------
// 毎フレーム
//   中身の処理の中でウィンドウが生成されても大丈夫なように、番号で回す
//-----------------------------------------------------------------------------
void WindowManager::Update(uint64_t deltaTime)
{
    // 予約した中身の入れ替え（中身の処理の外で行う）
    for (std::size_t i = 0; i < g_slots.size(); ++i)
    {
        ApplyContentRequests(*g_slots[i]);
    }

    // 中身の更新（表示している一番上の中身だけ）
    for (std::size_t i = 0; i < g_slots.size(); ++i)
    {
        WindowSlot& slot = *g_slots[i];
        if (IWindowContent* content = slot.Top(); content && slot.window->IsAlive())
        {
            content->Update(deltaTime);
        }
    }
}

void WindowManager::Draw(uint64_t deltaTime)
{
    // ※ 今は各ウィンドウの Present が垂直同期を待つ。複数枚のときの待ち方は、複数ウィンドウの描画ループを作るときに見直す
    for (std::size_t i = 0; i < g_slots.size(); ++i)
    {
        WindowSlot& slot   = *g_slots[i];
        CWindow&    window = *slot.window;
        if (!window.IsAlive() || !slot.target)
        {
            continue;
        }

        // ウィンドウの大きさが変わっていたら描画先を合わせる（Begin より前に行う）
        SyncTargetSize(window, *slot.target);

        // レンダリング前処理
        Renderer::Begin(*slot.target);

        // 中身の描画（表示している一番上の中身だけ）
        if (IWindowContent* content = slot.Top())
        {
            content->Draw(deltaTime);
        }

        // 自前 UI の描画（中身の上、デバッグ UI の下に重ねる）
        if (slot.canvas)
        {
            UpdateAndDrawUI(window, *slot.target, *slot.canvas, slot.hoverGroup);
        }

        // デバッグ UI の描画（ImGui を扱うウィンドウだけ。Release では何もしない）
        if (window.UsesImGui())
        {
            DebugUI::Render();
        }

        // レンダリング後処理（Present）
        Renderer::End(*slot.target);

        // 読み戻したカーソル位置の画素から、クリックを受け取るか下へ通すかを切り替える
        window.UpdateHitTest(slot.target->IsCursorInside(), slot.target->GetCursorAlpha());
    }
}

void WindowManager::DrawDebugUI()
{
    for (std::size_t i = 0; i < g_slots.size(); ++i)
    {
        WindowSlot& slot = *g_slots[i];
        if (IWindowContent* content = slot.Top(); content && slot.window->IsAlive())
        {
            content->DrawDebugUI();
        }
    }
}
