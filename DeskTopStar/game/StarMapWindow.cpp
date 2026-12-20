#include "StarMapWindow.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <string>
#include <vector>
#include "GameMaster.h"
#include "RocketFleet.h"
#include "ReceiveLogWindow.h"
#include "../system/CWindow.h"
#include "../system/IWindowContent.h"
#include "../system/WindowManager.h"
#include "../system/WindowSizeConfig.h"
#include "../system/ui/UIButton.h"
#include "../system/ui/UICanvas.h"
#include "../system/ui/UIImage.h"
#include "../system/ui/UIOverrides.h"
#include "../system/ui/UIPanel.h"
#include "../system/ui/UIRenderer.h"
#include "../system/ui/UIText.h"

namespace
{
    // ---- 大きさ（仮）。縦横比を保って、最小〜最大の間を大きさのバーで変える ----
    constexpr WindowSizeSpec kSize           = { 320, 320, 900, 900, true };
    constexpr float          kDefaultPercent = 50.0f;

    // ---- 配置（kDesignSize 四方のときの値。ウィンドウの大きさに合わせて UI 全体を拡大・縮小する：GetUIZoom）----
    constexpr float kDesignSize  = 400.0f;   // この大きさの正方形に収まるように並べる
    constexpr float kMapCenterY  = 14.0f;    // マップの中心を、ウィンドウの中心からどれだけ下げるか（上の見出しの分）
    constexpr float kMapRadius   = 160.0f;   // 一番外の円（距離 6）の半径
    constexpr int   kMaxDistance = 6;        // 円の数（距離 1〜6）
    constexpr float kPlanetSize  = 30.0f;    // 自分の星の大きさ
    constexpr float kStarSize    = 30.0f;    // 星の大きさ（クリックできる範囲）
    constexpr float kSelectSize  = 28.0f;    // 選んだ星の印の大きさ（ゲージの内側に収まる大きさ）
    constexpr float kStartAngle  = -90.0f;   // 1 番目の星を置く角度 [deg]（-90 で真上）
    constexpr float kAngleStep   = 60.0f;    // 星ごとにずらす角度 [deg]
    constexpr float kTipW        = 210.0f;   // 吹き出しの大きさ
    constexpr float kTipH        = 128.0f;
    constexpr float kTipTextH    = 94.0f;    // 吹き出しの文字の高さ（下にボタンを置く）
    constexpr float kTipButtonW  = 96.0f;    // 吹き出しの「派遣する」「受け取る」ボタン
    constexpr float kTipButtonH  = 24.0f;
    constexpr float kTipButtonFont = 12.0f;
    constexpr float kTipGap      = 6.0f;     // 星と吹き出しの間
    constexpr float kTipMargin   = 4.0f;     // 吹き出しとウィンドウの縁の間
    constexpr float kTipFont     = 13.0f;

    // ---- 見た目 ----
    const Color     kBackColor   = Color(0.03f, 0.04f, 0.09f, 0.90f);   // 背景の板（濃い紺。少し透ける）
    const Color     kRingColor   = Color(1.0f, 1.0f, 1.0f, 0.14f);      // 距離の円
    const Color     kTipColor    = Color(0.05f, 0.07f, 0.14f, 0.92f);   // 吹き出しの板
    const Color     kLockedText  = Color(1.0f, 1.0f, 1.0f, 0.75f);      // 行けない星の「？」
    constexpr float kLockedDim   = 0.28f;    // 行けない星の暗さ（色に掛ける）
    constexpr float kHoverBright = 1.25f;    // カーソルが乗っている星の明るさ（色に掛ける）
    constexpr float kTitleOffset = 8.0f;
    constexpr float kTitleW      = 240.0f;
    constexpr float kTitleH      = 32.0f;
    constexpr float kTitleFont   = 20.0f;
    constexpr float kHeaderY     = 38.0f;    // ロケットの数の表示（見出しの下）
    constexpr float kHeaderW     = 240.0f;
    constexpr float kHeaderH     = 18.0f;
    constexpr float kHeaderFont  = 12.0f;

    // ---- ゲージ：星のまわりに点を丸く並べ、進んだ分だけ明るくする。その上をロケットが回る ----
    constexpr int   kGaugeDots   = 24;       // 1 周の点の数
    constexpr float kGaugeRadius = 16.0f;    // 1 機目のゲージの半径（星の中心から）
    constexpr float kGaugeStep   = 4.0f;     // 同じ星に 2 機以上いるとき、外へずらす幅
    constexpr float kDotSize     = 2.5f;
    constexpr float kDotDim      = 0.22f;    // まだ進んでいない点の透明度
    constexpr float kRocketSize  = 16.0f;
    constexpr float kBlinkSpeed  = 4.0f;     // 帰還待ちのロケットの点滅の速さ

    constexpr const char* kStarTexture   = "assets/texture/starmap/star.png";
    constexpr const char* kPlanetTexture = "assets/texture/starmap/planet.png";
    constexpr const char* kRingTexture   = "assets/texture/starmap/ring.png";
    constexpr const char* kSelectTexture = "assets/texture/starmap/select.png";
    constexpr const char* kDotTexture    = "assets/texture/starmap/dot.png";
    constexpr const char* kRocketTexture = "assets/texture/starmap/rocket.png";   // 機首が真上の画像（進む向きに合わせて回す）
    constexpr float       kPi            = 3.14159265358979f;

    /// Tier ごとの星の色（コモン＝灰・アンコモン＝緑・レア＝青・スーパーレア＝紫・レジェンド＝橙・イモータル＝赤）。
    const std::array<Color, kMaterialTierCount> kTierColors = {
        Color(0.75f, 0.75f, 0.78f, 1.0f),
        Color(0.45f, 0.85f, 0.45f, 1.0f),
        Color(0.40f, 0.65f, 1.00f, 1.0f),
        Color(0.75f, 0.45f, 1.00f, 1.0f),
        Color(1.00f, 0.65f, 0.25f, 1.0f),
        Color(1.00f, 0.30f, 0.30f, 1.0f),
    };

    /// 今のロケットの強化段階（ロケットの強化はステーションの強化で作るので、今は 0）。
    int GetRocketLevel()
    {
        return RocketFleet::Get().GetLevel();
    }

    /// 星のまわりのゲージ 1 つ（その星へ行っているロケット 1 機ぶん）。
    struct Gauge
    {
        float progress = 0.0f;    // 進んだ割合（0〜1）
        bool  arrived  = false;   // 帰還待ち
    };

    /// 星で一番高く出る Tier（出やすさが 0 より大きい Tier のうち、一番高いもの）。
    MaterialTier HighestTier(const StarDef& star)
    {
        for (int t = kMaterialTierCount - 1; t > 0; --t)
        {
            if (star.tierWeights[t] > 0.0f)
            {
                return static_cast<MaterialTier>(t);
            }
        }
        return MaterialTier::Common;
    }

    Color Scale(const Color& c, float k)
    {
        return Color((std::min)(c.R() * k, 1.0f), (std::min)(c.G() * k, 1.0f), (std::min)(c.B() * k, 1.0f), c.A());
    }

    /// 星のボタン（板は描かず、星の画像を描く。選んでいるときは印の輪も描く）。
    class StarButton : public UIButton
    {
    public:
        void Setup(const Color& color, bool locked)
        {
            m_Color  = color;
            m_Locked = locked;
            if (locked)
            {
                SetText(u8"？");   // 行けない星は「？」で隠す
                GetLabel()->SetTextEditable(false);
                GetLabel()->SetFontSize(kStarSize * 0.5f);
                GetLabel()->SetAlign(UIText::Align::Center);
            }
        }
        void SetSelected(bool selected) { m_Selected = selected; }
        /// この星へ行っているロケットのゲージ（毎フレーム StarMapContent が入れる）と、点滅に使う時間 [s]。
        void SetGauges(std::vector<Gauge> gauges, float time)
        {
            m_Gauges = std::move(gauges);
            m_Time   = time;
        }

        const char* GetTypeName() const override { return "StarButton"; }

    protected:
        void OnDraw() override
        {
            const UIRect& rect = GetRect();
            if (m_Selected)
            {
                const float  size = kSelectSize;
                const UIRect ring{ rect.CenterX() - size * 0.5f, rect.CenterY() - size * 0.5f, size, size };
                UIRenderer::DrawImage(UIRenderer::GetTexture(kSelectTexture), ring, Color(1.0f, 1.0f, 1.0f, 0.85f));
            }

            Color color = m_Locked ? Scale(m_Color, kLockedDim) : m_Color;
            if (IsHovered())
            {
                color = Scale(color, kHoverBright);
            }
            UIRenderer::DrawImage(UIRenderer::GetTexture(kStarTexture), rect, color);

            if (UIText* label = GetLabel())
            {
                label->SetColor(kLockedText);
            }

            for (size_t g = 0; g < m_Gauges.size(); ++g)
            {
                DrawGauge(rect.CenterX(), rect.CenterY(), kGaugeRadius + kGaugeStep * static_cast<float>(g), m_Gauges[g]);
            }
        }

    private:
        /// ゲージを 1 つ描く：点を丸く並べ（真上から時計回りに、進んだ分だけ明るく）、その上の今の位置にロケットを描く。
        void DrawGauge(float cx, float cy, float radius, const Gauge& gauge) const
        {
            CTexture* dot = UIRenderer::GetTexture(kDotTexture);
            for (int i = 0; i < kGaugeDots; ++i)
            {
                const float t     = (static_cast<float>(i) + 0.5f) / static_cast<float>(kGaugeDots);   // この点の位置（0〜1）
                const float angle = -kPi * 0.5f + 2.0f * kPi * t;                                       // 真上から時計回り
                const bool  lit   = gauge.arrived || t <= gauge.progress;
                const Color color = lit ? m_Color : Color(m_Color.R(), m_Color.G(), m_Color.B(), kDotDim);
                UIRenderer::DrawImage(dot, UIRect{ cx + std::cos(angle) * radius - kDotSize * 0.5f,
                                                   cy + std::sin(angle) * radius - kDotSize * 0.5f, kDotSize, kDotSize }, color);
            }

            // ロケット：進んだ割合で 1 周する（帰還待ちは真上で止まって点滅する）。
            //   機首（画像の上）を進む向き（円の接線・時計回り）に向けるため、位置の角度 + 180 度だけ回す。
            const float angle = -kPi * 0.5f + 2.0f * kPi * (gauge.arrived ? 0.0f : gauge.progress);
            const float alpha = gauge.arrived ? 0.55f + 0.45f * std::sin(m_Time * kBlinkSpeed) : 1.0f;
            UIRenderer::DrawImageRotated(UIRenderer::GetTexture(kRocketTexture),
                                         cx + std::cos(angle) * radius, cy + std::sin(angle) * radius,
                                         kRocketSize, kRocketSize, angle + kPi, Color(1.0f, 1.0f, 1.0f, alpha));
        }

        std::vector<Gauge> m_Gauges;
        float m_Time     = 0.0f;
        Color m_Color    = Color(1.0f, 1.0f, 1.0f, 1.0f);
        bool  m_Locked   = false;
        bool  m_Selected = false;
    };

    /// 秒を「分:秒」の文字にする。
    std::string FormatTime(float seconds)
    {
        const int total = static_cast<int>(std::ceil((std::max)(seconds, 0.0f)));
        const int sec   = total % 60;
        return std::to_string(total / 60) + ":" + (sec < 10 ? "0" : "") + std::to_string(sec);
    }

    /// その星へ行っているロケットの状況（吹き出しの最後の行。いなければ空）。
    std::string MakeRocketStatus(const std::string& starId)
    {
        int   traveling = 0;
        int   arrived   = 0;
        float soonest   = 0.0f;
        for (const Rocket& rocket : RocketFleet::Get().GetRockets())
        {
            if (rocket.starId != starId)
            {
                continue;
            }
            if (rocket.state == RocketState::Arrived)
            {
                ++arrived;
            }
            else if (rocket.state == RocketState::Traveling)
            {
                soonest = (traveling == 0) ? rocket.remainingSeconds : (std::min)(soonest, rocket.remainingSeconds);
                ++traveling;
            }
        }
        if (arrived > 0)
        {
            return std::string(reinterpret_cast<const char*>(u8"受け取れます（")) + std::to_string(arrived) +
                   reinterpret_cast<const char*>(u8" 機）");
        }
        if (traveling > 0)
        {
            return std::string(reinterpret_cast<const char*>(u8"派遣中 ")) + std::to_string(traveling) +
                   reinterpret_cast<const char*>(u8" 機　残り ") + FormatTime(soonest);
        }
        return {};
    }

    /// 吹き出しに出す文字（UTF-8）。
    std::string MakeTipText(const StarDef& star, bool locked)
    {
        if (locked)
        {
            return std::string(reinterpret_cast<const char*>(u8"？？？\nロケットの強化 段階 ")) +
                   std::to_string(star.requiredRocketLevel) + reinterpret_cast<const char*>(u8" で行ける");
        }

        // 出る Tier の名前を、出やすさが 0 より大きいものだけ並べる。
        std::string tiers;
        for (int t = 0; t < kMaterialTierCount; ++t)
        {
            if (star.tierWeights[t] > 0.0f)
            {
                if (!tiers.empty())
                {
                    tiers += reinterpret_cast<const char*>(u8"・");
                }
                tiers += GameMaster::GetTierName(static_cast<MaterialTier>(t));
            }
        }
        const auto range = [](int lo, int hi) { return std::to_string(lo) + reinterpret_cast<const char*>(u8"〜") + std::to_string(hi); };
        const int  minutes = static_cast<int>(std::lround(star.dispatchMinutes));

        std::string text = star.name + "\n" +
               reinterpret_cast<const char*>(u8"出る素材：") + tiers + "\n" +
               reinterpret_cast<const char*>(u8"派遣：") + std::to_string(minutes) + reinterpret_cast<const char*>(u8" 分") + "\n" +
               reinterpret_cast<const char*>(u8"素材 ") + range(star.materialMin, star.materialMax) +
               reinterpret_cast<const char*>(u8" 個　ギア ") + range(star.gearMin, star.gearMax) + reinterpret_cast<const char*>(u8" 個");
        const std::string status = MakeRocketStatus(star.id);
        if (!status.empty())
        {
            text += "\n" + status;
        }
        return text;
    }

    /**
     * @brief 星系マップの IWindowContent です。
     * @details 描くものは UIElement だけなので、Draw では何もしない。
     *          UIElement はウィンドウの UICanvas が持っていて、ウィンドウを閉じると UICanvas ごと破棄される。
     *          配置は kDesignSize 四方のときの値で決め、ウィンドウの大きさに合わせて UI 全体を拡大・縮小する（GetUIZoom）。
     */
    class StarMapContent : public IWindowContent
    {
    public:
        void OnAttach(CWindow& window) override
        {
            UICanvas* canvas = WindowManager::GetCanvas(&window);
            if (canvas == nullptr)
            {
                return;
            }

            // 背景の板。右クリックの簡易設定 UI はウィンドウを作ったときに先に作られているので、
            // それより奥に描かれるよう、一番奥に足す。クリックは受け止めない（ドラッグ・右クリックはウィンドウへ通す）。
            m_Panel = canvas->AddChildBehind<UIPanel>();
            m_Panel->SetName("StarMapPanel");
            m_Panel->SetFillParent(true);
            m_Panel->SetColor(kBackColor);
            m_Panel->SetHitTestable(false);

            UIText* title = m_Panel->AddChild<UIText>();
            title->SetName("StarMapTitle");
            title->SetAnchor(UIAnchor::TopCenter);
            title->SetOffset(0.0f, kTitleOffset);
            title->SetSize(kTitleW, kTitleH);
            title->SetFontSize(kTitleFont);
            title->SetAlign(UIText::Align::Center);
            title->SetText(u8"星系マップ");

            m_Header = m_Panel->AddChild<UIText>();
            m_Header->SetName("StarMapRockets");
            m_Header->SetAnchor(UIAnchor::TopCenter);
            m_Header->SetOffset(0.0f, kHeaderY);
            m_Header->SetSize(kHeaderW, kHeaderH);
            m_Header->SetFontSize(kHeaderFont);
            m_Header->SetAlign(UIText::Align::Center);

            BuildMap();
            Refresh();

            // 後から足した UIElement にも、開発者用の設定ファイルの調整（位置・色など）を入れる。
            UIOverrides::Attach(*canvas);
        }

        void OnDetach() override
        {
            // 実体は UICanvas が持っているので、参照を忘れるだけ
            m_Panel = nullptr;
            m_Tip   = nullptr;
            m_TipText = nullptr;
            m_TipButton = nullptr;
            m_Header  = nullptr;
            m_Stars.clear();
        }

        void Update(uint64_t deltaTime) override
        {
            m_Time += static_cast<float>(deltaTime) / 1000000.0f;
            Refresh();
        }
        void Draw(uint64_t /*deltaTime*/) override {}

        /// ウィンドウの短い辺が kDesignSize になるように、UI 全体を拡大・縮小する。
        float GetUIZoom(const CWindow& window) const override
        {
            const float scale = window.GetScale();
            const float side  = static_cast<float>((std::min)(window.GetWidth(), window.GetHeight()));
            return (std::max)(side / (kDesignSize * scale), 0.1f);
        }

        const char* GetContentName() const override { return "StarMap"; }

    private:
        /// マップの中心からの位置（UIAnchor::Center からのずらし量）。
        struct MapPoint { float x; float y; };

        /// 距離の円・自分の星・星・吹き出しを作る。
        void BuildMap()
        {
            // ---- 距離の円（距離 1〜6）----
            for (int d = 1; d <= kMaxDistance; ++d)
            {
                const float size = kMapRadius * 2.0f * static_cast<float>(d) / static_cast<float>(kMaxDistance);
                UIImage* ring = m_Panel->AddChild<UIImage>();
                ring->SetName("StarMapRing" + std::to_string(d));
                ring->SetAnchor(UIAnchor::Center);
                ring->SetOffset(0.0f, kMapCenterY);
                ring->SetSize(size, size);
                ring->SetTexture(kRingTexture);
                ring->SetColor(kRingColor);
                ring->SetHitTestable(false);
            }

            // ---- 自分の星（真ん中）----
            UIImage* planet = m_Panel->AddChild<UIImage>();
            planet->SetName("StarMapPlanet");
            planet->SetAnchor(UIAnchor::Center);
            planet->SetOffset(0.0f, kMapCenterY);
            planet->SetSize(kPlanetSize, kPlanetSize);
            planet->SetTexture(kPlanetTexture);
            planet->SetHitTestable(false);

            // ---- 星：距離の円の上に、kAngleStep ずつ角度をずらして置く ----
            const std::vector<StarDef>& stars = GameMaster::Get().stars;
            const int                   level = GetRocketLevel();
            for (size_t i = 0; i < stars.size(); ++i)
            {
                const StarDef& def    = stars[i];
                const bool     locked = def.requiredRocketLevel > level;
                const MapPoint p      = StarPoint(i, def.distance);

                StarButton* star = m_Panel->AddChild<StarButton>();
                star->SetName("StarMapStar." + def.id);
                star->SetAnchor(UIAnchor::Center);
                star->SetOffset(p.x, p.y);
                star->SetSize(kStarSize, kStarSize);
                star->Setup(kTierColors[static_cast<int>(HighestTier(def))], locked);
                star->SetOnClick([this, i]() { Select(static_cast<int>(i)); });
                m_Stars.push_back(star);
            }

            // ---- 吹き出し（選んだ星の情報）。クリックは受け止めない ----
            m_Tip = m_Panel->AddChild<UIPanel>();
            m_Tip->SetName("StarMapTip");
            m_Tip->SetAnchor(UIAnchor::Center);
            m_Tip->SetSize(kTipW, kTipH);
            m_Tip->SetColor(kTipColor);
            m_Tip->SetHitTestable(false);
            m_Tip->SetVisible(false);

            m_TipText = m_Tip->AddChild<UIText>();
            m_TipText->SetName("StarMapTipText");
            m_TipText->SetAnchor(UIAnchor::TopLeft);
            m_TipText->SetOffset(0.0f, 0.0f);
            m_TipText->SetSize(kTipW, kTipTextH);
            m_TipText->SetFontSize(kTipFont);
            m_TipText->SetAlign(UIText::Align::Left);
            m_TipText->SetContentInsets(10.0f, 10.0f);

            // 「派遣する」「受け取る」（選んでいる星とロケットの状況で、文字と押せるかを変える）。
            m_TipButton = m_Tip->AddChild<UIButton>();
            m_TipButton->SetName("StarMapTipButton");
            m_TipButton->SetAnchor(UIAnchor::BottomRight);
            m_TipButton->SetOffset(-8.0f, -6.0f);
            m_TipButton->SetSize(kTipButtonW, kTipButtonH);
            m_TipButton->SetText(u8"派遣する");
            m_TipButton->GetLabel()->SetFontSize(kTipButtonFont);
            m_TipButton->GetLabel()->SetTextEditable(false);   // 文字はコードで切り替える
            m_TipButton->SetOnClick([this]() { OnTipButton(); });
        }

        /// 吹き出しのボタンを押したとき：受け取れるなら受け取り、そうでなければ派遣する。
        void OnTipButton()
        {
            const std::vector<StarDef>& stars = GameMaster::Get().stars;
            if (m_Selected < 0 || m_Selected >= static_cast<int>(stars.size()))
            {
                return;
            }
            RocketFleet&       fleet  = RocketFleet::Get();
            const std::string& starId = stars[m_Selected].id;
            std::vector<ItemCount> items;
            if (fleet.Collect(starId, &items))
            {
                ReceiveLogWindow::AddReceived(stars[m_Selected].name, items);   // 受け取った素材を数秒出す
            }
            else
            {
                fleet.Dispatch(starId);
            }
            Refresh();
        }

        /// ロケットの状況に合わせて、星のゲージ・ロケットの数・吹き出しを更新する（毎フレーム）。
        void Refresh()
        {
            const std::vector<StarDef>& stars  = GameMaster::Get().stars;
            const RocketFleet&          fleet  = RocketFleet::Get();
            for (size_t i = 0; i < m_Stars.size() && i < stars.size(); ++i)
            {
                std::vector<Gauge> gauges;
                for (const Rocket& rocket : fleet.GetRockets())
                {
                    if (rocket.state != RocketState::Idle && rocket.starId == stars[i].id)
                    {
                        gauges.push_back({ rocket.GetProgress(), rocket.state == RocketState::Arrived });
                    }
                }
                m_Stars[i]->SetGauges(std::move(gauges), m_Time);
            }

            if (m_Header != nullptr)
            {
                const int total = static_cast<int>(fleet.GetRockets().size());
                m_Header->SetText(std::string(reinterpret_cast<const char*>(u8"ロケット 待機 ")) + std::to_string(fleet.CountIdle()) +
                                  reinterpret_cast<const char*>(u8"／全 ") + std::to_string(total));
            }
            UpdateTip();
        }

        /// i 番目の星の位置（距離 distance の円の上）。
        static MapPoint StarPoint(size_t index, int distance)
        {
            const float radius = kMapRadius * static_cast<float>(std::clamp(distance, 1, kMaxDistance)) / static_cast<float>(kMaxDistance);
            const float angle  = (kStartAngle + kAngleStep * static_cast<float>(index)) * 3.14159265358979f / 180.0f;
            return { std::cos(angle) * radius, kMapCenterY + std::sin(angle) * radius };
        }

        /// 星を選ぶ（選んでいる星をもう一度押すと、選ぶのをやめる）。
        void Select(int index)
        {
            m_Selected = (m_Selected == index) ? -1 : index;
            for (size_t i = 0; i < m_Stars.size(); ++i)
            {
                m_Stars[i]->SetSelected(static_cast<int>(i) == m_Selected);
            }
            UpdateTip();
        }

        /// 吹き出しの文字と位置を、選んでいる星に合わせる。
        void UpdateTip()
        {
            const std::vector<StarDef>& stars = GameMaster::Get().stars;
            if (m_Tip == nullptr || m_Selected < 0 || m_Selected >= static_cast<int>(stars.size()))
            {
                if (m_Tip != nullptr)
                {
                    m_Tip->SetVisible(false);
                }
                return;
            }
            const StarDef& def    = stars[m_Selected];
            const bool     locked = def.requiredRocketLevel > GetRocketLevel();
            m_TipText->SetText(MakeTipText(def, locked));

            // ボタン：行けない星では出さない。帰還待ちがいれば「受け取る」、いなければ「派遣する」（待機中がなければ押せない）。
            const RocketFleet& fleet      = RocketFleet::Get();
            const bool         canCollect = std::any_of(fleet.GetRockets().begin(), fleet.GetRockets().end(),
                [&def](const Rocket& r) { return r.state == RocketState::Arrived && r.starId == def.id; });
            m_TipButton->SetVisible(!locked);
            m_TipButton->SetText(canCollect ? u8"受け取る" : u8"派遣する");
            m_TipButton->SetEnabled(canCollect || fleet.CountIdle() > 0);

            // 左右で吹き出しが入る側（右を優先）に出す。どちらにも入らないときは、星の上か下に出す
            //   （星がマップの下半分にあれば上、上半分にあれば下）。最後に、縦横ともウィンドウの中に収める。
            const MapPoint p      = StarPoint(static_cast<size_t>(m_Selected), def.distance);
            const float    half   = kDesignSize * 0.5f - kTipMargin;   // ウィンドウの中心から、吹き出しを置ける端まで
            const float    starR  = kStarSize * 0.5f + kTipGap;        // 星の中心から、吹き出しの縁まで
            const float    rightX = p.x + starR + kTipW * 0.5f;        // 右に出したときの吹き出しの中心
            const float    leftX  = p.x - starR - kTipW * 0.5f;        // 左に出したときの吹き出しの中心
            float x = p.x;
            float y = p.y;
            if (rightX + kTipW * 0.5f <= half)
            {
                x = rightX;
            }
            else if (leftX - kTipW * 0.5f >= -half)
            {
                x = leftX;
            }
            else
            {
                const float vertical = starR + kTipH * 0.5f;
                y = (p.y > 0.0f) ? p.y - vertical : p.y + vertical;
            }
            x = std::clamp(x, -half + kTipW * 0.5f, half - kTipW * 0.5f);
            y = std::clamp(y, -half + kTipH * 0.5f, half - kTipH * 0.5f);
            m_Tip->SetOffset(x, y);
            m_Tip->SetVisible(true);
        }

        UIPanel*                 m_Panel   = nullptr;
        UIPanel*                 m_Tip     = nullptr;
        UIText*                  m_TipText = nullptr;
        UIButton*                m_TipButton = nullptr;
        UIText*                  m_Header  = nullptr;
        float                    m_Time    = 0.0f;     // 開いてからの時間 [s]（帰還待ちの点滅に使う）
        std::vector<StarButton*> m_Stars;
        int                      m_Selected = -1;   // 選んでいる星（-1 で選んでいない）
    };
}

void StarMapWindow::Register()
{
    WindowSizeConfig::RegisterType(kName, kSize, kDefaultPercent);

    WindowDefinition definition;
    definition.title         = TEXT("星系マップ");
    definition.typeName      = kName;
    definition.firstAnchor   = WindowAnchor::Center;
    definition.createContent = []() -> std::unique_ptr<IWindowContent> { return std::make_unique<StarMapContent>(); };
    definition.restoreLater  = true;   // タイトル画面の間は開かず、ステーションの画面に入ってから開き直す（GameNavigation）
    WindowManager::RegisterDefinition(kName, std::move(definition));
}
