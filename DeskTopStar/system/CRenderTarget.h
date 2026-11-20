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
     * @brief バックバッファを画面に表示します.
     * @param syncInterval 0 なら垂直同期を待たない、1 なら待つ
     */
    void Present(UINT syncInterval);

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

    HWND                            m_hWnd = nullptr;
    uint32_t                        m_Width = 0;
    uint32_t                        m_Height = 0;

    ComPtr<IDXGISwapChain1>         m_SwapChain;
	ComPtr<IDCompositionTarget>     m_DCompTarget;
    ComPtr<IDCompositionVisual>     m_DCompVisual;
    ComPtr<ID3D11RenderTargetView>  m_RenderTargetView;
    ComPtr<ID3D11DepthStencilView>  m_DepthStencilView;
    D3D11_VIEWPORT                  m_Viewport{};
};
