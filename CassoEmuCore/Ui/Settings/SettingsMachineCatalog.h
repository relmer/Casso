#pragma once

#include "Pch.h"

#include "Ui/Settings/IMachineSettingsSource.h"

class EmulatorShell;
class UserConfigStore;
class IFileSystem;
class JsonValue;
class ThemeManager;
class HardwarePage;
class ThemePage;
struct GlobalUserPrefs;
class SettingsPanelState;





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsMachineCatalog
//
//  Off-disk Machine + Theme catalog plumbing for the Settings panel.
//  Loads a machine's JSON for SettingsMachineStages, populates
//  the Machine / Theme dropdown widgets, and -- on commit -- runs the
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

class SettingsMachineCatalog : public IMachineSettingsSource
{
public:
    void  Bind (EmulatorShell      * emuShell,
                UserConfigStore    * ucs,
                GlobalUserPrefs    * prefs,
                IFileSystem        * fs,
                ThemeManager       * themes,
                SettingsPanelState * state,
                HardwarePage       * machinePage,
                ThemePage          * themePage);

    HRESULT  LoadMachineSettings (const std::string & machineId,
                                  JsonValue         & outDefaultJson,
                                  JsonValue         & outMergedJson) override;

    void  PopulateMachineList         ();
    void  GetMachineList              (std::vector<std::string>   & outIds,
                                       std::vector<std::wstring>  & outDisplayNames,
                                       int                        & outActiveIndex) const;
    void  PopulateThemeList           ();

    // Runs the asset bootstrap flow then posts IDM_FILE_OPEN with the
    // selected machine name. If the user cancels the bootstrap dialog
    // nothing is posted and the active machine is left alone.
    void  DoMachineSelect             (const std::string & machineName);


private:
    static std::string  NarrowMachineName (const std::wstring & wideName);

    EmulatorShell      * m_emuShell    = nullptr;
    UserConfigStore    * m_ucs         = nullptr;
    GlobalUserPrefs    * m_prefs       = nullptr;
    IFileSystem        * m_fs          = nullptr;
    ThemeManager       * m_themes      = nullptr;
    SettingsPanelState * m_state       = nullptr;
    HardwarePage       * m_machinePage = nullptr;
    ThemePage          * m_themePage   = nullptr;
};
