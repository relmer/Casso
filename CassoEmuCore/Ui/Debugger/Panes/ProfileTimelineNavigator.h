#pragma once

#include "Pch.h"

#include "Debugger/ProfileNames.h"
#include "Ui/Debugger/Panes/DebuggerPaneParts.h"
#include "Ui/Debugger/Panes/DoublePress.h"
#include "Ui/Debugger/Panes/LogOverview.h"
#include "Ui/Debugger/Panes/ProfileColors.h"
#include "Ui/Debugger/Panes/ProfileZoom.h"

class FlameGraphView;
class ProfileTimeline;
class SymbolTable;
struct DxuiKeyEvent;
struct DxuiMouseEvent;





////////////////////////////////////////////////////////////////////////////////
//
//  IProfileNavigatorOwner
//
//  The pane a ProfileTimelineNavigator calls: to build a profile, to test
//  whether a build is under way, and to fill its list again once the lists'
//  profile changes.
//
////////////////////////////////////////////////////////////////////////////////

class IProfileNavigatorOwner
{
public:
    virtual ~IProfileNavigatorOwner() = default;

    virtual void  RunProfile (const char * words) = 0;
    virtual void  Refresh    () = 0;
    virtual bool  IsBuilding () const = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimelineNavigator
//
//  The Profiler's timeline and flame graph zoom, and a region of the
//  timeline, which is apart from the zoom, as on a log's graph. The wheel over
//  the timeline zooms it around the pointer. A drag on it selects the cycles
//  it crosses, a drag of an end of the region moves that end, a click outside
//  the region clears it, and a double-click in it zooms to it. The lists and the flame graph are of
//  the region, or with none, of the cycles the timeline spans. A drag
//  with the middle button pans the timeline or the flame graph, and so does
//  one with the left button on the flame graph. Each zoom and pan is a state
//  that back and forward move through. Each range's profile is stored, so a
//  move back or forward doesn't start a build. A strip over the timeline has
//  the whole profile's cycles, with a window over those on the timeline.
//
////////////////////////////////////////////////////////////////////////////////

class ProfileTimelineNavigator
{
public:
    using Range = ProfileZoom::Range;

    //  A profile and its address counts, as a snapshot has them.
    struct Profiles
    {
        std::optional<ProfileData>  byOpcode;
        std::optional<ProfileData>  byAddress;
    };

    ProfileTimelineNavigator (const DebuggerPaneParts & parts, IProfileNavigatorOwner & owner);

    void  SetControls (LogOverview * overview, ProfileTimeline * timeline, FlameGraphView * flameGraph);

    //  The profile the lists and the flame graph are drawn from, and the
    //  zoom's states.
    const Profiles     & GetLists () const { return m_lists; }
    const ProfileZoom  & GetZoom  () const { return m_zoom; }

    ProfileZoom::Target  TakeSnapshotProfile (const std::optional<ProfileData> & byOpcode, const std::optional<ProfileData> & byAddress);
    void                 Reset               ();

    //  The symbols set again in every profile it has, after some were
    //  loaded or changed.
    void                 SetSymbols          (const SymbolTable & symbols);

    //  Whether the routines of a Pascal program's profiles are its procedures.
    void                 SetByProcedure      (bool isByProcedure);

    //  The procedures' identifiers set again in every profile it has.
    void                 SetProcedureNames   (const ProfileNames::ProcedureNameFn & getName);

    //  Whether a build from history was taken or passed over already.
    bool                 IsTaken             (const ProfileData & profile) const { return m_zoom.IsSeen (profile.historyBuild); }

    //  A walkthrough's sample in place of the profile, which the zoom doesn't
    //  route; and no profile, until the next one from the machine.
    void                 ShowSample          (const std::optional<ProfileData> & byOpcode, const std::optional<ProfileData> & byAddress);
    void                 Clear               ();
    void                 OnFlameZoom         (size_t node);
    bool                 Tick                (int64_t nowMs);
    bool                 GoBack              ();
    bool                 GoForward           ();
    bool                 ZoomAt              (const DxuiMouseEvent & ev);
    void                 ZoomFlameAt         (const DxuiMouseEvent & ev);
    bool                 ZoomContent         (float notches, std::optional<POINT> clientPx);
    bool                 ResetContentZoom    ();
    bool                 RouteDrag           (const DxuiMouseEvent & ev);
    bool                 RoutePan            (const DxuiMouseEvent & ev);
    bool                 IsOverTimeline      (POINT positionDip) const;
    bool                 IsOverOverview      (POINT positionDip) const;

    const std::optional<Range>  & GetRegion  () const { return m_region; }

    //  False with no region.
    bool                 ClearRegion         ();
    bool                 ZoomToRegion        ();

    //  A key while `focused`, a control of the pane, has the focus. Alt+Left
    //  and Alt+Right move back and forward, and Escape clears the region. On the
    //  timeline, Left and Right move the cursor, Shift selects from it, Ctrl
    //  takes bigger steps, and Enter zooms to the region. Left and Right pan the
    //  flame graph while it has the focus, and with Shift, from the rest of the
    //  pane.
    bool                 RouteKey            (const DxuiKeyEvent & ev, const IDxuiControl * focused);
    bool                 PanFlame            (float notches);
    bool                 IsOverFlameGraph    (POINT positionDip) const;

private:
    static constexpr int64_t  kWheelGestureMs = 600;    // a pause in the wheel that starts a new state
    static constexpr int64_t  kZoomSettleMs   = 400;    // the wait after the wheel stops before a build
    static constexpr int      kDragDip        = 3;      // the move that makes a press a drag
    static constexpr double   kZoomPerNotch   = 0.8;
    static constexpr double   kPanPerNotch    = 0.1;    // of the view
    static constexpr size_t   kMaxBuilt       = 16;     // the most ranges whose profiles are stored
    static constexpr int64_t  kCursorSteps    = 100;    // of the cursor, across the view
    static constexpr int64_t  kCursorBigSteps = 10;

    //  A drag that pans: where it began, and the view there.
    struct PanDrag
    {
        bool                       isFlame   = false;
        DxuiMouseButton            button    = DxuiMouseButton::None;
        int                        fromX     = 0;
        Range                      view;
        std::pair<double, double>  flameView;
        bool                       isMoved   = false;
        bool                       isStored  = false;   // the drag's state is on the stack
    };

    void  Take           (Profiles profiles, ProfileZoom::Target target);
    void  SetByProcedure (Profiles & ioProfiles) const;
    void  SetLists       (const Profiles & profiles, const std::optional<Range> & range);
    void  SetTimeline    (const std::optional<ProfileData> & profile, const std::optional<Range> & range);
    void  ShowColors     ();
    void  RequestDue     ();
    void  UpdateOverview ();

    //  The cycles on the timeline, and those of the region or, with none, of the
    //  timeline.
    Range GetViewRange   () const { return m_zoom.GetState().view.value_or (*m_wholeRange); }
    Range GetListsRange  () const { return m_region.value_or (GetViewRange()); }

    //  The profile the timeline is drawn from.
    const std::optional<ProfileData>  & GetTimelineProfile () const;

    void  SetRegion      (int64_t from, int64_t to);
    void  PressTimeline  (const DxuiMouseEvent & ev);
    void  MoveCursor     (int steps, bool isBig, bool isSelecting);
    void  ChangeView     (const std::optional<Range> & view, bool isNew);
    void  ShowWhole      ();
    void  Request        (const Range & range);
    void  ApplyState     (bool isFlameZoomSet);
    void  PushState      (const ProfileZoom::State & state);
    void  SetFlame       (const ProfileZoom::State & state);
    void  SetView        (const std::optional<Range> & view);
    void  StoreState     (const ProfileZoom::State & state, bool isNew);
    void  MovePan        (int x);
    bool  ZoomFlameTo    (const std::pair<double, double> & view, bool isNew);
    bool  IsNewWheel     ();
    bool  IsFlameShown   () const;
    bool  IsFlameFocused () const;
    bool  IsShown        () const;

    IPaneLayout                & m_paneLayout;
    IPaneRouting               & m_paneRouting;
    IPaneFocus                 & m_paneFocus;
    IProfileNavigatorOwner     & m_owner;
    LogOverview                * m_overview       = nullptr;
    ProfileTimeline            * m_timeline       = nullptr;
    FlameGraphView             * m_flameGraph     = nullptr;
    Profiles                     m_lists;   // the lists' and the flame graph's, and the timeline's with no region
    ProfileZoom                  m_zoom;
    ProfileColors                m_colors;
    std::map<Range, Profiles>    m_built;   // the ranges' profiles since the stack was emptied, kMaxBuilt at most
    std::optional<Range>         m_wholeRange;   // the cycles of the profile with no zoom
    std::optional<Range>         m_listsRange;      // the cycles of m_lists
    std::optional<Range>         m_timelineRange;   // the cycles of the timeline's profile
    std::optional<Range>         m_requestedRange;  // the cycles of the build started last
    std::optional<Range>         m_region;
    bool                         m_isByProcedure  = true;
    bool                         m_isFlameDue     = false;   // the lists' next profile is drawn at the state's flame graph zoom
    int64_t                      m_lastWheelMs    = 0;
    std::optional<int64_t>       m_zoomDueMs;
    DoublePress                  m_double;
    std::optional<int>           m_dragFromX;             // the left button's press on the timeline
    int64_t                      m_dragAnchor     = 0;    // the end of the region that a drag doesn't move
    int                          m_dragOffset     = 0;    // from the pointer to the end being dragged
    bool                         m_isDragMoved    = false;
    bool                         m_isPressOutside = false;   // the press was outside the region, so a click clears it
    std::optional<int64_t>       m_keyAnchor;             // the end of the region that Shift+Left and Shift+Right don't move
    std::optional<PanDrag>       m_pan;
};
