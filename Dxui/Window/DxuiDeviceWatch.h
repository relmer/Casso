#pragma once





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiDeviceWatch
//
//  Posts a message to a window when the system removes or resets its Direct3D
//  device, as a driver update does. A failed Present indicates the same thing,
//  but only to a window that is drawing. An idle one would be blank until the
//  next time it drew.
//
//  Each Start has a new serial number, and the message contains it, so a
//  message about a device that was already replaced is ignored.
//
////////////////////////////////////////////////////////////////////////////////

class DxuiDeviceWatch
{
public:
    DxuiDeviceWatch  () = default;
    ~DxuiDeviceWatch () { Stop(); }

    DxuiDeviceWatch             (const DxuiDeviceWatch &) = delete;
    DxuiDeviceWatch & operator= (const DxuiDeviceWatch &) = delete;

    HRESULT  Start            (ID3D11Device * device, HWND hwnd);
    void     Stop             ();
    bool     IsRemovedMessage (UINT msg, WPARAM serial) const;

    static UINT  GetMessageId ();

private:
    static void CALLBACK  s_OnRemoved (void * context, BOOLEAN isTimeout);

    static inline std::atomic<WPARAM>  s_nextSerial { 1 };

    ComPtr<ID3D11Device4>  m_device;
    HWND                   m_hwnd   = nullptr;
    HANDLE                 m_event  = nullptr;
    HANDLE                 m_wait   = nullptr;
    DWORD                  m_cookie = 0;
    WPARAM                 m_serial = 0;
};
