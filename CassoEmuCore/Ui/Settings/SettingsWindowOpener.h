#pragma once

#include "Pch.h"

#include "ISettingsWindows.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsWindowOpener
//
//  What a command for the Settings window or the Machine configuration window
//  does. A window that is open is brought to the front with its edits, and its
//  tab changes only for a command that is for a tab.
//
////////////////////////////////////////////////////////////////////////////////

class SettingsWindowOpener
{
public:
    explicit SettingsWindowOpener (ISettingsWindows & windows) : m_windows (windows) {}

    // Opens the window a menu command is for. False for any other command.
    bool  TryOpenForCommand         (int commandId);

    // The New Profile dialog for a controller, on the Controllers tab.
    void  StartNewControllerProfile (const ControllerUnitKey & unit);

private:
    void  Open                      (PrefsWindow window);

    ISettingsWindows & m_windows;
};
