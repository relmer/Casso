#pragma once

#include "Pch.h"

#include "Ui/Debugger/Panes/CommGraph.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CommSignalGraph
//
//  The serial or network log's lanes over a span of cycles, a lane to a
//  row under its name: for the serial log each line as a trace between its
//  high and low levels, for the network log each socket's states as bands
//  tinted by state with the state's text in them, and a tick up for each send
//  and down for each receive. The time the span starts at and its length are along the bottom. A
//  tip at the pointer lists every shown lane's state there, and a line at
//  the pointer crosses every lane, as one at the keyboard's cursor does while
//  the graph has the focus. A selected region is a band across every lane.
//
//  Bounds are pixels, like every Dxui control.
//
////////////////////////////////////////////////////////////////////////////////

class CommSignalGraph : public IDxuiControl
{
public:
    CommSignalGraph() { m_focusable = true; }

    //  An end of the selected region.
    enum class Edge { First, Last };

    static constexpr int  kLaneDip    = 18;
    static constexpr int  kMinLaneDip = 10;
    static constexpr int  kMaxLaneDip = 80;
    static constexpr int  kLabelDip   = 64;

    //  The width for a socket's host and port.
    static constexpr int  kSocketLabelDip = 190;

    static constexpr int  kAxisDip    = 16;

    void  SetLanes (std::vector<CommLane> lanes, std::vector<bool> shown, uint64_t first, uint64_t last, bool isNetwork);

    //  The width of the lanes' names, and the graph's accessible name, for a log
    //  other than the serial and network logs.
    void  SetLabels    (int labelDip, std::wstring name) { m_labelDip = labelDip; m_name = std::move (name); }

    void  SetTimeScale (const CommTimeScale & scale) { m_scale = scale; }

    //  The height for the visible lanes and the axis, at the height a lane has
    //  been set to, and the least one. A lane's drawn height is its part of
    //  the graph's bounds.
    int   GetHeightDip        () const { return GetHeightDip (m_laneDip); }
    int   GetMinimumHeightDip () const { return GetHeightDip ((float) kMinLaneDip); }
    int   GetNaturalHeightDip () const { return GetHeightDip ((float) kLaneDip); }

    //  A lane's height, the same as lanes are turned on and off.
    void  SetLaneDip          (float dip) { m_laneDip = std::clamp (dip, (float) kMinLaneDip, (float) kMaxLaneDip); }
    float GetLaneDip          () const    { return m_laneDip; }

    //  The lane height that makes the graph as tall as `dip`.
    void  SetHeightDip        (int dip);

    //  The cycles the graph spans.
    uint64_t  GetFirst () const { return m_first; }
    uint64_t  GetLast  () const { return m_last; }

    //  The index of the lane at a point, its label included; none off the lanes.
    std::optional<size_t>          GetLaneAt   (POINT point) const;
    const std::wstring           & GetLaneName (size_t lane) const { return m_lanes[lane].name; }
    const std::vector<CommLane>  & GetLanes    () const { return m_lanes; }
    std::optional<uint64_t>        GetCycleAt  (POINT point) const;
    bool                           TryGetTipAt (POINT point, std::wstring & text) const;

    //  A color for each line of the tip at a point, 0 for the tip's text
    //  color: a line that is on, a byte in progress or an open socket in its
    //  color in the graph, and anything else dimmed.
    std::vector<uint32_t>    GetTipColors (POINT point, const IDxuiTheme & theme) const;

    //  The color of a dimmed line in the tip.
    static uint32_t          GetDimmedTipColor (const IDxuiTheme & theme);

    //  The cycle at an x, the nearest on the graph for one off its lanes.
    uint64_t                 GetCycleAtX  (int x) const;

    //  And the x of a cycle, or of the nearest one on the graph.
    int                      GetXOf       (uint64_t cycle) const { return (int) std::lround (GetX (cycle)); }

    //  The color of the list's rows that are in the selected region, and of the
    //  region on the graph.
    static uint32_t          GetRowMarkArgb (const IDxuiTheme & theme);

    //  A line at a cycle, for the byte the hex view's caret is on.
    void                     SetMarker    (std::optional<uint64_t> cycle) { m_marker = cycle; }
    std::optional<uint64_t>  GetMarker    () const                        { return m_marker; }

    //  The selected region, whose rows are marked in the list, and the end of it
    //  within a few pixels of a point.
    void                     SetRegion       (std::optional<std::pair<uint64_t, uint64_t>> cycles) { m_region = cycles; }
    std::optional<Edge>      GetRegionEdgeAt (POINT point) const;

    //  The keyboard's cursor, or while it hasn't been on these cycles, the
    //  marker or else the graph's middle.
    void                     SetCursor          (uint64_t cycle) { m_cursor = cycle; }
    std::optional<uint64_t>  GetCursor          () const         { return (m_isFocused && IsOnGraph (m_cursor)) ? m_cursor : std::nullopt; }
    uint64_t                 GetCursorOrDefault () const;

    //  The pointer's x while it is over the lanes, for the line drawn there,
    //  or none; true when the line moves, appears or goes.
    bool                     SetPointer  (std::optional<int> x);
    std::optional<int>       GetPointer  () const { return m_pointerX; }

    void                Layout            (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void                Paint             (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    void                OnFocusChanged    (bool isFocused) override { m_isFocused = isFocused; }

    //  Left and right arrows over an end of the region.
    LPCWSTR             GetCursorForPoint (POINT clientPx) const override { return GetRegionEdgeAt (clientPx).has_value() ? IDC_SIZEWE : nullptr; }

    DxuiAccessibleRole  GetAccessibleRole () const override { return DxuiAccessibleRole::Custom; }
    std::wstring        GetAccessibleName () const override { return !m_name.empty() ? m_name : m_isNetwork ? L"Network graph" : L"Serial graph"; }

    static uint32_t     GetStateColor (Byte status);

    //  A serial lane's color. Data sent has a warm color and data received a
    //  cool one, in both logs.
    static uint32_t     GetLaneColor     (size_t lane);
    uint32_t            GetLineColor     (size_t lane) const;
    static uint32_t     GetSentColor     () { return GetLaneColor (CommGraph::kTxd); }
    static uint32_t     GetReceivedColor () { return GetLaneColor (CommGraph::kRxd); }

    //  How many cycles a pixel of the lanes covers.
    double              GetCyclesPerPx   () const;

private:
    using Span = std::pair<float, float>;

    int                  GetHeightDip     (float laneDip) const;
    int                  GetShownCount    () const;
    bool                 IsLaneShown      (size_t lane) const { return lane >= m_shown.size() || m_shown[lane]; }
    float                GetLaneHeight    () const;
    float                GetX             (uint64_t cycle) const;
    std::optional<Span>  GetRegionSpan    () const;
    bool                 IsOnGraph        (std::optional<uint64_t> cycle) const { return cycle.has_value() && *cycle >= m_first && *cycle < m_last; }
    void                 PaintRegionTint  (IDxuiPainter & painter, const IDxuiTheme & theme, float bottom) const;
    void                 PaintRegionEdges (IDxuiPainter & painter, const IDxuiTheme & theme, float bottom) const;
    void                 PaintLines       (IDxuiPainter & painter, const IDxuiTheme & theme, float bottom) const;
    void                 PaintLevels      (IDxuiPainter & painter, const CommLane & lane, float top, float bottom, uint32_t color) const;
    void                 PaintStates      (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, const CommLane & lane, float top, float bottom) const;

    std::vector<CommLane>                         m_lanes;
    std::vector<bool>                             m_shown;
    uint64_t                                      m_first       = 0;
    uint64_t                                      m_last        = 1;
    bool                                          m_isNetwork   = false;
    int                                           m_labelDip    = kLabelDip;
    std::wstring                                  m_name;
    float                                         m_laneDip     = (float) kLaneDip;
    CommTimeScale                                 m_scale;
    std::optional<int>                            m_pointerX;
    std::optional<uint64_t>                       m_marker;
    std::optional<uint64_t>                       m_cursor;
    std::optional<std::pair<uint64_t, uint64_t>>  m_region;
    bool                                          m_isFocused   = false;
    DxuiDpiScaler                                 m_scaler;
};
