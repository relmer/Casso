#include "Pch.h"

#include "DxuiRenderTarget.h"

#include "Theme/IDxuiTheme.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiRenderTarget::DxuiRenderTarget / ~DxuiRenderTarget
//
////////////////////////////////////////////////////////////////////////////////

DxuiRenderTarget::DxuiRenderTarget() = default;


DxuiRenderTarget::~DxuiRenderTarget()
{
    // m_painter / m_textRenderer / m_device / m_context are torn down by the
    // subclass (it created them and knows the ordering vs. its swap chain);
    // the ComPtr / unique_ptr members simply release anything still live here.
    ReleaseComposeTarget();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiRenderTarget::SetComposeHook
//
////////////////////////////////////////////////////////////////////////////////

void DxuiRenderTarget::SetComposeHook (ComposeHook hook)
{
    bool  wasComposing = static_cast<bool> (m_composeHook);



    m_composeHook = std::move (hook);

    // Leaving the compose path: restore the text renderer's D2D target to the
    // back buffer (it was pointed at the offscreen texture) BEFORE dropping the
    // offscreen target, so a window that stops composing paints straight to the
    // back buffer again instead of a released surface.
    if (wasComposing && !m_composeHook)
    {
        (void) BindTextTarget (false);
        ReleaseComposeTarget();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiRenderTarget::SetTopLayerHook
//
//  The text renderer's target follows the hook as it does a compose hook:
//  the offscreen texture while one is installed, the back buffer after.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiRenderTarget::SetTopLayerHook (TopLayerHook hook)
{
    bool  wasSet = static_cast<bool> (m_topLayerHook);



    m_topLayerHook  = std::move (hook);
    m_isContentKept = false;

    if (wasSet != static_cast<bool> (m_topLayerHook) && !m_composeHook)
    {
        (void) BindTextTarget (static_cast<bool> (m_topLayerHook));

        if (!m_topLayerHook)
        {
            ReleaseComposeTarget();
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiRenderTarget::DrawTopLayer
//
//  The kept content copied to the back buffer, the hook's drawing over it,
//  and the frame presented.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiRenderTarget::DrawTopLayer (ID3D11RenderTargetView * backRtv, SIZE sizePx)
{
    HRESULT                 hr = S_OK;
    ComPtr<ID3D11Resource>  backBuffer;



    backRtv->GetResource (backBuffer.GetAddressOf());

    m_context->CopyResource       (backBuffer.Get(), m_contentTex.Get());
    m_context->OMSetRenderTargets (1, &backRtv, nullptr);

    hr = m_painter->Begin ((int) sizePx.cx, (int) sizePx.cy, backRtv);

    if (SUCCEEDED (hr))
    {
        m_topLayerHook (*m_painter);

        hr = m_painter->End (backRtv);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    PresentFrame();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiRenderTarget::RenderTopLayer
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiRenderTarget::RenderTopLayer()
{
    ID3D11RenderTargetView  * backRtv = GetBackBufferRtv();
    SIZE                      sizePx  = GetBackBufferSizePx();
    bool                      canDraw = backRtv != nullptr && m_context != nullptr && m_painter != nullptr && m_topLayerHook && !m_composeHook
                                        && m_isContentKept && m_contentTex != nullptr && sizePx.cx == m_contentWidthPx && sizePx.cy == m_contentHeightPx;



    if (canDraw)
    {
        DrawTopLayer (backRtv, sizePx);
    }

    return canDraw;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiRenderTarget::BindTextTarget
//
//  Point the text renderer's Direct2D target at either the offscreen content
//  texture (compose path) or the swap-chain back buffer (direct path). Called
//  by the subclass's CreateBackBufferRtv on resize and by RenderFrame when the
//  compose path first needs the offscreen target. Binding to the offscreen
//  ensures the texture exists (same size as the back buffer).
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DxuiRenderTarget::BindTextTarget (bool offscreen)
{
    HRESULT               hr  = S_OK;
    UINT                  dpi = 0;
    ComPtr<IDXGISurface>  surface;



    BAIL_OUT_IF (m_textRenderer == nullptr, S_OK);

    dpi = GetTargetDpi();

    if (offscreen)
    {
        SIZE  sz        = GetBackBufferSizePx();
        bool  recreated = false;

        hr = EnsureComposeTarget ((int) sz.cx, (int) sz.cy, recreated);
        CHRA (hr);

        hr = m_contentTex.As (&surface);
        CHRA (hr);

        hr = m_textRenderer->BindBackBuffer (surface.Get(), dpi, dpi);
        CHRA (hr);

        m_textBoundToOffscreen = true;
    }
    else
    {
        surface = GetBackBufferSurface();
        BAIL_OUT_IF (surface == nullptr, S_OK);

        hr = m_textRenderer->BindBackBuffer (surface.Get(), dpi, dpi);
        CHRA (hr);

        m_textBoundToOffscreen = false;
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiRenderTarget::ReleaseComposeTarget
//
////////////////////////////////////////////////////////////////////////////////

void DxuiRenderTarget::ReleaseComposeTarget()
{
    m_contentSrv.Reset();
    m_contentRtv.Reset();
    m_contentTex.Reset();
    m_contentWidthPx  = 0;
    m_contentHeightPx = 0;
    m_isContentKept   = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiRenderTarget::ReleaseFrameTextures
//
////////////////////////////////////////////////////////////////////////////////

void DxuiRenderTarget::ReleaseFrameTextures()
{
    ReleaseComposeTarget();

    m_savedFrame.Reset();
    m_isFrameSaved         = false;
    m_textBoundToOffscreen = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiRenderTarget::EnsureComposeTarget
//
//  Lazily (re)creates the offscreen content texture + its RTV / SRV at the
//  given size. The content tree paints into this texture; the compose hook
//  samples it (SRV) to produce the final back-buffer frame. Same BGRA8 format
//  as the back buffer so a straight copy path stays valid.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DxuiRenderTarget::EnsureComposeTarget (int widthPx, int heightPx, bool & recreated)
{
    HRESULT               hr   = S_OK;
    D3D11_TEXTURE2D_DESC  td   = {};



    recreated = false;

    CBR (m_device != nullptr && widthPx > 0 && heightPx > 0);

    BAIL_OUT_IF (m_contentTex != nullptr &&
                 m_contentWidthPx == widthPx && m_contentHeightPx == heightPx, S_OK);

    ReleaseComposeTarget();
    recreated = true;

    td.Width          = (UINT) widthPx;
    td.Height         = (UINT) heightPx;
    td.MipLevels      = 1;
    td.ArraySize      = 1;
    td.Format         = DXGI_FORMAT_B8G8R8A8_UNORM;
    td.SampleDesc.Count = 1;
    td.Usage          = D3D11_USAGE_DEFAULT;
    td.BindFlags      = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;

    hr = m_device->CreateTexture2D (&td, nullptr, m_contentTex.GetAddressOf());
    CHRA (hr);

    hr = m_device->CreateRenderTargetView (m_contentTex.Get(), nullptr, m_contentRtv.GetAddressOf());
    CHRA (hr);

    hr = m_device->CreateShaderResourceView (m_contentTex.Get(), nullptr, m_contentSrv.GetAddressOf());
    CHRA (hr);

    m_contentWidthPx  = widthPx;
    m_contentHeightPx = heightPx;

Error:
    // `recreated` is also the tell for "we are past the guards": it is set
    // alongside the teardown above, so a half-built target is the only thing
    // this can be cleaning up. A precondition bail leaves the cached target
    // alone, which is what the early `return E_FAIL` used to do.
    if (recreated && FAILED (hr))
    {
        ReleaseComposeTarget();
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiRenderTarget::RenderFrame
//
//  The per-frame pump, extracted from DxuiHwndSource::PaintPump. Clears the
//  back buffer, runs the before-present hook (emulator composite), paints the
//  content tree (subclass PaintContent), runs the after-paint hook, and
//  Presents. The offscreen compose path (m_composeHook) is wired in a later
//  slice; today a non-null hook falls through to the direct back-buffer path.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiRenderTarget::RenderFrame (const IDxuiTheme * theme)
{
    ID3D11RenderTargetView  * backRtv       = GetBackBufferRtv();
    SIZE                      sz            = {};
    float                     clearColor[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
    uint32_t                  bgArgb        = 0xFF000000u;
    bool                      composed      = false;



    // No render surface yet, or a zero-sized one (minimized / mid-resize):
    // there is nothing to draw into, and Present would fail anyway.
    sz = GetBackBufferSizePx();

    if (backRtv != nullptr && m_context != nullptr &&
        m_painter != nullptr && m_textRenderer != nullptr &&
        sz.cx > 0 && sz.cy > 0)
    {
        // Theme background clear. Without a theme, still clear to opaque black so a
        // partially-themed startup frame doesn't present back-buffer garbage.
        if (theme != nullptr)
        {
            bgArgb = theme->Background();
        }

        clearColor[0] = (float) ((bgArgb >> 16) & 0xFFu) / 255.0f;
        clearColor[1] = (float) ((bgArgb >>  8) & 0xFFu) / 255.0f;
        clearColor[2] = (float) ((bgArgb      ) & 0xFFu) / 255.0f;
        clearColor[3] = (float) ((bgArgb >> 24) & 0xFFu) / 255.0f;

        if (m_clearTransparent)
        {
            clearColor[0] = clearColor[1] = clearColor[2] = clearColor[3] = 0.0f;
        }

        // Opt-in offscreen compose path: paint the content tree into the offscreen
        // texture, then hand the compose hook that texture's SRV + the back-buffer
        // RTV so it produces the final frame (blur / see-through reveal). The hook
        // owns the back buffer (binds + fills it), so there is no back-buffer clear
        // or before/after-paint hook here -- those belong to the direct path.
        if (m_composeHook)
        {
            bool     recreated = false;
            HRESULT  hrEnsure  = EnsureComposeTarget ((int) sz.cx, (int) sz.cy, recreated);

            if (SUCCEEDED (hrEnsure) && m_contentRtv != nullptr && m_contentSrv != nullptr)
            {
                // Point the text renderer's D2D target at the offscreen texture so
                // glyphs land there too (only when it actually changed).
                if (recreated || !m_textBoundToOffscreen)
                {
                    (void) BindTextTarget (true);
                }

                m_context->OMSetRenderTargets    (1, m_contentRtv.GetAddressOf(), nullptr);
                m_context->ClearRenderTargetView (m_contentRtv.Get(), clearColor);

                if (theme != nullptr)
                {
                    PaintContent (m_contentRtv.Get(), (int) sz.cx, (int) sz.cy, *theme);
                }

                m_composeHook (m_contentSrv.Get(), backRtv, (int) sz.cx, (int) sz.cy);

                PresentFrame();
                composed = true;
            }

            // EnsureComposeTarget failed -> fall through to the direct path.
        }

        // Opt-in top layer path: the content is painted to the offscreen
        // texture and kept, so RenderTopLayer can make later frames from it.
        if (!composed && m_topLayerHook)
        {
            bool     recreated = false;
            HRESULT  hrEnsure  = EnsureComposeTarget ((int) sz.cx, (int) sz.cy, recreated);

            if (SUCCEEDED (hrEnsure) && m_contentRtv != nullptr)
            {
                if (recreated || !m_textBoundToOffscreen)
                {
                    (void) BindTextTarget (true);
                }

                m_context->OMSetRenderTargets    (1, m_contentRtv.GetAddressOf(), nullptr);
                m_context->ClearRenderTargetView (m_contentRtv.Get(), clearColor);

                if (theme != nullptr)
                {
                    PaintContent (m_contentRtv.Get(), (int) sz.cx, (int) sz.cy, *theme);
                }

                m_isContentKept = true;
                DrawTopLayer (backRtv, sz);
                composed = true;
            }
        }

        // The compose hook owns the back buffer when it runs, so the direct
        // path is skipped entirely rather than merged with it.
        if (!composed)
        {
            //  A frame where only the animation layer moves starts from the frame
            //  saved under it. The full-frame hooks paint the whole window, so
            //  with either of them every frame is whole.
            bool     hasLayer = theme != nullptr && HasAnimationLayer() && !BeforePresentHook() && !AfterPaintHook();
            bool     isReused = false;
            HRESULT  hrFrame  = S_OK;

            if (hasLayer && m_isAnimationFrame && m_isFrameSaved)
            {
                hrFrame  = RestoreFrame (backRtv);
                isReused = SUCCEEDED (hrFrame);
            }

            m_context->OMSetRenderTargets (1, &backRtv, nullptr);

            if (!isReused)
            {
                m_context->ClearRenderTargetView (backRtv, clearColor);

                // Composite the consumer's content (e.g. the Apple ][ framebuffer) into the
                // back buffer FIRST; the panel-tree passes below are additive.
                {
                    const std::function<void()> &  beforeHook = BeforePresentHook();

                    if (beforeHook)
                    {
                        beforeHook();
                    }
                }

                // Paint the content tree + host caption + modal overlay onto the back
                // buffer (subclass owns what "content" is; the text renderer's D2D target
                // is already bound to this back buffer by the subclass's CreateBackBufferRtv).
                if (theme != nullptr)
                {
                    PaintContent (backRtv, (int) sz.cx, (int) sz.cy, *theme);
                }

                hrFrame        = hasLayer ? SaveFrame (backRtv) : E_FAIL;
                m_isFrameSaved = hasLayer && SUCCEEDED (hrFrame);
            }

            if (hasLayer)
            {
                m_context->OMSetRenderTargets (1, &backRtv, nullptr);
                PaintAnimationLayer (backRtv, (int) sz.cx, (int) sz.cy, *theme);
            }

            // After-paint compositor hook: full-screen shader passes on the back buffer
            // before Present (e.g. a settings live-preview blur/compose pass).
            {
                const std::function<void(ID3D11RenderTargetView *, int, int)> &  afterHook = AfterPaintHook();

                if (afterHook)
                {
                    afterHook (backRtv, (int) sz.cx, (int) sz.cy);
                }
            }

            PresentFrame();
        }
    }

    m_isAnimationFrame = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiRenderTarget::SaveFrame
//
//  A texture of the back buffer's size and format, made again when either
//  changes.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DxuiRenderTarget::SaveFrame (ID3D11RenderTargetView * backRtv)
{
    HRESULT                  hr     = S_OK;
    ComPtr<ID3D11Resource>   back;
    ComPtr<ID3D11Texture2D>  backTex;
    D3D11_TEXTURE2D_DESC     desc   = {};
    D3D11_TEXTURE2D_DESC     saved  = {};



    backRtv->GetResource (&back);
    hr = back.As (&backTex);
    CHRA (hr);

    backTex->GetDesc (&desc);

    if (m_savedFrame != nullptr)
    {
        m_savedFrame->GetDesc (&saved);
    }

    if (m_savedFrame == nullptr || saved.Width != desc.Width || saved.Height != desc.Height || saved.Format != desc.Format)
    {
        m_savedFrame.Reset();

        desc.Usage          = D3D11_USAGE_DEFAULT;
        desc.BindFlags      = 0;
        desc.CPUAccessFlags = 0;
        desc.MiscFlags      = 0;

        hr = m_device->CreateTexture2D (&desc, nullptr, &m_savedFrame);
        CHRA (hr);
    }

    m_context->CopyResource (m_savedFrame.Get(), backTex.Get());

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiRenderTarget::RestoreFrame
//
//  Fails for a back buffer of another size, which then paints whole.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DxuiRenderTarget::RestoreFrame (ID3D11RenderTargetView * backRtv)
{
    HRESULT                  hr     = S_OK;
    ComPtr<ID3D11Resource>   back;
    ComPtr<ID3D11Texture2D>  backTex;
    D3D11_TEXTURE2D_DESC     desc   = {};
    D3D11_TEXTURE2D_DESC     saved  = {};



    CBRA (m_savedFrame != nullptr);

    backRtv->GetResource (&back);
    hr = back.As (&backTex);
    CHRA (hr);

    backTex->GetDesc (&desc);
    m_savedFrame->GetDesc (&saved);

    CBR (saved.Width == desc.Width && saved.Height == desc.Height && saved.Format == desc.Format);

    m_context->CopyResource (backTex.Get(), m_savedFrame.Get());

Error:
    return hr;
}

