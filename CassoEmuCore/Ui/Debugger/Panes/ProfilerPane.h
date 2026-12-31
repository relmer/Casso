#pragma once

#include "Ui/Debugger/Panes/ProfileRows.h"
#include "Ui/Debugger/Panes/ProfileTimelineNavigator.h"
#include "Ui/Debugger/Panes/ToolPanes.h"

class FlameGraphView;
class LogOverview;
class ProfileProgress;
class ToolbarLabelEntry;





////////////////////////////////////////////////////////////////////////////////
//
//  ProfilerPane
//
//  The profile as PROFILE lists it: its totals, then each opcode's count and
//  cycles, the addresses that took the most cycles, the routines, or the call
//  tree, a routine two spaces in under its caller per level. Its bar turns
//  profiling on and off, resets and saves it and chooses the view; a timeline
//  of frames runs across the top, and in the flame graph view the flame graph
//  is drawn in place of the list. A profile counted as the machine runs is
//  read while the machine is paused, and one built from history once it is
//  built.
//
//  The wheel over the timeline zooms it around the pointer, as Ctrl+wheel
//  anywhere over the pane does, and a drag on it selects a region. The list and
//  the flame graph are of the region, or with none, of the cycles it spans.
//  Each zoom and pan is a state that the mouse's
//  back and forward buttons and Alt+Left and Alt+Right move through.
//
////////////////////////////////////////////////////////////////////////////////

class ProfilerPane : public ToolListPane, private IProfileNavigatorOwner
{
public:
    static constexpr int       kTotalsHeightDip  = 22;
    static constexpr int       kProgressWidthDip = 280;
    static constexpr int64_t   kBarDelayMs       = 500;     // a build done before this has no bar, so a quick one doesn't flash it
    static constexpr int64_t   kSourceWaitMs     = 5000;    // the longest wait for a program to be decompiled
    static constexpr int64_t   kNoBuildMs        = 1000;    // with no build for this long, the profile the machine has is taken whatever its period
    static constexpr uint64_t  kRebuildCycles    = 17030;   // a frame: a stop nearer than this to the last build doesn't rebuild the profile

    //  The periods in the Show profile drop-down: the words PROFILE HISTORY
    //  takes, and the drop-down's.
    struct Period
    {
        const char     * words;
        const wchar_t  * label;
    };

    static const std::vector<Period> &  GetPeriods ();

    //  The period whose HISTORY argument is `argument`; the first, the last
    //  5 seconds, for an empty or unknown one.
    static size_t                       GetPeriodIndex (const std::string & argument);

    explicit ProfilerPane (const DebuggerPaneParts & parts);
    ~ProfilerPane() override;

    //  The bar's view and Show drop-downs, by their command ids; and where
    //  the timeline is drawn.
    static constexpr int  kViewCommand   = 4;
    static constexpr int  kPeriodCommand = 5;
    static constexpr int  kRegionCommand = 6;     // Zoom to region, and Clear region after it
    static constexpr int  kByCommand     = 8;
    RECT                  GetTimelineRect () const;

    ProfileRows::View  GetView () const { return m_view; }
    bool               IsOn    () const { return m_isOn; }
    void               SetView (ProfileRows::View view);

    //  A choice in the Show profile drop-down, by its index in GetPeriods,
    //  which runs PROFILE HISTORY for it; and whether a profile is building,
    //  with the progress bar up.
    void                                ShowPeriod (size_t period);

    //  Builds the profile of the cycles in [first, last), for a region selected
    //  on a log's graph, in place of the period's until one is chosen or the
    //  machine stops somewhere else.
    void  ShowCycles   (uint64_t first, uint64_t last);

    //  Builds the profile of the period the user chose, and saves the choice for the next session.
    void  ChoosePeriod (size_t period);
    bool  IsBuilding   () const override { return m_isBuilding; }
    bool  IsPeriodDue  () const { return m_isPeriodDue; }
    bool  IsBarShown   () const { return m_isBarShown; }

    //  The timeline's zoom, and the profile the list is drawn
    //  from.
    ProfileTimelineNavigator  & GetNavigator () { return m_navigator; }

    //  The bar's commands, as last built.
    const std::vector<std::shared_ptr<DxuiCommand>> &  GetCommands () const { return m_commands; }

    void                         CreateControls        () override;
    void                         Configure             () override;
    void                         AddToDock             (DxuiDockSite & dock) override;
    std::vector<IDxuiControl *>  GetControls           () const override;
    std::vector<DxuiToolbar *>   GetBars               () const override { return { m_bar.GetBar() }; }
    void                         Apply                 (const DebuggerViewSnapshot & snapshot) override;
    bool                         Tick                  (int64_t nowMs) override;
    void                         PlaceBar              () override { m_bar.Place(); BuildIfDue(); }
    bool                         RouteEarlyMouse       (const DxuiMouseEvent & ev) override;
    bool                         RouteBarMouse         (const DxuiMouseEvent & ev) override { return m_bar.RouteMouse (ev); }
    bool                         RouteContentMouse     (const DxuiMouseEvent & ev) override;
    bool                         RouteMiddleMouse      (const DxuiMouseEvent & ev) override { return m_navigator.RoutePan (ev); }
    bool                         ZoomContent           (float notches, std::optional<POINT> clientPx) override { return m_navigator.ZoomContent (notches, clientPx); }
    bool                         ResetContentZoom      () override { return m_navigator.ResetContentZoom(); }
    bool                         RouteEditKey          (const DxuiKeyEvent & ev, IDxuiControl * focused) override;
    bool                         TryGetTipAt           (POINT clientPx, DxuiTip & tip);
    std::string                  GetTipHeadWithComment (const ProfileRoutineEntry & routine) const;
    static std::string           GetSymbolSpace        (const DebugAddress & at);
    bool                         AddMenuItems          (DxuiListView * list, int row, PaneMenuItems & items) override;
    void                         AddContentMenuItems   (POINT clientPx, PaneMenuItems & items) override;

private:
    void  RunProfile     (const char * words) override;
    void  Refresh        () override;
    void  BuildIfDue     ();
    bool  IsStale        (const DebuggerViewSnapshot & snapshot);

    //  The profile in a snapshot, of a paused machine or a running one.
    static const std::optional<ProfileData>  & GetProfile (const DebuggerViewSnapshot & snapshot);
    void                                       UpdateBar  ();

    //  Whether a build's cycles are those of a period that ends where the
    //  build does.
    static bool  IsOfPeriod (const CycleRange & range, size_t period);

    bool                    ApplySample      (const DebuggerViewSnapshot & snapshot);
    void                    SetBarEntries    ();
    void                    SetViewMenu      ();
    bool                    HasProcedures    () const;
    bool                    ApplyPascal      (const DebuggerViewSnapshot & snapshot);
    void                    ChooseBy         (bool isByProcedure);
    static const wchar_t  * GetByLabel       (bool isByProcedure);
    void                    ShowProcedure    (const PascalPosition & procedure);
    bool                    ShowSource       (const PascalPosition & procedure);
    void                    AddProcedureItem (const std::shared_ptr<const PascalPosition> & procedure, PaneMenuItems & items);
    void                    Save             ();
    void                    SortBy           (int column);

    IDebuggerWindowHost * const                                              & m_windowHost;
    DxuiWindow                                                               & m_paneWindow;
    IPaneDialogs                                                             & m_paneDialogs;
    IPaneLayout                                                              & m_paneLayout;
    IPaneRouting                                                             & m_paneRouting;
    IPaneNavigator                                                           & m_paneNavigator;
    IPaneCommands                                                            & m_paneCommands;
    IPaneFocus                                                               & m_paneFocus;
    SymbolComments                                                           & m_symbolComments;
    const LatestSnapshot                                                     & m_latest;
    PaneBarSlot                                                                m_bar;
    LogOverview                                                              * m_overview        = nullptr;
    ProfileTimeline                                                          * m_timeline        = nullptr;
    ProfileProgress                                                          * m_progress        = nullptr;
    DxuiLabel                                                                * m_totals          = nullptr;
    std::unique_ptr<ToolbarLabelEntry>                                         m_showLabel;
    size_t                                                                     m_period          = 0;
    std::optional<CycleRange>                                                  m_cycles;   // ShowCycles', in place of the period
    bool                                                                       m_isPeriodDue     = false;   // the profile on screen is of the period before the one chosen
    std::optional<int64_t>                                                     m_waitSinceMs;   // when the build the bar is for began
    bool                                                                       m_isBarShown      = false;
    uint64_t                                                                   m_symbolRevision  = 0;   // of the symbols set in the profiles
    int64_t                                                                    m_lastBuildingMs  = 0;   // when the chosen period was last seen building
    bool                                                                       m_isPeriodRead    = false;
    bool                                                                       m_isBuilding      = false;
    bool                                                                       m_isPaused        = false;
    std::optional<uint64_t>                                                    m_stopCycle;   // where the machine is stopped, with history
    std::optional<uint64_t>                                                    m_builtCycle;   // the stop the last profile was requested at
    bool                                                                       m_isSample        = false;   // a walkthrough's sample is on screen
    FlameGraphView                                                           * m_flameGraph      = nullptr;
    std::vector<std::shared_ptr<DxuiCommand>>                                  m_commands;
    ProfileRows::View                                                          m_view            = ProfileRows::View::Routines;
    ProfileRows::Sorts                                                         m_sorts           = ProfileRows::GetDefaultSorts();
    std::vector<size_t>                                                        m_order;   // the list's rows as indexes in the profile's entries
    std::optional<size_t>                                                      m_selectedRoutine;   // the flame graph's selection, an index in the profile's routines
    bool                                                                       m_isOn            = false;
    ProfileTimelineNavigator                                                   m_navigator;
    bool                                                                       m_isByProcedure   = true;
    bool                                                                       m_hasProcedures   = false;   // the bar has the choice between procedures and routines
    std::shared_ptr<const std::vector<std::shared_ptr<const PascalSource>>>    m_pascalSources;   // of the identifiers in the profiles
    //  A procedure whose Pascal is being made, and until when it is waited for.
    std::optional<PascalPosition>                m_dueProcedure;
    int64_t                                      m_dueUntilMs      = 0;
};
