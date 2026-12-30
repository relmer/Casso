#include "Pch.h"

#include "Core/ThreadName.h"

#include "AssetBootstrap.h"
#include "CommandLineParser.h"
#include "Core/TextEncoding.h"
#include "Core/UnicodeSymbols.h"
#include "Config/GlobalUserPrefs.h"
#include "Config/UserConfigStore.h"
#include "Config/LaunchPlacement.h"
#include "Config/MachinePickerModel.h"
#include "Ui/Dialogs/MachinePickerDialog.h"
#include "Config/StockMachines.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Seams/Win32DiskFileIo.h"
#include "Config/Win32FileSystem.h"
#include "Core/MachineConfig.h"
#include "Core/JsonParser.h"
#include "Core/JsonWriter.h"
#include "Core/PathResolver.h"
#include "Config/DiskSettings.h"
#include "Shell/AutoStatePolicy.h"
#include "Shell/CardReconciler.h"
#include "Shell/EmulatorShell.h"
#include "Shell/MachineStateFile.h"
#include "Ui/DriveWidgetState.h"
#include "Shell/Components/ShellUpdater.h"
#include "Core/MachineConfigSource.h"
#include "Core/MachineScanner.h"
#include "Shell/DiskMru.h"
#include "CassoExplorer/Model/KnownFolderStore.h"
#include "CassoExplorer/Picker/StartupDiskPicker.h"
#include "Machines/MachineDefinitions.h"
#include "Machines/Apple2/Common/CharacterRomData.h"
#include "Shell/BootDriveRule.h"
#include "Shell/Layout/DriveLabel.h"
#include "Ui/Settings/SettingsPanelState.h"
#include "Ui/Chrome/CassoTheme.h"
#include "Ui/Dialogs/CommandLineHelpDialog.h"
#include "Shell/Components/ShellDisks.h"
#include "Shell/Components/ShellWindow.h"
#include "resource.h"
#include "Seams/Win32FirewallHelper.h"
#include "Seams/Win32ProcessLauncher.h"
#include "CassoExplorer/Model/LaunchCommand.h"
#include "Machines/MachineDefinition.h"
#include "Machines/Apple2/Common/Disk2Controller.h"

#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "dbghelp.lib")





////////////////////////////////////////////////////////////////////////////////
//
//  ParseCommandLine
//
//  Reads the GUI shell's few command-line options: which machine to boot,
//  disks to mount, and the CPU trace ring size.
//
//  THE GRAMMAR LIVES IN CORE, shared with CassoCli, so both prefixes work at
//  both executables and CassoCli's help can write these flags with whichever
//  prefix its reader asked for. A hand-rolled loop here used to compare wide
//  literals, took only the `--` form for everything but `--trace`, and could
//  not be reached by a test. Everything this function still does is the
//  platform edge: the wide-to-narrow conversion, and one Windows quirk.
//
//  THE QUIRK IS AN EMPTY COMMAND LINE. Given nothing, CommandLineToArgvW hands
//  back the path of the running executable -- unquoted, so an install under
//  `C:\Program Files` comes back as the TWO arguments `C:\Program` and
//  `Files\...\Casso.exe`. Afterwards that is indistinguishable from arguments a
//  person typed. It cost nothing while an unrecognized argument was dropped;
//  now that one is refused, an ordinary double-click would open a dialog
//  complaining about an argument nobody passed and start no emulator. So the
//  empty line is answered here, before Windows gets a chance to fill it in.
//  Measured, not assumed: `argc` comes back 2 for an empty string, and 1 with
//  an empty argument for a line of only spaces.
//
//  The conversion goes through the process's narrow code page, not UTF-8:
//  TextEncoding::WideToNarrow says why, and why that heals itself if the
//  process code page ever becomes UTF-8.
//
////////////////////////////////////////////////////////////////////////////////

static HRESULT ParseCommandLine (
    LPWSTR                                lpCmdLine,
    CommandLineOptions::EmulatorOptions & outParsed)
{
    HRESULT                   hr      = S_OK;
    int                       argc    = 0;
    LPWSTR                  * argv    = nullptr;
    const wchar_t           * scan    = lpCmdLine;
    std::vector<std::string>  narrow;
    std::vector<char *>       pointers;
    bool                      hasArgs = false;



    outParsed = CommandLineOptions::EmulatorOptions();

    for (; scan != nullptr && *scan != L'\0'; scan++)
    {
        if (!iswspace (*scan))
        {
            hasArgs = true;
            break;
        }
    }

    BAIL_OUT_IF (!hasArgs, S_OK);

    argv = CommandLineToArgvW (lpCmdLine, &argc);
    CWRA (argv);

    for (int i = 0; i < argc; i++)
    {
        narrow.push_back (TextEncoding::WideToNarrow (argv[i]));
    }

    for (std::string & arg : narrow)
    {
        pointers.push_back (arg.data());
    }

    outParsed = CommandLineParser::ParseEmulator ((int) pointers.size(), pointers.data());

    LocalFree (argv);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OpenInCassoExplorer
//
//  The installed package declares the disk image types for Casso alone, so
//  its Open in Casso Explorer command starts Casso with --explore, and Casso
//  starts the Casso Explorer beside it on the image and exits.
//
////////////////////////////////////////////////////////////////////////////////

static HRESULT OpenInCassoExplorer (const std::string & image)
{
    HRESULT               hr               = S_OK;
    wchar_t               module[MAX_PATH] = {};
    DWORD                 length           = GetModuleFileNameW (nullptr, module, MAX_PATH);
    Win32ProcessLauncher  launcher;
    std::wstring          exe;



    CBR (length != 0 && length < MAX_PATH);

    exe = LaunchCommand::GetSiblingPath (fs::path (module).parent_path().wstring(), LaunchCommand::kCassoExplorerExe);

    hr = launcher.Launch (exe, LaunchCommand::QuoteArgument (TextEncoding::NarrowToWide (image)));
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShowCommandLineDialog
//
//  The command-line help dialog, with the refusal above the options when
//  there is one.
//
//  IT RUNS BEFORE ANYTHING ELSE OF STARTUP, which is why it loads the theme
//  itself rather than taking one. Nothing has read preferences yet at this
//  point and no window exists; GlobalUserPrefs::Load only reads, so a command
//  line refused on the way in cannot disturb what is stored. A theme that
//  cannot be read falls back to the same default CassoTheme::MakeByName gives
//  every other caller.
//
//  THE TEXT IS BUILT IN CORE, from the parser's option table, by
//  CommandLineHelpDialog::MakeContent. This function loads the logo from the
//  module and shows the dialog.
//
////////////////////////////////////////////////////////////////////////////////

static void ShowCommandLineDialog (HINSTANCE hInstance, const CommandLineOptions::EmulatorOptions & parsed)
{
    constexpr int                  kLogoSourcePx = 256;
    GlobalUserPrefs                prefs;
    Win32FileSystem                fsPrefs;
    HRESULT                        hrPrefs = prefs.Load (AssetBootstrap::GetAssetBaseDirectory().wstring(),
                                                         fsPrefs);
    bool                           refused = parsed.verdict
                                          == CommandLineOptions::EmulatorOptions::Verdict::Refused;
    CommandLineHelpPanel::Content  content = CommandLineHelpDialog::MakeContent (parsed.flagPrefix,
                                                                                 refused ? parsed.refusalMessage : std::string());
    HRESULT                        hr      = S_OK;
    CassoTheme                     theme;



    IGNORE_RETURN_VALUE (hrPrefs, S_OK);

    theme = CassoTheme::MakeByName (prefs.activeTheme);

    //  A logo that cannot be loaded leaves the dialog without one.
    hr = ShellWindow::LoadIconAsPremulBgra (hInstance, IDI_CASSO_PHOTOREAL, kLogoSourcePx,
                                            content.logoPixels, content.logoWidth, content.logoHeight);
    IGNORE_RETURN_VALUE (hr, S_OK);

    hr = CommandLineHelpDialog::Show (hInstance, &theme, content);
    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ToShellPath
//
//  A command line path, in UTF-8, as the narrow path the shell mounts.
//
////////////////////////////////////////////////////////////////////////////////

static string ToShellPath (const string & utf8Path)
{
    return fs::path (TextEncoding::NarrowToWide (utf8Path)).string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetFloppyDriveCount
//
//  The slot 6 drives a machine has: the Apple ///'s built-in drive and its
//  external drives, and two on an Apple II.
//
////////////////////////////////////////////////////////////////////////////////

static int GetFloppyDriveCount (const MachineConfig & config)
{
    const MachineDefinition  * definition = MachineDefinitions::Find (config.machineId);



    return (definition != nullptr && definition->hasBankedMemory) ? 1 + config.externalDrives : Disk2Controller::kDriveCount;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsResumingAutoState
//
//  Whether the shell resumes the machine's automatic state at startup, by the
//  rule EmulatorShell::ResumeAutoState applies. That machine starts with the
//  disks in its state, so it skips the boot-disk picker. A state in a format
//  older than the oldest that loads is deleted here. With that state or one that
//  can't be read, the machine starts cold and the picker appears.
//
////////////////////////////////////////////////////////////////////////////////

static bool IsResumingAutoState (const wstring & machineName, bool hasCommandLineMedia)
{
    GlobalUserPrefs       prefs;
    Win32FileSystem       fsIo;
    std::error_code       ec;
    HRESULT               hr       = prefs.Load (AssetBootstrap::GetAssetBaseDirectory().wstring(), fsIo);
    fs::path              path     = AutoStatePolicy::GetAutoStatePath (AssetBootstrap::GetStateDirectory(), machineName);
    bool                  hasState = fs::exists (path, ec);
    std::string           text;
    MachineStateContents  contents;
    MachineStateError     error;



    IGNORE_RETURN_VALUE (hr, S_OK);

    hr = hasState ? fsIo.ReadAllText (path.wstring(), text) : E_FAIL;

    if (SUCCEEDED (hr))
    {
        hr = MachineStateFile::Parse (std::vector<Byte> (text.begin(), text.end()), contents, error);

        if (AutoStatePolicy::ShouldDeleteUnresumed (hr))
        {
            hasState = !fs::remove (path, ec);
        }
    }

    //  The shell reports a state that can't load, and the machine starts cold.
    hasState = hasState && SUCCEEDED (hr);

    return AutoStatePolicy::ShouldResumeAtStartup (prefs.autoSaveMachineState, hasCommandLineMedia, hasState);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReconcileCards
//
//  CardReconciler::RunForMachine for the machine starting up, before its
//  config loads. Its dialog has no owner yet.
//
////////////////////////////////////////////////////////////////////////////////

static HRESULT ReconcileCards (
    HINSTANCE          hInstance,
    const wstring    & machineName,
    const fs::path   & configPath)
{
    HRESULT          hr        = S_OK;
    GlobalUserPrefs  prefs;
    Win32FileSystem  fsIo;
    wstring          assetBase = AssetBootstrap::GetAssetBaseDirectory().wstring();
    UserConfigStore  store (assetBase);
    CassoTheme       theme;
    string           text;
    JsonValue        defaultJson;
    JsonParseError   parseErr;
    HRESULT          hrPrefs   = prefs.Load (assetBase, fsIo);



    IGNORE_RETURN_VALUE (hrPrefs, S_OK);

    theme = CassoTheme::MakeByName (prefs.activeTheme);

    hr = MachineConfigSource::ReadConfigText (hInstance, machineName, configPath, text);
    CHR (hr);

    hr = JsonParser::Parse (text, defaultJson, parseErr);
    CHR (hr);

    hr = CardReconciler::RunForMachine (nullptr, &theme, TextEncoding::WideToNarrow (machineName), defaultJson, store, fsIo);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunStartupForm
//
//  The startup form, for the drive BootDriveRule finds, when no disk was
//  given on the command line. A saved disk for drive 1 that no longer
//  exists is cleared first. A pick for slot 6's Disk II is returned as
//  drive 1's disk; a pick for another drive is put on its port in `config`
//  and in the machine's saved settings, as Settings' Hardware page puts it.
//
////////////////////////////////////////////////////////////////////////////////

static HRESULT RunStartupForm (
    HINSTANCE           hInstance,
    HWND                hwndParent,
    const wstring     & machineName,
    const JsonValue   & defaultJson,
    wstring           & inoutDisk1Path,
    MachineConfig     & config)
{
    HRESULT                    hr          = S_OK;
    HRESULT                    hrSaved     = S_OK;
    HRESULT                    hrPrefs     = S_OK;
    HRESULT                    hrEdit      = S_OK;
    Win32FileSystem            fs_io;
    UserConfigStore            store (AssetBootstrap::GetAssetBaseDirectory().wstring());
    GlobalUserPrefs            prefs;
    wstring                    savedDisk;
    wstring                    picked;
    wstring                    label;
    string                     image;
    BootDrive                  boot;
    ReceivingDrive             receiving;
    bool                       found       = false;
    const MachineDefinition  * definition  = MachineDefinitions::Find (config.machineId);



    BAIL_OUT_IF (!inoutDisk1Path.empty(), S_OK);

    hrSaved = DiskSettings::ReadSavedDiskPath (store, fs_io, 6, 0, machineName, savedDisk);
    IGNORE_RETURN_VALUE (hrSaved, S_OK);

    if (!savedDisk.empty() && !fs::exists (fs::path (savedDisk)))
    {
        hrSaved = DiskSettings::WriteSavedDiskPath (store, fs_io, 6, 0, machineName, wstring());
        IGNORE_RETURN_VALUE (hrSaved, S_OK);
        savedDisk.clear();
    }

    found = BootDriveRule::TryFindDriveToFill (config, definition != nullptr && definition->hasBuiltInDrive, !savedDisk.empty(), boot);
    BAIL_OUT_IF (!found, S_OK);

    hrPrefs = prefs.Load (AssetBootstrap::GetAssetBaseDirectory().wstring(), fs_io);
    IGNORE_RETURN_VALUE (hrPrefs, S_OK);

    receiving.kind = DeskDrivePlan::GetReceivingKind (boot.drive.model);
    label          = boot.IsDiskIi() ? wstring (L"Drive 1") : DriveLabel::GetTitle (boot.drive, true);

    hr = StartupDiskPicker::Run (hInstance, hwndParent, AssetBootstrap::GetEmbeddedDisplayName (hInstance, machineName), receiving, label,
                                 prefs.activeTheme, definition != nullptr && definition->hasBankedMemory, picked);
    CHRN (hr, L"The boot disk picker could not be opened.");

    BAIL_OUT_IF (picked.empty(), S_OK);

    // A disk picked here adds its folder, as a disk picked in Casso does.
    ShellDisks::RecordKnownFolder (TextEncoding::WideToUtf8 (picked));

    if (boot.IsDiskIi())
    {
        inoutDisk1Path = picked;
        BAIL_OUT_IF (true, S_OK);
    }

    image = TextEncoding::WideToUtf8 (picked);
    BootDriveRule::SetImage (config, boot, image);

    hrEdit = SettingsPanelState::EditSaved (store, fs_io, fs::path (machineName).string(), defaultJson, [&boot, &image] (SettingsPanelState & state)
    {
        int  index = SlotCards::FindSlot (state.GetHardware(), boot.drive.slot);



        if (!boot.portName.empty())
        {
            return state.SetMachinePortImage (boot.portName, image);
        }

        return (index < 0) ? HRESULT_FROM_WIN32 (ERROR_NOT_FOUND) : state.SetPortImage ((size_t) index, (size_t) boot.drive.drive, image);
    });
    IGNORE_RETURN_VALUE (hrEdit, S_OK);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindRomSearchPaths
//
//  The machine's config file, and the ROM search paths: the install root
//  that has the machine's Machines/<Name>/ folder first, then the generic
//  search paths, so a machine found in a development tree loads its ROMs
//  from that tree rather than from an installed copy elsewhere.
//
////////////////////////////////////////////////////////////////////////////////

static HRESULT FindRomSearchPaths (
    const wstring       & machineName,
    fs::path            & outConfigPath,
    vector<fs::path>    & outRomSearchPaths)
{
    HRESULT           hr            = S_OK;
    vector<fs::path>  searchPaths;
    fs::path          configRelPath;
    bool              foundConfig   = false;



    outRomSearchPaths.clear();

    searchPaths   = PathResolver::BuildSearchPaths (PathResolver::GetExecutableDirectory(),
                                                    PathResolver::GetWorkingDirectory());
    configRelPath = fs::path ("Machines") / fs::path (machineName).string()
                                          / (fs::path (machineName).string() + ".json");
    outConfigPath = PathResolver::FindFile (searchPaths, configRelPath);

    foundConfig = !outConfigPath.empty();
    CBRN (foundConfig,
          format (L"Unknown machine '{}'. Config file not found.\n"
                  L"Searched for '{}' in exe directory, current directory, and parent directories.",
                  machineName,
                  configRelPath.wstring()).c_str());

    outRomSearchPaths.push_back (outConfigPath.parent_path().parent_path().parent_path());

    for (const auto & p : searchPaths)
    {
        if (p != outRomSearchPaths[0])
        {
            outRomSearchPaths.push_back (p);
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadMachineConfig
//
//  Everything that has to happen before a machine can be built: find its
//  config, download any missing assets, resolve a boot disk, and load.
//
//  This runs BEFORE the shell exists, which is why it owns the startup
//  dialogs. Both of them are UI-thread work that must complete before the
//  emulator window appears, and neither can be deferred into the running app.
//
//  Missing assets are gathered into a SINGLE themed dialog rather than being
//  prompted for one at a time -- ROMs and, with prior consent, the optional
//  Disk ][ drive audio -- downloading them together on a worker thread with
//  live progress. Prompting per file turns a first run into a sequence of
//  modal dialogs.
//
//  ROM search paths put the install root that actually contained the resolved
//  machine folder FIRST, ahead of the generic search paths, so a machine
//  found in a development tree loads its ROMs from that same tree rather than
//  from an installed copy elsewhere.
//
//  Asset decisions are made strictly from the EMBEDDED default for this
//  machine plus the user's stored audio consent, not from the on-disk config,
//  so a user-edited config cannot change what gets downloaded.
//
//  A user dismissing a startup dialog, such as declining the download, is a
//  clean shutdown REQUEST, not a failure, so it travels back through
//  outUserExited rather than as a result code. Folding it into the HRESULT
//  would make a deliberate choice look like an error and produce a dialog
//  complaining about it.
//
////////////////////////////////////////////////////////////////////////////////

// `outUserExited` reports that the user dismissed one of the startup
// dialogs, such as by declining the ROM download.
// That is a clean shutdown request rather than a failure, so it travels
// separately from the result code.
static HRESULT LoadMachineConfig (
    HINSTANCE           hInstance,
    const wstring     & machineName,
    wstring           & inoutDisk1Path,
    bool                isResumingAutoState,
    HWND                hwndParent,
    bool              & outUserExited,
    MachineConfig     & outConfig)
{
    HRESULT             hr             = S_OK;
    fs::path            configPath;
    vector<fs::path>    romSearchPaths;
    fs::path            romDir;
    fs::path            diskDir;
    JsonValue           defaultJson;
    string              error;



    outUserExited = false;

    hr = FindRomSearchPaths (machineName, configPath, romSearchPaths);
    CHR (hr);

    // Pre-flight: detect everything missing (ROMs + optional Disk II
    // drive audio) and present a SINGLE themed dialog that downloads
    // it all on a worker thread with live progress. Decisions for the
    // download set are made strictly from the embedded default for
    // `machineName` and the user's prior audio-consent choice.
    romDir = AssetBootstrap::GetAssetBaseDirectory();

    {
        bool             hasDisk    = false;
        string           hasDiskErr;
        GlobalUserPrefs  prefs;
        Win32FileSystem  fs_io;
        std::wstring     assetBase;
        HRESULT          hrLoad;
        HRESULT          hrSave;
        HRESULT          hrHasDisk       = AssetBootstrap::HasDiskController (hInstance, machineName,
                                                                              hasDisk, hasDiskErr);
        assetBase = AssetBootstrap::GetAssetBaseDirectory().wstring();

        IGNORE_RETURN_VALUE (hrHasDisk, S_OK);

        hrLoad = prefs.Load (assetBase, fs_io);
        IGNORE_RETURN_VALUE (hrLoad, S_OK);

        // Download any missing required ROMs (and, with consent, Disk ][
        // drive audio) up front in one themed dialog. Boot-disk selection
        // is owned solely by the boot-disk picker below.
        hr = AssetBootstrap::RunStartupDownloader (hInstance, machineName, hwndParent,
                                                   romSearchPaths, romDir, hasDisk,
                                                   prefs, outUserExited, error);

        hrSave = prefs.Save (assetBase, fs_io);
        IGNORE_RETURN_VALUE (hrSave, S_OK);

        CHRN (hr, format (L"Asset download failed:\n{}",
                          TextEncoding::NarrowToWide (error)).c_str());

        // User chose Exit rather than downloading. Stop here with no
        // config; wCassoMain shuts down quietly.
        BAIL_OUT_IF (outUserExited, S_OK);
    }

    // An update's new stock cards are merged with the user's, and a dialog
    // appears for any conflict (FR-423).
    hr = ReconcileCards (hInstance, machineName, configPath);
    CHR (hr);

    // The user's changes to the machine are applied, so machine-level edits
    // persist across launches, matching MachineManager::SwitchMachine for an
    // in-session reboot.
    hr = StockMachines::LoadSavedConfig (hInstance, machineName, configPath, AssetBootstrap::GetAssetBaseDirectory().wstring(),
                                         romSearchPaths, outConfig, defaultJson, error);
    CHRN (hr, TextEncoding::NarrowToWide (error).c_str());

    //  The startup form, for the drive the machine boots from, when that drive
    //  has no image and none was given on the command line. A machine that
    //  resumes its automatic state skips it.
    if (AutoStatePolicy::ShouldOfferBootDisk (!inoutDisk1Path.empty(), isResumingAutoState))
    {
        hr = RunStartupForm (hInstance, hwndParent, machineName, defaultJson, inoutDisk1Path, outConfig);
        CHR (hr);
    }

    // Validate disk images
    if (!inoutDisk1Path.empty())
    {
        fs::path    diskPath  = fs::path (inoutDisk1Path);
        bool        diskGood  = fs::exists (diskPath);

        CBRN (diskGood,
              format (L"Disk image not found:\n{}", inoutDisk1Path).c_str());

        // Format-specific validation (size, header, magic) happens
        // inside DiskImageStore::Mount, which dispatches on the file
        // extension (.dsk / .do / .po / .woz / ...). Don't pre-flight
        // a size check here -- WOZ and ProDOS images aren't 143360
        // bytes and used to be rejected as "not a valid .dsk file".
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadLaunchConfig
//
//  --launch: a temporary copy of the user's saved machine, from --machine,
//  else the last one selected, with the image placed on a drive the copy has
//  or gains, and --disk2's image in drive 2. Nothing here writes
//  UserPrefs.json: the download dialog's choices aren't saved, and there is no
//  startup form. A machine that can't take an image stops startup with the
//  reason. With --no-downloads there are no download dialogs, and a missing
//  ROM the machine requires stops startup.
//
////////////////////////////////////////////////////////////////////////////////

static HRESULT LoadLaunchConfig (
    HINSTANCE                                    hInstance,
    const CommandLineOptions::EmulatorOptions  & parsed,
    wstring                                    & outMachineName,
    wstring                                    & outDisk1Path,
    wstring                                    & outDisk2Path,
    bool                                       & outUserExited,
    MachineConfig                              & outConfig)
{
    HRESULT               hr        = S_OK;
    const StockMachine  * machine   = nullptr;
    wstring               image     = TextEncoding::Utf8ToWide (parsed.launch);
    wstring               image2    = TextEncoding::Utf8ToWide (parsed.disk2);
    fs::path              configPath;
    vector<fs::path>      romSearchPaths;
    MachineConfig         saved;
    JsonValue             defaultJson;
    LaunchPlan            plan;
    DiskImageFacts        facts;
    Win32DiskFileIo       fileIo;
    GlobalUserPrefs       prefs;
    Win32FileSystem       prefsFs;
    bool                  hasDisk   = false;
    bool                  hasImage  = false;
    bool                  canOpen   = false;
    string                error;
    HRESULT               hrPrefs   = S_OK;
    HRESULT               hrHasDisk = S_OK;



    outUserExited = false;

    hrPrefs = prefs.Load (AssetBootstrap::GetAssetBaseDirectory().wstring(), prefsFs);
    IGNORE_RETURN_VALUE (hrPrefs, S_OK);

    machine = StockMachines::Find (parsed.machine.empty() ? prefs.lastSelectedMachine : parsed.machine);
    machine = (machine == nullptr && parsed.machine.empty()) ? &StockMachines::GetDefault() : machine;
    CBRA (machine != nullptr);

    outMachineName = TextEncoding::NarrowToWide (machine->id);

    hasImage = fs::exists (fs::path (image));
    CBRN (hasImage, format (L"Disk image not found:\n{}", image).c_str());

    hasImage = image2.empty() || fs::exists (fs::path (image2));
    CBRN (hasImage, format (L"Disk image not found:\n{}", image2).c_str());

    hr = FindRomSearchPaths (outMachineName, configPath, romSearchPaths);
    CHR (hr);

    hrHasDisk = AssetBootstrap::HasDiskController (hInstance, outMachineName, hasDisk, error);
    IGNORE_RETURN_VALUE (hrHasDisk, S_OK);

    if (!parsed.noDownloads)
    {
        hr = AssetBootstrap::RunStartupDownloader (hInstance, outMachineName, nullptr, romSearchPaths,
                                                   AssetBootstrap::GetAssetBaseDirectory(), hasDisk,
                                                   prefs, outUserExited, error);
        CHRN (hr, format (L"Asset download failed:\n{}", TextEncoding::NarrowToWide (error)).c_str());
        BAIL_OUT_IF (outUserExited, S_OK);
    }

    hr = StockMachines::LoadSavedConfig (hInstance, outMachineName, configPath, AssetBootstrap::GetAssetBaseDirectory().wstring(),
                                         romSearchPaths, saved, defaultJson, error);
    CHRN (hr, TextEncoding::NarrowToWide (error).c_str());

    facts = DiskImageFacts::Read (fileIo, parsed.launch);
    plan  = LaunchPlacement::Place (facts, parsed.launch, *machine, saved);

    if (!plan.IsRefused() && !parsed.disk2.empty())
    {
        LaunchPlacement::PlaceSecond (plan, DiskImageFacts::Read (fileIo, parsed.disk2), parsed.disk2, *machine);
    }

    canOpen = !plan.IsRefused();
    CBRN (canOpen, plan.refusal.c_str());

    //  The cards and drives added to the copy may require ROMs too.
    if (!parsed.noDownloads)
    {
        hr = AssetBootstrap::DownloadCardRoms (hInstance, plan.config, romSearchPaths, prefs.activeTheme, outUserExited, error);
        CHRN (hr, format (L"Asset download failed:\n{}", TextEncoding::NarrowToWide (error)).c_str());
        BAIL_OUT_IF (outUserExited, S_OK);
    }

    hr = LaunchPlacement::ResolveFirmware (plan, machine->id, romSearchPaths, PathResolver::FindFile, error);
    CHRN (hr, format (L"Failed to load machine config:\n{}", TextEncoding::NarrowToWide (error)).c_str());

    outConfig    = std::move (plan.config);
    outDisk1Path = TextEncoding::Utf8ToWide (plan.disk1Path);
    outDisk2Path = TextEncoding::Utf8ToWide (plan.disk2Path);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadSavedForImage
//
//  The machine's saved config, after the download dialog for its missing
//  ROMs when `runDownloader` is set. Without it, missing ROMs don't fail the
//  load.
//
////////////////////////////////////////////////////////////////////////////////

static HRESULT LoadSavedForImage (
    HINSTANCE              hInstance,
    const StockMachine   & machine,
    GlobalUserPrefs      & prefs,
    bool                   runDownloader,
    vector<fs::path>     & outRomSearchPaths,
    bool                 & outUserExited,
    MachineConfig        & outConfig,
    string               & outError)
{
    HRESULT    hr          = S_OK;
    HRESULT    hrHasDisk   = S_OK;
    wstring    machineName = TextEncoding::NarrowToWide (machine.id);
    fs::path   configPath;
    JsonValue  defaultJson;
    bool       hasDisk     = false;
    auto       missingRoms = runDownloader ? MissingRomPolicy::Fail : MissingRomPolicy::Allow;



    outUserExited = false;

    hr = FindRomSearchPaths (machineName, configPath, outRomSearchPaths);
    CHR (hr);

    if (runDownloader)
    {
        hrHasDisk = AssetBootstrap::HasDiskController (hInstance, machineName, hasDisk, outError);
        IGNORE_RETURN_VALUE (hrHasDisk, S_OK);

        hr = AssetBootstrap::RunStartupDownloader (hInstance, machineName, nullptr, outRomSearchPaths,
                                                   AssetBootstrap::GetAssetBaseDirectory(), hasDisk,
                                                   prefs, outUserExited, outError);
        CHRF (hr, outError = "Asset download failed:\n" + outError);
        BAIL_OUT_IF (outUserExited, S_OK);
    }

    hr = StockMachines::LoadSavedConfig (hInstance, machineName, configPath, AssetBootstrap::GetAssetBaseDirectory().wstring(),
                                         outRomSearchPaths, outConfig, defaultJson, outError, missingRoms);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CheckSavedMachines
//
//  The picker's rows: every saved machine checked against the image. A
//  machine's missing ROMs are downloaded once it's chosen. A machine whose
//  config doesn't load can't open the image, and the reason is its row's
//  warning.
//
////////////////////////////////////////////////////////////////////////////////

static vector<MachinePickerModel::Row> CheckSavedMachines (
    HINSTANCE                hInstance,
    GlobalUserPrefs        & prefs,
    const DiskImageFacts   & facts,
    const string           & image)
{
    vector<MachinePickerModel::Row>  rows;



    for (const StockMachine & machine : StockMachines::GetAll (prefs.showExperimentalMachines))
    {
        MachinePickerModel::Row  row;
        MachineConfig            saved;
        vector<fs::path>         romSearchPaths;
        string                   error;
        bool                     userExited = false;
        HRESULT                  hr         = S_OK;



        row.machine = &machine;
        hr          = LoadSavedForImage (hInstance, machine, prefs, false, romSearchPaths, userExited, saved, error);

        if (SUCCEEDED (hr))
        {
            row.check = LaunchPlacement::Check (facts, image, machine, saved);
        }
        else
        {
            //  The reason follows the "Failed to load machine config:" line,
            //  and its first sentence fits the row.
            string  reason = error.substr (error.find ('\n') == string::npos ? 0 : error.find ('\n') + 1);



            row.check.fit     = MachineFit::CantBoot;
            row.check.warning = TextEncoding::NarrowToWide (reason.substr (0, reason.find (". ")));
        }

        rows.push_back (std::move (row));
    }

    return rows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadOpenConfig
//
//  --open boots the saved machine, from --machine or else the last one
//  selected, with the image on a drive it has. When the machine can't take
//  the image as it is, and for --prompt-for-machine, the machine picker opens, and the
//  machine chosen there boots as it is or as a temporary copy. Closing the
//  picker exits.
//
////////////////////////////////////////////////////////////////////////////////

static HRESULT LoadOpenConfig (
    HINSTANCE                                    hInstance,
    const CommandLineOptions::EmulatorOptions  & parsed,
    wstring                                    & outMachineName,
    wstring                                    & outDisk1Path,
    bool                                       & outUserExited,
    MachineConfig                              & outConfig)
{
    HRESULT               hr         = S_OK;
    HRESULT               hrPrefs    = S_OK;
    const string        & image      = parsed.open.empty() ? parsed.choose : parsed.open;
    wstring               imageWide  = TextEncoding::Utf8ToWide (image);
    const StockMachine  * machine    = nullptr;
    GlobalUserPrefs       prefs;
    Win32FileSystem       prefsFs;
    Win32DiskFileIo       fileIo;
    DiskImageFacts        facts;
    MachineConfig         saved;
    MachinePickerModel    model;
    LaunchPlan            plan;
    vector<fs::path>      romSearchPaths;
    string                error;
    bool                  hasImage   = false;
    bool                  isPicked   = false;
    bool                  canOpen    = false;



    outUserExited = false;

    hasImage = fs::exists (fs::path (imageWide));
    CBRN (hasImage, format (L"Disk image not found:\n{}", imageWide).c_str());

    hrPrefs = prefs.Load (AssetBootstrap::GetAssetBaseDirectory().wstring(), prefsFs);
    IGNORE_RETURN_VALUE (hrPrefs, S_OK);

    facts = DiskImageFacts::Read (fileIo, image);

    if (!parsed.open.empty())
    {
        machine = StockMachines::Find (parsed.machine.empty() ? prefs.lastSelectedMachine : parsed.machine);
        machine = (machine == nullptr) ? StockMachines::Find ("Apple2eEnhanced") : machine;

        hr = LoadSavedForImage (hInstance, *machine, prefs, true, romSearchPaths, outUserExited, saved, error);
        CHRN (hr, TextEncoding::NarrowToWide (error).c_str());
        BAIL_OUT_IF (outUserExited, S_OK);

        plan = LaunchPlacement::PlaceAsIs (facts, image, *machine, saved);
    }

    if (parsed.open.empty() || plan.IsRefused())
    {
        model.SetRows (CheckSavedMachines (hInstance, prefs, facts, image), machine != nullptr ? std::string (machine->id) : prefs.lastSelectedMachine);

        isPicked      = MachinePickerDialog::Run (hInstance, prefs.activeTheme, fs::path (imageWide).filename().wstring(), model);
        outUserExited = !isPicked;
        BAIL_OUT_IF (outUserExited, S_OK);

        machine = StockMachines::Find (model.GetSelectedId());
        CBRA (machine != nullptr);

        hr = LoadSavedForImage (hInstance, *machine, prefs, true, romSearchPaths, outUserExited, saved, error);
        CHRN (hr, TextEncoding::NarrowToWide (error).c_str());
        BAIL_OUT_IF (outUserExited, S_OK);

        plan = model.IsTemporary() ? LaunchPlacement::Place (facts, image, *machine, saved)
                                   : LaunchPlacement::PlaceAsIs (facts, image, *machine, saved);
    }

    CBRA (machine != nullptr);

    canOpen = !plan.IsRefused();
    CBRN (canOpen, plan.refusal.c_str());

    //  The cards and drives added to a temporary copy may require ROMs too.
    hr = AssetBootstrap::DownloadCardRoms (hInstance, plan.config, romSearchPaths, prefs.activeTheme, outUserExited, error);
    CHRN (hr, format (L"Asset download failed:\n{}", TextEncoding::NarrowToWide (error)).c_str());
    BAIL_OUT_IF (outUserExited, S_OK);

    hr = LaunchPlacement::ResolveFirmware (plan, machine->id, romSearchPaths, PathResolver::FindFile, error);
    CHRN (hr, format (L"Failed to load machine config:\n{}", TextEncoding::NarrowToWide (error)).c_str());

    outMachineName = TextEncoding::NarrowToWide (machine->id);
    outConfig      = std::move (plan.config);
    outDisk1Path   = TextEncoding::Utf8ToWide (plan.disk1Path);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadSavedMachineConfig
//
//  The machine from --machine, else the last one selected, with the user's
//  saved changes to it.
//
////////////////////////////////////////////////////////////////////////////////

static HRESULT LoadSavedMachineConfig (
    HINSTANCE                                    hInstance,
    const CommandLineOptions::EmulatorOptions  & parsed,
    wstring                                    & machineName,
    wstring                                    & disk1Path,
    bool                                         hasCommandLineMedia,
    bool                                       & userExited,
    MachineConfig                              & config)
{
    HRESULT  hr                  = S_OK;
    bool     hasRequested        = false;
    bool     hasEmbedded         = false;
    bool     isKnown             = false;
    bool     isResumingAutoState = false;



    // Resolve machine name: command line > UserPrefs.json lastSelectedMachine > first discovered.
    if (machineName.empty())
    {
        GlobalUserPrefs   earlyPrefs;
        Win32FileSystem   earlyFs;
        std::wstring      assetBaseDir = AssetBootstrap::GetAssetBaseDirectory().wstring();
        HRESULT           hrLoad;

        hrLoad = earlyPrefs.Load (assetBaseDir, earlyFs);
        IGNORE_RETURN_VALUE (hrLoad, S_OK);
        machineName = TextEncoding::Utf8ToWide (earlyPrefs.lastSelectedMachine);
    }

    // --machine for a machine this build has no config for is an unknown
    // machine, not a reason to boot another one. The check is against the
    // embedded table: a machine folder left by a newer build has a config file,
    // but nothing in this build can make that machine.
    hasRequested = !parsed.machine.empty();
    hasEmbedded  = AssetBootstrap::HasEmbeddedConfig (machineName);
    isKnown      = !hasRequested || hasEmbedded;
    CBRN (isKnown,
          format (L"Unknown machine '{}'. This build has no configuration for it.",
                  machineName).c_str());

    // Resolve the requested machine (from --machine or last-selected prefs)
    // to a canonical on-disk name. The filesystem is case-insensitive, so a
    // mis-cased --machine value like "apple2e" still loads its config -- but
    // FindRomSpec and MachineDisplayName match names exactly, so a lowercase
    // name would report every per-machine ROM missing. Canonicalize against
    // the scan so downstream lookups agree. An unmatched / empty request
    // falls back to Apple //e Enhanced (else the first discovered machine,
    // else the Apple2eEnhanced literal) so the LoadMachineConfig flow can still offer the ROM
    // / sample-disk downloads instead of bailing with a dead-end MessageBox.
    {
        constexpr std::wstring_view  s_kPreferredDefaultMachine = L"Apple2eEnhanced";

        vector<fs::path> scanPaths = PathResolver::BuildSearchPaths (
            PathResolver::GetExecutableDirectory(),
            PathResolver::GetWorkingDirectory());

        vector<MachineInfo> discovered = MachineScanner::Scan (
            scanPaths,
            &MachineScanner::ListDirectory,
            &MachineScanner::ReadFile,
            &AssetBootstrap::HasEmbeddedConfig);

        machineName = MachineScanner::SelectCanonical (
            discovered, machineName, s_kPreferredDefaultMachine);
    }

    // Load machine configuration. A user who dismissed one of the
    // startup dialogs wants out, so exit cleanly without a follow-up
    // error MessageBox.
    isResumingAutoState = IsResumingAutoState (machineName, hasCommandLineMedia);

    hr = LoadMachineConfig (hInstance, machineName, disk1Path, isResumingAutoState, nullptr, userExited, config);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Crash handler
//
//  An unhandled exception in any thread of the process writes a minidump to
//  <data folder>\CrashDumps, with the time in its file name, for
//  debugging the crash afterward. When --trace is active it also dumps the CPU
//  execution-trace ring (including for the illegal-opcode __debugbreak with
//  no debugger attached). The filter runs on the faulting thread -- for a CPU
//  fault that is the CPU thread that owns the ring, so the dump is
//  race-free. s_pTraceShell is set once the shell exists; DumpTrace is
//  one-shot and self-guards. The exception then goes on to Windows Error
//  Reporting, which ends the process and logs it.
//
////////////////////////////////////////////////////////////////////////////////

static EmulatorShell * s_pTraceShell = nullptr;

// The folder the dump goes to, copied here at startup. The filter must not
// run the data folder choice, which verifies a signature and allocates.
static wchar_t         s_szCrashFolder[MAX_PATH] = {};





////////////////////////////////////////////////////////////////////////////////
//
//  PrepareCrashDumpFolder
//
//  Copies <data folder>\CrashDumps into s_szCrashFolder, so the crash filter
//  needs only that buffer. Leaves it empty when the data folder is empty or
//  the path doesn't fit, and then no dump is written.
//
////////////////////////////////////////////////////////////////////////////////

static void PrepareCrashDumpFolder()
{
    HRESULT   hr         = S_OK;
    fs::path  folder;
    size_t    length     = 0;
    bool      hasFolder  = false;
    bool      fitsBuffer = false;
    errno_t   err        = 0;



    folder    = PathResolver::GetDataFolder();
    hasFolder = !folder.empty();
    CBR (hasFolder);

    folder    /= L"CrashDumps";
    length     = folder.native().size();
    fitsBuffer = length < MAX_PATH;
    CBR (fitsBuffer);

    err = wcscpy_s (s_szCrashFolder, MAX_PATH, folder.c_str());
    CBRA (err == 0);

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WriteCrashDump
//
//  The dump's path is built on the stack, since the heap may be what failed.
//
////////////////////////////////////////////////////////////////////////////////

static void WriteCrashDump (EXCEPTION_POINTERS * info)
{
    wchar_t                         path[MAX_PATH]   = {};
    SYSTEMTIME                      now              = {};
    HANDLE                          file             = INVALID_HANDLE_VALUE;
    MINIDUMP_EXCEPTION_INFORMATION  exception        = { GetCurrentThreadId(), info, FALSE };



    if (s_szCrashFolder[0] != L'\0')
    {
        (void) CreateDirectoryW (s_szCrashFolder, nullptr);
        GetLocalTime (&now);

        if (swprintf_s (path, MAX_PATH, L"%s\\Casso-%04u%02u%02u-%02u%02u%02u.dmp", s_szCrashFolder, now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond) > 0)
        {
            file = CreateFileW (path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        }
    }

    if (file != INVALID_HANDLE_VALUE)
    {
        (void) MiniDumpWriteDump (GetCurrentProcess(), GetCurrentProcessId(), file,
                                  static_cast<MINIDUMP_TYPE> (MiniDumpWithIndirectlyReferencedMemory | MiniDumpWithThreadInfo | MiniDumpWithUnloadedModules),
                                  &exception, nullptr, nullptr);
        CloseHandle (file);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CrashFilter
//
////////////////////////////////////////////////////////////////////////////////

static LONG WINAPI CrashFilter (EXCEPTION_POINTERS * info)
{
    WriteCrashDump (info);

    if (s_pTraceShell != nullptr)
    {
        s_pTraceShell->DumpTrace (L"crash");
    }

    return EXCEPTION_CONTINUE_SEARCH;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReportAssertion
//
//  The GUI host for a failed EHM assertion: show the text with Abort / Retry
//  / Ignore, or break straight through when a debugger is attached, since the
//  dialog would only obscure the stack you came for.
//
//  EACH ASSERTION IS SHOWN ONCE PER RUN, and never while another one is
//  already on screen. Both ceilings exist because assertions fire from the
//  PAINT PATH, where nothing fails only once.
//
//  The nesting is the worse of the two, and is caused by the dialog itself: a
//  task-modal message box runs its own message loop, so it dispatches the very
//  WM_PAINT whose failed assertion put it on screen, which fails again and
//  stacks a second box on the first. Launching Casso minimized used to bury
//  the screen in some thirty of them within seconds, each one hiding what the
//  first had to say. So a failure raised while this function is already
//  reporting is logged and passed over.
//
//  Answering Ignore then has to mean "and stop telling me", because the frame
//  after the one you dismissed fails identically. Remembering the message text
//  keys that on the assertion SITE -- file, line, and expression are all in it
//  -- so a second, different failure still gets its dialog.
//
//  Suppressing a report is not suppressing the failure: every path here
//  returns to EHM's normal error path, exactly as Ignore does, and DEBUGMSG
//  has already logged the text.
//
////////////////////////////////////////////////////////////////////////////////

static void ReportAssertion (const wchar_t * message)
{
    // `reporting` is deliberately NOT thread_local: one assertion dialog at a
    // time is the intent, and a second thread failing while the first holds
    // the screen would stack a box behind a modal one nobody can reach.
    static std::atomic<bool>          reporting;
    static std::mutex                 seenLock;
    static std::set<std::wstring>     seen;
    std::wstring                      text;
    int                               choice = IDIGNORE;
    bool                              wasNew = false;



    if (IsDebuggerPresent())
    {
        __debugbreak();
        return;
    }

    if (reporting.exchange (true))
    {
        return;
    }

    {
        std::lock_guard<std::mutex>  guard (seenLock);

        wasNew = seen.insert ((message != nullptr) ? message : L"").second;
    }

    if (wasNew)
    {
        text  = L"An internal assertion failed:\n\n";
        text += (message != nullptr && message[0] != L'\0') ? message : L"(no detail)";
        text += L"\n\n"
                L"Abort  = quit now\n"
                L"Retry  = break (attach a debugger first to inspect)\n"
                L"Ignore = try to continue (this assertion will not be shown again)";

        choice = MessageBoxW (NULL, text.c_str(), L"Casso \x2014 assertion failed",
                              MB_ABORTRETRYIGNORE | MB_ICONERROR | MB_DEFBUTTON1 | MB_TASKMODAL);
    }

    reporting = false;

    if (choice == IDABORT)
    {
        TerminateProcess (GetCurrentProcess(), 3);
    }
    else if (choice == IDRETRY)
    {
        __debugbreak();   // no-op crash if still no debugger; lets you attach one
    }

    // IDIGNORE: fall through -- EHM continues on its normal error path.
}





////////////////////////////////////////////////////////////////////////////////
//
//  wCassoMain
//
//  Process entry point. Everything here is startup ORDERING -- each step is
//  placed before something that depends on it.
//
//  The name is Casso's own rather than wWinMain because CassoExplorer's entry point
//  lives in this same library, and a library keeps only one definition of a
//  symbol. Casso.vcxproj maps the C runtime's call to wWinMain onto this
//  function with /ALTERNATENAME, which is also why it has C linkage.
//
//  DPI awareness is set FIRST, and programmatically rather than through a
//  manifest entry. Without per-monitor v2, Windows bitmap-scales the whole
//  window on a high-DPI display and every pixel the renderer draws comes out
//  blurry. Doing it in code keeps the manifest minimal; v2 has existed since
//  Windows 10 1703, below Casso's supported floor, so its failure path is
//  unreachable in practice.
//
//  The EHM notify and breakpoint hooks are installed before anything can fail,
//  so an error during startup is still reported through the UI.
//
//  The breakpoint hook exists because a failed assertion in a debug build
//  otherwise raises a raw int 3 -- fine under a debugger, but with none
//  attached it becomes a bare "Casso.exe has stopped working" with no detail
//  at all. ReportAssertion above is that hook, and says what it shows and how
//  often.
//
//  --trace is applied before the CPU thread starts, because both halves must
//  be in place first -- the ring has to be sized, and the crash-time filter
//  installed so an illegal opcode or any unhandled exception still flushes the
//  trace to a file on the way out.
//
//  Asset bootstrap runs before the machine loads, so a loose casso.exe with no
//  Machines/ or Themes/ folder extracts its embedded copies and has both a
//  machine to boot and chrome to render on a first launch. User-authored theme
//  directories are preserved -- only built-in ones are touched.
//
//  The shell is heap-allocated so the crash filter can reach it through a file
//  scope pointer, and so its destructor runs before the process exits rather
//  than during static teardown.
//
////////////////////////////////////////////////////////////////////////////////

extern "C" int WINAPI wCassoMain (
    _In_     HINSTANCE hInstance,
    _In_opt_ HINSTANCE hPrevInstance,
    _In_     LPWSTR    lpCmdLine,
    _In_     int       nCmdShow)
{
    //  What a command line this program could not take exits with. CassoCli
    //  documents 2 as "produced no output", which is exactly what a refused
    //  invocation of the emulator does.
    constexpr int  kRefusedCommandLineStatus = 2;



    HRESULT                              hr            = S_OK;
    wstring                              machineName;
    EmulatorShell::DiskPaths             diskPaths;
    wstring                              disk1Path;
    wstring                              disk2Path;
    wstring                              tapePath;
    wstring                              titlePrefix;
    fs::path                             serialLogPath;
    size_t                               traceCapacity = 0;
    bool                                 noImageWatch  = false;
    int                                  exitCode      = 0;
    bool                                 userExited    = false;
    bool                                 answered      = false;
    bool                                 firewall      = false;
    bool                                 hasVideoRom   = false;
    bool                                 isVideoRomOk  = false;
    std::error_code                      videoRomError;
    std::uintmax_t                       videoRomSize  = 0;
    CharacterRomData                     videoRomProbe;
    CommandLineOptions::EmulatorOptions  parsed;
    MachineConfig                        config;
    std::unique_ptr<EmulatorShell>       shell         = std::make_unique<EmulatorShell>();



    hr = ThreadName::SetForCurrentThread (L"Casso UI");
    IGNORE_RETURN_VALUE (hr, S_OK);

    UNREFERENCED_PARAMETER (hPrevInstance);
    PrepareCrashDumpFolder();
    SetUnhandledExceptionFilter (CrashFilter);
    shell->SetStartupShowCommand (nCmdShow);

    // Per-monitor DPI awareness v2. Without this Windows bitmap-scales
    // the entire window up on high-DPI displays, which makes every DX
    // pixel we render blurry. Setting it programmatically (rather than
    // via a manifest entry) keeps the manifest minimal. v2 is available
    // on Windows 10 1703+, which is below Casso's supported floor, so
    // the failure path is unreachable in practice.
    (void) SetProcessDpiAwarenessContext (DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

#ifdef _DEBUG
    // Enable frequent heap validation to catch corruption near its source
    // _CrtSetDbgFlag (_CRTDBG_ALLOC_MEM_DF | _CRTDBG_CHECK_ALWAYS_DF);
#endif

    // Route every EHM user-facing error (CHRN / CBRN) through Casso's own
    // themed dialog rather than a system message box. Installed here, before
    // anything can fail, so a command-line or machine-config failure is
    // reported too; those happen before the shell exists, so the sink queues
    // them and the shell replays them once there is a window. When startup
    // fails before there is one, the Error tail shows the queue in a system
    // box instead.

    SetNotifyFunction (&EmulatorShell::NotifyUser);

    // Register the GUI assertion host, so a failed EHM assertion (the *A macro
    // variants, or a bare ASSERT) surfaces its text instead of raising a raw
    // int 3 that becomes a silent "Casso.exe has stopped working". See
    // ReportAssertion.
    SetBreakpointFunction (&ReportAssertion);

    // Started elevated by the Network settings page, to change the firewall.
    firewall = Win32FirewallHelper::TryRunFromCommandLine (exitCode);
    BAIL_OUT_IF (firewall, S_OK);

    // Parse command line. A help request is answered and a command line that
    // could not be read is refused BEFORE any of the startup work below, so
    // neither one downloads an asset, writes a preference, or builds a machine
    // on the way to a dialog that was going to stop startup anyway.
    hr = ParseCommandLine (lpCmdLine, parsed);
    CHR (hr);

    // --launch copies a stock machine. CassoCore's parser doesn't link the
    // stock models, so the model is checked here.
    if (!parsed.launch.empty() && !parsed.machine.empty() && StockMachines::Find (parsed.machine) == nullptr
        && parsed.verdict == CommandLineOptions::EmulatorOptions::Verdict::Clean)
    {
        parsed.verdict        = CommandLineOptions::EmulatorOptions::Verdict::Refused;
        parsed.refusalMessage = "Error: " + TextEncoding::WideToUtf8 (StockMachines::FormatUnknown (parsed.machine));
    }

    answered = parsed.verdict != CommandLineOptions::EmulatorOptions::Verdict::Clean;

    if (answered)
    {
        ShowCommandLineDialog (hInstance, parsed);

        // A help request was answered, so it succeeded. A refusal exits on the
        // status CassoCli spends on a command line it could not take, rather
        // than on the 1 the tail below gives a genuine failure.
        exitCode = (parsed.verdict == CommandLineOptions::EmulatorOptions::Verdict::Help)
                 ? 0 : kRefusedCommandLineStatus;
    }

    BAIL_OUT_IF (answered, S_OK);

    // --explore: the package's Open in Casso Explorer command. Nothing of the
    // emulator starts.
    if (!parsed.explore.empty())
    {
        hr = OpenInCassoExplorer (parsed.explore);
        exitCode = SUCCEEDED (hr) ? 0 : 1;
    }

    BAIL_OUT_IF (!parsed.explore.empty(), S_OK);

    machineName   = TextEncoding::NarrowToWide (parsed.machine);
    diskPaths     = { ToShellPath (parsed.disk1), ToShellPath (parsed.disk2), ToShellPath (parsed.disk3), ToShellPath (parsed.disk4) };
    disk1Path     = TextEncoding::NarrowToWide (parsed.disk1);
    disk2Path     = TextEncoding::NarrowToWide (parsed.disk2);
    tapePath      = TextEncoding::NarrowToWide (parsed.tape);
    titlePrefix   = TextEncoding::NarrowToWide (parsed.titlePrefix);
    traceCapacity = parsed.traceEntries;
    noImageWatch  = parsed.noImageWatch;

    shell->SetImageWatchDisabled (noImageWatch);
    shell->SetOpenDebuggerAtStart (parsed.openDebugger);
    shell->SetSavedStateChoice (parsed.savedState);

    if (parsed.hasSeed)
    {
        shell->SetPrngSeed (parsed.seed);
    }

    // --videorom replaces the character ROM of whatever machine boots, and of
    // any machine chosen later. A file that cannot be used stops the launch
    // rather than quietly booting with the machine's own font.
    hasVideoRom = !parsed.videoRom.empty();

    if (hasVideoRom)
    {
        videoRomSize = fs::file_size (fs::path (parsed.videoRom), videoRomError);
        isVideoRomOk = !videoRomError
                    && (videoRomSize == CharacterRomData::kSetSize || videoRomSize == CharacterRomData::kTwoSetSize);
        CBRN (isVideoRomOk,
              format (L"Cannot use the video ROM {}.\nIt must be an existing 2 KB or 4 KB character generator ROM file.",
                      TextEncoding::NarrowToWide (parsed.videoRom)).c_str());

        hr = videoRomProbe.LoadFromFile (parsed.videoRom);
        CHRN (hr, L"Failed to load the --videorom file");

        shell->GetMachine().SetCharacterRomOverride (parsed.videoRom);
    }

    // --title: set before the window exists, so the first caption the shell
    // composes already carries the launcher's label.
    shell->SetWindowTitlePrefix (titlePrefix);
    shell->SetRunBlockAttachments (parsed.hdAttachments, parsed.smartPortAttachments);

    // --serial-log: opened before the machine is built, so the bridges built
    // with it write to the file from the first byte.
    if (parsed.serialLogRequested)
    {
        SYSTEMTIME  now = {};

        GetLocalTime (&now);

        serialLogPath = parsed.serialLog.empty()
                      ? EmulatorShell::GetDefaultSerialLogPath (AssetBootstrap::GetAssetBaseDirectory(), now)
                      : fs::path (TextEncoding::NarrowToWide (parsed.serialLog));

        hr = shell->OpenSerialLog (serialLogPath);
        CHRN (hr, format (L"Could not open the serial log file:\n{}", serialLogPath.wstring()).c_str());
    }

    // --updated / --cleanup-old: a relaunch by a finished zip update, which
    // removes the old files once the process that ran them has exited.
    shell->GetUpdater().SetUpdateLaunch (parsed.wasUpdated, (DWORD) parsed.cleanupOldPid);

    // --trace: size the CPU ring before the CPU thread starts, so an
    // illegal-opcode/__debugbreak or any unhandled exception flushes the
    // trace to a file on the way out through CrashFilter.
    if (traceCapacity > 0)
    {
        shell->SetTraceCapacity (traceCapacity);
        s_pTraceShell = shell.get();
    }

    // Make sure a Machines/ directory exists with at least the stock
    // JSON configs (extracts embedded resources on first run if the
    // user is running a loose casso.exe with no Machines/ folder).
    {
        HRESULT  hrBoot   = AssetBootstrap::EnsureMachineConfigs (hInstance, parsed.machine);
        HRESULT  hrThemes = S_OK;
        HRESULT  hrSounds = S_OK;
        HRESULT  hrFont   = S_OK;



        IGNORE_RETURN_VALUE (hrBoot, S_OK);

        // Extract the three built-in UI themes alongside the
        // machine configs so the very first launch has chrome to
        // render. User-authored Themes/<MyTheme>/ entries are
        // preserved — the planner only ever touches built-in dirs.
        hrThemes = AssetBootstrap::EnsureThemes (hInstance);
        IGNORE_RETURN_VALUE (hrThemes, S_OK);

        // Extract the ImageWriter II mechanical sound set next to the machine
        // configs and themes so the printer preview has audio on first launch.
        hrSounds = AssetBootstrap::EnsureImageWriterSounds (hInstance);
        IGNORE_RETURN_VALUE (hrSounds, S_OK);

        hrSounds = AssetBootstrap::EnsureDriveSounds (hInstance);
        IGNORE_RETURN_VALUE (hrSounds, S_OK);

        // Register the Apple keycap glyphs with DirectWrite before any window
        // exists, since a text format caches the fallback it was built with
        // and the renderers are per window.
        hrFont = AssetBootstrap::RegisterSymbolFont (hInstance);
        IGNORE_RETURN_VALUE (hrFont, S_OK);
    }

    // --launch boots a temporary copy of the saved machine, --open and
    // --prompt-for-machine place an image in a saved machine or a copy; otherwise the
    // saved machine boots.
    if (!parsed.launch.empty())
    {
        hr = LoadLaunchConfig (hInstance, parsed, machineName, disk1Path, disk2Path, userExited, config);
    }
    else if (!parsed.open.empty() || !parsed.choose.empty())
    {
        hr = LoadOpenConfig (hInstance, parsed, machineName, disk1Path, userExited, config);
    }
    else
    {
        hr = LoadSavedMachineConfig (hInstance, parsed, machineName, disk1Path,
                                     std::ranges::any_of (diskPaths, [] (const string & path) { return !path.empty(); }) || !tapePath.empty(),
                                     userExited, config);
    }

    CHR (hr);
    BAIL_OUT_IF (userExited, S_OK);

    // The boot disk picker can choose drive 1's disk, and --launch can put its
    // images in drives 1 and 2.
    diskPaths[0] = fs::path (disk1Path).string();
    diskPaths[1] = fs::path (disk2Path).string();

    // --disk3 and --disk4 are for an Apple /// with that many drives.
    for (size_t drive = Disk2Controller::kDriveCount; drive < diskPaths.size(); drive++)
    {
        bool  isOnMachine = diskPaths[drive].empty() || (int) drive < GetFloppyDriveCount (config);

        CBRN (isOnMachine, format (L"This machine has no drive {}.", drive + 1).c_str());
    }

    // Initialize emulator. EmulatorShell::Initialize records the
    // chosen machine into GlobalUserPrefs.lastSelectedMachine and
    // flushes it to UserPrefs.json so the next launch boots the
    // same machine without --machine.
    hr = shell->Initialize (hInstance, machineName, config,
                            diskPaths,
                            fs::path (tapePath).string());
    CHRN (hr, L"Failed to initialize emulator");

    // Run message loop

    // No trace dump on a normal exit: --trace can stay on for weeks waiting
    // for a fault, and a file on every exit would bury the one that matters.
    // Debug > Save CPU trace writes it on request, and TraceCrashFilter on a
    // crash.
    exitCode = shell->RunMessageLoop();

    // Success falls into the same tail the bails jump to: clearing the trace
    // back-pointer must happen exactly once, on every path, before the shell
    // it points at is destroyed.
Error:
    s_pTraceShell = nullptr;

    // exitCode is still 0 for any bail, including BAIL_OUT_IF (userExited) --
    // dismissing a startup dialog is a clean exit, not a failure.
    //
    // Anything still queued was never shown, because the window that drains
    // the queue never appeared. Show it the one way left before exiting with
    // a failure code.
    if (FAILED (hr))
    {
        EmulatorShell::ShowPendingNotificationsWithoutWindow();
        exitCode = 1;
    }

    return exitCode;
}





