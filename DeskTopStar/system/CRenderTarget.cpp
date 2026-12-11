#include "CRenderTarget.h"
#include "renderer.h"

/**
 * @brief デストラクタです。描画先を破棄します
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
 * @details Target（ウィンドウ側の受け口）→ Visual（表示する板）→ コンテンツ（スワップチェーン）の順につなぐ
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

    // Visual のコンテンツ（SetContent）をスワップチェーンにし、Target の一番上に置く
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
    ReleaseReadback();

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
HRESULT CRenderTarget::Present(UINT syncInterval)
{
    if (!m_SwapChain)
    {
        return S_OK;
    }
    return m_SwapChain->Present(syncInterval, 0);
}

/**
 * @brief 描画先の大きさを変えます
 * @details 手順：ビューを解放 → スワップチェーンのバッファを作り直す → ビューを作り直す
 */
bool CRenderTarget::Resize(uint32_t width, uint32_t height)
{
    if (!m_SwapChain || width == 0 || height == 0)
    {
        return false;
    }

    if (width == m_Width && height == m_Height)
    {
        return true;    // 変わっていない
    }

    // バックバッファを参照しているもの（RTV・コンテキストへの設定）を先にすべて外す。
    // 1 つでも残っていると ResizeBuffers が失敗する。
    ReleaseViews();

    // バッファ数・フォーマットは今のまま（0 / UNKNOWN）で、大きさだけ変える
    HRESULT hr = m_SwapChain->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, 0);
    if (FAILED(hr))
    {
        return false;
    }

    m_Width = width;
    m_Height = height;

    // RTV・深度バッファ・ビューポートを新しい大きさで作り直す
    return CreateViews();
}

//------------------------------------------------------------------------------
// カーソル位置の画素の読み戻し
//
//   GPU で描いた画素を CPU で読むには、CPU から読めるテクスチャ（STAGING）へ
//   コピーしてから Map する。コピー直後に Map すると GPU が描き終わるまで待たされて
//   フレームが止まるので、
//     ・今のフレーム   : カーソル位置の 1 画素をコピーするだけ
//     ・次のフレーム以降: GPU が終わったものだけを「待たずに」Map して受け取る
//   という形にしている。そのためテクスチャを 3 枚用意して順番に使う。
//------------------------------------------------------------------------------
void CRenderTarget::CaptureCursorPixel()
{
    ID3D11Device*        device  = Renderer::GetDevice();
    ID3D11DeviceContext* context = Renderer::GetDeviceContext();
    if (!m_SwapChain || !m_RenderTargetView || device == nullptr || context == nullptr)
    {
        return;
    }

    // ---- 1. 前のフレームまでにコピーした結果のうち、GPU の処理が終わったものを受け取る ----
    for (PixelReadback& rb : m_Readback)
    {
        if (!rb.pending)
        {
            continue;
        }

        D3D11_MAPPED_SUBRESOURCE mapped{};
        const HRESULT hr = context->Map(rb.texture.Get(), 0, D3D11_MAP_READ,
                                        D3D11_MAP_FLAG_DO_NOT_WAIT, &mapped);
        if (hr == DXGI_ERROR_WAS_STILL_DRAWING)
        {
            continue;   // まだ GPU が終わっていない（次のフレームでもう一度試す）
        }

        rb.pending = false;
        if (FAILED(hr))
        {
            continue;
        }

        // B8G8R8A8 なので 4 バイト目がアルファ
        const uint8_t* bgra  = static_cast<const uint8_t*>(mapped.pData);
        const float    alpha = static_cast<float>(bgra[3]) / 255.0f;
        context->Unmap(rb.texture.Get(), 0);

        // 受け取る順番が前後しても、新しいフレームの結果だけを採用する
        if (rb.frame > m_ResultFrame)
        {
            m_ResultFrame = rb.frame;
            m_CursorAlpha = alpha;
        }
    }

    // ---- 2. 今のカーソル位置（クライアント座標）----
    ++m_CaptureFrame;

    POINT pt{};
    GetCursorPos(&pt);
    ScreenToClient(m_hWnd, &pt);
    m_CursorPos = pt;
    m_CursorInside = (pt.x >= 0 && pt.y >= 0
                   && pt.x < static_cast<LONG>(m_Width)
                   && pt.y < static_cast<LONG>(m_Height));

    if (!m_CursorInside)
    {
        // ウィンドウの外は「何も描かれていない」扱い（読み戻すまでもない）
        m_CursorAlpha = 0.0f;
        m_ResultFrame = m_CaptureFrame;
        return;
    }

    // ---- 3. カーソル位置の 1 画素を、CPU から読めるテクスチャへコピーする ----
    PixelReadback& rb = m_Readback[m_ReadbackNext];
    m_ReadbackNext = (m_ReadbackNext + 1) % kReadbackCount;

    if (!rb.texture)
    {
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width              = 1;
        desc.Height             = 1;
        desc.MipLevels          = 1;
        desc.ArraySize          = 1;
        desc.Format             = DXGI_FORMAT_B8G8R8A8_UNORM;   // スワップチェーンと同じ
        desc.SampleDesc.Count   = 1;
        desc.SampleDesc.Quality = 0;
        desc.Usage              = D3D11_USAGE_STAGING;          // CPU から読めるテクスチャ
        desc.BindFlags          = 0;
        desc.CPUAccessFlags     = D3D11_CPU_ACCESS_READ;
        if (FAILED(device->CreateTexture2D(&desc, nullptr, rb.texture.GetAddressOf())))
        {
            return;
        }
    }

    // 今描き終わったバックバッファ（RTV が指しているもの）から 1 画素だけコピー
    ComPtr<ID3D11Resource> backBuffer;
    m_RenderTargetView->GetResource(backBuffer.GetAddressOf());

    D3D11_BOX box{};
    box.left   = static_cast<UINT>(pt.x);
    box.top    = static_cast<UINT>(pt.y);
    box.front  = 0;
    box.right  = box.left + 1;
    box.bottom = box.top + 1;
    box.back   = 1;
    context->CopySubresourceRegion(rb.texture.Get(), 0, 0, 0, 0, backBuffer.Get(), 0, &box);

    rb.pending = true;      // 結果は次のフレーム以降に受け取る
    rb.frame   = m_CaptureFrame;
}

/**
 * @brief 画素の読み戻し用テクスチャを解放します
 */
void CRenderTarget::ReleaseReadback()
{
    for (PixelReadback& rb : m_Readback)
    {
        rb.texture.Reset();
        rb.pending = false;
        rb.frame   = 0;
    }
    m_ReadbackNext = 0;
    m_CaptureFrame = 0;
    m_ResultFrame  = 0;
    m_CursorAlpha  = 0.0f;
    m_CursorInside = false;
    m_CursorPos    = {};
}
