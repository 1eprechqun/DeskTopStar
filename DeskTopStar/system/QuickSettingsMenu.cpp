#include "QuickSettingsMenu.h"

#include <Windows.h>
#include <algorithm>
#include <iterator>
#include <map>
#include "CWindow.h"
#include "WindowManager.h"
#include "WindowSizeConfig.h"
#include "WindowActions.h"
#include "ui/UICanvas.h"
#include "ui/UIPanel.h"
#include "ui/UIButton.h"
#include "ui/UISlider.h"
#include "ui/UIStyle.h"

namespace
{
    // ---- 見た目の大きさ ----
    constexpr float kMargin      = 8.0f;   // パネルの縁と UIElement の間
    constexpr float kSpacing     = 8.0f;   // UIElement どうしの間
    constexpr float kButton      = UIStyle::kButtonSize;
    constexpr float kSliderH     = 20.0f;
    constexpr int   kButtonCount = 3;
    constexpr float kPanelW      = kMargin * 2.0f + kButton * kButtonCount + kSpacing * (kButtonCount - 1);
    constexpr float kPanelH      = kMargin * 2.0f + kButton + kSpacing + kSliderH;
    constexpr float kCursorGap   = 4.0f;   // 右クリックした位置とパネルの間

    // ---- ボタンの画像 ----
    constexpr const char* kPinIcon   = "assets/texture/WindowLock.png";
    constexpr const char* kLockIcon  = "assets/texture/PosLock.png";
    constexpr const char* kCloseIcon = "assets/texture/Close.png";
    constexpr const char* kModeIcon  = "assets/texture/Option.png";   // 全体モードの切り替え（専用の画像ができるまでの仮）

    // ウィンドウ 1 枚ぶんの簡易設定 UI の UIElement（持ち主はそのウィンドウの UICanvas）
    struct MenuParts
    {
        UIPanel*        panel = nullptr;
        UIToggleButton* pin   = nullptr;
        UIToggleButton* lock  = nullptr;
        UIToggleButton* mode  = nullptr;   // 全体モードの切り替え（メインウィンドウだけ）
        UISlider*       size  = nullptr;   // 大きさ（0〜100%）
    };

    std::map<WindowId, MenuParts> g_menus;                       // ウィンドウの番号 → UIElement
    WindowId                      g_openId = kInvalidWindowId;  // 開いているウィンドウの番号
    POINT                         g_clickPos{};                 // 右クリックした位置（クライアント座標）
    bool                          g_prevDown[3] = {};           // 前のフレームでマウスのボタンを押していたか（左・右・中）

    // UIElement（ウィンドウが閉じられていれば、UIElement は UICanvas と一緒に破棄されているので nullptr）
    MenuParts* FindMenu(WindowId id)
    {
        if (WindowManager::GetWindowById(id) == nullptr)
        {
            g_menus.erase(id);
            return nullptr;
        }
        const auto it = g_menus.find(id);
        return (it != g_menus.end()) ? &it->second : nullptr;
    }

    // UICanvas の今の拡大率（表示スケール × 表示中の IWindowContent の縮小率）。UICanvas がなければ表示スケール
    float GetCanvasScale(const CWindow& window)
    {
        const UICanvas* canvas = window.GetUICanvas();
        return (canvas != nullptr) ? canvas->GetScale() : window.GetScale();
    }

    // パネルを置く：右クリックした位置の右下。はみ出すなら左・上に回し、クライアント領域の中に収める
    void PlacePanel(const CWindow& window, UIPanel& panel)
    {
        // UIElement の座標は表示スケール 100% のときの値なので、実際のピクセルの値を UICanvas の拡大率で割って合わせる
        const float scale   = GetCanvasScale(window);
        const float clientW = static_cast<float>(window.GetWidth())  / scale;
        const float clientH = static_cast<float>(window.GetHeight()) / scale;
        const float panelW  = panel.GetWidth();
        const float panelH  = panel.GetHeight();
        const float clickX  = static_cast<float>(g_clickPos.x) / scale;
        const float clickY  = static_cast<float>(g_clickPos.y) / scale;

        float x = clickX + kCursorGap;
        float y = clickY + kCursorGap;
        if (x + panelW > clientW) { x = clickX - kCursorGap - panelW; }
        if (y + panelH > clientH) { y = clickY - kCursorGap - panelH; }
        x = std::clamp(x, 0.0f, (std::max)(0.0f, clientW - panelW));
        y = std::clamp(y, 0.0f, (std::max)(0.0f, clientH - panelH));
        panel.SetOffset(x, y);
    }

    // ボタンの見た目・バーの値を、ウィンドウの実際の状態に合わせる
    void SyncParts(const CWindow& window, MenuParts& parts)
    {
        parts.pin->SetOn(window.IsPinned());
        parts.lock->SetOn(window.IsPositionLocked());
        if (parts.mode != nullptr)
        {
            parts.mode->SetOn(WindowManager::GetDisplayMode() == DisplayMode::Topmost);
        }
        if (!parts.size->IsPressed())   // 動かしている間は合わせない
        {
            parts.size->SetValue(WindowSizeConfig::GetPercent(window.GetTypeName()) / 100.0f);
        }
    }

    // カーソルがパネルの上にあるか（パネルの四角形は配置の値から求める。描く前でも判定できるように）
    bool IsCursorOnPanel(const CWindow& window, const UIPanel& panel)
    {
        POINT cursor{};
        GetCursorPos(&cursor);
        ScreenToClient(window.GetHWnd(), &cursor);
        const UIRect rect{ panel.GetOffsetX(), panel.GetOffsetY(), panel.GetWidth(), panel.GetHeight() };
        const float  scale = GetCanvasScale(window);   // UIElement の座標（100% のときの値）に直す
        return rect.Contains(static_cast<float>(cursor.x) / scale, static_cast<float>(cursor.y) / scale);
    }
}

void QuickSettingsMenu::Build(CWindow& window, UICanvas& canvas)
{
    const WindowId id = WindowManager::GetId(&window);
    if (id == kInvalidWindowId || g_menus.count(id) != 0)
    {
        return;   // 管理していないウィンドウ・作成済み
    }

    MenuParts parts;

    // パネル（位置は右クリックした位置から毎フレーム決めるので、UI Editor では動かさない）
    parts.panel = canvas.AddChild<UIPanel>();
    parts.panel->SetName("QuickMenu");
    parts.panel->SetAnchor(UIAnchor::TopLeft);
    parts.panel->SetSize(kPanelW, kPanelH);
    parts.panel->SetLayoutEditable(false);
    parts.panel->SetVisible(false);

    const auto buttonX = [](int index) { return kMargin + (kButton + kSpacing) * static_cast<float>(index); };

    // ピン（UIElement の処理は、番号からウィンドウを引き直す。閉じられた後に呼ばれても安全なように）
    parts.pin = parts.panel->AddChild<UIToggleButton>();
    parts.pin->SetName("QuickPin");
    parts.pin->SetOffset(buttonX(0), kMargin);
    parts.pin->SetIcon(kPinIcon);
    parts.pin->SetOnChanged([id](bool on) { WindowActions::SetPinned(id, on); });

    // 位置ロック
    parts.lock = parts.panel->AddChild<UIToggleButton>();
    parts.lock->SetName("QuickLock");
    parts.lock->SetOffset(buttonX(1), kMargin);
    parts.lock->SetIcon(kLockIcon);
    parts.lock->SetOnChanged([id](bool on) { WindowActions::SetPositionLocked(id, on); });

    if (window.IsMain())
    {
        // 全体モードの切り替え（オン＝最前面モード）
        parts.mode = parts.panel->AddChild<UIToggleButton>();
        parts.mode->SetName("QuickMode");
        parts.mode->SetOffset(buttonX(2), kMargin);
        parts.mode->SetIcon(kModeIcon);
        parts.mode->SetOnChanged([](bool on) { WindowActions::SetTopmostMode(on); });
    }
    else
    {
        // 閉じる
        auto* close = parts.panel->AddChild<UIButton>();
        close->SetName("QuickClose");
        close->SetOffset(buttonX(2), kMargin);
        close->SetIcon(kCloseIcon);
        close->SetOnClick([id]()
        {
            QuickSettingsMenu::Close();
            WindowManager::RequestCloseById(id);
        });
    }

    // 大きさ（0〜100%）。離したときに、同じ種類の全ウィンドウの大きさを変えて保存する
    //   （ドラッグ中に変えると、上端・横の中心を基準に左端が動き、バーの位置がずれて値が揺れるため）
    parts.size = parts.panel->AddChild<UISlider>();
    parts.size->SetName("QuickSize");
    parts.size->SetOffset(kMargin, kMargin + kButton + kSpacing);
    parts.size->SetSize(kPanelW - kMargin * 2.0f, kSliderH);
    parts.size->SetOnReleased([id](float value) { WindowActions::SetSizePercent(id, value * 100.0f); });

    g_menus[id] = parts;
}

void QuickSettingsMenu::Open(CWindow& window, int x, int y)
{
    const WindowId id    = WindowManager::GetId(&window);
    MenuParts*     parts = FindMenu(id);
    if (parts == nullptr)
    {
        return;   // 簡易設定 UI を作っていないウィンドウ
    }

    Close();   // 開いていれば閉じる（ほかのウィンドウのものも）

    g_openId   = id;
    g_clickPos = POINT{ x, y };
    PlacePanel(window, *parts->panel);
    SyncParts(window, *parts);
    parts->panel->SetVisible(true);
}

void QuickSettingsMenu::Close()
{
    if (g_openId == kInvalidWindowId)
    {
        return;
    }
    if (MenuParts* parts = FindMenu(g_openId))
    {
        parts->panel->SetVisible(false);
    }
    g_openId = kInvalidWindowId;
}

bool QuickSettingsMenu::IsOpen()
{
    return g_openId != kInvalidWindowId;
}

void QuickSettingsMenu::Update()
{
    // 閉じられたウィンドウの UIElement を忘れる
    for (auto it = g_menus.begin(); it != g_menus.end();)
    {
        it = (WindowManager::GetWindowById(it->first) == nullptr) ? g_menus.erase(it) : std::next(it);
    }

    // マウスのボタンが新しく押されたか（左・右・中。ほかのアプリの上で押した場合も含む）
    static constexpr int kButtons[3] = { VK_LBUTTON, VK_RBUTTON, VK_MBUTTON };
    bool pressed = false;
    for (int i = 0; i < 3; ++i)
    {
        const bool down = (GetAsyncKeyState(kButtons[i]) & 0x8000) != 0;
        if (down && !g_prevDown[i])
        {
            pressed = true;
        }
        g_prevDown[i] = down;
    }

    if (g_openId == kInvalidWindowId)
    {
        return;
    }
    CWindow*   window = WindowManager::GetWindowById(g_openId);
    MenuParts* parts  = FindMenu(g_openId);
    if (window == nullptr || !window->IsAlive() || parts == nullptr)
    {
        g_openId = kInvalidWindowId;   // 開いていたウィンドウが閉じられた
        return;
    }

    // 外をクリックしたら閉じる
    if (pressed && !IsCursorOnPanel(*window, *parts->panel))
    {
        Close();
        return;
    }

    // 大きさが変わってもはみ出さないように置き直し、ボタンの見た目をウィンドウの状態に合わせる
    PlacePanel(*window, *parts->panel);
    SyncParts(*window, *parts);
}

void QuickSettingsMenu::Clear()
{
    g_menus.clear();
    g_openId = kInvalidWindowId;
}
