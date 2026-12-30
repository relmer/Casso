#pragma once

#include "Pch.h"

#include "CassoLink/CassoLinkFolder.h"
#include "CassoLink/LinkFault.h"
#include "CassoExplorer/CassoExplorerActions.h"
#include "CassoExplorer/CassoExplorerBrowser.h"
#include "CassoExplorer/CassoExplorerWindow.h"
#include "CassoExplorer/ExplorerHelpWindow.h"
#include "CassoExplorer/ExplorerBootWorker.h"
#include "CassoExplorer/ICassoExplorerHost.h"
#include "CassoExplorer/Model/CassoLinkConnections.h"
#include "CassoExplorer/Model/DiskImagePictures.h"
#include "CassoExplorer/Model/FolderThumbnails.h"
#include "CassoExplorer/Model/CassoExplorerPrefs.h"
#include "CassoExplorer/Model/CassoExplorerSession.h"
#include "Config/BackgroundFileWriter.h"
#include "Config/Win32FileSystem.h"
#include "DiskCheck/GivenNames.h"
#include "DiskCheck/BlockMapStore.h"
#include "DiskCheck/ImageRecordStore.h"
#include "Devices/Disk/Win32ImageWatcher.h"
#include "Seams/Win32ByteStreamFactory.h"
#include "Seams/Win32DiskFileIo.h"
#include "Seams/CassoHostDialogs.h"
#include "Seams/Win32HostDialogs.h"
#include "Devices/Disk/Archives/ContainerDiskFileIo.h"
#include "Devices/Disk/Partitions/PhysicalCardFileIo.h"
#include "Devices/Disk/Partitions/PhysicalCards.h"
#include "Seams/RawDevice/Win32PhysicalCardHost.h"
#include "Seams/Win32LinkAnnouncements.h"
#include "Seams/Win32NetworkChanges.h"
#include "Seams/Win32FirewallChanges.h"
#include "Seams/Win32HostFirewall.h"
#include "Net/FirewallMonitor.h"
#include "Seams/IProcessProbe.h"
#include "CassoLink/RunningCassoRegistry.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerLaunchOptions
//
//  What CassoExplorer's command line asks for. The emulator launches it with
//  `--owner <window handle in decimal>` and, when it has one, `--title
//  <label>`; a launch from a shortcut has neither. A path, given once without
//  a switch, opens in a tab: a folder, a disk image, or a file's folder.
//  `--new-window` opens a window of its own on the path alone, rather than
//  the windows of the last session. File Explorer's `/select,<file>` opens
//  the file's folder with the file selected, in a tab already on that folder
//  when there is one; its `/n` and `/separate` are `--new-window`.
//
////////////////////////////////////////////////////////////////////////////////

struct CassoExplorerLaunchOptions
{
    HWND                    owner         = nullptr;
    bool                    hasOwner      = false;
    bool                    newWindow     = false;
    bool                    wasUpdated    = false;   // --updated: started by a finished update
    DWORD                   cleanupOldPid = 0;       // --cleanup-old <pid>: the process that ran the old files
    std::wstring            titlePrefix;
    std::wstring            openPath;
    std::wstring            selectPath;              // /select,<file>: the file to select in its folder
    std::wstring            refusal;
    std::vector<LinkFault>  linkFaults;              // --link-faults: a Debug build's alone
    bool                    linkIgnoreCard = false;  // --link-ignore-card: a Debug build's alone; every Apple is treated as having no free card
#if defined (_DEBUG)
    bool                    saveReads     = true;    // a raw capture's reads are saved beside its image, always in a Debug build
#else
    bool                    saveReads     = false;   // --full-send-save-reads: a raw capture's reads are saved beside its image
#endif
};





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerShell
//
//  The app: every Casso Explorer window, in one process, and the state they
//  share -- COM, the preferences, the CassoLink connections, the running
//  Cassos -- with what each window has of its own: a browser, its actions,
//  a folder watcher, and the intent channel for its writes.
//
//  ONE PROCESS. A second launch finds a window of this class and sends its
//  command line to that window's app, which opens the window; the launch
//  then exits. ONE WINDOW PER OWNER: a launch from an emulator that a window
//  already serves fronts that window instead, and opens its path there. The
//  owner is stored as a window property, which the launch reads back by
//  enumerating windows of this class.
//
//  THE SESSION IS THE WINDOWS LEFT STANDING. File > Exit, and Windows
//  signing out or shutting down, write every window for the next launch. A
//  window closed while others stay open is left out; the last window closed
//  is written, with every window closed in a quick run before it, as the
//  taskbar's Close all windows closes them one at a time. The session is
//  written as each window changes, so a process that never closes cleanly
//  reopens where it was.
//
////////////////////////////////////////////////////////////////////////////////

class ExplorerUpdaterHost;
class InspectorWindowSet;

class CassoExplorerShell : public ICassoExplorerHost
{
public:
    CassoExplorerShell();
    ~CassoExplorerShell() override;

    CassoExplorerShell (const CassoExplorerShell &)             = delete;
    CassoExplorerShell & operator= (const CassoExplorerShell &) = delete;

    //  Reads the arguments after the program name. An argument it does not
    //  take, or an owner that is not a decimal handle, fills `refusal` and
    //  fails with E_INVALIDARG.
    static HRESULT  ParseArguments (const std::vector<std::wstring> & arguments, CassoExplorerLaunchOptions & outOptions);

    //  The arguments of a command line, split as the C runtime splits them.
    static std::vector<std::wstring>  SplitArguments (const std::wstring & commandLine);

    //  A launch's options as the command line that parses back to them, for
    //  the app already running.
    static std::wstring  MakeForwardedArguments (const CassoExplorerLaunchOptions & options);

    //  `path` made full against this process's current folder, since the app
    //  it goes to has its own; empty for an empty path or one with no full form.
    static std::wstring  GetFullPath (const std::wstring & path);

    //  A host file given to open, such as a document through Open with, is
    //  selected in its folder instead. A disk image opens at its root.
    static void  SelectOpenedFile (const std::wstring & fullPath, bool isFile, CassoExplorerLaunchOptions & options);

    //  `text` to `hwnd` in a WM_COPYDATA with `id`, as UTF-16, waiting a few
    //  seconds at most for a window that has stopped answering.
    static void  ForwardToWindow (HWND hwnd, ULONG_PTR id, const std::wstring & text);

    //  The windows the first launch opens: the last session's, the first of
    //  them with the launch's path and owner; or, with none saved, one on the
    //  tabs in the preferences from before there were sessions; or one on Home.
    //  `--new-window` opens one on its path alone.
    static std::vector<CassoExplorerWindowRequest>  PlanFirstLaunch (const CassoExplorerLaunchOptions              & options,
                                                                     const std::vector<CassoExplorerSessionWindow> & session,
                                                                     const CassoExplorerPrefs                      & prefs);

    //  A window closed while others stayed open, and when.
    struct ClosedWindow
    {
        ULONGLONG                   closedMs = 0;
        CassoExplorerSessionWindow  window;
    };

    //  The windows closed in the run that ends at `nowMs`, oldest first: back
    //  from `nowMs`, each closed no more than kCloseRunMs before the next.
    static std::vector<CassoExplorerSessionWindow>  GetClosedRun (const std::vector<ClosedWindow> & closed, ULONGLONG nowMs);

    static constexpr ULONGLONG  kCloseRunMs = 10000;

    //  The window another launch opens in the running app, stepped down and
    //  right from `from`, the window it was opened over.
    static CassoExplorerWindowRequest  PlanForwardedLaunch (const CassoExplorerLaunchOptions & options, const CassoExplorerPrefs::Placement & from);

    //  Restores a minimized window and brings it forward.
    static void  FrontWindow (HWND hwnd);

    //  Waits for the process a finished update is replacing, so this launch does
    //  not find its window and forward to it.
    static void  WaitForUpdatedProcess (DWORD processId);

    //  The palette Light, Dark or Follow system selects. The window applies
    //  Casso's own themes itself; for any other name this follows the system.
    static const DxuiTheme &  ChooseTheme (const std::string    & theme,
                                           bool                   systemDark,
                                           const DxuiLightTheme & light,
                                           const DxuiDarkTheme  & dark);

    //  The caption: the launcher's label first, as the emulator composes its
    //  own, so the two windows from one session read alike. A debug build
    //  passes its build identity, which follows a [Debug] tag as in Casso's.
    static std::wstring  ComposeTitle (const std::wstring & titlePrefix, const std::wstring & buildInfo);



    bool                 ConfirmElevation       (const PhysicalDrive & drive);

    //  EHM hooks for a process with no dialog host of its own.
    static void  NotifyUser      (const wchar_t * message);
    static void  ReportAssertion (const wchar_t * message);

    HRESULT  Initialize     (HINSTANCE instance, const CassoExplorerLaunchOptions & options, const CassoExplorerPrefs & prefs, int showCommand);
    int      RunMessageLoop ();
    HWND     GetWindow      () const;

    //  ICassoExplorerHost
    CassoExplorerWindow  * OpenWindow          (CassoExplorerWindowRequest request) override;
    CassoExplorerWindow  * GetWindowFor        (HWND hwnd) override;
    void                   ForEachWindow       (const std::function<void (CassoExplorerWindow & window)> & fn) override;
    void                   CloseWindow         (CassoExplorerWindow & window) override;
    void                   ExitAll             () override;
    void                   EndSession          () override;
    void                   SaveSession         () override;
    void                   RunLaunch           (const std::wstring & arguments) override;
    void                   CheckForUpdates     (HWND hwnd) override;
    bool                   OfferMouseToUpdater (HWND hwnd, const DxuiMouseEvent & ev) override;
    void                   InspectDiskImages   (HWND hwnd, const std::vector<std::wstring> & paths, const DxuiTheme & theme) override;
    void                   CompareDiskImages   (HWND hwnd, const std::wstring & pathA, const std::wstring & pathB, const DxuiTheme & theme) override;
    void                   RepairDiskImage     (HWND hwnd, const std::wstring & path, const DxuiTheme & theme) override;
    void                   SetInspectorTheme   (const DxuiTheme & theme) override;
    void                   SelectInFolder      (const std::wstring & path) override;
    void                   TransferRaw         (HWND owner, const std::wstring & path, const InspectorRawTransfer & transfer) override;
    void                   OfferBootRoms       (HWND hwnd, const DxuiTheme * theme) override;

    static constexpr const wchar_t *  kAppName       = L"Casso Explorer";
    static constexpr const char *     kFaultLogName  = "Fault injection";

    static constexpr int  kDefaultWidthDip  = 1280;
    static constexpr int  kDefaultHeightDip = 720;

private:
    //  One window and what it has of its own, released in the reverse of the
    //  order it was made in.
    struct WindowSlot;

    void                                     ConfigureBrowser     (CassoExplorerBrowser & browser);
    void                                     StartLinkFaults      ();
    void                                     StartBootWorker      ();
    void                                     QueueBoot            (const std::wstring & path);
    void                                     PlayBootSound        (const ExplorerBootWorker::Result & result);
    void                                     NoteUnbooted         (const ExplorerBootWorker::Result & result, const std::string & model);
    void                                     ReleaseClosedWindows ();
    static void                              CloseDialogs         ();
    static BOOL CALLBACK                     CloseDialog          (HWND hwnd, LPARAM param);
    bool                                     HasOpenWindows       () const;
    bool                                     ConfirmInspectors    ();
    std::vector<CassoExplorerSessionWindow>  GetOpenSession       () const;

    //  The text a block inspector's title has for `path`: a card's
    //  partition, a partition of an image file, or empty for a file.
    std::wstring  DescribeInspectedPath (const std::wstring & path);

    //  Casso's disk image picker, opened over an inspector window.
    HRESULT  RunInspectorPicker (HWND owner, PickerRequest request, PickerOutcome & outOutcome);

    //  The open windows, then `closed`, written as the session.
    void  SaveSessionWith (const std::vector<CassoExplorerSessionWindow> & closed);

    Win32FileSystem                           m_fs;
    BackgroundFileWriter                      m_writer         { m_fs };
    Win32DiskFileIo                           m_fileIo;
    Win32PhysicalCardHost                     m_cardHost;
    PhysicalCards                             m_cards          { m_cardHost };
    PhysicalCardFileIo                        m_cardIo         { m_fileIo, m_cards };
    ContainerDiskFileIo                       m_containerIo    { m_cardIo };
    DWORD                                     m_uiThread       = GetCurrentThreadId();
    Win32ByteStreamFactory                    m_streams;
    CassoLinkFolder                           m_linkFolder;
    CassoLinkConnections                      m_links;
    ThumbnailStore                            m_thumbnails     { ThumbnailStore::GetDefaultFolder() };
    GivenNames                                m_givenNames     { ThumbnailStore::GetDefaultFolder() };
    ImageRecordStore                          m_records        { ImageRecordStore::GetDefaultFolder() };
    BlockMapStore                             m_blockMaps      { BlockMapStore::GetDefaultFolder() };
    Win32HostDialogs                          m_win32Dialogs;
    CassoHostDialogs                          m_inspectorDialogs { m_win32Dialogs, [this] (HWND owner, PickerRequest request, PickerOutcome & outOutcome) { return RunInspectorPicker (owner, std::move (request), outOutcome); } };
    std::unique_ptr<ExplorerBootWorker>       m_bootWorker;
    std::vector<Byte>                         m_bootedSound;     // each as a WAV file, computed once
    std::vector<Byte>                         m_notBootedSound;

    //  The images that couldn't be booted for a machine's missing ROMs, for
    //  the boot again once the ROMs are installed.
    struct Unbooted
    {
        std::wstring  path;
        std::string   source;
    };

    std::mutex                                m_unbootedLock;
    std::vector<Unbooted>                     m_unbooted;
    std::atomic<bool>                         m_romsWanted     { false };
    bool                                      m_romsOffered    = false;
    std::atomic<bool>                         m_rom13Wanted    { false };   // a 13-sector image waits for the 13-sector Disk II ROM
    bool                                      m_rom13Offered   = false;
    std::atomic<bool>                         m_rom3Wanted     { false };   // an Apple /// disk's image waits for the Apple ///'s ROM
    bool                                      m_rom3Offered    = false;
    DiskImagePictures                         m_pictures       { m_thumbnails, [this] (const std::wstring & path) { QueueBoot (path); } };
    std::unique_ptr<FolderThumbnails>         m_folderThumbnails;   // its thread queues on m_bootWorker
    Win32ImageWatcher                         m_cacheWatcher;
    Win32ProcessProbe                         m_processProbe;
    RunningCassoRegistry                      m_running;
    ExplorerHelp                              m_help;
    Win32NetworkChanges                       m_networkChanges;
    Win32FirewallChanges                      m_firewallChanges;
    Win32LinkAnnouncements                    m_announcements;
    Win32HostFirewall                         m_hostFirewall;
    FirewallMonitor                           m_firewall;
    std::unique_ptr<ExplorerUpdaterHost>      m_updaterHost;
    std::vector<std::unique_ptr<WindowSlot>>  m_windows;
    std::vector<ClosedWindow>                 m_closed;
    std::vector<std::wstring>                 m_knownFolders;
    bool                                      m_oleInitialized = false;
    bool                                      m_exiting        = false;
    bool                                      m_initializing   = false;
    HINSTANCE                                 m_instance       = nullptr;
    int                                       m_showCommand    = SW_SHOWNORMAL;
    CassoExplorerLaunchOptions                m_options;
    CassoExplorerPrefs                        m_prefs;
    std::wstring                              m_baseDir;
    Win32ImageWatcher                         m_imageWatcher;
    std::unique_ptr<InspectorWindowSet>       m_inspectors;
};
