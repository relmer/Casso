#include "Pch.h"

#include "SettingsWindowOpener.h"

#include "Config/GlobalUserPrefs.h"
#include "Controllers/ControllerTypes.h"
#include "resource.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TryOpenForCommand
//
////////////////////////////////////////////////////////////////////////////////

bool SettingsWindowOpener::TryOpenForCommand (int commandId)
{
    PrefsWindow       window    = PrefsWindow::MachineConfig;
    MachineConfigTab  tab       = MachineConfigTab::None;
    SettingsTab       settings  = SettingsTab::None;
    bool              isHandled = true;



    switch (commandId)
    {
        case IDM_VIEW_SETTINGS:             window    = PrefsWindow::Settings;         break;
        case IDM_HELP_KEYMAP:
            window   = PrefsWindow::Settings;
            settings = SettingsTab::KeyboardMachineKeys;
            break;
        case IDM_MACHINE_CONFIGURATION:                                                break;
        case IDM_VIEW_CONTROLLER_SETTINGS:  tab       = MachineConfigTab::Controllers; break;
        case IDM_VIEW_CRT_SETTINGS:         tab       = MachineConfigTab::CrtEffects;  break;
        default:                            isHandled = false;                         break;
    }

    if (isHandled)
    {
        Open (window);
    }

    if (isHandled && tab != MachineConfigTab::None)
    {
        m_windows.SelectMachineConfigTab (tab);
    }

    if (settings != SettingsTab::None)
    {
        m_windows.SelectSettingsTab (settings);
    }

    return isHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StartNewControllerProfile
//
//  SelectMachineConfigTab is not called, because it puts player one's
//  controller on the Controllers tab. StartNewProfile selects the tab for the
//  controller given.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsWindowOpener::StartNewControllerProfile (const ControllerUnitKey & unit)
{
    Open (PrefsWindow::MachineConfig);

    m_windows.StartNewProfile (unit);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Open
//
////////////////////////////////////////////////////////////////////////////////

void SettingsWindowOpener::Open (PrefsWindow window)
{
    if (m_windows.IsWindowOpen (window))
    {
        m_windows.BringToFront (window);
    }
    else
    {
        m_windows.OpenNewWindow (window);
    }
}
