#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LogOverview
//
//  A strip over a log's graph with the log's whole timeline: how many entries
//  each part of it has, a window over the part that is on the graph, and the
//  selected region.
//
//  A drag of the window moves the graph, and a drag of one of its ends zooms
//  it. A press off the window moves the window there. A double-click zooms to the
//  whole timeline. With the focus, Left and Right move the window, Up and Down
//  zoom, Home and End go to the timeline's ends, and Enter zooms to all of it.
//
//  Bounds are pixels, like every Dxui control.
//
////////////////////////////////////////////////////////////////////////////////

class LogOverview : public IDxuiControl
{
public:
    using Range    = std::pair<uint64_t, uint64_t>;
    using WindowFn = std::function<void (Range window, bool isNewState)>;
    using ZoomFn   = std::function<void (bool isIn)>;
    using WholeFn  = std::function<void ()>;

    static constexpr int     kHeightDip = 20;
    static constexpr size_t  kParts     = 400;     // of the timeline, each with a count of its entries

    LogOverview();

    //  `onWindow` is called with the cycles to put on the graph, and whether
    //  they are a new state to go back from or a change to the last one.
    void  SetOnWindow   (WindowFn fn) { m_onWindow = std::move (fn); }
    void  SetOnZoom     (ZoomFn fn)   { m_onZoom   = std::move (fn); }
    void  SetOnWhole    (WholeFn fn)  { m_onWhole  = std::move (fn); }

    //  The width of the graph's labels, which the strip starts after.
    void  SetLabelDip   (int dip) { m_labelDip = dip; }

    //  The first cycle of the timeline and the one after its last, the ones on
    //  the graph, and the entries in each part.
    void  SetTimeline   (Range extent, Range window, std::vector<size_t> parts);
    void  SetRegion     (std::optional<Range> region) { m_region = region; }

    const Range                & GetExtent () const { return m_extent; }
    const Range                & GetWindow () const { return m_window; }
    const std::vector<size_t>  & GetParts  () const { return m_parts; }
    bool                         IsWhole   () const { return m_window.first <= m_extent.first && m_window.second >= m_extent.second; }

    bool      IsOver      (POINT point) const;
    uint64_t  GetCycleAtX (int x) const;
    int       GetXOf      (uint64_t cycle) const { return (int) std::lround (GetX (cycle)); }

    void                Layout            (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void                Paint             (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool                OnMouse           (const DxuiMouseEvent & ev) override;
    bool                OnKey             (const DxuiKeyEvent & ev) override;
    void                OnFocusChanged    (bool isFocused) override { m_isFocused = isFocused; }
    LPCWSTR             GetCursorForPoint (POINT clientPx) const override;
    DxuiAccessibleRole  GetAccessibleRole () const override { return DxuiAccessibleRole::Custom; }
    std::wstring        GetAccessibleName () const override { return L"Timeline overview"; }

private:
    enum class Grip { None, Window, First, Last };

    static constexpr int     kDragDip  = 3;
    static constexpr int     kEdgeDip  = 5;
    static constexpr double  kPanStep  = 0.1;      // of the window

    float  GetX          (uint64_t cycle) const;
    float  GetLeft       () const { return (float) m_boundsDip.left + m_scaler.ToPxf ((float) m_labelDip); }
    double GetCyclesPerPx() const;
    Grip   GetGripAt     (POINT point) const;
    bool   IsDoubleClick (const DxuiMouseEvent & ev);
    void   Press         (const DxuiMouseEvent & ev);
    void   Drag          (int x);
    void   MoveWindow    (double first, bool isNewState);
    void   SendWindow    (Range window, bool isNewState);
    void   PaintParts    (IDxuiPainter & painter, const IDxuiTheme & theme, float top, float height) const;
    void   PaintWindow   (IDxuiPainter & painter, const IDxuiTheme & theme, float top, float height) const;

    WindowFn              m_onWindow;
    ZoomFn                m_onZoom;
    WholeFn               m_onWhole;
    Range                 m_extent    = { 0, 1 };
    Range                 m_window    = { 0, 1 };
    std::optional<Range>  m_region;
    std::vector<size_t>   m_parts;
    int                   m_labelDip  = 0;
    bool                  m_isFocused = false;
    Grip                  m_grip      = Grip::None;     // what the left button is dragging
    int                   m_pressX    = 0;
    Range                 m_pressed   = { 0, 1 };       // the window at the press
    bool                  m_isMoved   = false;
    ULONGLONG             m_lastPress = 0;              // the time of a press that can be a double-click's first
    POINT                 m_lastAt    = {};
    DxuiDpiScaler         m_scaler;
};
