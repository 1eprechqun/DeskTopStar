#pragma once

#include <cstdint>

class CWindow;

/**
 * @brief ウィンドウの中身のインタフェースです。
 * @details ウィンドウ（CWindow）に何を表示するかを表す。WindowManager がウィンドウごとに 1 つ持ち、
 *          毎フレーム Update と Draw を呼ぶ。
 *          中身は WindowManager::SetContent で載せる。
 *          PushContent で別の中身を一時的に上に載せ、PopContent で外すと元の中身に戻る
 *          （下になった中身は破棄されず、状態を持ったまま止まる）。
 *          載せる・外すのは次の更新の頭で行うので、中身の処理の途中で入れ替えを頼んでも安全。
 */
class IWindowContent
{
public:
    virtual ~IWindowContent() = default;

    /// ウィンドウに載せたとき（初期化）。window は外されるまで有効
    virtual void OnAttach(CWindow& window) = 0;
    /// ウィンドウから外すとき（終了処理）。この後に破棄される
    virtual void OnDetach() = 0;

    /// 上に別の中身が載って隠れたとき（外されるわけではない。隠れている間は更新・描画・パネルは呼ばれない）
    virtual void OnSuspend() {}
    /// 上の中身が外されて、また表示されるとき
    virtual void OnResume() {}

    /// 更新（毎フレーム）
    virtual void Update(uint64_t deltaTime) = 0;
    /// 描画（毎フレーム。Renderer::Begin〜End の間に呼ばれ、自前 UI はこの上に重なる）
    virtual void Draw(uint64_t deltaTime) = 0;

    /// Debug の ImGui のパネル（Debug のみ。表示中の中身だけ呼ばれる）
    virtual void DrawDebugUI() {}

    /// ウィンドウの大きさを決める（種類の大きさの設定が変わったときなどに、表示中の中身だけ呼ばれる）。
    /// 中身が大きさを決めるときは、ウィンドウの大きさを変えて true を返す。
    /// false を返すと、今まで通り種類の大きさの設定（WindowSizeConfig）で決める
    virtual bool ApplyWindowSize(CWindow& /*window*/) { return false; }

    /// 中身の名前（Debug の表示用）
    virtual const char* GetContentName() const = 0;
};
