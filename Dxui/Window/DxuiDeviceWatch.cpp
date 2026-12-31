#include "Pch.h"

#include "Window/DxuiDeviceWatch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiDeviceWatch::GetMessageId
//
////////////////////////////////////////////////////////////////////////////////

UINT DxuiDeviceWatch::GetMessageId()
{
    static const UINT  s_id = RegisterWindowMessageW (L"DxuiDeviceRemoved");



    return s_id;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiDeviceWatch::Start
//
//  Fails on a Windows version without ID3D11Device4. The window then finds a
//  removed device at its next frame.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DxuiDeviceWatch::Start (ID3D11Device * device, HWND hwnd)
{
    HRESULT  hr        = S_OK;
    BOOL     isWaiting = FALSE;



    Stop();

    CBRAEx (device != nullptr, E_INVALIDARG);
    CBRAEx (hwnd   != nullptr, E_INVALIDARG);

    m_hwnd   = hwnd;
    m_serial = s_nextSerial.fetch_add (1);

    hr = device->QueryInterface (IID_PPV_ARGS (m_device.GetAddressOf()));
    CHR (hr);

    m_event = CreateEventW (nullptr, FALSE, FALSE, nullptr);
    CWRA (m_event);

    //  The wait is registered first, since the event is set at once for a
    //  device that is already removed.
    isWaiting = RegisterWaitForSingleObject (&m_wait, m_event, &DxuiDeviceWatch::s_OnRemoved, this, INFINITE, WT_EXECUTEONLYONCE);
    CWRA (isWaiting);

    hr = m_device->RegisterDeviceRemovedEvent (m_event, &m_cookie);
    CHRA (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiDeviceWatch::Stop
//
//  Blocks until a callback that is running returns, so the callback never uses
//  a watch that is gone. The callback only posts a message, so the wait is
//  short. The serial stays, since the message can already be in the queue.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiDeviceWatch::Stop()
{
    if (m_wait != nullptr)
    {
        (void) UnregisterWaitEx (m_wait, INVALID_HANDLE_VALUE);
        m_wait = nullptr;
    }

    if (m_device != nullptr && m_cookie != 0)
    {
        m_device->UnregisterDeviceRemoved (m_cookie);
    }

    if (m_event != nullptr)
    {
        CloseHandle (m_event);
        m_event = nullptr;
    }

    m_cookie = 0;
    m_device.Reset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiDeviceWatch::IsRemovedMessage
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiDeviceWatch::IsRemovedMessage (UINT msg, WPARAM serial) const
{
    return m_serial != 0 && serial == m_serial && msg == GetMessageId();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiDeviceWatch::s_OnRemoved
//
//  Runs on a thread pool thread.
//
////////////////////////////////////////////////////////////////////////////////

void CALLBACK DxuiDeviceWatch::s_OnRemoved (void * context, BOOLEAN)
{
    const DxuiDeviceWatch  * watch    = static_cast<const DxuiDeviceWatch *> (context);
    BOOL                     isPosted = FALSE;



    isPosted = PostMessageW (watch->m_hwnd, GetMessageId(), watch->m_serial, 0);
    IGNORE_RETURN_VALUE (isPosted, FALSE);
}
