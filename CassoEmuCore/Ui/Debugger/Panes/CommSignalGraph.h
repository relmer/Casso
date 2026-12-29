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
//  the pointer crosses every lane.
//
//  Bounds are pixels, like every Dxui control.
//
////////////////////////////////////////////////////////////////////////////////

class CommSignalGraph : public IDxuiControl
{
public:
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

    std::optional<uint64_t>  GetCycleAt  (POINT point) const;
    bool                     TryGetTipAt (POINT point, std::wstring & text) const;

    //  A color for each line of the tip at a point, 0 for the tip's text
    //  color: a line that is on, a byte in progress or an open socket in its
    //  color in the graph, and anything else dimmed.
    std::vector<uint32_t>    GetTipColors (POINT point, const IDxuiTheme & theme) const;

    //  The color of a dimmed line in the tip.
    static uint32_t          GetDimmedTipColor (const IDxuiTheme & theme);

    //  The cycle at an x, the nearest on the graph for one off its lanes.
    uint64_t                 GetCycleAtX  (int x) const;

    //  The color of the list's rows that are in a zoomed graph's cycles, and of
    //  the bar under those cycles in the graph.
    static uint32_t          GetRowMarkArgb (const IDxuiTheme & theme);

    //  A line at a cycle, for the byte the hex view's caret is on; and the
    //  range being dragged over, in x, with the lanes outside it dimmed.
    void                     SetMarker    (std::optional<uint64_t> cycle)        { m_marker = cycle; }
    std::optional<uint64_t>  GetMarker    () const                               { return m_marker; }
    void                     SetDragRange (std::optional<std::pair<int, int>> x) { m_dragRange = x; }

    //  The cycles whose rows are marked in the list, with a bar under them.
    void                     SetMarkedRange (std::optional<std::pair<uint64_t, uint64_t>> cycles) { m_markedRange = cycles; }

    //  The pointer's x while it is over the lanes, for the line drawn there,
    //  or none; true when the line moves, appears or goes.
    bool                     SetPointer  (std::optional<int> x);
    std::optional<int>       GetPointer  () const { return m_pointerX; }

    void                Layout            (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void                Paint             (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    DxuiAccessibleRole  GetAccessibleRole () const override { return DxuiAccessibleRole::Custom; }
    std::wstring        GetAccessibleName () const override { return !m_name.empty() ? m_name : m_isNetwork ? L"Network graph" : L"Serial graph"; }

    static uint32_t     GetStateColor (Byte status);

    //  A serial lane's color. Data sent has a warm color and data received a
    //  cool one, in both logs.
    static uint32_t     GetLaneColor     (size_t lane);
    static uint32_t     GetSentColor     () { return GetLaneColor (CommGraph::kTxd); }
    static uint32_t     GetReceivedColor () { return GetLaneColor (CommGraph::kRxd); }

    //  How many cycles a pixel of the lanes covers.
    double              GetCyclesPerPx   () const;

private:
    int    GetHeightDip  (float laneDip) const;
    int    GetShownCount () const;
    float  GetX          (uint64_t cycle) const;
    void   PaintDrag     (IDxuiPainter & painter, const IDxuiTheme & theme, float bottom) const;
    void   PaintRange    (IDxuiPainter & painter, const IDxuiTheme & theme, float bottom) const;
    void   PaintLevels   (IDxuiPainter & painter, const CommLane & lane, float top, float bottom, uint32_t color) const;
    void   PaintStates   (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, const CommLane & lane, float top, float bottom) const;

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
    std::optional<std::pair<int, int>>            m_dragRange;
    std::optional<std::pair<uint64_t, uint64_t>>  m_markedRange;
    DxuiDpiScaler                                 m_scaler;
};
