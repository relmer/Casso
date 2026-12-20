#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsDetailGroup
//
//  The selected row's options on a page with a row list, which Tab walks
//  through as a whole right after the row's control.
//
////////////////////////////////////////////////////////////////////////////////

class SettingsDetailGroup : public DxuiPanel
{
public:
    bool  IsTabGroup       () const override { return true; }
    RECT  GetTabGroupPlace () const override { return m_place; }
    void  SetPlace         (const RECT & place) { m_place = place; }

private:
    RECT  m_place = {};
};
