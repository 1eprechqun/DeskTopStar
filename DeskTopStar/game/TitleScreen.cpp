#include "TitleScreen.h"

#include <cstdint>
#include <memory>
#include <utility>
#include "../system/CWindow.h"
#include "../system/IWindowContent.h"
#include "../system/WindowManager.h"
#include "../system/ui/UICanvas.h"
#include "../system/ui/UIPanel.h"
#include "../system/ui/UIButton.h"
#include "../system/ui/UIText.h"
#include "../system/ui/UIImage.h"
#include "../system/audio/StreamingSound.h"
#include "../system/ui/UIStyle.h"

namespace
{
    // ---- 配置（UICanvas の座標）----
    constexpr float kTitleW       = 480.0f;   // タイトル：上の中央が基準。
    constexpr float kTitleH       = 96.0f;
    constexpr float kTitleFont    = 64.0f;
    constexpr float kTitleOffsetY = 16.0f;
    constexpr float kStartW       = 220.0f;   // 開始ボタン：下の中央が基準。
    constexpr float kStartH       = 40.0f;
    constexpr float kStartFont    = 18.0f;
    constexpr float kStartOffsetY = -24.0f;

    /// 背景の画像。Cover で表示し、はみ出した部分は focus の位置を中心に残して切る。
    constexpr const char* kBackImage   = "assets/texture/TerraStarIcon.png";
    constexpr float       kBackFocusX  = 0.5f;
    constexpr float       kBackFocusY  = 0.40f;   // 16:9 で上下を切ったときに、ドームの星が収まる位置。

    /// BGM とフェードアウト時間 [s]。
    constexpr const wchar_t* kBgmPath        = L"assets/sound/BGM/Title/BGM_Title_Under_Glass_and_Starlight.mp3";
    constexpr float          kBgmFadeSeconds = 0.5f;

    /// 下地の色。背景の画像が読めなかったときに、代わりにこの色が見える。
    const Color kBackColor = Color(0.03f, 0.04f, 0.09f, 0.90f);

    // UIElement のポインタ。実体はメインウィンドウの UICanvas が持っている。
    struct ScreenParts
    {
        UIPanel*  panel = nullptr;   // ルート。image・title・start はこの子。
        UIImage*  image = nullptr;
        UIText*   title = nullptr;
        UIButton* start = nullptr;
    };

    ScreenParts           g_parts;
    WindowId              g_mainId  = kInvalidWindowId;
    bool                  g_open    = false;              // Open で true、TitleContent::OnDetach で false。
    bool                  g_started = false;              // コールバックを 2 回呼ばないため。
    std::function<void()> g_onStart;
    StreamingSound        g_bgm;

    /**
     * @brief タイトル画面の IWindowContent です。
     * @details 3D の描画はなく、見えるのは UICanvas の UIElement だけなので Draw は何もしない。
     */
    class TitleContent : public IWindowContent
    {
    public:
        void OnAttach(CWindow& /*window*/) override
        {
            g_open = true;
            if (g_parts.panel != nullptr)
            {
                g_parts.panel->SetVisible(true);
            }
            g_bgm.Play(kBgmPath, true);   // 音を鳴らせないときは何もしない。
        }

        void OnDetach() override
        {
            g_open = false;
            g_bgm.FadeOut(kBgmFadeSeconds);   // 待たずに戻る。音量を下げて止めるのはデコード用のスレッド。

            // 終了処理の途中では、TitleScreen::Clear でポインタを捨てているので触らない。
            if (g_parts.panel != nullptr)
            {
                g_parts.panel->SetVisible(false);
            }
        }

        void Update(uint64_t /*deltaTime*/) override {}
        void Draw(uint64_t /*deltaTime*/) override {}

        const char* GetContentName() const override { return "TitleScreen"; }
    };

    void OnStartClicked()
    {
        if (!g_open || g_started)
        {
            return;   // SetContent が実際に切り替えるのは次のフレームの Update の最初なので、その間に何度押されても 1 回だけにする。
        }
        g_started = true;
        if (g_onStart)
        {
            g_onStart();
        }
    }
}

void TitleScreen::Build(CWindow& mainWindow, UICanvas& canvas, std::function<void()> onStart)
{
    if (g_parts.panel != nullptr)
    {
        return;   // 作成済み。
    }
    g_mainId  = WindowManager::GetId(&mainWindow);
    g_onStart = std::move(onStart);

    // 一番下の下地。クリックを受け止めないので、ドラッグ・右クリックは CWindow 側に届く。
    g_parts.panel = canvas.AddChild<UIPanel>();
    g_parts.panel->SetName("TitleScreen");
    g_parts.panel->SetFillParent(true);
    g_parts.panel->SetColor(kBackColor);
    g_parts.panel->SetHitTestable(false);
    g_parts.panel->SetVisible(false);

    // 子は追加した順に描かれるので、背景の画像を最初に追加する。
    g_parts.image = g_parts.panel->AddChild<UIImage>();
    g_parts.image->SetName("TitleBackground");
    g_parts.image->SetFillParent(true);
    g_parts.image->SetTexture(kBackImage);
    g_parts.image->SetFitMode(UIImage::FitMode::Cover);
    g_parts.image->SetFocus(kBackFocusX, kBackFocusY);

    g_parts.title = g_parts.panel->AddChild<UIText>();
    g_parts.title->SetName("TitleName");
    g_parts.title->SetAnchor(UIAnchor::TopCenter);
    g_parts.title->SetOffset(0.0f, kTitleOffsetY);
    g_parts.title->SetSize(kTitleW, kTitleH);
    g_parts.title->SetFontSize(kTitleFont);
    g_parts.title->SetAlign(UIText::Align::Center);
    g_parts.title->SetText(u8"TerraStar");
    g_parts.title->SetTextEditable(true);

    g_parts.start = g_parts.panel->AddChild<UIButton>();
    g_parts.start->SetName("TitleStart");
    g_parts.start->SetAnchor(UIAnchor::BottomCenter);
    g_parts.start->SetOffset(0.0f, kStartOffsetY);
    g_parts.start->SetSize(kStartW, kStartH);
    g_parts.start->SetText(u8"ステーションへ戻る");
    g_parts.start->GetLabel()->SetFontSize(kStartFont);
    g_parts.start->SetOnClick([]() { OnStartClicked(); });
}

void TitleScreen::Open()
{
    if (g_parts.panel == nullptr)
    {
        return;
    }
    CWindow* window = WindowManager::GetWindowById(g_mainId);
    if (window == nullptr || !window->IsAlive())
    {
        return;
    }
    g_open    = true;
    g_started = false;
    WindowManager::SetContent(window, std::make_unique<TitleContent>());
}

bool TitleScreen::IsOpen()
{
    return g_open;
}

void TitleScreen::Clear()
{
    g_bgm.Stop();   // フェード中でもすぐ止めて、スレッドの終わりを待つ（この後で AudioEngine::Dispose するため）。
    g_parts = ScreenParts{};
    g_onStart = nullptr;
}
