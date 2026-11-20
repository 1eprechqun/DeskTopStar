#include "CRenderTarget.h"
#include "renderer.h"

/**
 * @brief デストラクタです. 描画先を破棄します
 */
CRenderTarget::~CRenderTarget()
{
    Dispose();
}

/**
 * @brief 指定ウィンドウ用の描画先を作成します
 * @details Renderer が作ったデバイスから DXGI ファクトリを取り出し、
 * そのウィンドウ用のスワップチェーンを作ります。設定値は従来の Renderer::Init と同じです。
 */
bool CRenderTarget::Create(HWND hWnd, uint32_t width, uint32_t height)
{
    if (m_SwapChain)
    {
        return false;   // 二重生成を防ぐ
    }

    if (hWnd == nullptr || width == 0 || height == 0)
    {
        return false;
    }

    ID3D11Device* device = Renderer::GetDevice();
    if (device == nullptr)
    {
        return false;   // Renderer::Init 前に呼ばれた
    }

    // --- DXGI ファクトリ（IDXGIFactory2）を取得 ---
    // Renderer が持つようにしたIDXGIDevice を使う
    IDXGIDevice* dxgiDevice = Renderer::GetDXGIDevice();
    if (dxgiDevice == nullptr)
    {
        return false;
    }

    ComPtr<IDXGIAdapter> adapter;
    HRESULT hr = dxgiDevice->GetAdapter(adapter.GetAddressOf());
    if (FAILED(hr))
    {
        return false;
    }

    ComPtr<IDXGIFactory2> factory;
    hr = adapter->GetParent(IID_PPV_ARGS(factory.GetAddressOf()));
    if (FAILED(hr))
    {
        return false;
    }

    // --- 透過用スワップチェーンの生成 ---
    DXGI_SWAP_CHAIN_DESC1 desc{};
    desc.Width = width;
    desc.Height = height;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;            // 透過合成で標準のフォーマット
    desc.Stereo = FALSE;
    desc.SampleDesc.Count = 1;                              // フリップモデルは MSAA 不可
    desc.SampleDesc.Quality = 0;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = 2;                                     // フリップモデルは 2 枚以上
    desc.Scaling = DXGI_SCALING_STRETCH;
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
    desc.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;         // アルファで背景を透かす
    desc.Flags = 0;

    hr = factory->CreateSwapChainForComposition(
        device,                  // ID3D11Device
        &desc,
        nullptr,                 // 出力先モニタの制限なし
        m_SwapChain.GetAddressOf());
    if (FAILED(hr))
    {
        return false;
    }

    m_hWnd = hWnd;
    m_Width = width;
    m_Height = height;

    // --- ウィンドウとの結びつけ ---
    if (!CreateComposition())
    {
        Dispose();
        return false;
    }

    // --- RTV・DSV・ビューポート ---
    if (!CreateViews())
    {
        Dispose();
        return false;
    }

    return true;
}

/**
 * @brief バックバッファから RTV、深度バッファから DSV を作り、ビューポートを設定します
 */
bool CRenderTarget::CreateViews()
{
    ID3D11Device* device = Renderer::GetDevice();

    // --- レンダーターゲットビュー ---
    ComPtr<ID3D11Texture2D> backBuffer;
    HRESULT hr = m_SwapChain->GetBuffer(0, IID_PPV_ARGS(backBuffer.GetAddressOf()));
    if (FAILED(hr))
    {
        return false;
    }

    hr = device->CreateRenderTargetView(backBuffer.Get(), nullptr, m_RenderTargetView.GetAddressOf());
    if (FAILED(hr))
    {
        return false;
    }

    // --- 深度バッファ ---
    D3D11_TEXTURE2D_DESC textureDesc{};
    textureDesc.Width = m_Width;
    textureDesc.Height = m_Height;
    textureDesc.MipLevels = 1;
    textureDesc.ArraySize = 1;
    textureDesc.Format = DXGI_FORMAT_D32_FLOAT;
    textureDesc.SampleDesc.Count = 1;
    textureDesc.SampleDesc.Quality = 0;
    textureDesc.Usage = D3D11_USAGE_DEFAULT;
    textureDesc.BindFlags = D3D11_BIND_DEPTH_STENCIL;

    ComPtr<ID3D11Texture2D> depthStencil;
    hr = device->CreateTexture2D(&textureDesc, nullptr, depthStencil.GetAddressOf());
    if (FAILED(hr))
    {
        return false;
    }

    D3D11_DEPTH_STENCIL_VIEW_DESC depthStencilViewDesc{};
    depthStencilViewDesc.Format = textureDesc.Format;
    depthStencilViewDesc.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
    hr = device->CreateDepthStencilView(depthStencil.Get(), &depthStencilViewDesc, m_DepthStencilView.GetAddressOf());
    if (FAILED(hr))
    {
        return false;
    }

    // --- ビューポート ---
    m_Viewport.TopLeftX = 0.0f;
    m_Viewport.TopLeftY = 0.0f;
    m_Viewport.Width = static_cast<FLOAT>(m_Width);
    m_Viewport.Height = static_cast<FLOAT>(m_Height);
    m_Viewport.MinDepth = 0.0f;
    m_Viewport.MaxDepth = 1.0f;

    return true;
}

/**
 * @brief RTV・DSV を解放します
 * @details デバイスコンテキストに設定されたままだと解放しきれないので、先に外します。
 */
void CRenderTarget::ReleaseViews()
{
    ID3D11DeviceContext* context = Renderer::GetDeviceContext();
    if (context != nullptr && m_RenderTargetView)
    {
        context->OMSetRenderTargets(0, nullptr, nullptr);
    }

    m_RenderTargetView.Reset();
    m_DepthStencilView.Reset();
}

/**
 * @brief DirectComposition でスワップチェーンをウィンドウに貼り付け
 * @details Target（ウィンドウ側の受け口）→ Visual（表示する板）→ 中身（スワップチェーン）の順につなぐ
 */
bool CRenderTarget::CreateComposition()
{
	IDCompositionDevice* dcomp = Renderer::GetDCompDevice();
    if (dcomp == nullptr) { return false; }

    // ウィンドウ 1 枚につき Target は 1 つ（TRUE：ウィンドウの通常の描画より手前に重ねる）
    HRESULT hr = dcomp->CreateTargetForHwnd(m_hWnd, TRUE, m_DCompTarget.GetAddressOf());
    if (FAILED(hr))
    {
        return false;
    }

    hr = dcomp->CreateVisual(m_DCompVisual.GetAddressOf());
    if (FAILED(hr))
    {
        return false;
    }

    // Visual の中身をスワップチェーンにし、Target の一番上に置く
    hr = m_DCompVisual->SetContent(m_SwapChain.Get());
    if (FAILED(hr))
    {
        return false;
    }

    hr = m_DCompTarget->SetRoot(m_DCompVisual.Get());
    if (FAILED(hr))
    {
        return false;
    }

    // ここまでの設定を反映する（呼ばないと何も表示されない）
    hr = dcomp->Commit();
    return SUCCEEDED(hr);
}

/**
 * @brief 描画先を破棄します
 */
void CRenderTarget::Dispose()
{
    ReleaseViews();

    // 貼り付けた側から順に外す：Target → Visual → スワップチェーン
    m_DCompTarget.Reset();
    m_DCompVisual.Reset();
    m_SwapChain.Reset();   

    m_hWnd = nullptr;
    m_Width = 0;
    m_Height = 0;
    m_Viewport = {};
}

/**
 * @brief バックバッファを画面に表示します
 */
void CRenderTarget::Present(UINT syncInterval)
{
    if (m_SwapChain)
    {
        m_SwapChain->Present(syncInterval, 0);
    }
}
