#include "Pch.h"

#include "SettingsMachineCatalog.h"
#include "Seams/IByteStreamFactory.h"

#include "HardwarePage.h"
#include "ThemePage.h"

#include "../ThemeManager.h"
#include "Shell/EmulatorShell.h"
#include "Ui/Dialogs/DialogDefinition.h"
#include "../../AssetBootstrap.h"
#include "Config/UserConfigStore.h"
#include "Config/IFileSystem.h"
#include "Config/GlobalUserPrefs.h"

#include "Core/MachineConfigSource.h"
#include "Core/MachineScanner.h"
#include "Core/PathResolver.h"

#include "resource.h"
#include "Core/TextEncoding.h"


namespace fs = std::filesystem;





////////////////////////////////////////////////////////////////////////////////
//
//  NarrowMachineName
//
////////////////////////////////////////////////////////////////////////////////

std::string SettingsMachineCatalog::NarrowMachineName (const std::wstring & wideName)
{
    std::string  narrowName;



    narrowName.reserve (wideName.size());
    for (wchar_t c : wideName)
    {
        narrowName.push_back ((char) (unsigned char) c);
    }

    return narrowName;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Bind
//
////////////////////////////////////////////////////////////////////////////////

void SettingsMachineCatalog::Bind (
    EmulatorShell      * emuShell,
    UserConfigStore    * ucs,
    GlobalUserPrefs    * prefs,
    IFileSystem        * fs,
    ThemeManager       * themes,
    SettingsPanelState * state,
    HardwarePage       * machinePage,
    ThemePage          * themePage)
{
    m_emuShell    = emuShell;
    m_ucs         = ucs;
    m_prefs       = prefs;
    m_fs          = fs;
    m_themes      = themes;
    m_state       = state;
    m_machinePage = machinePage;
    m_themePage   = themePage;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadCurrentMachineIntoState
//
//  Re-snapshot the active machine's default JSON + user JSON into
//  the panel state so the panel always reflects whatever the shell
//  is presently emulating. Failures fall back silently to the prior
//  state (the panel still opens).
//
////////////////////////////////////////////////////////////////////////////////

void SettingsMachineCatalog::LoadCurrentMachineIntoState()
{
    std::wstring                        machineNameW;
    std::string                         machineName;
    std::vector<std::filesystem::path>  searchPaths;
    std::filesystem::path               rel;
    std::filesystem::path               configPath;
    std::string                         jsonText;
    JsonValue                           defaultJson;
    JsonValue                           mergedJson;
    JsonParseError                      parseErr;
    HRESULT                             hr = S_OK;



    // A load pipeline: each stage needs the one before it, and any stage that
    // comes up empty leaves the panel showing the prior snapshot rather than
    // half-updated state.
    bool  ok = (m_emuShell != nullptr && m_ucs != nullptr && m_fs != nullptr && m_state != nullptr);

    if (ok)
    {
        machineNameW = m_emuShell->GetCurrentMachineName();
        machineName  = NarrowMachineName (machineNameW);
        ok           = !machineName.empty();
    }

    if (ok)
    {
        searchPaths = PathResolver::BuildSearchPaths (PathResolver::GetExecutableDirectory(),
                                                      PathResolver::GetWorkingDirectory());
        rel         = std::filesystem::path ("Machines") / machineName / (machineName + ".json");
        configPath  = PathResolver::FindFile (searchPaths, rel);
        ok          = !configPath.empty();
    }

    if (ok)
    {
        hr = MachineConfigSource::ReadConfigText (GetModuleHandleW (nullptr), machineNameW, configPath, jsonText);
        ok = SUCCEEDED (hr);
    }

    if (ok)
    {
        hr = JsonParser::Parse (jsonText, defaultJson, parseErr);
        ok = SUCCEEDED (hr);
    }

    if (ok)
    {
        // The user layer is optional -- a machine with no saved overrides (or
        // an unreadable ones file) still shows its shipped defaults.
        hr = m_ucs->Load (machineName, defaultJson, *m_fs, mergedJson);
        if (FAILED (hr))
        {
            mergedJson = defaultJson;
        }

        hr = m_state->LoadFromMachine (machineName, defaultJson, mergedJson);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PopulateMachineList
//
//  Scans the search paths for machine configs and fills the machine dropdown.
//
//  Machines are DISCOVERED on disk rather than hard-coded, but only those this
//  build has an embedded config for are listed -- and the same
//  search paths are used as everywhere else, so a development tree's machines
//  are found the same way an installed layout's are.
//
//  Display names come from each config's own field, falling back to the file
//  name, so a machine ships its own presentation and an incomplete config
//  still lists as something.
//
//  The final fallback matters most: if the scan finds NOTHING but a machine is
//  running, that machine is inserted so the dropdown shows what is actually
//  loaded. An empty list on a working emulator reads as a broken dialog, and
//  it would also make the current machine unselectable.
//
//  The active index is captured during the same pass, so no second search is
//  needed to pre-select the running machine.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsMachineCatalog::PopulateMachineList()
{
    std::vector<std::string>   machineIds;
    std::vector<std::wstring>  displayNames;
    std::vector<std::wstring>  comPorts;
    int                        activeIndex = -1;



    if (m_emuShell == nullptr || m_machinePage == nullptr)
    {
        return;
    }

    GetMachineList (machineIds, displayNames, activeIndex);

    m_machinePage->SetMachineList (std::move (machineIds), std::move (displayNames), activeIndex);

    // The COM ports a //c serial port can connect to, as the PC has them now.
    if (m_emuShell->GetStreamFactory() != nullptr)
    {
        HRESULT  hr = m_emuShell->GetStreamFactory()->ListComPorts (comPorts);

        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    m_machinePage->SetComPorts (std::move (comPorts));
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetMachineList
//
//  The machines Casso can run, by id and display name, and the row of the
//  running one; -1 when it is not in the list. With no machine found, the
//  running machine alone.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsMachineCatalog::GetMachineList (
    std::vector<std::string>   & outIds,
    std::vector<std::wstring>  & outDisplayNames,
    int                        & outActiveIndex) const
{
    std::vector<std::filesystem::path>  searchPaths;
    std::vector<MachineInfo>            machinesInfo;
    std::string                         activeMachine;
    int                                 i             = 0;



    outIds.clear();
    outDisplayNames.clear();
    outActiveIndex = -1;

    if (m_emuShell == nullptr)
    {
        return;
    }

    activeMachine = NarrowMachineName (m_emuShell->GetCurrentMachineName());
    searchPaths  = PathResolver::BuildSearchPaths (PathResolver::GetExecutableDirectory(),
                                                   PathResolver::GetWorkingDirectory());
    machinesInfo = MachineScanner::Scan (searchPaths,
                                         MachineScanner::ListDirectory,
                                         MachineScanner::ReadFile,
                                         [this, &activeMachine] (const std::wstring & name)
    {
        bool  isActive = NarrowMachineName (name) == activeMachine;

        return AssetBootstrap::IsMachineListed (name, isActive || (m_prefs != nullptr && m_prefs->showExperimentalMachines));
    });

    for (const MachineInfo & info : machinesInfo)
    {
        std::string  machineId   = NarrowMachineName (info.fileName);
        std::wstring displayName = info.displayName.empty() ? std::wstring (info.fileName) : info.displayName;

        if (machineId == activeMachine)
        {
            outActiveIndex = i;
        }

        outIds.push_back          (machineId);
        outDisplayNames.push_back (std::move (displayName));
        i++;
    }

    if (outIds.empty() && !activeMachine.empty())
    {
        outIds.push_back          (activeMachine);
        outDisplayNames.push_back (TextEncoding::NarrowToWide (activeMachine));
        outActiveIndex = 0;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PopulateThemeList
//
//  Walks the ThemeManager's discovered themes, builds parallel id +
//  display-name vectors, and hands them to the theme page so the user
//  can pick from the live catalog rather than a hardcoded list.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsMachineCatalog::PopulateThemeList()
{
    std::vector<std::string>   themeIds;
    std::vector<std::wstring>  displayNames;
    std::string                activeName;
    int                        activeIndex = -1;
    int                        i           = 0;



    if (m_themes == nullptr || m_themePage == nullptr)
    {
        return;
    }

    activeName = m_themes->GetActiveThemeName();

    for (const LoadedTheme & t : m_themes->GetAvailableThemes())
    {
        if (t.name == activeName)
        {
            activeIndex = i;
        }

        themeIds.push_back (t.name);
        displayNames.emplace_back (t.name.begin(), t.name.end());
        i++;
    }

    if (themeIds.empty() && !activeName.empty())
    {
        themeIds.push_back (activeName);
        displayNames.emplace_back (activeName.begin(), activeName.end());
        activeIndex = 0;
    }

    m_themePage->SetThemes (std::move (themeIds), std::move (displayNames), activeIndex);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DoMachineSelect
//
//  Pre-flights ROM + Disk II audio for the target machine via
//  AssetBootstrap (which may surface modal download dialogs), then
//  posts IDM_FILE_OPEN with the new machine name to the emulator
//  shell's command queue. On user-cancel (Exit) or bootstrap failure
//  nothing is posted, so the active machine is left alone. Every
//  outcome is resolved here (including the failure dialog), which is
//  why there is nothing to return -- both callers used to discard the
//  old bool.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsMachineCatalog::DoMachineSelect (const std::string & machineName)
{
    HRESULT                hr             = S_OK;
    std::vector<fs::path>  searchPaths;
    fs::path               assetBaseDir;
    std::string            bootstrapError;
    bool                   userExited     = false;
    bool                   selected       = false;
    HINSTANCE              hInstance      = (HINSTANCE) GetModuleHandleW (nullptr);
    std::wstring           wideName       = TextEncoding::NarrowToWide (std::string (machineName));
    HWND              hwndParent  = (m_emuShell != nullptr && m_emuShell->m_hwnd != nullptr)
                                        ? m_emuShell->m_hwnd
                                        : GetActiveWindow();



    selected = (m_emuShell != nullptr && !machineName.empty());

    if (selected)
    {
        // Pre-flight: ensure ROMs and (if applicable) Disk II audio for
        // the target machine exist on disk before asking
        // MachineManager::SwitchMachine to load the config. Without this,
        // picking an uninstalled machine throws a "ROM file not found"
        // error dialog. Mirrors the unified startup flow in Main.cpp.
        searchPaths  = PathResolver::BuildSearchPaths (PathResolver::GetExecutableDirectory(),
                                                       PathResolver::GetWorkingDirectory());
        assetBaseDir = AssetBootstrap::GetAssetBaseDirectory();

        {
            bool          hasDisk            = false;
            std::string   hasDiskErr;
            HRESULT       hrHasDisk          = AssetBootstrap::HasDiskController (hInstance, wideName,
                                                                                  hasDisk, hasDiskErr);
            IGNORE_RETURN_VALUE (hrHasDisk, S_OK);

            // Switch-machine flow: never auto-download a boot disk -- the
            // user explicitly picks the disk via File menu / settings.
            hr = AssetBootstrap::RunStartupDownloader (hInstance, wideName, hwndParent,
                                                       searchPaths, assetBaseDir, hasDisk,
                                                       *m_prefs, userExited, bootstrapError);

            // Audio consent may have been updated; flush prefs regardless.
            if (m_ucs != nullptr && m_fs != nullptr)
            {
                HRESULT  hrSave = m_ucs->SaveAll (*m_prefs, *m_fs);
                IGNORE_RETURN_VALUE (hrSave, S_OK);
            }
        }

        // User chose Exit; leave the active machine alone. Silent -- they
        // already know they backed out.
        selected = !userExited;

        if (selected && FAILED (hr))
        {
            DialogDefinition  def;

            std::wstring     wErr = TextEncoding::NarrowToWide (bootstrapError);
            def = {};

            def.title = L"Casso";
            def.icon  = DialogIcon::Error;
            def.body.push_back ({ std::format (L"Asset download failed:\n{}", wErr), false, L"" });
            def.buttons.push_back ({ L"OK", 0, true, true });
            (void) m_emuShell->ShowModalDialog (def);
            selected = false;
        }
    }

    if (selected)
    {
        // SwitchMachine mutates CPU/bus/device state and MUST run on the
        // CPU thread (same as the File > Open Machine menu path). Posting
        // IDM_FILE_OPEN routes through CpuManager's command queue so the
        // teardown/recreate happens between CPU frames with no UI/CPU
        // race. Caller is expected to hide the panel before any subsequent
        // re-open.
        m_emuShell->ReconcileCards (TextEncoding::NarrowToWide (std::string (machineName)));
        m_emuShell->PromptToReplaceAutoState();
        m_emuShell->RequestSwitchMachine (machineName);
    }
}
