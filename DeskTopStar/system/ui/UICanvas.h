#pragma once
//==============================================================================
// UICanvas.h
//
//  ウィンドウ 1 枚ぶんの自前 UI（部品の木構造の一番上）。
//  ・毎フレーム：配置の計算・カーソルが乗っている部品の更新（Update）と描画（Draw）
//  ・マウスの入力：CWindow から受け取り、部品へ渡す
//    左ボタンを押した部品は、離すまで入力を受け取り続ける（ボタンから外へずらしてもスライダーを動かせる）
//  ・表示スケール：部品の配置は 100% のときの値で持ち、描くときに拡大率を掛ける（SetScale）。
//    Update・マウスの入力・HitTest に渡す位置と大きさは実際のピクセルのままでよい（中で拡大率で割る）
//
//  使い方
//    auto canvas = std::make_unique<UICanvas>();
//    window->SetUICanvas(canvas.get());            // マウスの入力を受け取る
//    auto* button = canvas->AddChild<UIButton>();
//    ...
//    canvas->Update(cursorX, cursorY, inside, width, height);   // 毎フレーム、描画の前
//    canvas->Draw();                               // Renderer::Begin〜End の間
//    ...
//    window->SetUICanvas(nullptr);                 // 破棄する前に外す
//==============================================================================

#include "UIElement.h"

class UICanvas
{
public:
    UICanvas();

    UICanvas(const UICanvas&) = delete;
    UICanvas& operator=(const UICanvas&) = delete;

    /// 一番上の部品（ウィンドウのクライアント領域と同じ大きさ。自分はクリックを受け止めない）
    UIElement& GetRoot() { return m_Root; }

    /// 一番上に部品を作って足す
    template <typename T, typename... Args>
    T* AddChild(Args&&... args)
    {
        return m_Root.AddChild<T>(std::forward<Args>(args)...);
    }

    // ---- 表示スケール ------------------------------------------------------------------
    /// 表示の拡大率（100%＝1.0。ウィンドウのあるモニターの表示スケール。WindowManager が毎フレーム合わせる）
    void  SetScale(float scale) { m_Scale = (scale > 0.0f) ? scale : 1.0f; }
    float GetScale() const { return m_Scale; }
    /// 実際のピクセルの値を、部品の座標（100% のときの値）に直す
    float ToCanvas(float pixels) const { return pixels / m_Scale; }

    // ---- 毎フレーム ----------------------------------------------------------------
    /// 配置を計算し、カーソルが乗っている部品を更新する
    /// @param cursorX, cursorY カーソルの位置（クライアント座標。実際のピクセル）
    /// @param cursorInside     カーソルがクライアント領域の中にあるか
    /// @param width, height    クライアント領域の大きさ（実際のピクセル）
    void Update(float cursorX, float cursorY, bool cursorInside, float width, float height);
    /// すべての部品を描く（UIRenderer::Begin〜End も行う）
    void Draw();

    // ---- マウスの入力（CWindow から呼ばれる。座標はクライアント座標・実際のピクセル）-------------
    /// 左ボタンを押した。UI の部品の上なら true（このときウィンドウはドラッグしない）
    bool OnMouseDown(float x, float y);
    /// カーソルが動いた
    void OnMouseMove(float x, float y);
    /// 左ボタンを離した
    void OnMouseUp(float x, float y);
    /// 押している途中でキャプチャを失った（Alt+Tab など）。クリックにはせずに押した状態をやめる
    void CancelCapture();

    /// 点の上に、クリックを受け止める部品があるか（右クリックで簡易設定 UI を開かないための判定など）
    bool HitTest(float x, float y);
    /// 左ボタンで部品を押している最中か
    bool IsCapturing() const { return m_Captured != nullptr; }

private:
    /// カーソルが乗っている部品を差し替える（離れた部品・乗った部品へ知らせる）
    void SetHovered(UIElement* element);
    /// カーソルの位置から、乗っている部品を決め直す
    void RefreshHover(float x, float y, bool inside);

    UIElement  m_Root;
    UIElement* m_Hovered  = nullptr;   ///< カーソルが乗っている部品
    UIElement* m_Captured = nullptr;   ///< 左ボタンで押している部品（離すまで入力を受け取る）
    float      m_Scale    = 1.0f;      ///< 表示の拡大率
};
