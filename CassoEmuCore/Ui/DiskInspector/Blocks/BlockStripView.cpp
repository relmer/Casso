#include "Pch.h"

#include "Ui/DiskInspector/Blocks/BlockStripView.h"
#include "Ui/DiskInspector/StripGeometry.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripView::SetRows
//
////////////////////////////////////////////////////////////////////////////////

void BlockStripView::SetRows (vector<BlockStripCells::Row> rows)
{
    bool  isSame = rows.size() == m_rows.size() && std::equal (rows.begin(), rows.end(), m_rows.begin(), [] (const BlockStripCells::Row & a, const BlockStripCells::Row & b)
    {
        return a.size() == b.size() && std::equal (a.begin(), a.end(), b.begin(), [] (const BlockStripSlot & x, const BlockStripSlot & y) { return x.block == y.block && x.isGap == y.isGap && x.isSparse == y.isSparse; });
    });



    if (!isSame)
    {
        m_start = 0.0;
        m_span  = 1.0;
    }

    m_rows = std::move (rows);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripView::GetSlotCount
//
////////////////////////////////////////////////////////////////////////////////

size_t BlockStripView::GetSlotCount() const
{
    size_t  count = 0;



    for (const BlockStripCells::Row & row : m_rows)
    {
        count = std::max (count, row.size());
    }

    return count;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripView::GetView
//
////////////////////////////////////////////////////////////////////////////////

RECT BlockStripView::GetCellArea() const
{
    RECT  area = GetBounds();



    area.left = std::min (area.right, area.left + (LONG) m_scaler.ToPx ((int) (kCaptionDip + kPadDip)));

    return area;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripView::GetView
//
////////////////////////////////////////////////////////////////////////////////

BlockStripCells::View BlockStripView::GetView() const
{
    RECT  bounds = GetCellArea();



    return BlockStripCells::Fit (GetSlotCount(), (int) (bounds.right - bounds.left), (int) std::lround (m_scaler.ToPxf (kMinCellDip)),
                                 (int) std::lround (m_scaler.ToPxf (kMaxCellDip)), m_start, m_span);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripView::Layout
//
////////////////////////////////////////////////////////////////////////////////

void BlockStripView::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    SetBounds (boundsPx);
    m_scaler = scaler;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripView::Paint
//
//  A cell has the color of the first block it covers; a cell of sparse
//  blocks only is outlined, and a cell of a gap or of no block is left
//  empty. The current block's cell is outlined in the focus color.
//
////////////////////////////////////////////////////////////////////////////////

void BlockStripView::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    BlockStripCells::View  view    = GetView();
    RECT                   area    = GetCellArea();
    RECT                   bounds  = GetBounds();
    float                  rowPx   = m_rows.empty() ? 0.0f : (float) (bounds.bottom - bounds.top) / (float) m_rows.size();
    HRESULT                hr      = S_OK;
    float                  gap     = view.cellPx > 2 ? 1.0f : 0.0f;
    RECT                   r       = {};
    const BlockStripSlot * first   = nullptr;
    bool                   isHole  = false;
    bool                   isOn    = false;
    size_t                 slot    = 0;



    if (!IsVisible())
    {
        return;
    }

    for (size_t row = 0; row < m_rows.size(); row++)
    {
        if (row < m_captions.size())
        {
            std::wstring  caption = m_captions[row];

            if (m_hasRuns)
            {
                caption = BlockStripCells::FormatCaption (m_captions[row], m_rows[row], [&] (const std::wstring & candidate)
                {
                    float  w = 0.0f;
                    float  h = 0.0f;

                    text.MeasureString (candidate.c_str(), m_scaler.ToPxf (kFontDip), DxuiTheme::GetUiFace(), w, h);
                    return w <= m_scaler.ToPxf (kCaptionDip);
                });
            }

            hr = text.DrawString (caption.c_str(), (float) bounds.left, (float) bounds.top + rowPx * (float) row, m_scaler.ToPxf (kCaptionDip), rowPx,
                                  theme.ForegroundMuted(), m_scaler.ToPxf (kFontDip), DxuiTheme::GetUiFace(), DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
            IGNORE_RETURN_VALUE (hr, S_OK);
        }

        for (size_t cell = 0; cell < view.cells; cell++)
        {
            first  = nullptr;
            isHole = false;
            isOn   = false;

            for (slot = view.first + cell * view.perCell; slot < view.first + (cell + 1) * view.perCell && slot < m_rows[row].size(); slot++)
            {
                const BlockStripSlot  & s = m_rows[row][slot];

                first  = first == nullptr && s.block != BlockStripSlot::kNoBlock ? &s : first;
                isHole = isHole || s.isSparse;
                isOn   = isOn || (s.block != BlockStripSlot::kNoBlock && s.block == (row == 0 ? m_currentA : m_currentB));
            }

            r = BlockStripCells::GetCellRect (view, area, m_rows.size(), row, cell);

            if (first != nullptr)
            {
                painter.FillRect ((float) r.left, (float) r.top + gap, (float) (r.right - r.left) - gap, (float) (r.bottom - r.top) - 2 * gap, first->argb);
            }
            else if (isHole)
            {
                painter.OutlineRect ((float) r.left, (float) r.top + gap, (float) (r.right - r.left) - gap, (float) (r.bottom - r.top) - 2 * gap, 1.0f, theme.ButtonBorder());
            }

            if (isOn)
            {
                painter.OutlineRect ((float) r.left, (float) r.top, (float) (r.right - r.left), (float) (r.bottom - r.top), m_scaler.ToPxf (kOutlineDip), theme.FocusRing());
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripView::ZoomAt
//
//  The slot under the pointer stays under it, as on the track strip.
//
////////////////////////////////////////////////////////////////////////////////

void BlockStripView::ZoomAt (int steps, int xPx)
{
    RECT    bounds  = GetCellArea();
    double  width   = std::max (1.0, (double) (bounds.right - bounds.left));
    double  least   = 1.0 / (double) std::max ((size_t) 1, GetSlotCount());
    double  newSpan = std::clamp (m_span * std::pow (kZoomRatio, -steps), least, 1.0);



    m_start = StripGeometry::GetStartForZoom (m_start, m_span, newSpan, std::clamp ((xPx - bounds.left) / width, 0.0, 1.0));
    m_start = std::clamp (m_start, 0.0, 1.0 - newSpan);
    m_span  = newSpan;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripView::OnMouse
//
//  The panel passes every event to each child, so a press outside the
//  strip is left for the other controls. A press and release in one place
//  selects the cell's block; a press that moves pans.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockStripView::OnMouse (const DxuiMouseEvent & ev)
{
    constexpr int  kPanPx = 4;



    RECT                   bounds = GetBounds();
    bool                   inside = PtInRect (&bounds, ev.positionDip) != FALSE;
    BlockStripCells::View  view   = GetView();
    RECT                   cells  = GetCellArea();
    size_t                 row    = 0;
    int64_t                slot   = -1;
    double                 width  = std::max (1.0, (double) (cells.right - cells.left));



    if (ev.kind == DxuiMouseEventKind::Wheel && inside)
    {
        ZoomAt ((int) std::lround (ev.wheelDelta), ev.positionDip.x);
        return true;
    }

    if (ev.kind == DxuiMouseEventKind::Down && ev.button == DxuiMouseButton::Left && inside)
    {
        m_isPressed = true;
        m_isPanning = false;
        m_pressAt   = ev.positionDip;
        m_pressFrom = m_start;
        return true;
    }

    if (ev.kind == DxuiMouseEventKind::Move && m_isPressed)
    {
        m_isPanning = m_isPanning || std::abs (ev.positionDip.x - m_pressAt.x) > kPanPx;

        if (m_isPanning)
        {
            m_start = std::clamp (m_pressFrom - (ev.positionDip.x - m_pressAt.x) / width * m_span, 0.0, 1.0 - m_span);
        }

        return true;
    }

    if (ev.kind != DxuiMouseEventKind::Up || !m_isPressed)
    {
        return false;
    }

    m_isPressed = false;

    if (m_isPanning)
    {
        return true;
    }

    slot = BlockStripCells::HitTest (view, cells, m_rows.size(), ev.positionDip, row);

    for (int64_t at = slot; slot >= 0 && at < slot + (int64_t) view.perCell && (size_t) at < m_rows[row].size(); at++)
    {
        if (m_rows[row][(size_t) at].block != BlockStripSlot::kNoBlock)
        {
            if (m_onSelect)
            {
                m_onSelect (m_rows[row][(size_t) at].block, row == 1);
            }

            break;
        }
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripView::GetTooltip
//
//  The first block of the cell under the point.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockStripView::GetTooltip (POINT pointPx, std::wstring & outText, RECT & outAnchorPx) const
{
    BlockStripCells::View  view  = GetView();
    RECT                   cells = GetCellArea();
    size_t                 row   = 0;
    int64_t                slot  = IsVisible() ? BlockStripCells::HitTest (view, cells, m_rows.size(), pointPx, row) : -1;



    for (int64_t at = slot; slot >= 0 && at < slot + (int64_t) view.perCell && (size_t) at < m_rows[row].size(); at++)
    {
        outText = BlockStripCells::FormatTip (m_rows[row], (size_t) at);

        if (!outText.empty())
        {
            outAnchorPx = BlockStripCells::GetCellRect (view, cells, m_rows.size(), row, (size_t) (slot - (int64_t) view.first) / view.perCell);
            return true;
        }
    }

    return false;
}
