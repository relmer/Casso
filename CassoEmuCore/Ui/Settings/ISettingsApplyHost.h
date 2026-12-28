#pragma once

#include "Pch.h"


class JsonValue;
class SettingsPanelState;





////////////////////////////////////////////////////////////////////////////////
//
//  ISettingsApplyHost
//
//  What the Settings OK and Cancel logic needs from the running emulator.
//  SettingsApplyHost implements it over EmulatorShell, and a test implements
//  it with a fake.
//
////////////////////////////////////////////////////////////////////////////////

class ISettingsApplyHost
{
public:
    virtual ~ISettingsApplyHost() = default;

    // Applies the running machine's edits to the emulator. outCurrentJson is
    // the machine's settings to save, and outIsResetQueued is set for an edit
    // that takes a power cycle.
    virtual HRESULT       ApplyMachineState     (const SettingsPanelState & state,
                                                 JsonValue                & outCurrentJson,
                                                 bool                     & outIsResetQueued) = 0;

    virtual HRESULT       ApplyThemeLive        (const std::string & name) = 0;
    virtual HRESULT       ApplyAndPersistTheme  (const std::string & name) = 0;
    virtual void          SetCrtMonitorEnabled  (bool enabled) = 0;
    virtual void          SetAutoHideDrives     (bool enabled) = 0;
    virtual void          SetSwitchBarShown     (bool shown) = 0;
    virtual void          SetColorModeLive      (int colorMode) = 0;
    virtual void          SyncPaddleSourceList  () = 0;
    virtual void          PostNotification      (const std::wstring & message) = 0;
    virtual std::wstring  GetCurrentMachineName () const = 0;
    virtual std::wstring  GetAssetBaseDir       () const = 0;
};
