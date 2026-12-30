#pragma once

#include "Pch.h"

#include "Widgets/DxuiPopupMenu.h"

class IDxuiPainter;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiScrollInfo
//
//  Thin derivation of the Win32 SCROLLINFO whose constructor manages the
//  cbSize ABI field, so callers never set it by hand. Layout is identical
//  to SCROLLINFO (no extra members, no virtuals), so a DxuiScrollInfo is
//  pointer-interconvertible with its base and may be passed anywhere a
//  SCROLLINFO is expected.
//
////////////////////////////////////////////////////////////////////////////////

struct DxuiScrollInfo : SCROLLINFO
{
    DxuiScrollInfo() : SCROLLINFO{} { cbSize = sizeof (SCROLLINFO); }
};





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiScrollbar
//
//  A single, orientation-parameterized scrollbar: the one 1-D component
//  that both the vertical and horizontal bars of a scrollable view share,
//  replacing the mirror-image copies that used to live inside the view.
//
//  The model is Win32's: a SCROLLINFO range (nMin / nMax), a page extent
//  (nPage), and a position (nPos). Units are the host's own — rows for a
//  row-quantized vertical bar, pixels for a horizontal one — since the
//  geometry math is unit-agnostic. The host lays out the track rectangle
//  (which strip the bar occupies, in widget-relative pixels) and feeds the
//  model; the bar owns arrow / track / thumb geometry, hit-testing, the
//  thumb-drag lifecycle, and painting.
//
//  Interaction reports through onScroll as a Win32 scroll code (SB_LINEUP,
//  SB_LINEDOWN, SB_PAGEUP, SB_PAGEDOWN, SB_THUMBTRACK) plus the resulting
//  position, mirroring a WM_VSCROLL / WM_HSCROLL notification.
//
////////////////////////////////////////////////////////////////////////////////

class DxuiScrollbar
{
public:
    enum class Orientation { Vertical = SB_VERT, Horizontal = SB_HORZ };

    // Resolved geometry, all widget-relative pixels. The thumb keeps a
    // float position / length for sub-pixel smoothness; the arrow and
    // track rects are integer. arrowLess / arrowMore are empty when the
    // bar is too short to host arrow buttons.
    struct Metrics
    {
        bool   visible     = false;
        RECT   bar         = {};
        RECT   arrowLess   = {};
        RECT   arrowMore   = {};
        RECT   track       = {};
        float  thumbStart  = 0.0f;
        float  thumbLength = 0.0f;
    };

    // Configuration. arrowStep is the position delta for an arrow-button
    // click (one line); track clicks page by the SCROLLINFO page extent.
    void  Configure       (Orientation orientation, int thicknessPx, int minThumbPx, int arrowStepPx);
    void  SetTrack        (const RECT & trackPx)  { m_track = trackPx; }
    void  SetScrollInfo   (const SCROLLINFO & info);
    void  GetScrollInfo   (SCROLLINFO & info) const;
    void  SetScrollPos    (int pos);
    int   GetScrollPos    () const             { return m_pos; }
    int   GetMaxScrollPos () const;

    // Queries.
    bool     IsVisible  () const;
    bool     IsDragging () const               { return m_dragging; }
    Metrics  GetMetrics () const;
    bool     HitTest    (int xPx, int yPx) const;

    // Input (widget-relative px). OnMouseDown classifies the press
    // (arrow / track / thumb) and acts; OnMouseMove drives an in-progress
    // thumb drag; OnMouseUp ends it. Each returns true when consumed and
    // fires onScroll if the position changed.
    bool  OnMouseDown (int xPx, int yPx);
    bool  OnMouseMove (int xPx, int yPx);
    bool  OnMouseUp   ();

    //  For a host that runs the thumb drag itself: the puck's distance along
    //  the track while the drag lasts, or nothing once it ends. The puck is
    //  drawn there and stays wide, whatever position the host reports.
    void     SetDragOffset (std::optional<float> offsetPx) { m_dragging = offsetPx.has_value(); m_dragOffset = offsetPx.value_or (0.0f); }

    void     Paint (IDxuiPainter & painter, uint32_t foregroundArgb) const;

    //  A find's matches, each as how far along the content it is, from 0 to
    //  1, and whether it is the selected one. While there are marks, the bar
    //  is drawn wide, as under the pointer, with a line across it for each
    //  mark, so the matches can be seen across the whole content; with none,
    //  it goes back to its resting width.
    struct Mark
    {
        float  at        = 0.0f;
        bool   isCurrent = false;
    };

    void                       SetMarks   (std::vector<Mark> marks, uint32_t matchArgb, uint32_t currentArgb);
    void                       ClearMarks ()       { m_marks.clear(); }
    bool                       HasMarks   () const { return !m_marks.empty(); }
    const std::vector<Mark> &  GetMarks   () const { return m_marks; }

    //  Strips along the bar's near edge, each from one fraction of the content
    //  to another, as for a range of a list's rows. They don't widen the bar.
    using Strips = std::vector<std::pair<float, float>>;

    void            SetStrips (Strips strips, uint32_t argb) { m_strips = std::move (strips); m_stripArgb = argb; }
    const Strips  & GetStrips () const                       { return m_strips; }

    //  Widened at once, as Windows widens a scrollbar the pointer is over: the
    //  puck thickens and the arrows come back. The grab band is the same
    //  either way.
    void     SetExpanded (bool expanded)      { m_expanded = expanded; m_hoverAmount = expanded ? 1.0f : 0.0f; }

    //  SetHover starts the bar widening or narrowing and notes the arrow under
    //  the pointer. Tick applies the change over a few frames, and reports
    //  whether it is still under way.
    bool     SetHover    (bool over, POINT pt = { -1, -1 });
    bool     Tick        (int64_t nowMs);
    bool     IsExpanded  () const             { return m_expanded; }

    //  Draws the bar at its full width with its arrows, without the pointer
    //  near it, where nothing else indicates that the content scrolls.
    void     SetAlwaysWide (bool wide)        { m_alwaysWide = wide; }

    void     SetOnScroll (std::function<void (int sbCode, int pos)> cb)  { m_onScroll = std::move (cb); }

    //  Windows' menu for a scrollbar, for a right-click at a point on the bar:
    //  Scroll here, the two ends, a page and a line each way. Each row moves
    //  the bar and calls onScroll, as a click on the bar's own parts does.
    std::vector<DxuiPopupMenuItem>  BuildContextMenu (int xPx, int yPx);

    //  Opens that menu when the point is on the bar, at atPx in the window's
    //  client pixels. Returns whether the point was on the bar.
    bool     ShowContextMenu (HWND hwnd, int xPx, int yPx, POINT atPx);

    //  Opens a menu BuildContextMenu built over the window at atPx, and
    //  repaints the window when it closes. False for an empty menu.
    static bool  ShowMenu (HWND hwnd, POINT atPx, std::vector<DxuiPopupMenuItem> items);

private:
    int    GetContentExtent   () const;     // nMax - nMin
    int    GetMainTrackStart  () const;    // along the scroll axis
    int    GetMainTrackLength () const;
    int    GetArrowExtent     () const;       // 0 when the bar is too short
    float  GetThumbStart      () const;
    float  GetThumbLength     () const;
    RECT   GetMainRect        (int mainStart, int mainExtent) const;
    void   NotifyPos          (int sbCode, int newPos);
    int    GetPosAt           (int xPx, int yPx) const;
    void   PaintThumb         (IDxuiPainter & painter, float x, float y, float w, float h, uint32_t argb) const;
    void   PaintArrow         (IDxuiPainter & painter, const RECT & rect, bool less, uint32_t argb) const;
    void   PaintMarks         (IDxuiPainter & painter, const Metrics & m) const;
    void   PaintStrips        (IDxuiPainter & painter, const Metrics & m) const;

    Orientation                            m_orientation = Orientation::Vertical;
    int                                    m_thicknessPx = 0;
    int                                    m_minThumbPx  = 0;
    int                                    m_arrowStepPx = 1;
    RECT                                   m_track       = {};
    int                                    m_min         = 0;
    int                                    m_max         = 0;
    int                                    m_page        = 0;
    int                                    m_pos         = 0;
    bool                                   m_dragging    = false;
    bool                                   m_expanded    = false;
    bool                                   m_alwaysWide  = false;
    float                                  m_hoverAmount = 0.0f;
    int64_t                                m_lastTickMs  = 0;
    int                                    m_restThumbPx = 3;
    float                                  m_dragGrab    = 0.0f;
    float                                  m_dragOffset  = 0.0f;
    int                                    m_hoverArrow  = 0;
    std::vector<Mark>                      m_marks;
    uint32_t                               m_matchArgb   = 0;
    uint32_t                               m_currentArgb = 0;
    Strips                                 m_strips;
    uint32_t                               m_stripArgb   = 0;
    std::function<void (int sbCode, int pos)>  m_onScroll;
};
