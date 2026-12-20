#include "WindowManager.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>
#include "CRenderTarget.h"
#include "renderer.h"
#include "DebugConfig.h"
#include "DebugUI.h"
#include "IWindowContent.h"
#include "WindowSizeConfig.h"
#include "UserSettings.h"
#include "ui/UICanvas.h"
#include "ui/UIHoverGroup.h"
#include "ui/UIOverrides.h"
#if USE_DEBUG_UI
#include "ui/UIDebugEditor.h"
#endif

namespace
{
    // IWindowContent の入れ替えの予約 1 つぶん
    struct ContentRequest
    {
        enum class Kind
        {
            Set,    // すべて外してから載せる
            Push,   // 今の IWindowContent の上に載せる
            Pop,    // 一番上を外して、下の IWindowContent に戻す
        };
        Kind                            kind = Kind::Set;
        std::unique_ptr<IWindowContent> content;   // Set・Push で載せる IWindowContent
    };

    // ウィンドウ 1 枚ぶんの持ち物。
    //   破棄する順番：IWindowContent → UICanvas → 描画先 → ウィンドウ
    struct WindowSlot
    {
        std::unique_ptr<CWindow>                     window;
        std::unique_ptr<CRenderTarget>               target;                 // 描画先（Renderer::Init の後に作る）
        std::unique_ptr<UICanvas>                    canvas;                 // ウィンドウを生成したときに作る
        UIHoverGroup*                                hoverGroup = nullptr;   // 出し入れするボタンのまとまり（持ち主は canvas）
        std::vector<std::unique_ptr<IWindowContent>> contents;               // 重なっている IWindowContent（最後が一番上＝表示している IWindowContent）
        std::vector<ContentRequest>                  requests;               // 次の更新の頭で行う入れ替え（頼んだ順）
        bool                                         closeRequested = false; // 破棄の予約があるか
        WindowId                                     id       = kInvalidWindowId;   // このウィンドウの番号
        WindowId                                     parentId = kInvalidWindowId;   // 生成元の番号（閉じられたら一緒に閉じる）
        std::string                                  definitionName;         // 登録したウィンドウなら登録名（それ以外は空）

        IWindowContent* Top() const { return contents.empty() ? nullptr : contents.back().get(); }
    };

    // ウィンドウの生成の予約 1 つぶん（文字列は写して持つ）
    struct CreateRequest
    {
        std::basic_string<TCHAR>        title;
        std::string                     typeName;
        int                             x        = WindowDesc::kAutoPos;
        int                             y        = WindowDesc::kAutoPos;
        bool                            isMain   = false;
        bool                            useImGui = false;
        bool                            pinned   = false;   // 予約したときの生成元のピン
        std::unique_ptr<IWindowContent> content;            // 生成したら載せる IWindowContent
        WindowId                        id       = kInvalidWindowId;   // 生成するウィンドウの番号（予約したときに決める）
        WindowId                        parentId = kInvalidWindowId;   // 生成元の番号
        std::string                     definitionName;                // 登録したウィンドウなら登録名
    };

    HINSTANCE                                g_hInst       = nullptr;
    DisplayMode                              g_displayMode = DisplayMode::Windowed;
    std::vector<std::unique_ptr<WindowSlot>> g_slots;
    std::vector<CreateRequest>               g_createRequests;   // 次の更新の頭で生成するウィンドウ
    CWindow*                                 g_selected = nullptr;   // 選んでいるウィンドウ（最後にマウスのボタンを押したウィンドウ）
    WindowManager::RightClickHandler         g_onRightClick;         // 全ウィンドウの右クリックを受け取る処理
    WindowManager::WindowCreatedHandler      g_onWindowCreated;      // ウィンドウを生成したときに呼ぶ処理
    WindowId                                 g_nextId = 1;           // 次に使う番号（使い回さない）
    std::map<std::string, WindowDefinition>  g_definitions;          // 登録したウィンドウの定義（登録名 → 定義）
    std::set<std::string>                    g_pendingRestores;      // 起動時に開き直すのを後回しにした登録名（restoreLater）

    WindowSlot* FindSlotById(WindowId id)
    {
        if (id == kInvalidWindowId)
        {
            return nullptr;
        }
        for (const auto& slot : g_slots)
        {
            if (slot->id == id)
            {
                return slot.get();
            }
        }
        return nullptr;
    }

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

    // 重なっている IWindowContent をすべて外して破棄する（上から順に）
    void DetachAllContents(WindowSlot& slot)
    {
        while (!slot.contents.empty())
        {
            slot.contents.back()->OnDetach();
            slot.contents.pop_back();
        }
    }

    // IWindowContent を一番上に載せる（今の一番上は止める）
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

    // 一番上の IWindowContent を外し、下の IWindowContent に戻す（1 つだけのときは何もしない）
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

    // 予約した IWindowContent の入れ替えを、頼んだ順に行う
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

    // UICanvas を破棄する（ウィンドウから外してから破棄する）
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

    // 生成元の登録名（生成元が登録したウィンドウでなければ空）
    std::string ParentDefinitionName(WindowId parentId)
    {
        const WindowSlot* parent = FindSlotById(parentId);
        if (parent != nullptr)
        {
            return parent->definitionName;
        }
        for (const CreateRequest& request : g_createRequests)
        {
            if (request.id == parentId)
            {
                return request.definitionName;
            }
        }
        return std::string();
    }

    // 登録したウィンドウの位置と、開いているかをユーザー用の設定に記録する
    void RecordState(const WindowSlot& slot, bool open)
    {
        if (slot.definitionName.empty())
        {
            return;   // 登録したウィンドウだけ
        }

        UserWindowState state;
        if (const UserWindowState* old = UserSettings::GetWindowState(slot.definitionName))
        {
            state = *old;
        }
        if (slot.window->IsAlive())
        {
            RECT rc{};
            GetWindowRect(slot.window->GetHWnd(), &rc);
            state.hasPosition = true;
            state.x = rc.left;
            state.y = rc.top;
        }
        state.open = open;
        if (open)
        {
            state.parent = ParentDefinitionName(slot.parentId);   // 開き直すときの生成元
        }
        UserSettings::SetWindowState(slot.definitionName, state);
    }

    // ウィンドウ 1 枚ぶんの持ち物をすべて破棄する（IWindowContent → UICanvas → 描画先 → ウィンドウ）
    void DestroySlot(WindowSlot& slot)
    {
        // 登録したウィンドウなら、閉じた位置を覚えておく（次に開くときの位置）
        RecordState(slot, false);

        if (g_selected == slot.window.get())
        {
            g_selected = nullptr;   // 選んでいたウィンドウなら、選ぶのをやめる（メインウィンドウに戻る）
        }
        slot.requests.clear();   // 予約だけの IWindowContent はまだ載せていないので、外さずに破棄する
        DetachAllContents(slot);
        DisposeCanvas(slot);
        slot.target.reset();
        slot.window->SetOnCloseRequested(nullptr);
        slot.window.reset();     // ウィンドウを破棄（閉じられていれば何もしない）
    }

    // 片付けるウィンドウか（メインウィンドウは、アプリの終了まで残す）
    bool ShouldRemove(const WindowSlot& slot)
    {
        return !slot.window->IsMain() && (slot.closeRequested || !slot.window->IsAlive());
    }

    // 生成の予約を取り消す（その予約を生成元にした予約も取り消す）。取り消したら true
    bool CancelCreateRequest(WindowId id)
    {
        const auto it = std::find_if(g_createRequests.begin(), g_createRequests.end(),
            [id](const CreateRequest& request) { return request.id == id; });
        if (it == g_createRequests.end())
        {
            return false;
        }
        g_createRequests.erase(it);   // 載せる前の IWindowContent は、外さずに破棄される

        // この予約を生成元にした予約も取り消す
        std::vector<WindowId> children;
        for (const CreateRequest& request : g_createRequests)
        {
            if (request.parentId == id)
            {
                children.push_back(request.id);
            }
        }
        for (const WindowId child : children)
        {
            CancelCreateRequest(child);
        }
        return true;
    }

    // 片付けるウィンドウを生成元にしたウィンドウ（孫も含む）を、破棄の予約にする。生成の予約も取り消す
    void CloseDescendants()
    {
        bool changed = true;
        while (changed)
        {
            changed = false;
            for (const auto& parent : g_slots)
            {
                if (!ShouldRemove(*parent))
                {
                    continue;
                }
                for (const auto& child : g_slots)
                {
                    if (child->parentId == parent->id && !child->closeRequested && !child->window->IsMain())
                    {
                        child->closeRequested = true;
                        changed = true;
                    }
                }

                std::vector<WindowId> pending;
                for (const CreateRequest& request : g_createRequests)
                {
                    if (request.parentId == parent->id)
                    {
                        pending.push_back(request.id);
                    }
                }
                for (const WindowId id : pending)
                {
                    changed |= CancelCreateRequest(id);
                }
            }
        }
    }

    // 破棄を予約したウィンドウと、閉じられたウィンドウを片付ける
    void RemoveClosedWindows()
    {
        // 生成元と一緒に閉じるウィンドウにも、破棄の予約を付ける
        CloseDescendants();

        // 先に一覧から外してから破棄する（IWindowContent の終了処理から WindowManager を呼んでも一覧が崩れないように）
        std::vector<std::unique_ptr<WindowSlot>> closing;
        for (auto it = g_slots.begin(); it != g_slots.end();)
        {
            if (ShouldRemove(**it))
            {
                closing.push_back(std::move(*it));
                it = g_slots.erase(it);
            }
            else
            {
                ++it;
            }
        }
        for (const auto& slot : closing)
        {
            DestroySlot(*slot);
        }
    }

    /// メインウィンドウがアクティブになったときに、ほかのウィンドウもメインについて前に出す。
    ///   タスクバー・Alt+Tab に出るのはメインだけなので、メインを選んだらほかもまとめて前に出るようにする。
    ///   今の重なり順のまま、メインのすぐ後ろへ並べ直す（フォーカスは移さない）。
    ///   ピン・最前面モードで最前面のウィンドウは、もともと手前にあるので動かさない（動かすと最前面が外れるため）
    void BringFollowersForward(const CWindow& mainWindow)
    {
        if (!mainWindow.IsAlive())
        {
            return;
        }

        // 今の重なり順（手前から奥）で、メイン以外の自分のウィンドウを集める
        std::vector<HWND> followers;
        for (HWND hWnd = GetTopWindow(nullptr); hWnd != nullptr; hWnd = GetWindow(hWnd, GW_HWNDNEXT))
        {
            for (const auto& slot : g_slots)
            {
                const CWindow& window = *slot->window;
                if (window.GetHWnd() == hWnd && !window.IsMain() && !ShouldRemove(*slot) && !window.IsTopmostEffective())
                {
                    followers.push_back(hWnd);
                    break;
                }
            }
        }

        // メインのすぐ後ろから順に並べる。
        //   メインが最前面（ピンあり・最前面モード）のときは、最前面でないウィンドウの中の一番手前から並べる
        HWND insertAfter = mainWindow.IsTopmostEffective() ? HWND_TOP : mainWindow.GetHWnd();
        for (HWND hWnd : followers)
        {
            SetWindowPos(hWnd, insertAfter, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            insertAfter = hWnd;
        }
    }

    // ウィンドウを生成して一覧に加える（失敗したら nullptr）
    CWindow* CreateSlot(const WindowCreateDesc& desc, bool pinned, WindowId id, WindowId parentId, const std::string& definitionName)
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

        // 大きさは種類ごとの設定（最小〜最大と割合。表示スケール 100% のときの値）から決め、
        // 出す位置のモニターの拡大率に合わせる（作業領域より大きくなるときは縦横比を保って収める）。
        //   位置が自動のときはプライマリモニター（左上が (0, 0)）の作業領域の中央に出る
        const std::string typeName = (desc.typeName != nullptr) ? desc.typeName : "";
        const bool autoPos = (desc.x == WindowDesc::kAutoPos || desc.y == WindowDesc::kAutoPos);
        float    scale = 1.0f;
        uint32_t workW = 0, workH = 0;
        WindowSizeConfig::GetMonitorMetrics(autoPos ? 0 : desc.x, autoPos ? 0 : desc.y, scale, workW, workH);
        uint32_t width = 0, height = 0;
        if (!WindowSizeConfig::CalcScaledSize(typeName, scale, workW, workH, width, height))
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
        windowDesc.mode     = g_displayMode;   // 今の全体モードで生成する
        windowDesc.pinned   = pinned;          // ピンは生成元から引き継ぐ
        windowDesc.isMain   = desc.isMain;
        windowDesc.useImGui = desc.useImGui;
        // 位置ロックは CWindow の初期値（オフ）のまま

        auto slot = std::make_unique<WindowSlot>();
        slot->id             = id;
        slot->parentId       = parentId;
        slot->definitionName = definitionName;
        slot->window = std::make_unique<CWindow>();
        if (!slot->window->Create(g_hInst, windowDesc))
        {
            return nullptr;
        }

        // 左上の点とは別のモニター（拡大率・作業領域が違う）に多く掛かって作られたときのために、
        // ウィンドウのあるモニターで大きさを合わせ直す（同じ大きさなら何もしない）
        WindowSizeConfig::ApplyTo(*slot->window);

        // UICanvas（IWindowContent がなくても、ウィンドウごとに 1 つ持つ）
        slot->canvas = std::make_unique<UICanvas>();
        slot->canvas->SetScale(slot->window->GetScale());   // 最初の描画の前に届くマウスの入力のため
        slot->window->SetUICanvas(slot->canvas.get());

        // 描画先：Renderer::Init の後なら今作る（前なら CreateRenderTargets で作る）
        if (Renderer::GetDevice() != nullptr && !CreateTarget(*slot))
        {
            DisposeCanvas(*slot);
            return nullptr;   // slot と一緒にウィンドウも破棄される
        }

        // メインウィンドウ以外は、閉じる操作（Alt+F4 など）を破棄の予約にする。
        //   すぐに破棄すると、IWindowContent・描画先より先にウィンドウが消えてしまうため
        CWindow* window = slot->window.get();
        if (!window->IsMain())
        {
            window->SetOnCloseRequested([window]() { WindowManager::RequestClose(window); });
        }

        // 入力の振り分け：ボタンを押したウィンドウを選び、右クリックは全ウィンドウ共通の処理へ渡す
        window->SetOnMouseDown([window]() { g_selected = window; });

        // メインがアクティブになったら（タスクバー・Alt+Tab・クリックなど）、ほかのウィンドウも一緒に前に出す
        if (window->IsMain())
        {
            window->SetOnActivated([window]() { BringFollowersForward(*window); });
        }

        // 表示スケールの違うモニターへ移った・表示スケールの設定が変わったら、大きさを決め直す。
        //   Windows が示す大きさは拡大率の比で伸び縮みしただけなので、作業領域に収める処理などをここで行う
        //   （表示中の IWindowContent が大きさを決める場合〔本設定画面〕も ApplySize が任せる）
        window->SetOnDpiChanged([window](float) { WindowManager::ApplySize(*window); });
        window->SetOnRightClick([window](int x, int y)
        {
            if (g_onRightClick)
            {
                g_onRightClick(*window, x, y);
            }
        });

        UICanvas* canvas = slot->canvas.get();
        g_slots.push_back(std::move(slot));

        // 生成したことを知らせる（UICanvas に UIElement を作るのに使う）
        if (g_onWindowCreated)
        {
            g_onWindowCreated(*window, *canvas);
        }
        return window;
    }

    // 予約したウィンドウを生成し、IWindowContent を載せる
    void CreateRequestedWindows()
    {
        // 生成の途中で新しく予約された分は、次の更新で行う
        std::vector<CreateRequest> requests;
        requests.swap(g_createRequests);

        for (CreateRequest& request : requests)
        {
            WindowCreateDesc desc{};
            desc.title    = request.title.c_str();
            desc.typeName = request.typeName.c_str();
            desc.x        = request.x;
            desc.y        = request.y;
            desc.isMain   = request.isMain;
            desc.useImGui = request.useImGui;

            CWindow* window = CreateSlot(desc, request.pinned, request.id, request.parentId, request.definitionName);
            if (window != nullptr)
            {
                if (WindowSlot* slot = FindSlot(window))
                {
                    PushContentNow(*slot, std::move(request.content));
                }
            }
            // 生成に失敗したときは、IWindowContent は載せずにここで破棄される
        }
    }

    // 生成を予約する（番号は予約したときに決める）
    WindowId AddCreateRequest(const WindowCreateDesc& desc, WindowId parentId, bool pinned,
                              std::unique_ptr<IWindowContent> content, const std::string& definitionName)
    {
        if (g_hInst == nullptr)
        {
            return kInvalidWindowId;   // Initialize の前・終了処理の後（content はここで破棄される）
        }

        CreateRequest request;
        request.title          = (desc.title != nullptr) ? desc.title : TEXT("");
        request.typeName       = (desc.typeName != nullptr) ? desc.typeName : "";
        request.x              = desc.x;
        request.y              = desc.y;
        request.isMain         = desc.isMain;
        request.useImGui       = desc.useImGui;
        request.pinned         = pinned;
        request.content        = std::move(content);
        request.id             = g_nextId++;
        request.parentId       = parentId;
        request.definitionName = definitionName;

        const WindowId id = request.id;
        g_createRequests.push_back(std::move(request));
        return id;
    }

    // ウィンドウ（rc）が一番多く重なっているモニターの作業領域に収まる、左上の位置を返す。
    //   作業領域より大きいときは、左端・上端を作業領域に揃える
    POINT ClampToWorkArea(const RECT& rc)
    {
        RECT work{};
        MONITORINFO info{};
        info.cbSize = sizeof(info);
        const HMONITOR monitor = MonitorFromRect(&rc, MONITOR_DEFAULTTONEAREST);
        if (monitor != nullptr && GetMonitorInfo(monitor, &info))
        {
            work = info.rcWork;
        }
        else
        {
            SystemParametersInfo(SPI_GETWORKAREA, 0, &work, 0);
        }

        const LONG width  = rc.right - rc.left;
        const LONG height = rc.bottom - rc.top;
        LONG x = rc.left;
        LONG y = rc.top;
        if (x + width > work.right)   { x = work.right - width; }
        if (x < work.left)            { x = work.left; }
        if (y + height > work.bottom) { y = work.bottom - height; }
        if (y < work.top)             { y = work.top; }
        return POINT{ x, y };
    }

    // 登録したウィンドウを開く位置（前回閉じた位置。初めてなら定義の位置。どちらも作業領域に収める）
    POINT CalcOpenPosition(const WindowDefinition& definition, const UserWindowState* state)
    {
        // 開く位置のモニター（前回の位置、初めてならプライマリモニター）の拡大率に合わせた大きさで、位置を決める
        const bool hasSaved = (state != nullptr && state->hasPosition);
        float    scale = 1.0f;
        uint32_t workW = 0, workH = 0;
        WindowSizeConfig::GetMonitorMetrics(hasSaved ? state->x : 0, hasSaved ? state->y : 0, scale, workW, workH);
        uint32_t width = 0, height = 0;
        WindowSizeConfig::CalcScaledSize(definition.typeName, scale, workW, workH, width, height);
        const LONG w = static_cast<LONG>(width);
        const LONG h = static_cast<LONG>(height);

        LONG x = 0, y = 0;
        if (state != nullptr && state->hasPosition)
        {
            x = state->x;
            y = state->y;
        }
        else
        {
            // 初めて開くとき：プライマリモニターの作業領域の、定義で決めた位置
            RECT work{};
            SystemParametersInfo(SPI_GETWORKAREA, 0, &work, 0);
            // ずらし量は 100% のときの値なので、開くモニターの拡大率を掛ける
            const LONG offsetX = std::lround(static_cast<float>(definition.firstOffsetX) * scale);
            const LONG offsetY = std::lround(static_cast<float>(definition.firstOffsetY) * scale);
            switch (definition.firstAnchor)
            {
            case WindowAnchor::TopLeft:
                x = work.left + offsetX;
                y = work.top + offsetY;
                break;
            case WindowAnchor::TopRight:
                x = work.right - w - offsetX;
                y = work.top + offsetY;
                break;
            case WindowAnchor::BottomLeft:
                x = work.left + offsetX;
                y = work.bottom - h - offsetY;
                break;
            case WindowAnchor::BottomRight:
                x = work.right - w - offsetX;
                y = work.bottom - h - offsetY;
                break;
            case WindowAnchor::MainBottomLeft:
            {
                RECT mainRect = work;   // メインウィンドウがなければ作業領域の左下
                if (const CWindow* mainWindow = WindowManager::GetMainWindow(); mainWindow != nullptr && mainWindow->GetHWnd() != nullptr)
                {
                    GetWindowRect(mainWindow->GetHWnd(), &mainRect);
                }
                x = mainRect.left + offsetX;
                y = mainRect.bottom - h - offsetY;
                break;
            }
            case WindowAnchor::Center:
            default:
                x = work.left + ((work.right - work.left) - w) / 2 + offsetX;
                y = work.top + ((work.bottom - work.top) - h) / 2 + offsetY;
                break;
            }
        }

        return ClampToWorkArea(RECT{ x, y, x + w, y + h });
    }

    // 登録名で開いているウィンドウの番号（生成の予約中も含む。破棄を予約したものは除く。なければ kInvalidWindowId）
    WindowId FindOpenId(const std::string& name)
    {
        for (const auto& slot : g_slots)
        {
            if (slot->definitionName == name && !ShouldRemove(*slot))
            {
                return slot->id;
            }
        }
        for (const CreateRequest& request : g_createRequests)
        {
            if (request.definitionName == name)
            {
                return request.id;
            }
        }
        return kInvalidWindowId;
    }

    // 登録したウィンドウの生成を予約する（開いていればその番号を返す）
    WindowId OpenDefinition(const std::string& name, WindowId parentId, bool pinned)
    {
        if (const WindowId opened = FindOpenId(name); opened != kInvalidWindowId)
        {
            return opened;   // 同じ登録名は全体で 1 枚だけ
        }
        const auto it = g_definitions.find(name);
        if (it == g_definitions.end())
        {
            return kInvalidWindowId;
        }
        const WindowDefinition& definition = it->second;

        const POINT position = CalcOpenPosition(definition, UserSettings::GetWindowState(name));
        WindowCreateDesc desc{};
        desc.title    = definition.title.c_str();
        desc.typeName = definition.typeName.c_str();
        desc.x        = position.x;
        desc.y        = position.y;

        std::unique_ptr<IWindowContent> content = definition.createContent ? definition.createContent() : nullptr;
        return AddCreateRequest(desc, parentId, pinned, std::move(content), name);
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

    // UICanvas の配置・カーソルの判定を行って描く（IWindowContent の描画の後、デバッグ UI の前に呼ぶ）
    //   hoverGroup があれば、カーソルの位置に合わせて出し入れする
    //   content は表示中の IWindowContent（UI を縮めたいかを聞く。ないときは nullptr）
    void UpdateAndDrawUI(const CWindow& window, const CRenderTarget& target, UICanvas& canvas, UIHoverGroup* hoverGroup,
                         const IWindowContent* content)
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

        // UICanvas はウィンドウのあるモニターの表示スケールに合わせて拡大する（モニターを移ったら次のフレームから変わる）。
        // 表示中の IWindowContent が UI を縮めたいとき（本設定画面が小さいときなど）は、その縮小率も掛ける。
        const float zoom = (content != nullptr) ? content->GetUIZoom(window) : 1.0f;
        canvas.SetScale(window.GetScale() * zoom);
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
    // 生成の予約に付いている IWindowContent も、まだ載せていないので外さずに破棄する
    g_createRequests.clear();

    for (const auto& slot : g_slots)
    {
        // 予約だけの IWindowContent はまだ載せていないので、外さずに破棄する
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
        slot->window->SetOnCloseRequested(nullptr);
        slot->window.reset();   // ウィンドウを破棄（閉じられていれば何もしない）
    }
    g_slots.clear();
    g_selected = nullptr;
    g_onRightClick = nullptr;
    g_onWindowCreated = nullptr;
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

    // 次回起動時に引き継ぐため、ユーザー用の設定に保存する（変わっていなければ書かない）
    UserSettings::SetDisplayMode(mode);
    UserSettings::SaveIfChanged();
}

//-----------------------------------------------------------------------------
// 生成窓口
//-----------------------------------------------------------------------------
CWindow* WindowManager::Create(const WindowCreateDesc& desc, const CWindow* creator)
{
    return CreateSlot(desc, (creator != nullptr) && creator->IsPinned(), g_nextId++, GetId(creator), std::string());
}

//-----------------------------------------------------------------------------
// 生成・破棄の予約
//-----------------------------------------------------------------------------
WindowId WindowManager::RequestCreate(const WindowCreateDesc& desc, const CWindow* creator, std::unique_ptr<IWindowContent> content)
{
    // ピンは予約したときの生成元の状態を引き継ぐ
    return AddCreateRequest(desc, GetId(creator), (creator != nullptr) && creator->IsPinned(), std::move(content), std::string());
}

void WindowManager::RequestClose(const CWindow* window)
{
    WindowSlot* slot = FindSlot(window);
    if (slot == nullptr)
    {
        return;
    }

    if (slot->window->IsMain())
    {
        // メインウィンドウは閉じる操作を送る（そのまま破棄され、アプリが終了する）
        if (slot->window->IsAlive())
        {
            PostMessage(slot->window->GetHWnd(), WM_CLOSE, 0, 0);
        }
        return;
    }
    slot->closeRequested = true;
}

void WindowManager::RequestCloseById(WindowId id)
{
    // 生成の予約中なら、予約ごと取り消す
    if (CancelCreateRequest(id))
    {
        return;
    }
    if (WindowSlot* slot = FindSlotById(id))
    {
        RequestClose(slot->window.get());
    }
}

//-----------------------------------------------------------------------------
// 番号
//-----------------------------------------------------------------------------
WindowId WindowManager::GetId(const CWindow* window)
{
    const WindowSlot* slot = FindSlot(window);
    return slot ? slot->id : kInvalidWindowId;
}

CWindow* WindowManager::GetWindowById(WindowId id)
{
    const WindowSlot* slot = FindSlotById(id);
    return slot ? slot->window.get() : nullptr;
}

//-----------------------------------------------------------------------------
// 登録したウィンドウ
//-----------------------------------------------------------------------------
void WindowManager::RegisterDefinition(const std::string& name, WindowDefinition definition)
{
    g_definitions[name] = std::move(definition);
}

WindowId WindowManager::Open(const std::string& name, const CWindow* creator)
{
    return OpenDefinition(name, GetId(creator), (creator != nullptr) && creator->IsPinned());
}

void WindowManager::Close(const std::string& name)
{
    if (const WindowId id = FindOpenId(name); id != kInvalidWindowId)
    {
        RequestCloseById(id);
    }
}

void WindowManager::Toggle(const std::string& name, const CWindow* creator)
{
    if (IsOpen(name))
    {
        Close(name);
    }
    else
    {
        Open(name, creator);
    }
}

bool WindowManager::IsOpen(const std::string& name)
{
    return FindOpenId(name) != kInvalidWindowId;
}

void WindowManager::RestoreOpenWindows()
{
    if (!UserSettings::GetRestoreOpenWindows())
    {
        return;
    }

    // 生成元も開いていたなら、生成元から先に開く（生成元を閉じたら一緒に閉じるように）。
    //   生成元が開いていなかったときは、メインウィンドウを生成元にする
    const CWindow*                  mainWindow = GetMainWindow();
    std::map<std::string, WindowId> opened;     // 登録名 → 開いた番号
    std::set<std::string>           visiting;   // たどっている途中の登録名（生成元が輪になっていても止まるように）

    std::function<WindowId(const std::string&)> openWithParent = [&](const std::string& name) -> WindowId
    {
        if (const auto it = opened.find(name); it != opened.end())
        {
            return it->second;
        }
        const UserWindowState* state = UserSettings::GetWindowState(name);
        if (state == nullptr || !state->open || g_definitions.count(name) == 0 || visiting.count(name) != 0)
        {
            return kInvalidWindowId;
        }
        if (g_definitions.at(name).restoreLater)
        {
            g_pendingRestores.insert(name);   // ゲームの画面に入ってから RestorePendingWindow で開く
            return kInvalidWindowId;
        }
        visiting.insert(name);

        WindowId parentId = kInvalidWindowId;
        bool     pinned   = false;
        if (!state->parent.empty())
        {
            parentId = openWithParent(state->parent);
        }
        if (parentId == kInvalidWindowId && mainWindow != nullptr)
        {
            parentId = GetId(mainWindow);
            pinned   = mainWindow->IsPinned();
        }

        const WindowId id = OpenDefinition(name, parentId, pinned);
        opened[name] = id;
        return id;
    };

    for (const std::string& name : UserSettings::GetWindowStateNames())
    {
        openWithParent(name);
    }
}

void WindowManager::RestorePendingWindow(const std::string& name)
{
    if (g_pendingRestores.erase(name) == 0 || IsOpen(name))
    {
        return;   // 後回しにしていない・もう開いている
    }
    if (const CWindow* mainWindow = GetMainWindow())
    {
        OpenDefinition(name, GetId(mainWindow), mainWindow->IsPinned());
    }
}

void WindowManager::StoreWindowStates()
{
    // 登録したウィンドウごとに、開いていれば位置と開いていることを記録し、
    // 閉じていれば開いていなかったことにする（位置は閉じたときに記録済み）
    for (const auto& [name, definition] : g_definitions)
    {
        const WindowSlot* opened = nullptr;
        for (const auto& slot : g_slots)
        {
            if (slot->definitionName == name && !ShouldRemove(*slot))
            {
                opened = slot.get();
                break;
            }
        }

        if (opened != nullptr)
        {
            RecordState(*opened, true);
        }
        // 後回しのまま開き直していない（ゲームの画面に入る前に終了した）ときは、「開いていた」の記録を残す
        else if (const UserWindowState* state = UserSettings::GetWindowState(name);
                 state != nullptr && state->open && g_pendingRestores.count(name) == 0)
        {
            UserWindowState closed = *state;
            closed.open = false;
            UserSettings::SetWindowState(name, closed);
        }
    }
}

//-----------------------------------------------------------------------------
// IWindowContent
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

void WindowManager::ApplySize(CWindow& window)
{
    if (!window.IsAlive())
    {
        return;
    }
    // 表示中の IWindowContent が大きさを決めるなら任せる（本設定画面は、高さを設定の値にして幅を縦横比で決める）
    if (IWindowContent* content = GetContent(&window); content != nullptr && content->ApplyWindowSize(window))
    {
        return;
    }
    WindowSizeConfig::ApplyTo(window);
}

void WindowManager::ApplySizeToType(const std::string& typeName)
{
    for (const auto& slot : g_slots)
    {
        if (slot->window->IsAlive() && slot->window->GetTypeName() == typeName)
        {
            ApplySize(*slot->window);
        }
    }
}

//-----------------------------------------------------------------------------
// 入力の振り分け
//-----------------------------------------------------------------------------
CWindow* WindowManager::GetSelectedWindow()
{
    if (g_selected != nullptr && g_selected->IsAlive())
    {
        return g_selected;
    }
    return GetMainWindow();
}

void WindowManager::SelectWindow(const CWindow* window)
{
    // 管理しているウィンドウだけ選べる
    if (WindowSlot* slot = FindSlot(window))
    {
        g_selected = slot->window.get();
    }
}

void WindowManager::SetOnRightClick(RightClickHandler handler)
{
    g_onRightClick = std::move(handler);
}

void WindowManager::SetOnWindowCreated(WindowCreatedHandler handler)
{
    g_onWindowCreated = std::move(handler);
}

//-----------------------------------------------------------------------------
// 毎フレーム
//   IWindowContent の処理の中でウィンドウが生成されても大丈夫なように、番号で回す
//-----------------------------------------------------------------------------
void WindowManager::Update(uint64_t deltaTime)
{
    // 閉じたウィンドウの破棄と、予約したウィンドウの生成（IWindowContent の処理の外で行う）
    RemoveClosedWindows();
    CreateRequestedWindows();

    // 予約した IWindowContent の入れ替え（IWindowContent の処理の外で行う）
    for (std::size_t i = 0; i < g_slots.size(); ++i)
    {
        ApplyContentRequests(*g_slots[i]);
    }

    // IWindowContent の更新（表示している一番上の IWindowContent だけ）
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
    // 垂直同期を待つのは、このフレームで最初に描いたウィンドウだけにする。
    //   全ウィンドウが待つと、枚数の分だけ待ちが重なってフレームレートが下がる（2 枚で約半分）。
    //   残りのウィンドウは待たずに表示を頼む（画面への反映は DWM が次の垂直同期でまとめて行う）。
    //   1 フレームの速さは、垂直同期の 1 回分の待ちと、ゲームループの FPS の制御で決まる
    bool waitedForVSync = false;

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

        // IWindowContent の描画（表示している一番上の IWindowContent だけ）
        if (IWindowContent* content = slot.Top())
        {
            content->Draw(deltaTime);
        }

        // UICanvas の描画（IWindowContent の上、デバッグ UI の下に重ねる）
        if (slot.canvas)
        {
            UpdateAndDrawUI(window, *slot.target, *slot.canvas, slot.hoverGroup, slot.Top());
        }

        // デバッグ UI の描画（ImGui を扱うウィンドウだけ。Release では何もしない）
        if (window.UsesImGui())
        {
            DebugUI::Render();
        }

        // レンダリング後処理（Present。垂直同期を待つのは最初の 1 枚だけ）
        Renderer::End(*slot.target, waitedForVSync ? 0 : 1);
        waitedForVSync = true;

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
