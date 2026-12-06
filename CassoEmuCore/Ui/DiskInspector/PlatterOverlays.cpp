#include "Pch.h"

#include "Ui/DiskInspector/PlatterOverlays.h"
#include "Pch.h"
#include "Ui/DiskInspector/InspectorText.h"
#include "Ui/DiskInspector/InspectorMarquee.h"
#include "Ui/DiskInspector/InspectorTip.h"
#include "Devices/Disk/Inspector/TrackAnalyzer.h"
#include "Devices/Disk/Inspector/FindingFormatter.h"
#include "Ui/DiskInspector/FluxTiming.h"
#include "Ui/DiskInspector/PlatterCells.h"
#include "Ui/DiskInspector/SectorAccess.h"
#include "Ui/DiskInspector/StripGeometry.h"





static constexpr float  s_kSelectOutlineDip = 2.0f;
static constexpr float  s_kAlignmentDotDip  = 2.5f;
static constexpr float  s_kTickShare        = 0.3f;
static constexpr double s_kTwoPi            = 6.283185307179586;
static constexpr uint32_t s_kFilesAlpha     = 0xD0000000u;
static constexpr float    s_kThinRingDip = 3.0f;
static constexpr uint32_t s_kDimAlpha       = 0x80000000u;
static constexpr float    s_kMarqueeStepDip = 8.0f;
static constexpr float    s_kShadeStepDip   = 96.0f;
static constexpr int      s_kMaxPieces      = 4096;
static constexpr uint32_t s_kSweepLineArgb  = 0xFF808080u;
static constexpr uint32_t s_kErrorEdgeArgb  = 0xFF000000u;   // under an error selection's dashes
static constexpr uint32_t s_kErrorDashArgb  = 0xFFFFFFFFu;   // between its red dashes
static constexpr int      s_kErrorDashPieces = 1;            // outline pieces a dash spans
static constexpr double   s_kErrorDashStepMs = 160.0;        // how long the dashes take to march one piece
static constexpr float    s_kMinMarkDip     = 8.0f;
static constexpr double   s_kPiecesPerTurn   = 16.0;
static constexpr double   s_kMinDiffPx       = 3.0;
static constexpr float    s_kMinHitDip       = 3.0f;
static constexpr float    s_kHitEdgeDip      = 1.0f;
static constexpr float    s_kHitSolidDip     = 24.0f;
static constexpr uint32_t s_kReadsAlpha      = 0x60000000u;
static constexpr uint32_t s_kHeatMinAlpha    = 0x30u;
static constexpr double   s_kHeatDecades     = 3.0;
static constexpr uint32_t s_kHeatMaxAlpha    = 0xE0u;
static constexpr float    s_kHeatWhiteShare  = 0.6f;
static constexpr uint32_t s_kAccessDimAlpha  = 0xA0000000u;
static constexpr uint32_t s_kHitAlpha        = 0x70000000u;





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterOverlays::PaintFiles
//
//  The "Files" overlay (FR-091): each standard sector's data field on its
//  whole track's ring in its role's color, fading toward the half tracks, and
//  the selected file's sectors marked on that ring (FR-090).
//
////////////////////////////////////////////////////////////////////////////////

void PlatterOverlays::PaintFiles (IDxuiPainter & painter, const IDxuiTheme & theme, const PlatterPlacement & view)
{
    const FileMap  & map    = *m_view.m_context.fileMap;
    int              half   = 0;
    int              cell   = -1;
    int              slot   = -1;
    double           outer  = 0;
    double           inner  = 0;
    uint32_t         color  = 0;
    bool             isMine = false;



    for (int t = 0; t < map.tracks; t++)
    {
        int                    qt    = t * DiskImage::kQuarterTracksPerWholeTrack;
        const TrackAnalysis *  track = m_view.GetRingTrack (qt);

        if (track == nullptr || track->framed.nibbles.empty())
        {
            continue;
        }

        slot  = m_view.m_context.analysis->entries[qt].slot;
        outer = PlatterGeometry::GetRingOuter (qt) * view.outerRadiusPx;
        inner = PlatterGeometry::GetRingOuter (qt + 1) * view.outerRadiusPx;

        const PlatterView::RingTurns &  turns = m_view.GetRingTurns (slot, *track);

        for (const AnalyzedSector & sector : track->sectors)
        {
            cell = (sector.dataField >= 0) ? map.GetCellOf (t, sector.sector, half) : -1;

            if (cell < 0)
            {
                continue;
            }

            const LocatedField &  field = track->fields[sector.dataField];
            double                a     = turns.nibbles[field.firstNibble];
            double                b     = turns.nibbles[std::min<size_t> (static_cast<size_t> (field.firstNibble + field.nibbleCount), turns.nibbles.size() - 1)];
            const vector<int> &   own   = map.cells[cell].owners;

            isMine = std::find (own.begin(), own.end(), m_view.m_context.selectedFile) != own.end();
            color  = m_view.m_context.palette.GetRoleColor (static_cast<MapRole> (map.cells[cell].role));
            color  = (m_view.m_context.isFileHighlighted && !isMine) ? InspectorMarquee::Dim (m_view.m_context.palette, color) : color;

            ShadeTrackField (painter, view, a, b, qt, (color & 0x00FFFFFFu) | s_kFilesAlpha);

            //  The marquee marks the file's sectors while the File map tab is
            //  up; the track's ring marks them otherwise.
            if (isMine && !m_view.m_context.isFileHighlighted)
            {
                ShadeRingArc (painter, view, a, b, inner, outer, theme.Accent());
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterOverlays::GetFileArcs
//
//  The stretches the selected file's sectors cover on each whole track's
//  rings, a run of them as one stretch.
//
////////////////////////////////////////////////////////////////////////////////

void PlatterOverlays::GetFileArcs (vector<FileArc> & outArcs) const
{
    const FileMap *  map  = m_view.m_context.fileMap;
    int              file = m_view.m_context.selectedFile;
    bool             isOn = map != nullptr && map->notMapped == NotMappedReason::None && file >= 0 && file < static_cast<int> (map->files.size());



    for (int t = 0; isOn && t < map->tracks; t++)
    {
        int                    qt    = t * DiskImage::kQuarterTracksPerWholeTrack;
        const TrackAnalysis *  track = m_view.GetRingTrack (qt);

        if (track == nullptr || track->framed.nibbles.empty())
        {
            continue;
        }

        for (const InspectorMarquee::Span & span : InspectorMarquee::GetFileSpans (*track, m_view.GetRingTurns (m_view.m_context.analysis->entries[qt].slot, *track).nibbles, *map, t, file))
        {
            outArcs.push_back ({ t, span.a, span.b });
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterOverlays::DimOutsideFile
//
//  Every whole track's rings shaded by half toward the background, except
//  where the selected file's sectors lie, so they are the brightest part of
//  the platter (FR-090).
//
////////////////////////////////////////////////////////////////////////////////

void PlatterOverlays::DimOutsideFile (IDxuiPainter & painter, const PlatterPlacement & view, const vector<FileArc> & arcs) const
{
    uint32_t                          dim   = (m_view.m_context.palette.background & 0x00FFFFFFu) | s_kDimAlpha;
    vector<std::pair<double, double>> spans;
    double                            from  = 0;
    double                            outer = 0;
    double                            inner = 0;



    for (int t = 0; t * DiskImage::kQuarterTracksPerWholeTrack < PlatterRenderer::kRingCount; t++)
    {
        outer = PlatterGeometry::GetRingOuter (std::max (t * DiskImage::kQuarterTracksPerWholeTrack - DiskImage::kQuarterTracksPerWholeTrack / 2, 0)) * view.outerRadiusPx;
        inner = PlatterGeometry::GetRingOuter ((t + 1) * DiskImage::kQuarterTracksPerWholeTrack - DiskImage::kQuarterTracksPerWholeTrack / 2) * view.outerRadiusPx;
        from  = 0;
        spans.clear();

        if (!IsBandVisible (view, inner, outer))
        {
            continue;
        }

        for (const FileArc & arc : arcs)
        {
            if (arc.wholeTrack == t)
            {
                spans.push_back ({ arc.a, std::min (arc.b, 1.0) });
            }

            if (arc.wholeTrack == t && arc.b > 1.0)
            {
                spans.push_back ({ 0.0, arc.b - 1.0 });
            }
        }

        std::sort (spans.begin(), spans.end());

        for (const std::pair<double, double> & span : spans)
        {
            if (span.first > from)
            {
                ShadeRingArc (painter, view, from, span.first, inner, outer, dim);
            }

            from = std::max (from, span.second);
        }

        if (from < 1.0)
        {
            ShadeRingArc (painter, view, from, 1.0, inner, outer, dim);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterOverlays::PaintMarquee
//
//  A marching marquee around the outside of the selected file's sectors:
//  on each whole track, along its outer edge where the track outside it has
//  none of the file's sectors, along its inner edge where the track inside
//  has none, and across the track at each end of a stretch. A stretch that
//  crosses the index is split there with no edge between the halves.
//
////////////////////////////////////////////////////////////////////////////////

void PlatterOverlays::PaintMarquee (IDxuiPainter & painter, const PlatterPlacement & view, const vector<FileArc> & arcs) const
{
    using Spans = vector<std::pair<double, double>>;

    static constexpr double  kJoin = 1e-9;



    InspectorMarquee  marquee (m_view.m_context.palette, m_view.m_scaler.ToPxf (InspectorMarquee::kDashDip), InspectorMarquee::kThicknessPx,
                               static_cast<int64_t> (GetTickCount64()));
    int               tracks = PlatterRenderer::kRingCount / DiskImage::kQuarterTracksPerWholeTrack;
    vector<Spans>     sets (static_cast<size_t> (tracks) + 2);
    double            outer  = 0;
    double            inner  = 0;
    float             s      = 0;

    auto  getX = [&] (double turn, double r) { float x = 0.0f; float y = 0.0f; PlatterGeometry::ProjectAt (view, turn, r, x, y); return x; };
    auto  getY = [&] (double turn, double r) { float x = 0.0f; float y = 0.0f; PlatterGeometry::ProjectAt (view, turn, r, x, y); return y; };

    //  The parts of `of` outside every span of `minus`.
    auto  subtract = [] (const Spans & of, const Spans & minus)
    {
        Spans  out;



        for (const std::pair<double, double> & span : of)
        {
            double  from = span.first;

            for (const std::pair<double, double> & cut : minus)
            {
                if (cut.second > from && cut.first < span.second)
                {
                    if (cut.first > from)
                    {
                        out.push_back ({ from, cut.first });
                    }

                    from = std::max (from, cut.second);
                }
            }

            if (from < span.second)
            {
                out.push_back ({ from, span.second });
            }
        }

        return out;
    };



    marquee.SetCullRect (m_view.m_boundsDip);

    //  Each whole track's stretches within one turn, sorted and joined; the
    //  sets are offset by one so the tracks beyond either end are empty.
    for (const FileArc & arc : arcs)
    {
        Spans &  set = sets[static_cast<size_t> (arc.wholeTrack) + 1];

        set.push_back ({ arc.a, std::min (arc.b, 1.0) });

        if (arc.b > 1.0)
        {
            set.push_back ({ 0.0, arc.b - 1.0 });
        }
    }

    for (Spans & set : sets)
    {
        Spans  joined;



        std::sort (set.begin(), set.end());

        for (const std::pair<double, double> & span : set)
        {
            if (!joined.empty() && span.first <= joined.back().second + kJoin)
            {
                joined.back().second = std::max (joined.back().second, span.second);
            }
            else
            {
                joined.push_back (span);
            }
        }

        set = joined;
    }

    for (int t = 0; t < tracks; t++)
    {
        const Spans &  set = sets[static_cast<size_t> (t) + 1];

        outer = PlatterGeometry::GetRingOuter (std::max (t * DiskImage::kQuarterTracksPerWholeTrack - DiskImage::kQuarterTracksPerWholeTrack / 2, 0)) * view.outerRadiusPx;
        inner = PlatterGeometry::GetRingOuter ((t + 1) * DiskImage::kQuarterTracksPerWholeTrack - DiskImage::kQuarterTracksPerWholeTrack / 2) * view.outerRadiusPx;

        if (set.empty() || !IsBandVisible (view, inner, outer))
        {
            continue;
        }

        for (const std::pair<double, double> & span : subtract (set, sets[static_cast<size_t> (t)]))
        {
            DrawMarqueeClear (marquee, painter, view, span.first, span.second, outer);
        }

        for (const std::pair<double, double> & span : subtract (set, sets[static_cast<size_t> (t) + 2]))
        {
            DrawMarqueeClear (marquee, painter, view, span.first, span.second, inner);
        }

        //  Across the track at each end, except at the index where a stretch
        //  continues past it.
        for (const std::pair<double, double> & span : set)
        {
            double  first = GetClearTurn (view, span.first,  inner, outer);
            double  last  = GetClearTurn (view, span.second, inner, outer);

            if (span.first > kJoin || set.back().second < 1.0 - kJoin)
            {
                s = marquee.DrawLine (painter, getX (first, inner), getY (first, inner), getX (first, outer), getY (first, outer), 0);
            }

            if (span.second < 1.0 - kJoin || set.front().first > kJoin)
            {
                s = marquee.DrawLine (painter, getX (last, outer), getY (last, outer), getX (last, inner), getY (last, inner), s);
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterOverlays::PaintSelectedArc
//
//  The selected sector or nibbles, and the sector under the pointer so the
//  tooltip's subject is plain (FR-148), each marked on its ring.
//
////////////////////////////////////////////////////////////////////////////////

void PlatterOverlays::PaintSelectedArc (IDxuiPainter & painter, const IDxuiTheme & theme, const PlatterPlacement & view) const
{
    PlatterHit             hit    = m_view.HitTest (m_view.m_context.hoverPx);
    const TrackAnalysis *  track  = (!m_view.m_isPanning && hit.isOnDisk && PtInRect (&m_view.m_boundsDip, m_view.m_context.hoverPx)) ? m_view.GetRingTrack (hit.quarterTrack) : nullptr;
    int                    sector = -1;
    double                 end    = 0;
    double                 start  = m_view.m_context.model->GetSelectionTurn (end);



    (void) theme;

    if (start >= 0)
    {
        PaintArcMark (painter, view, m_view.m_context.model->GetQuarterTrack(), start, end, true);
    }

    for (const auto & run : m_view.m_context.model->GetByteRuns())
    {
        PaintArcMark (painter, view, m_view.m_context.model->GetQuarterTrack(), run.first, run.second, true);
    }

    if (track != nullptr && track->framed.cellCount > 0)
    {
        sector = PlatterGeometry::GetSectorAt (*track, PlatterGeometry::GetCellAtTurn (*track, hit.turn));
    }

    if (sector >= 0 && !IsOverSelection (view, m_view.m_context.hoverPx))
    {
        const AnalyzedSector &  s = track->sectors[sector];

        PaintArcMark (painter, view, hit.quarterTrack, TrackAnalyzer::GetAngle (*track, track->fields[s.addressField].startCell),
                      TrackAnalyzer::GetAngle (*track, track->fields[s.dataField >= 0 ? s.dataField : s.addressField].endCell), false);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterOverlays::PaintArcMark
//
//  A stretch of a ring marked across a band at least s_kMinMarkDip wide, so
//  the mark is plain at fit. The selection is outlined in the selection
//  color over a contrasting edge, the selection color dimmed to mid gray
//  while the shimmer's band sweeps so the band is plain to see against it
//  (FR-038). A selection made from an error finding is outlined in dashes of
//  the bad sector color and white that march around it.
//  The hovered sector is lit faintly and outlined thinly.
//
////////////////////////////////////////////////////////////////////////////////

void PlatterOverlays::PaintArcMark (IDxuiPainter & painter, const PlatterPlacement & view, int quarterTrack, double start, double end, bool isSelected) const
{
    double    now    = InspectorMarquee::GetClockMs();
    double    r0     = 0;
    double    r1     = 0;
    RECT      box    = {};
    float     thick  = isSelected ? m_view.m_scaler.ToPxf (s_kSelectOutlineDip) : 1.0f;
    uint32_t  ink    = isSelected ? m_view.m_context.palette.colors.selection : InspectorMarquee::GetHoverLine();
    uint32_t  edge   = DiskInspectorPalette::GetTextColorOn (m_view.m_context.palette.colors.selection);
    int       pieces = 0;
    double    a      = 0;
    double    b      = 0;
    double    m      = 0;
    auto      getX   = [&] (double turn, double r) { float x = 0.0f; float y = 0.0f; PlatterGeometry::ProjectAt (view, turn, r, x, y); return x; };
    auto      getY   = [&] (double turn, double r) { float x = 0.0f; float y = 0.0f; PlatterGeometry::ProjectAt (view, turn, r, x, y); return y; };
    bool                    isError = isSelected && m_view.m_context.IsErrorSelected();
    int                     phase   = static_cast<int> (now / s_kErrorDashStepMs);
    InspectorMarquee::Part  light   = InspectorMarquee::GetPart();
    double                  share   = (light == InspectorMarquee::Part::Whole) ? 1.0
                                    : (light == InspectorMarquee::Part::Glow)  ? InspectorMarquee::kShimmerGlowShare
                                    : (1.0 - InspectorMarquee::kShimmerGlowShare) * InspectorMarquee::GetBandAloneScale();
    auto      drawOutline = [&] (float w, const std::function<uint32_t (float, float, int)> & colorAt)
    {
        for (const std::pair<double, double> & part : GetVisibleParts (view, start, end))
        {
            pieces = std::clamp (static_cast<int> (std::ceil ((part.second - part.first) * s_kTwoPi * r1 / m_view.m_scaler.ToPxf (s_kMarqueeStepDip))), 1, s_kMaxPieces);

            for (int k = 0; k < pieces; k++)
            {
                a = part.first + (part.second - part.first) * k / pieces;
                b = part.first + (part.second - part.first) * (k + 1) / pieces;
                m = (a + b) / 2;

                painter.DrawLine (getX (a, r1), getY (a, r1), getX (b, r1), getY (b, r1), w, colorAt (getX (m, r1), getY (m, r1), k));
                painter.DrawLine (getX (a, r0), getY (a, r0), getX (b, r0), getY (b, r0), w, colorAt (getX (m, r0), getY (m, r0), pieces - 1 - k));
            }
        }

        painter.DrawLine (getX (start, r0), getY (start, r0), getX (start, r1), getY (start, r1), w, colorAt (getX (start, (r0 + r1) / 2), getY (start, (r0 + r1) / 2), 0));
        painter.DrawLine (getX (end, r0),   getY (end, r0),   getX (end, r1),   getY (end, r1),   w, colorAt (getX (end, (r0 + r1) / 2),   getY (end, (r0 + r1) / 2), 0));
    };



    GetMarkBand (view, quarterTrack, r0, r1);

    if (!IsBandVisible (view, r0, r1))
    {
        return;
    }

    end    = (end <= start) ? end + 1.0 : end;
    box    = GetArcBox (view, start, end, r0, r1);

    //  The band pass draws the selection's band and outline alone, and not
    //  where something is drawn over the mark.
    if (light == InspectorMarquee::Part::Band && (!isSelected || InspectorMarquee::IsCovered (box)))
    {
        return;
    }

    //  The selection's fill shimmers per pixel: a band of light at 45
    //  degrees sweeps across the mark's box. The glow alone has no band, and
    //  the band alone has no glow.
    if (isSelected && light != InspectorMarquee::Part::Glow)
    {
        painter.SetShimmerBand (static_cast<float> (box.left + box.top + InspectorMarquee::GetBandCenter (now, box)),
                                static_cast<float> (InspectorMarquee::GetBandPx (box)),
                                (light == InspectorMarquee::Part::Band) ? 0.0f : static_cast<float> (InspectorMarquee::kShimmerGlowShare));
    }

    for (const std::pair<double, double> & visible : GetVisibleParts (view, start, end))
    {
        m_view.ShadeArc (painter, view, visible.first, visible.second, r0, r1,
                         isSelected ? (static_cast<uint32_t> (std::clamp (InspectorMarquee::kShimmerPeakAlpha * share, 0.0, 255.0)) << 24) | 0x00FFFFFFu : InspectorMarquee::GetHoverFill());
    }

    painter.SetShimmerBand (0.0f, 0.0f, 0.0f);

    //  The outline: for the selection, the edge wider than the line, then
    //  the selection color, dimmed to mid gray while the band sweeps so the
    //  band is plain to see against it.
    if (isError && light == InspectorMarquee::Part::Band)
    {
        return;
    }

    if (isError)
    {
        drawOutline (thick + 2.0f, [&] (float, float, int) { return s_kErrorEdgeArgb; });
        drawOutline (thick, [&] (float, float, int k) { return ((k + phase) / s_kErrorDashPieces) % 2 == 0 ? m_view.m_context.palette.colors.sectorBad : s_kErrorDashArgb; });
        return;
    }

    if (isSelected)
    {
        ink = DxuiColor::Lerp (ink, s_kSweepLineArgb, (light == InspectorMarquee::Part::Glow) ? 0.0f : static_cast<float> (InspectorMarquee::GetSweepWeight (now)));
        drawOutline (thick + 2.0f, [&] (float, float, int) { return edge; });
    }

    drawOutline (thick, [&] (float, float, int) { return ink; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterOverlays::GetArcBox
//
//  The box around a mark's part in view: every point of its edges at the
//  marquee's steps, clipped to the view, for the shimmer's sweep.
//
////////////////////////////////////////////////////////////////////////////////

RECT PlatterOverlays::GetArcBox (const PlatterPlacement & view, double start, double end, double r0, double r1) const
{
    RECT    box    = { LONG_MAX, LONG_MAX, LONG_MIN, LONG_MIN };
    int     pieces = 0;
    double  t      = 0;
    float   x      = 0;
    float   y      = 0;



    for (const std::pair<double, double> & part : GetVisibleParts (view, start, end))
    {
        pieces = std::clamp (static_cast<int> (std::ceil ((part.second - part.first) * s_kTwoPi * r1 / m_view.m_scaler.ToPxf (s_kMarqueeStepDip))), 1, s_kMaxPieces);

        for (int k = 0; k <= pieces; k++)
        {
            t = part.first + (part.second - part.first) * k / pieces;

            for (double r : { r0, r1 })
            {
                PlatterGeometry::ProjectAt (view, t, r, x, y);
                box.left   = std::min (box.left,   static_cast<LONG> (std::floor (x)));
                box.top    = std::min (box.top,    static_cast<LONG> (std::floor (y)));
                box.right  = std::max (box.right,  static_cast<LONG> (std::ceil (x)));
                box.bottom = std::max (box.bottom, static_cast<LONG> (std::ceil (y)));
            }
        }
    }

    box.left   = std::max (box.left,   m_view.m_boundsDip.left);
    box.top    = std::max (box.top,    m_view.m_boundsDip.top);
    box.right  = std::min (box.right,  m_view.m_boundsDip.right);
    box.bottom = std::min (box.bottom, m_view.m_boundsDip.bottom);

    return box;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterOverlays::GetMarkBand
//
//  The radii between which a ring's mark is drawn: the ring itself, or a
//  band s_kMinMarkDip wide centered on it where the ring is narrower.
//
////////////////////////////////////////////////////////////////////////////////

void PlatterOverlays::GetMarkBand (const PlatterPlacement & view, int quarterTrack, double & outR0, double & outR1) const
{
    double  outer = PlatterGeometry::GetRingOuter (quarterTrack) * view.outerRadiusPx;
    double  inner = PlatterGeometry::GetRingOuter (quarterTrack + 1) * view.outerRadiusPx;
    double  half  = std::max ((outer - inner) / 2, static_cast<double> (m_view.m_scaler.ToPxf (s_kMinMarkDip)) / 2);



    outR0 = (outer + inner) / 2 - half;
    outR1 = (outer + inner) / 2 + half;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterOverlays::IsOverSelection
//
//  Whether the point is on the selection's mark, its outline included: the
//  point's radius within the mark's band and its angle within the
//  selection's turns.
//
////////////////////////////////////////////////////////////////////////////////

bool PlatterOverlays::IsOverSelection (const PlatterPlacement & view, POINT pointPx) const
{
    double  end    = 0;
    double  start  = m_view.m_context.model->GetSelectionTurn (end);
    double  dx     = 0;
    double  dy     = 0;
    bool    isOn   = PlatterGeometry::Unproject (view, pointPx.x, pointPx.y, dx, dy);
    double  r      = std::hypot (dx, dy);
    double  slack  = m_view.m_scaler.ToPxf (s_kSelectOutlineDip) + 2.0;
    double  r0     = 0;
    double  r1     = 0;
    double  turn   = 0;
    double  margin = 0;
    bool    isOver = false;



    if (isOn && start >= 0 && r > 0 && PtInRect (&m_view.m_boundsDip, pointPx))
    {
        GetMarkBand (view, m_view.m_context.model->GetQuarterTrack(), r0, r1);

        end    = (end <= start) ? end + 1.0 : end;
        margin = slack / (s_kTwoPi * r);
        turn   = std::atan2 (dx, -dy) / s_kTwoPi - view.rotation;
        turn  -= std::floor (turn - (start - margin));
        isOver = r >= r0 - slack && r <= r1 + slack && turn <= end + margin;
    }

    return isOver;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterOverlays::GetSelectionBorder
//
//  The selection's mark on the platter: its turns, the end past the start,
//  and the radii of its border's two arcs; false with nothing selected.
//
////////////////////////////////////////////////////////////////////////////////

bool PlatterOverlays::GetSelectionBorder (const PlatterPlacement & view, double & outStart, double & outEnd, double & outR0, double & outR1) const
{
    outStart = m_view.m_context.model->GetSelectionTurn (outEnd);

    if (outStart >= 0)
    {
        outEnd = (outEnd <= outStart) ? outEnd + 1.0 : outEnd;
        GetMarkBand (view, m_view.m_context.model->GetQuarterTrack(), outR0, outR1);
    }

    return outStart >= 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterOverlays::DrawMarqueeClear
//
//  A marquee arc as DrawMarqueeArc draws it, except where it lies on the
//  selection's border: there the arc moves just outside the border, outward
//  from its outer arc and inward from its inner one, with a short step
//  across the ring at each end of the moved part.
//
////////////////////////////////////////////////////////////////////////////////

void PlatterOverlays::DrawMarqueeClear (const InspectorMarquee & marquee, IDxuiPainter & painter, const PlatterPlacement & view, double a, double b, double r) const
{
    double                              start  = 0;
    double                              end    = 0;
    double                              r0     = 0;
    double                              r1     = 0;
    double                              apart  = (m_view.m_scaler.ToPxf (s_kSelectOutlineDip) + 2.0) / 2.0 + 1.0;
    double                              clear  = r;
    double                              pad    = apart / (s_kTwoPi * std::max (r, 1.0));
    double                              cursor = a;
    bool                                isOn   = GetSelectionBorder (view, start, end, r0, r1) && (std::abs (r - r1) <= apart || std::abs (r - r0) <= apart);
    vector<std::pair<double, double>>   moved;
    auto                                step   = [&] (double turn, double from, double to)
    {
        float  x0 = 0.0f;
        float  y0 = 0.0f;
        float  x1 = 0.0f;
        float  y1 = 0.0f;

        PlatterGeometry::ProjectAt (view, turn, from, x0, y0);
        PlatterGeometry::ProjectAt (view, turn, to,   x1, y1);
        marquee.DrawLine (painter, x0, y0, x1, y1, 0);
    };



    //  The parts of the arc within the selection's turns, a turn either way
    //  included, as the arc and the selection can each pass the index.
    for (double k = -1.0; isOn && k <= 1.0; k += 1.0)
    {
        if (std::max (a, start - pad + k) < std::min (b, end + pad + k))
        {
            moved.push_back ({ std::max (a, start - pad + k), std::min (b, end + pad + k) });
        }
    }

    clear = (std::abs (r - r1) <= apart) ? r1 + apart : r0 - apart;

    for (const std::pair<double, double> & part : moved)
    {
        if (part.first > cursor)
        {
            DrawMarqueeArc (marquee, painter, view, cursor, part.first, r);
        }

        step (part.first, r, clear);
        DrawMarqueeArc (marquee, painter, view, part.first, part.second, clear);
        step (part.second, clear, r);
        cursor = part.second;
    }

    if (cursor < b)
    {
        DrawMarqueeArc (marquee, painter, view, cursor, b, r);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterOverlays::GetClearTurn
//
//  Where a marquee line across the ring from `inner` to `outer` is drawn: at
//  its turn, or just outside the selection's border where it lies on one of
//  the border's ends.
//
////////////////////////////////////////////////////////////////////////////////

double PlatterOverlays::GetClearTurn (const PlatterPlacement & view, double turn, double inner, double outer) const
{
    double  start  = 0;
    double  end    = 0;
    double  r0     = 0;
    double  r1     = 0;
    double  apart  = (m_view.m_scaler.ToPxf (s_kSelectOutlineDip) + 2.0) / 2.0 + 1.0;
    double  pad    = 0;
    double  toEnd  = 0;
    double  toHead = 0;
    bool    isOn   = GetSelectionBorder (view, start, end, r0, r1) && std::max (inner, outer) >= r0 - apart && std::min (inner, outer) <= r1 + apart;



    if (isOn)
    {
        pad    = apart / (s_kTwoPi * std::max ((r0 + r1) / 2, 1.0));
        toHead = turn - start - std::round (turn - start);
        toEnd  = turn - end   - std::round (turn - end);
        turn   = (std::abs (toHead) <= pad) ? start - pad : (std::abs (toEnd) <= pad) ? end + pad : turn;
    }

    return turn;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterOverlays::DrawMarqueeArc
//
//  The marquee along a ring's edge between two turns, in steps short enough
//  to follow the curve, over only the parts in view.
//
////////////////////////////////////////////////////////////////////////////////

void PlatterOverlays::DrawMarqueeArc (const InspectorMarquee & marquee, IDxuiPainter & painter, const PlatterPlacement & view, double a, double b, double r) const
{
    float  s      = 0;
    int    pieces = 0;
    auto   getX   = [&] (double turn) { float x = 0.0f; float y = 0.0f; PlatterGeometry::ProjectAt (view, turn, r, x, y); return x; };
    auto   getY   = [&] (double turn) { float x = 0.0f; float y = 0.0f; PlatterGeometry::ProjectAt (view, turn, r, x, y); return y; };



    for (const std::pair<double, double> & part : GetVisibleParts (view, a, b))
    {
        pieces = std::clamp (static_cast<int> (std::ceil ((part.second - part.first) * s_kTwoPi * r / m_view.m_scaler.ToPxf (s_kMarqueeStepDip))), 1, s_kMaxPieces);
        s      = 0;

        for (int k = 0; k < pieces; k++)
        {
            double  t0 = part.first + (part.second - part.first) * k / pieces;
            double  t1 = part.first + (part.second - part.first) * (k + 1) / pieces;

            s = marquee.DrawLine (painter, getX (t0), getY (t0), getX (t1), getY (t1), s);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterOverlays::GetVisibleParts
//
//  The parts of the stretch from turn `a` to turn `b` inside the view: all
//  of it when the platter's center is inside, otherwise its overlap with the
//  turns between the view's corners, a turn either side included, so a view
//  across the index has a part on each side of it.
//
////////////////////////////////////////////////////////////////////////////////

PlatterOverlays::VisibleParts PlatterOverlays::GetVisibleParts (const PlatterPlacement & view, double a, double b) const
{
    VisibleParts  parts;
    double        low   = 0;
    double        high  = 0;
    bool          isNew = !m_hasTurns || !EqualRect (&m_turnsBounds, &m_view.m_boundsDip) || view.centerXPx != m_turnsView.centerXPx ||
                          view.centerYPx != m_turnsView.centerYPx || view.outerRadiusPx != m_turnsView.outerRadiusPx ||
                          view.rotation != m_turnsView.rotation || view.tilt != m_turnsView.tilt;



    //  The overlays request the parts of many stretches in one paint, all
    //  in the same view.
    if (isNew)
    {
        m_isTurnsPart = PlatterGeometry::GetVisibleTurns (view, m_view.m_boundsDip, m_turnsStart, m_turnsEnd);
        m_turnsView   = view;
        m_turnsBounds = m_view.m_boundsDip;
        m_hasTurns    = true;
    }

    if (!m_isTurnsPart)
    {
        parts.parts[parts.count++] = { a, b };
    }

    for (int k = -2; m_isTurnsPart && k <= 2; k++)
    {
        low  = std::max (a, m_turnsStart + k);
        high = std::min (b, m_turnsEnd + k);

        if (high > low)
        {
            parts.parts[parts.count++] = { low, high };
        }
    }

    return parts;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterOverlays::IsBandVisible
//
//  Whether any of the view lies between two radii of the platter.
//
////////////////////////////////////////////////////////////////////////////////

bool PlatterOverlays::IsBandVisible (const PlatterPlacement & view, double r0, double r1) const
{
    double  dx      = std::max ({ m_view.m_boundsDip.left - view.centerXPx, 0.0f, view.centerXPx - m_view.m_boundsDip.right });
    double  dy      = std::max ({ m_view.m_boundsDip.top - view.centerYPx, 0.0f, view.centerYPx - m_view.m_boundsDip.bottom });
    double  nearest = std::hypot (dx, dy);
    double  farX    = std::max (std::abs (m_view.m_boundsDip.left - view.centerXPx), std::abs (m_view.m_boundsDip.right - view.centerXPx));
    double  farY    = std::max (std::abs (m_view.m_boundsDip.top - view.centerYPx), std::abs (m_view.m_boundsDip.bottom - view.centerYPx));



    return view.tilt != 0.0f || (r1 >= nearest && r0 <= std::hypot (farX, farY));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterOverlays::IsPieceVisible
//
//  Whether the box around a short stretch of a ring, from its corners and
//  the middle of its outer edge, touches the view.
//
////////////////////////////////////////////////////////////////////////////////

bool PlatterOverlays::IsPieceVisible (const PlatterPlacement & view, double a, double b, double r0, double r1) const
{
    std::array<std::pair<double, double>, 5>  points = { { { a, r0 }, { a, r1 }, { b, r0 }, { b, r1 }, { (a + b) / 2, r1 } } };
    float                                     x      = 0;
    float                                     y      = 0;
    float                                     left   = FLT_MAX;
    float                                     top    = FLT_MAX;
    float                                     right  = -FLT_MAX;
    float                                     bottom = -FLT_MAX;



    for (const auto & [turn, r] : points)
    {
        PlatterGeometry::ProjectAt (view, turn, r, x, y);
        left   = std::min (left, x);
        top    = std::min (top, y);
        right  = std::max (right, x);
        bottom = std::max (bottom, y);
    }

    return right >= m_view.m_boundsDip.left - 1 && left <= m_view.m_boundsDip.right + 1 && bottom >= m_view.m_boundsDip.top - 1 && top <= m_view.m_boundsDip.bottom + 1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsIssue
//
//  A sector that is bad or unverified, or an error or warning finding.
//  Info findings are notes, not problems.
//
////////////////////////////////////////////////////////////////////////////////

static bool IsIssue (SectorState state)
{
    return state == SectorState::BadAddress || state == SectorState::BadData || state == SectorState::NoDataField || state == SectorState::Unverified;
}

static bool IsIssue (const Finding & finding)
{
    FindingSeverity  severity = FindingFormatter::GetSeverity (finding);



    return severity == FindingSeverity::Error || severity == FindingSeverity::Warning;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterOverlays::PaintIssues
//
//  The "Show issues" overlay: a box around each problem, red for a bad
//  sector or an error and yellow for an unverified sector or a warning. A
//  finding on a field of a boxed sector adds no second box, and a finding
//  with no field boxes its whole ring. The boxes don't move, so the active
//  issue's marquee, drawn after them, stands apart and on top. The red
//  boxes pulse.
//
////////////////////////////////////////////////////////////////////////////////

void PlatterOverlays::PaintIssues (IDxuiPainter & painter, const PlatterPlacement & view) const
{
    uint32_t       red    = m_view.m_context.palette.GetStateColor (SectorState::BadData);
    vector<Issue>  issues;



    if (InspectorMarquee::GetPart() == InspectorMarquee::Part::Band)
    {
        return;
    }

    GetIssues (issues);

    m_hasErrors = false;

    for (const Issue & issue : issues)
    {
        bool  isError = issue.argb == red;

        m_hasErrors = m_hasErrors || isError;
        OutlineIssue (painter, view, issue.quarterTrack, issue.start, issue.end, isError ? InspectorMarquee::GetPulse (red, InspectorMarquee::GetClockMs()) : issue.argb);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterOverlays::GetIssues
//
//  The issues the overlay boxes, each with its stretch of ring, its color
//  and its text: a bad or unverified sector with its fields' findings, then
//  each error or warning on a field no sector box covers. A finding with no
//  field covers its whole ring.
//
////////////////////////////////////////////////////////////////////////////////

void PlatterOverlays::GetIssues (vector<Issue> & outIssues) const
{
    const DiskInspectorPalette  & palette = m_view.m_context.palette;
    uint32_t                      red     = palette.GetStateColor (SectorState::BadData);
    uint32_t                      yellow  = palette.GetStateColor (SectorState::Unverified);



    outIssues.clear();

    for (int qt = 0; qt < static_cast<int> (PlatterRenderer::kRingCount); qt += DiskImage::kQuarterTracksPerWholeTrack)
    {
        const TrackAnalysis *  track = m_view.GetRingTrack (qt);
        vector<int>            boxed;

        if (track == nullptr || track->framed.cellCount == 0)
        {
            continue;
        }

        auto  turnAt = [&] (int field, bool isEnd)
        {
            const auto &  f = track->fields[static_cast<size_t> (field)];

            return TrackAnalyzer::GetAngle (*track, isEnd ? f.endCell : f.startCell);
        };

        for (const AnalyzedSector & s : track->sectors)
        {
            Issue  issue;

            if (!IsIssue (s.state) || s.addressField < 0)
            {
                continue;
            }

            issue.quarterTrack = qt;
            issue.start        = turnAt (s.addressField, false);
            issue.end          = turnAt (s.dataField >= 0 ? s.dataField : s.addressField, true);
            issue.argb         = (s.state == SectorState::Unverified) ? yellow : red;

            for (const Finding & f : track->findings)
            {
                if (IsIssue (f) && f.field >= 0 && (f.field == s.addressField || f.field == s.dataField))
                {
                    issue.text += (issue.text.empty() ? L"" : L"\n") + FindingFormatter::Format (f);
                }
            }

            if (issue.text.empty())
            {
                issue.text = (s.state == SectorState::Unverified) ? L"Unverified sector" : L"Bad sector";
            }

            outIssues.push_back (issue);
            boxed.push_back (s.addressField);
            boxed.push_back (s.dataField);
        }

        for (const Finding & f : track->findings)
        {
            Issue  issue;
            bool   hasField = f.field >= 0 && f.field < static_cast<int> (track->fields.size());

            if (!IsIssue (f) || std::find (boxed.begin(), boxed.end(), f.field) != boxed.end())
            {
                continue;
            }

            issue.quarterTrack = qt;
            issue.start        = hasField ? turnAt (f.field, false) : 0.0;
            issue.end          = hasField ? turnAt (f.field, true) : 1.0;
            issue.argb         = (FindingFormatter::GetSeverity (f) == FindingSeverity::Error) ? red : yellow;
            issue.text         = FindingFormatter::Format (f);

            outIssues.push_back (issue);
            boxed.push_back (f.field);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterOverlays::HasIssues
//
//  Whether GetIssues would return any issue: a bad or unverified sector, or
//  an error or warning finding, on any whole track analyzed so far.
//
////////////////////////////////////////////////////////////////////////////////

bool PlatterOverlays::HasIssues() const
{
    for (int qt = 0; qt < static_cast<int> (PlatterRenderer::kRingCount); qt += DiskImage::kQuarterTracksPerWholeTrack)
    {
        const TrackAnalysis *  track = m_view.GetRingTrack (qt);

        if (track == nullptr || track->framed.cellCount == 0)
        {
            continue;
        }

        for (const AnalyzedSector & s : track->sectors)
        {
            if (IsIssue (s.state) && s.addressField >= 0)
            {
                return true;
            }
        }

        for (const Finding & f : track->findings)
        {
            if (IsIssue (f))
            {
                return true;
            }
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterOverlays::OutlineIssue
//
//  A stretch of a ring boxed in one color over a dark edge, so the box is
//  plain on any bits, across the same band as the selection's mark.
//
////////////////////////////////////////////////////////////////////////////////

void PlatterOverlays::OutlineIssue (IDxuiPainter & painter, const PlatterPlacement & view, int quarterTrack, double start, double end, uint32_t argb) const
{
    float   thick  = m_view.m_scaler.ToPxf (s_kSelectOutlineDip);
    double  r0     = 0;
    double  r1     = 0;
    int     pieces = 0;
    auto    point  = [&] (double turn, double r, float & x, float & y) { PlatterGeometry::ProjectAt (view, turn, r, x, y); };



    GetMarkBand (view, quarterTrack, r0, r1);

    if (!IsBandVisible (view, r0, r1))
    {
        return;
    }

    end = (end <= start) ? end + 1.0 : end;

    for (float w : { thick + 2.0f, thick })
    {
        uint32_t  ink = (w > thick) ? s_kErrorEdgeArgb : argb;
        float     x0  = 0;
        float     y0  = 0;
        float     x1  = 0;
        float     y1  = 0;

        for (const std::pair<double, double> & part : GetVisibleParts (view, start, end))
        {
            pieces = std::clamp (static_cast<int> (std::ceil ((part.second - part.first) * s_kTwoPi * r1 / m_view.m_scaler.ToPxf (s_kMarqueeStepDip))), 1, s_kMaxPieces);

            for (int k = 0; k < pieces; k++)
            {
                double  a = part.first + (part.second - part.first) * k / pieces;
                double  b = part.first + (part.second - part.first) * (k + 1) / pieces;

                point (a, r1, x0, y0);
                point (b, r1, x1, y1);
                painter.DrawLine (x0, y0, x1, y1, w, ink);
                point (a, r0, x0, y0);
                point (b, r0, x1, y1);
                painter.DrawLine (x0, y0, x1, y1, w, ink);
            }
        }

        if (end - start < 1.0)
        {
            point (start, r0, x0, y0);
            point (start, r1, x1, y1);
            painter.DrawLine (x0, y0, x1, y1, w, ink);
            point (end, r0, x0, y0);
            point (end, r1, x1, y1);
            painter.DrawLine (x0, y0, x1, y1, w, ink);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterOverlays::PaintDiffs
//
//  The "Differences" overlay (FR-121): every ring is dimmed except where a
//  difference lies, so the differences are at full color and their
//  nibbles remain visible. Each quarter track's ring is lit by the
//  differences on that track. The selected track's ring uses its nibble-by-nibble
//  differences, so only the nibbles that differ are bright. A track only
//  one disk has, or a volume number that differs, results in a whole
//  ring that isn't dimmed. A difference is at least a few pixels wide at any zoom.
//
////////////////////////////////////////////////////////////////////////////////

void PlatterOverlays::PaintDiffs (IDxuiPainter & painter, const PlatterPlacement & view)
{
    static constexpr uint32_t  kDim = 0xCC000000u;



    std::array<vector<std::pair<double, double>>, PlatterRenderer::kRingCount>  arcs;
    const vector<Difference>                                                  * nibbleDiffs = m_view.m_context.nibbleDiffs;
    int                                                                         selected    = m_view.m_context.model->GetQuarterTrack();
    vector<const Difference *>                                                  shown;
    int                                                                         qt          = 0;
    int                                                                         last        = 0;
    double                                                                      at          = 0;
    double                                                                      outer       = 0;
    double                                                                      inner       = 0;



    for (const Difference & d : m_view.m_context.comparison->differences)
    {
        if (nibbleDiffs == nullptr || d.quarterTrack != selected)
        {
            shown.push_back (&d);
        }
    }

    if (nibbleDiffs != nullptr)
    {
        for (const Difference & d : *nibbleDiffs)
        {
            shown.push_back (&d);
        }
    }

    for (const Difference * pd : shown)
    {
        const Difference &     d     = *pd;
        const TrackAnalysis *  track = (d.quarterTrack >= 0) ? m_view.GetRingTrack (d.quarterTrack) : nullptr;
        double                 a     = 0;
        double                 b     = 1;
        int                    ring  = d.quarterTrack;
        double                 minW  = 0;

        if (ring < 0 || ring >= static_cast<int> (PlatterRenderer::kRingCount))
        {
            continue;
        }

        minW = s_kMinDiffPx / std::max (1.0, 2.0 * std::numbers::pi * PlatterGeometry::GetRingOuter (ring) * view.outerRadiusPx);

        if (track != nullptr && !track->framed.nibbles.empty())
        {
            GetDiffTurns (d, m_view.m_context.isSecondImage, *track, m_view.GetRingTurns (m_view.m_context.analysis->entries[d.quarterTrack].slot, *track), a, b);
        }

        b = std::max (b, a + minW);

        if (b > 1.0)
        {
            arcs[ring].push_back ({ 0.0, b - 1.0 });
            b = 1.0;
        }

        arcs[ring].push_back ({ a, b });
    }

    for (std::vector<std::pair<double, double>> & ring : arcs)
    {
        std::sort (ring.begin(), ring.end());
    }

    //  Each quarter track's ring is lit only where that track's differences lie.
    //  A run of rings lit in the same places, most often nowhere, is dimmed
    //  as one band, with no seams between its rings.
    for (qt = 0; qt < static_cast<int> (PlatterRenderer::kRingCount); qt = last + 1)
    {
        for (last = qt; last + 1 < static_cast<int> (PlatterRenderer::kRingCount) && arcs[last + 1] == arcs[qt]; last++)
        {
        }

        outer = PlatterGeometry::GetRingOuter (qt) * view.outerRadiusPx;
        inner = PlatterGeometry::GetRingOuter (last + 1) * view.outerRadiusPx;
        at    = 0.0;

        for (const auto & [a, b] : arcs[qt])
        {
            if (a > at)
            {
                ShadeRingArc (painter, view, at, a, inner, outer, kDim);
            }

            at = std::max (at, b);
        }

        if (at < 1.0)
        {
            ShadeRingArc (painter, view, at, 1.0, inner, outer, kDim);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterOverlays::PaintHits
//
//  Each find hit (FR-056) as a stretch of its ring, across the whole track
//  for a whole track as the Differences overlay marks it, with a dark edge
//  so it contrasts with the ring's own colors. A stretch is at least a
//  few pixels long, so a hit is visible at fit, and once it is long on
//  screen it is translucent, so the nibbles under it remain visible. Hits closer
//  together than that are joined, and every edge is drawn before any fill.
//
////////////////////////////////////////////////////////////////////////////////

void PlatterOverlays::PaintHits (IDxuiPainter & painter, const PlatterPlacement & view)
{
    struct Stretch
    {
        double  a     = 0;
        double  b     = 0;
        double  inner = 0;
        double  outer = 0;
    };

    uint32_t         fill      = m_view.m_context.palette.colors.findHit;
    uint32_t         edge      = DiskInspectorPalette::GetTextColorOn (fill);
    double           edgePx    = m_view.m_scaler.ToPxf (s_kHitEdgeDip);
    double           minPx     = m_view.m_scaler.ToPxf (s_kMinHitDip);
    vector<Stretch>  stretches;
    int              qt        = 0;
    int              slot      = 0;
    int              span      = 0;
    int              size      = 0;
    double           outer     = 0;
    double           inner     = 0;
    double           minTurn   = 0;
    double           a         = 0;
    double           b         = 0;



    for (const auto & [track, marks] : m_view.m_context.findMarks->GetTracks())
    {
        qt   = marks.quarterTrack;
        slot = (qt >= 0) ? m_view.m_context.analysis->entries[qt].slot : -1;

        //  Hits on a record analyzed again since the search are listed in the
        //  Find results tab, marked out of date, but not drawn on the platter.
        if (slot < 0 || m_view.m_context.analysis->tracks[slot].get() != track)
        {
            continue;
        }

        size = static_cast<int> (track->framed.nibbles.size());

        if (size == 0)
        {
            continue;
        }

        const PlatterView::RingTurns &  turns = m_view.GetRingTurns (slot, *track);

        span    = (qt % DiskImage::kQuarterTracksPerWholeTrack == 0) ? DiskImage::kQuarterTracksPerWholeTrack : 1;
        outer   = PlatterGeometry::GetRingOuter (qt) * view.outerRadiusPx;
        inner   = PlatterGeometry::GetRingOuter (std::min (qt + span, static_cast<int> (PlatterRenderer::kRingCount))) * view.outerRadiusPx;
        minTurn = minPx / (s_kTwoPi * std::max (outer, 1.0));

        for (const FindMarks::Run & run : marks.nibbles)
        {
            a = turns.nibbles[static_cast<size_t> (run.first % size)];
            b = turns.nibbles[static_cast<size_t> ((run.first + run.count) % size)];
            b = std::max ((b > a) ? b : b + 1.0, a + minTurn);

            if (!stretches.empty() && stretches.back().outer == outer && a <= stretches.back().b + minTurn)
            {
                stretches.back().b = std::max (stretches.back().b, b);
            }
            else
            {
                stretches.push_back ({ a, b, inner, outer });
            }
        }
    }

    auto  isLong = [&] (const Stretch & s) { return (s.b - s.a) * s_kTwoPi * s.outer > m_view.m_scaler.ToPxf (s_kHitSolidDip); };

    //  Under a translucent stretch the edge is only a frame, which the fill
    //  does not cover.
    for (const Stretch & s : stretches)
    {
        double  t = edgePx / (s_kTwoPi * s.outer);

        if (isLong (s))
        {
            ShadeRingArc (painter, view, s.a - t, s.b + t, s.outer,          s.outer + edgePx, edge);
            ShadeRingArc (painter, view, s.a - t, s.b + t, s.inner - edgePx, s.inner,          edge);
            ShadeRingArc (painter, view, s.a - t, s.a,     s.inner,          s.outer,          edge);
            ShadeRingArc (painter, view, s.b,     s.b + t, s.inner,          s.outer,          edge);
        }
        else
        {
            ShadeRingArc (painter, view, s.a - t, s.b + t, s.inner - edgePx, s.outer + edgePx, edge);
        }
    }

    for (const Stretch & s : stretches)
    {
        ShadeRingArc (painter, view, s.a, s.b, s.inner, s.outer, isLong (s) ? (fill & 0x00FFFFFFu) | s_kHitAlpha : fill);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterOverlays::GetDiffTurns
//
//  Where a difference starts and ends on its image's ring, as turns: its
//  changed bits, or its nibbles where the bits were not compared,
//  its sector from the address field to the end of the data field, or its
//  cells; the whole ring for a difference about the whole track.
//
////////////////////////////////////////////////////////////////////////////////

void PlatterOverlays::GetDiffTurns (const Difference & difference, bool isSecondImage, const TrackAnalysis & track, const PlatterView::RingTurns & turns, double & outA, double & outB)
{
    const Difference &  d          = difference;
    size_t              last       = turns.nibbles.size() - 1;
    size_t              lastC      = turns.cells.empty() ? 0 : turns.cells.size() - 1;
    int                 first      = -1;
    int                 end        = -1;
    int                 bit        = isSecondImage ? d.firstBitB    : d.firstBitA;
    int                 bits       = isSecondImage ? d.bitCountB    : d.bitCountA;
    int                 nibble     = isSecondImage ? d.firstNibbleB : d.firstNibbleA;
    int                 nibbles    = isSecondImage ? d.nibbleCountB : d.nibbleCountA;



    outA = 0;
    outB = 1;

    if (d.kind == DifferenceKind::Nibbles && d.bitsChanged > 0 && bit >= 0 && !turns.cells.empty())
    {
        outA = turns.cells[std::min<size_t> (static_cast<size_t> (bit), lastC)];
        outB = turns.cells[std::min<size_t> (static_cast<size_t> (bit + bits), lastC)];
    }
    else if (d.kind == DifferenceKind::Nibbles && nibble >= 0)
    {
        outA = turns.nibbles[std::min<size_t> (static_cast<size_t> (nibble), last)];
        outB = turns.nibbles[std::min<size_t> (static_cast<size_t> (nibble + nibbles), last)];
    }
    else if (d.kind == DifferenceKind::Timing && !turns.cells.empty())
    {
        outA = turns.cells[std::min<size_t> (d.cell, lastC)];
        outB = turns.cells[std::min<size_t> (static_cast<size_t> (d.cell) + static_cast<size_t> (d.count), lastC)];
    }
    else if (d.sector >= 0)
    {
        for (const AnalyzedSector & s : track.sectors)
        {
            if (first < 0 && s.sector == d.sector)
            {
                first = (s.addressField >= 0) ? track.fields[s.addressField].firstNibble : track.fields[s.dataField].firstNibble;
                end   = (s.dataField >= 0) ? track.fields[s.dataField].firstNibble + track.fields[s.dataField].nibbleCount
                                           : track.fields[s.addressField].firstNibble + track.fields[s.addressField].nibbleCount;
            }
        }

        if (first >= 0)
        {
            outA = turns.nibbles[std::min<size_t> (static_cast<size_t> (first), last)];
            outB = turns.nibbles[std::min<size_t> (static_cast<size_t> (end), last)];
        }
        else if (!turns.cells.empty())
        {
            outA = turns.cells[std::min<size_t> (d.cell, lastC)];
            outB = outA;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterOverlays::ShadeRingArc
//
//  A stretch of a ring filled between two turns, over only the parts in
//  view, in quadrilaterals short enough that each chord lies close to its
//  arc.
//
////////////////////////////////////////////////////////////////////////////////

void PlatterOverlays::ShadeRingArc (IDxuiPainter & painter, const PlatterPlacement & view, double a, double b, double r0, double r1, uint32_t argb) const
{
    int  pieces = 0;



    if (!IsBandVisible (view, r0, r1))
    {
        return;
    }

    for (const std::pair<double, double> & part : GetVisibleParts (view, a, b))
    {
        pieces = std::clamp (std::max (static_cast<int> (std::ceil ((part.second - part.first) * s_kPiecesPerTurn)),
                                       static_cast<int> (std::ceil ((part.second - part.first) * s_kTwoPi * r1 / m_view.m_scaler.ToPxf (s_kShadeStepDip)))), 1, s_kMaxPieces);

        for (int k = 0; k < pieces; k++)
        {
            double  pa = part.first + (part.second - part.first) * k / pieces;
            double  pb = part.first + (part.second - part.first) * (k + 1) / pieces;

            //  A piece whose box misses the view is not built: the view's
            //  turns cover the whole ring while the platter's center is in
            //  view, though much of the ring may lie past the view's edges.
            //  Pieces abut on hard edges, so a translucent fill has no seams.
            if (IsPieceVisible (view, pa, pb, r0, r1))
            {
                m_view.ShadeArc (painter, view, pa, pb, r0, r1, argb, (k > 0 ? 1 : 0) | (k < pieces - 1 ? 2 : 0));
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterOverlays::ShadeTrackField
//
//  A stretch of a recording's ring at full strength, fading over the rings
//  toward the half tracks either side. Rings too thin to draw separately are
//  one band at the fade's mean strength, which can't beat against the pixels.
//
////////////////////////////////////////////////////////////////////////////////

void PlatterOverlays::ShadeTrackField (IDxuiPainter & painter, const PlatterPlacement & view, double a, double b, int ring, uint32_t argb) const
{
    static constexpr std::array<float, 3>  kShares = { 0.25f, 1.0f, 0.25f };
    static constexpr float                 kMean   = (0.25f + 1.0f + 0.25f) / 3.0f;



    double    width = PlatterGeometry::GetRingWidth() * view.outerRadiusPx;
    uint32_t  rgb   = argb & 0x00FFFFFFu;
    float     alpha = static_cast<float> (argb >> 24);
    int       first = std::max (ring - 1, 0);
    int       end   = std::min (ring + 2, static_cast<int> (PlatterRenderer::kRingCount));



    if (width < m_view.m_scaler.ToPxf (s_kThinRingDip))
    {
        ShadeRingArc (painter, view, a, b, PlatterGeometry::GetRingOuter (end) * view.outerRadiusPx, PlatterGeometry::GetRingOuter (first) * view.outerRadiusPx,
                      rgb | (static_cast<uint32_t> (alpha * kMean) << 24));
    }
    else
    {
        for (int r = first; r < end; r++)
        {
            ShadeRingArc (painter, view, a, b, PlatterGeometry::GetRingOuter (r + 1) * view.outerRadiusPx, PlatterGeometry::GetRingOuter (r) * view.outerRadiusPx,
                          rgb | (static_cast<uint32_t> (alpha * kShares[static_cast<size_t> (r - ring + 1)]) << 24));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterOverlays::PaintAlignment
//
//  The "Alignment" overlay (FR-031): on each whole track, a dot where sector
//  0's address field starts and another where the longest sync run starts,
//  so their angles line up, or not, from track to track.
//
////////////////////////////////////////////////////////////////////////////////

void PlatterOverlays::PaintAlignment (IDxuiPainter & painter, const IDxuiTheme & theme, const PlatterPlacement & view)
{
    float                  dot   = m_view.m_scaler.ToPxf (s_kAlignmentDotDip);
    int                    qt    = 0;
    const TrackAnalysis *  track = nullptr;
    double                 r     = 0;
    float                  x     = 0.0f;
    float                  y     = 0.0f;



    for (qt = 0; qt < PlatterRenderer::kRingCount; qt += DiskImage::kQuarterTracksPerWholeTrack)
    {
        int  slot = m_view.m_context.analysis->entries[qt].slot;

        track = (slot >= 0 && slot < static_cast<int> (m_view.m_context.analysis->tracks.size())) ? m_view.m_context.analysis->tracks[slot].get() : nullptr;

        if (track == nullptr)
        {
            continue;
        }

        r = PlatterGeometry::GetRingMiddle (qt) * view.outerRadiusPx;

        if (track->measurements.longestSync.count > 0)
        {
            PlatterGeometry::ProjectAt (view, TrackAnalyzer::GetAngle (*track, track->measurements.longestSync.startCell), r, x, y);
            painter.FillCircle (x, y, dot, theme.ForegroundMuted());
        }

        if (track->measurements.sector0Angle >= 0)
        {
            PlatterGeometry::ProjectAt (view, track->measurements.sector0Angle, r, x, y);
            painter.FillCircle (x, y, dot, theme.Accent());
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterOverlays::PaintAccess
//
//  The "Reads", "Writes" or "Scans" overlay (FR-031, FR-161), as a heat
//  map: each sector the guest read, wrote or scanned since the disk was
//  inserted, as an arc over its fields in the kind's color, and each quarter
//  track with no sectors that was read or written as a band over its whole
//  ring. Sectors and bands have separate scales, as they count different things.
//
////////////////////////////////////////////////////////////////////////////////

void PlatterOverlays::PaintAccess (IDxuiPainter & painter, const PlatterPlacement & view, AccessKind kind) const
{
    const DriveHeadState           & drive    = *m_view.m_context.drive;
    const DiskInspectorColors      & colors   = m_view.m_context.palette.colors;
    const DiskAnalysis             & analysis = *m_view.m_context.analysis;
    uint32_t                         rgb      = ((kind == AccessKind::Writes) ? colors.headWriting : (kind == AccessKind::Scans) ? colors.headScanning : colors.headReading) & 0x00FFFFFFu;
    uint32_t                         most     = 1;
    uint32_t                         mostBand = 1;
    static const vector<CellSpan>    s_kNone;
    vector<vector<uint32_t>>         counts (analysis.tracks.size());
    auto                             getBand  = [&] (int qt) -> uint32_t
    {
        const TrackAnalysis *  track = m_view.GetRingTrack (qt);
        int                    slot  = analysis.entries[static_cast<size_t> (qt)].slot;
        uint32_t               band  = 0;

        //  A track with sectors is marked sector by sector; only one without
        //  them falls back to its whole ring.
        if (track == nullptr || track->sectors.empty())
        {
            band = (kind == AccessKind::Reads) ? drive.nibblesTaken[static_cast<size_t> (qt)]
                 : (kind == AccessKind::Writes && slot >= 0 && slot < static_cast<int> (drive.recordWriteCounts.size())) ? static_cast<uint32_t> (drive.recordWriteCounts[static_cast<size_t> (slot)]) : 0;
        }

        return band;
    };



    //  The quarter tracks that share a record share its counts, so a sector
    //  is marked once, on the recording's center ring, wherever the head was.
    for (int qt = 0; qt < PlatterRenderer::kRingCount; qt++)
    {
        const TrackAnalysis *     track = m_view.GetRingTrack (qt);
        const vector<CellSpan> &  spans = (drive.access != nullptr) ? GetSpans (*drive.access, kind)[static_cast<size_t> (qt)] : s_kNone;
        int                       slot  = analysis.entries[static_cast<size_t> (qt)].slot;
        vector<uint32_t>          ring;

        if (track != nullptr && !track->sectors.empty() && !spans.empty())
        {
            ring = SectorAccess::Count (kind, *track, spans);
            counts[static_cast<size_t> (slot)].resize (ring.size(), 0);

            for (size_t s = 0; s < ring.size(); s++)
            {
                counts[static_cast<size_t> (slot)][s] += ring[s];
            }
        }
    }

    for (const vector<uint32_t> & slotCounts : counts)
    {
        for (uint32_t count : slotCounts)
        {
            most = std::max (most, count);
        }
    }

    for (int qt = 0; qt < PlatterRenderer::kRingCount; qt++)
    {
        mostBand = std::max (mostBand, getBand (qt));
    }

    for (int qt = 0; qt < PlatterRenderer::kRingCount; qt++)
    {
        const TrackAnalysis *  track   = m_view.GetRingTrack (qt);
        int                    slot    = analysis.entries[static_cast<size_t> (qt)].slot;
        uint32_t               band    = getBand (qt);

        for (size_t s = 0; slot >= 0 && track != nullptr && !PlatterCells::IsEchoRing (analysis.copy->playedSlot, qt) && s < counts[static_cast<size_t> (slot)].size(); s++)
        {
            const AnalyzedSector &  sector = track->sectors[s];
            int                     firstF = (kind == AccessKind::Reads && sector.dataField >= 0) ? sector.dataField : sector.addressField;
            int                     lastF  = (kind == AccessKind::Scans || sector.dataField < 0) ? sector.addressField : sector.dataField;
            double                  a      = TrackAnalyzer::GetAngle (*track, track->fields[static_cast<size_t> (firstF)].startCell);
            double                  b      = TrackAnalyzer::GetAngle (*track, track->fields[static_cast<size_t> (lastF)].endCell);
            uint32_t                count  = counts[static_cast<size_t> (slot)][s];

            if (count > 0)
            {
                ShadeTrackField (painter, view, a, (b >= a) ? b : b + 1.0, qt, GetHeatColor (rgb, count, most));
            }
        }

        if (band > 0)
        {
            ShadeTrackField (painter, view, 0.0, 1.0, qt, GetHeatColor (rgb, band, mostBand));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterOverlays::DimForAccess
//
//  While "Reads", "Writes" or "Scans" is on, the tracks are dimmed so the
//  shaded sectors are plain against them. Each whole track's band in view is
//  shaded separately, as the file highlight dims its bands.
//
////////////////////////////////////////////////////////////////////////////////

void PlatterOverlays::DimForAccess (IDxuiPainter & painter, const PlatterPlacement & view) const
{
    uint32_t  dim   = (m_view.m_context.palette.background & 0x00FFFFFFu) | s_kAccessDimAlpha;
    double    outer = 0;
    double    inner = 0;



    for (int t = 0; t * DiskImage::kQuarterTracksPerWholeTrack < PlatterRenderer::kRingCount; t++)
    {
        outer = PlatterGeometry::GetRingOuter (std::max (t * DiskImage::kQuarterTracksPerWholeTrack - DiskImage::kQuarterTracksPerWholeTrack / 2, 0)) * view.outerRadiusPx;
        inner = PlatterGeometry::GetRingOuter (std::min ((t + 1) * DiskImage::kQuarterTracksPerWholeTrack - DiskImage::kQuarterTracksPerWholeTrack / 2, static_cast<int> (PlatterRenderer::kRingCount))) * view.outerRadiusPx;

        if (IsBandVisible (view, inner, outer))
        {
            ShadeRingArc (painter, view, 0.0, 1.0, inner, outer, dim);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterOverlays::GetHeatColor
//
//  A count's color on a log scale over the s_kHeatDecades below the most on the
//  disk: faint at the bottom of the scale and below it, and nearly opaque and
//  lightened toward white at the top. The head passes over a track with a read
//  or two, so a scale down to the least would squeeze every real count together.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t PlatterOverlays::GetHeatColor (uint32_t rgb, uint32_t count, uint32_t most)
{
    double    t     = 1.0 + std::log10 (static_cast<double> (std::max (count, 1u)) / std::max (most, 1u)) / s_kHeatDecades;
    uint32_t  alpha = 0;
    uint32_t  color = 0;



    t     = std::clamp (t, 0.0, 1.0);
    alpha = s_kHeatMinAlpha + static_cast<uint32_t> (t * (s_kHeatMaxAlpha - s_kHeatMinAlpha));
    color = DxuiColor::Lerp (rgb | 0xFF000000u, 0xFFFFFFFFu, static_cast<float> (std::max (t * 2.0 - 1.0, 0.0)) * s_kHeatWhiteShare);

    return (color & 0x00FFFFFFu) | (alpha << 24);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterOverlays::GetSpans
//
////////////////////////////////////////////////////////////////////////////////

const DiskAccessLog::Spans & PlatterOverlays::GetSpans (const DriveAccess & access, AccessKind kind)
{
    return (kind == AccessKind::Writes) ? access.writes : (kind == AccessKind::Scans) ? access.scans : access.reads;
}
