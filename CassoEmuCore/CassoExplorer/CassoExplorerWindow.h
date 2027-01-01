#pragma once

#include "Pch.h"

#include "CassoExplorer/Window/ExplorerContext.h"
#include "CassoExplorer/Window/IExplorerWindow.h"

class CassoLinkManager;
class ExplorerTabManager;
struct ExplorerWindowParts;
struct CassoExplorerSessionWindow;
struct InspectorRawTransfer;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerWindow
//
//  The browser's top-level window: menu bar, tree, splitter, file list,
//  splitter, preview, status bar.
//
//  EVERY BRANCH FORWARDS. A click or key is turned into a call on the browser
//  controller or a command id, and the widgets are then refilled from what
//  the controller holds. What to list, what to preview and what the status
//  says are all decided there, where tests reach them.
//
//  Keyboard focus is one of the three panes, moved by Tab and by a press.
//  The window is laid out by hand: the dock layout sizes a slab from the
//  child's current bounds, which a splitter changes on every drag.
//
//  Each area is a component class with the state it uses and a reference to
//  the window's ExplorerContext: the panes in CassoExplorer/Window/Panes/, and the managers in
//  CassoExplorer/Window/Managers/. The window has the widgets, its messages
//  and timers, and the session.
//
////////////////////////////////////////////////////////////////////////////////

class CassoExplorerWindow : public DxuiWindow, public IExplorerWindow
{
public:
    using Context = CassoExplorerWindowContext;

    CassoExplorerWindow (CassoExplorerBrowser & browser, CassoExplorerActions & actions, CassoExplorerPrefs & prefs, Context context);
    ~CassoExplorerWindow() override;

    //  A second launch hands its path to the window already open, in a
    //  WM_COPYDATA with this id and the full path as UTF-16 text.
    static constexpr ULONG_PTR  kOpenPathCopyId = 0x43454F50;   // 'CEOP'

    //  A second launch with no window of its own to front sends its whole
    //  command line to the running app, in a WM_COPYDATA with this id and the
    //  arguments as UTF-16 text, its path made full.
    static constexpr ULONG_PTR  kLaunchCopyId  = 0x43454C41;   // 'CELA'
    static constexpr UINT       kClockMs       = 1;    // the system clock's period while the animation tick runs
    static constexpr UINT       kTooltipTickMs = 16;   // the menus' reveal runs on it too, so display rate

    //  Loaded at this size and scaled down by the caption, as Casso's is.
    static constexpr int  kCaptionIconPx     = 32;
    static constexpr int  kMinWindowWidthDip = 200;
    static constexpr int  kCascadeStepDip    = 32;   // a second window's offset from the saved placement

    //  A picker's smallest size, as the standard file dialogs have one: room
    //  for the navigation band and a save form's labels, boxes, note,
    //  Verify box and buttons.
    static constexpr int  kMinPickerWidthDip  = 640;
    static constexpr int  kMinPickerHeightDip = 480;

    //  How far a save form's bottom bar is mixed from the background toward
    //  the text color.
    static constexpr float  s_kSavePickerBarTint = 0.09f;

    //  How long to let a burst settle before re-reading. Copying a hundred
    //  files reports a hundred changes; re-reading once at the end is both
    //  faster and steadier to look at.
    static constexpr UINT      kFolderSettleMs       = 200;
    static constexpr ULONGLONG kFolderMaxSettleMs    = 1000;  // the longest a busy folder holds off a re-read

    //  Which pane a drop landed on.
    static constexpr int       kDropTagList          = 0;
    static constexpr int       kDropTagTree          = 1;
    static constexpr int       kDropTagTabs          = 2;

    HRESULT                          Open                  (HINSTANCE instance, const std::wstring & title, int showCommand);
    CassoExplorerPrefs::Placement    GetPlacement          () const override;
    CassoExplorerSessionWindow       GetSessionWindow      () const;
    void                             SaveSession           () override;
    HWND                             GetHwnd               () const override                   { return DxuiWindow::GetHwnd(); }
    void                             Invalidate            () override                         { DxuiWindow::Invalidate(); }
    DxuiHwndSource                 * GetPopupHost          () const override                   { return DxuiWindow::GetPopupHost(); }
    IDxuiTextRenderer              * GetTextRenderer       () const override                   { return DxuiWindow::GetTextRenderer(); }
    void                             SetTheme              (const IDxuiTheme * theme) override { DxuiWindow::SetTheme (theme); }
    DxuiPanel                      & GetChildPanel         () override                         { return *this; }
    void                             ShowMessage           (const std::wstring & text, UINT icon) override;
    void                             ShowAbout             () override;
    void                             ArmTick               () override;
    void                             CloseWindow           () override                         { OnWindowClose(); }
    bool                             IsInFront             () const override;
    const IDxuiTheme               * GetDialogTheme        () const;
    void                             ShowUpdateTip         (const RECT & anchorPx, const std::wstring & text);
    void                             HideUpdateTip         ();
    ExplorerTabManager             & GetTabManager         ();
    CassoLinkManager               & GetCassoLinkManager   ();
    void                             OpenPathInNewTab      (const std::wstring & path);
    void                             SelectInFolder        (const std::wstring & path);
    void                             TransferRaw           (HWND owner, const std::wstring & path, const InspectorRawTransfer & transfer);
    static int64_t                   GetNowMs              ();
    void                             TakeLinkNotifications ();
    void                             CloseForApp           ();
    void                             Layout                (const RECT & boundsDip, const DxuiDpiScaler & scaler) override;
    void                             Paint                 (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    LPCWSTR                          GetCursorForPoint     (POINT clientPx) const override;

    bool    OnMouse           (const DxuiMouseEvent & ev) override;
    bool    OnKey             (const DxuiKeyEvent & ev) override;
    void    OnThemeChanged    () override;

protected:
    IDxuiControl     * GetKeyboardControl   () const override;
    void               OnCreate             () override;
    void               OnWindowClose        () override;
    void               OnWindowFocusChanged (bool focused) override;
    DxuiMessageResult  OnCopyData           (WPARAM sender, LPARAM data) override;
    DxuiMessageResult  OnActivateApp        (bool active) override;
    DxuiMessageResult  OnTimer              (UINT_PTR timerId) override;
    DxuiMessageResult  OnSize               (UINT widthPx, UINT heightPx) override;
    void               OnExitSizeMove       () override;
    void               OnEnterSizeMove      () override;
    DxuiMessageResult  OnAppMessage         (UINT msg, WPARAM wParam, LPARAM lParam) override;
    DxuiMessageResult  OnEndSession         (bool ending) override;

    //  The mouse is captured for a right press as for a left one, so a right
    //  drag of the list's selection has its moves outside the window, and
    //  released once no button is down. A popup menu or a drag loop that
    //  takes the mouse ends the press.
    DxuiMessageResult  OnLButtonUp      (WPARAM wParam, LPARAM lParam) override;
    DxuiMessageResult  OnRButtonDown    (WPARAM wParam, LPARAM lParam) override;
    DxuiMessageResult  OnRButtonUp      (WPARAM wParam, LPARAM lParam) override;
    DxuiMessageResult  OnCaptureChanged (HWND newCapture) override;

private:
    //  Stands for a separator in a list of command ids.
    static constexpr int  kSeparatorId = 0;

    bool                     IsTickWanted     () const;
    void                     EndFastClock     ();
    void                     DrawSpinnerFrame ();
    void                     RecordSession    ();
    struct ExplorerServices  MakeServices     ();
    HRESULT                  RunModalPicker   (HWND owner, PickerRequest request, PickerOutcome & outOutcome);
    void                     PaintResizeEdge  (IDxuiPainter & painter, const IDxuiTheme & theme) const;

    CassoExplorerBrowser                  & m_browser;
    CassoExplorerActions                  & m_actions;
    CassoExplorerPrefs                    & m_prefs;
    bool                                    m_opened          = false;
    bool                                    m_inSizeMove      = false;
    Context                                 m_context;
    const DxuiTheme                       * m_theme           = nullptr;
    DxuiDpiScaler                           m_scaler;
    std::vector<std::wstring>               m_pendingLaunches;   // other launches' arguments, run once the send that brought each returns
    bool                                    m_caretOn         = true;    // the search caret as last drawn
    bool                                    m_tickArmed       = false;   // the animation tick is running
    bool                                    m_isClockFast     = false;   // timeBeginPeriod succeeded for the animation tick
    std::unique_ptr<ExplorerWindowParts>    m_parts;
    DxuiFramePacer                          m_spinnerPacer;      // runs while a tab's spinner turns
};

