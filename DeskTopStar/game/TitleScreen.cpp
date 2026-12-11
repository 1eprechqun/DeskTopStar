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
    // ---- 見た目の大きさ（クライアント座標）----
    constexpr float kTitleW       = 480.0f;   // タイトルの文字の部品の大きさ（上の中央に置く）
    constexpr float kTitleH       = 96.0f;
    constexpr float kTitleFont    = 64.0f;
    constexpr float kTitleOffsetY = 16.0f;    // 上端から下へ
    constexpr float kStartW       = 220.0f;   // 「ステーションへ戻る」ボタンの大きさ（下の中央に置く）
    constexpr float kStartH       = 40.0f;
    constexpr float kStartFont    = 18.0f;
    constexpr float kStartOffsetY = -24.0f;   // 下端から上へ

    /// 背景の画像と、画像のどこを中心に残すか（ウィンドウを埋めて、はみ出した上下・左右を切る）
    constexpr const char* kBackImage   = "assets/texture/TerraStarIcon.png";
    constexpr float       kBackFocusX  = 0.5f;
    constexpr float       kBackFocusY  = 0.40f;   // ドームの星が収まるように少し上寄り

    /// タイトル画面の BGM（ループ再生）と、止めるときのフェードアウトの長さ（秒）
    constexpr const wchar_t* kBgmPath        = L"assets/sound/BGM/Title/BGM_Title_Under_Glass_and_Starlight.mp3";
    constexpr float          kBgmFadeSeconds = 0.5f;

    /// 画面の下地の色（画像が読めなかったときに見える。宇宙らしい暗い青）
    const Color kBackColor = Color(0.03f, 0.04f, 0.09f, 0.90f);

    // 画面の部品（持ち主はメインウィンドウの UICanvas）
    struct ScreenParts
    {
        UIPanel*  panel = nullptr;   // 下地（背景の画像・タイトルの文字・ボタンはこの子）
        UIImage*  image = nullptr;
        UIText*   title = nullptr;
        UIButton* start = nullptr;
    };

    ScreenParts           g_parts;
    WindowId              g_mainId  = kInvalidWindowId;   // メインウィンドウの番号
    bool                  g_open    = false;              // 表示している（Open を呼んだ時点で true）
    bool                  g_started = false;              // 「ステーションへ戻る」を押した（2 回呼ばないように）
    std::function<void()> g_onStart;
    StreamingSound        g_bgm;                          // タイトル画面の BGM

    /**
     * @brief タイトル画面の中身です（メインウィンドウに載せる）。
     * @details 描くものは自前 UI の部品だけなので、Draw では何もしない。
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
            g_bgm.Play(kBgmPath, true);   // 音を鳴らせないときは鳴らないだけ
        }

        void OnDetach() override
        {
            g_open = false;
            g_bgm.FadeOut(kBgmFadeSeconds);   // 待たずに戻る（小さくなって止まるのは読み込み用のスレッド）

            // 部品を忘れた後（終了処理の途中）は、部品に触らない
            if (g_parts.panel != nullptr)
            {
                g_parts.panel->SetVisible(false);
            }
        }

        void Update(uint64_t /*deltaTime*/) override {}
        void Draw(uint64_t /*deltaTime*/) override {}

        const char* GetContentName() const override { return "TitleScreen"; }
    };

    /// 「ステーションへ戻る」を押したとき
    void OnStartClicked()
    {
        if (!g_open || g_started)
        {
            return;   // 中身の入れ替えは次の更新の頭なので、続けて押されても 1 回だけにする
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
        return;   // 作成済み
    }
    g_mainId  = WindowManager::GetId(&mainWindow);
    g_onStart = std::move(onStart);

    // 下地（ウィンドウ全体）。クリックは受け止めず、ウィンドウのドラッグ・右クリックに渡す
    g_parts.panel = canvas.AddChild<UIPanel>();
    g_parts.panel->SetName("TitleScreen");
    g_parts.panel->SetFillParent(true);
    g_parts.panel->SetColor(kBackColor);
    g_parts.panel->SetHitTestable(false);
    g_parts.panel->SetVisible(false);

    // 背景の画像（タイトルの文字・ボタンより先に作り、奥に描く）
    g_parts.image = g_parts.panel->AddChild<UIImage>();
    g_parts.image->SetName("TitleBackground");
    g_parts.image->SetFillParent(true);
    g_parts.image->SetTexture(kBackImage);
    g_parts.image->SetFitMode(UIImage::FitMode::Cover);
    g_parts.image->SetFocus(kBackFocusX, kBackFocusY);

    // ゲームのタイトル
    g_parts.title = g_parts.panel->AddChild<UIText>();
    g_parts.title->SetName("TitleName");
    g_parts.title->SetAnchor(UIAnchor::TopCenter);
    g_parts.title->SetOffset(0.0f, kTitleOffsetY);
    g_parts.title->SetSize(kTitleW, kTitleH);
    g_parts.title->SetFontSize(kTitleFont);
    g_parts.title->SetAlign(UIText::Align::Center);
    g_parts.title->SetText(u8"TerraStar");
    g_parts.title->SetTextEditable(true);

    // ステーションへ戻る（ゲームを始める）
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
    g_bgm.Stop();   // フェードアウトの途中でも、すぐに止める
    g_parts = ScreenParts{};
    g_onStart = nullptr;
}
