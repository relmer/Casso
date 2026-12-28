#pragma once

#include "Pch.h"

#include "Ui/Settings/IMachineSettingsSource.h"
#include "Ui/Settings/IMachineSwitcher.h"

class EmulatorShell;
class UserConfigStore;
class IFileSystem;
class JsonValue;
class HardwarePage;
struct GlobalUserPrefs;
class SettingsPanelState;





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsMachineCatalog
//
//  Off-disk machine catalog plumbing for Machine configuration.
//  Loads a machine's JSON for SettingsMachineStages, populates
//  the Machine dropdown, and -- on commit -- runs the
//  asset bootstrap flow (ROM + Disk II audio download) before posting
//  the IDM_FILE_OPEN switch-machine command back to the emulator
//  shell.
//
//  All file / asset I/O lives here so SettingsPanel can stay focused
//  on widget plumbing and apply / cancel orchestration. Construct
//  empty, then Bind() once the panel's dependency pointers are wired
//  during Initialize.
//
////////////////////////////////////////////////////////////////////////////////

class SettingsMachineCatalog : public IMachineSettingsSource, public IMachineSwitcher
{
public:
    void  Bind (EmulatorShell      * emuShell,
                UserConfigStore    * ucs,
                GlobalUserPrefs    * prefs,
                IFileSystem        * fs,
                SettingsPanelState * state,
                HardwarePage       * machinePage);

    HRESULT  LoadMachineSettings (const std::string & machineId,
                                  JsonValue         & outDefaultJson,
                                  JsonValue         & outMergedJson) override;

    void  PopulateMachineList         ();
    void  GetMachineList              (std::vector<std::string>   & outIds,
                                       std::vector<std::wstring>  & outDisplayNames,
                                       int                        & outActiveIndex) const;

    // Runs the asset bootstrap flow then posts IDM_FILE_OPEN with the
    // selected machine name. If the user cancels the bootstrap dialog
    // nothing is posted and the active machine is left alone.
    void  DoMachineSelect             (const std::string & machineName) override;


private:
    static std::string  NarrowMachineName (const std::wstring & wideName);

    EmulatorShell      * m_emuShell    = nullptr;
    UserConfigStore    * m_ucs         = nullptr;
    GlobalUserPrefs    * m_prefs       = nullptr;
    IFileSystem        * m_fs          = nullptr;
    SettingsPanelState * m_state       = nullptr;
    HardwarePage       * m_machinePage = nullptr;
};
