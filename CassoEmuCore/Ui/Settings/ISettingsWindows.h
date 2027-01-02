#pragma once

#include "Pch.h"

#include "MachineConfigTab.h"
#include "SettingsTab.h"

struct ControllerUnitKey;
enum class PrefsWindow;





////////////////////////////////////////////////////////////////////////////////
//
//  ISettingsWindows
//
//  The Settings and Machine configuration windows as SettingsWindowOpener
//  opens them. ShellSettings implements it.
//
////////////////////////////////////////////////////////////////////////////////

class ISettingsWindows
{
public:
    virtual ~ISettingsWindows() = default;

    virtual bool  IsWindowOpen           (PrefsWindow window) const        = 0;
    virtual void  OpenNewWindow          (PrefsWindow window)              = 0;
    virtual void  BringToFront           (PrefsWindow window)              = 0;

    // For an open Settings window.
    virtual void  SelectSettingsTab      (SettingsTab tab)                 = 0;

    // For an open Machine configuration window.
    virtual void  SelectMachineConfigTab (MachineConfigTab tab)            = 0;
    virtual void  StartNewProfile        (const ControllerUnitKey & unit)  = 0;
};
