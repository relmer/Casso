#include "Pch.h"

#include "Ui/DiskInspector/Blocks/BlockStripView.h"
#include "Core/NumberFormat.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripView::SetRows
//
////////////////////////////////////////////////////////////////////////////////

void BlockStripView::SetRows (vector<BlockStripCells::Row> rows)
{
    m_rows        = std::move (rows);
    m_scrollPx    = 0;
    m_isScrollDue = true;
    m_extents.clear();
    m_marks.clear();

    for (const BlockStripCells::Row & row : m_rows)
    {
        m_extents.push_back (BlockStripExtents::Build (row));
        m_marks.push_back   (BlockStripExtents::FindMarks (row, m_extents.back()));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripView::GetCaption
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockStripView::GetCaption (size_t row) const
{
    if (row >= m_extents.size() || row >= m_captions.size())
    {
        return std::wstring();
    }

    return BlockStripExtents::FormatCaption (m_captions[row], m_extents[row]);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripView::GetExtentArea
//
//  After the captions, as wide as they were last drawn, or before the first
//  paint, as wide as they can be.
//
////////////////////////////////////////////////////////////////////////////////

RECT BlockStripView::GetExtentArea() const
{
    RECT  area    = GetBounds();
    int   caption = m_captionPx > 0 ? m_captionPx : m_scaler.ToPx ((int) kCaptionDip);



    area.left = std::min (area.right, area.left + (LONG) (caption + m_scaler.ToPx ((int) kPadDip)));

    return area;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripView::GetExtentRects
//
//  Moved left by the scroll.
//
////////////////////////////////////////////////////////////////////////////////

vector<RECT> BlockStripView::GetExtentRects (size_t row) const
{
    vector<RECT>  rects = GetPlacedRects (row);



    for (RECT & rect : rects)
    {
        OffsetRect (&rect, -m_scrollPx, 0);
    }

    return rects;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripView::GetPlacedRects
//
//  Each extent's rect in a row before the scroll.
//
////////////////////////////////////////////////////////////////////////////////

vector<RECT> BlockStripView::GetPlacedRects (size_t row) const
{
    RECT  area  = GetExtentArea();
    int   rowH  = m_rows.empty() ? 0 : (int) (area.bottom - area.top) / (int) m_rows.size();
    int   inset = m_scaler.ToPx ((int) kInsetDip);
    RECT  band  = { area.left, area.top + (LONG) row * rowH + inset, area.right, area.top + (LONG) (row + 1) * rowH - inset };



    if (row >= m_extents.size() || band.bottom <= band.top)
    {
        return {};
    }

    return BlockStripExtents::Place (m_extents[row], band, m_scaler.ToPx ((int) kMinRectDip), m_scaler.ToPx ((int) kLinkDip));
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripView::GetMaxScrollPx
//
//  How far the widest row runs past the extents' area.
//
////////////////////////////////////////////////////////////////////////////////

int BlockStripView::GetMaxScrollPx() const
{
    RECT          area   = GetExtentArea();
    int           most   = 0;
    vector<RECT>  rects;



    for (size_t row = 0; row < m_rows.size(); row++)
    {
        rects = GetPlacedRects (row);

        if (!rects.empty())
        {
            most = std::max (most, (int) (rects.back().right - area.right));
        }
    }

    return most;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripView::ScrollBy
//
////////////////////////////////////////////////////////////////////////////////

void BlockStripView::ScrollBy (int deltaPx)
{
    m_scrollPx = std::clamp (m_scrollPx + deltaPx, 0, GetMaxScrollPx());
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripView::ScrollToCurrent
//
//  The first row's current block brought into view, with a link's width
//  of margin, when it moves or the strip is laid out again.
//
////////////////////////////////////////////////////////////////////////////////

void BlockStripView::ScrollToCurrent()
{
    RECT          area   = GetExtentArea();
    int           margin = m_scaler.ToPx ((int) kLinkDip);
    vector<RECT>  rects;
    int           index  = -1;
    int           x      = 0;



    if (m_extents.empty() || m_currentA == BlockStripSlot::kNoBlock)
    {
        ScrollBy (0);
        return;
    }

    index = BlockStripExtents::FindExtent (m_extents[0], m_currentA);
    rects = GetPlacedRects (0);

    if (index < 0 || (size_t) index >= rects.size())
    {
        ScrollBy (0);
        return;
    }

    x = BlockStripExtents::GetBlockX (m_extents[0][(size_t) index], rects[(size_t) index], m_currentA) - m_scrollPx;

    if (x < area.left + margin)
    {
        ScrollBy (x - (area.left + margin));
    }
    else if (x > area.right - margin)
    {
        ScrollBy (x - (area.right - margin));
    }
    else
    {
        ScrollBy (0);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripView::Layout
//
////////////////////////////////////////////////////////////////////////////////

void BlockStripView::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    SetBounds (boundsPx);
    m_scaler      = scaler;
    m_isScrollDue = true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripView::MeasureText
//
////////////////////////////////////////////////////////////////////////////////

float BlockStripView::MeasureText (IDxuiTextRenderer & text, const std::wstring & label, float fontPx) const
{
    float  w = 0.0f;
    float  h = 0.0f;



    text.MeasureString (label.c_str(), fontPx, DxuiTheme::GetUiFace(), w, h);

    return w;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripView::DrawFitted
//
//  A label drawn only when it fits the width it has. A width under half
//  the font size is skipped without measuring, so a strip of thousands of
//  thin extents doesn't lay out text for each one.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockStripView::DrawFitted (IDxuiTextRenderer & text, const std::wstring & label, float x, float y, float w, float h, uint32_t ink, DxuiTextHAlign align) const
{
    float    fontPx = m_scaler.ToPxf (kLabelDip);
    HRESULT  hr     = S_OK;



    if (w < 0.5f * fontPx || MeasureText (text, label, fontPx) > w)
    {
        return false;
    }

    hr = text.DrawString (label.c_str(), x, y, w, h, ink, fontPx, DxuiTheme::GetUiFace(), align, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
    IGNORE_RETURN_VALUE (hr, S_OK);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripView::Paint
//
//  The captions as wide as the widest, up to kCaptionDip, then each row's
//  extents, joined by lines through their middles and clipped to their
//  area. A layout or a new current block first scrolls the current block
//  into view.
//
////////////////////////////////////////////////////////////////////////////////

void BlockStripView::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    RECT          bounds  = GetBounds();
    float         rowPx   = m_rows.empty() ? 0.0f : (float) (bounds.bottom - bounds.top) / (float) m_rows.size();
    float         fontPx  = m_scaler.ToPxf (kFontDip);
    float         widest  = 0.0f;
    float         line    = std::max (1.0f, m_scaler.ToPxf (1.0f));
    float         mid     = 0.0f;
    RECT          area    = {};
    vector<RECT>  rects;
    HRESULT       hr      = S_OK;



    if (!IsVisible())
    {
        return;
    }

    for (size_t row = 0; row < m_rows.size(); row++)
    {
        widest = std::max (widest, MeasureText (text, GetCaption (row), fontPx));
    }

    m_captionPx = std::min ((int) std::ceil (widest), m_scaler.ToPx ((int) kCaptionDip));
    area        = GetExtentArea();

    if (m_isScrollDue)
    {
        m_isScrollDue = false;
        ScrollToCurrent();
    }

    for (size_t row = 0; row < m_rows.size(); row++)
    {
        hr = text.DrawString (GetCaption (row).c_str(), (float) bounds.left, (float) bounds.top + rowPx * (float) row, (float) m_captionPx, rowPx,
                              theme.ForegroundMuted(), fontPx, DxuiTheme::GetUiFace(), DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    painter.PushClipRect ((float) area.left, (float) area.top, (float) (area.right - area.left), (float) (area.bottom - area.top));
    hr = text.PushClipRect ((float) area.left, (float) area.top, (float) (area.right - area.left), (float) (area.bottom - area.top));
    IGNORE_RETURN_VALUE (hr, S_OK);

    for (size_t row = 0; row < m_rows.size(); row++)
    {
        rects = GetExtentRects (row);

        for (size_t i = 0; i < rects.size(); i++)
        {
            if (rects[i].right <= rects[i].left || rects[i].left > area.right || (i + 1 < rects.size() ? rects[i + 1].left : rects[i].right) < area.left)
            {
                continue;
            }

            mid = (float) (rects[i].top + rects[i].bottom) / 2.0f;

            if (i + 1 < rects.size() && rects[i + 1].left > rects[i].right)
            {
                painter.DrawLine ((float) rects[i].right, mid, (float) rects[i + 1].left, mid, line, theme.ForegroundMuted());
            }

            PaintExtent (painter, text, theme, row, i, rects[i]);
        }

        PaintMarks (painter, theme, row, rects);

        if (m_isHovered && m_hoverRow == row && !rects.empty())
        {
            painter.DrawLine ((float) m_hoverX + 0.5f, (float) rects.front().top, (float) m_hoverX + 0.5f, (float) rects.front().bottom, line, theme.Foreground());
        }
    }

    hr = text.PopClipRect();
    IGNORE_RETURN_VALUE (hr, S_OK);
    painter.PopClipRect();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripView::PaintMarks
//
//  Each tick rises from the bottom of its extent at its block's share of
//  the rect, edged in the background so it can be seen on a fill of the
//  same color.
//
////////////////////////////////////////////////////////////////////////////////

void BlockStripView::PaintMarks (IDxuiPainter & painter, const IDxuiTheme & theme, size_t row, const vector<RECT> & rects) const
{
    float  w    = std::max (1.0f, m_scaler.ToPxf (kTickDip));
    float  h    = m_scaler.ToPxf (kTickTallDip);
    float  edge = 1.0f;
    float  x    = 0.0f;
    RECT   r    = {};



    if (row >= m_marks.size())
    {
        return;
    }

    for (const BlockStripMark & mark : m_marks[row])
    {
        if (mark.extent < 0 || (size_t) mark.extent >= rects.size() || (size_t) mark.extent >= m_extents[row].size())
        {
            continue;
        }

        r = rects[(size_t) mark.extent];
        x = (float) BlockStripExtents::GetBlockX (m_extents[row][(size_t) mark.extent], r, mark.block) - w / 2.0f;

        painter.FillRect (x - edge, (float) r.bottom - h - edge, w + 2.0f * edge, h + edge, theme.ContentBackground());
        painter.FillRect (x, (float) r.bottom - h, w, h, mark.argb);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripView::PaintExtent
//
//  The rect in its first block's color, "Extent n" in its middle when that
//  fits between "Block" over the block number at each edge, or else
//  between the numbers alone, and the current block's mark across it. A
//  one-block extent has its block number, under "Block" when that fits.
//
////////////////////////////////////////////////////////////////////////////////

void BlockStripView::PaintExtent (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, size_t row, size_t index, const RECT & rect) const
{
    const BlockStripExtent  & extent  = m_extents[row][index];
    uint32_t                  fill    = extent.argb != 0 ? extent.argb : theme.ButtonBorder();
    uint32_t                  ink     = DxuiColor::GetContrastingInk (fill);
    uint32_t                  current = row == 0 ? m_currentA : m_currentB;
    float                     pad     = m_scaler.ToPxf (kTextPadDip);
    float                     x       = (float) rect.left + pad;
    float                     y       = (float) rect.top;
    float                     w       = (float) (rect.right - rect.left) - 2.0f * pad;
    float                     h       = (float) (rect.bottom - rect.top);
    float                     half    = h / 2.0f;
    float                     ends    = 0.0f;
    float                     left    = 0.0f;
    float                     right   = 0.0f;
    float                     fontPx  = m_scaler.ToPxf (kLabelDip);
    std::wstring              word    = L"Block";
    std::wstring              first   = NumberFormat::FormatInteger (extent.first);
    std::wstring              last    = NumberFormat::FormatInteger (extent.last);
    std::wstring              label   = BlockStripExtents::FormatLabel (index);
    float                     markX   = 0.0f;



    painter.FillRoundedRect ((float) rect.left, y, (float) (rect.right - rect.left), h, m_scaler.ToPxf (kRadiusDip), fill);

    if (extent.GetCount() == 1)
    {
        if (DrawFitted (text, word, x, y, w, half, ink, DxuiTextHAlign::Center))
        {
            (void) DrawFitted (text, first, x, y + half, w, half, ink, DxuiTextHAlign::Center);
        }
        else
        {
            (void) DrawFitted (text, first, x, y, w, h, ink, DxuiTextHAlign::Center);
        }
    }
    else if (w >= fontPx)
    {
        left  = std::max (MeasureText (text, word, fontPx), MeasureText (text, first, fontPx)) + pad;
        right = std::max (MeasureText (text, word, fontPx), MeasureText (text, last,  fontPx)) + pad;
        ends  = std::max (MeasureText (text, first, fontPx), MeasureText (text, last, fontPx)) + pad;

        if (left + right + MeasureText (text, label, fontPx) <= w)
        {
            (void) DrawFitted (text, word,  x, y,        w, half, ink, DxuiTextHAlign::Left);
            (void) DrawFitted (text, first, x, y + half, w, half, ink, DxuiTextHAlign::Left);
            (void) DrawFitted (text, word,  x, y,        w, half, ink, DxuiTextHAlign::Right);
            (void) DrawFitted (text, last,  x, y + half, w, half, ink, DxuiTextHAlign::Right);
            (void) DrawFitted (text, label, x + left, y, w - left - right, h, ink, DxuiTextHAlign::Center);
        }
        else if (2.0f * ends <= w)
        {
            (void) DrawFitted (text, first, x, y, w, h, ink, DxuiTextHAlign::Left);
            (void) DrawFitted (text, last,  x, y, w, h, ink, DxuiTextHAlign::Right);
            (void) DrawFitted (text, label, x + ends, y, w - 2.0f * ends, h, ink, DxuiTextHAlign::Center);
        }
        else
        {
            (void) DrawFitted (text, label, x, y, w, h, ink, DxuiTextHAlign::Center);
        }
    }

    if (current != BlockStripSlot::kNoBlock && extent.Contains (current))
    {
        markX = (float) BlockStripExtents::GetBlockX (extent, rect, current);
        painter.FillRect (markX - m_scaler.ToPxf (kMarkDip) / 2.0f, y, m_scaler.ToPxf (kMarkDip), h, theme.FocusRing());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripView::FindExtentAt
//
////////////////////////////////////////////////////////////////////////////////

bool BlockStripView::FindExtentAt (POINT point, size_t & outRow, int & outExtent) const
{
    RECT  area = GetExtentArea();



    if (PtInRect (&area, point) == FALSE)
    {
        return false;
    }

    for (size_t row = 0; row < m_rows.size(); row++)
    {
        outExtent = BlockStripExtents::HitTest (GetExtentRects (row), point);

        if (outExtent >= 0)
        {
            outRow = row;
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripView::OnMouse
//
//  The panel passes every event to each child, so a press outside the
//  strip is left for the other controls. A press and release on one extent
//  selects it. The wheel scrolls the extents sideways.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockStripView::OnMouse (const DxuiMouseEvent & ev)
{
    RECT    bounds = GetBounds();
    bool    inside = PtInRect (&bounds, ev.positionDip) != FALSE;
    size_t  row    = 0;
    int     index  = -1;



    if (ev.kind == DxuiMouseEventKind::Wheel && inside)
    {
        ScrollBy ((int) std::lround (-ev.wheelDelta * (float) m_scaler.ToPx ((int) kWheelStepDip)) * (ev.wheelHorizontal ? -1 : 1));
        m_isHovered = false;
        return true;
    }

    if (ev.kind == DxuiMouseEventKind::Move)
    {
        m_isHovered = inside && FindExtentAt (ev.positionDip, row, index);
        m_hoverX    = ev.positionDip.x;
        m_hoverRow  = row;
    }

    if (ev.kind == DxuiMouseEventKind::Down && ev.button == DxuiMouseButton::Left && inside)
    {
        m_isPressed = true;
        return true;
    }

    if (ev.kind != DxuiMouseEventKind::Up || !m_isPressed)
    {
        return false;
    }

    m_isPressed = false;

    if (FindExtentAt (ev.positionDip, row, index) && m_onSelect)
    {
        const BlockStripExtent  & extent = m_extents[row][(size_t) index];

        m_onSelect (BlockStripExtents::GetBlockAt (extent, GetExtentRects (row)[(size_t) index], ev.positionDip.x), extent.first, extent.last, row == 1);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockStripView::GetTooltip
//
////////////////////////////////////////////////////////////////////////////////

bool BlockStripView::GetTooltip (POINT pointPx, std::wstring & outText, RECT & outAnchorPx) const
{
    size_t        row   = 0;
    int           index = -1;
    RECT          rect  = {};
    std::wstring  name;



    if (!IsVisible() || !FindExtentAt (pointPx, row, index))
    {
        return false;
    }

    rect        = GetExtentRects (row)[(size_t) index];
    name        = row < m_captions.size() ? m_captions[row] : std::wstring();
    outText     = (name.empty() ? std::wstring() : name + L"\n") + BlockStripExtents::FormatLabel ((size_t) index) + L"\nBlock "
                + NumberFormat::FormatInteger (BlockStripExtents::GetBlockAt (m_extents[row][(size_t) index], rect, pointPx.x));
    outAnchorPx = { pointPx.x, rect.top, pointPx.x + 1, rect.bottom };

    return true;
}
