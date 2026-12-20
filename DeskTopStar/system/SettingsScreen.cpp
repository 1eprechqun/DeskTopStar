#include "SettingsScreen.h"

#include <Windows.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include "CWindow.h"
#include "IWindowContent.h"
#include "WindowManager.h"
#include "WindowSizeConfig.h"
#include "UserSettings.h"
#include "WindowActions.h"
#include "ui/UICanvas.h"
#include "ui/UIPanel.h"
#include "ui/UIButton.h"
#include "ui/UISlider.h"
#include "ui/UIText.h"
#include "ui/UIStyle.h"

namespace
{
    // ---- 見た目の大きさ（クライアント座標。左上から置く）----
    constexpr float kPadding     = 16.0f;                 // 画面の縁と UIElement の間
    constexpr float kTitleY      = 12.0f;
    constexpr float kTitleH      = 36.0f;
    constexpr float kTitleFont   = 22.0f;
    constexpr float kRowTop      = 64.0f;                 // 1 行目の上端
    constexpr float kRowStep     = 44.0f;                 // 行の間隔
    constexpr float kRowH        = UIStyle::kButtonSize;  // 行の高さ（ボタンと同じ）
    constexpr float kLabelW      = 112.0f;                // 項目名の幅
    constexpr float kLabelFont   = 16.0f;
    constexpr float kControlX    = kPadding + kLabelW + 8.0f;   // ボタン・バーの左端
    constexpr float kStateGap    = 8.0f;                  // ボタンと状態の文字の間
    constexpr float kStateW      = 96.0f;                 // 状態の文字の幅
    constexpr float kStateFont   = 15.0f;
    constexpr float kSliderW     = 118.0f;
    constexpr float kSliderH     = 20.0f;
    constexpr float kBackW       = 96.0f;
    constexpr float kBackH       = UIStyle::kButtonSize;

    constexpr int   kFixedRows   = 5;                     // 決まった行の数（表示モード〜ウィンドウ復元）。AddToggleRow の行はこの下に並ぶ

    // 全部の UIElement が収まる幅（表示スケール 100% のとき）。ウィンドウがこれより小さいときは UI 全体を縮める。
    //   幅：項目名 → ボタン → 状態の文字 → 右の余白。高さは行の数で変わるので GetDesignH で求める。
    constexpr float kDesignW     = kControlX + UIStyle::kButtonSize + kStateGap + kStateW + kPadding;

    /// 画面の背景の色（下の表示が透けすぎないように、簡易設定 UI のパネルより濃くする）
    const Color kScreenColor = Color(0.10f, 0.10f, 0.14f, 0.92f);

    // ---- ボタンの画像 ----
    constexpr const char* kModeIcon = "assets/texture/Option.png";   // 全体モード（専用の画像ができるまでの仮）
    constexpr const char* kPinIcon  = "assets/texture/WindowLock.png";
    constexpr const char* kLockIcon = "assets/texture/PosLock.png";

    // ゲームの側から足した行（AddToggleRow）
    struct ExtraRow
    {
        std::string               name;
        std::u8string             label;
        std::function<bool()>     isOn;
        std::function<void(bool)> setOn;
        UIToggleButton*           toggle = nullptr;   // 持ち主はメインウィンドウの UICanvas
        UIText*                   state  = nullptr;
    };
    std::vector<ExtraRow> g_extraRows;

    /// 全部の UIElement が収まる高さ（表示スケール 100% のとき）。
    ///   最後の行の下端 → 間 → 戻るボタン → 下の余白。
    float GetDesignH()
    {
        const int rows = kFixedRows + static_cast<int>(g_extraRows.size());
        return kRowTop + kRowStep * static_cast<float>(rows - 1) + kRowH + 8.0f + kBackH + kPadding;
    }

    // 画面の UIElement（持ち主はメインウィンドウの UICanvas）
    struct ScreenParts
    {
        UIPanel*        panel        = nullptr;
        UIToggleButton* mode         = nullptr;   // 全体モード（オン＝最前面）
        UIText*         modeState    = nullptr;
        UIToggleButton* pin          = nullptr;
        UIToggleButton* lock         = nullptr;
        UISlider*       size         = nullptr;   // 大きさ（0〜100%）
        UIToggleButton* restore      = nullptr;   // 開いていたウィンドウを次回も開くか
        UIText*         restoreState = nullptr;
    };

    ScreenParts     g_parts;
    WindowId        g_mainId  = kInvalidWindowId;   // メインウィンドウの番号
    float           g_aspect  = SettingsScreen::kDefaultAspect;
    bool            g_open    = false;              // 開いている（開くのを予約した時点で true）
    IWindowContent* g_content = nullptr;            // 載っている本設定画面の IWindowContent（載る前・外した後は nullptr）

    RECT     g_savedRect{};    // 開く前のウィンドウの位置と大きさ（スクリーン座標）

    /// rect が一番多く重なっているモニターの作業領域
    RECT GetWorkArea(const RECT& rect)
    {
        RECT work{};
        MONITORINFO info{};
        info.cbSize = sizeof(info);
        const HMONITOR monitor = MonitorFromRect(&rect, MONITOR_DEFAULTTONEAREST);
        if (monitor != nullptr && GetMonitorInfo(monitor, &info))
        {
            work = info.rcWork;
        }
        else
        {
            SystemParametersInfo(SPI_GETWORKAREA, 0, &work, 0);
        }
        return work;
    }

    /// ウィンドウを本設定画面の大きさにする（高さは大きさの設定のまま、幅を縦横比に合わせる）
    void FitToScreen(CWindow& window)
    {
        RECT current{};
        GetWindowRect(window.GetHWnd(), &current);

        // 高さは種類の大きさの設定から決める（ほかから幅を変えられていても、高さは設定の値に戻す）。
        //   ウィンドウのあるモニターの拡大率に合わせた大きさ
        uint32_t baseW = 0;
        uint32_t baseH = 0;
        if (!WindowSizeConfig::CalcSizeForWindow(window, baseW, baseH))
        {
            baseH = window.GetHeight();
        }
        const uint32_t height = (std::max)(1u, baseH);
        const uint32_t width  = (std::max)(1u, static_cast<uint32_t>(std::lround(static_cast<float>(height) * g_aspect)));

        // 上端・横の中心を基準に幅を変える
        const LONG centerX = (current.left + current.right) / 2;
        LONG       x       = centerX - static_cast<LONG>(width) / 2;
        const LONG y       = current.top;

        // 作業領域から横にはみ出すときは、横の中心が作業領域の中心より右なら右端を、
        // 左（中心ちょうども含む）なら左端を揃える（幅が作業領域より広いときも同じ）
        const RECT next{ x, y, x + static_cast<LONG>(width), y + static_cast<LONG>(height) };
        const RECT work = GetWorkArea(next);
        if (next.left < work.left || next.right > work.right)
        {
            const LONG workCenterX = (work.left + work.right) / 2;
            x = (centerX > workCenterX) ? work.right - static_cast<LONG>(width) : work.left;
        }

        // 位置ロック中でも動かす（プログラムからの移動）
        window.SetClientRect(x, y, width, height);
    }

    /// 開く前の幅と位置に戻す
    void RestoreFromScreen(CWindow& window)
    {
        const LONG savedW = g_savedRect.right - g_savedRect.left;
        const LONG savedH = g_savedRect.bottom - g_savedRect.top;

        uint32_t width  = static_cast<uint32_t>((std::max)(1L, savedW));
        uint32_t height = static_cast<uint32_t>((std::max)(1L, savedH));
        // 開いている間に大きさや表示スケールが変わっていれば、その大きさ
        WindowSizeConfig::CalcSizeForWindow(window, width, height);

        // 大きさが変わっていなければ元の位置のまま。変わっていれば、元の上端・横の中心を基準にする
        LONG x = g_savedRect.left;
        if (static_cast<LONG>(width) != savedW)
        {
            x = g_savedRect.left + savedW / 2 - static_cast<LONG>(width) / 2;
        }
        window.SetClientRect(x, g_savedRect.top, width, height);
    }

    /// UIElement の見た目を、今の設定に合わせる
    void SyncParts(const CWindow& window)
    {
        if (g_parts.panel == nullptr)
        {
            return;
        }
        const bool topmost = (WindowManager::GetDisplayMode() == DisplayMode::Topmost);
        g_parts.mode->SetOn(topmost);
        g_parts.modeState->SetText(topmost ? u8"最前面" : u8"ウィンドウ");

        g_parts.pin->SetOn(window.IsPinned());
        g_parts.lock->SetOn(window.IsPositionLocked());

        if (!g_parts.size->IsPressed())   // 動かしている間は合わせない
        {
            g_parts.size->SetValue(WindowSizeConfig::GetPercent(window.GetTypeName()) / 100.0f);
        }

        const bool restore = UserSettings::GetRestoreOpenWindows();
        g_parts.restore->SetOn(restore);
        g_parts.restoreState->SetText(restore ? u8"オン" : u8"オフ");

        // ゲームの側から足した行
        for (ExtraRow& row : g_extraRows)
        {
            if (row.toggle == nullptr || row.state == nullptr)
            {
                continue;
            }
            const bool on = row.isOn ? row.isOn() : false;
            row.toggle->SetOn(on);
            row.state->SetText(on ? u8"オン" : u8"オフ");
        }
    }

    /**
     * @brief 本設定画面の IWindowContent です（メインウィンドウのモデルの表示の上に重ねて載せる）。
     * @details 描くものは UIElement だけなので、Draw では何もしない。
     */
    class SettingsContent : public IWindowContent
    {
    public:
        void OnAttach(CWindow& window) override
        {
            m_Window  = &window;
            g_content = this;

            // 戻るときのために、今の位置と大きさを覚えてから本設定画面の大きさにする
            GetWindowRect(window.GetHWnd(), &g_savedRect);
            FitToScreen(window);

            if (g_parts.panel != nullptr)
            {
                g_parts.panel->SetVisible(true);
            }
            SyncParts(window);
        }

        void OnDetach() override
        {
            g_content = nullptr;
            g_open    = false;

            // UIElement を忘れた後（終了処理の途中）は、UIElement も大きさも触らない
            if (g_parts.panel != nullptr)
            {
                g_parts.panel->SetVisible(false);
                if (m_Window != nullptr && m_Window->IsAlive())
                {
                    RestoreFromScreen(*m_Window);
                }
            }
            m_Window = nullptr;
        }

        void Update(uint64_t /*deltaTime*/) override
        {
            if (m_Window == nullptr || !m_Window->IsAlive())
            {
                return;
            }
            SyncParts(*m_Window);
        }

        /// 大きさの設定が変わったとき（大きさのバー・Debug の大きさの編集・Revert など）は、
        /// 種類の大きさ（16:9 など）ではなく、本設定画面の大きさにする
        bool ApplyWindowSize(CWindow& window) override
        {
            FitToScreen(window);
            return true;
        }

        /// ウィンドウが全部の UIElement の入る大きさより小さいときは、足りない向きに合わせて UI 全体を縮める（大きくはしない）
        float GetUIZoom(const CWindow& window) const override
        {
            const float scale = window.GetScale();
            const float zoomW = static_cast<float>(window.GetWidth())  / (kDesignW * scale);
            const float zoomH = static_cast<float>(window.GetHeight()) / (GetDesignH() * scale);
            return (std::max)(0.1f, (std::min)({ 1.0f, zoomW, zoomH }));   // ウィンドウがとても小さくても 0 にはしない
        }

        void Draw(uint64_t /*deltaTime*/) override {}

        const char* GetContentName() const override { return "SettingsScreen"; }

    private:
        CWindow* m_Window = nullptr;
    };

    /// 1 行の項目名を作る
    UIText* AddLabel(UIPanel& panel, const char* name, int row, std::u8string_view text)
    {
        auto* label = panel.AddChild<UIText>();
        label->SetName(name);
        label->SetAnchor(UIAnchor::TopLeft);
        label->SetOffset(kPadding, kRowTop + kRowStep * static_cast<float>(row));
        label->SetSize(kLabelW, kRowH);
        label->SetFontSize(kLabelFont);
        label->SetText(text);
        label->SetTextEditable(true);
        return label;
    }

    /// 1 行の切り替えボタンを作る（icon が空ならアイコンなし）
    UIToggleButton* AddToggle(UIPanel& panel, const char* name, int row, const char* icon)
    {
        auto* toggle = panel.AddChild<UIToggleButton>();
        toggle->SetName(name);
        toggle->SetAnchor(UIAnchor::TopLeft);
        toggle->SetOffset(kControlX, kRowTop + kRowStep * static_cast<float>(row));
        if (icon != nullptr)
        {
            toggle->SetIcon(icon);
        }
        return toggle;
    }

    /// ボタンの右に、状態を表す文字を作る（文字はプログラムが決めるので書き換えは許可しない）
    UIText* AddState(UIPanel& panel, const char* name, int row)
    {
        auto* state = panel.AddChild<UIText>();
        state->SetName(name);
        state->SetAnchor(UIAnchor::TopLeft);
        state->SetOffset(kControlX + UIStyle::kButtonSize + kStateGap, kRowTop + kRowStep * static_cast<float>(row));
        state->SetSize(kStateW, kRowH);
        state->SetFontSize(kStateFont);
        return state;
    }
}

void SettingsScreen::Build(CWindow& mainWindow, UICanvas& canvas)
{
    if (g_parts.panel != nullptr)
    {
        return;   // 作成済み
    }
    g_mainId = WindowManager::GetId(&mainWindow);

    // 背景（ウィンドウ全体。上のクリックは受け止めるので、開いている間はドラッグで動かない）
    g_parts.panel = canvas.AddChild<UIPanel>();
    g_parts.panel->SetName("SettingsScreen");
    g_parts.panel->SetFillParent(true);
    g_parts.panel->SetColor(kScreenColor);
    g_parts.panel->SetVisible(false);
    UIPanel& panel = *g_parts.panel;

    // 見出し
    auto* title = panel.AddChild<UIText>();
    title->SetName("SettingsTitle");
    title->SetAnchor(UIAnchor::TopLeft);
    title->SetOffset(kPadding, kTitleY);
    title->SetSize(200.0f, kTitleH);
    title->SetFontSize(kTitleFont);
    title->SetText(u8"設定");
    title->SetTextEditable(true);

    // 全体モード（オン＝最前面）
    AddLabel(panel, "SettingsModeLabel", 0, u8"表示モード");
    g_parts.mode = AddToggle(panel, "SettingsMode", 0, kModeIcon);
    g_parts.mode->SetOnChanged([](bool on) { WindowActions::SetTopmostMode(on); });
    g_parts.modeState = AddState(panel, "SettingsModeState", 0);

    // ピン（UIElement の処理は、番号からウィンドウを引き直す）
    AddLabel(panel, "SettingsPinLabel", 1, u8"ピン止め");
    g_parts.pin = AddToggle(panel, "SettingsPin", 1, kPinIcon);
    g_parts.pin->SetOnChanged([](bool on) { WindowActions::SetPinned(g_mainId, on); });

    // 位置ロック
    AddLabel(panel, "SettingsLockLabel", 2, u8"位置ロック");
    g_parts.lock = AddToggle(panel, "SettingsLock", 2, kLockIcon);
    g_parts.lock->SetOnChanged([](bool on) { WindowActions::SetPositionLocked(g_mainId, on); });

    // 大きさ（0〜100%）。離したときに大きさを変えて保存し、本設定画面の幅に合わせ直す
    AddLabel(panel, "SettingsSizeLabel", 3, u8"大きさ");
    g_parts.size = panel.AddChild<UISlider>();
    g_parts.size->SetName("SettingsSize");
    g_parts.size->SetAnchor(UIAnchor::TopLeft);
    g_parts.size->SetOffset(kControlX, kRowTop + kRowStep * 3.0f + (kRowH - kSliderH) * 0.5f);
    g_parts.size->SetSize(kSliderW, kSliderH);
    //   （本設定画面の大きさにするのは、WindowManager から呼ばれる ApplyWindowSize が行う）
    g_parts.size->SetOnReleased([](float value) { WindowActions::SetSizePercent(g_mainId, value * 100.0f); });

    // 開いていたウィンドウを次回も開くか
    AddLabel(panel, "SettingsRestoreLabel", 4, u8"ウィンドウ復元");
    g_parts.restore = AddToggle(panel, "SettingsRestore", 4, nullptr);
    g_parts.restore->SetOnChanged([](bool on) { WindowActions::SetRestoreOpenWindows(on); });
    g_parts.restoreState = AddState(panel, "SettingsRestoreState", 4);

    // ゲームの側から足した行（「ウィンドウ復元」の次の行から）
    for (size_t i = 0; i < g_extraRows.size(); ++i)
    {
        ExtraRow& row = g_extraRows[i];
        const int index = kFixedRows + static_cast<int>(i);
        AddLabel(panel, (row.name + "Label").c_str(), index, row.label);
        row.toggle = AddToggle(panel, row.name.c_str(), index, nullptr);
        row.toggle->SetOnChanged(row.setOn);
        row.state = AddState(panel, (row.name + "State").c_str(), index);
    }

    // 戻る（左下）
    auto* back = panel.AddChild<UIButton>();
    back->SetName("SettingsBack");
    back->SetAnchor(UIAnchor::BottomLeft);
    back->SetOffset(kPadding, -kPadding);
    back->SetSize(kBackW, kBackH);
    back->SetOnClick([]() { SettingsScreen::Close(); });

    auto* backText = back->AddChild<UIText>();
    backText->SetName("SettingsBackText");
    backText->SetFillParent(true);
    backText->SetAlign(UIText::Align::Center);
    backText->SetFontSize(kLabelFont);
    backText->SetColor(Color(0.10f, 0.10f, 0.14f, 1.0f));   // 白い板の上なので濃い色
    backText->SetText(u8"戻る");
    backText->SetTextEditable(true);
}

void SettingsScreen::AddToggleRow(const std::string& name, std::u8string_view label,
                                  std::function<bool()> isOn, std::function<void(bool)> setOn)
{
    ExtraRow row;
    row.name  = name;
    row.label = std::u8string(label);
    row.isOn  = std::move(isOn);
    row.setOn = std::move(setOn);
    g_extraRows.push_back(std::move(row));
}

void SettingsScreen::Open()
{
    if (g_open || g_parts.panel == nullptr)
    {
        return;
    }
    CWindow* window = WindowManager::GetWindowById(g_mainId);
    if (window == nullptr || !window->IsAlive())
    {
        return;
    }
    g_open = true;
    WindowManager::PushContent(window, std::make_unique<SettingsContent>());
}

void SettingsScreen::Close()
{
    if (!g_open)
    {
        return;
    }
    g_open = false;

    CWindow* window = WindowManager::GetWindowById(g_mainId);
    if (window == nullptr)
    {
        return;
    }
    // 載せる前（予約中）か、一番上に載っているときだけ外す（ほかの IWindowContent が上に載っていたら、それを外さないように）
    if (g_content == nullptr || WindowManager::GetContent(window) == g_content)
    {
        WindowManager::PopContent(window);
    }
}

void SettingsScreen::Toggle()
{
    if (g_open)
    {
        Close();
    }
    else
    {
        Open();
    }
}

bool SettingsScreen::IsOpen()
{
    return g_open;
}

float SettingsScreen::GetAspect()
{
    return g_aspect;
}

void SettingsScreen::SetAspect(float aspect)
{
    g_aspect = std::clamp(aspect, kMinAspect, kMaxAspect);

    if (g_content != nullptr)
    {
        if (CWindow* window = WindowManager::GetWindowById(g_mainId); window && window->IsAlive())
        {
            FitToScreen(*window);
        }
    }
}

void SettingsScreen::Clear()
{
    g_parts = ScreenParts{};
    // 足した行は残し、UIElement の参照だけ忘れる（次に Build したときに作り直す）
    for (ExtraRow& row : g_extraRows)
    {
        row.toggle = nullptr;
        row.state  = nullptr;
    }
}
