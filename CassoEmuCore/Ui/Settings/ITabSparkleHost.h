#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ITabSparkleHost
//
//  The tab strip SettingsTabSparkle draws over. MachineConfigSheet implements
//  it. A page index is a registration index, as DxuiPropertySheet uses it.
//
////////////////////////////////////////////////////////////////////////////////

class ITabSparkleHost
{
public:
    virtual ~ITabSparkleHost() = default;

    // True when a page's tab is hidden or selected, which ends its sparkle.
    virtual bool                       IsTabHiddenOrOpen (int pageIndex) const = 0;

    // A page's tab as last laid out, or null while the page has no tab.
    virtual const DxuiTabStrip::Tab *  FindSparklingTab  (int pageIndex) const = 0;

    virtual UINT                       GetSparkleDpi     () const = 0;

    // Called as a sparkle starts, so the sheet's tick can speed up for it.
    virtual void                       OnSparkleStarted  () = 0;
};
