#include "Pch.h"

#include "Devices/Disk/Inspector/Blocks/BlockInspectorModel.h"
#include "Devices/Disk/Inspector/InspectorFormat.h"
#include "Ui/DiskInspector/Blocks/BlockCellColors.h"
#include "Ui/DiskInspector/Blocks/BlockMapView.h"
#include "Ui/DiskInspector/DiskInspectorPalette.h"
#include "Ui/DiskInspector/InspectorMarquee.h"
#include "Core/NumberFormat.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::Layout
//
////////////////////////////////////////////////////////////////////////////////

void BlockMapView::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    SetBounds (boundsPx);

    m_scaler  = scaler;
    m_isStale = m_isFrozen;

    if (!m_isFrozen)
    {
        Refresh();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::SetFrozen
//
////////////////////////////////////////////////////////////////////////////////

void BlockMapView::SetFrozen (bool isFrozen)
{
    m_isFrozen = isFrozen;

    if (!m_isFrozen && m_isStale)
    {
        m_isStale = false;
        Refresh();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::GetGridRect
//
////////////////////////////////////////////////////////////////////////////////

RECT BlockMapView::GetGridRect() const
{
    return GetBounds();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::Refresh
//
//  The grid is the volume fitted to the view, its blocks drawn the zoom
//  times larger, so a zoomed grid has the same rows with larger cells, down
//  to one block a cell.
//
////////////////////////////////////////////////////////////////////////////////

void BlockMapView::Refresh()
{
    bool             isOpen      = m_model != nullptr && m_model->IsOpen();
    uint32_t         count       = isOpen ? GetRangeCount() : (uint32_t) m_progressRoles.size();
    uint32_t         block       = 0;
    uint32_t         cell        = 0;
    RECT             grid        = {};
    BlockMapGrid     fit;
    CellsKey         key;
    bool             isHighlight = false;
    bool             isDiffs     = false;
    const uint8_t  * table       = nullptr;



    m_blockCount = count;
    m_current    = isOpen && m_model->GetBlock() >= m_rangeFirst && m_model->GetBlock() - m_rangeFirst < count ? m_model->GetBlock() - m_rangeFirst : UINT32_MAX;
    grid         = GetGridRect();

    BuildStops();

    fit    = BlockMapGrid (count, (int) (grid.right - grid.left), (int) (grid.bottom - grid.top));
    m_grid = m_zoom <= 1.0 ? fit : BlockMapGrid (count, fit.GetBlockColumns(), fit.GetBlockPx() * m_zoom);

    ClampPan();

    ReadBlocks();
    ReadFrames();

    key = { isOpen ? m_model->GetMapGeneration() : UINT32_MAX - m_progressUpdates, count, m_grid.GetCellCount(), m_grid.GetGroup(), m_grid.GetColumns(), m_rangeFirst };

    //  A large volume has millions of blocks, so the cells' roles and files
    //  are read again only for new maps or a new grid, not on every refresh.
    if (key != m_cellsKey || m_roles.size() != m_grid.GetCellCount())
    {
        m_cellsKey = key;
        m_roles.assign (m_grid.GetCellCount(), SectorRole::Free);
        m_owners.assign (m_grid.GetCellCount(), -1);

        ReadCells();
    }

    isHighlight    = isOpen && m_model->HasHighlight();
    isDiffs        = isOpen && m_isDiffsShown && m_model->IsComparing();

    //  A volume has millions of blocks, so they are read again only when the
    //  highlight or the grid changes. Differences are always read again.
    if (!isDiffs && key == m_highlightKey && isOpen && m_model->GetHighlightSerial() == m_highlightSerial && m_highlighted.size() == m_grid.GetCellCount())
    {
        std::fill (m_differs.begin(), m_differs.end(), false);
        std::fill (m_cellKinds.begin(), m_cellKinds.end(), BlockCellColors::kNoKind);
        ReadLabels (grid);
        return;
    }

    m_highlightKey    = key;
    m_highlightSerial = isOpen ? m_model->GetHighlightSerial() : UINT32_MAX;

    m_highlighted.assign (m_grid.GetCellCount(), false);
    m_differs.assign   (m_grid.GetCellCount(), false);
    m_cellKinds.assign (m_grid.GetCellCount(), BlockCellColors::kNoKind);
    m_hasHighlight = false;
    m_highlightBox = {};

    table = isHighlight && !isDiffs ? m_model->GetHighlightTable() : nullptr;

    if (table != nullptr)
    {
        ReadHighlights (table + m_rangeFirst, std::min (count, m_model->GetBlockCount() - m_rangeFirst));
        ReadLabels (grid);
        return;
    }

    for (block = 0; (isHighlight || isDiffs) && block < count && m_grid.GetCellCount() != 0; block++)
    {
        cell = m_grid.GetCellOf (block);

        if (isHighlight && m_model->IsHighlighted (m_rangeFirst + block))
        {
            LONG  column = (LONG) (block % (uint32_t) m_grid.GetBlockColumns());
            LONG  row    = (LONG) (block / (uint32_t) m_grid.GetBlockColumns());

            m_highlightBox = m_hasHighlight ? RECT { std::min (m_highlightBox.left, column), std::min (m_highlightBox.top, row),
                                                     std::max (m_highlightBox.right, column + 1), std::max (m_highlightBox.bottom, row + 1) }
                                            : RECT { column, row, column + 1, row + 1 };
            m_firstHighlight    = m_hasHighlight ? m_firstHighlight : block;

            m_highlighted[cell] = true;
            m_hasHighlight      = true;
        }

        if (isDiffs && m_rangeFirst + block < m_kinds.size() && m_kinds[m_rangeFirst + block] != BlockCellColors::kNoKind)
        {
            m_differs[cell]   = true;
            m_cellKinds[cell] = m_cellKinds[cell] == BlockCellColors::kNoKind ? m_kinds[m_rangeFirst + block] : m_cellKinds[cell];
        }
    }

    ReadLabels (grid);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::SetModel
//
////////////////////////////////////////////////////////////////////////////////

void BlockMapView::SetModel (BlockInspectorModel * model)
{
    if (model != m_model)
    {
        m_cellsKey = CellsKey();
        m_blockLabels.clear();
        m_labelGeneration = (model != nullptr) ? model->GetMapGeneration() : 0;
    }

    m_model = model;
    m_progressRoles.clear();
    m_progressOwners.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::SetProgress
//
////////////////////////////////////////////////////////////////////////////////

void BlockMapView::SetProgress (vector<SectorRole> roles, vector<int64_t> owners)
{
    m_model          = nullptr;
    m_progressRoles  = std::move (roles);
    m_progressOwners = std::move (owners);

    m_progressUpdates++;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::ReadBlocks
//
//  Each block's role and file, read from the model once for each generation
//  of its maps, since a zoom or a new highlight changes neither.
//
////////////////////////////////////////////////////////////////////////////////

void BlockMapView::ReadBlocks()
{
    const vector<SectorRole>  * roles  = &m_progressRoles;
    const vector<int64_t>     * owners = &m_progressOwners;



    if (m_model != nullptr && m_model->IsOpen())
    {
        m_model->ReadBlockRoles();

        roles  = &m_model->GetBlockRoles();
        owners = &m_model->GetBlockOwners();
    }

    if (roles->size() <= m_rangeFirst || owners->size() <= m_rangeFirst)
    {
        m_blockRoles  = nullptr;
        m_blockOwners = nullptr;
        m_blocksRead  = 0;
        return;
    }

    m_blockRoles  = roles->data() + m_rangeFirst;
    m_blockOwners = owners->data() + m_rangeFirst;
    m_blocksRead  = (uint32_t) std::min ({ (size_t) m_blockCount, roles->size() - m_rangeFirst, owners->size() - m_rangeFirst });
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::ReadCells
//
//  Each cell's most notable role and a file in it. The blocks are read in
//  order, a row of the grid at a time, so the cell is found without
//  dividing for every block.
//
////////////////////////////////////////////////////////////////////////////////

void BlockMapView::ReadCells()
{
    uint32_t  blockColumns = (uint32_t) m_grid.GetBlockColumns();
    uint32_t  group        = m_grid.GetGroup();
    uint32_t  columns      = (uint32_t) m_grid.GetColumns();
    uint32_t  block        = 0;
    uint32_t  row          = 0;



    if (m_grid.GetCellCount() == 0 || blockColumns == 0 || group == 0 || columns == 0)
    {
        return;
    }

    for (row = 0; block < m_blocksRead; row++)
    {
        SectorRole  * roles  = &m_roles[(row / group) * columns];
        int64_t     * owners = &m_owners[(row / group) * columns];
        uint32_t      end    = std::min (block + blockColumns, m_blocksRead);
        uint32_t      column = 0;

        for (; block < end; block++, column++)
        {
            uint32_t  cell = column / group;

            roles[cell] = BlockMap::PickRole (roles[cell], m_blockRoles[block]);

            if (m_blockOwners[block] >= 0)
            {
                owners[cell] = m_blockOwners[block];
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::ReadHighlights
//
//  The highlighted cells and the box around them, from the model's table
//  of highlighted blocks. The blocks are read in order, a row of the grid
//  at a time, as ReadCells reads them.
//
////////////////////////////////////////////////////////////////////////////////

void BlockMapView::ReadHighlights (const uint8_t * table, uint32_t blocks)
{
    uint32_t  blockColumns = (uint32_t) m_grid.GetBlockColumns();
    uint32_t  group        = m_grid.GetGroup();
    uint32_t  columns      = (uint32_t) m_grid.GetColumns();
    uint32_t  block        = 0;
    uint32_t  row          = 0;
    uint32_t  column       = 0;
    uint32_t  end          = 0;
    uint8_t * cells        = nullptr;



    if (m_grid.GetCellCount() == 0 || blockColumns == 0 || group == 0 || columns == 0)
    {
        return;
    }

    for (row = 0; block < blocks; row++)
    {
        cells = &m_highlighted[(row / group) * columns];
        end   = std::min (block + blockColumns, blocks);

        for (column = 0; block < end; block++, column++)
        {
            if (table[block] == 0)
            {
                continue;
            }

            cells[column / group] = 1;

            m_highlightBox = m_hasHighlight ? RECT { std::min (m_highlightBox.left, (LONG) column), m_highlightBox.top,
                                                     std::max (m_highlightBox.right, (LONG) column + 1), (LONG) row + 1 }
                                            : RECT { (LONG) column, (LONG) row, (LONG) column + 1, (LONG) row + 1 };
            m_firstHighlight = m_hasHighlight ? m_firstHighlight : block;
            m_hasHighlight   = true;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::GetFileColor
//
//  A file's color with Files on: a hue stepped by the golden angle from the
//  last file's, so files side by side differ, at a lightness that reads on
//  the theme's surface.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t BlockMapView::GetFileColor (int64_t key, bool isDark)
{
    constexpr double  kGoldenTurn = 0.61803398875;



    double  hue        = std::fmod ((double) ((key & 0xFFFFFFFF) + (key >> 32) * 7919) * kGoldenTurn, 1.0) * 6.0;
    double  saturation = 0.55;
    double  value      = isDark ? 0.80 : 0.70;
    double  chroma     = value * saturation;
    double  x          = chroma * (1.0 - std::fabs (std::fmod (hue, 2.0) - 1.0));
    double  m          = value - chroma;
    double  r          = 0.0;
    double  g          = 0.0;
    double  b          = 0.0;



    switch ((int) hue)
    {
        case 0:  r = chroma; g = x;      break;
        case 1:  r = x;      g = chroma; break;
        case 2:  g = chroma; b = x;      break;
        case 3:  g = x;      b = chroma; break;
        case 4:  r = x;      b = chroma; break;
        default: r = chroma; b = x;      break;
    }

    return 0xFF000000u | ((uint32_t) std::lround ((r + m) * 255) << 16) | ((uint32_t) std::lround ((g + m) * 255) << 8) | (uint32_t) std::lround ((b + m) * 255);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::GetCellsInView
//
//  The columns and rows of cells that are at least partly in view, so a
//  pass over the cells skips the many a zoom puts out of view.
//
////////////////////////////////////////////////////////////////////////////////

void BlockMapView::GetCellsInView (const RECT & grid, int & outFirstColumn, int & outLastColumn, int & outFirstRow, int & outLastRow) const
{
    double  pitch = std::max (0.001, m_grid.GetPitch());



    outFirstColumn = std::max (0, (int) (m_panX / pitch) - 1);
    outFirstRow    = std::max (0, (int) (m_panY / pitch) - 1);
    outLastColumn  = std::min (m_grid.GetColumns() - 1, (int) ((m_panX + (grid.right - grid.left)) / pitch) + 1);
    outLastRow     = std::min (m_grid.GetRows() - 1, (int) ((m_panY + (grid.bottom - grid.top)) / pitch) + 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::Regrid
//
//  The grid at the zoom as it is now. While each cell is the same blocks as
//  before, only the cells' places change: the roles and the highlight
//  already read are reused, and a zoom or a frame of a flight reads only
//  the labels in view. Otherwise, the cells are read again.
//
////////////////////////////////////////////////////////////////////////////////

void BlockMapView::Regrid()
{
    RECT          grid = GetGridRect();
    BlockMapGrid  fit  = BlockMapGrid (m_blockCount, (int) (grid.right - grid.left), (int) (grid.bottom - grid.top));
    BlockMapGrid  next = m_zoom <= 1.0 ? fit : BlockMapGrid (m_blockCount, fit.GetBlockColumns(), fit.GetBlockPx() * m_zoom);



    if (next.GetCellCount() != m_grid.GetCellCount() || next.GetGroup() != m_grid.GetGroup() || next.GetColumns() != m_grid.GetColumns()
        || m_roles.size() != next.GetCellCount())
    {
        Refresh();
        return;
    }

    m_grid = next;
    ClampPan();
    ReadLabels (grid);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::BuildStops
//
//  Even steps from the whole volume up to the zoom at which a cell of one
//  block is kMostCellDip across.
//
////////////////////////////////////////////////////////////////////////////////

void BlockMapView::BuildStops()
{
    RECT          grid = GetGridRect();
    int           w    = (int) (grid.right - grid.left);
    int           h    = (int) (grid.bottom - grid.top);
    double        most = 1.0;
    BlockMapGrid  fit;



    if (!m_stops.empty() && w == m_stopsSize.cx && h == m_stopsSize.cy && m_blockCount == m_stopsCount)
    {
        return;
    }

    m_stopsSize  = { w, h };
    m_stopsCount = m_blockCount;
    m_stops.clear();

    if (!m_isZoomable || w <= 0 || h <= 0 || m_blockCount == 0)
    {
        m_stops.push_back (1.0);
        return;
    }

    fit     = BlockMapGrid (m_blockCount, w, h);
    most    = fit.GetBlockPx() <= 0.0 ? 1.0 : std::max (1.0, (m_scaler.ToPxf (kMostCellDip) + BlockMapGrid::kGapPx) / fit.GetBlockPx());
    m_stops = ZoomStops::Build (1.0, kZoomRatio, { most }, kMinStepRatio);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::ClampPan
//
//  The view stays over the grid's cells.
//
////////////////////////////////////////////////////////////////////////////////

void BlockMapView::ClampPan()
{
    RECT    grid     = GetGridRect();
    double  pitch    = m_grid.GetPitch();
    double  contentW = m_grid.GetColumns() * pitch;
    double  contentH = m_grid.GetRows() * pitch;



    m_panX = std::clamp (m_panX, 0.0, std::max (0.0, contentW - (grid.right - grid.left)));
    m_panY = std::clamp (m_panY, 0.0, std::max (0.0, contentH - (grid.bottom - grid.top)));
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::ZoomAbout
//
//  The point of the volume under `anchorPx` stays under it.
//
////////////////////////////////////////////////////////////////////////////////

void BlockMapView::ZoomAbout (double zoom, POINT anchorPx)
{
    RECT    grid  = GetGridRect();
    double  ax    = (double) (anchorPx.x - grid.left);
    double  ay    = (double) (anchorPx.y - grid.top);
    double  ratio = 0.0;



    zoom       = m_stops.empty() ? 1.0 : std::clamp (zoom, 1.0, m_stops.back());
    m_isFlying = false;

    if (zoom == m_zoom)
    {
        return;
    }

    ratio  = zoom / m_zoom;
    m_panX = (ax + m_panX) * ratio - ax;
    m_panY = (ay + m_panY) * ratio - ay;
    m_zoom = zoom;

    Regrid();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::GetBoxView
//
//  The view that centers a box of the fit grid, in pixels, at the zoom that
//  makes it kFlightFill of the view across or down, whichever is less.
//  The pan is clamped to the grid's cells.
//
////////////////////////////////////////////////////////////////////////////////

InspectorViewModel::View BlockMapView::GetBoxView (double left, double top, double right, double bottom) const
{
    RECT                      grid  = GetGridRect();
    double                    w     = (double) (grid.right - grid.left);
    double                    h     = (double) (grid.bottom - grid.top);
    double                    most  = m_stops.empty() ? 1.0 : m_stops.back();
    InspectorViewModel::View  view;



    view.zoom = std::clamp (std::min (w * kFlightFill / std::max (1.0, right - left), h * kFlightFill / std::max (1.0, bottom - top)), 1.0, most);

    return GetPointView ((left + right) / 2, (top + bottom) / 2, view.zoom);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::GetPointView
//
//  The view at a zoom that centers a point of the fit grid, in pixels. The
//  pan is clamped to the grid's cells.
//
////////////////////////////////////////////////////////////////////////////////

InspectorViewModel::View BlockMapView::GetPointView (double x, double y, double zoom) const
{
    RECT                      grid  = GetGridRect();
    double                    w     = (double) (grid.right - grid.left);
    double                    h     = (double) (grid.bottom - grid.top);
    BlockMapGrid              fit   = BlockMapGrid (m_blockCount, (int) w, (int) h);
    double                    gridW = fit.GetBlockColumns() * fit.GetBlockPx();
    double                    gridH = std::ceil ((double) m_blockCount / fit.GetBlockColumns()) * fit.GetBlockPx();
    InspectorViewModel::View  view;



    view.zoom  = zoom;
    view.pan.x = -std::clamp (zoom * x - w / 2, 0.0, std::max (0.0, zoom * gridW - w));
    view.pan.y = -std::clamp (zoom * y - h / 2, 0.0, std::max (0.0, zoom * gridH - h));

    return view;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::IsHighlightInView
//
//  Whether any highlighted cell is at least partly in view.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockMapView::IsHighlightInView (const RECT & grid) const
{
    double    pitch = std::max (0.001, m_grid.GetPitch());
    int       c0    = std::max (0, (int) (m_panX / pitch));
    int       r0    = std::max (0, (int) (m_panY / pitch));
    int       c1    = std::min (m_grid.GetColumns() - 1, (int) ((m_panX + (grid.right - grid.left)) / pitch));
    int       r1    = std::min (m_grid.GetRows() - 1, (int) ((m_panY + (grid.bottom - grid.top)) / pitch));
    uint32_t  cell  = 0;



    for (int r = r0; r <= r1; r++)
    {
        for (int c = c0; c <= c1; c++)
        {
            cell = (uint32_t) (r * m_grid.GetColumns() + c);

            if (cell < m_highlighted.size() && m_highlighted[cell])
            {
                return true;
            }
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::StartFlight
//
//  From the view as it is, out only as far as the view with both its center
//  and the highlighted blocks in it, then in to the view centered on the
//  highlighted blocks. Blocks nearby enough that the middle view is no wider
//  than the view at either end are flown to directly.
//
////////////////////////////////////////////////////////////////////////////////

void BlockMapView::StartFlight (double nowMs)
{
    RECT          grid   = GetGridRect();
    BlockMapGrid  fit;
    double        s      = 0.0;
    double        cx     = 0.0;
    double        cy     = 0.0;
    double        left   = 0.0;
    double        top    = 0.0;
    double        right  = 0.0;
    double        bottom = 0.0;



    if (!m_isZoomable || !m_hasHighlight || grid.right <= grid.left || grid.bottom <= grid.top)
    {
        return;
    }

    fit    = BlockMapGrid (m_blockCount, (int) (grid.right - grid.left), (int) (grid.bottom - grid.top));
    s      = fit.GetBlockPx();
    cx     = (m_panX + (grid.right - grid.left) / 2.0) / m_zoom;
    cy     = (m_panY + (grid.bottom - grid.top) / 2.0) / m_zoom;
    left   = m_highlightBox.left * s;
    top    = m_highlightBox.top * s;
    right  = m_highlightBox.right * s;
    bottom = m_highlightBox.bottom * s;

    m_flightFrom    = GetView();
    m_flightTo      = GetBoxView (left, top, right, bottom);
    m_flightMid     = GetBoxView (std::min (cx, left), std::min (cy, top), std::max (cx, right), std::max (cy, bottom));
    m_isTwoLegs     = m_flightMid.zoom < std::min (m_flightFrom.zoom, m_flightTo.zoom) - 1e-9;

    //  A flight zooms out to fit the highlighted blocks only when they are
    //  narrower than the map. Blocks across the whole width, such as a large
    //  file's, are left at the zoom as it is: the view doesn't move while
    //  any of them is in view, and otherwise centers the first of them.
    if (m_flightTo.zoom < m_zoom && m_highlightBox.left == 0 && m_highlightBox.right >= fit.GetBlockColumns())
    {
        if (IsHighlightInView (grid))
        {
            return;
        }

        m_flightTo  = GetPointView ((m_firstHighlight % (uint32_t) fit.GetBlockColumns() + 0.5) * s,
                                    (m_firstHighlight / (uint32_t) fit.GetBlockColumns() + 0.5) * s,
                                    m_zoom);
        m_isTwoLegs = false;
    }

    m_flightStartMs = nowMs;
    m_isFlying      = true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::ZoomToBlocks
//
//  A flight straight to the view that fits a run of the image's blocks, as
//  for an extent clicked on the file strip.
//
////////////////////////////////////////////////////////////////////////////////

void BlockMapView::ZoomToBlocks (uint32_t first, uint32_t last, double nowMs)
{
    RECT          grid = GetGridRect();
    BlockMapGrid  fit;
    RECT          box  = {};
    double        s    = 0.0;



    if (!m_isZoomable || m_blockCount == 0 || first < m_rangeFirst || last < first || grid.right <= grid.left || grid.bottom <= grid.top)
    {
        return;
    }

    fit = BlockMapGrid (m_blockCount, (int) (grid.right - grid.left), (int) (grid.bottom - grid.top));
    box = fit.GetBlocksBox (std::min (first - m_rangeFirst, m_blockCount - 1), std::min (last - m_rangeFirst, m_blockCount - 1));
    s   = fit.GetBlockPx();

    m_flightFrom    = GetView();
    m_flightTo      = GetBoxView (box.left * s, box.top * s, box.right * s, box.bottom * s);
    m_flightMid     = m_flightTo;
    m_isTwoLegs     = false;
    m_flightStartMs = nowMs;
    m_isFlying      = true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::MarkIssueHighlight
//
////////////////////////////////////////////////////////////////////////////////

void BlockMapView::MarkIssueHighlight()
{
    m_issueSerial = (m_model != nullptr && m_model->HasHighlight()) ? m_model->GetHighlightSerial() : UINT32_MAX;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::ZoomToIssues
//
//  Findings spread over the volume zoom little or not at all.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockMapView::ZoomToIssues (double nowMs)
{
    RECT      grid  = GetGridRect();
    uint32_t  first = UINT32_MAX;
    uint32_t  last  = 0;



    if (m_blockCount == 0 || grid.right <= grid.left || grid.bottom <= grid.top)
    {
        return false;
    }

    for (const Issue & issue : m_issues)
    {
        for (uint32_t block : issue.blocks)
        {
            first = std::min (first, block);
            last  = std::max (last, block);
        }
    }

    if (first <= last)
    {
        ZoomToBlocks (first, last, nowMs);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::PaintIssues
//
//  A pulsing red box over a dark edge around each finding's cells, along
//  the line the marquee follows, under the marquee, as the platter boxes
//  its issues: one box for a run of cells, not one for each cell.
//
////////////////////////////////////////////////////////////////////////////////

void BlockMapView::PaintIssues (IDxuiPainter & painter, float left, float top) const
{
    uint32_t      red     = InspectorMarquee::GetPulse (m_palette.GetStateColor (SectorState::BadData), InspectorMarquee::GetClockMs());
    int           columns = m_grid.GetColumns();
    int           rows    = m_grid.GetRows();
    double        pitch   = m_grid.GetPitch();
    vector<bool>  marked;
    int           c0      = 0;
    int           c1      = 0;
    int           r0      = 0;
    int           r1      = 0;



    if (m_grid.GetCellCount() == 0 || columns <= 0)
    {
        return;
    }

    GetCellsInView (GetGridRect(), c0, c1, r0, r1);

    auto  isMarked = [&] (int row, int column)
    {
        int64_t  cell = (int64_t) row * columns + column;

        return row >= 0 && row < rows && column >= 0 && column < columns && cell < (int64_t) marked.size() && marked[(size_t) cell];
    };

    for (const Issue & issue : m_issues)
    {
        marked.assign ((size_t) m_grid.GetCellCount(), false);

        for (uint32_t block : issue.blocks)
        {
            if (block >= m_rangeFirst && block - m_rangeFirst < m_blockCount)
            {
                marked[m_grid.GetCellOf (block - m_rangeFirst)] = true;
            }
        }

        //  The dark edge all the way around first, then the red over it.
        for (int pass = 0; pass < 2; pass++)
        {
            float     w   = (pass == 0) ? 4.0f : 2.0f;
            uint32_t  ink = (pass == 0) ? 0xFF000000u : red;

            for (int r = r0; r <= r1; r++)
            {
                for (int c = c0; c <= c1; c++)
                {
                    float  x0 = left + (float) std::floor (c * pitch);
                    float  y0 = top + (float) std::floor (r * pitch);
                    float  x1 = left + (float) std::floor ((c + 1) * pitch);
                    float  y1 = top + (float) std::floor ((r + 1) * pitch);

                    if (!isMarked (r, c))
                    {
                        continue;
                    }

                    if (!isMarked (r - 1, c))
                    {
                        painter.DrawLine (x0, y0, x1, y0, w, ink);
                    }

                    if (!isMarked (r, c + 1))
                    {
                        painter.DrawLine (x1, y0, x1, y1, w, ink);
                    }

                    if (!isMarked (r + 1, c))
                    {
                        painter.DrawLine (x0, y1, x1, y1, w, ink);
                    }

                    if (!isMarked (r, c - 1))
                    {
                        painter.DrawLine (x0, y0, x0, y1, w, ink);
                    }
                }
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::GetIssueLines
//
//  "Issue: " and the text of each finding with a block in the cell.
//
////////////////////////////////////////////////////////////////////////////////

void BlockMapView::GetIssueLines (int64_t cell, vector<std::wstring> & outLines) const
{
    uint32_t  first = 0;
    uint32_t  last  = 0;



    outLines.clear();

    if (!m_isIssuesShown || cell < 0 || (uint64_t) cell >= m_grid.GetCellCount())
    {
        return;
    }

    first = m_rangeFirst + m_grid.GetFirstBlock ((uint32_t) cell);
    last  = m_rangeFirst + m_grid.GetLastBlock ((uint32_t) cell);

    for (const Issue & issue : m_issues)
    {
        if (std::any_of (issue.blocks.begin(), issue.blocks.end(), [&] (uint32_t b) { return b >= first && b <= last; }))
        {
            outLines.push_back (L"Issue: " + issue.text);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::StepFlight
//
//  The view for the moment, eased as the platter's flight is, the two legs
//  splitting it in the proportion of their changes in zoom by scale.
//  Returns whether the flight goes on.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockMapView::StepFlight (double nowMs)
{
    double                    out      = m_isTwoLegs ? std::log (m_flightFrom.zoom / m_flightMid.zoom) : 0.0;
    double                    in       = m_isTwoLegs ? std::log (m_flightTo.zoom / m_flightMid.zoom) : 0.0;
    double                    share    = (out + in > 0) ? out / (out + in) : 0.0;
    double                    duration = m_isTwoLegs ? 2 * InspectorViewModel::kFlightLegMs : InspectorViewModel::kFlightLegMs;
    double                    t        = std::clamp ((nowMs - m_flightStartMs) / duration, 0.0, 1.0);
    double                    e        = InspectorViewModel::Ease (t);
    InspectorViewModel::View  view;



    if (!m_isFlying)
    {
        return false;
    }

    if (out + in <= 0)
    {
        view = InspectorViewModel::GetBetweenView (m_flightFrom, m_flightTo, e);
    }
    else if (e < share)
    {
        view = InspectorViewModel::GetBetweenView (m_flightFrom, m_flightMid, e / share);
    }
    else
    {
        view = InspectorViewModel::GetBetweenView (m_flightMid, m_flightTo, (e - share) / (1.0 - share));
    }

    m_zoom     = view.zoom;
    m_panX     = -view.pan.x;
    m_panY     = -view.pan.y;
    m_isFlying = t < 1.0;

    Regrid();

    return m_isFlying;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::StepZoom
//
////////////////////////////////////////////////////////////////////////////////

void BlockMapView::StepZoom (int steps)
{
    RECT  grid = GetGridRect();



    StepZoomAt (steps, POINT { (grid.left + grid.right) / 2, (grid.top + grid.bottom) / 2 });
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::ZoomTo
//
////////////////////////////////////////////////////////////////////////////////

void BlockMapView::ZoomTo (double zoom)
{
    RECT  grid = GetGridRect();



    if (m_stops.empty())
    {
        return;
    }

    ZoomAbout (std::clamp (zoom, 1.0, m_stops.back()), POINT { (grid.left + grid.right) / 2, (grid.top + grid.bottom) / 2 });
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::StepZoomAt
//
////////////////////////////////////////////////////////////////////////////////

void BlockMapView::StepZoomAt (int steps, POINT anchorPx)
{
    if (m_stops.empty())
    {
        return;
    }

    ZoomAbout (ZoomStops::Step (m_stops, m_zoom, steps), anchorPx);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::Fit
//
////////////////////////////////////////////////////////////////////////////////

void BlockMapView::Fit()
{
    m_zoom     = 1.0;
    m_panX     = 0.0;
    m_panY     = 0.0;
    m_isFlying = false;

    Regrid();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::FindCellAt
//
////////////////////////////////////////////////////////////////////////////////

int64_t BlockMapView::FindCellAt (POINT pointPx) const
{
    RECT  grid = GetGridRect();



    if (PtInRect (&grid, pointPx) == FALSE)
    {
        return -1;
    }

    return FindMarkedCellAt ((int) (pointPx.x - grid.left + m_panX), (int) (pointPx.y - grid.top + m_panY));
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::DescribeBlocks
//
//  "Block 24" for a cell of one block, or "16 blocks, 1,024 to 1,795" for
//  a square of them.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockMapView::DescribeBlocks (uint32_t cell) const
{
    uint32_t  count = m_grid.CountBlocks (cell);



    if (count <= 1)
    {
        return L"Block " + NumberFormat::FormatInteger (m_rangeFirst + m_grid.GetFirstBlock (cell));
    }

    return NumberFormat::FormatInteger (count) + L" blocks, " + NumberFormat::FormatInteger (m_rangeFirst + m_grid.GetFirstBlock (cell)) + L" to " + NumberFormat::FormatInteger (m_rangeFirst + m_grid.GetLastBlock (cell));
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::GetCellRoleName
//
//  A cell of several blocks has their most notable role's name.
//
////////////////////////////////////////////////////////////////////////////////

LPCWSTR BlockMapView::GetCellRoleName (uint32_t cell) const
{
    uint32_t  first = m_rangeFirst + m_grid.GetFirstBlock (cell);
    uint32_t  last  = m_rangeFirst + m_grid.GetLastBlock (cell);
    LPCWSTR   label = first == last ? m_model->GetMapLabel (first) : nullptr;



    if (label != nullptr)
    {
        return label;
    }

    return m_model->HasNoFileSystem() ? BlockMap::GetContentsName (m_roles[cell]) : BlockMap::GetRoleName (m_roles[cell]);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::DescribeCell
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockMapView::DescribeCell (uint32_t cell) const
{
    uint32_t      first  = m_rangeFirst + m_grid.GetFirstBlock (cell);
    std::wstring  text;
    std::wstring  owners;



    if (m_model == nullptr || cell >= m_roles.size())
    {
        return text;
    }

    text   = DescribeBlocks (cell) + L": ";
    text  += GetCellRoleName (cell);
    owners = m_model->GetOwners (first);

    if (!owners.empty())
    {
        std::replace (owners.begin(), owners.end(), L'\n', L',');
        text += L". " + owners;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::OnMouse
//
//  A zoomable map zooms on the wheel about the pointer, pans on a drag,
//  fits on a double-click, and selects on a click. Any other map selects on
//  a press.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockMapView::OnMouse (const DxuiMouseEvent & ev)
{
    RECT     bounds   = GetBounds();
    RECT     grid     = GetGridRect();
    POINT    p        = ev.positionDip;
    int64_t  cell     = FindCellAt (p);
    bool     isInside = PtInRect (&bounds, p) != FALSE;
    int64_t  now      = (int64_t) GetTickCount64();
    POINT    before   = m_pointerPx;
    bool     isFaded  = false;



    if (ev.kind == DxuiMouseEventKind::Leave)
    {
        m_hoverCell = -1;
        m_pointerPx = { INT_MIN, INT_MIN };

        if (m_onHover)
        {
            m_onHover (L"");
        }

        return m_frames.IsFadeChanged (before, m_pointerPx, m_scaler);
    }

    if (ev.kind == DxuiMouseEventKind::Wheel)
    {
        if (m_isZoomable && isInside && !ev.wheelHorizontal)
        {
            StepZoomAt (ZoomStops::GetWheelSteps (ev.wheelDelta), p);
            return true;
        }

        return false;
    }

    if (ev.kind == DxuiMouseEventKind::Move || ev.kind == DxuiMouseEventKind::Enter)
    {
        //  A label near the pointer fades; the frames take no input.
        m_pointerPx = isInside ? p : POINT { INT_MIN, INT_MIN };
        isFaded     = m_frames.IsFadeChanged (before, m_pointerPx, m_scaler);

        if (m_isPressed && !m_isPanning && (std::abs (p.x - m_pressAt.x) > GetSystemMetrics (SM_CXDRAG) / 2 || std::abs (p.y - m_pressAt.y) > GetSystemMetrics (SM_CYDRAG) / 2))
        {
            m_isPanning = true;
        }

        if (m_isPanning)
        {
            m_isFlying = false;
            m_panX    -= p.x - m_lastAt.x;
            m_panY    -= p.y - m_lastAt.y;
            m_lastAt   = p;
            ClampPan();
            ReadLabels (grid);
            return true;
        }

        if (cell != m_hoverCell)
        {
            m_hoverCell = cell;

            if (m_onHover)
            {
                m_onHover (cell >= 0 ? DescribeCell ((uint32_t) cell) : std::wstring());
            }
        }

        return m_isPressed || isFaded;
    }

    if (ev.button != DxuiMouseButton::Left || m_model == nullptr || !m_onSelect)
    {
        return false;
    }

    if (ev.kind == DxuiMouseEventKind::Down && cell >= 0 && !m_isZoomable)
    {
        m_onSelect (m_rangeFirst + m_grid.GetFirstBlock ((uint32_t) cell));
        return true;
    }

    if (ev.kind == DxuiMouseEventKind::Down && isInside)
    {
        m_isPressed = true;
        m_isPanning = false;
        m_pressAt   = p;
        m_lastAt    = p;
        return true;
    }

    if (ev.kind == DxuiMouseEventKind::Up && m_isPressed)
    {
        m_isPressed = false;

        if (m_isPanning)
        {
            m_isPanning = false;
        }
        else if (now - m_lastClickMs <= (int64_t) GetDoubleClickTime())
        {
            //  A double-click on a block opens it; off the blocks, it fits the
            //  whole volume.
            m_lastClickMs = 0;

            if (cell >= 0 && m_onOpen)
            {
                m_onOpen (m_rangeFirst + m_grid.GetFirstBlock ((uint32_t) cell));
            }
            else
            {
                Fit();
            }
        }
        else
        {
            m_lastClickMs = now;

            if (cell >= 0)
            {
                m_onSelect (m_rangeFirst + m_grid.GetFirstBlock ((uint32_t) cell));
            }
        }

        return true;
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::Paint
//
////////////////////////////////////////////////////////////////////////////////

void BlockMapView::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    RECT     grid = GetGridRect();
    HRESULT  hr   = S_OK;



    if (!IsVisible() || m_model == nullptr)
    {
        return;
    }

    m_isDark  = DiskInspectorPalette::IsDarkSurface (theme.Background());
    m_palette = DiskInspectorPalette::Resolve (theme);

    painter.PushClipRect ((float) grid.left, (float) grid.top, (float) (grid.right - grid.left), (float) (grid.bottom - grid.top));
    hr = text.PushClipRect ((float) grid.left, (float) grid.top, (float) (grid.right - grid.left), (float) (grid.bottom - grid.top));
    IGNORE_RETURN_VALUE (hr, S_OK);

    PaintCells (painter, text, theme, grid);

    hr = text.PopClipRect();
    IGNORE_RETURN_VALUE (hr, S_OK);
    painter.PopClipRect();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::PaintCells
//
//  As the disk inspector's File map grid draws its cells: only those in
//  view; while blocks are highlighted, every other cell dimmed and a
//  marching marquee around the highlighted ones; each run of blocks with
//  its file or structure where the cells have room, the cells of a label
//  filled as one area without the gaps between them; the cell under the
//  pointer lit faintly and outlined; and the current block lit by the
//  shimmer and outlined in the focus ring.
//
////////////////////////////////////////////////////////////////////////////////

void BlockMapView::PaintCells (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, const RECT & grid) const
{
    const DiskInspectorPalette  & palette   = m_palette;
    float                         outline   = m_scaler.ToPxf (kOutlineDip);
    float                         left      = (float) std::floor (grid.left - m_panX);
    float                         top       = (float) std::floor (grid.top - m_panY);
    uint32_t                      cell      = 0;
    uint32_t                      color     = 0;
    RECT                          at        = {};
    float                         x         = 0.0f;
    float                         y         = 0.0f;
    float                         w         = 0.0f;
    float                         h         = 0.0f;
    RECT                          box       = {};
    RECT                          run       = {};
    uint32_t                      runArgb   = 0;
    bool                          isRun     = false;
    int                           c0        = 0;
    int                           c1        = 0;
    int                           r0        = 0;
    int                           r1        = 0;
    int                           columns   = m_grid.GetColumns();
    int                           gap       = m_grid.GetGapPx();
    uint32_t                      cells     = (uint32_t) std::min<size_t> (m_grid.GetCellCount(), m_roles.size());
    const SectorRole            * roles     = m_roles.data();
    const int64_t               * owners    = m_owners.data();
    const int8_t                * kinds     = m_cellKinds.data();
    const uint8_t               * lit       = m_highlighted.data();
    uint32_t                      like      = 0;
    bool                          isColored = false;
    vector<LONG>                  lefts;
    vector<LONG>                  rights;



    GetCellsInView (grid, c0, c1, r0, r1);

    //  A cell's left and right depend only on its column, and its top and
    //  bottom only on its row, so each is worked out once rather than for
    //  every cell.
    for (int c = c0; c <= c1; c++)
    {
        at = m_grid.GetCellRect ((uint32_t) c);

        lefts.push_back  (at.left);
        rights.push_back (at.right);
    }

    //  Cells that touch are filled a run of one color at a time, so the
    //  whole of a large volume is a few thousand rectangles.
    for (int r = r0; r <= r1 && c1 >= c0; r++)
    {
        cell = (uint32_t) (r * columns + c0);

        if (cell >= cells)
        {
            break;
        }

        at = m_grid.GetCellRect (cell);
        y  = top + at.top;
        h  = (float) (at.bottom - at.top);

        if (y + h < grid.top || y > grid.bottom)
        {
            continue;
        }

        for (int c = c0; c <= c1 && cell < cells; c++, cell++)
        {
            at.left  = lefts[(size_t) (c - c0)];
            at.right = rights[(size_t) (c - c0)];
            x        = left + at.left;
            w        = (float) (at.right - at.left);

            if (x + w < grid.left || x > grid.right || !m_grid.HasBlocks (cell))
            {
                continue;
            }

            //  Cells side by side are mostly of one file, so the last
            //  cell's color is used again for a cell like it.
            if (!isColored || roles[cell] != roles[like] || owners[cell] != owners[like] || kinds[cell] != kinds[like] || lit[cell] != lit[like])
            {
                color     = GetCellColor (palette, cell);
                like      = cell;
                isColored = true;
            }

            if (isRun && color == runArgb && at.top == run.top && at.left == run.right + gap && (gap == 0 || IsSameLabel (cell - 1, cell)))
            {
                run.right = at.right;
                continue;
            }

            if (isRun)
            {
                painter.FillRect (left + run.left, top + run.top, (float) (run.right - run.left), (float) (run.bottom - run.top), runArgb);
            }

            run     = at;
            runArgb = color;
            isRun   = true;
        }
    }

    if (isRun)
    {
        painter.FillRect (left + run.left, top + run.top, (float) (run.right - run.left), (float) (run.bottom - run.top), runArgb);
    }

    PaintLabelGaps (painter, palette, left, top, c0, c1, r0, r1);

    if (IsCompareColored())
    {
        PaintDiffMarks (painter, left, top, c0, c1, r0, r1);
    }

    if (m_isIssuesShown)
    {
        PaintIssues (painter, left, top);
    }

    if (m_isZoomable && m_hoverCell >= 0 && (uint64_t) m_hoverCell < m_grid.GetCellCount())
    {
        at = m_grid.GetCellRect ((uint32_t) m_hoverCell);
        x  = left + at.left;
        y  = top + at.top;
        w  = (float) (at.right - at.left);
        h  = (float) (at.bottom - at.top);

        painter.FillRect    (x, y, w, h, InspectorMarquee::GetHoverFill());
        painter.OutlineRect (x, y, w, h, 1.0f, InspectorMarquee::GetHoverLine());
    }

    PaintLabels (text, palette, grid, left, top);

    m_frames.Paint (painter, text, theme, m_scaler, m_grid, left, top, m_pointerPx);

    //  Where the marquee is drawn in the top layer, it isn't drawn here.
    if (m_hasHighlight && InspectorMarquee::GetPart() != InspectorMarquee::Part::Glow)
    {
        PaintMarquee (painter, palette, grid);
    }

    m_shimmer.isShown = false;

    if (m_isOutlined && m_grid.GetCellCount() != 0 && m_current < m_blockCount)
    {
        at  = m_grid.GetCellRect (m_grid.GetCellOf (m_current));
        x   = left + at.left;
        y   = top + at.top;
        w   = (float) (at.right - at.left);
        h   = (float) (at.bottom - at.top);
        box = { (LONG) std::max (x, (float) grid.left), (LONG) std::max (y, (float) grid.top), (LONG) std::min (x + w, (float) grid.right), (LONG) std::min (y + h, (float) grid.bottom) };

        m_shimmer = { x, y, w, h, box, outline, palette.colors.selection, true };

        PaintCurrentBlock (painter, grid, x, y, w, h, box, outline, palette.colors.selection);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::IsSameLabel
//
//  Whether two cells have the same label and file, so they are drawn as one
//  area. Files with the same name in different directories are apart.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockMapView::IsSameLabel (uint32_t a, uint32_t b) const
{
    return a < m_labels.size() && b < m_labels.size() && a < m_owners.size() && b < m_owners.size() && m_labels[a] != 0 && m_labels[a] == m_labels[b] && m_owners[a] == m_owners[b];
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::PaintLabelGaps
//
//  The gap below each cell is filled where the cell below has the same
//  label and color, and the corner between four such cells, so a
//  labeled run of rows is one area.
//
////////////////////////////////////////////////////////////////////////////////

void BlockMapView::PaintLabelGaps (IDxuiPainter & painter, const DiskInspectorPalette & palette, float left, float top, int c0, int c1, int r0, int r1) const
{
    int       columns = m_grid.GetColumns();
    uint32_t  cell    = 0;
    uint32_t  below   = 0;
    uint32_t  color   = 0;
    RECT      at      = {};
    RECT      under   = {};



    if (m_grid.GetGapPx() == 0 || m_labels.empty())
    {
        return;
    }

    for (int r = r0; r < r1; r++)
    {
        for (int c = c0; c <= c1; c++)
        {
            cell  = (uint32_t) (r * columns + c);
            below = cell + (uint32_t) columns;

            if (below >= m_grid.GetCellCount() || !IsSameLabel (cell, below) || !m_grid.HasBlocks (cell) || !m_grid.HasBlocks (below))
            {
                continue;
            }

            color = GetCellColor (palette, cell);

            if (color != GetCellColor (palette, below))
            {
                continue;
            }

            at    = m_grid.GetCellRect (cell);
            under = m_grid.GetCellRect (below);

            painter.FillRect (left + at.left, top + at.bottom, (float) (at.right - at.left), (float) (under.top - at.bottom), color);

            if (c < c1 && IsSameLabel (cell, cell + 1) && IsSameLabel (cell, below + 1) && GetCellColor (palette, cell + 1) == color && GetCellColor (palette, below + 1) == color)
            {
                painter.FillRect (left + at.right, top + at.bottom, (float) m_grid.GetGapPx(), (float) (under.top - at.bottom), color);
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::LabelSpot
//
//  A run of cells with the same name in a row, or the same run in rows one
//  after another, as a rectangle of the view.
//
////////////////////////////////////////////////////////////////////////////////

struct BlockMapView::LabelSpot
{
    float     x0      = 0.0f;
    float     x1      = 0.0f;
    float     y       = 0.0f;
    float     height  = 0.0f;
    uint32_t  cell    = 0;
    int       lastRow = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::FindLabelSpots
//
//  The runs of labeled cells in view. A run directly below one with the same
//  name, start and end is added to that one's rectangle, so a tall block of
//  a file is one spot and its name is centered in the whole block.
//
////////////////////////////////////////////////////////////////////////////////

void BlockMapView::FindLabelSpots (const RECT & grid, float left, float top, vector<LabelSpot> & outSpots) const
{
    int             columns  = m_grid.GetColumns();
    int             c0       = 0;
    int             c1       = 0;
    int             r0       = 0;
    int             r1       = 0;
    int             first    = 0;
    int             last     = 0;
    uint32_t        cell     = 0;
    RECT            from     = {};
    RECT            to       = {};
    LabelSpot       spot;
    bool            isJoined = false;
    vector<size_t>  above;
    vector<size_t>  here;



    outSpots.clear();
    GetCellsInView (grid, c0, c1, r0, r1);

    for (int row = r0; row <= r1; row++)
    {
        above.swap (here);
        here.clear();

        for (first = c0; first <= c1; first = last + 1)
        {
            cell = (uint32_t) (row * columns + first);
            last = first;

            if (cell >= m_labels.size() || m_labels[cell] == 0)
            {
                continue;
            }

            while (last + 1 <= c1 && IsSameLabel (cell + (uint32_t) (last + 1 - first), cell))
            {
                last++;
            }

            from         = m_grid.GetCellRect (cell);
            to           = m_grid.GetCellRect (cell + (uint32_t) (last - first));
            spot.x0      = std::max (left + from.left, (float) grid.left);
            spot.x1      = std::min (left + to.right, (float) grid.right);
            spot.y       = top + from.top;
            spot.height  = (float) (from.bottom - from.top);
            spot.cell    = cell;
            spot.lastRow = row;
            isJoined     = false;

            for (size_t index : above)
            {
                LabelSpot  & prior = outSpots[index];

                if (!isJoined && prior.lastRow == row - 1 && prior.x0 == spot.x0 && prior.x1 == spot.x1 && IsSameLabel (prior.cell, cell))
                {
                    prior.height  = spot.y + spot.height - prior.y;
                    prior.lastRow = row;
                    isJoined      = true;
                    here.push_back (index);
                }
            }

            if (!isJoined)
            {
                here.push_back (outSpots.size());
                outSpots.push_back (spot);
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::PaintLabels
//
//  Each file or structure in view has its name once, centered in the spot
//  of its cells nearest the middle of the view that is wide enough for the
//  name.
//
////////////////////////////////////////////////////////////////////////////////

void BlockMapView::PaintLabels (IDxuiTextRenderer & text, const DiskInspectorPalette & palette, const RECT & grid, float left, float top) const
{
    float                                     pad      = m_scaler.ToPxf (kLabelPadDip);
    float                                     textPx   = 0.0f;
    float                                     midX     = (grid.left + grid.right) / 2.0f;
    float                                     midY     = (grid.top + grid.bottom) / 2.0f;
    float                                     width    = 0.0f;
    float                                     height   = 0.0f;
    float                                     y0       = 0.0f;
    float                                     y1       = 0.0f;
    double                                    distance = 0.0;
    std::wstring                              key;
    vector<LabelSpot>                         spots;
    std::unordered_map<std::wstring, size_t>  best;
    std::unordered_map<std::wstring, double>  nearest;
    HRESULT                                   hr       = S_OK;



    if (m_labels.empty())
    {
        return;
    }

    FindLabelSpots (grid, left, top, spots);

    for (size_t i = 0; i < spots.size(); i++)
    {
        LabelSpot             & spot  = spots[i];
        const std::wstring    & label = m_labelNames[m_labels[spot.cell]];

        //  The part of the spot in view, so a name stays on screen.
        y0          = std::max (spot.y, (float) grid.top);
        y1          = std::min (spot.y + spot.height, (float) grid.bottom);
        spot.y      = y0;
        spot.height = y1 - y0;

        if (spot.height <= 0.0f || spot.x1 <= spot.x0)
        {
            continue;
        }

        //  A run of cells several rows tall is labeled at the full size,
        //  even where each cell is too small for text.
        textPx = std::min (m_scaler.ToPxf (kFontDip), spot.height / 1.6f);

        if (textPx < m_scaler.ToPxf (kLeastTextDip))
        {
            continue;
        }

        hr = text.MeasureString (label.c_str(), textPx, DxuiTheme::kBodyFace, width, height);

        if (FAILED (hr) || width + 2 * pad > spot.x1 - spot.x0)
        {
            continue;
        }

        //  Files with the same name in different directories are labeled
        //  apart, by the file each cell is in.
        key      = label + L'/' + std::to_wstring (m_owners[spot.cell]);
        distance = std::hypot ((spot.x0 + spot.x1) / 2.0f - midX, spot.y + spot.height / 2.0f - midY);

        if (!nearest.contains (key) || distance < nearest[key])
        {
            nearest[key] = distance;
            best[key]    = i;
        }
    }

    for (const auto & [key, index] : best)
    {
        const LabelSpot     & place = spots[index];
        const std::wstring  & label = m_labelNames[m_labels[place.cell]];

        uint32_t              under = GetCellColor (palette, place.cell);

        textPx = std::min (m_scaler.ToPxf (kFontDip), place.height / 1.6f);

        hr = text.DrawString (label.c_str(), place.x0, place.y, place.x1 - place.x0, place.height,
                              DiskInspectorPalette::GetTextColorOn (under), textPx, DxuiTheme::kBodyFace,
                              DxuiTextHAlign::Center, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::ReadLabels
//
//  The label of each cell in view, from the first block of the cell, at any
//  zoom. PaintLabels draws a label only where its cells have room for it.
//  A block's label is read from the model the
//  first time it is in view and cached until the map's generation changes.
//
////////////////////////////////////////////////////////////////////////////////

void BlockMapView::ReadLabels (const RECT & grid)
{
    int64_t     firstCell = 0;
    int64_t     lastCell  = 0;
    uint32_t    cell      = 0;
    uint32_t    block     = 0;
    uint32_t  * labels    = nullptr;
    uint32_t  * cells     = nullptr;



    if (m_grid.GetColumns() == 0 || m_model == nullptr)
    {
        m_labels.clear();
        return;
    }

    if (m_labelGeneration != m_model->GetMapGeneration() || m_labelsFirst != m_rangeFirst || m_labelsModel != m_model)
    {
        m_labelGeneration = m_model->GetMapGeneration();
        m_labelsFirst     = m_rangeFirst;
        m_labelsModel     = m_model;
        m_blockLabels.clear();
        m_labelNames.clear();
        m_labelIds.clear();
    }

    //  Unread blocks are kNoLabel. The first label is the empty one, so a
    //  cell without a label is zero.
    if (m_blockLabels.size() != m_blockCount || m_labelNames.empty())
    {
        m_blockLabels.assign (m_blockCount, kNoLabel);
        m_labelNames.assign (1, std::wstring());
        m_labelIds.clear();
        m_labelIds.emplace (std::wstring(), 0);
    }

    //  A zoomed grid has millions of cells, so only the cells labeled last
    //  time are cleared, unless the grid changed.
    if (m_labels.size() != m_grid.GetCellCount())
    {
        m_labels.assign (m_grid.GetCellCount(), 0);
    }
    else if (m_labeledFirst < m_labeledEnd && m_labeledFirst < m_labels.size())
    {
        std::fill (m_labels.begin() + m_labeledFirst, m_labels.begin() + std::min<size_t> (m_labeledEnd, m_labels.size()), 0);
    }

    labels    = m_blockLabels.data();
    cells     = m_labels.data();
    firstCell = (int64_t) (m_panY / m_grid.GetPitch()) * m_grid.GetColumns();
    lastCell  = (int64_t) ((m_panY + (grid.bottom - grid.top)) / m_grid.GetPitch() + 1) * m_grid.GetColumns();

    for (cell = (uint32_t) std::max<int64_t> (0, firstCell); cell < m_grid.GetCellCount() && (int64_t) cell <= lastCell; cell++)
    {
        block = m_grid.GetFirstBlock (cell);

        if (block >= m_blockCount)
        {
            continue;
        }

        if (labels[block] == kNoLabel)
        {
            auto  found = m_labelIds.try_emplace (GetBlockLabel (m_rangeFirst + block), (uint32_t) m_labelNames.size());

            if (found.second)
            {
                m_labelNames.push_back (found.first->first);
            }

            labels[block] = found.first->second;
        }

        cells[cell] = labels[block];
    }

    m_labeledFirst = (uint32_t) std::min<int64_t> (std::max<int64_t> (0, firstCell), m_grid.GetCellCount());
    m_labeledEnd   = cell;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::GetBlockLabel
//
//  The name of the file that uses a block, without its directories, or the
//  structure the block is part of. Free space has no label.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockMapView::GetBlockLabel (uint32_t block) const
{
    std::wstring  owners = m_model->GetOwners (block);
    SectorRole    role   = m_model->GetRole (block);
    size_t        end    = owners.find (L'\n');
    size_t        slash  = 0;



    if (!owners.empty())
    {
        owners = owners.substr (0, end);
        slash  = owners.find_last_of (L'/');
        owners = slash == std::wstring::npos ? owners : owners.substr (slash + 1);
    }

    //  A block of an inner volume in none of its files is in the outer
    //  volume's file for the whole inner volume. Its frame has that label,
    //  so the block has its role's label, and free space has none.
    if (!owners.empty() && !IsFrameLabel (block, owners))
    {
        return owners;
    }

    if (role == SectorRole::Free)
    {
        return std::wstring();
    }

    return m_model->GetMapLabel (block) != nullptr ? m_model->GetMapLabel (block) : BlockMap::GetRoleName (role);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::IsFrameLabel
//
//  Whether an image's block is in a frame with the label.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockMapView::IsFrameLabel (uint32_t block, const std::wstring & label) const
{
    uint32_t  inner = block - m_rangeFirst;



    for (const BlockMapFrames::Frame & frame : m_frames.GetFrames())
    {
        if (block >= m_rangeFirst && inner >= frame.first && inner - frame.first < frame.count && frame.label == label)
        {
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::ReadFrames
//
//  A frame around each volume inside another, over the part of it in the
//  map's range.
//
////////////////////////////////////////////////////////////////////////////////

void BlockMapView::ReadFrames()
{
    vector<BlockMapFrames::Frame>  frames;
    uint32_t                       first  = 0;
    uint32_t                       end    = 0;



    if (m_model == nullptr || !m_model->IsOpen())
    {
        m_frames.SetFrames ({});
        return;
    }

    for (const BlockBand & band : m_model->GetBands())
    {
        first = std::max (band.first, m_rangeFirst);
        end   = std::min (band.first + band.count, m_rangeFirst + m_blockCount);

        if (!band.isNested || first >= end)
        {
            continue;
        }

        frames.push_back ({ first - m_rangeFirst, end - first, band.label });
    }

    m_frames.SetFrames (std::move (frames));
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::PaintMarquee
//
//  The File map grid's marching marquee around the highlighted cells: an
//  edge of a highlighted cell is drawn where its neighbor isn't
//  highlighted, clockwise around the cells, the dashes counted from the
//  grid's origin so that edges in a line join up.
//
////////////////////////////////////////////////////////////////////////////////

void BlockMapView::PaintMarquee (IDxuiPainter & painter, const DiskInspectorPalette & palette, const RECT & grid) const
{
    bool              isIssue = m_model != nullptr && m_model->GetHighlightSerial() == m_issueSerial;
    float             thick   = isIssue ? m_scaler.ToPxf (kOutlineDip) : InspectorMarquee::kThicknessPx;
    InspectorMarquee  marquee (palette, m_scaler.ToPxf (InspectorMarquee::kDashDip), thick, (int64_t) InspectorMarquee::GetClockMs());
    InspectorMarquee  edge    (palette, m_scaler.ToPxf (InspectorMarquee::kDashDip), thick + 2.0f, 0);
    int               columns = m_grid.GetColumns();
    int               rows    = m_grid.GetRows();
    double            pitch   = m_grid.GetPitch();
    float             left    = (float) std::floor (grid.left - m_panX);
    float             top     = (float) std::floor (grid.top - m_panY);
    float             x0      = 0.0f;
    float             y0      = 0.0f;
    float             x1      = 0.0f;
    float             y1      = 0.0f;
    int               r       = 0;
    int               c       = 0;
    int               c0      = 0;
    int               c1      = 0;
    int               r0      = 0;
    int               r1      = 0;



    auto  isMarked = [&] (int row, int column)
    {
        int64_t  cell = (int64_t) row * columns + column;

        return row >= 0 && row < rows && column >= 0 && column < columns && cell < (int64_t) m_highlighted.size() && m_highlighted[(size_t) cell];
    };

    marquee.SetCullRect (grid);
    edge.SetCullRect    (grid);
    edge.SetColors      (0xFF000000u, 0xFF000000u);

    if (isIssue)
    {
        marquee.SetColors (palette.colors.sectorBad, 0xFFFFFFFFu);
    }

    auto  drawLine = [&] (float ax, float ay, float bx, float by, float startPx)
    {
        if (isIssue)
        {
            edge.DrawLine (painter, ax, ay, bx, by, startPx);
        }

        marquee.DrawLine (painter, ax, ay, bx, by, startPx);
    };

    GetCellsInView (grid, c0, c1, r0, r1);

    for (r = r0; r <= r1; r++)
    {
        for (c = c0; c <= c1; c++)
        {
            if (!isMarked (r, c))
            {
                continue;
            }

            //  On pixel centers, so each one-pixel line covers one pixel.
            x0 = left + (float) std::floor (c * pitch) + 0.5f;
            y0 = top + (float) std::floor (r * pitch) + 0.5f;
            x1 = left + (float) std::floor ((c + 1) * pitch) - 0.5f;
            y1 = top + (float) std::floor ((r + 1) * pitch) - 0.5f;

            if (!isMarked (r - 1, c))
            {
                drawLine (x0, y0, x1, y0, x0);
            }

            if (!isMarked (r, c + 1))
            {
                drawLine (x1, y0, x1, y1, y0);
            }

            if (!isMarked (r + 1, c))
            {
                drawLine (x1, y1, x0, y1, -x1);
            }

            if (!isMarked (r, c - 1))
            {
                drawLine (x0, y1, x0, y0, -y1);
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::GetCellColor
//
//  The cell's role color, dimmed while other blocks are highlighted, so the
//  highlighted ones are the brightest on the map. Free space is not
//  dimmed: dimmed, it is the color of the gaps between cells. With Files
//  on, each file's data and index blocks have the file's color.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t BlockMapView::GetCellColor (const DiskInspectorPalette & palette, uint32_t cell) const
{
    bool      isCompare = IsCompareColored();
    bool      isFile    = m_roles[cell] == SectorRole::FileData || m_roles[cell] == SectorRole::IndexBlock;
    uint32_t  color     = m_isFilesColored && isFile && m_owners[cell] >= 0 ? GetFileColor (m_owners[cell], m_isDark)
                                                                           : palette.GetRoleColor (static_cast<MapRole> (m_roles[cell]));



    color = isCompare ? BlockCellColors::GetCompareColor (palette, m_roles[cell], m_cellKinds[cell]) : color;

    return m_hasHighlight && !m_highlighted[cell] && m_roles[cell] != SectorRole::Free && !isCompare ? InspectorMarquee::Dim (palette, color) : color;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::PaintCurrentBlock
//
//  The current block's shimmer, clipped to the grid, and its outline,
//  clipped to the grid and the outline's width around it, so a block partly
//  scrolled out of view doesn't draw over the splitter and the panes beside
//  the map. The outline is the platter's selected sector's: the selection
//  color over a wider edge in the text color on it, dimmed to mid gray
//  while the shimmer's band sweeps.
//
////////////////////////////////////////////////////////////////////////////////

void BlockMapView::PaintCurrentBlock (IDxuiPainter & painter, const RECT & grid, float x, float y, float w, float h, const RECT & box, float outline, uint32_t argb)
{
    double    now    = InspectorMarquee::GetClockMs();
    float     margin = std::ceil (outline) + 2.0f;
    uint32_t  edge   = DiskInspectorPalette::GetTextColorOn (argb);
    uint32_t  ink    = DxuiColor::Lerp (argb, 0xFF808080u, static_cast<float> (InspectorMarquee::GetSweepWeight (now)));



    painter.PushClipRect ((float) grid.left, (float) grid.top, (float) (grid.right - grid.left), (float) (grid.bottom - grid.top));
    InspectorMarquee::PaintShimmer (painter, x, y, w, h, now, box);
    painter.PopClipRect();

    painter.PushClipRect (grid.left - margin, grid.top - margin, (grid.right - grid.left) + 2.0f * margin, (grid.bottom - grid.top) + 2.0f * margin);
    painter.OutlineRect  (x - 1.0f, y - 1.0f, w + 2.0f, h + 2.0f, outline + 2.0f, edge);
    painter.OutlineRect  (x - 1.0f, y - 1.0f, w + 2.0f, h + 2.0f, outline, ink);
    painter.PopClipRect  ();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::PaintSweep
//
//  The marquee around the highlighted blocks, and the current block's
//  shimmer where the last Paint drew it, for a pass over that frame.
//
////////////////////////////////////////////////////////////////////////////////

void BlockMapView::PaintSweep (IDxuiPainter & painter) const
{
    if (m_hasHighlight && IsVisible() && m_model != nullptr && m_model->IsOpen())
    {
        PaintMarquee (painter, m_palette, GetGridRect());
    }

    if (m_shimmer.isShown && IsVisible())
    {
        //  The focus ring again, over the marquee, as Paint draws it last.
        PaintCurrentBlock (painter, GetGridRect(), m_shimmer.x, m_shimmer.y, m_shimmer.w, m_shimmer.h, m_shimmer.box, m_shimmer.outline, m_shimmer.ringArgb);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::HasMarquee
//
////////////////////////////////////////////////////////////////////////////////

bool BlockMapView::HasMarquee() const
{
    return IsVisible() && m_model != nullptr && m_model->IsOpen() && m_hasHighlight;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::HasShimmer
//
////////////////////////////////////////////////////////////////////////////////

bool BlockMapView::HasShimmer() const
{
    return IsVisible() && m_model != nullptr && m_model->IsOpen() && m_isOutlined && m_current < m_blockCount;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::GetTooltip
//
//  The blocks, their role, and "Used by" with the files, a line each, as
//  the File map grid's tip has them.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockMapView::GetTooltip (POINT pointPx, std::wstring & outText, RECT & outAnchorPx) const
{
    int64_t               cell   = FindCellAt (pointPx);
    uint32_t              first  = 0;
    std::wstring          owners;
    vector<std::wstring>  issues;



    if (cell < 0 || m_model == nullptr || (size_t) cell >= m_roles.size())
    {
        return false;
    }

    first  = m_rangeFirst + m_grid.GetFirstBlock ((uint32_t) cell);
    owners = m_model->GetOwners (first);

    outText.clear();
    GetIssueLines (cell, issues);

    for (const std::wstring & line : issues)
    {
        outText += line + L"\n";
    }

    outText += DescribeBlocks ((uint32_t) cell) + L"\n" + GetCellRoleName ((uint32_t) cell);

    if (!owners.empty())
    {
        std::replace (owners.begin(), owners.end(), L'\n', L',');
        outText += L"\nUsed by " + owners;
    }

    if (IsDiffersShown (cell))
    {
        outText += L"\nDiffers from " + m_otherName;
    }

    outAnchorPx = { pointPx.x, pointPx.y, pointPx.x + 1, pointPx.y + 1 };

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::GetTooltipSwatches
//
//  The cell's color, as drawn, beside the line with its role, and for a
//  cell that differs from the other image, its difference kind's color
//  beside the last line, as the map draws the kind.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockMapView::GetTooltipSwatches (POINT pointPx, vector<DxuiTooltipSwatch> & outSwatches) const
{
    int64_t       cell   = FindCellAt (pointPx);
    std::wstring  text;
    RECT          anchor = {};



    if (cell < 0 || (size_t) cell >= m_roles.size())
    {
        return false;
    }

    vector<std::wstring>  issues;
    int                   below  = 0;

    GetIssueLines (cell, issues);
    below = (int) issues.size();
    outSwatches.clear();

    for (int i = 0; i < below; i++)
    {
        outSwatches.push_back ({ i, m_palette.GetStateColor (SectorState::BadData) });
    }

    outSwatches.push_back ({ below + 1, GetCellColor (m_palette, (uint32_t) cell) });

    if (IsDiffersShown (cell) && GetTooltip (pointPx, text, anchor))
    {
        outSwatches.push_back ({ (int) std::count (text.begin(), text.end(), L'\n'), BlockCellColors::GetKindColor (m_palette, (VolumeDifferenceKind) m_cellKinds[(size_t) cell]) });
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::SetRange
//
//  The blocks the map draws: one volume of a card, or with a count of 0,
//  the whole image. The map fits the new range.
//
////////////////////////////////////////////////////////////////////////////////

void BlockMapView::SetRange (uint32_t first, uint32_t count)
{
    if (first == m_rangeFirst && count == m_rangeCount)
    {
        return;
    }

    m_rangeFirst = first;
    m_rangeCount = count;
    m_zoom       = 1.0;
    m_panX       = 0.0;
    m_panY       = 0.0;
    m_isFlying   = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::GetRangeCount
//
////////////////////////////////////////////////////////////////////////////////

uint32_t BlockMapView::GetRangeCount() const
{
    uint32_t  total = m_model != nullptr && m_model->IsOpen() ? m_model->GetBlockCount() : 0;



    if (m_rangeCount == 0 || m_rangeFirst >= total)
    {
        return total - std::min (m_rangeFirst, total);
    }

    return std::min (m_rangeCount, total - m_rangeFirst);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::IsCompareColored
//
//  While the map has difference kinds and the Differences overlay is on, a
//  block that differs has its kind's color, a block in use is gray, and a
//  free block is the background. Either image's map has kinds while
//  comparing.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockMapView::IsCompareColored() const
{
    return m_isDiffsShown && m_model != nullptr && !m_kinds.empty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::PaintDiffMarks
//
//  A cell that differs and is smaller than BlockCellColors::GetMarkPx is
//  drawn again at that size, centered on itself, so it can be seen and
//  clicked.
//
////////////////////////////////////////////////////////////////////////////////

void BlockMapView::PaintDiffMarks (IDxuiPainter & painter, float left, float top, int c0, int c1, int r0, int r1) const
{
    int       cellPx = m_grid.GetCellPx();
    int       markPx = BlockCellColors::GetMarkPx (cellPx, m_scaler);
    uint32_t  cell   = 0;
    RECT      at     = {};
    float     cx     = 0.0f;
    float     cy     = 0.0f;



    if (markPx <= cellPx)
    {
        return;
    }

    for (int r = r0; r <= r1; r++)
    {
        for (int c = c0; c <= c1; c++)
        {
            cell = (uint32_t) (r * m_grid.GetColumns() + c);

            if (cell >= m_grid.GetCellCount() || cell >= m_differs.size() || !m_differs[cell] || !m_grid.HasBlocks (cell))
            {
                continue;
            }

            at = m_grid.GetCellRect (cell);
            cx = left + (float) (at.left + at.right) / 2.0f;
            cy = top + (float) (at.top + at.bottom) / 2.0f;

            painter.FillRect (cx - (float) markPx / 2.0f, cy - (float) markPx / 2.0f, (float) markPx, (float) markPx, BlockCellColors::GetCompareColor (m_palette, m_roles[cell], m_cellKinds[cell]));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::FindMarkedCellAt
//
//  The cell at a point of the zoomed grid. While differences are marked at
//  a size larger than the cells, a point in a mark is the marked cell's,
//  so what is drawn is what is clicked.
//
////////////////////////////////////////////////////////////////////////////////

int64_t BlockMapView::FindMarkedCellAt (int xPx, int yPx) const
{
    int64_t  cell   = m_grid.FindCellAt (xPx, yPx);
    int      cellPx = m_grid.GetCellPx();
    int      markPx = BlockCellColors::GetMarkPx (cellPx, m_scaler);
    int      reach  = markPx / 2;
    int64_t  nearby = -1;
    RECT     at     = {};



    if (!IsCompareColored() || markPx <= cellPx || (cell >= 0 && (size_t) cell < m_differs.size() && m_differs[(size_t) cell]))
    {
        return cell;
    }

    for (int dy = -reach; dy <= reach; dy++)
    {
        for (int dx = -reach; dx <= reach; dx++)
        {
            nearby = m_grid.FindCellAt (xPx + dx, yPx + dy);

            if (nearby < 0 || (size_t) nearby >= m_differs.size() || !m_differs[(size_t) nearby])
            {
                continue;
            }

            at = m_grid.GetCellRect ((uint32_t) nearby);

            if (std::abs ((at.left + at.right) / 2 - xPx) <= reach && std::abs ((at.top + at.bottom) / 2 - yPx) <= reach)
            {
                return nearby;
            }
        }
    }

    return cell;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapView::IsDiffersShown
//
//  Whether a cell has the mark for a block that differs from the other
//  image.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockMapView::IsDiffersShown (int64_t cell) const
{
    return IsCompareColored() && !m_otherName.empty() && cell >= 0 && (size_t) cell < m_differs.size() && m_differs[(size_t) cell];
}






