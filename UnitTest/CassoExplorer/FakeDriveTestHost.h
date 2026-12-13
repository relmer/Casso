#pragma once

#include "Pch.h"

#include "CassoExplorer/Window/IDriveTestHost.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FakeDriveTestHost
//
//  A drive test page's window with no HWND: a panel for its controls, a
//  scale of 1, and a count of the calls to Invalidate.
//
////////////////////////////////////////////////////////////////////////////////

class FakeDriveTestHost : public IDriveTestHost
{
public:
    DxuiPanel      panel;
    DxuiDpiScaler  scaler;
    int            invalidates = 0;


    HWND                    GetHwnd       () const override { return nullptr; }
    DxuiPanel             & GetChildPanel ()       override { return panel; }
    DxuiHwndSource        * GetPopupHost  () const override { return nullptr; }
    const DxuiDpiScaler   & GetScaler     () const override { return scaler; }
    void                    Invalidate    ()       override { invalidates++; }
};
