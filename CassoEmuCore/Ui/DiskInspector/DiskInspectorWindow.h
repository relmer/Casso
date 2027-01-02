#pragma once

#include "Pch.h"

#include "Ui/DiskInspector/Components/IInspectorComponent.h"
#include "Ui/DiskInspector/Components/IInspectorComponentHost.h"
#include "Ui/DiskInspector/Components/InspectorCommandInterfaces.h"
#include "Ui/DiskInspector/Components/InspectorCommands.h"
#include "Ui/DiskInspector/Components/InspectorSession.h"
#include "Config/DiskInspectorPrefs.h"
#include "Devices/Disk/Inspector/InspectorSearch.h"
#include "Seams/Win32Clipboard.h"
#include "Ui/Chrome/CassoTheme.h"
#include "Ui/DiskInspector/ComparisonSession.h"
#include "Ui/DiskInspector/FindSession.h"
#include "Ui/DiskInspector/FollowHead.h"
#include "Ui/DiskInspector/IDiskInspectorHost.h"
#include "Ui/DiskInspector/InspectorTables.h"
#include "Ui/DiskInspector/InspectorView.h"
#include "Ui/DiskInspector/InspectorWalkthrough.h"
#include "Ui/DiskInspector/InspectorViewModel.h"
#include "Ui/DiskInspector/PlatterRenderer.h"

class PlatterView;
class TrackHeaderView;
class TrackStripView;
class SectorRowView;
class SectorsView;
class NibblesView;
class IssuesView;
class InspectorTableView;
class FluxView;
class FileMapGridView;
class ComparisonPart;
class EditingPart;
class FindPart;
class HostLink;
class InspectorMenus;
class InspectorToolbar;
class ComparisonPlatters;
class PlatterCorners;
class StatusBand;
class StripControls;
class InspectorCommandSet;
class InspectorDialogs;
class InspectorTooltips;
class SelectionPart;
class ScreenNotes;
class ViewTables;
class TrackColumn;
class FilesView;
class DifferencesView;
class FindBar;
class EditBar;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskInspectorWindow
//
//  The disk inspector: a toolbar with the mode selector and the commands; the platter column on the left; and past the splitter the
//  track column with its header, strip, sector row and tabs. It asks its
//  host for a copy of the disk, analyzes the copy in the background, and
//  shows each record as its analysis arrives. The host calls RenderFrame
//  once per frame of its own.
//
////////////////////////////////////////////////////////////////////////////////

class DiskInspectorWindow : public DxuiWindow, private IInspectorComponentHost, private IInspectorFrame, private IInspectorParts
{
public:
    //  Wide enough for the track tabs and the disk tabs on one row, with
    //  Differences among them while comparing.
    static constexpr int     kOpeningWidthDip  = 1280;
    static constexpr int     kOpeningHeightDip = 800;
    static constexpr int     kMinWidthDip      = 960;
    static constexpr int     kMinHeightDip     = 720;
    static constexpr double  kZoomStep         = 1.25;

    //  After input or news from the host, frames are drawn for kActiveMs so
    //  hover fades and menus animate.
    static constexpr int64_t  kActiveMs        = 500;

    DiskInspectorWindow  ();
    ~DiskInspectorWindow () override;

    HRESULT  Create       (HINSTANCE hInstance, HWND hwndOwner, const DxuiTheme * theme, IDiskInspectorHost * host, bool activate);
    HRESULT  ShowDrive    (int drive) override;
    HRESULT  RenderFrame  ();
    void     NoteActivity () { m_activeUntilMs = static_cast<int64_t> (GetTickCount64()) + kActiveMs; }
    int      GetDrive     () const { return m_session.drive; }

    //  Before something discards the pending edits (FR-108): true when there
    //  are none, or the user confirms that they are discarded.
    bool     ConfirmDiscardEdits (const std::wstring & action, std::function<void()> afterSave) override;
    bool     HasUnsavedEdits     () const { return !m_session.edits.IsEmpty(); }

    //  The focused infobar's keys, Tab between its buttons and Esc included.
    bool     TryInfobarKey       (const DxuiKeyEvent & ev);

    //  The window's state to save, and the saved state applied to a new
    //  window before ShowDrive (FR-080). The host sets `isOpen`, and
    //  `isPositioned` for the first inspector window open.
    void     GetPrefs    (DiskInspectorPrefs & inOut) const;
    void     ApplyPrefs  (const DiskInspectorPrefs & prefs, bool isPositioned);

    //  The walkthrough from its first step (FR-153).
    void     OpenWalkthrough () override;

    //  Repair's confirmation with the chosen changes checked, or every
    //  change for none, then the repaired copy written.
    void     OpenRepair  (const std::set<std::wstring> & chosen) override;
    void     ShowFinding (int finding) override;

    //  Repair's confirmation for every change, opened on the first frame
    //  that has the disk, for a host that opens the window to repair it.
    void     RequestRepair () { m_isRepairWanted = true; }

    //  After an Explorer window's file changes on disk, ReloadDisk requests a
    //  new copy. For a file that is gone, NoteFileGone adds a note and the
    //  last analysis stays (FR-074).
    void     ReloadDisk   ();
    void     NoteFileGone ();

    //  Casso Explorer's "Compare disk images": the window's image as A and
    //  the file as B, after the confirmation when edits are pending (FR-108,
    //  FR-117).
    void     CompareWithFile (const std::wstring & path);

    //  The host's dialogs, such as Casso's disk image picker, or null for
    //  Windows' dialogs.
    void     SetHostDialogs  (IHostDialogs * dialogs) { m_session.dialogs = dialogs; }

    //  Another theme object, for a host whose theme is replaced rather than
    //  changed in place.
    void     ChangeTheme  (const DxuiTheme * theme);

    void     Layout            (const RECT & boundsDip, const DxuiDpiScaler & scaler) override;
    void     Paint             (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool     OnMouse           (const DxuiMouseEvent & ev) override;
    bool     OnKey             (const DxuiKeyEvent & ev) override;
    LPCWSTR  GetCursorForPoint (POINT clientPx) const override;

    //  The find bar floats over the views, so the views under it have no
    //  menu there, and its pattern box has one.
    bool     IsPointClipped    (POINT clientPx) const override;
    bool     TryGetContextMenu (const DxuiContextMenuRequest & request, std::vector<DxuiPopupMenuItem> & outItems, POINT & outAt) override;

protected:
    bool  FitsZoom (double zoom);

    IDxuiControl *  GetKeyboardControl () const override;

    void  OnCreate      () override;
    void  OnWindowClose () override;

    DxuiMessageResult  OnSysCommand  (UINT command) override;
    DxuiMessageResult  OnWindowKeyUp (WPARAM vk, LPARAM lParam) override;
    DxuiMessageResult  OnRButtonUp   (WPARAM wParam, LPARAM lParam) override;
    DxuiMessageResult  OnCopyData    (WPARAM sender, LPARAM data) override;

    //  The unsaved edits block a sign-out (FR-108).
    std::wstring       GetSessionBlockReason () const override;

private:
    //  IInspectorComponentHost, through which the components call the window.
    IInspectorComponentHost  & GetHost               () { return *this; }
    DxuiPanel                & GetControlParent      () override { return *this; }
    HWND                       GetOwnerHwnd          () const override { return GetHwnd(); }
    DxuiHwndSource           * GetPopupHost          () const override { return DxuiWindow::GetPopupHost(); }
    IDxuiTextRenderer        * GetTextRenderer       () const override { return DxuiWindow::GetTextRenderer(); }
    void                       Relayout              () override;
    void                       SetStatusNote         (const std::wstring & note) override;
    bool                       Confirm               (const std::wstring & title, const vector<std::wstring> & lines, const std::wstring & action) override;
    void                       TakeTracks            (const InspectorReply & reply) override;
    void                       RequestCopy           () override;
    void                       StartDisk             (std::shared_ptr<const DiskCopy> copy, const std::wstring & reason) override;
    void                       NotifyDiskStarting    (const DiskChange & change) override;
    void                       NotifyDiskStarted     (const DiskChange & change) override;
    void                       NotifyAnalysisChanged () override;
    bool                       OfferReply            (const InspectorReply & reply) override;
    void                       SetWindowZoom         (double zoom) override { SetZoom (zoom); }

    //  IInspectorFrame and IInspectorParts, through which the commands call
    //  the window and its parts.
    void                CloseWindow        () override { OnWindowClose(); }
    double              GetWindowZoom      () const override { return m_zoom; }
    void                RestoreDefaultSize () override;
    void                HideTooltip        () override { m_tooltip.HideImmediate(); }
    InspectorDialogs  & GetDialogs         () override { return *m_dialogs; }
    EditingPart       & GetEditing         () override { return *m_editing; }
    SelectionPart     & GetSelection       () override { return *m_selection; }
    FilesView         & GetFiles           () override { return *m_files; }
    FindPart          & GetFind            () override { return *m_findPart; }
    InspectorToolbar  & GetToolbar         () override { return *m_toolbar; }
    PlatterCorners    & GetCorners         () override { return *m_corners; }
    TrackColumn       & GetTrackColumn     () override { return *m_trackColumn; }
    ComparisonPart    & GetComparison      () override { return *m_comparisonPart; }
    HostLink          & GetHostLink        () override { return *m_hostLink; }

    void          UpdateTitle    ();

    //  What the timer's updates can change with no input, compared from one
    //  timer tick to the next to find whether a frame is due.
    struct TimedState
    {
        bool          isHeadShown       = false;
        int           headQuarterTrack  = -1;
        double        headTurn          = 0.0;
        int           headActivity      = 0;
        const void *  drive             = nullptr;
        const void *  comparison        = nullptr;
        const void *  analysisB         = nullptr;
        uint64_t      comparisonVersion = 0;
        int           quarterTrack      = -1;
        bool          hasPending        = false;
        bool          isCoasting        = false;

        bool  operator== (const TimedState & other) const = default;
    };

    TimedState    GetTimedState  () const;
    bool          CanSweepOnTop  () const;
    vector<RECT>  GetCoversOf    (const IDxuiControl & view) const;
    void          PaintSweep     (IDxuiPainter & painter);



    RECT          GetWalkthroughArea (int area) const;
    void          UpdateControls     ();
    void          SyncEditFocus      ();
    bool          IsViewFocused      () const;
    void          OnSelection        () override;
    void          ShowTrackTab       (int tab) override;
    void          ShowTabContent     ();
    void          SetZoom            (double zoom);
    void          LayoutContent      (const RECT & boundsPx, const DxuiDpiScaler & scaler);
    void          ShowDiskTab        (int tab) override;
    static bool   IsInside           (const RECT & rect, POINT pointPx);

    InspectorSession                      m_session;
    std::unique_ptr<FilesView>            m_files;
    std::unique_ptr<EditingPart>          m_editing;
    std::unique_ptr<ComparisonPart>       m_comparisonPart;
    std::unique_ptr<FindPart>             m_findPart;
    std::unique_ptr<HostLink>             m_hostLink;
    std::unique_ptr<InspectorMenus>       m_menus;
    std::unique_ptr<InspectorToolbar>     m_toolbar;
    std::unique_ptr<StatusBand>           m_statusBand;
    std::unique_ptr<PlatterCorners>       m_corners;
    std::unique_ptr<ComparisonPlatters>   m_platters;
    std::unique_ptr<TrackColumn>          m_trackColumn;
    std::unique_ptr<StripControls>        m_stripControls;
    std::unique_ptr<InspectorDialogs>     m_dialogs;
    std::unique_ptr<ViewTables>           m_tables;
    std::unique_ptr<SelectionPart>        m_selection;
    std::unique_ptr<ScreenNotes>          m_notes;
    DxuiWalkthrough                       m_walkthrough;
    std::unique_ptr<InspectorTooltips>    m_tooltips;
    std::unique_ptr<InspectorCommandSet>  m_commandSet;
    vector<IInspectorComponent *>         m_components;
    InspectorCommands                     m_commands;
    std::wstring                          m_title;
    size_t                                m_titleMark      = std::wstring::npos;
    bool                                  m_isTitleCpm     = false;
    DxuiTooltip                           m_tooltip;
    DxuiTooltip                           m_zoomNote;
    bool                                  m_isSplitting    = false;
    double                                m_splitFraction  = 0.5;
    RECT                                  m_splitterPx     = {};

    DxuiButton            * m_copySector        = nullptr;
    int                     m_flownQuarterTrack = -1;
    int                     m_flownSector       = -1;
    int                     m_flownField        = -1;   // the field outside any sector last flown to
    bool                    m_isFocusShown      = false;
    bool                    m_wasEditing        = false;
    bool                    m_isFileGone        = false;
    bool                    m_isRepairWanted    = false;
    bool                    m_wasSweeping       = false;
    bool                    m_isSweepOnTop      = false;   // the last Paint left the band to the pass over it
    int64_t                 m_activeUntilMs     = 0;
    int64_t                 m_frameDueMs        = 0;       // when the last Paint's content next changes with no input
    int64_t                 m_antStep           = -1;
    int64_t                 m_dashStep          = -1;
    int64_t                 m_pulseStep         = -1;
    TimedState              m_timedState;


    double                                  m_zoom               = 1.0;
};
