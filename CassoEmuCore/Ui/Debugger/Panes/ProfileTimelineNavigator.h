#pragma once

#include "Pch.h"

#include "Ui/Debugger/Panes/DebuggerPaneParts.h"
#include "Ui/Debugger/Panes/ProfileZoom.h"

class FlameGraphView;
class ProfileTimeline;
class SymbolTable;
struct DxuiMouseEvent;





////////////////////////////////////////////////////////////////////////////////
//
//  IProfileNavigatorOwner
//
//  The pane a ProfileTimelineNavigator calls: to build a profile, and to
//  fill its list again once the lists' profile changes.
//
////////////////////////////////////////////////////////////////////////////////

class IProfileNavigatorOwner
{
public:
    virtual ~IProfileNavigatorOwner() = default;

    virtual void  RunProfile (const char * words) = 0;
    virtual void  Refresh    () = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimelineNavigator
//
//  The Profiler's timeline and flame graph zoom. The wheel over the timeline
//  zooms it around the pointer, a drag on it zooms to the cycles dragged
//  over, and the lists and the flame graph are of the cycles it spans. A drag
//  with the middle button pans the timeline or the flame graph, and so does
//  one with the left button on the flame graph. Each zoom and pan is a state
//  that back and forward move through. Each range's profile is stored, so a
//  move back or forward doesn't start a build.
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

    void  SetControls (ProfileTimeline * timeline, FlameGraphView * flameGraph);

    //  The profile the lists and the flame graph are drawn from, and the
    //  zoom's states.
    const Profiles     & GetLists () const { return m_lists; }
    const ProfileZoom  & GetZoom  () const { return m_zoom; }

    ProfileZoom::Target  TakeSnapshotProfile (const std::optional<ProfileData> & byOpcode, const std::optional<ProfileData> & byAddress);
    void                 Reset               ();

    //  The symbols set again in every profile it has, after some were
    //  loaded or changed.
    void                 SetSymbols          (const SymbolTable & symbols);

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

    //  Left and Right while the timeline or the flame graph has the focus, and
    //  Shift+Left and Shift+Right for the flame graph from anywhere in the
    //  pane.
    bool                 PanFocused          (float notches);
    bool                 PanFlame            (float notches);
    bool                 IsOverFlameGraph    (POINT positionDip) const;

private:
    static constexpr int64_t  kWheelGestureMs = 600;    // a pause in the wheel that starts a new state
    static constexpr int64_t  kZoomSettleMs   = 400;    // the wait after the wheel stops before a build
    static constexpr int      kDragDip        = 3;      // the move that makes a press a drag
    static constexpr double   kZoomPerNotch   = 0.8;
    static constexpr double   kPanPerNotch    = 0.1;    // of the view
    static constexpr size_t   kMaxBuilt       = 16;     // the most ranges whose profiles are stored

    //  A drag that pans: where it began, and the view there.
    struct PanDrag
    {
        bool                       isFlame   = false;
        DxuiMouseButton            button    = DxuiMouseButton::None;
        int                        fromX     = 0;
        Range                      view;
        ProfileZoom::State         state;
        std::pair<double, double>  flameView;
        bool                       isMoved   = false;
        bool                       isStored  = false;   // the drag's state is on the stack
    };

    void  Take           (const Profiles & profiles, ProfileZoom::Target target);
    void  SetProfiles    (const Profiles & profiles, const std::optional<Range> & range);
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
    ProfileTimeline            * m_timeline       = nullptr;
    FlameGraphView             * m_flameGraph     = nullptr;
    Profiles                     m_lists;   // the lists', the flame graph's and the timeline's
    ProfileZoom                  m_zoom;
    std::map<Range, Profiles>    m_built;   // the ranges' profiles since the stack was emptied, kMaxBuilt at most
    std::optional<Range>         m_wholeRange;   // the cycles of the profile with no zoom
    std::optional<Range>         m_listsRange;   // the cycles of m_lists
    bool                         m_isFlameDue     = false;   // the lists' next profile is drawn at the state's flame graph zoom
    int64_t                      m_lastWheelMs    = 0;
    std::optional<int64_t>       m_zoomDueMs;
    std::optional<int>           m_dragFromX;
    std::optional<Range>         m_dragRange;
    std::optional<PanDrag>       m_pan;
};
