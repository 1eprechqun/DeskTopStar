#pragma once
//==============================================================================
// CRenderTarget.h
//
//  ウィンドウ 1 枚ぶんの「描画先」をまとめたクラス。
//  スワップチェーン・レンダーターゲットビュー・深度バッファ・ビューポート・サイズを持つ。
//
//  デバイスやステート、定数バッファは Renderer が全体で 1 つだけ持ち、
//  このクラスはウィンドウごとに 1 つ作る。
//
//  使い方
//    auto target = std::make_unique<CRenderTarget>();
//    target->Create(hWnd, width, height);      // Renderer::Init の後
//    ...
//    Renderer::Begin(*target);                 // この描画先に切り替えてクリア
//    （描画）
//    Renderer::End(*target);                   // Present
//    ...
//    target.reset();                           // Renderer::Dispose の前に破棄
//==============================================================================

#include <Windows.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <dcomp.h>
#include <cstdint>
#include "commontypes.h"
#include "noncopyable.h"

class CRenderTarget : NonCopyable
{
public:
    CRenderTarget() = default;
    ~CRenderTarget();

    /**
     * @brief 指定ウィンドウ用の描画先を作成します
     * @param hWnd   描画先のウィンドウハンドル
     * @param width  クライアント領域の横幅
     * @param height クライアント領域の縦幅
     * @return 成功したら true
     * @details Renderer::Init でデバイスを作った後に呼ぶこと。
     */
    bool Create(HWND hWnd, uint32_t width, uint32_t height);

    /**
     * @brief 描画先を破棄します（二重に呼んでも安全）
     */
    void Dispose();

    /**
     * @brief バックバッファを画面に表示します。
     * @param syncInterval 0 なら垂直同期を待たない、1 なら待つ
     * @return Present の結果（描画デバイスが失われたときは DXGI_ERROR_DEVICE_REMOVED など）
     */
    HRESULT Present(UINT syncInterval);

    /**
     * @brief 描画先の大きさを変えます（ウィンドウの大きさが変わったときに呼ぶ）
     * @param width  新しいクライアント領域の横幅
     * @param height 新しいクライアント領域の縦幅
     * @return 成功したら true（同じ大きさなら何もせず true）
     * @details バックバッファと深度バッファを作り直すので、Renderer::Begin〜End の外で呼ぶこと。
     *          DirectComposition の Visual は同じスワップチェーンを指したままなので、設定し直しは不要。
     */
    bool Resize(uint32_t width, uint32_t height);

    // ---- カーソル位置の画素の読み戻し -------------------------------------------
    /**
     * @brief カーソル位置の 1 画素を読み戻します。
     * @details 描き終わった後・Present の前に毎フレーム呼ぶ（Renderer::End が呼ぶ）。
     *          今のフレームの画素はコピーだけしておき、GPU の処理が終わった過去のフレームの
     *          結果を受け取る（GPU を待たないので、結果は 1〜2 フレーム遅れる）。
     */
    void CaptureCursorPixel();

    /// カーソル位置の画素のアルファ（0〜1）。カーソルがクライアント領域の外なら 0
    float GetCursorAlpha()      const { return m_CursorAlpha; }
    /// 最後に調べたとき、カーソルがクライアント領域の中にあったか
    bool  IsCursorInside()      const { return m_CursorInside; }
    /// 最後に調べたカーソル位置（クライアント座標）
    POINT GetCursorClientPos()  const { return m_CursorPos; }

    bool                    IsValid()              const { return m_SwapChain != nullptr; }
    HWND                    GetHWnd()              const { return m_hWnd; }
    uint32_t                GetWidth()             const { return m_Width; }
    uint32_t                GetHeight()            const { return m_Height; }
    IDXGISwapChain*         GetSwapChain()         const { return m_SwapChain.Get(); }
    ID3D11RenderTargetView* GetRenderTargetView()  const { return m_RenderTargetView.Get(); }
    ID3D11DepthStencilView* GetDepthStencilView()  const { return m_DepthStencilView.Get(); }
    const D3D11_VIEWPORT&   GetViewport()          const { return m_Viewport; }

private:
    /// バックバッファから RTV、深度バッファから DSV を作り、ビューポートを設定する
    /// （リサイズ対応で、作り直しに再利用する想定）
    bool CreateViews();
    /// RTV・DSV を解放する
    void ReleaseViews();
    /// コンポジション作成
	bool CreateComposition();
    /// 画素の読み戻し用テクスチャを解放する
    void ReleaseReadback();

    HWND                            m_hWnd = nullptr;
    uint32_t                        m_Width = 0;
    uint32_t                        m_Height = 0;

    ComPtr<IDXGISwapChain1>         m_SwapChain;
	ComPtr<IDCompositionTarget>     m_DCompTarget;
    ComPtr<IDCompositionVisual>     m_DCompVisual;
    ComPtr<ID3D11RenderTargetView>  m_RenderTargetView;
    ComPtr<ID3D11DepthStencilView>  m_DepthStencilView;
    D3D11_VIEWPORT                  m_Viewport{};

    // ---- カーソル位置の画素の読み戻し ----
    /// 読み戻し用テクスチャ 1 枚ぶん（GPU のコピーが終わるのを待たずに済むよう、複数を順番に使う）
    struct PixelReadback
    {
        ComPtr<ID3D11Texture2D> texture;        ///< 1x1 の CPU 読み出し用テクスチャ
        bool                    pending = false;///< コピーの結果を受け取っていない
        uint64_t                frame   = 0;    ///< コピーしたフレームの番号
    };
    static constexpr int kReadbackCount = 3;

    PixelReadback                   m_Readback[kReadbackCount];
    int                             m_ReadbackNext  = 0;     ///< 次にコピーに使う番号
    uint64_t                        m_CaptureFrame  = 0;     ///< CaptureCursorPixel を呼んだ回数
    uint64_t                        m_ResultFrame   = 0;     ///< 今の結果がどのフレームのものか
    float                           m_CursorAlpha   = 0.0f;
    bool                            m_CursorInside  = false;
    POINT                           m_CursorPos{};
};
