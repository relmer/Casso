#pragma once

#include "Pch.h"

#include "IMachineConfigApplyHost.h"
#include "ISettingsApplyHost.h"


class EmulatorShell;





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsApplyHost
//
//  ISettingsApplyHost and IMachineConfigApplyHost over the running
//  EmulatorShell.
//
////////////////////////////////////////////////////////////////////////////////

class SettingsApplyHost : public ISettingsApplyHost, public IMachineConfigApplyHost
{
public:
    explicit SettingsApplyHost (EmulatorShell & shell) : m_shell (shell) {}

    HRESULT       ApplyMachineState     (const SettingsPanelState & state,
                                         JsonValue                & outCurrentJson,
                                         bool                     & outIsResetQueued) override;

    HRESULT       ApplyThemeLive        (const std::string & name) override;
    HRESULT       ApplyAndPersistTheme  (const std::string & name) override;
    void          SetCrtMonitorEnabled  (bool enabled) override;
    void          SetAutoHideDrives     (bool enabled) override;
    void          SetSwitchBarShown     (bool shown) override;
    void          SetShortcuts          (const ShortcutSet & shortcuts) override;
    void          SetMachineKeys        (const MachineKeys & keys) override;
    void          SetColorModeLive      (int colorMode) override;
    void          SyncPaddleSourceList  () override;
    void          DeleteAutoState       () override;
    void          PostNotification      (const std::wstring & message) override;
    std::wstring  GetCurrentMachineName () const override;
    std::wstring  GetAssetBaseDir       () const override;


private:
    EmulatorShell & m_shell;
};
