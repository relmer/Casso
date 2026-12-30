#pragma once

#include "Pch.h"
#include "Debugger/Reply.h"
#include "Ui/Debugger/Panes/ProfileColors.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileTimeline
//
//  The profile's frames across a range of cycles, each a bar as wide as the
//  frames it covers and as tall as its share of their cycles, stacked by
//  routine in the flame graph's colors for the routines ProfileColors has in
//  color, the rest of its cycles together in gray. A frame's tip lists its
//  routines. A line is drawn down the timeline at the pointer, in the
//  history timeline's color for its line at the pointer, and one at the
//  keyboard's cursor while the timeline has the focus.
//
//  Bounds are pixels, like every Dxui control.
//
////////////////////////////////////////////////////////////////////////////////

class ProfileTimeline : public IDxuiControl
{
public:
    ProfileTimeline() { m_focusable = true; }

    static constexpr int       kHeightDip        = 40;
    static constexpr uint32_t  kOtherArgb        = 0xFF808080;   // the routines drawn together
    static constexpr float     kSelectionEdgeDip = 2.0f;

    //  An end of the selected region.
    enum class Edge { First, Last };

    void  SetData   (const std::optional<ProfileData> & profile);
    void  SetColors (const ProfileColors & colors) { colors.Apply (m_routines); }

    //  Where a frame's bar is, as an index in the frames, or none.
    std::optional<size_t>  FindFrameAt (POINT point) const;

    //  The cycles across the timeline. By default, a period of history fills
    //  it from the first frame to the last. A profile counted as the machine
    //  runs is from the newest frame's end back RoutineProfile::kFrameCount
    //  frames, or further to the first frame, so its first few frames are at
    //  the right. Zoomed, it is the range passed to SetView. A cycle can be
    //  before the first.
    using Range = std::pair<int64_t, int64_t>;

    Range    GetView     () const { return m_view.value_or (GetDefaultView()); }
    void     SetView     (int64_t fromCycle, int64_t toCycle);
    void     ResetView   () { m_view.reset(); }
    bool     IsZoomed    () const { return m_view.has_value(); }

    //  The selected region, marked over the bars, or none, and the end of it
    //  that a press at a point would drag.
    void                 SetSelection       (std::optional<Range> selection) { m_selection = selection; }
    std::optional<Edge>  GetSelectionEdgeAt (POINT point) const;

    //  The keyboard's cursor, or the middle of the view while it isn't in it.
    void     SetCursor          (int64_t cycle) { m_cursor = cycle; }
    int64_t  GetCursorOrDefault () const;

    Range    GetDataSpan  () const;
    int64_t  GetCycleAt   (int x) const;
    float    GetCycleX    (int64_t cycle) const;

    //  The frame's number and cycles, or for one shorter than a frame of
    //  video the cycles it is from and to, then its routines by their cycles, and
    //  for each line the color its routine is drawn in, otherArgb for the
    //  routines drawn together, 0 for the frame's line.
    static std::wstring  GetFrameTip (const ProfileFrameEntry & frame, uint64_t frameCycles, const std::vector<ProfileRoutineEntry> & routines,
                                      uint32_t otherArgb, std::vector<uint32_t> & swatches);

    //  The color of the routine at a place in a profile, or none for one that
    //  is drawn with the others, and the color its share of a bar is drawn in.
    static std::optional<size_t>  GetColorIndex (const ProfileRoutineEntry & routine, size_t place);
    static uint32_t               GetShareColor (const ProfileRoutineEntry & routine, size_t place, uint32_t otherArgb);

    //  A routine on one line of a frame's tip: its name, with the address
    //  and the description of a routine that has a symbol.
    static std::string   GetTimelineName (const ProfileRoutineEntry & routine);

    bool  TryGetTipAt (POINT point, std::wstring & text, std::vector<uint32_t> & swatches) const;

    //  The pointer's x while it is over the timeline, for the line drawn
    //  there, or none; true when the line moves, appears or goes.
    bool  SetPointer  (std::optional<int> x);

    void                Layout            (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void                Paint             (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    DxuiAccessibleRole  GetAccessibleRole () const override { return DxuiAccessibleRole::Custom; }
    std::wstring        GetAccessibleName () const override { return L"Profile timeline"; }
    void                OnFocusChanged    (bool isFocused) override { m_isFocused = isFocused; }
    LPCWSTR             GetCursorForPoint (POINT clientPx) const override;

    static constexpr size_t  kTipRoutines = 6;

private:
    Range            GetDefaultView () const;

    //  The cycles a frame drawn at full height has.
    static uint64_t  GetCapacity    (const ProfileFrameEntry & frame, uint64_t frameCycles);

    std::vector<ProfileFrameEntry>    m_frames;
    uint64_t                          m_frameCycles = 17030;   // the cycles to a frame
    std::vector<ProfileRoutineEntry>  m_routines;
    bool                              m_isFocused   = false;
    bool                              m_isPeriod    = false;   // built from a period of history
    DxuiDpiScaler                     m_scaler;
    std::optional<int>                m_pointerX;
    std::optional<Range>              m_view;
    std::optional<Range>              m_selection;
    std::optional<int64_t>            m_cursor;
};
