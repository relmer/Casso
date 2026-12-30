#include "Pch.h"

#include "CassoExplorer/Window/DiskPicture.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPicture::DiskPicture
//
////////////////////////////////////////////////////////////////////////////////

DiskPicture::DiskPicture()
    : m_isAnimated (DxuiSystemSettings::Instance().AreAnimationsEnabled())
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPicture::SetCells
//
////////////////////////////////////////////////////////////////////////////////

void DiskPicture::SetCells (const CellList & cells)
{
    int64_t  now = GetNow();



    for (size_t at = 0; at < cells.size(); at++)
    {
        if (m_cells[at].isFresh && !cells[at].isFresh)
        {
            m_settledMs[at] = now;
        }
    }

    m_cells = cells;

    m_tips.Update();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPicture::SetHead
//
////////////////////////////////////////////////////////////////////////////////

void DiskPicture::SetHead (int track)
{
    int64_t  now = GetNow();



    if (track == m_head)
    {
        return;
    }

    m_headFrom = m_head == kNoTrack || track == kNoTrack ? (float) track : GetHeadTrack (now);
    m_headMs   = now;
    m_head     = track;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPicture::SetGridShown
//
////////////////////////////////////////////////////////////////////////////////

void DiskPicture::SetGridShown (bool isShown)
{
    m_isGrid = isShown;

    m_tips.Hide();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPicture::GetHeadTrack
//
////////////////////////////////////////////////////////////////////////////////

float DiskPicture::GetHeadTrack (int64_t now) const
{
    float  share = m_isAnimated ? std::clamp ((float) (now - m_headMs) / kHeadMs, 0.0f, 1.0f) : 1.0f;



    return m_headFrom + ((float) m_head - m_headFrom) * share;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPicture::GetRadius
//
////////////////////////////////////////////////////////////////////////////////

float DiskPicture::GetRadius() const
{
    RECT  bounds = GetBounds();



    return (float) (std::min) (bounds.right - bounds.left, bounds.bottom - bounds.top) / 2.0f;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPicture::GetTrackOuter
//
////////////////////////////////////////////////////////////////////////////////

float DiskPicture::GetTrackOuter (float track) const
{
    return GetRadius() * (kOuterShare - track * kPitchShare);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPicture::GetCellTurn
//
//  Where the cell starts, clockwise from the top.
//
////////////////////////////////////////////////////////////////////////////////

double DiskPicture::GetCellTurn (int track, int sector) const
{
    double  turn = m_turns[(size_t) track] + sector * m_sectorTurn;



    return turn - std::floor (turn);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPicture::GetPoint
//
////////////////////////////////////////////////////////////////////////////////

void DiskPicture::GetPoint (float radius, double turn, float & outX, float & outY) const
{
    RECT  bounds = GetBounds();



    outX = (float) (bounds.left + bounds.right) / 2.0f + radius * (float) std::sin (turn * kTwoPi);
    outY = (float) (bounds.top + bounds.bottom) / 2.0f - radius * (float) std::cos (turn * kTwoPi);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPicture::GetCellCenter
//
////////////////////////////////////////////////////////////////////////////////

POINT DiskPicture::GetCellCenter (int track, int sector) const
{
    RECT   cell = {};
    float  x    = 0.0f;
    float  y    = 0.0f;



    if (m_isGrid)
    {
        cell = GetTipRect (track, sector);

        return POINT { (cell.left + cell.right) / 2, (cell.top + cell.bottom) / 2 };
    }

    GetPoint (GetTrackOuter ((float) track) - GetRadius() * kThickShare / 2.0f, GetCellTurn (track, sector) + m_sectorTurn / 2.0, x, y);

    return POINT { (LONG) std::lround (x), (LONG) std::lround (y) };
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPicture::GetTipRect
//
//  In the grid, the cell with the gap after it. On the disk, a square around
//  the cell's center, which is where its tooltip goes.
//
////////////////////////////////////////////////////////////////////////////////

RECT DiskPicture::GetTipRect (int col, int row) const
{
    RECT   bounds = GetBounds();
    float  left   = (float) bounds.left + m_scaler.ToPx ((int) kGridLabelDip);
    float  top    = (float) bounds.top + m_scaler.ToPx ((int) kGridTopDip);
    float  cellW  = floorf (((float) bounds.right - left) / kTrackCount);
    float  cellH  = floorf (((float) bounds.bottom - top) / kSectorsPerTrack);
    LONG   half   = (std::max) ((LONG) 2, (LONG) std::ceil (GetRadius() * kThickShare));
    POINT  center = {};



    if (m_isGrid)
    {
        return RECT { (LONG) (left + col * cellW), (LONG) (top + row * cellH), (LONG) (left + (col + 1) * cellW), (LONG) (top + (row + 1) * cellH) };
    }

    center = GetCellCenter (col, row);

    return RECT { center.x - half, center.y - half, center.x + half, center.y + half };
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPicture::GetTipText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DiskPicture::GetTipText (int col, int row) const
{
    return m_getText ? m_getText (col, row) : std::format (L"Track {}, sector {}", col, row);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPicture::TryFindTipCell
//
////////////////////////////////////////////////////////////////////////////////

bool DiskPicture::TryFindTipCell (POINT point, int & outCol, int & outRow) const
{
    RECT    bounds  = GetBounds();
    double  x       = (double) point.x - (bounds.left + bounds.right) / 2.0;
    double  y       = (double) point.y - (bounds.top + bounds.bottom) / 2.0;
    double  radius  = std::sqrt (x * x + y * y);
    double  turn    = std::atan2 (x, -y) / kTwoPi;
    double  track   = 0.0;
    double  sector  = 0.0;
    bool    isFound = false;



    if (m_isGrid)
    {
        return IDriveTipCells::TryFindTipCell (point, outCol, outRow);
    }

    track   = GetRadius() > 0.0f ? (GetTrackOuter (0.0f) - radius) / (GetRadius() * kPitchShare) : -1.0;
    isFound = track >= 0.0 && track < kTrackCount;

    if (isFound)
    {
        outCol = (int) track;
        turn   = turn - m_turns[(size_t) outCol];
        sector = (turn - std::floor (turn)) / m_sectorTurn;
        outRow = (std::min) ((int) sector, kSectorsPerTrack - 1);
    }

    return isFound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPicture::Layout
//
////////////////////////////////////////////////////////////////////////////////

void DiskPicture::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    SetBounds (boundsPx);
    m_scaler = scaler;

    m_tips.Layout (scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPicture::GetCellColor
//
//  A good sector is highlighted, just read, on its way from the just-read color
//  to the good one, or good. A weak or bad one has its color when highlighted
//  too.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t DiskPicture::GetCellColor (size_t at, const DiskPicturePalette & palette, const IDxuiTheme & theme, int64_t now) const
{
    const DiskPictureCell  & cell  = m_cells[at];
    uint32_t                 color = theme.Border();
    float                    share = 1.0f;



    switch (cell.mark)
    {
        case DiskPictureMark::Recovered:
        case DiskPictureMark::Weak:
        case DiskPictureMark::Bad:   color = GetMarkColor (cell.mark, palette); break;
        case DiskPictureMark::Empty: break;

        case DiskPictureMark::Good:
            if (m_isAnimated && m_settledMs[at] != 0)
            {
                share = std::clamp ((float) (now - m_settledMs[at]) / kFadeMs, 0.0f, 1.0f);
            }

            color = cell.isHighlighted ? palette.highlight : cell.isFresh ? palette.fresh : DxuiColor::Mix (palette.fresh, palette.good, share);
            break;
    }

    return color;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPicture::Paint
//
////////////////////////////////////////////////////////////////////////////////

void DiskPicture::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    DiskPicturePalette  palette = m_getPalette ? m_getPalette (theme) : DiskPicturePalette();



    if (!IsVisible() || GetRadius() <= 0.0f)
    {
        return;
    }

    if (m_isGrid)
    {
        PaintGrid (painter, text, theme, palette);
        m_tips.PaintSelection (painter, theme, IsFocusCueVisible());
        return;
    }

    PaintDisk (painter, text, theme, palette);

    if (m_tips.IsFocused() && IsFocusCueVisible())
    {
        PaintCellFrame (painter, m_tips.GetSelectedCol(), m_tips.GetSelectedRow(), m_scaler.ToPxf (DriveCellTips::kSelectionDip), theme.FocusRing());
    }

    m_tips.SetTheme (theme);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPicture::PaintDisk
//
////////////////////////////////////////////////////////////////////////////////

void DiskPicture::PaintDisk (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, const DiskPicturePalette & palette)
{
    RECT     bounds = GetBounds();
    float    radius = GetRadius();
    float    cx     = (float) (bounds.left + bounds.right) / 2.0f;
    float    cy     = (float) (bounds.top + bounds.bottom) / 2.0f;
    float    line   = m_scaler.ToPxf (kCommonLineDip);
    int64_t  now    = GetNow();



    painter.FillCircle (cx, cy, radius * kEdgeShare, theme.ControlBackground());

    for (int track = 0; track < kTrackCount; track++)
    {
        float  outer = GetTrackOuter ((float) track);
        float  inner = outer - radius * kThickShare;

        if (IsTrackEmpty (track))
        {
            PaintEmptyRing (painter, theme, track);
            continue;
        }

        for (int sector = 0; sector < kSectorsPerTrack; sector++)
        {
            size_t   at    = (size_t) (track * kSectorsPerTrack + sector);
            double   start = GetCellTurn (track, sector) + kCellGapTurn;
            double   end   = start + m_sectorTurn - 2.0 * kCellGapTurn;

            painter.FillRingSector (cx, cy, kEyePx, 0.0f, inner, outer, start * kTwoPi, end * kTwoPi, 0, GetCellColor (at, palette, theme, now));

            if (m_cells[at].mark == DiskPictureMark::Empty)
            {
                painter.FillRingSector (cx, cy, kEyePx, 0.0f, inner + line, outer - line, start * kTwoPi, end * kTwoPi, 0, theme.ControlBackground());
            }
        }
    }

    //  The frames go over every ring, since one is wider than its cell.
    for (int track = 0; track < kTrackCount; track++)
    {
        for (int sector = 0; sector < kSectorsPerTrack; sector++)
        {
            const DiskPictureCell  & cell = m_cells[(size_t) (track * kSectorsPerTrack + sector)];

            if (cell.isCommon || cell.isRetried)
            {
                PaintCellFrame (painter, track, sector, line, cell.isRetried ? palette.highlight : theme.Foreground());
            }
        }
    }

    painter.FillCircle (cx, cy, radius * kHubShare + line, theme.Border());
    painter.FillCircle (cx, cy, radius * kHubShare, theme.Background());

    for (const DiskPictureArea & area : m_areas)
    {
        PaintArea (painter, text, area, HasMotion() ? (double) (now % kDashMs) / kDashMs : 0.0);
    }

    if (m_head != kNoTrack)
    {
        PaintHead (painter, theme, palette, now);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPicture::IsTrackEmpty
//
////////////////////////////////////////////////////////////////////////////////

bool DiskPicture::IsTrackEmpty (int track) const
{
    auto  first = m_cells.begin() + (ptrdiff_t) track * kSectorsPerTrack;



    return std::all_of (first, first + kSectorsPerTrack, [] (const DiskPictureCell & each) { return each.mark == DiskPictureMark::Empty; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPicture::PaintEmptyRing
//
//  Whole circles, each over the last one, so the ring has no seams. They cover
//  everything inside the track, so the tracks are painted from the edge in.
//
////////////////////////////////////////////////////////////////////////////////

void DiskPicture::PaintEmptyRing (IDxuiPainter & painter, const IDxuiTheme & theme, int track) const
{
    RECT   bounds = GetBounds();
    float  cx     = (float) (bounds.left + bounds.right) / 2.0f;
    float  cy     = (float) (bounds.top + bounds.bottom) / 2.0f;
    float  outer  = GetTrackOuter ((float) track);
    float  inner  = outer - GetRadius() * kThickShare;
    float  line   = m_scaler.ToPxf (kCommonLineDip);



    painter.FillCircle (cx, cy, outer,        theme.Border());
    painter.FillCircle (cx, cy, outer - line, theme.ControlBackground());
    painter.FillCircle (cx, cy, inner + line, theme.Border());
    painter.FillCircle (cx, cy, inner,        theme.ControlBackground());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPicture::GetMarkColor
//
//  A recovered sector is good, so it is a green too.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t DiskPicture::GetMarkColor (DiskPictureMark mark, const DiskPicturePalette & palette)
{
    uint32_t  color = palette.good;



    switch (mark)
    {
        case DiskPictureMark::Recovered: color = palette.fresh; break;
        case DiskPictureMark::Weak:      color = palette.weak;  break;
        case DiskPictureMark::Bad:       color = palette.bad;   break;
        case DiskPictureMark::Good:
        case DiskPictureMark::Empty:     break;
    }

    return color;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPicture::PaintCellFrame
//
////////////////////////////////////////////////////////////////////////////////

void DiskPicture::PaintCellFrame (IDxuiPainter & painter, int track, int sector, float linePx, uint32_t color) const
{
    RECT    bounds = GetBounds();
    float   cx     = (float) (bounds.left + bounds.right) / 2.0f;
    float   cy     = (float) (bounds.top + bounds.bottom) / 2.0f;
    float   outer  = GetTrackOuter ((float) track);
    float   inner  = outer - GetRadius() * kThickShare;
    double  start  = GetCellTurn (track, sector) + kCellGapTurn;
    double  end    = start + m_sectorTurn - 2.0 * kCellGapTurn;
    float   x0     = 0.0f;
    float   y0     = 0.0f;
    float   x1     = 0.0f;
    float   y1     = 0.0f;



    painter.StrokeRingSector (cx, cy, kEyePx, 0.0f, outer, linePx, start * kTwoPi, end * kTwoPi, 0, color);
    painter.StrokeRingSector (cx, cy, kEyePx, 0.0f, inner, linePx, start * kTwoPi, end * kTwoPi, 0, color);

    for (double turn : { start, end })
    {
        GetPoint (inner, turn, x0, y0);
        GetPoint (outer, turn, x1, y1);
        painter.DrawLine (x0, y0, x1, y1, linePx, color);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPicture::PaintArea
//
//  The outline is halfway into the gap around the tracks. The label is on the
//  side of the area with more room: toward the hub for the outer tracks, and
//  toward the edge for the inner ones.
//
////////////////////////////////////////////////////////////////////////////////

void DiskPicture::PaintArea (IDxuiPainter & painter, IDxuiTextRenderer & text, const DiskPictureArea & area, double phase) const
{
    float    radius  = GetRadius();
    float    margin  = radius * (kPitchShare - kThickShare) * 2.0f;
    float    outer   = GetTrackOuter ((float) area.firstTrack) + margin;
    float    inner   = GetTrackOuter ((float) area.lastTrack) - radius * kThickShare - margin;
    float    line    = m_scaler.ToPxf (kAreaLineDip);
    float    font    = m_scaler.ToPxf (kLabelFontDip);
    float    height  = m_scaler.ToPxf (kLabelHeightDip);
    double   sweep   = (std::min) (1.0, area.sweep + 2.0 * kAreaMarginTurn);
    double   start   = area.startTurn - kAreaMarginTurn;
    bool     isWhole = sweep >= 1.0;
    bool     isInner = area.firstTrack + area.lastTrack >= kTrackCount;
    float    x0      = 0.0f;
    float    y0      = 0.0f;
    float    textW   = 0.0f;
    float    textH   = 0.0f;
    float    dirX    = 0.0f;
    float    dirY    = 0.0f;
    float    extent  = 0.0f;
    float    at      = 0.0f;
    HRESULT  hr      = S_OK;



    //  Each side starts where the one before it ends, so the dashes go around.
    PaintDashedArc (painter, outer, start,         sweep,  line, phase);
    PaintDashedArc (painter, inner, start + sweep, -sweep, line, phase);

    if (!isWhole)
    {
        PaintDashedEnd (painter, inner, outer, start,         line, phase);
        PaintDashedEnd (painter, outer, inner, start + sweep, line, phase);
    }

    if (area.label.empty())
    {
        return;
    }

    hr = text.MeasureString (area.label.c_str(), font, DxuiTheme::GetUiFace(), textW, textH);

    if (FAILED (hr))
    {
        textW = font * (float) area.label.size() * 0.5f;
    }

    textW += 2.0f * m_scaler.ToPxf (kLabelPadDip);

    //  How far the label is from its center in the area's direction, so that
    //  its nearest edge is past the outline.
    GetPoint (0.0f, start + sweep / 2.0, x0,   y0);
    GetPoint (1.0f, start + sweep / 2.0, dirX, dirY);

    extent = (std::abs (dirX - x0) * textW + std::abs (dirY - y0) * height) / 2.0f + line * 2.0f;
    at     = isInner ? outer + extent : (std::max) (0.0f, inner - extent);

    GetPoint (at, start + sweep / 2.0, x0, y0);

    x0 = std::clamp (x0 - textW / 2.0f, (float) GetBounds().left, (std::max) ((float) GetBounds().left, (float) GetBounds().right - textW));
    y0 = std::clamp (y0 - height / 2.0f, (float) GetBounds().top, (float) GetBounds().bottom - height);

    painter.FillRoundedRect (x0, y0, textW, height, m_scaler.ToPxf (kLabelRadiusDip), kDarkArgb);

    text.DrawString (area.label.c_str(), x0, y0, textW, height, kLightArgb, font, DxuiTheme::GetUiFace(),
                     DxuiTextHAlign::Center, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPicture::ForEachDash
//
//  A dash that goes past the end of the line continues at its start. The dash
//  of the side before it goes past the corner there at the same time, so the
//  dashes of an outline go around it.
//
////////////////////////////////////////////////////////////////////////////////

void DiskPicture::ForEachDash (int count, double phase, const DashFn & fn)
{
    double  from = 0.0;
    double  to   = 0.0;



    for (int dash = 0; dash < count; dash++)
    {
        from = dash + phase;
        to   = from + kDashShare;

        fn (from, (std::min) (to, (double) count));

        if (to > count)
        {
            fn (0.0, to - count);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPicture::PaintArc
//
//  In parts, since one arc of the painter is less than half of a turn.
//
////////////////////////////////////////////////////////////////////////////////

void DiskPicture::PaintArc (IDxuiPainter & painter, float radius, double from, double to, float linePx, uint32_t color) const
{
    RECT    bounds = GetBounds();
    float   cx     = (float) (bounds.left + bounds.right) / 2.0f;
    float   cy     = (float) (bounds.top + bounds.bottom) / 2.0f;
    double  start  = (std::min) (from, to);
    int     parts  = (std::max) (1, (int) std::ceil (std::abs (to - from) / kMaxArcTurn));
    double  step   = std::abs (to - from) / parts;



    for (int part = 0; part < parts; part++)
    {
        painter.StrokeRingSector (cx, cy, kEyePx, 0.0f, radius, linePx, (start + step * part) * kTwoPi, (start + step * (part + 1)) * kTwoPi, 0, color);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPicture::PaintDashedArc
//
//  Light dashes on a dark line, so the dashes are visible on every color. A
//  negative sweep is counterclockwise.
//
////////////////////////////////////////////////////////////////////////////////

void DiskPicture::PaintDashedArc (IDxuiPainter & painter, float radius, double startTurn, double sweep, float linePx, double phase) const
{
    double  length = std::abs (sweep) * kTwoPi * radius;
    int     dashes = (std::max) (1, (int) std::lround (length / (2.0 * m_scaler.ToPxf (kDashDip))));
    double  step   = sweep / dashes;



    PaintArc (painter, radius, startTurn, startTurn + sweep, linePx + 2.0f * m_scaler.ToPxf (kOutlineEdgeDip), kDarkArgb);

    ForEachDash (dashes, phase, [&] (double from, double to)
    {
        PaintArc (painter, radius, startTurn + step * from, startTurn + step * to, linePx, kLightArgb);
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPicture::PaintDashedEnd
//
////////////////////////////////////////////////////////////////////////////////

void DiskPicture::PaintDashedEnd (IDxuiPainter & painter, float from, float to, double turn, float linePx, double phase) const
{
    int    dashes = (std::max) (1, (int) std::lround (std::abs (to - from) / (2.0f * m_scaler.ToPxf (kDashDip))));
    float  step   = (to - from) / dashes;
    float  x0     = 0.0f;
    float  y0     = 0.0f;
    float  x1     = 0.0f;
    float  y1     = 0.0f;



    GetPoint (from, turn, x0, y0);
    GetPoint (to,   turn, x1, y1);
    painter.DrawLine (x0, y0, x1, y1, linePx + 2.0f * m_scaler.ToPxf (kOutlineEdgeDip), kDarkArgb);

    ForEachDash (dashes, phase, [&] (double start, double end)
    {
        GetPoint (from + step * (float) start, turn, x0, y0);
        GetPoint (from + step * (float) end,   turn, x1, y1);
        painter.DrawLine (x0, y0, x1, y1, linePx, kLightArgb);
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPicture::PaintHead
//
////////////////////////////////////////////////////////////////////////////////

void DiskPicture::PaintHead (IDxuiPainter & painter, const IDxuiTheme & theme, const DiskPicturePalette & palette, int64_t now) const
{
    float  arm    = m_scaler.ToPxf (kArmWidthDip);
    float  width  = m_scaler.ToPxf (kHeadWidthDip);
    float  height = m_scaler.ToPxf (kHeadHeightDip);
    float  x      = 0.0f;
    float  y      = 0.0f;
    float  bottom = 0.0f;



    GetPoint (GetRadius() * kEdgeShare, kHeadTurn, x, bottom);
    GetPoint (GetTrackOuter (GetHeadTrack (now)) - GetRadius() * kThickShare / 2.0f, kHeadTurn, x, y);

    painter.FillRect        (x - arm / 2.0f, y, arm, bottom - y, theme.ForegroundMuted());
    painter.FillRoundedRect (x - width / 2.0f, y - height / 2.0f, width, height, m_scaler.ToPxf (kGridRadiusDip), palette.highlight);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPicture::PaintGrid
//
////////////////////////////////////////////////////////////////////////////////

void DiskPicture::PaintGrid (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, const DiskPicturePalette & palette)
{
    RECT     bounds = GetBounds();
    float    gap    = (float) (std::max) (1, m_scaler.ToPx ((int) kGridGapDip));
    float    radius = m_scaler.ToPxf (kGridRadiusDip);
    float    font   = m_scaler.ToPxf (kGridFontDip);
    float    labelW = (float) m_scaler.ToPx ((int) kGridLabelDip);
    float    labelH = (float) m_scaler.ToPx ((int) kGridTopDip);
    int64_t  now    = GetNow();



    for (int track = 0; track < kTrackCount; track += kGridLabelEvery)
    {
        text.DrawString (std::format (L"{}", track).c_str(), (float) GetTipRect (track, 0).left, (float) bounds.top, labelW * 2.0f, labelH, theme.ForegroundMuted(), font,
                         DxuiTheme::GetUiFace(), DxuiTextHAlign::Left, DxuiTextVAlign::Top, DxuiFontWeight::Normal, false);
    }

    for (int sector = 0; sector < kSectorsPerTrack; sector += kGridLabelEvery)
    {
        RECT  cell = GetTipRect (0, sector);

        text.DrawString (std::format (L"{}", sector).c_str(), (float) bounds.left, (float) cell.top, labelW, (float) (cell.bottom - cell.top), theme.ForegroundMuted(), font,
                         DxuiTheme::GetUiFace(), DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
    }

    for (size_t at = 0; at < m_cells.size(); at++)
    {
        RECT      cell  = GetTipRect ((int) at / kSectorsPerTrack, (int) at % kSectorsPerTrack);
        float     x     = (float) cell.left;
        float     y     = (float) cell.top;
        float     width = (float) (cell.right - cell.left) - gap;
        float     tall  = (float) (cell.bottom - cell.top) - gap;
        uint32_t  color = GetCellColor (at, palette, theme, now);
        uint32_t  fill  = m_cells[at].mark == DiskPictureMark::Empty ? theme.ControlBackground() : color;
        uint32_t  frame = m_cells[at].isRetried ? palette.highlight : m_cells[at].isCommon ? theme.Foreground() : color;

        if (width <= 0.0f || tall <= 0.0f)
        {
            continue;
        }

        DriveCellTips::PaintFramedCell (painter, RECT { cell.left, cell.top, (LONG) (x + width), (LONG) (y + tall) }, radius, gap, frame, fill);
    }
}





