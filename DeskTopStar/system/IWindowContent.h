#pragma once

#include <cstdint>

class CWindow;

/**
 * @brief ウィンドウに表示するもの（コンテンツ）のインタフェースです。
 * @details ウィンドウ（CWindow）に何を表示するかを表す。WindowManager がウィンドウごとに 1 つ持ち、
 *          毎フレーム Update と Draw を呼ぶ。
 *          IWindowContent は WindowManager::SetContent で載せる。
 *          PushContent で別の IWindowContent を一時的に上に載せ、PopContent で外すと元の IWindowContent に戻る
 *          （下になった IWindowContent は破棄されず、状態を持ったまま止まる）。
 *          載せる・外すのは次の更新の頭で行うので、IWindowContent の処理の途中で入れ替えを頼んでも安全。
 */
class IWindowContent
{
public:
    virtual ~IWindowContent() = default;

    /// ウィンドウに載せたとき（初期化）。window は外されるまで有効
    virtual void OnAttach(CWindow& window) = 0;
    /// ウィンドウから外すとき（終了処理）。この後に破棄される
    virtual void OnDetach() = 0;

    /// 上に別の IWindowContent が載って隠れたとき（外されるわけではない。隠れている間は更新・描画・パネルは呼ばれない）
    virtual void OnSuspend() {}
    /// 上の IWindowContent が外されて、また表示されるとき
    virtual void OnResume() {}

    /// 更新（毎フレーム）
    virtual void Update(uint64_t deltaTime) = 0;
    /// 描画（毎フレーム。Renderer::Begin〜End の間に呼ばれ、UICanvas はこの上に重なる）
    virtual void Draw(uint64_t deltaTime) = 0;

    /// Debug の ImGui のパネル（Debug のみ。表示中の IWindowContent だけ呼ばれる）
    virtual void DrawDebugUI() {}

    /// ウィンドウの大きさを決める（種類の大きさの設定が変わったときなどに、表示中の IWindowContent だけ呼ばれる）。
    /// IWindowContent が大きさを決めるときは、ウィンドウの大きさを変えて true を返す。
    /// false を返すと、今まで通り種類の大きさの設定（WindowSizeConfig）で決める
    virtual bool ApplyWindowSize(CWindow& /*window*/) { return false; }

    /// UICanvas の拡大率に掛ける縮小率（表示中の IWindowContent だけ呼ばれる。1 で表示スケールのまま）。
    /// ウィンドウが小さいときに UI 全体を縮めて収めたい IWindowContent だけ、1 未満を返す。
    virtual float GetUIZoom(const CWindow& /*window*/) const { return 1.0f; }

    /// IWindowContent の名前（Debug の表示用）
    virtual const char* GetContentName() const = 0;
};
