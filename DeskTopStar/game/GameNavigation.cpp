#include "GameNavigation.h"

#include <memory>
#include "StationContent.h"
#include "PlanetContent.h"
#include "StarMapWindow.h"
#include "ReceiveLogWindow.h"
#include "../system/CWindow.h"
#include "../system/WindowManager.h"
#include "../system/ui/UICanvas.h"
#include "../system/ui/UIButton.h"
#include "../system/ui/UIText.h"
#include "../system/ui/UIStyle.h"

namespace
{
    // ---- 配置（UICanvas の座標。左下が基準）----
    constexpr float kMargin   = 8.0f;
    constexpr float kButtonW  = 140.0f;
    constexpr float kButtonH  = UIStyle::kButtonSize;
    constexpr float kFontSize = 15.0f;

    UIButton*               g_button = nullptr;                          // 実体はメインウィンドウの UICanvas が持っている。
    UIButton*               g_mapButton = nullptr;                       // 「マップへ」（ステーションの画面のときだけ出す。同上）。
    WindowId                g_mainId = kInvalidWindowId;                 // CWindow* は破棄されると無効になるので、ID で持って使うたびに取り直す。
    GameNavigation::Screen  g_screen = GameNavigation::Screen::None;

    /// ボタンの文字と表示を g_screen に合わせる。
    void SyncButton()
    {
        if (g_mapButton != nullptr)
        {
            g_mapButton->SetVisible(g_screen == GameNavigation::Screen::Station);
        }
        if (g_button == nullptr)
        {
            return;
        }
        switch (g_screen)
        {
        case GameNavigation::Screen::Station:
            g_button->SetText(u8"自分の星へ");
            g_button->SetVisible(true);
            break;
        case GameNavigation::Screen::Planet:
            g_button->SetText(u8"ステーションへ");
            g_button->SetVisible(true);
            break;
        case GameNavigation::Screen::None:
        default:
            g_button->SetVisible(false);
            break;
        }
    }

    /// 押したとき：表示していない方の画面へ切り替える。
    void OnButtonClicked()
    {
        if (g_screen == GameNavigation::Screen::Station)
        {
            GameNavigation::GoToPlanet();
        }
        else if (g_screen == GameNavigation::Screen::Planet)
        {
            GameNavigation::GoToStation();
        }
    }

    /// メインウィンドウ。もう破棄されていたら nullptr。
    CWindow* GetMainWindow()
    {
        CWindow* window = WindowManager::GetWindowById(g_mainId);
        return (window != nullptr && window->IsAlive()) ? window : nullptr;
    }
}

void GameNavigation::Build(CWindow& mainWindow, UICanvas& canvas)
{
    if (g_button != nullptr)
    {
        return;   // 作成済み。
    }
    g_mainId = WindowManager::GetId(&mainWindow);

    g_button = canvas.AddChild<UIButton>();
    g_button->SetName("MainNavigate");
    g_button->SetAnchor(UIAnchor::BottomLeft);
    g_button->SetOffset(kMargin, -kMargin);
    g_button->SetSize(kButtonW, kButtonH);
    g_button->SetText(u8"自分の星へ");
    g_button->GetLabel()->SetFontSize(kFontSize);
    g_button->GetLabel()->SetTextEditable(false);   // 文字は画面に合わせてコードで書き換えるので、UI Editor では書き換えさせない。
    g_button->SetOnClick([]() { OnButtonClicked(); });
    g_button->SetVisible(false);

    // 「マップへ」：星系マップのウィンドウを開く（開いていれば閉じる）。
    g_mapButton = canvas.AddChild<UIButton>();
    g_mapButton->SetName("MapButton");
    g_mapButton->SetAnchor(UIAnchor::TopLeft);
    g_mapButton->SetOffset(kMargin, kMargin);
    g_mapButton->SetSize(kButtonW, kButtonH);
    g_mapButton->SetText(u8"マップへ");
    g_mapButton->GetLabel()->SetFontSize(kFontSize);
    g_mapButton->SetOnClick([]()
    {
        if (CWindow* window = GetMainWindow())
        {
            WindowManager::Toggle(StarMapWindow::kName, window);
        }
    });
    g_mapButton->SetVisible(false);
}

void GameNavigation::GoToStation()
{
    if (CWindow* window = GetMainWindow())
    {
        WindowManager::SetContent(window, std::make_unique<StationContent>());
    }
}

void GameNavigation::GoToPlanet()
{
    if (CWindow* window = GetMainWindow())
    {
        WindowManager::SetContent(window, std::make_unique<PlanetContent>());
    }
}

void GameNavigation::ShowScreen(Screen screen)
{
    g_screen = screen;
    SyncButton();

    // 前回開いたまま終了した星系マップは、ステーションの画面に入ってから開き直す（2 回目からは何もしない）。
    if (screen == Screen::Station)
    {
        WindowManager::RestorePendingWindow(StarMapWindow::kName);
    }
    // 受け取りログは、ステーションと自分の星のどちらの画面でも開いておく（本設定画面でオフにしていれば開かない）。
    if (screen == Screen::Station || screen == Screen::Planet)
    {
        ReceiveLogWindow::OpenIfShown();
    }
}

void GameNavigation::HideScreen(Screen screen)
{
    // SetContent では古いコンテンツの OnDetach が新しいコンテンツの OnAttach より先に呼ばれるが、
    // 呼ばれる順番に頼らないよう、表示中の画面と同じときだけ隠す。
    if (g_screen == screen)
    {
        g_screen = Screen::None;
        SyncButton();
    }
}

GameNavigation::Screen GameNavigation::GetScreen()
{
    return g_screen;
}

void GameNavigation::Clear()
{
    g_button    = nullptr;
    g_mapButton = nullptr;
    g_screen = Screen::None;
}
