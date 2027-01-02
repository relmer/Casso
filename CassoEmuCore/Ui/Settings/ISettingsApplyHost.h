#pragma once

#include "Pch.h"

class MachineKeys;
class ShortcutSet;





////////////////////////////////////////////////////////////////////////////////
//
//  ISettingsApplyHost
//
//  What the Settings window's OK and Cancel logic needs from the running
//  emulator. It has no way to reset, power cycle, or switch the machine.
//  SettingsApplyHost implements it over EmulatorShell, and a test implements
//  it with a fake.
//
////////////////////////////////////////////////////////////////////////////////

class ISettingsApplyHost
{
public:
    virtual ~ISettingsApplyHost() = default;

    virtual HRESULT       ApplyThemeLive       (const std::string & name) = 0;
    virtual HRESULT       ApplyAndPersistTheme (const std::string & name) = 0;
    virtual void          SetCrtMonitorEnabled (bool enabled) = 0;
    virtual void          SetAutoHideDrives    (bool enabled) = 0;
    virtual void          SetSwitchBarShown    (bool shown) = 0;
    virtual void          SetShortcuts         (const ShortcutSet & shortcuts) = 0;
    virtual void          SetMachineKeys       (const MachineKeys & keys) = 0;
    virtual void          PostNotification     (const std::wstring & message) = 0;
    virtual std::wstring  GetAssetBaseDir      () const = 0;
};
