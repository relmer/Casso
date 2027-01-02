#pragma once

#include "Pch.h"

#include "Ui/Chrome/ChromeBand.h"
#include "Ui/Settings/SettingsMachineCatalog.h"



enum class Apple2EmulationLanguage;
class EmulatorShell;
class EmulatorCommands;
class VolumeFlyout;





////////////////////////////////////////////////////////////////////////////////
//
//  ShellStatusBar
//
//  The status bar along the bottom of the window: the machine, its speed, an
//  Apple ///'s Apple II emulation, the controller, the mouse, the monitor
//  color, the theme, the volume and the zoom, each a cell showing its current
//  value that opens the picker for it. Windowed, it is a docked band under
//  everything else; fullscreen, it slides up with the drive strip, or from
//  the bottom edge alone when there is no strip.
//
////////////////////////////////////////////////////////////////////////////////

class ShellStatusBar
{
public:
    explicit ShellStatusBar (EmulatorShell & shell);

    DxuiToolbar        & GetBar  ()       { return m_bar; }
    const DxuiToolbar  & GetBar  () const { return m_bar; }
    ChromeBand         & GetBand ()       { return m_band; }

    //  Fills the bar from the command table and wires the machine and zoom
    //  pickers to the shell.
    void  Initialize (EmulatorCommands & commands, VolumeFlyout & volume);

    //  Whether the windowed band takes room: the preference, and not in
    //  fullscreen, where the bar slides in over the picture instead.
    bool  IsDocked() const;

    //  Rescans the machines; done once at startup and after a switch.
    void  RefreshMachineList();

    //  Per UI frame: the window's zoom, the running machine, and a new layout
    //  when a cell's value, and so its width, changed.
    void  Sync (const RECT & client);

    //  Fullscreen placement: along the bottom edge, slid up by `progress`,
    //  the drive strip's slide or 1 while the pointer is at the bottom edge
    //  when there is no strip. The strip ends at the bar's top.
    void  PlaceFullscreen (const RECT & client, float progress);
    void  HideFullscreen  ();

    //  Whether the pointer is on the bar or one of its menus is open. While it
    //  is, the fullscreen strip stays up.
    bool  IsHolding (POINT clientPt) const;

private:
    void  Relayout            ();
    void  PickApple2Emulation (Apple2EmulationLanguage language);

    EmulatorShell           & m_shell;
    EmulatorCommands        * m_commands      = nullptr;
    DxuiToolbar               m_bar;
    ChromeBand                m_band;
    SettingsMachineCatalog    m_catalog;
    std::vector<std::string>  m_machineIds;
    std::wstring              m_machineName;
    std::wstring              m_faceKey;
    SIZE                      m_zoomClient    = {};
    int                       m_zoomPercent   = 0;
};
