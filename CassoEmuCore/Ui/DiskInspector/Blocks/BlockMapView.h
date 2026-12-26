#pragma once

#include "Pch.h"

#include "Devices/Disk/Inspector/Blocks/BlockInspectorModel.h"
#include "Ui/DiskInspector/Blocks/BlockMapFrames.h"
#include "Ui/DiskInspector/Blocks/BlockMapGrid.h"
#include "Ui/DiskInspector/DiskInspectorPalette.h"
#include "Ui/DiskInspector/InspectorViewModel.h"
#include "Ui/DiskInspector/ZoomStops.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView
//
//  Block mode's map of one volume, or of the whole image: a cell for each
//  block or run of blocks, colored by its role. The current block is
//  outlined, and the highlighted file's blocks are marked. While comparing
//  with the Differences overlay on, a block that differs has the difference
//  color and every other block in use is gray. Pointing at a cell reports
//  its blocks, role and files; a click on a cell steps to its first block. Refresh
//  copies what is drawn from the model, so Paint doesn't read the model
//  while a worker's thread uses it.
//
////////////////////////////////////////////////////////////////////////////////

class BlockMapView : public IDxuiControl
{
public:
    static constexpr float  kFontDip     = 11.0f;
    static constexpr float  kOutlineDip  = 2.0f;

    using SelectFn = std::function<void (uint32_t block)>;
    using HoverFn  = std::function<void (const std::wstring & text)>;

    //  Another model's cells and labels are read again, even at the same
    //  size and map generation as the last.
    void  SetModel    (BlockInspectorModel * model);

    //  A map being built, drawn with no model until SetModel. Hover, labels
    //  and clicks are off until the model is set.
    void  SetProgress (vector<SectorRole> roles, vector<int64_t> owners);
    void  SetOnSelect (SelectFn fn) { m_onSelect = std::move (fn); }
    void  SetOnHover  (HoverFn fn)  { m_onHover  = std::move (fn); }

    //  A double-click on a cell, with the cell's first block.
    void  SetOnOpen   (SelectFn fn) { m_onOpen   = std::move (fn); }

    //  Whether the current block's cell is outlined.
    void  SetOutlined (bool isOutlined) { m_isOutlined = isOutlined; }

    //  While frozen, Layout moves the map without reading the model again;
    //  a map laid out while frozen is fitted to its frame when it thaws.
    void  SetFrozen   (bool isFrozen);

    //  Whether the wheel, a drag and a double-click zoom and pan the map, as
    //  they do the platter. A map that doesn't zoom selects on a press.
    void  SetZoomable (bool isZoomable) { m_isZoomable = isZoomable; }

    //  Whether the map has the difference coloring while comparing.
    void  SetDiffsShown (bool isShown) { m_isDiffsShown = isShown; }

    //  The file system check's findings, each with its text and the image's
    //  blocks it is about, and whether the map boxes their cells in red.
    //  Pointing at a boxed cell adds each finding's text to the tooltip.
    struct Issue
    {
        std::wstring      text;
        vector<uint32_t>  blocks;
    };

    void  SetIssues       (vector<Issue> issues) { m_issues = std::move (issues); }
    void  SetIssuesShown  (bool isShown)         { m_isIssuesShown = isShown; }
    bool  HasIssues       () const               { return !m_issues.empty(); }
    bool  IsPulsing       () const               { return m_isIssuesShown && !m_issues.empty() && m_model != nullptr; }

    //  Marks the model's current highlight as an issue's, which the marquee
    //  draws in red and white dashes over a dark edge, as the platter draws
    //  a selected error, until the highlight changes.
    void  MarkIssueHighlight ();

    //  A flight to the view that fits every finding's blocks, or none when
    //  there are no findings; false when the map isn't laid out yet.
    bool  ZoomToIssues    (double nowMs);

    //  The image's blocks the map draws, count from first; a count of 0
    //  draws every block from first.
    void      SetRange      (uint32_t first, uint32_t count);
    uint32_t  GetRangeFirst () const { return m_rangeFirst; }
    uint32_t  GetRangeCount () const;

    //  While comparing, the kind of the difference that covers each of the
    //  image's blocks, as BlockCellColors::BuildKinds has them, and the
    //  other image's filename for the tooltip; empty kinds otherwise.
    void  SetDifferenceKinds (vector<int8_t> kinds) { m_kinds = std::move (kinds); }
    void  SetOtherName       (std::wstring name)    { m_otherName = std::move (name); }

    //  Whether each file's blocks have a different color, in place of the
    //  one color for all files' data.
    void  SetFilesColored (bool isColored) { m_isFilesColored = isColored; }

    //  The zoom, from 1 for the whole volume, in even steps up to a cell of
    //  kMostCellDip with one block in it. StepZoom steps about
    //  the map's center, StepZoomAt about a point, ZoomTo goes to a zoom
    //  about the center, and Fit returns to the whole volume.
    void                     StepZoom     (int steps);
    void                     StepZoomAt   (int steps, POINT anchorPx);
    void                     ZoomTo       (double zoom);
    void                     Fit          ();
    bool                     IsAtFit      () const { return m_zoom <= 1.0 && !m_isFlying; }
    bool                     IsAtMost     () const { return m_stops.empty() || m_zoom >= m_stops.back(); }
    double                   GetZoom      () const { return m_zoom; }
    double                   GetMostZoom  () const { return m_stops.empty() ? 1.0 : m_stops.back(); }
    const vector<double>   & GetZoomStops () const { return m_stops; }

    //  Reads each cell's role and highlight from the model again.
    void  Refresh ();

    //  A flight zooms the map out until both the view's center and the
    //  highlighted blocks are in view, then in to the highlighted blocks, as
    //  the disk inspector's platter flies to a sector. A flight ends zoomed
    //  out only for blocks narrower than the map. A zoom, a pan, Fit and
    //  StopFlight end the flight.
    void  StartFlight (double nowMs);
    bool  StepFlight  (double nowMs);

    //  A flight to the view that fits the image's blocks first to last.
    void  ZoomToBlocks (uint32_t first, uint32_t last, double nowMs);
    void  StopFlight   () { m_isFlying = false; }
    bool  IsFlying     () const { return m_isFlying; }

    //  Whether the highlight, as Refresh last read it, is more than one block.
    bool  HasSeveralHighlighted () const { return m_hasHighlight && (m_highlightBox.right - m_highlightBox.left) * (m_highlightBox.bottom - m_highlightBox.top) > 1; }

    //  What pointing at a cell reports.
    std::wstring  DescribeCell    (uint32_t cell) const;
    std::wstring  DescribeBlocks  (uint32_t cell) const;
    LPCWSTR       GetCellRoleName (uint32_t cell) const;

    //  The tooltip at a point, as the disk inspector's File map grid has it:
    //  the blocks, their role, and the files that use them, with the cell's
    //  color beside the role.
    bool  GetTooltip         (POINT pointPx, std::wstring & outText, RECT & outAnchorPx) const;
    bool  GetTooltipSwatches (POINT pointPx, vector<DxuiTooltipSwatch> & outSwatches) const;

    //  Whether the marquee around the highlighted blocks marches, and
    //  whether the current block shimmers.
    bool  HasMarquee () const;
    bool  HasShimmer () const;

    //  The marquee, and the current block's shimmer where the last Paint
    //  drew it.
    void  PaintSweep (IDxuiPainter & painter) const;

    void  Layout  (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void  Paint   (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool  OnMouse (const DxuiMouseEvent & ev) override;

    std::wstring        GetAccessibleName () const override { return L"Block map"; }
    DxuiAccessibleRole  GetAccessibleRole () const override { return DxuiAccessibleRole::Custom; }

protected:
    const DxuiDpiScaler & GetScaler () const { return m_scaler; }

private:
    static constexpr const wchar_t *  s_kpszFont = L"Segoe UI";

    static constexpr double    kZoomRatio    = 1.25;
    static constexpr double    kMinStepRatio = 1.05;
    static constexpr double    kFlightFill   = 0.75;   // the highlighted blocks' share of the view at a flight's end
    static constexpr float     kMostCellDip  = 48.0f;   // a cell at the last stop
    static constexpr uint32_t  kNoLabel      = UINT32_MAX;   // a block whose label hasn't been read
    static constexpr float     kLeastTextDip = 8.0f;   // the least text a run of blocks is labeled in
    static constexpr float     kLabelPadDip  = 4.0f;

    struct LabelSpot;

    //  The maps and grid the cells' roles and files were read for.
    struct CellsKey
    {
        uint32_t  generation = UINT32_MAX;
        uint32_t  blocks     = 0;
        uint32_t  cells      = 0;
        uint32_t  group      = 0;
        int       columns    = 0;
        uint32_t  first      = 0;   // the range's first block

        bool  operator== (const CellsKey &) const = default;
    };

    RECT             GetGridRect       () const;
    bool             IsDiffersShown    (int64_t cell) const;
    void             PaintCells        (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, const RECT & grid) const;
    void             PaintLabelGaps    (IDxuiPainter & painter, const DiskInspectorPalette & palette, float left, float top, int c0, int c1, int r0, int r1) const;
    void             PaintDiffMarks    (IDxuiPainter & painter, float left, float top, int c0, int c1, int r0, int r1) const;
    void             PaintIssues       (IDxuiPainter & painter, float left, float top) const;
    void             GetIssueLines     (int64_t cell, vector<std::wstring> & outLines) const;
    bool             IsCompareColored  () const;
    int64_t          FindMarkedCellAt  (int xPx, int yPx) const;
    bool             IsSameLabel       (uint32_t a, uint32_t b) const;
    void             PaintMarquee      (IDxuiPainter & painter, const DiskInspectorPalette & palette, const RECT & grid) const;
    static void      PaintCurrentBlock (IDxuiPainter & painter, const RECT & grid, float x, float y, float w, float h, const RECT & box, float outline, uint32_t argb);
    uint32_t         GetCellColor      (const DiskInspectorPalette & palette, uint32_t cell) const;
    void             PaintLabels       (IDxuiTextRenderer & text, const DiskInspectorPalette & palette, const RECT & grid, float left, float top) const;
    void             FindLabelSpots    (const RECT & grid, float left, float top, vector<LabelSpot> & outSpots) const;
    void             GetCellsInView    (const RECT & grid, int & outFirstColumn, int & outLastColumn, int & outFirstRow, int & outLastRow) const;
    void             ReadBlocks        ();
    void             ReadCells         ();
    void             ReadHighlights    (const uint8_t * table, uint32_t blocks);
    static uint32_t  GetFileColor      (int64_t key, bool isDark);
    void             ReadLabels        (const RECT & grid);
    std::wstring     GetBlockLabel     (uint32_t block) const;
    bool             IsFrameLabel      (uint32_t block, const std::wstring & label) const;
    void             ReadFrames        ();
    void             BuildStops        ();
    void             ZoomAbout         (double zoom, POINT anchorPx);
    void             ClampPan          ();
    void             Regrid            ();
    int64_t          FindCellAt        (POINT pointPx) const;
    bool             IsHighlightInView (const RECT & grid) const;

    //  Views as the platter's flight has them: a point d of the fit grid, in
    //  pixels, is at pan + zoom * d in the view.
    InspectorViewModel::View  GetView      () const { return { m_zoom, { -m_panX, -m_panY } }; }
    InspectorViewModel::View  GetBoxView   (double left, double top, double right, double bottom) const;
    InspectorViewModel::View  GetPointView (double x, double y, double zoom) const;

    using LabelIds = std::unordered_map<std::wstring, uint32_t>;

    //  Where the last Paint drew the current block's shimmer.
    struct ShimmerSpot
    {
        float     x         = 0.0f;
        float     y         = 0.0f;
        float     w         = 0.0f;
        float     h         = 0.0f;
        RECT      box       = {};
        float     outline   = 0.0f;   // the focus ring's width
        uint32_t  ringArgb  = 0;
        bool      isShown   = false;
    };

    BlockInspectorModel       * m_model            = nullptr;
    DxuiDpiScaler               m_scaler;
    BlockMapGrid                m_grid;
    vector<SectorRole>          m_roles;
    vector<int64_t>             m_owners;   // each cell's file, as GetOwnerKey has it, or -1
    vector<SectorRole>          m_progressRoles;
    vector<int64_t>             m_progressOwners;
    uint32_t                    m_progressUpdates  = 0;
    const SectorRole          * m_blockRoles       = nullptr;   // each block of the range's role and file, in the model or the progress
    const int64_t             * m_blockOwners      = nullptr;
    uint32_t                    m_blocksRead       = 0;
    CellsKey                    m_cellsKey;
    CellsKey                    m_highlightKey;                    // the cells m_highlighted was found for
    uint32_t                    m_highlightSerial  = UINT32_MAX;   // the model's highlight m_highlighted was found for
    uint32_t                    m_issueSerial      = UINT32_MAX;   // the model's highlight that is an issue's
    uint32_t                    m_rangeFirst       = 0;
    uint32_t                    m_rangeCount       = 0;
    uint32_t                    m_labelsFirst      = 0;
    const void                * m_labelsModel      = nullptr;   // the model the labels were read from
    vector<int8_t>              m_kinds;
    std::wstring                m_otherName;
    vector<int8_t>              m_cellKinds;
    bool                        m_isFilesColored   = false;
    vector<uint8_t>             m_highlighted;
    vector<uint32_t>            m_labels;   // each cell in view's file or structure, as an index into m_labelNames, where the cells are labeled
    uint32_t                    m_labeledFirst     = 0;   // the cells of m_labels set by the last ReadLabels
    uint32_t                    m_labeledEnd       = 0;
    vector<uint32_t>            m_blockLabels;   // each block's label once read, as an index into m_labelNames, for the map's generation
    vector<std::wstring>        m_labelNames;   // each label; the first is the empty label
    LabelIds                    m_labelIds;   // each label's index in m_labelNames
    uint32_t                    m_labelGeneration  = 0;
    bool                        m_hasHighlight     = false;
    RECT                        m_highlightBox     = {};   // the highlighted blocks' columns and rows, right and bottom past the last
    uint32_t                    m_firstHighlight   = 0;
    InspectorViewModel::View    m_flightFrom;
    InspectorViewModel::View    m_flightMid;
    InspectorViewModel::View    m_flightTo;
    double                      m_flightStartMs    = 0.0;
    bool                        m_isFlying         = false;
    bool                        m_isTwoLegs        = false;
    bool                        m_isDark           = true;   // the theme's surface the last time the map was drawn
    DiskInspectorPalette        m_palette          = DiskInspectorPalette::MakeFallback (true);   // the theme's colors the last time the map was drawn
    vector<uint8_t>             m_differs;
    SelectFn                    m_onSelect;
    SelectFn                    m_onOpen;
    HoverFn                     m_onHover;
    int64_t                     m_hoverCell        = -1;
    bool                        m_isOutlined       = true;
    mutable ShimmerSpot         m_shimmer;
    bool                        m_isFrozen         = false;
    bool                        m_isStale          = false;     // laid out while frozen, so the grid is for another frame
    uint32_t                    m_blockCount       = 0;
    uint32_t                    m_current          = 0;
    bool                        m_isZoomable       = false;
    bool                        m_isDiffsShown     = true;
    bool                        m_isIssuesShown    = true;
    vector<Issue>               m_issues;
    double                      m_zoom             = 1.0;
    double                      m_panX             = 0.0;   // where the view starts in the zoomed grid, in pixels
    double                      m_panY             = 0.0;
    vector<double>              m_stops;
    SIZE                        m_stopsSize        = {};   // the grid's size and block count the stops were built for
    uint32_t                    m_stopsCount       = 0;
    bool                        m_isPressed        = false;
    bool                        m_isPanning        = false;
    POINT                       m_pressAt          = {};
    POINT                       m_lastAt           = {};
    int64_t                     m_lastClickMs      = 0;
    BlockMapFrames              m_frames;   // the outlines around the volumes inside the range's volume
    POINT                       m_pointerPx        = { INT_MIN, INT_MIN };   // the pointer, or INT_MIN off the map
};
