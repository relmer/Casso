#include "Pch.h"

#include "Seams/Win32WindowCloak.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SetCloaked
//
////////////////////////////////////////////////////////////////////////////////

void Win32WindowCloak::SetCloaked (bool isCloaked)
{
    HRESULT  hr    = S_OK;
    BOOL     value = isCloaked ? TRUE : FALSE;



    BAIL_OUT_IF (m_hwnd == nullptr || m_isCloaked == isCloaked, S_OK);

    hr = DwmSetWindowAttribute (m_hwnd, DWMWA_CLOAK, &value, sizeof (value));
    CHRA (hr);

    m_isCloaked = isCloaked;

Error:
    return;
}
