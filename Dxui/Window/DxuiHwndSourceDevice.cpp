#include "Pch.h"

#include "Window/DxuiHwndSource.h"

#include "Window/DxuiPopupHost.h"


// The time between attempts to create a new device.
static constexpr UINT  s_kDeviceRetryMs = 250;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHwndSource::SetDeviceHooks
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::SetDeviceHooks (std::function<void()> onLost, std::function<void()> onRestored)
{
    DXUI_ASSERT_UI_THREAD();

    m_deviceLostHook     = std::move (onLost);
    m_deviceRestoredHook = std::move (onRestored);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHwndSource::WatchDevice
//
//  Without a watch, the window finds a removed device at its next frame.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::WatchDevice()
{
    HRESULT  hr = S_OK;



    hr = m_deviceWatch.Start (m_device.Get(), m_hwnd);
    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHwndSource::NoteDeviceResult
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::NoteDeviceResult (HRESULT hrResult)
{
    if (EhmIsDeviceLost (hrResult))
    {
        MarkDeviceLost();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHwndSource::MarkDeviceLost
//
//  The device is replaced at the start of the next frame, not here: this can be
//  called from the end of a frame, whose callers use the old resources.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::MarkDeviceLost()
{
    DXUI_ASSERT_UI_THREAD();

    if (m_ownsPaintPump && m_hwnd != nullptr)
    {
        m_isDeviceLost = true;
        InvalidateRect (m_hwnd, nullptr, FALSE);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHwndSource::EnsureDevice
//
//  Returns whether there is a device to draw with. A driver update can take a
//  few seconds, and creating a device fails until it ends. A failure starts a
//  timer that repaints the window for the next attempt. An animated window
//  repaints much more often than that, so the time between attempts is limited.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiHwndSource::EnsureDevice()
{
    HRESULT    hr    = S_OK;
    ULONGLONG  nowMs = GetTickCount64();



    if (m_isDeviceLost && !m_isRecoveringDevice && nowMs >= m_nextDeviceTryMs)
    {
        m_isRecoveringDevice = true;
        hr                   = RecoverDevice();
        m_isRecoveringDevice = false;
        m_isDeviceLost       = FAILED (hr);

        if (m_isDeviceLost)
        {
            m_nextDeviceTryMs = nowMs + s_kDeviceRetryMs;
            ::SetTimer (m_hwnd, s_kDeviceRetryTimerId, s_kDeviceRetryMs, nullptr);
        }
        else
        {
            DEBUGMSG (L"DxuiHwndSource: window %p has a new Direct3D device\n", m_hwnd);
            m_nextDeviceTryMs = 0;
            ::KillTimer (m_hwnd, s_kDeviceRetryTimerId);
        }
    }

    return !m_isDeviceLost;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHwndSource::RecoverDevice
//
//  The new device is created before anything of the old one is released, since
//  layout measures text between frames, and the text renderer can do that with
//  the old device.
//
//  The painter and the text renderer are set up again in place, since controls
//  have pointers to them.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DxuiHwndSource::RecoverDevice()
{
    HRESULT                      hr       = S_OK;
    ComPtr<ID3D11Device>         device;
    ComPtr<ID3D11DeviceContext>  context;
    RECT                         clientPx = {};



    DXUI_ASSERT_UI_THREAD();

    hr = CreateDevice (device, context);
    CHR (hr);

    ReleaseLostDevice();

    m_device  = device;
    m_context = context;

    hr = m_painter->OnDeviceLost();
    CHRA (hr);

    hr = m_painter->OnDeviceRestored (m_device.Get(), m_context.Get());
    CHRA (hr);

    hr = m_textRenderer->OnDeviceLost();
    CHRA (hr);

    hr = m_textRenderer->OnDeviceRestored (m_device.Get());
    CHRA (hr);

    hr = CreateSwapChain (m_lostBufferPx);
    CHRA (hr);

    hr = CreateBackBufferRtv();
    CHRA (hr);

    //  The window can have grown since the device was lost.
    if (GetClientRect (m_hwnd, &clientPx))
    {
        ResizeSwapChain ((UINT) clientPx.right, (UINT) clientPx.bottom);
    }

    WatchDevice();

    if (m_deviceRestoredHook)
    {
        m_deviceRestoredHook();
    }

    for (const std::unique_ptr<DxuiPopupHost> & popup : m_popupPool)
    {
        popup->OnDeviceRestored (m_device.Get(), m_context.Get());
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHwndSource::ReleaseLostDevice
//
//  Everything that refers to the swap chain is released first. The context
//  releases what it has bound only when it is flushed, and Windows doesn't
//  create a second swap chain for the window before that.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiHwndSource::ReleaseLostDevice()
{
    m_deviceWatch.Stop();

    if (m_rtv != nullptr)
    {
        m_lostBufferPx = GetBackBufferSizePx();
    }

    if (m_deviceLostHook)
    {
        m_deviceLostHook();
    }

    for (const std::unique_ptr<DxuiPopupHost> & popup : m_popupPool)
    {
        popup->OnDeviceLost();
    }

    ReleaseBackBufferRtv();
    ReleaseFrameTextures();

    if (m_frameWait != nullptr)
    {
        CloseHandle (m_frameWait);
        m_frameWait = nullptr;
    }

    m_compVisual.Reset();
    m_compTarget.Reset();
    m_compDevice.Reset();
    m_swapChain.Reset();

    if (m_context != nullptr)
    {
        m_context->ClearState();
        m_context->Flush();
    }
}
