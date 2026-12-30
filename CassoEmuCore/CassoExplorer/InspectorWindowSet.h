#pragma once

#include "Pch.h"

#include "Config/DiskInspectorPrefs.h"
#include "Devices/Disk/IImageWatcher.h"
#include "Seams/Win32DiskFileIo.h"
#include "Ui/Chrome/CassoTheme.h"

class ExplorerInspectorHost;
class FilesystemChoices;
class IBlockMapCache;
class ICassoExplorerHost;
class IHostDialogs;
class IDiskInspectorHost;
class IIntentChannel;





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorWindowSet
//
//  Casso Explorer's disk inspector windows, one per image file (FR-073 to
//  FR-075). Opening a file that has a window brings that window to the
//  front. Comparing two files is done in the first file's window (FR-117).
//  Each window's folder is watched, and a changed file is read again
//  once no change has arrived for kSettleMs; for a file that is gone, the
//  last analysis stays, with a note. The windows outlast the Explorer window
//  they were opened from and close with the app, so the set has a copy of
//  the theme rather than a pointer to an Explorer window's. A thread timer
//  drives their frames, since Explorer has no frame loop. A file a window
//  saved is not read again. Each window has a separate intent channel, so
//  Casso's reply to a save is sent to that window (FR-105).
//
////////////////////////////////////////////////////////////////////////////////

class InspectorWindowSet
{
public:
    static constexpr UINT       kFrameMs  = 16;
    static constexpr UINT       kClockMs  = 1;       // the system clock's period while the frame timer runs
    static constexpr ULONGLONG  kSettleMs = 250;

    //  One inspector window, as the set drives it: DiskInspectorWindow in
    //  the app, a fake in tests. The window calls its host's
    //  OnInspectorClosed when the user closes it.
    class Window
    {
    public:
        virtual ~Window() = default;

        virtual HRESULT  Create          (HINSTANCE hInstance, HWND anchor, const DxuiTheme * theme, IDiskInspectorHost * host) = 0;
        virtual void     Front           ()                                                                                     = 0;
        virtual void     ApplyPrefs      (const DiskInspectorPrefs & prefs, bool isPositioned)                                  = 0;
        virtual void     GetPrefs        (DiskInspectorPrefs & inOut) const                                                     = 0;
        virtual void     OpenWalkthrough ()                                                                                     = 0;
        virtual HRESULT  ShowDisk        ()                                                                                     = 0;
        virtual HRESULT  RenderFrame     ()                                                                                     = 0;
        virtual void     ReloadDisk      ()                                                                                     = 0;
        virtual void     NoteFileGone    ()                                                                                     = 0;
        virtual void     CompareWith     (const std::wstring & pathB)                                                           = 0;
        virtual void     ChangeTheme     (const DxuiTheme * theme)                                                              = 0;
        virtual HWND     GetHwnd         () const                                                                               = 0;

        //  Repair's confirmation, once the window has the disk. A window
        //  with no repair ignores it.
        virtual void     RequestRepair   ()                                                                                     {}

        //  Before the app exits: true when the window can close. A window
        //  with unsaved edits comes to the front and prompts for them first.
        virtual bool     ConfirmExit     ()                                                                                     { return true; }

        //  When the app exits: the window is hidden and its work stopped
        //  before the set releases it.
        virtual void     Close           ()                                                                                     {}

        //  A window opened for a comparison fills the screen.
        virtual void     Maximize        ()                                                                                     {}
    };

    //  The functions for the window, the block mode window and the check
    //  for an image of blocks, the file check, the clock and the channel to
    //  Casso, and the file access the windows read and save through. Each
    //  one left empty is the real one. describePath returns the name a block
    //  mode window's title has for a path, such as a card's partition, or
    //  empty for the file's name. `filesystemChoices` is Casso Explorer's
    //  file system choice for each image, which Read as CP/M in a window sets.
    //  `blockMaps` is where block mode's volume maps are saved. `dialogs` is
    //  the app's dialogs, with Casso's disk image picker, or null for Windows'.
    //  `areWalkthroughsOff` is WalkthroughOptOut::IsSet.
    struct Seams
    {
        std::function<std::unique_ptr<Window> ()>                      makeWindow;
        std::function<std::unique_ptr<Window> (const std::wstring &)>  makeBlockWindow;
        std::function<bool (const std::wstring &)>                     isBlockImage;
        std::function<bool (const std::wstring &)>                     fileExists;
        std::function<ULONGLONG ()>                                    nowMs;
        std::function<std::unique_ptr<IIntentChannel> (HWND)>          makeIntents;
        IDiskFileIo                                                  * fileIo   = nullptr;
        ICassoExplorerHost                                           * explorer = nullptr;
        std::function<std::wstring (const std::wstring &)>             describePath;
        FilesystemChoices                                            * filesystemChoices = nullptr;
        IBlockMapCache                                               * blockMaps         = nullptr;
        IHostDialogs                                                 * dialogs           = nullptr;
        std::function<bool ()>                                         areWalkthroughsOff;
    };

    InspectorWindowSet (IImageWatcher & watcher, DiskInspectorPrefs & prefs, Seams seams = {});
    ~InspectorWindowSet ();

    InspectorWindowSet (const InspectorWindowSet &)             = delete;
    InspectorWindowSet & operator= (const InspectorWindowSet &) = delete;

    HRESULT  Open     (HINSTANCE hInstance, HWND anchor, const std::wstring & path, const DxuiTheme & theme);
    HRESULT  Compare  (HINSTANCE hInstance, HWND anchor, const std::wstring & pathA, const std::wstring & pathB, const DxuiTheme & theme);

    //  The file's window, opened or brought to the front, with Repair's
    //  confirmation over it.
    HRESULT  Repair   (HINSTANCE hInstance, HWND anchor, const std::wstring & path, const DxuiTheme & theme);
    void     SetTheme (const DxuiTheme & theme);
    void     CloseAll ();
    size_t   GetCount () const;

    //  Whether the frame timer runs, which it does while any window is open.
    bool     IsTimerRunning () const { return m_timer != 0; }

    //  Before the app exits: each open window prompts for its unsaved
    //  edits. False when the user cancels in any of them.
    bool     ConfirmExit ();

    //  One frame: changed files read again, every window drawn, and closed
    //  windows released. The timer calls it; tests call it directly.
    void     Tick     ();

    //  A path under a watched folder changed. Any thread.
    void     NoteChange (const std::string & path);

    //  The key a path is matched by: full, and lowercase as NTFS compares.
    static std::wstring  MakeKey    (const std::wstring & path);

    //  Whether a file is in a format the inspector opens, by its extension
    //  (FR-003, FR-073), and whether it is one of the track inspector's
    //  formats, which have a platter thumbnail. Block images are the rest.
    //  An image in a gzip file or a ZIP is read, and opens when block mode
    //  takes it.
    static bool          CanInspect       (const std::wstring & path);
    static bool          HasTrackFormat   (const std::wstring & path);

private:
    struct Entry
    {
        std::wstring                            key;
        std::wstring                            folder;
        std::unique_ptr<ExplorerInspectorHost>  host;
        std::unique_ptr<Window>                 window;
        std::unique_ptr<IIntentChannel>         intents;
        ULONGLONG                               changedMs    = 0;
        bool                                    isChanged    = false;
        bool                                    isClosed     = false;
        bool                                    isBlock      = false;
        bool                                    isComparison = false;   // opened maximized for a comparison, so its placement isn't saved
    };

    static VOID CALLBACK  OnTimer (HWND hwnd, UINT message, UINT_PTR id, DWORD timeMs);

    Entry  * Find          (const std::wstring & key);
    void     WatchFolder   (const std::wstring & folder);
    void     UnwatchFolder (const std::wstring & folder);
    void     TakeChanges   ();
    void     ReloadChanged ();
    void     Release       ();
    void     StartTimer    ();
    void     StopTimer     ();

    //  A closing window's state into the saved state, all but the placement
    //  for a window opened for a comparison.
    void     SaveState     (const Entry & entry);

    //  Repair's copy in the window in place of the image, and selected in a
    //  Casso Explorer window.
    void     ShowRepairedCopy (Entry & entry, const std::wstring & path);

    IImageWatcher                   & m_watcher;
    DiskInspectorPrefs              & m_prefs;
    Seams                             m_seams;
    Win32DiskFileIo                   m_fileIo;
    vector<std::unique_ptr<Entry>>    m_entries;
    std::map<std::wstring, int>       m_folders;
    std::mutex                        m_changeLock;
    vector<std::wstring>              m_changes;
    UINT_PTR                          m_timer        = 0;
    bool                              m_isClockFast  = false;  // timeBeginPeriod succeeded for the frame timer
    bool                              m_isConfirming = false;  // ConfirmExit's prompts are open
    DxuiLightTheme                    m_lightTheme;
    DxuiDarkTheme                     m_darkTheme;
    CassoTheme                        m_cassoTheme;
    DxuiTheme                         m_otherTheme;
    const DxuiTheme                 * m_theme        = &m_darkTheme;

    static bool  IsWrappedBlockImage (const std::wstring & path);

    static std::map<UINT_PTR, InspectorWindowSet *>  s_timers;
    static std::wstring                              s_wrappedPath;
    static FileStamp                                 s_wrappedStamp;
    static bool                                      s_isWrappedBlock;
};
