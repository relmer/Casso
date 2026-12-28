#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/BrowserModel.h"
#include "CassoExplorer/Model/CassoExplorerPrefs.h"


class CassoExplorerWindow;
struct DxuiTheme;
struct InspectorRawTransfer;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerWindowRequest
//
//  A window to open. With no tabs it opens on Home, and on `openPath` when
//  there is one; with tabs, on those, `activeTab` active, and `openPath` in
//  a tab after them. `selectPath` opens its parent folder in a tab with it
//  selected, as File Explorer's /select does, a folder or disk image too. It goes where `screenRect` is when that is set, a
//  torn-off tab's window; else where `placement` is when that is valid,
//  stepped down and right with `cascade`; else at the default size. `owner`
//  is the emulator window it serves, if any. With `isOwned` the window stays
//  in front of `owner`, as a modal picker's does.
//
////////////////////////////////////////////////////////////////////////////////

struct CassoExplorerWindowRequest
{
    std::vector<BrowserModel::Tab>  tabs;
    size_t                          activeTab     = 0;
    std::wstring                    openPath;
    std::wstring                    selectPath;
    CassoExplorerPrefs::Placement   placement;
    bool                            cascade       = false;
    RECT                            screenRect    = {};
    bool                            hasScreenRect = false;
    HWND                            owner         = nullptr;
    bool                            isOwned       = false;
};





////////////////////////////////////////////////////////////////////////////////
//
//  ICassoExplorerHost
//
//  The app that owns every Casso Explorer window in the process. A window
//  calls it to open another window, to report that it closed, and to find
//  the other windows, to drag a tab to one.
//
////////////////////////////////////////////////////////////////////////////////

class ICassoExplorerHost
{
public:
    virtual ~ICassoExplorerHost() = default;

    virtual CassoExplorerWindow *  OpenWindow   (CassoExplorerWindowRequest request) = 0;

    //  The window that is the top-level window `hwnd`, or null.
    virtual CassoExplorerWindow *  GetWindowFor (HWND hwnd) = 0;

    virtual void  ForEachWindow (const std::function<void (CassoExplorerWindow & window)> & fn) = 0;

    //  `window` closed. The session is saved first: with it when it is the
    //  last window, without it otherwise.
    virtual void  CloseWindow   (CassoExplorerWindow & window) = 0;

    //  Every window is saved in the session and closed, as File > Exit does.
    //  An inspector window with unsaved edits prompts first, and a Cancel
    //  there stops the exit.
    virtual void  ExitAll       () = 0;

    //  Windows is ending the session: the same, with no prompt. The
    //  inspector windows' unsaved edits blocked the sign-out already, and the
    //  user chose to go on.
    virtual void  EndSession    () = 0;
    virtual void  SaveSession   () = 0;

    //  Another launch of Casso Explorer, forwarded here with its arguments.
    virtual void  RunLaunch     (const std::wstring & arguments) = 0;

    //  Help > Check for updates, from the window `hwnd`.
    virtual void  CheckForUpdates (HWND hwnd) = 0;

    //  True when the update indicator in the window `hwnd` took the event.
    virtual bool  OfferMouseToUpdater (HWND hwnd, const DxuiMouseEvent & ev) = 0;

    //  A disk inspector window for each image, opened over the window `hwnd`
    //  in `theme`, or an image's window already open brought to the front
    //  (FR-073).
    virtual void  InspectDiskImages (HWND hwnd, const std::vector<std::wstring> & paths, const DxuiTheme & theme) { (void) hwnd; (void) paths; (void) theme; }

    //  One disk inspector window comparing image A with image B: A's window
    //  when it is open, a new one otherwise (FR-117).
    virtual void  CompareDiskImages (HWND hwnd, const std::wstring & pathA, const std::wstring & pathB, const DxuiTheme & theme) { (void) hwnd; (void) pathA; (void) pathB; (void) theme; }

    //  The image's disk inspector window, opened or brought to the front,
    //  with Repair's confirmation over it.
    virtual void  RepairDiskImage   (HWND hwnd, const std::wstring & path, const DxuiTheme & theme) { (void) hwnd; (void) path; (void) theme; }

    //  The theme the windows changed to, which the inspector windows follow
    //  (FR-078).
    virtual void  SetInspectorTheme (const DxuiTheme & theme) { (void) theme; }

    //  A file selected in its folder's tab of the first open window, such as
    //  a repaired copy the inspector wrote.
    virtual void  SelectInFolder    (const std::wstring & path) { (void) path; }

    //  An inspector window's save of its image's sectors or blocks to a file,
    //  or overwrite of them from one, with the dialogs over `owner`.
    virtual void  TransferRaw       (HWND owner, const std::wstring & path, const InspectorRawTransfer & transfer) { (void) owner; (void) path; (void) transfer; }

    //  Called by a window when a disk image has been booted, or couldn't be
    //  for a machine's missing ROMs: those ROMs are offered once in a run,
    //  in a dialog on the window.
    virtual void  OfferBootRoms (HWND hwnd, const DxuiTheme * theme) { (void) hwnd; (void) theme; }
};
