#include "Pch.h"


#include "CassoExplorer/CassoExplorerShell.h"
#include "CassoExplorer/Model/HostFolderNames.h"
#include "CassoExplorer/Model/HostFolderReader.h"
#include "DiskCheck/BootSounds.h"
#include "AssetBootstrap.h"
#include "BuildInfo.h"
#include "Core/TextEncoding.h"
#include "Core/PathResolver.h"
#include "Core/WalkthroughOptOut.h"
#include "CassoExplorer/ExplorerUpdaterHost.h"
#include "CassoExplorer/ExplorerWindowFinder.h"
#include "CassoExplorer/InspectorWindowSet.h"
#include "CassoExplorer/Model/KnownFolderStore.h"
#include "CassoExplorer/Model/LaunchCommand.h"
#include "CassoExplorer/Model/CassoLinkShimBuilder.h"
#include "Seams/Win32NetworkAdapters.h"
#include "CassoExplorer/Model/CassoImagesListing.h"
#include "CassoExplorer/Model/DiskImageCatalog.h"
#include "CassoExplorer/Picker/ExplorerPickerHost.h"
#include "CassoExplorer/Picker/StartupDiskPicker.h"
#include "Seams/Win32FolderWatcher.h"
#include "Shell/Components/ShellUpdater.h"
#include "Seams/Win32IntentChannel.h"
#include "Core/AppMessages.h"
#include "Config/FileAssociations.h"
#include "Config/ShellExtensionRegistration.h"





static constexpr const wchar_t *  s_kpszRomTitle = L"Machine ROM download";
static constexpr const wchar_t *  s_kpszRomText  = L"Casso Explorer boots each disk image on an emulated Apple to check that it runs and to capture a screenshot for its thumbnail. "
                                                   L"The ROMs of these machines aren't installed. Download them?";





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShell::WindowSlot
//
//  The window is last, since it has references to everything before it, and
//  is released first.
//
////////////////////////////////////////////////////////////////////////////////

struct CassoExplorerShell::WindowSlot
{
    std::unique_ptr<Win32FolderWatcher>    watcher;
    std::unique_ptr<Win32IntentChannel>    intents;
    std::unique_ptr<CassoExplorerBrowser>  browser;
    std::unique_ptr<CassoExplorerActions>  actions;
    std::unique_ptr<CassoExplorerWindow>   window;
    bool                                   closed = false;

    ~WindowSlot()
    {
        window.reset();
        actions.reset();
        browser.reset();
    }
};





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShell::CassoExplorerShell
//
//  Only an ADTPro server serves a folder, its own; every other connection is
//  given the empty one.
//
////////////////////////////////////////////////////////////////////////////////

CassoExplorerShell::CassoExplorerShell()
    : m_linkFolder (m_fs, m_fileIo),
      m_links (m_streams, m_linkFolder, m_fileIo),
      m_running (m_fs, m_processProbe, RunningCassoRegistry::GetDefaultFolder()),
      m_firewallChanges (m_networkChanges),
      m_announcements (LinkProgram::kAnnouncePort, &m_networkChanges),
      m_firewall (m_hostFirewall, &m_firewallChanges, Win32HostFirewall::ReadThisProgram())
{
    m_links.SetAnnouncements (&m_announcements);
    m_links.SetFirewall (&m_firewall);
    m_links.SetLogFolder (PathResolver::GetDataFolder() / L"Logs");
    m_links.SetPcAddressSource ([]
    {
        std::vector<NetworkAdapter>  adapters;
        HRESULT                      hr       = Win32NetworkAdapters::List (adapters);



        return SUCCEEDED (hr) ? CassoLinkShimBuilder::GetPcAddresses (adapters) : std::vector<std::wstring>();
    });
    m_links.SetFolderMaker ([this] (const std::wstring & path) -> std::unique_ptr<ICassoLinkFolder>
    {
        auto  folder = std::make_unique<CassoLinkFolder> (m_fs, m_fileIo);

        folder->SetFolder (path);
        return folder;
    });

    m_cards.SetConfirmElevation ([this] (const PhysicalDrive & drive) { return ConfirmElevation (drive); });

    StartBootWorker();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShell::~CassoExplorerShell
//
//  The windows go before COM, since their drop registrations and popups are
//  released with them. Files this process put on the clipboard are flushed
//  first, so they paste after it exits.
//
////////////////////////////////////////////////////////////////////////////////

CassoExplorerShell::~CassoExplorerShell()
{
    HRESULT  hr = S_OK;



    //  The windows' icon loaders queue images on the worker, and the
    //  worker's thread calls into m_links, so the windows go, then the worker.
    m_windows.clear();

    m_links.GetFullSendOptions().SetImageHandler (nullptr);

    //  The worker's thread ranks images through the sweep.
    if (m_bootWorker != nullptr)
    {
        m_bootWorker->SetRank  (nullptr);
        m_bootWorker->SetLevel (nullptr);
    }

    m_folderThumbnails.reset();
    m_bootWorker.reset();

    if (m_oleInitialized)
    {
        hr = OleFlushClipboard();
        IGNORE_RETURN_VALUE (hr, S_OK);

        OleUninitialize();
        m_oleInitialized = false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShell::StartBootWorker
//
//  Each disk image a connection writes is booted with no window on the
//  worker's thread, and the result goes to the connection it came through.
//  A boot isn't put off while a connection is busy: a Full Send is a pending
//  job for as long as its session lasts.
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerShell::StartBootWorker()
{
    std::error_code  error;



    m_bootedSound    = BootSounds::MakeBooted();
    m_notBootedSound = BootSounds::MakeDidNotBoot();
    m_bootWorker     = std::make_unique<ExplorerBootWorker> (m_thumbnails, BootCheck::BuildInstalled);

    m_bootWorker->SetManifestIo (&m_fileIo);
    m_bootWorker->SetOnCount ([this]() { m_pictures.NotifyReady (IDiskPictures::kQueueChanged); });
    m_pictures.SetQueuedCount ([this]() { return m_bootWorker != nullptr ? m_bootWorker->GetPending() : 0; });
    m_pictures.SetCurrent     ([this]() { return m_bootWorker != nullptr ? m_bootWorker->GetCurrent() : std::wstring(); });
    m_pictures.SetPendingCheck ([this] (const std::wstring & path) { return m_bootWorker != nullptr && m_bootWorker->IsPending (path); });
    m_pictures.SetBootFirst ([this] (const std::wstring & path) { if (m_bootWorker != nullptr) { m_bootWorker->BootFirst (path); } });
    m_bootWorker->SetGivenNames (&m_givenNames);

    m_folderThumbnails = std::make_unique<FolderThumbnails> (FolderThumbnails::Seams
    {
        FolderThumbnails::ListFiles,
        [this] (const std::wstring & path) { return m_pictures.IsChecked (path); },
        [this] (const FolderThumbnails::ImageFile & image) { return m_pictures.TryMarkQueued (image.path, image.bytes, image.time); },
        [this] (const std::wstring & path) { m_bootWorker->QueueFolderImage (path); },
        [this]() { m_bootWorker->RemoveFolderImages(); m_pictures.ForgetQueued(); },
        [this]() { return m_prefs.autoThumbnails && m_prefs.folderThumbnails; }
    }, GetTickCount64());

    m_bootWorker->SetRank  ([this] (const std::wstring & folder) { return m_folderThumbnails->GetRank (folder); });
    m_bootWorker->SetLevel ([this] (const std::wstring & path) { return m_folderThumbnails->GetLevel (path); });
    m_folderThumbnails->Start();
    m_bootWorker->SetDone ([this] (const ExplorerBootWorker::Result & result)
    {
        std::string  file = TextEncoding::WideToNarrow (std::filesystem::path (result.path).filename().wstring());
        std::string  boot = result.hasReport ? BootProbe::GetVerdictName (result.verdict) : "";

        if (!result.source.empty() && result.renamedFrom.empty())
        {
            m_links.NoteBoot (result.source, file, boot, ExplorerBootWorker::Describe (result), std::string(), result.fsCheck);
        }
        else if (!result.source.empty())
        {
            m_links.NoteBoot (result.source, result.renamedFrom, boot, ExplorerBootWorker::Describe (result), file, result.fsCheck);
        }

        if (!result.source.empty() && result.hasReport)
        {
            PlayBootSound (result);
        }

        //  An image no machine could be built for waits for the ROMs, which
        //  a window offers when it is posted the message. So does a 13-sector
        //  disk's image that didn't boot with the 13-sector ROM missing, and an
        //  Apple /// disk's with the Apple ///'s ROM missing.
        bool  wants13 = result.hasReport && result.verdict != BootVerdict::Booted
                        && std::find (result.missing.begin(), result.missing.end(), BootCheck::kRom13) != result.missing.end();

        bool  isUnbooted = !result.hasReport && !result.missing.empty();
        bool  wants3     = isUnbooted && result.machine == BootCheck::kApple3;

        if (isUnbooted || wants13)
        {
            std::lock_guard  lock (m_unbootedLock);

            m_unbooted.push_back ({ result.path, result.source });
            m_romsWanted   = m_romsWanted || (isUnbooted && !wants3);
            m_rom13Wanted  = m_rom13Wanted || wants13;
            m_rom3Wanted   = m_rom3Wanted || wants3;
        }

        if (result.hasReport || !result.missing.empty())
        {
            m_pictures.NotifyReady();
        }
    });

    m_links.GetFullSendOptions().SetImageHandler ([this] (const std::string & link, const std::string & path, const std::string & model)
    {
        m_bootWorker->Queue (TextEncoding::NarrowToWide (path), model, link);
    });

    //  A thumbnail set or removed by Casso, by CassoCli or by another window
    //  of Casso Explorer is drawn in place of the one in view.
    std::filesystem::create_directories (ThumbnailStore::GetDefaultFolder(), error);

    m_cacheWatcher.Watch (TextEncoding::WideToNarrow (ThumbnailStore::GetDefaultFolder().wstring()), [this] (const std::string & path)
    {
        if (ThumbnailStore::IsUserChange (TextEncoding::NarrowToWide (path)))
        {
            m_pictures.NotifyReady (IDiskPictures::kPicturesChanged);
        }
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShell::QueueBoot
//
//  A disk image in a list with no thumbnail, from an icon loader's thread,
//  when Options has thumbnails made automatically.
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerShell::QueueBoot (const std::wstring & path)
{
    if (m_bootWorker != nullptr && m_prefs.autoThumbnails)
    {
        m_bootWorker->Queue (path, std::string());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShell::PlayBootSound
//
//  The sound for an image a connection wrote, where Options has the PC
//  for the sounds: the failure's for an image that did not boot, has
//  unreadable sectors or has a bad file system, and the success's for any
//  other. A sound in progress, as a cassette bootstrap's is, isn't stopped
//  for it.
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerShell::PlayBootSound (const ExplorerBootWorker::Result & result)
{
    const std::vector<Byte>  * sound = !result.isComplete || result.verdict == BootVerdict::DidNotBoot ? &m_notBootedSound : &m_bootedSound;
    bool                       onPc  = m_prefs.bootSoundPlace == CassoExplorerPrefs::kBootSoundPc || m_prefs.bootSoundPlace == CassoExplorerPrefs::kBootSoundBoth;



    if (sound != nullptr && !sound->empty() && onPc)
    {
        PlaySoundW ((LPCWSTR) sound->data(), nullptr, SND_MEMORY | SND_ASYNC | SND_NOSTOP | SND_NODEFAULT);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShell::OfferBootRoms
//
//  The ROMs of the enhanced //e and the ][+, in one dialog, once in a run,
//  the 13-sector Disk II ROM in a second dialog, once, and the Apple ///'s in
//  a third. With them installed, each image that waited is booted again.
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerShell::OfferBootRoms (HWND hwnd, const DxuiTheme * theme)
{
    HRESULT                hr           = S_OK;
    bool                   downloaded   = false;
    bool                   downloaded13 = false;
    bool                   downloaded3  = false;
    std::string            error;
    std::vector<Unbooted>  waiting;



    if (m_romsWanted && !m_romsOffered)
    {
        m_romsOffered = true;

        hr = AssetBootstrap::OfferMachineRoms (hwnd, theme, { TextEncoding::NarrowToWide (BootCheck::kEnhanced), TextEncoding::NarrowToWide (BootCheck::kPlus) },
                                               s_kpszRomTitle, s_kpszRomText, downloaded, error);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    if (m_rom13Wanted && !m_rom13Offered)
    {
        m_rom13Offered = true;

        hr = AssetBootstrap::OfferOptionalRomDownload (hwnd, theme, BootCheck::kRom13, L"Disk II ROM download",
                                                       L"A 13-sector disk boots only from a Disk II with the 13-sector boot ROM, which isn't installed. "
                                                       L"Casso Explorer boots such a disk on an emulated Apple ][ plus with it. Download it?",
                                                       downloaded13, error);
        IGNORE_RETURN_VALUE (hr, S_OK);

        downloaded = downloaded || downloaded13;
    }

    if (m_rom3Wanted && !m_rom3Offered)
    {
        m_rom3Offered = true;

        hr = AssetBootstrap::OfferMachineRoms (hwnd, theme, { TextEncoding::NarrowToWide (BootCheck::kApple3) }, s_kpszRomTitle, s_kpszRomText, downloaded3, error);
        IGNORE_RETURN_VALUE (hr, S_OK);

        downloaded = downloaded || downloaded3;
    }

    if (downloaded)
    {
        {
            std::lock_guard  lock (m_unbootedLock);

            waiting.swap (m_unbooted);
        }

        m_pictures.ForgetQueued();

        for (const Unbooted & image : waiting)
        {
            m_bootWorker->Queue (image.path, std::string(), image.source);
        }

        m_pictures.NotifyReady();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShell::ParseArguments
//
//  `--owner` takes the decimal the emulator writes; `--title` takes the rest
//  of one argument, which the emulator quotes. Either may be given once.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoExplorerShell::ParseArguments (const std::vector<std::wstring> & arguments, CassoExplorerLaunchOptions & outOptions)
{
    HRESULT  hr    = S_OK;
    size_t   i     = 0;
    bool     valid = true;



    outOptions = CassoExplorerLaunchOptions();

    for (i = 0; i < arguments.size() && valid; i++)
    {
        const std::wstring &  argument = arguments[i];
        bool                  hasValue = i + 1 < arguments.size();
        bool                  isSwitch = argument.rfind (L"--", 0) == 0 || (argument.size() > 1 && argument[0] == L'/' && argument.find_first_of (L"\\:") == std::wstring::npos);

        if (argument == L"--owner" && hasValue && !outOptions.hasOwner)
        {
            const std::wstring &  value  = arguments[++i];
            wchar_t *             end    = nullptr;
            uint64_t              handle = 0;

            valid = !value.empty() && iswdigit (value[0]);

            if (valid)
            {
                handle = wcstoull (value.c_str(), &end, 10);
                valid  = end != nullptr && *end == L'\0' && handle != 0;
            }

            if (valid)
            {
                outOptions.owner    = (HWND) (UINT_PTR) handle;
                outOptions.hasOwner = true;
            }
            else
            {
                outOptions.refusal = L"--owner takes a window handle in decimal, not \"" + value + L"\".";
            }
        }
        else if (argument == L"--title" && hasValue && outOptions.titlePrefix.empty())
        {
            outOptions.titlePrefix = arguments[++i];
        }
        else if (argument == L"--updated")
        {
            outOptions.wasUpdated = true;
        }
        else if (argument == L"--cleanup-old" && hasValue)
        {
            outOptions.cleanupOldPid = (DWORD) wcstoul (arguments[++i].c_str(), nullptr, 10);
        }
        else if ((argument == L"--new-window" || argument == L"/n" || argument == L"/separate") && !outOptions.newWindow)
        {
            outOptions.newWindow = true;
        }
        else if (argument.starts_with (L"/select,") && argument.size() > 8 && outOptions.selectPath.empty())
        {
            outOptions.selectPath = argument.substr (8);
        }
        else if (argument == L"/select" && hasValue && outOptions.selectPath.empty())
        {
            outOptions.selectPath = arguments[++i];
        }
        else if (argument == L"--full-send-save-reads")
        {
            outOptions.saveReads = true;
        }
#if defined (_DEBUG)
        else if (argument == L"--link-faults" && hasValue && outOptions.linkFaults.empty())
        {
            const std::wstring &  value   = arguments[++i];
            HRESULT               hrParse = LinkFault::Parse (TextEncoding::WideToNarrow (value), outOptions.linkFaults);

            valid = SUCCEEDED (hrParse) && !outOptions.linkFaults.empty();

            if (!valid)
            {
                outOptions.refusal = L"--link-faults takes a list such as pc:flip@40;apple:unreadable@T17S3, not \"" + value + L"\".";
            }
        }
        else if (argument == L"--link-ignore-card")
        {
            outOptions.linkIgnoreCard = true;
        }
#endif
        else if (!argument.empty() && !isSwitch && outOptions.openPath.empty())
        {
            outOptions.openPath = argument;
        }
        else
        {
            valid              = false;
            outOptions.refusal = L"Casso Explorer does not take \"" + argument + L"\" here. It takes a path to open, /select,<file>, --owner <handle>, --title <label> and --new-window.";
        }
    }

    CBREx (valid, E_INVALIDARG);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShell::SplitArguments
//
//  CommandLineToArgvW reads its first argument as a program name, so one is
//  supplied and dropped, and the first real argument is split by the rules
//  for every other.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> CassoExplorerShell::SplitArguments (const std::wstring & commandLine)
{
    int                        count = 0;
    LPWSTR                   * parts = CommandLineToArgvW ((L"CassoExplorer.exe " + commandLine).c_str(), &count);
    std::vector<std::wstring>  arguments;
    int                        i     = 0;



    for (i = 1; parts != nullptr && i < count; i++)
    {
        arguments.push_back (parts[i]);
    }

    LocalFree (parts);

    return arguments;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShell::MakeForwardedArguments
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CassoExplorerShell::MakeForwardedArguments (const CassoExplorerLaunchOptions & options)
{
    std::vector<std::wstring>  arguments;
    std::wstring               text;



    if (options.hasOwner)
    {
        arguments.push_back (L"--owner");
        arguments.push_back (std::to_wstring ((uint64_t) (UINT_PTR) options.owner));
    }

    if (!options.titlePrefix.empty())
    {
        arguments.push_back (L"--title");
        arguments.push_back (options.titlePrefix);
    }

    if (options.newWindow)
    {
        arguments.push_back (L"--new-window");
    }

    if (!options.selectPath.empty())
    {
        arguments.push_back (L"/select," + options.selectPath);
    }

    if (!options.openPath.empty())
    {
        arguments.push_back (options.openPath);
    }

    for (const std::wstring & argument : arguments)
    {
        text += (text.empty() ? L"" : L" ") + LaunchCommand::QuoteArgument (argument);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShell::GetFullPath
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CassoExplorerShell::GetFullPath (const std::wstring & path)
{
    constexpr DWORD  kLongPathChars = 32768;



    std::wstring  full   (kLongPathChars, L'\0');
    DWORD         length = path.empty() ? 0 : GetFullPathNameW (path.c_str(), (DWORD) full.size(), full.data(), nullptr);



    full.resize (length < full.size() ? length : 0);

    return full;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShell::SelectOpenedFile
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerShell::SelectOpenedFile (const std::wstring & fullPath, bool isFile, CassoExplorerLaunchOptions & options)
{
    if (isFile && !HostFolderReader::IsSupportedImage (fullPath))
    {
        options.selectPath = fullPath;
        options.openPath.clear();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShell::ForwardToWindow
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerShell::ForwardToWindow (HWND hwnd, ULONG_PTR id, const std::wstring & text)
{
    constexpr UINT  kSendTimeoutMs = 5000;



    COPYDATASTRUCT  copy   = {};
    DWORD_PTR       result = 0;
    LRESULT         sent   = 0;



    copy.dwData = id;
    copy.cbData = (DWORD) (text.size() * sizeof (wchar_t));
    copy.lpData = (void *) text.data();

    sent = SendMessageTimeoutW (hwnd, WM_COPYDATA, 0, (LPARAM) &copy, SMTO_ABORTIFHUNG, kSendTimeoutMs, &result);
    IGNORE_RETURN_VALUE (sent, 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShell::PlanFirstLaunch
//
//  The tabs in the preferences are the first window's from the build before
//  sessions; they are read once, when there is no session yet, and opened
//  in one window at the preferences' placement.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<CassoExplorerWindowRequest> CassoExplorerShell::PlanFirstLaunch (
    const CassoExplorerLaunchOptions               & options,
    const std::vector<CassoExplorerSessionWindow>  & session,
    const CassoExplorerPrefs                       & prefs)
{
    std::vector<CassoExplorerWindowRequest>  requests;
    CassoExplorerWindowRequest               request;



    if (!options.newWindow && !session.empty())
    {
        for (const CassoExplorerSessionWindow & window : session)
        {
            CassoExplorerWindowRequest  restored;

            restored.tabs      = window.tabs;
            restored.activeTab = window.activeTab;
            restored.placement = window.placement;

            requests.push_back (std::move (restored));
        }
    }
    else
    {
        if (!options.newWindow)
        {
            for (const Location & location : prefs.tabs)
            {
                BrowserModel::Tab  tab;

                tab.location = location;
                request.tabs.push_back (std::move (tab));
            }

            request.placement = prefs.placement;
        }

        requests.push_back (std::move (request));
    }

    requests.front().openPath   = options.openPath;
    requests.front().selectPath = options.selectPath;
    requests.front().owner      = options.owner;

    return requests;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShell::PlanForwardedLaunch
//
////////////////////////////////////////////////////////////////////////////////

CassoExplorerWindowRequest CassoExplorerShell::PlanForwardedLaunch (const CassoExplorerLaunchOptions & options, const CassoExplorerPrefs::Placement & from)
{
    CassoExplorerWindowRequest  request;



    request.openPath   = options.openPath;
    request.selectPath = options.selectPath;
    request.owner      = options.owner;
    request.placement  = from;
    request.cascade    = from.valid;

    return request;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShell::FrontWindow
//
//  A process launched by the emulator's menu item holds the foreground
//  permission the click granted, so it can pass it to the window it found.
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerShell::FrontWindow (HWND hwnd)
{
    BOOL  result = FALSE;



    if (IsIconic (hwnd))
    {
        result = ShowWindow (hwnd, SW_RESTORE);
        IGNORE_RETURN_VALUE (result, TRUE);
    }

    result = SetForegroundWindow (hwnd);
    IGNORE_RETURN_VALUE (result, TRUE);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShell::ChooseTheme
//
////////////////////////////////////////////////////////////////////////////////

const DxuiTheme & CassoExplorerShell::ChooseTheme (const std::string   & theme,
                                             bool                  systemDark,
                                             const DxuiLightTheme & light,
                                             const DxuiDarkTheme  & dark)
{
    if (theme == CassoExplorerPrefs::kThemeLight)
    {
        return light;
    }

    if (theme == CassoExplorerPrefs::kThemeDark)
    {
        return dark;
    }

    if (systemDark)
    {
        return dark;
    }

    return light;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShell::ComposeTitle
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CassoExplorerShell::ComposeTitle (const std::wstring & titlePrefix, const std::wstring & buildInfo)
{
    std::wstring  title;



    if (!titlePrefix.empty())
    {
        title = titlePrefix + L" - ";
    }

    title += kAppName;

    //  Stated outright, since a version and a timestamp do not say "debug" to
    //  anyone reading them, and a debug build is several times slower.
    if (!buildInfo.empty())
    {
        title += L" [Debug] - " + buildInfo;
    }

    return title;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShell::NotifyUser
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerShell::NotifyUser (const wchar_t * message)
{
    int  choice = 0;



    choice = MessageBoxW (nullptr, message != nullptr ? message : L"", kAppName, MB_OK | MB_ICONERROR | MB_TASKMODAL);
    IGNORE_RETURN_VALUE (choice, IDOK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShell::ReportAssertion
//
//  One dialog at a time, and never while one is already up: a message box
//  runs its own loop and can dispatch the paint that failed, which would stack
//  a second box on the first. A debugger attached gets the break instead.
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerShell::ReportAssertion (const wchar_t * message)
{
    static std::atomic<bool>  reporting;
    int                       choice = IDIGNORE;



    if (IsDebuggerPresent())
    {
        __debugbreak();
        return;
    }

    if (reporting.exchange (true))
    {
        return;
    }

    choice = MessageBoxW (nullptr, message != nullptr ? message : L"", L"Casso Explorer assertion failed",
                          MB_ABORTRETRYIGNORE | MB_ICONERROR | MB_TASKMODAL);

    reporting = false;

    if (choice == IDABORT)
    {
        ExitProcess (3);
    }

    if (choice == IDRETRY)
    {
        __debugbreak();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShell::StartLinkFaults
//
//  A Debug build's fault injection: the Apple's program is built with the
//  Fault command, --link-faults's list is armed, and each fault applied
//  outside a connection is logged. With --link-ignore-card, every Apple is
//  treated as having no free language card.
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerShell::StartLinkFaults()
{
    LinkFaults::Enable();
    LinkFaults::SetFreeCardIgnored (m_options.linkIgnoreCard);
    LinkFaults::SetReporter ([this] (const std::string & text) { m_links.AppendLogRow (kFaultLogName, text); });
    LinkFaults::Arm (m_options.linkFaults);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShell::RunInspectorPicker
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoExplorerShell::RunInspectorPicker (HWND owner, PickerRequest request, PickerOutcome & outOutcome)
{
    HRESULT                       hr       = S_OK;
    ExplorerPickerHost::Services  services = { .listsStockDisks = true };
    ExplorerPickerHost            host (m_fs, m_containerIo, m_baseDir, services);



    host.Prepare (std::move (request), m_prefs.theme, owner, false);

    hr = host.RunModal (m_instance);

    outOutcome = host.GetOutcome();

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShell::DescribeInspectedPath
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CassoExplorerShell::DescribeInspectedPath (const std::wstring & path)
{
    std::wstring  text = m_cards.DescribePartition (path);



    return text.empty() ? DiskImageCatalog::GetPartitionTitle (m_containerIo, path) : text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShell::Initialize
//
//  COM first, because the drag source and drop target in each browser
//  need OLE, and OLE initialization has to precede any window that registers
//  for drops. The known folders are read once here; each window's tree reads
//  them from its model after that. Then the windows the launch plans.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoExplorerShell::Initialize (HINSTANCE instance, const CassoExplorerLaunchOptions & options, const CassoExplorerPrefs & prefs, int showCommand)
{
    HRESULT                                  hr         = S_OK;
    HRESULT                                  hrSession  = S_OK;
    std::vector<KnownFolderStore::Entry>     entries;
    std::vector<CassoExplorerSessionWindow>  session;
    std::vector<CassoExplorerWindowRequest>  requests;
    CassoExplorerWindow                    * window     = nullptr;
    bool                                     opened     = false;



    m_options     = options;
    m_prefs       = prefs;
    m_instance    = instance;
    m_showCommand = showCommand;
    m_baseDir     = AssetBootstrap::GetAssetBaseDirectory().wstring();
    m_inspectors  = std::make_unique<InspectorWindowSet> (m_imageWatcher, m_prefs.diskInspector, InspectorWindowSet::Seams { .fileIo = &m_containerIo, .explorer = this, .describePath = [this] (const std::wstring & path) { return DescribeInspectedPath (path); }, .filesystemChoices = &m_prefs.filesystemChoices, .blockMaps = BlockMapStore::GetDefaultFolder().empty() ? nullptr : &m_blockMaps, .dialogs = &m_inspectorDialogs });

#if defined (_DEBUG)
    StartLinkFaults();
#endif

    hr = OleInitialize (nullptr);
    CHR (hr);

    m_oleInitialized = true;

    {
        KnownFolderStore  store (m_fs, m_baseDir);
        bool     pruned  = false;
        HRESULT  hrPrune = store.RemoveMissing (pruned);
        HRESULT  hrLoad  = store.Load (entries);

        IGNORE_RETURN_VALUE (hrPrune, S_OK);

        IGNORE_RETURN_VALUE (hrLoad, S_OK);
    }

    m_knownFolders = KnownFolderStore::ListRootFolders (m_fs, m_baseDir, entries);

    m_updaterHost = std::make_unique<ExplorerUpdaterHost> (m_fs, m_baseDir, m_options.titlePrefix);

    hr = m_updaterHost->Create (instance);
    CHR (hr);

    m_updaterHost->GetUpdater().SetUpdateLaunch (m_options.wasUpdated, m_options.cleanupOldPid);

    //  A session that cannot be read is no session.
    hrSession = CassoExplorerSession::Load (m_fs, m_baseDir, session);
    IGNORE_RETURN_VALUE (hrSession, S_OK);

    requests = PlanFirstLaunch (m_options, session, m_prefs);

    //  Saved once every window is open, rather than as each opens and before
    //  the rest of the session has.
    m_initializing = true;

    for (CassoExplorerWindowRequest & request : requests)
    {
        window = OpenWindow (std::move (request));
        opened = opened || window != nullptr;
    }

    m_initializing = false;
    CBR (opened);

    SaveSession();

    m_updaterHost->PostAutomaticCheck();
    ShellExtensionRegistration::StartInstallRegistration();
    FileAssociations::StartInstallRegistration();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShell::ConfigureBrowser
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerShell::ConfigureBrowser (CassoExplorerBrowser & browser)
{
    const std::optional<std::filesystem::path> &  demos = AssetBootstrap::GetDemosDirectory();



    browser.GetTreeModel().SetKnownFolders (m_knownFolders);
    browser.GetTreeModel().SetDrives (HostFolderNames::GetDriveRoots());
    browser.GetHostFolders().SetLocalizedNameLookup (&HostFolderNames::GetLocalizedFolderName);
    browser.SetPhysicalCards (&m_cards);

    browser.SetRecentLoads ([this] () { return CassoImagesListing::LoadRecent (m_fs, m_baseDir); });

    //  The stock and demo disks under the Casso node, to open or copy out.
    browser.SetStockDisks (StartupDiskPicker::GetEveryStockDisk());
    browser.GetTreeModel().SetStockDisksShown (true);
    browser.SetDemoDisks (StartupDiskPicker::GetEveryDemoDisk (browser.GetFileIo()));
    browser.GetTreeModel().SetDemoDisksShown (true);

    if (demos.has_value())
    {
        browser.GetTreeModel().SetSampleDisksFolder ((*demos / L"Samples").wstring());
    }

    browser.GetTreeModel().SetDirectoryProbe (&HostFolderNames::IsReadableDirectory);
    browser.GetTreeModel().SetMediaProbe (&HostFolderNames::IsMediaPresent);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShell::OpenWindow
//
//  A write to an image signals any Casso with it mounted to reload it, and
//  the reply is sent to the window that wrote. CassoLink notifications are
//  posted to the newest window, which passes them to every window.
//
////////////////////////////////////////////////////////////////////////////////

CassoExplorerWindow * CassoExplorerShell::OpenWindow (CassoExplorerWindowRequest request)
{
    HRESULT                        hr      = S_OK;
    std::unique_ptr<WindowSlot>    slot    = std::make_unique<WindowSlot>();
    CassoExplorerWindow::Context   context;
    CassoExplorerWindow          * window  = nullptr;
    UINT_PTR                       owner   = (UINT_PTR) request.owner;   // a value, read before the request is moved
    BOOL                           marked  = FALSE;



    slot->watcher = std::make_unique<Win32FolderWatcher>();
    slot->intents = std::make_unique<Win32IntentChannel>();
    slot->browser = std::make_unique<CassoExplorerBrowser> (m_fs, m_containerIo);
    slot->actions = std::make_unique<CassoExplorerActions> (*slot->browser, m_fs);

    slot->browser->GetOperations().SetIntentChannel (slot->intents.get());
    ConfigureBrowser (*slot->browser);

    context.fs          = &m_fs;
    context.baseDir     = m_baseDir;
    context.titlePrefix = m_options.titlePrefix;
    context.request     = std::move (request);
    context.host        = this;
    context.watcher     = slot->watcher.get();
    context.links       = &m_links;

    //  For finding why a raw capture's image doesn't boot: the reads can be
    //  made into the image again (OnDemand_RealReads_BuildAWoz).
    m_links.GetFullSendOptions().SetSavingReads (m_options.saveReads);
    context.running     = &m_running;
    context.announced   = &m_announcements;
    context.firewall    = &m_firewall;
    context.cards       = &m_cards;
    context.pictures    = &m_pictures;

    m_records.SetFileIo (&m_cardIo);
    context.records     = ImageRecordStore::GetDefaultFolder().empty() ? nullptr : &m_records;
    context.givenNames  = &m_givenNames;
    context.blockMaps   = BlockMapStore::GetDefaultFolder().empty() ? nullptr : &m_blockMaps;
    context.help        = &m_help;

    context.folderThumbnails = m_folderThumbnails.get();
    context.walkthroughsOff  = WalkthroughOptOut::IsSet();

    slot->window = std::make_unique<CassoExplorerWindow> (*slot->browser, *slot->actions, m_prefs, std::move (context));

#if defined (_DEBUG)
    hr = slot->window->Open (m_instance, ComposeTitle (m_options.titlePrefix, GetCassoBuildInfo()), m_showCommand);
#else
    hr = slot->window->Open (m_instance, ComposeTitle (m_options.titlePrefix, L""), m_showCommand);
#endif
    CHR (hr);

    slot->intents->SetSender (slot->window->GetHwnd());

    if (owner != 0)
    {
        marked = SetPropW (slot->window->GetHwnd(), ExplorerWindowFinder::kOwnerProperty, (HANDLE) owner);
        CWR (marked);
    }

    window = slot->window.get();
    m_windows.push_back (std::move (slot));

    //  The launch's nCmdShow value applies to the first window; the rest open
    //  normally.
    m_showCommand = SW_SHOWNORMAL;

    if (m_updaterHost != nullptr && m_updaterHost->GetWindow() == nullptr)
    {
        m_updaterHost->SetWindow (window);
    }

    if (!m_initializing)
    {
        SaveSession();
    }

Error:
    return window;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShell::GetWindowFor
//
////////////////////////////////////////////////////////////////////////////////

CassoExplorerWindow * CassoExplorerShell::GetWindowFor (HWND hwnd)
{
    CassoExplorerWindow  * found = nullptr;



    for (const std::unique_ptr<WindowSlot> & slot : m_windows)
    {
        if (!slot->closed && slot->window->GetHwnd() == hwnd)
        {
            found = slot->window.get();
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShell::ForEachWindow
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerShell::ForEachWindow (const std::function<void (CassoExplorerWindow & window)> & fn)
{
    for (const std::unique_ptr<WindowSlot> & slot : m_windows)
    {
        if (!slot->closed)
        {
            fn (*slot->window);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShell::SelectInFolder
//
//  The first open window, drawn again, since a tab opened from outside its
//  input isn't otherwise drawn until it next has input. The window isn't
//  brought to the front.
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerShell::SelectInFolder (const std::wstring & path)
{
    for (const std::unique_ptr<WindowSlot> & slot : m_windows)
    {
        if (!slot->closed)
        {
            slot->window->SelectInFolder (path);
            slot->window->Invalidate();
            break;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShell::TransferRaw
//
//  Run by the first open window, which refreshes its list after an
//  overwrite.
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerShell::TransferRaw (HWND owner, const std::wstring & path, const InspectorRawTransfer & transfer)
{
    for (const std::unique_ptr<WindowSlot> & slot : m_windows)
    {
        if (!slot->closed)
        {
            slot->window->TransferRaw (owner, path, transfer);
            break;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShell::CloseWindow
//
//  The last window closed is written to the session; one closed while others
//  stay open is left out of it and added to m_closed, so the last close
//  writes every window of a quick run. CassoLink notifications move to another window. The
//  window itself is released once its own message has returned.
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerShell::CloseWindow (CassoExplorerWindow & window)
{
    WindowSlot  * closing = nullptr;
    bool          last    = false;



    for (const std::unique_ptr<WindowSlot> & slot : m_windows)
    {
        if (!slot->closed && slot->window.get() == &window)
        {
            closing = slot.get();
        }
    }

    if (closing == nullptr)
    {
        return;
    }

    last = std::count_if (m_windows.begin(), m_windows.end(), [] (const std::unique_ptr<WindowSlot> & slot) { return !slot->closed; }) == 1;

    //  Closing the last window exits the app, so the inspectors' unsaved
    //  edits are confirmed first, as File > Exit confirms them.
    if (last && !ConfirmInspectors())
    {
        return;
    }

    //  The last close's session is final, as File > Exit's is: any save after
    //  it, with nothing left open, would write an empty session over it.
    if (last)
    {
        SaveSessionWith (GetClosedRun (m_closed, GetTickCount64()));
        m_exiting = true;
    }
    else
    {
        m_closed.push_back (ClosedWindow { GetTickCount64(), window.GetSessionWindow() });
    }

    closing->closed = true;

    if (m_updaterHost != nullptr && m_updaterHost->GetWindow() == &window)
    {
        CassoExplorerWindow  * next = nullptr;

        for (const std::unique_ptr<WindowSlot> & slot : m_windows)
        {
            if (next == nullptr && !slot->closed)
            {
                next = slot->window.get();
            }
        }

        m_updaterHost->SetWindow (next);
    }

    window.CloseForApp();

    if (!last)
    {
        SaveSession();
    }

    ForEachWindow ([] (CassoExplorerWindow & open) { open.TakeLinkNotifications(); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShell::ExitAll
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerShell::ExitAll()
{
    if (!m_exiting && ConfirmInspectors())
    {
        EndSession();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShell::EndSession
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerShell::EndSession()
{
    if (m_exiting)
    {
        return;
    }

    SaveSession();
    m_exiting = true;

    //  The loop ends once no Explorer window is open, before a WM_CLOSE
    //  posted to an inspector arrives, so the inspectors close here, after
    //  their edits are confirmed.
    if (m_inspectors != nullptr)
    {
        m_inspectors->CloseAll();
    }

    CloseDialogs();

    if (m_updaterHost != nullptr)
    {
        m_updaterHost->SetWindow (nullptr);
    }

    for (const std::unique_ptr<WindowSlot> & slot : m_windows)
    {
        if (!slot->closed)
        {
            slot->closed = true;
            slot->window->CloseForApp();
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShell::ConfirmInspectors
//
//  Before the app exits: true when every inspector window can close.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoExplorerShell::ConfirmInspectors()
{
    return m_inspectors == nullptr || m_inspectors->ConfirmExit();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShell::CloseDialogs
//
//  A modal dialog's loop keeps the process running after its windows close,
//  so File > Exit closes every dialog open on this thread too: each visible
//  top-level window that isn't an explorer window.
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerShell::CloseDialogs()
{
    EnumThreadWindows (GetCurrentThreadId(), CloseDialog, 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShell::CloseDialog
//
////////////////////////////////////////////////////////////////////////////////

BOOL CALLBACK CassoExplorerShell::CloseDialog (HWND hwnd, LPARAM)
{
    wchar_t  className[64] = {};



    GetClassNameW (hwnd, className, (int) std::size (className));

    if (IsWindowVisible (hwnd) && wcscmp (className, ExplorerWindowFinder::GetWindowClass()) != 0)
    {
        PostMessageW (hwnd, WM_CLOSE, 0, 0);
    }

    return TRUE;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShell::SaveSession
//
//  Once every window is closing for the app, the session written then is final.
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerShell::SaveSession()
{
    SaveSessionWith ({});
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShell::SaveSessionWith
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerShell::SaveSessionWith (const std::vector<CassoExplorerSessionWindow> & closed)
{
    HRESULT                                  hr      = S_OK;
    std::vector<CassoExplorerSessionWindow>  session = GetOpenSession();
    std::string                              prefs;



    //  Not while the session's windows are opening: the first one open would
    //  write a session without the rest.
    if (m_exiting || m_initializing)
    {
        return;
    }

    session.insert (session.end(), closed.begin(), closed.end());

    m_writer.Write (CassoExplorerSession::GetFilePath (m_baseDir), CassoExplorerSession::Write (session));

    hr = m_prefs.ToText (prefs);

    if (SUCCEEDED (hr))
    {
        m_writer.Write (CassoExplorerPrefs::GetFilePath (m_baseDir), std::move (prefs));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShell::GetClosedRun
//
////////////////////////////////////////////////////////////////////////////////

std::vector<CassoExplorerSessionWindow> CassoExplorerShell::GetClosedRun (const std::vector<ClosedWindow> & closed, ULONGLONG nowMs)
{
    std::vector<CassoExplorerSessionWindow>  run;
    ULONGLONG                                later = nowMs;
    size_t                                   i     = closed.size();



    while (i > 0 && closed[i - 1].closedMs <= later && later - closed[i - 1].closedMs <= kCloseRunMs)
    {
        i--;
        later = closed[i].closedMs;
        run.insert (run.begin(), closed[i].window);
    }

    return run;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShell::GetOpenSession
//
////////////////////////////////////////////////////////////////////////////////

std::vector<CassoExplorerSessionWindow> CassoExplorerShell::GetOpenSession() const
{
    std::vector<CassoExplorerSessionWindow>  session;



    for (const std::unique_ptr<WindowSlot> & slot : m_windows)
    {
        if (!slot->closed)
        {
            session.push_back (slot->window->GetSessionWindow());
        }
    }

    return session;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShell::RunLaunch
//
//  A launch with a path alone opens it in a tab of the window in front.
//  Any other launch's window steps down and right from the window in front,
//  and comes forward itself. A command line that does not parse opens
//  nothing; the launch that sent it had already checked it.
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerShell::RunLaunch (const std::wstring & arguments)
{
    HRESULT                        hr      = S_OK;
    CassoExplorerLaunchOptions     options;
    CassoExplorerPrefs::Placement  from;
    CassoExplorerWindow          * front   = GetWindowFor (GetForegroundWindow());
    CassoExplorerWindow          * opened  = nullptr;
    bool                           tabbed  = false;



    hr = ParseArguments (SplitArguments (arguments), options);
    CHR (hr);

    for (const std::unique_ptr<WindowSlot> & slot : m_windows)
    {
        if (!slot->closed && front == nullptr)
        {
            front = slot->window.get();
        }
    }

    if (front != nullptr)
    {
        from = front->GetPlacement();
    }

    //  A path alone, as File Explorer's Open in Casso Explorer passes, opens
    //  in a tab of the window in front, as File Explorer opens a folder. A
    //  /select picks the tab of that window already on the file's folder.
    tabbed = front != nullptr && (!options.openPath.empty() || !options.selectPath.empty()) && !options.newWindow && !options.hasOwner;

    //  The window is drawn again: a tab opened or switched to from here isn't
    //  otherwise drawn until the window next has input.
    if (tabbed && !options.selectPath.empty())
    {
        front->SelectInFolder (options.selectPath);
        front->Invalidate();
        FrontWindow (front->GetHwnd());
    }
    else if (tabbed)
    {
        front->OpenPathInNewTab (options.openPath);
        front->Invalidate();
        FrontWindow (front->GetHwnd());
    }

    BAIL_OUT_IF (tabbed, S_OK);

    opened = OpenWindow (PlanForwardedLaunch (options, from));
    CBR (opened != nullptr);

    FrontWindow (opened->GetHwnd());

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShell::HasOpenWindows
//
////////////////////////////////////////////////////////////////////////////////

bool CassoExplorerShell::HasOpenWindows() const
{
    return std::any_of (m_windows.begin(), m_windows.end(), [] (const std::unique_ptr<WindowSlot> & slot) { return !slot->closed; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShell::ReleaseClosedWindows
//
//  Between messages, never from inside one of the window's own.
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerShell::ReleaseClosedWindows()
{
    for (const std::unique_ptr<WindowSlot> & slot : m_windows)
    {
        if (slot->closed && slot->window != nullptr && slot->window->GetHwnd() != nullptr)
        {
            RemovePropW (slot->window->GetHwnd(), ExplorerWindowFinder::kOwnerProperty);
        }
    }

    std::erase_if (m_windows, [] (const std::unique_ptr<WindowSlot> & slot) { return slot->closed; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShell::GetWindow
//
//  The first open window, or null.
//
////////////////////////////////////////////////////////////////////////////////

HWND CassoExplorerShell::GetWindow() const
{
    HWND  hwnd = nullptr;



    for (const std::unique_ptr<WindowSlot> & slot : m_windows)
    {
        if (!slot->closed && hwnd == nullptr)
        {
            hwnd = slot->window->GetHwnd();
        }
    }

    return hwnd;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShell::CheckForUpdates
//
//  The dialog opens over the window that ran the command, so the indicator moves there.
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerShell::CheckForUpdates (HWND hwnd)
{
    CassoExplorerWindow  * window = GetWindowFor (hwnd);



    if (m_updaterHost != nullptr && window != nullptr)
    {
        m_updaterHost->SetWindow (window);
        m_updaterHost->GetUpdater().CheckForUpdatesNow();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShell::InspectDiskImages
//
//  A window that cannot be created is reported, and the windows for the
//  other images are opened after it.
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerShell::InspectDiskImages (HWND hwnd, const std::vector<std::wstring> & paths, const DxuiTheme & theme)
{
    HRESULT  hr = S_OK;



    for (const std::wstring & path : paths)
    {
        hr = (m_inspectors != nullptr) ? m_inspectors->Open (m_instance, hwnd, path, theme) : E_UNEXPECTED;

        if (FAILED (hr))
        {
            MessageBoxW (hwnd, std::format (L"The disk inspector could not open {} (0x{:08X}).", fs::path (path).filename().wstring(), (uint32_t) hr).c_str(), kAppName, MB_ICONWARNING);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShell::RepairDiskImage
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerShell::RepairDiskImage (HWND hwnd, const std::wstring & path, const DxuiTheme & theme)
{
    HRESULT  hr = (m_inspectors != nullptr) ? m_inspectors->Repair (m_instance, hwnd, path, theme) : E_UNEXPECTED;



    if (FAILED (hr))
    {
        MessageBoxW (hwnd, std::format (L"The disk inspector could not open {} (0x{:08X}).", fs::path (path).filename().wstring(), (uint32_t) hr).c_str(), kAppName, MB_ICONWARNING);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShell::CompareDiskImages
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerShell::CompareDiskImages (HWND hwnd, const std::wstring & pathA, const std::wstring & pathB, const DxuiTheme & theme)
{
    HRESULT  hr = (m_inspectors != nullptr) ? m_inspectors->Compare (m_instance, hwnd, pathA, pathB, theme) : E_UNEXPECTED;



    if (FAILED (hr))
    {
        MessageBoxW (hwnd, std::format (L"The disk inspector could not open {} (0x{:08X}).", fs::path (pathA).filename().wstring(), (uint32_t) hr).c_str(), kAppName, MB_ICONWARNING);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShell::SetInspectorTheme
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerShell::SetInspectorTheme (const DxuiTheme & theme)
{
    if (m_inspectors != nullptr)
    {
        m_inspectors->SetTheme (theme);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShell::OfferMouseToUpdater
//
//  Only the window with the indicator passes it mouse events.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoExplorerShell::OfferMouseToUpdater (HWND hwnd, const DxuiMouseEvent & ev)
{
    bool  isLeft  = ev.button == DxuiMouseButton::Left;
    bool  isTaken = false;



    if (m_updaterHost == nullptr || m_updaterHost->GetOwnerWindow() != hwnd)
    {
        return false;
    }

    if (ev.kind == DxuiMouseEventKind::Leave)
    {
        m_updaterHost->GetUpdater().OnMouseLeave();
    }
    else if (ev.kind == DxuiMouseEventKind::Move || (isLeft && (ev.kind == DxuiMouseEventKind::Down || ev.kind == DxuiMouseEventKind::Up)))
    {
        isTaken = m_updaterHost->GetUpdater().OfferMouseToUpdateIndicator (ev.kind, ev.positionDip.x, ev.positionDip.y);
    }

    return isTaken;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShell::WaitForUpdatedProcess
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerShell::WaitForUpdatedProcess (DWORD processId)
{
    constexpr DWORD  kWaitMs = 30000;



    HANDLE  process = (processId != 0) ? OpenProcess (SYNCHRONIZE, FALSE, processId) : nullptr;
    DWORD   waited  = WAIT_OBJECT_0;



    if (process != nullptr)
    {
        waited = WaitForSingleObject (process, kWaitMs);
        CloseHandle (process);
    }

    IGNORE_RETURN_VALUE (waited, WAIT_OBJECT_0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShell::RunMessageLoop
//
//  The loop runs while any window is open. The preferences are written once
//  it ends, whatever ended it.
//
////////////////////////////////////////////////////////////////////////////////

int CassoExplorerShell::RunMessageLoop()
{
    MSG      message = {};
    BOOL     got     = TRUE;
    HRESULT  hr      = S_OK;



    for (;;)
    {
        ReleaseClosedWindows();

        if (!HasOpenWindows())
        {
            break;
        }

        got = GetMessageW (&message, nullptr, 0, 0);

        if (got == 0 || got == -1)
        {
            break;
        }

        TranslateMessage (&message);
        DispatchMessageW (&message);
    }

    for (const std::unique_ptr<WindowSlot> & slot : m_windows)
    {
        slot->closed = true;
    }

    ReleaseClosedWindows();

    //  The inspector windows close with the app and are not reopened
    //  (FR-075); their state is saved with the rest.
    if (m_inspectors != nullptr)
    {
        m_inspectors->CloseAll();
    }

    //  The queued saves land first, so this one is the last.
    m_writer.Flush();

    hr = m_prefs.Save (m_baseDir, m_fs);
    IGNORE_RETURN_VALUE (hr, S_OK);

    if (m_updaterHost != nullptr)
    {
        m_updaterHost->Destroy();
        m_updaterHost->GetUpdater().CommitPendingUpdateAtExit();
    }

    return (got == -1) ? 1 : (got == 0) ? (int) message.wParam : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShell::ConfirmElevation
//
//  Sent to the foreground window, or the first one open, so the explanation
//  is a window of the UI thread whichever thread starts the broker. With no
//  window open the broker starts without it.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoExplorerShell::ConfirmElevation (const PhysicalDrive & drive)
{
    CassoExplorerWindow  * window    = GetWindowFor (GetForegroundWindow());
    std::wstring           card      = PhysicalCards::FormatDrive (drive);
    bool                   confirmed = true;



    for (const std::unique_ptr<WindowSlot> & slot : m_windows)
    {
        if (window == nullptr && !slot->closed)
        {
            window = slot->window.get();
        }
    }

    if (window != nullptr)
    {
        SendMessageW (window->GetHwnd(), (UINT) AppMessage::ExplorerElevation, (WPARAM) &confirmed, (LPARAM) &card);
    }

    return confirmed;
}





