#include "ReceiveLogWindow.h"

#include <algorithm>
#include <memory>
#include <string>
#include <vector>
#include "GameMaster.h"
#include "SaveData.h"
#include "../system/CWindow.h"
#include "../system/IWindowContent.h"
#include "../system/WindowActions.h"
#include "../system/WindowManager.h"
#include "../system/WindowSizeConfig.h"
#include "../system/ui/UIButton.h"
#include "../system/ui/UICanvas.h"
#include "../system/ui/UIHoverGroup.h"
#include "../system/ui/UIOverrides.h"
#include "../system/ui/UIPanel.h"
#include "../system/ui/UIStyle.h"
#include "../system/ui/UIText.h"

namespace
{
    // ---- 大きさ（仮）。縦横比を保って、最小〜最大の間を大きさのバーで変える（25% で 400×110 くらい）----
    constexpr WindowSizeSpec kSize           = { 240, 66, 880, 242, true };
    constexpr float          kDefaultPercent = 25.0f;
    // 初めて開くときの位置：メインウィンドウの左下から、画面の切り替えボタン（左下）の上へずらす（100% のときの値）。
    constexpr int            kFirstOffsetY   = 48;

    // ---- 配置（kDesignW × kDesignH のときの値。ウィンドウの横幅に合わせて UI 全体を拡大・縮小する：GetUIZoom）----
    constexpr float kDesignW  = 400.0f;
    constexpr float kDesignH  = 110.0f;
    constexpr float kMargin   = 8.0f;     // 左と下の余白
    constexpr float kFontSize = 14.0f;
    constexpr float kLineH    = 18.0f;    // 1 行の高さ
    constexpr int   kMaxLines = 5;        // 出しておく行の数（超えたら古い件から出さない）
    constexpr float kShadow   = 1.0f;     // 影をずらす量
    constexpr float kButton   = UIStyle::kButtonSize;   // 右上のボタンの大きさ
    constexpr float kSpacing  = 8.0f;     // 右上のボタンどうしの間

    // ---- 時間 ----
    constexpr float kShowSeconds = 5.0f;  // はっきり出す時間 [s]
    constexpr float kFadeSeconds = 1.0f;  // うすく消える時間 [s]
    constexpr size_t kMaxEntries = 16;    // 覚えておく件数（出せない古い件は捨てる）

    const Color kTextColor   = Color(1.0f, 1.0f, 1.0f, 1.0f);    // 文字（白）
    const Color kShadowColor = Color(0.0f, 0.0f, 0.0f, 0.85f);   // 影（黒。どんな壁紙の上でも読めるように）
    const Color kHoverColor  = Color(0.03f, 0.04f, 0.09f, 0.35f); // カーソルを合わせたときの背景の板（うすい紺）

    // ---- 右上のボタンの画像（簡易設定 UI と同じもの）----
    constexpr const char* kPinIcon  = "assets/texture/WindowLock.png";
    constexpr const char* kLockIcon = "assets/texture/PosLock.png";

    /// u8"..." を std::string につなげられるようにする。
    const char* U8(const char8_t* text) { return reinterpret_cast<const char*>(text); }

    /// ログ 1 件。
    struct Entry
    {
        std::string text;          // 改行（\n）を含む
        int         lines = 1;     // 行の数
        float       age   = 0.0f;  // 足してからの時間 [s]
    };
    std::vector<Entry> g_entries;  // 古い順。ウィンドウとは別に持つ

    // 表示するか（本設定画面の「受け取りログ」。セーブデータに保存する）
    constexpr const char* kSaveKey = "receiveLog";
    bool                  g_shown  = true;

    /// 開く（もう開いていれば何もしない）。
    void OpenWindow()
    {
        // 前回開いたまま終了したときの「後回し」の印を消してから開く。
        WindowManager::RestorePendingWindow(ReceiveLogWindow::kName);
        WindowManager::Open(ReceiveLogWindow::kName, WindowManager::GetMainWindow());
    }

    /// 文字の横幅の見積もり（フォントの大きさ 1 あたり。英数字は半分くらい、日本語は 1 文字分）。
    float EstimateWidth(const std::string& text)
    {
        float width = 0.0f;
        for (size_t i = 0; i < text.size(); )
        {
            const unsigned char c = static_cast<unsigned char>(text[i]);
            if (c < 0x80)
            {
                width += 0.55f;
                i += 1;
            }
            else
            {
                width += 1.0f;
                i += (c >= 0xF0) ? 4 : (c >= 0xE0) ? 3 : 2;   // UTF-8 の 1 文字のバイト数
            }
        }
        return width;
    }

    /// 素材の表示名（マスターデータになければ id のまま）。
    std::string GetMaterialName(const std::string& materialId)
    {
        for (const MaterialDef& def : GameMaster::Get().materials)
        {
            if (def.id == materialId)
            {
                return def.name;
            }
        }
        return materialId;
    }

    /// 「星 1：コモン素材 2 ×2、コモンギア ×1」の形にする。ウィンドウの幅に入らないところで改行し、
    /// kMaxLines 行を超えるときは、最後の行を「ほか」で終える。
    Entry MakeEntry(const std::string& starName, const std::vector<ItemCount>& items)
    {
        std::vector<std::string> parts;
        for (const ItemCount& item : items)
        {
            parts.push_back(GetMaterialName(item.id) + U8(u8" ×") + std::to_string(item.count));
        }
        if (parts.empty())
        {
            parts.push_back(U8(u8"何も見つからなかった"));
        }

        const float maxWidth = (kDesignW - kMargin * 2.0f) / kFontSize;   // 1 行に入る幅（フォントの大きさ 1 あたり）
        const std::string indent = U8(u8"　");                             // 2 行目からの字下げ
        const std::string comma  = U8(u8"、");
        const std::string more   = U8(u8"ほか");                            // 入りきらないときの終わり

        Entry entry;
        std::string line = starName + U8(u8"：");
        for (size_t i = 0; i < parts.size(); ++i)
        {
            const bool        last  = (i + 1 >= parts.size());
            const std::string piece = parts[i] + (last ? std::string() : comma);
            // 最後の行では、後ろに続く素材があれば「ほか」の分も空けておく。
            const float reserve     = (entry.lines >= kMaxLines && !last) ? EstimateWidth(more) : 0.0f;
            const bool  lineHasItem = (i > 0) && (line != indent);
            if (lineHasItem && EstimateWidth(line + piece) + reserve > maxWidth)
            {
                if (entry.lines >= kMaxLines)
                {
                    line += more;   // これ以上は出さない
                    break;
                }
                entry.text += line + "\n";
                entry.lines += 1;
                line = indent;
            }
            line += piece;
        }
        entry.text += line;
        return entry;
    }

    //--------------------------------------------------------------------------
    // ログのウィンドウの中身（背景は描かず、文字と影だけ）
    //--------------------------------------------------------------------------
    class ReceiveLogContent : public IWindowContent
    {
    public:
        void OnAttach(CWindow& window) override
        {
            UICanvas* canvas = WindowManager::GetCanvas(&window);
            if (canvas == nullptr)
            {
                return;
            }

            // 1 件に影と文字の 2 つの UIText を使う（1 件は 1 行以上なので、出せるのは最大 kMaxLines 件）。
            // 右クリックの簡易設定 UI より奥に描かれるよう、一番奥に足す（影 → 文字の順に手前になるよう、文字を先に奥へ足す）。
            for (int i = 0; i < kMaxLines; ++i)
            {
                Slot slot;
                slot.text   = canvas->AddChildBehind<UIText>();
                slot.shadow = canvas->AddChildBehind<UIText>();
                SetupText(*slot.shadow, "ReceiveLogShadow" + std::to_string(i));
                SetupText(*slot.text,   "ReceiveLogText" + std::to_string(i));
                m_Slots.push_back(slot);
            }
            BuildHover(window, *canvas);
            Refresh();

            // 後から足した UIElement にも、開発者用の設定ファイルの調整（位置・色など）を入れる。
            UIOverrides::Attach(*canvas);
        }

        void OnDetach() override
        {
            // 出し入れの登録を外す（UIHoverGroup の実体は UICanvas が持っているので、参照を忘れるだけ）
            if (const CWindow* window = WindowManager::GetWindowById(m_WindowId))
            {
                WindowManager::SetHoverGroup(window, nullptr);
            }
            m_Slots.clear();
            m_Hover = nullptr;
            m_Pin   = nullptr;
            m_Lock  = nullptr;
        }

        void Update(uint64_t deltaTime) override
        {
            const float seconds = static_cast<float>(deltaTime) / 1000000.0f;
            for (Entry& entry : g_entries)
            {
                entry.age += seconds;
            }
            Refresh();
            SyncButtons();
        }
        void Draw(uint64_t /*deltaTime*/) override {}

        /// ウィンドウの横幅が kDesignW になるように、UI 全体を拡大・縮小する。
        float GetUIZoom(const CWindow& window) const override
        {
            const float scale = window.GetScale();
            return (std::max)(static_cast<float>(window.GetWidth()) / (kDesignW * scale), 0.1f);
        }

        const char* GetContentName() const override { return "ReceiveLog"; }

    private:
        struct Slot
        {
            UIText*     text   = nullptr;
            UIText*     shadow = nullptr;
            std::string shown;              // 今出している文字（同じなら SetText しない。文字の画像の作り直しを避ける）
        };

        /// カーソルを合わせたときだけ出すもの（うすい背景の板と、右上のピン・位置固定のボタン）を作る。
        ///   文字が出ていなくても、ウィンドウの範囲に入ったら出す（いつでもつかんで動かせ、右クリックの簡易設定も開ける）。
        ///   文字より奥に描かれるよう、文字を作った後に一番奥へ足す。
        void BuildHover(CWindow& window, UICanvas& canvas)
        {
            m_WindowId = WindowManager::GetId(&window);
            const WindowId id = m_WindowId;   // ボタンの処理は、番号からウィンドウを引き直す（閉じられた後に呼ばれても安全なように）

            m_Hover = canvas.AddChildBehind<UIHoverGroup>();
            m_Hover->SetName("ReceiveLogHover");
            m_Hover->SetFillParent(true);
            m_Hover->SetShowInWindow(true);

            UIPanel* back = m_Hover->AddChild<UIPanel>();
            back->SetName("ReceiveLogBack");
            back->SetFillParent(true);
            back->SetColor(kHoverColor);
            back->SetHitTestable(false);   // クリックは受け止めない（ドラッグ・右クリックはウィンドウへ通す）

            // ピン（左）
            m_Pin = m_Hover->AddChild<UIToggleButton>();
            m_Pin->SetName("ReceiveLogPin");
            m_Pin->SetAnchor(UIAnchor::TopRight);
            m_Pin->SetOffset(-(kMargin + kButton + kSpacing), kMargin);
            m_Pin->SetIcon(kPinIcon);
            m_Pin->SetOnChanged([id](bool on) { WindowActions::SetPinned(id, on); });

            // 位置固定（右端）
            m_Lock = m_Hover->AddChild<UIToggleButton>();
            m_Lock->SetName("ReceiveLogLock");
            m_Lock->SetAnchor(UIAnchor::TopRight);
            m_Lock->SetOffset(-kMargin, kMargin);
            m_Lock->SetIcon(kLockIcon);
            m_Lock->SetOnChanged([id](bool on) { WindowActions::SetPositionLocked(id, on); });

            WindowManager::SetHoverGroup(&window, m_Hover);   // カーソルの位置に合わせて出し入れする
        }

        /// ボタンの見た目を、ウィンドウの実際の状態に合わせる（右クリックの簡易設定 UI で変えられたときのため）。
        void SyncButtons()
        {
            const CWindow* window = WindowManager::GetWindowById(m_WindowId);
            if (window == nullptr || m_Pin == nullptr || m_Lock == nullptr)
            {
                return;
            }
            m_Pin->SetOn(window->IsPinned());
            m_Lock->SetOn(window->IsPositionLocked());
        }

        static void SetupText(UIText& text, const std::string& name)
        {
            text.SetName(name);
            text.SetAnchor(UIAnchor::BottomLeft);
            text.SetFontSize(kFontSize);
            text.SetAlign(UIText::Align::Left);
            text.SetVisible(false);
        }

        /// 消えた件を捨て、新しい件から下に並べる（毎フレーム）。
        void Refresh()
        {
            std::erase_if(g_entries, [](const Entry& e) { return e.age >= kShowSeconds + kFadeSeconds; });

            size_t used  = 0;   // 使ったスロットの数
            int    lines = 0;   // 下から積んだ行の数
            for (auto it = g_entries.rbegin(); it != g_entries.rend() && used < m_Slots.size(); ++it)
            {
                if (lines + it->lines > kMaxLines)
                {
                    break;   // 入らない件より古い件は出さない
                }
                const float h     = kLineH * static_cast<float>(it->lines);
                const float y     = -(kMargin + kLineH * static_cast<float>(lines));   // 下からの位置
                const float alpha = std::clamp((kShowSeconds + kFadeSeconds - it->age) / kFadeSeconds, 0.0f, 1.0f);
                Show(m_Slots[used], *it, y, h, alpha);
                lines += it->lines;
                ++used;
            }
            for (; used < m_Slots.size(); ++used)
            {
                m_Slots[used].text->SetVisible(false);
                m_Slots[used].shadow->SetVisible(false);
            }
        }

        static void Show(Slot& slot, const Entry& entry, float y, float h, float alpha)
        {
            if (slot.shown != entry.text)
            {
                slot.shown = entry.text;
                slot.text->SetText(entry.text);
                slot.shadow->SetText(entry.text);
            }
            const float w = kDesignW - kMargin * 2.0f;
            slot.text->SetSize(w, h);
            slot.text->SetOffset(kMargin, y);
            slot.shadow->SetSize(w, h);
            slot.shadow->SetOffset(kMargin + kShadow, y + kShadow);

            Color text   = kTextColor;
            Color shadow = kShadowColor;
            text.w   *= alpha;
            shadow.w *= alpha;
            slot.text->SetColor(text);
            slot.shadow->SetColor(shadow);
            slot.text->SetVisible(true);
            slot.shadow->SetVisible(true);
        }

        std::vector<Slot> m_Slots;
        UIHoverGroup*     m_Hover    = nullptr;
        UIToggleButton*   m_Pin      = nullptr;
        UIToggleButton*   m_Lock     = nullptr;
        WindowId          m_WindowId = kInvalidWindowId;
    };
}

void ReceiveLogWindow::Register()
{
    WindowSizeConfig::RegisterType(kName, kSize, kDefaultPercent);

    WindowDefinition definition;
    definition.title         = TEXT("受け取りログ");
    definition.typeName      = kName;
    definition.firstAnchor   = WindowAnchor::MainBottomLeft;
    definition.firstOffsetY  = kFirstOffsetY;
    definition.createContent = []() -> std::unique_ptr<IWindowContent> { return std::make_unique<ReceiveLogContent>(); };
    definition.restoreLater  = true;   // タイトル画面の間は開かず、ゲームの画面に入ってから開く（GameNavigation）
    WindowManager::RegisterDefinition(kName, std::move(definition));

    // 表示するか（オン・オフ）。セーブに値がなければ初めの値（オン）のまま。
    SaveData::RegisterSection(kSaveKey,
        [](nlohmann::json& section) { section["shown"] = g_shown; },
        [](const nlohmann::json& section)
        {
            if (section.contains("shown") && section["shown"].is_boolean())
            {
                g_shown = section["shown"].get<bool>();
            }
        });
}

void ReceiveLogWindow::OpenIfShown()
{
    if (g_shown)
    {
        OpenWindow();
    }
}

void ReceiveLogWindow::SetShown(bool shown)
{
    g_shown = shown;
    if (shown)
    {
        OpenWindow();
    }
    else
    {
        WindowManager::Close(kName);
    }
}

bool ReceiveLogWindow::IsShown()
{
    return WindowManager::IsOpen(kName);
}

void ReceiveLogWindow::AddReceived(const std::string& starName, const std::vector<ItemCount>& items)
{
    g_entries.push_back(MakeEntry(starName, items));
    if (g_entries.size() > kMaxEntries)
    {
        g_entries.erase(g_entries.begin());   // 古い件から捨てる
    }
}
