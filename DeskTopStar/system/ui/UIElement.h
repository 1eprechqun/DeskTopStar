#pragma once
//==============================================================================
// UIElement.h
//
//  UI の基本クラス（UIButton・UIText などはこれを継承する）。
//  ・配置（親の中での基準位置・ずらし量・大きさ）
//  ・表示・有効の切り替え
//  ・子の UIElement（親が消えれば子も消える。子は後に足したものほど手前に描かれる）
//  ・マウスの入力を受け取る口（UICanvas から呼ばれる）
//
//  UIElement は UICanvas（ウィンドウ 1 枚に 1 つ）の木構造の中に置いて使う。
//    auto* button = canvas.AddChild<UIButton>();
//    button->SetAnchor(UIAnchor::TopRight);
//    button->SetOffset(-8.0f, 8.0f);
//==============================================================================

#include <functional>
#include <memory>
#include <string>
#include <vector>
#include <utility>
#include "UIRenderer.h"

/**
 * @brief 親の四角形の中のどこを基準に置くかです。
 * @details 基準位置は「親の基準点」と「自分の基準点」を重ねる位置。
 *          例：TopRight なら、親の右上に自分の右上を合わせる。
 */
enum class UIAnchor
{
    TopLeft,    TopCenter,    TopRight,
    MiddleLeft, Center,       MiddleRight,
    BottomLeft, BottomCenter, BottomRight,
};

/**
 * @brief 色の調整項目です（Debug の UI カラー編集に並べる）。
 */
struct UIColorSlot
{
    const char* label;   ///< 表示名
    Color*      tint;    ///< 調整色（元の色に掛ける。白なら元の色のまま）
};

class UIElement
{
public:
    UIElement() = default;
    virtual ~UIElement() = default;

    UIElement(const UIElement&) = delete;
    UIElement& operator=(const UIElement&) = delete;

    // ---- 配置 --------------------------------------------------------------------
    /// 基準位置
    void SetAnchor(UIAnchor anchor) { m_Anchor = anchor; }
    /// 基準位置からのずらし量（ピクセル。右・下が +）
    void SetOffset(float x, float y) { m_OffsetX = x; m_OffsetY = y; }
    /// 大きさ（ピクセル）
    void SetSize(float w, float h) { m_Width = w; m_Height = h; }
    /// 親と同じ四角形にする（基準位置・ずらし量・大きさは使わない）
    void SetFillParent(bool fill) { m_FillParent = fill; }

    UIAnchor GetAnchor()    const { return m_Anchor; }
    float    GetOffsetX()   const { return m_OffsetX; }
    float    GetOffsetY()   const { return m_OffsetY; }
    float    GetWidth()     const { return m_Width; }
    float    GetHeight()    const { return m_Height; }
    bool     IsFillParent() const { return m_FillParent; }

    /// 基準位置を変える。見た目の位置が変わらないように、ずらし量を計算し直す（配置の計算が済んでいること）
    void SetAnchorKeepPosition(UIAnchor anchor);

    /// 配置を計算した後の四角形（クライアント座標）
    const UIRect& GetRect() const { return m_Rect; }

    // ---- 状態 --------------------------------------------------------------------
    /// 表示しないと、描画も入力の受け取りもしない（子も同じ）
    void SetVisible(bool visible) { m_Visible = visible; }
    bool IsVisible() const { return m_Visible; }

    /// 無効にすると、見た目が無効の色になり押しても反応しない。
    /// ただしクリックは受け止める（下のウィンドウへ通したり、ウィンドウのドラッグにしたりしない）
    void SetEnabled(bool enabled) { m_Enabled = enabled; }
    bool IsEnabled() const { return m_Enabled; }

    /// マウスの入力を受け止めるか。false にすると、自分の上のクリックは親（なければ UI の外）へ渡る
    void SetHitTestable(bool hitTestable) { m_HitTestable = hitTestable; }
    bool IsHitTestable() const { return m_HitTestable; }

    /// カーソルが乗っているか（押している間は、押した UIElement の上にあるときだけ true）
    bool IsHovered() const { return m_Hovered; }
    /// 左ボタンで押している最中か
    bool IsPressed() const { return m_Pressed; }

    // ---- 子の UIElement ------------------------------------------------------------------
    /// 子の UIElement を作って足す。戻り値のポインタは、親が消えるまで有効
    template <typename T, typename... Args>
    T* AddChild(Args&&... args)
    {
        auto child = std::make_unique<T>(std::forward<Args>(args)...);
        T* result = child.get();
        child->m_Parent = this;
        m_Children.push_back(std::move(child));
        return result;
    }

    /// 子の UIElement を作って、一番奥（先に描かれ、クリックの判定は最後）に足す。
    /// 後から作る UIElement を、先に作ってある UIElement（簡易設定 UI など）より奥に置きたいときに使う
    template <typename T, typename... Args>
    T* AddChildBehind(Args&&... args)
    {
        auto child = std::make_unique<T>(std::forward<Args>(args)...);
        T* result = child.get();
        child->m_Parent = this;
        m_Children.insert(m_Children.begin(), std::move(child));
        return result;
    }

    UIElement* GetParent() const { return m_Parent; }

    // ---- 名前と種類・色の調整 --------------------------------------------------------
    /// 名前（Debug の表示用。色の保存を作るときの識別にも使う予定）
    void SetName(const std::string& name) { m_Name = name; }
    const std::string& GetName() const { return m_Name; }
    /// 種類名（Debug の表示用）
    virtual const char* GetTypeName() const { return "UIElement"; }
    /// 色の調整項目を集める（項目のない UIElement は何も足さない）
    virtual void GetColorSlots(std::vector<UIColorSlot>& /*out*/) {}

    // ---- 調整（Debug の UI Editor と開発者用の設定ファイル）-------------------------------
    /// 位置・大きさを調整できるか（実行中にプログラムが位置を決める UIElement は false にする）
    void SetLayoutEditable(bool editable) { m_LayoutEditable = editable; }
    bool IsLayoutEditable() const { return m_LayoutEditable && !m_FillParent; }

    /// 調整を開発者用の設定ファイル（Release に同梱する）へ保存するか（初期値は保存する）。
    /// Debug でだけ使う UIElement（確認用の UIElement など）は false にする。親に付けると子もまとめて保存しない
    void SetSavedToFile(bool saved) { m_SavedToFile = saved; }
    bool IsSavedToFile() const
    {
        for (const UIElement* e = this; e != nullptr; e = e->m_Parent)
        {
            if (!e->m_SavedToFile)
            {
                return false;
            }
        }
        return true;
    }

    /// 今の配置と調整色を「コードで決めた値」として覚える（最初の 1 回だけ。UIOverrides が呼ぶ）
    void CaptureDefaults();
    bool HasDefaults() const { return m_Defaults.captured; }
    /// コードで決めた配置（基準位置・ずらし量・大きさ）に戻す
    void ResetLayoutToDefault();
    /// コードで決めた調整色に戻す
    void ResetColorsToDefault();

    UIAnchor GetDefaultAnchor()  const { return m_Defaults.anchor; }
    float    GetDefaultOffsetX() const { return m_Defaults.offsetX; }
    float    GetDefaultOffsetY() const { return m_Defaults.offsetY; }
    float    GetDefaultWidth()   const { return m_Defaults.width; }
    float    GetDefaultHeight()  const { return m_Defaults.height; }
    /// 色の調整項目 index（GetColorSlots の順）の、コードで決めた調整色（覚えていなければ白）
    Color GetDefaultTint(size_t index) const;

    /// 自分と子孫をすべてたどる（自分が先）
    void VisitTree(const std::function<void(UIElement&)>& visitor);

    // ---- UICanvas から呼ばれる処理 -------------------------------------------------
    /// 親の四角形から自分の四角形を計算し、子も計算する
    void UpdateLayout(const UIRect& parentRect);
    /// 自分を描いてから子を描く（表示していなければ何もしない）
    void Draw();
    /// 点の上にある、入力を受け止める一番手前の UIElement（なければ nullptr）
    UIElement* HitTest(float x, float y);
    /// 選択用の当たり判定：点の上にある、表示されている一番手前の UIElement
    /// （入力を受け止めない UIElement・無効な UIElement も含む。なければ nullptr）
    UIElement* PickTest(float x, float y);

    /// 祖先も含めて、表示されていて有効か
    bool IsEffectivelyEnabled() const;

protected:
    /// 自分の見た目を描く（UIElement ごとに作る）
    virtual void OnDraw() {}
    /// コードで決めた値を覚えるときに呼ばれる（配置と調整色のほかに覚える値がある UIElement が作る）
    virtual void OnCaptureDefaults() {}

    // マウスの入力（座標はクライアント座標）。有効なときだけ呼ばれる
    virtual void OnMouseEnter() {}                                  ///< カーソルが乗った
    virtual void OnMouseLeave() {}                                  ///< カーソルが離れた
    virtual void OnMouseDown(float /*x*/, float /*y*/) {}           ///< 左ボタンを押した
    virtual void OnMouseMove(float /*x*/, float /*y*/) {}           ///< 押している間にカーソルが動いた
    /// 左ボタンを離した。inside は自分の上で離したか（false のときはクリックにしない）
    virtual void OnMouseUp(float /*x*/, float /*y*/, bool /*inside*/) {}
    /// 押している途中で、操作が中断された（ウィンドウの切り替えでマウスを取られたときなど）。
    /// 初期設定では「外で離した」と同じ扱いにする（ボタンならクリックにならない）
    virtual void OnCaptureCancelled() { OnMouseUp(-1.0f, -1.0f, false); }

private:
    friend class UICanvas;   // 入力の受け渡しと、カーソルが乗っている・押している状態の設定

    UIElement*                              m_Parent = nullptr;
    std::vector<std::unique_ptr<UIElement>> m_Children;
    std::string                             m_Name;

    /// コードで決めた値（CaptureDefaults で覚える）
    struct Defaults
    {
        bool               captured = false;
        UIAnchor           anchor   = UIAnchor::TopLeft;
        float              offsetX  = 0.0f;
        float              offsetY  = 0.0f;
        float              width    = 0.0f;
        float              height   = 0.0f;
        std::vector<Color> tints;             ///< 色の調整項目の順
    };
    Defaults m_Defaults;
    bool     m_LayoutEditable = true;
    bool     m_SavedToFile    = true;

    UIAnchor m_Anchor      = UIAnchor::TopLeft;
    float    m_OffsetX     = 0.0f;
    float    m_OffsetY     = 0.0f;
    float    m_Width       = 0.0f;
    float    m_Height      = 0.0f;
    bool     m_FillParent  = false;
    UIRect   m_Rect{};

    bool     m_Visible     = true;
    bool     m_Enabled     = true;
    bool     m_HitTestable = true;
    bool     m_Hovered     = false;
    bool     m_Pressed     = false;
};
