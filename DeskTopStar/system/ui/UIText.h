#pragma once
//==============================================================================
// UIText.h
//
//  文字を表示する UIElement（表示だけ。入力はできない）。
//  ・文字は DirectWrite と Direct2D で画像に描いておき、文字・大きさ・揃え方が変わったときだけ描き直す
//    （毎フレームの描画は、ほかの UIElement と同じく UIRenderer で画像を 1 枚描くだけ）
//  ・文字は白で描き、表示するときに色（元の色 × 調整色）を掛ける
//  ・フォントは Windows のフォント（Yu Gothic UI）
//  ・初期設定ではクリックを受け止めない（親の UIElement、なければ UI の外へ渡る）
//
//  UI Editor（Debug）での調整と、開発者用の設定ファイルへの保存
//  ・文字の大きさ・揃え方：どの UIText でも調整・保存できる
//  ・文字：SetTextEditable(true) にした UIElement だけ書き換え・保存できる
//    （数値の表示など、実行中にプログラムが文字を決める UIElement は false のままにする）
//
//  使い方
//    auto* label = canvas.AddChild<UIText>();
//    label->SetName("SettingsTitle");
//    label->SetSize(200.0f, 24.0f);
//    label->SetText(u8"設定");          // Shift-JIS のファイルから日本語を渡すときは u8"..." で書く
//    label->SetTextEditable(true);
//==============================================================================

#include <string>
#include <string_view>
#include <d3d11.h>
#include <wrl/client.h>
#include "UIElement.h"
#include "UIStyle.h"

class UIText : public UIElement
{
public:
    /// 横の揃え方（UIElement の四角形の中で。複数行のときは行どうしの揃え方にもなる）
    enum class Align { Left, Center, Right };

    UIText()
    {
        SetHitTestable(false);
    }

    // ---- 文字 --------------------------------------------------------------------
    /// 表示する文字（UTF-8）。改行（\n）で複数行にできる
    void SetText(const std::string& textUtf8);
    /// u8"..." で書いた文字（Shift-JIS のファイルから日本語を渡すときはこちらを使う）
    void SetText(std::u8string_view textUtf8);
    const std::string& GetText() const { return m_Text; }

    /// 文字の大きさ（ピクセル）
    void  SetFontSize(float size);
    float GetFontSize() const { return m_FontSize; }

    /// 横の揃え方（縦は UIElement の四角形の中央）
    void  SetAlign(Align align);
    Align GetAlign() const { return m_Align; }

    /// UIElement の四角形の左右に空ける余白（揃え方はこの内側で計算する。ボタンのアイコンを避けるのに使う）
    void SetContentInsets(float left, float right) { m_InsetLeft = left; m_InsetRight = right; }

    /// 文字の色（調整色を掛ける前の色）
    void SetColor(const Color& color) { m_Color = color; }

    // ---- 調整（Debug の UI Editor と開発者用の設定ファイル）-------------------------------
    /// UI Editor で文字を書き換えて保存してよいか（実行中にプログラムが文字を決める UIElement は false のまま）
    void SetTextEditable(bool editable) { m_TextEditable = editable; }
    bool IsTextEditable() const { return m_TextEditable; }

    /// コードで決めた文字・大きさ・揃え方（CaptureDefaults で覚える）
    const std::string& GetDefaultText() const { return m_DefaultText; }
    float GetDefaultFontSize() const { return m_DefaultFontSize; }
    Align GetDefaultAlign() const { return m_DefaultAlign; }
    /// コードで決めた文字・大きさ・揃え方に戻す（文字は書き換えを許可した UIElement だけ）
    void ResetTextToDefault();

    /// 揃え方の名前（"Left" など。設定ファイルと UI Editor で使う）
    static const char* AlignToString(Align align);
    /// 名前から揃え方を求める。知らない名前なら false
    static bool AlignFromString(const std::string& text, Align& align);
    /// 揃え方の名前の一覧（Align の順。3 個）
    static const char* const* GetAlignNames();

    const char* GetTypeName() const override { return "UIText"; }
    void GetColorSlots(std::vector<UIColorSlot>& out) override
    {
        out.push_back({ "Text", &m_Tint });
    }

protected:
    void OnDraw() override;
    void OnCaptureDefaults() override;

private:
    /// 文字・大きさ・揃え方・表示の拡大率が変わっていたら、画像を作り直す
    void RebuildIfDirty();

    std::string m_Text;
    float       m_FontSize = 16.0f;
    Align       m_Align    = Align::Left;
    Color       m_Color    = Color(1.0f, 1.0f, 1.0f, 1.0f);
    Color       m_Tint     = UIStyle::kTintDefault;
    bool        m_Dirty    = true;

    bool        m_TextEditable    = false;
    std::string m_DefaultText;
    float       m_DefaultFontSize = 16.0f;
    Align       m_DefaultAlign    = Align::Left;

    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_Image;   ///< 文字を描いた画像（文字がなければ空）
    float m_ImageW = 0.0f;   ///< 画像の大きさ（周りの余白込み。実際のピクセル）
    float m_ImageH = 0.0f;
    float m_TextW  = 0.0f;   ///< 文字の部分の大きさ（揃え方の計算に使う。100% のときの値）
    float m_TextH  = 0.0f;
    float m_BuiltScale = 0.0f;   ///< 画像を作ったときの表示の拡大率（変わったら作り直す）
    float m_InsetLeft  = 0.0f;   ///< 揃え方の計算で空ける左の余白（100% のときの値）
    float m_InsetRight = 0.0f;   ///< 同じく右の余白
};
