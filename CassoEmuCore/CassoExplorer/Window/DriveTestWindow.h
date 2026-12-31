#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/DriveRunRecorder.h"
#include "CassoExplorer/Model/DriveSuiteQueue.h"
#include "CassoExplorer/Model/DriveTestConnections.h"
#include "CassoExplorer/Model/DriveTestTreeModel.h"
#include "CassoExplorer/Window/ComputerPage.h"
#include "CassoExplorer/Window/DiskChooser.h"
#include "CassoExplorer/Window/DiskImageSaver.h"
#include "CassoExplorer/Window/TestDiskPage.h"
#include "CassoExplorer/Window/DriveHistoryPage.h"
#include "CassoExplorer/Window/DrivePage.h"
#include "CassoExplorer/Window/CrossCheckPage.h"
#include "CassoExplorer/Window/DriveSuitePage.h"
#include "CassoExplorer/Window/DriveTestPage.h"
#include "CassoExplorer/Window/DriveTestServices.h"
#include "CassoExplorer/Window/DriveTestTour.h"
#include "CassoExplorer/Window/DriveTestTreeEditor.h"
#include "CassoExplorer/Window/DriveTestWalk.h"
#include "CassoExplorer/Window/IDriveTestHost.h"
#include "CassoExplorer/Window/ReadTestPage.h"
#include "CassoExplorer/Window/RecoveryScanPage.h"
#include "CassoExplorer/Window/CauseChecklistPage.h"
#include "CassoExplorer/Window/RunPage.h"
#include "CassoLink/Diagnostics/DiagnosticStore.h"

struct ExplorerContext;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestWindow
//
//  The window for the drive test: a tree of computers, their drives, and the
//  runs saved for each drive, and the page of what the tree has selected. A
//  computer has its page of drives, a drive has its page of checks and tests,
//  a run has its results, and a disk has the results of every drive that tested
//  it. A test the drive's page starts opens the
//  drive's DriveTestPage in the page area, under a Back button.
//
//  A strip above the page has the Back button of a test at its left, and the
//  Tour and Export report buttons at its right. Tour opens DriveTestTour, which
//  also opens the first time the window does. It has every key and mouse event
//  while it is open, and the connections' changes are applied after it closes. Export report writes the health report
//  of the selected drive, or of the drive of the selected run, and is enabled
//  for those nodes only. Ctrl+Shift+E presses it.
//
//  A running test has a row under its drive, which opens its page again, and
//  under the disk it is for. While a test's page is open, the tree has the
//  test's row selected, and the saved run's row after the test ends.
//
//  A test that ends, fails, or is canceled is saved under the drive it ran
//  on, and the tree lists it at once. The drive page's Run full suite opens
//  the suite's page under a Back button, and the suite is saved as one run
//  when it ends, which the window then opens. The computer page's Test all
//  drives prompts for a scratch disk before each of the computer's drives
//  and runs the suite on it, one drive after another.
//
//  The tree's nodes are renamed in place with F2, deleted with Delete, and
//  have a context menu, and a drive can be dragged onto a computer. Those are
//  in DriveTestTreeEditor. Each change rebuilds the tree and selects the
//  node it affected.
//
//  Its close button hides it, so a test that is running goes on. Tab moves
//  through the tree, the Back button, the Tour button, the Export report
//  button, and then the page's controls, and wraps. DriveTestWalk has the order. F6 moves
//  between the tree and the page, Enter on a tree row moves into its page,
//  and Alt+Left or the Back button returns from a test to its drive. Escape
//  hides the window. For kAnimateMs after each input or change, a timer
//  ticks the controls, so a picker's selection slides to its choice and a
//  change requested in a control's handler is applied after the handler
//  returns.
//
////////////////////////////////////////////////////////////////////////////////

class DriveTestWindow : public DxuiWindow
{
public:
    static constexpr int   kCaptionIconPx   = 32;
    static constexpr int   kWidthDip        = 1090;
    static constexpr int   kHeightDip       = 760;
    static constexpr int   kMinWidthDip     = 850;
    static constexpr int   kTreeWidthDip    = 330;
    static constexpr int   kHeaderHeightDip = 44;
    static constexpr int   kHeaderGapDip    = 8;
    static constexpr float kTreeLeftPadDip  = 12.0f;
    static constexpr float kPageTint        = 0.035f;
    static constexpr int   kBackWidthDip    = 80;
    static constexpr int   kExportWidthDip  = 112;
    static constexpr int   kTourWidthDip    = 64;
    static constexpr UINT  kFrameMs         = 16;
    static constexpr int   kAnimateMs       = 500;
    static constexpr UINT  kClockMs         = 1000;
    static constexpr UINT  kPulseFrameMs    = 100;
    static constexpr int   kPulseFrames     = 10;
    static constexpr UINT  kMotionFrameMs   = 50;

    DriveTestWindow (ExplorerContext & context, IFileSystem & fs, const std::wstring & root);
    ~DriveTestWindow() override;

    //  The window created over `owner` and hidden, with the saved computers
    //  and drives loaded; null when they cannot be loaded.
    static std::unique_ptr<DriveTestWindow>  Open (ExplorerContext & context, HWND owner, IFileSystem & fs, const std::wstring & root);

    //  The connections that are ready are matched to computers, and the tree
    //  and the visible page are refreshed when that changed anything.
    void  Sync (const std::vector<DriveTestLinkInfo> & links);

    //  Puts the window on screen in front, with the computer or drive
    //  selected. ShowLink selects the computer of a connection, or one of its
    //  drives when `drive` is above 0.
    void  ShowComputer (const std::string & computerId);
    void  ShowDrive    (const std::string & driveId);
    void  ShowLink     (const std::string & link, int drive);

    //  Puts the window on screen with the tour open. A message is shown instead
    //  while a test is running.
    void  ShowTour     ();

    //  Called when the drives or their saved runs may have changed.
    void  SetOnResultsChanged (std::function<void ()> fn) { m_onResultsChanged = std::move (fn); }

    //  The tests' readings and ends taken from the links' threads.
    void  Refresh ();

    DriveTestPage    & GetTestPage () { return m_testPage; }
    DiagnosticStore  & GetStore    () { return m_store; }

    void  Layout  (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void  Paint   (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool  OnKey   (const DxuiKeyEvent & ev) override;
    bool  OnMouse (const DxuiMouseEvent & ev) override;

    DxuiMessageResult    OnCaptureChanged   (HWND newCapture) override;
    IDxuiControl       * GetKeyboardControl () const override;

protected:
    void  OnCreate          () override;
    void  SetAppCaptionIcon (HINSTANCE instance);
    void  OnWindowClose     () override;
    void  OnWindowDestroy   () override;

private:
    static constexpr UINT_PTR  kTickTimerId   = 1;
    static constexpr UINT_PTR  kClockTimerId  = 2;
    static constexpr UINT_PTR  kPulseTimerId  = 3;
    static constexpr UINT_PTR  kMotionTimerId = 4;
    static constexpr WPARAM    kExportKey     = 'E';

    using       Zone = DriveTestZone;
    enum class  View { None, Computer, Drive, Run, Test, Suite, CrossCheck, ReadTest, Recovery, Disk, History, Cause };

    void                   Animate        ();
    bool                   HasMotion      ();
    static void  CALLBACK  OnTickTimer    (HWND hwnd, UINT message, UINT_PTR timerId, DWORD nowMs);
    static void  CALLBACK  OnMotionTimer  (HWND hwnd, UINT message, UINT_PTR timerId, DWORD nowMs);

    void  Present          ();
    void  OpenTour         ();
    void  SetTourAside     ();
    void  ShowTourStep     (const std::wstring & nodeId, DriveTestTourArea area);
    void  EndTour          (const std::wstring & nodeId);
    RECT  GetTourRect      (DriveTestTourArea area) const;
    void  LoadRuns         ();
    void  RefreshTree      (bool reloadRuns);
    void  ShowNode         (const std::wstring & nodeId);
    void  SelectNode       (const std::wstring & nodeId);
    void  ExpandAncestors  (const DriveTestSelection & selection);
    void  RefreshPages     ();
    void  HideAllPages     ();
    void  OpenTest         (const std::string & driveId, DriveAction action);
    void  OpenTestPage     (const Drive & drive, const std::string & link, std::optional<DriveTestKind> kind = std::nullopt);
    void  OpenHistory      (const std::string & driveId, DriveCheck check);
    void  Retest           (const std::string & driveId, DriveCheck check);
    void  ShowPageTitle    (const std::wstring & test, const std::wstring & drive);
    bool  IsTiming         ();
    bool  ShowRunningTest  (const std::string & driveId);
    bool  OpenSuite        (const std::string & driveId, DriveSuiteKind kind = DriveSuiteKind::Full);
    void  StartTestAll     (const std::string & computerId);
    void  RunQueuedDrive   ();
    void  StartCrossCheck  (const std::string & computerId);
    void  RecordCrossCheck (const std::string & link, CrossCheckRun & run);
    void  OpenReadTest     (const std::string & driveId, const std::string & diskId = std::string());
    void  OpenRecoveryScan (const std::string & driveId, const std::string & diskId = std::string());
    void  OpenReadPage     (DiskReadPage & page, View view, const std::string & driveId, const std::string & diskId);
    void  RecordSuite      (const std::string & link, DriveSuiteRun & run);
    void  OpenCause        (const CauseTopic & topic);
    void  StartCauseStep   (const CauseTopic & topic, const CauseStep & step);
    void  FindTestCause    ();
    void  GoBack           ();
    bool  HasBack          () const { return m_view == View::Test || m_view == View::Suite || m_view == View::CrossCheck || m_view == View::ReadTest || m_view == View::Recovery || m_view == View::History || m_view == View::Cause; }
    void  SetZone          (Zone zone);
    void  FocusNewPage     ();
    void  EnterPage        (bool forward);
    void  ApplyPending     ();
    void  OnChanged        (const std::wstring & selectNodeId);
    void  OnTreeChanged    (const std::wstring & selectNodeId);
    void  UpdateExport     ();
    void  ExportSelected   ();
    void  ExportReport     (const std::string & driveId, const std::string & runId);
    void  RecordRun        (const std::string & link, DriveTestKind kind, const DriveTestPageModel & model);
    void  ShowDiagnosis    (const std::string & link, const std::string & driveId);
    bool  HandleTab        (const DxuiKeyEvent & ev);
    bool  HandleTreeKey    (const DxuiKeyEvent & ev);

    std::string    RecordReadTest (const std::string & link, ReadTestRun & run);
    std::string    RecordRecovery (const std::string & link, RecoveryScanRun & run);
    std::string    RecordDiskRun  (const std::string & link, const DiskReadPage & page, int drive, HRESULT hrBuild, DiagnosticRun & run, const wchar_t * failure);

    //  The page of the read test or the recovery scan that runs, or null.
    DiskReadPage * GetRunningRead ();

    DriveRunState  GetRunState    (const std::string & driveId);
    bool           IsTesting      (const std::string & driveId);

    static void CALLBACK  OnClockTimer (HWND hwnd, UINT, UINT_PTR timerId, DWORD);

    //  The dot of a running test's row fades in and out.
    static void CALLBACK  OnPulseTimer (HWND hwnd, UINT, UINT_PTR timerId, DWORD);

    //  The tests that run on any connection, and the tree's rows for them.
    std::vector<RunningTest>  ListRunning    ();
    void                      UpdateRunning  ();

    //  Selects a row without a change of page. HighlightSaved is for the run
    //  of a test whose page is open.
    void  HighlightNode  (const std::wstring & nodeId);
    void  HighlightSaved (const std::string & driveId, const std::string & runId);
    bool  IsTestView     () const { return HasBack() && m_view != View::History && m_view != View::Cause; }

    IDriveTestPane  * GetCurrentPane();

    class Host : public IDriveTestHost
    {
    public:
        explicit Host (DriveTestWindow & window) : m_window (window) {}

        HWND                    GetHwnd         () const override { return m_window.GetHwnd(); }
        DxuiPanel             & GetChildPanel   ()       override { return m_window; }
        DxuiHwndSource        * GetPopupHost    () const override { return m_window.GetPopupHost(); }
        const DxuiDpiScaler   & GetScaler       () const override { return *m_window.GetScaler(); }
        void                    Invalidate      ()       override { m_window.Animate(); m_window.Invalidate(); }
        IDxuiTextRenderer     * GetTextRenderer () const override { return m_window.GetTextRenderer(); }
        const IDxuiTheme      * GetTheme        () const override { return m_window.GetTheme(); }

    private:
        DriveTestWindow  & m_window;
    };

    ExplorerContext       & m_context;
    IFileSystem           & m_fs;
    DiagnosticStore         m_store;
    DriveTestConnections    m_connections;
    DriveRunsByDrive        m_runs;
    DriveTestServices       m_services;
    DriveRunRecorder        m_recorder;
    Host                    m_host         { *this };
    DriveTestPage           m_testPage;
    DriveSuitePage          m_suitePage;
    CrossCheckPage          m_crossPage;
    ReadTestPage            m_readPage;
    RecoveryScanPage        m_recoveryPage;
    DriveSuiteQueue         m_queue;
    ComputerPage            m_computerPage;
    DrivePage               m_drivePage;
    DriveHistoryPage        m_historyPage;
    RunPage                 m_runPage;
    CauseChecklistPage      m_causePage;
    TestDiskPage            m_diskPage;
    DiskChooser             m_chooser;
    DiskImageSaver          m_imageSaver;
    DriveTestTreeEditor     m_editor;
    DriveTestTour           m_tour;

    DxuiTreeView         * m_tree           = nullptr;
    DxuiButton           * m_back           = nullptr;
    DxuiButton           * m_tourButton     = nullptr;
    DxuiButton           * m_export         = nullptr;
    DxuiLabel            * m_title          = nullptr;

    std::wstring           m_selectedId;
    std::wstring           m_pendingId;
    std::string            m_suiteDriveId;
    bool                   m_isClockOn      = false;

    //  The drive whose single test was opened last, by link.
    std::map<std::string, std::string>  m_testDrives;

    std::vector<RunningTest>  m_running;

    //  The checklist whose step was started last, which Back returns to and the
    //  end of a read/write test opens, and the one to open at ApplyPending.
    std::optional<CauseTopic>  m_startedCause;
    std::optional<CauseTopic>  m_pendingCause;

    //  The tree from before the tour, and the connections that changed during
    //  it.
    std::vector<DxuiTreeNode>                      m_savedNodes;
    std::optional<std::vector<DriveTestLinkInfo>>  m_savedLinks;
    std::function<void ()>                         m_onResultsChanged;

    RECT                   m_boundsPx       = {};
    RECT                   m_pageRect       = {};
    RECT                   m_belowRect      = {};
    Zone                   m_zone           = Zone::Tree;
    View                   m_view           = View::None;
    uint64_t               m_animateUntilMs = 0;
    bool                   m_isTicking      = false;
    bool                   m_isMoving       = false;
    bool                   m_isPressed      = false;
};
