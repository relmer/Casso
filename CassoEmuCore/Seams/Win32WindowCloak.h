#pragma once

#include "Pch.h"

#include "Ui/Settings/IWindowCloak.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Win32WindowCloak
//
//  DWMWA_CLOAK on one window.
//
////////////////////////////////////////////////////////////////////////////////

class Win32WindowCloak : public IWindowCloak
{
public:
    explicit Win32WindowCloak (HWND hwnd) : m_hwnd (hwnd) {}

    bool  IsCloaked  () const override { return m_isCloaked; }
    void  SetCloaked (bool isCloaked) override;

private:
    HWND  m_hwnd      = nullptr;
    bool  m_isCloaked = false;
};
