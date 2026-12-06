#pragma once

#include "Pch.h"
#include "Render/IDxuiTextRenderer.h"

class DxuiHexView;
class IDxuiHexSource;
class IDxuiPainter;
class IDxuiTheme;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiHexRegions
//
//  The outlines around the source's regions: which region each value is in,
//  the lanes that open between rows where an outline's edge runs, each row's
//  top with those lanes, the label each region's top edge has, and the
//  outlines themselves.
//
////////////////////////////////////////////////////////////////////////////////

class DxuiHexRegions
{
public:
    explicit DxuiHexRegions (DxuiHexView & view);

    //  A region's top edge segment that has its label: the row whose top it
    //  runs along and its first and last value. The first row's segment when
    //  the label fits it, otherwise the second row's when that one does,
    //  otherwise the longer.
    struct LabelSegment
    {
        uint64_t  row   = 0;
        int       first = 0;
        int       last  = 0;
    };

    //  Edge lanes, the space each side of a label, and the length of edge
    //  drawn before a label that cannot be centered on its segment, in DIPs.
    static constexpr int    kEdgeLaneDip  = 6;
    static constexpr int    kLabelPadDip  = 4;
    static constexpr int    kCornerDip    = 4;
    static constexpr int    kLabelLeadDip = 6;

    //  The label's size against the values', and how far the outline's color
    //  is taken from the background toward the region's.
    static constexpr float  kLabelScale  = 0.8f;
    static constexpr float  kOutlineMix  = 0.6f;

    bool  IsShowing () const { return m_showRegions; }
    void  SetShow   (bool show);
    void  SetTight  (bool tight) { m_isTightEdges = tight; m_lanesTopRow = UINT64_MAX; m_isMaxTopFound = false; }
    bool  IsDrawn   () const;

    //  The space above a row that the outlines need, in the bounds' units:
    //  none, an edge's lane, or a lane a label fits in.
    int   GetLaneAbove (uint64_t row) const;

    //  Where a row's values begin, measured down from the bounds' top, and the
    //  row a point's height falls in, lanes counted with the row below them.
    int       GetRowTop (uint64_t row) const;
    uint64_t  GetRowAtY (int clientY) const;

    //  The segment the label of the region that starts at a row's value goes
    //  on. False when no region starts there.
    bool  TryGetLabelSegment (uint64_t row, int unit, LabelSegment & out) const;

    //  A label's left: centered on its segment, but at least lead past the
    //  segment's left, and past the row's left when the row's right moves it
    //  back. It can extend past the segment's right, never past the row's
    //  right while the row is wide enough for it.
    static float  PlaceLabel (float left, float right, float width, float lead, float rowLeft, float rowRight);

    //  The rows that fit with the lanes above each and the one below the last.
    int       GetRowCapWithLanes    () const;
    uint64_t  GetMaxTopRowWithLanes () const;

    //  Each row's top, found again; painting does this every frame, since the
    //  source's regions can change under the view.
    void  RefreshLanes () const;

    void  Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme);

    //  The full text of a label the last paint shortened or cut off, when a
    //  point is on it.
    bool  TryGetCutLabel (POINT pointDip, std::wstring & outText, RECT & outRect) const;

private:
    //  A unit is one value of the hex column; a region is read at each value's
    //  first byte. Rows past either end are in no region.
    int       GetUnitsPerRow        () const;
    uint16_t  GetUnitRegion         (int64_t row, int unit) const;
    uint16_t  ReadUnitRegion        (int64_t row, int unit) const;
    void      CacheRegions          (int64_t firstRow, int64_t lastRow) const;
    uint16_t  GetNearestKnownRegion (uint64_t offset) const;
    bool      IsRegionStart         (int64_t row, int unit) const;
    float     GetUnitLeft           (int unit) const;
    float     GetUnitRight          (int unit) const;
    float     GetEdgeY              (int64_t row) const;
    int       GetLabelLane          () const;
    int       GetLabelWidth         (uint16_t region) const;
    int       MeasureLabelWidth     (const std::wstring & label) const;
    void      FitLabel       (IDxuiTextRenderer & text, uint16_t region, const LabelSegment & segment, const DxuiFontHandle & font,
                              std::wstring & ioLabel, float & outLeft, float & outWidth);
    void      PaintRun       (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme,
                              int64_t firstRow, int firstUnit, int64_t lastRow, int lastUnit, uint16_t region);
    void      DrawOutline    (IDxuiPainter & painter, const std::vector<DxuiPointF> & points, uint32_t argb) const;

    DxuiHexView  & m_view;

    struct Run
    {
        int64_t   firstRow  = 0;
        int       firstUnit = 0;
        int64_t   lastRow   = 0;
        int       lastUnit  = 0;
        uint16_t  region    = 0;
    };

    std::vector<Run>  m_runs;   // the runs on screen, reused so a paint does not allocate

    struct CutLabel
    {
        RECT          rect = {};
        std::wstring  text;
    };

    std::vector<CutLabel>  m_cutLabels;   // the labels the last paint cut off

    bool  m_showRegions  = false;
    bool  m_isTightEdges = false;

    //  Each row's top, down from the bounds' top, from the top row on, as the
    //  last refresh of the lanes found them.
    mutable std::vector<int>  m_laneTops;
    mutable uint64_t          m_lanesTopRow = UINT64_MAX;
    mutable int               m_lanesUnits  = 0;
    mutable int               m_lanesCellH  = 0;
    mutable int               m_lanesHeight = 0;
    mutable int               m_lanesCap    = -1;   // the rows the lanes fit, -1 when not counted

    //  Each value's region on the rows from m_cacheFirstRow on, read once when
    //  the lanes are found and once per paint, as the outlines and lanes look
    //  up each value's region many times.
    //  What the last GetMaxTopRowWithLanes found, and what it found it for,
    //  as every scroll calls it and the answer moves only with these.
    struct MaxTopKey
    {
        uint64_t                    rows   = 0;
        int                         height = 0;
        int                         cellH  = 0;
        int                         units  = 0;
        const IDxuiHexSource      * source = nullptr;

        bool  operator== (const MaxTopKey &) const = default;
    };

    mutable bool       m_isMaxTopFound = false;
    mutable MaxTopKey  m_maxTopKey;
    mutable uint64_t   m_maxTop        = 0;

    mutable std::vector<uint16_t>  m_cachedRegions;
    mutable int64_t                m_cacheFirstRow = 0;
    mutable int64_t                m_cacheRows     = 0;
    mutable int                    m_cacheUnits    = 0;
};
