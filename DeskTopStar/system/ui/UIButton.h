#pragma once
//==============================================================================
// UIButton.h
//
//  ボタン（角丸の板＋アイコン＋文字）と、押すたびにオン・オフが切り替わるボタン。
//  板の色は「通常・カーソルが乗っている・押している・無効」で変わる。
//  文字は SetText で付ける（子の UIText を作る。名前は「ボタンの名前.Text」になり、UI Editor で書き換えて保存できる）。
//  アイコンと文字の両方があるときは、アイコンを左端に、文字を残りの幅に置く（片方だけなら中央）。
//==============================================================================

#include <functional>
#include <string>
#include <string_view>
#include "UIElement.h"
#include "UIStyle.h"

class UIText;

class UIButton : public UIElement
{
public:
    UIButton();

    /// アイコンの画像（UIRenderer で読み込む。空ならアイコンなし）
    void SetIcon(const std::string& path);
    /// アイコンの色（画像の色に掛ける。白なら画像の色のまま）
    void SetIconColor(const Color& color) { m_IconColor = color; }
    /// ボタンの縁からアイコンまでの余白
    void SetIconPadding(float padding) { m_IconPadding = padding; }

    /// 板の色（通常・カーソルが乗っている・押している・無効）
    void SetPlateColors(const Color& normal, const Color& hover, const Color& pressed, const Color& disabled);
    /// 板の角の丸み（ピクセル）
    void SetCorner(float corner) { m_Corner = corner; }

    /// 押して、ボタンの上で離したときの処理
    void SetOnClick(std::function<void()> handler) { m_OnClick = std::move(handler); }

    /// ボタンの上に表示する文字（UTF-8）。初めて呼んだときに、文字の UIElement（UIText）を子として作る
    void SetText(const std::string& textUtf8);
    /// u8"..." で書いた文字（Shift-JIS のファイルから日本語を渡すときはこちらを使う）
    void SetText(std::u8string_view textUtf8);
    /// 文字の UIElement（SetText を呼んでいなければ nullptr）。文字の大きさなどを変えるときに使う
    UIText* GetLabel() const { return m_Label; }

    /// 調整色（板・アイコンの色に掛ける。白なら元の色のまま）
    void SetPlateTint(const Color& tint) { m_PlateTint = tint; }
    void SetIconTint(const Color& tint)  { m_IconTint = tint; }

    const char* GetTypeName() const override { return "UIButton"; }
    void GetColorSlots(std::vector<UIColorSlot>& out) override
    {
        out.push_back({ "Plate", &m_PlateTint });
        out.push_back({ "Icon",  &m_IconTint });
    }

protected:
    void OnDraw() override;
    void OnMouseUp(float x, float y, bool inside) override;
    /// 文字の UIElement に名前（「ボタンの名前.Text」）を付ける（UIOverrides::Attach が値を入れる前に呼ばれる）
    void OnCaptureDefaults() override;

    /// クリックされたときの処理（切り替えボタンが上書きする）
    virtual void OnClicked();
    /// 今の状態での板の色
    virtual Color GetPlateColor() const;

    Color m_ColorNormal   = UIStyle::kButtonNormal;
    Color m_ColorHover    = UIStyle::kButtonHover;
    Color m_ColorPressed  = UIStyle::kButtonPressed;
    Color m_ColorDisabled = UIStyle::kButtonDisabled;

private:
    /// 文字の UIElement を作る（作ってあれば何もしない）
    UIText* EnsureLabel();

    std::string           m_IconPath;
    UIText*               m_Label       = nullptr;   ///< 文字の UIElement（子として持つ。破棄は子の一覧が行う）
    Color                 m_IconColor   = UIStyle::kIconColor;
    float                 m_IconPadding = UIStyle::kButtonPadding;
    float                 m_Corner      = UIStyle::kButtonCorner;
    std::function<void()> m_OnClick;
    Color                 m_PlateTint   = UIStyle::kTintDefault;
    Color                 m_IconTint    = UIStyle::kTintDefault;
};

/**
 * @brief 押すたびにオン・オフが切り替わるボタンです。
 * @details オンの間は板の色が UIStyle::kToggleOn になる。
 *          外から状態が変わる場合（ImGui のパネルで変えたなど）は、SetOn で合わせる。
 */
class UIToggleButton : public UIButton
{
public:
    /// 状態を設定する。notify が true なら、切り替えたときの処理も呼ぶ
    void SetOn(bool on, bool notify = false);
    bool IsOn() const { return m_On; }

    /// オンのときの板の色
    void SetOnColor(const Color& color) { m_ColorOn = color; }

    /// クリックで切り替わったときの処理（引数は切り替え後の状態）
    void SetOnChanged(std::function<void(bool)> handler) { m_OnChanged = std::move(handler); }

    const char* GetTypeName() const override { return "UIToggleButton"; }

protected:
    void  OnClicked() override;
    Color GetPlateColor() const override;

private:
    bool                      m_On      = false;
    Color                     m_ColorOn = UIStyle::kToggleOn;
    std::function<void(bool)> m_OnChanged;
};
