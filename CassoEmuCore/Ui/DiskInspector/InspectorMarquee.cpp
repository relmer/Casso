#include "Pch.h"

#include "Ui/DiskInspector/InspectorMarquee.h"





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorMarquee::InspectorMarquee
//
//  The dashes march a pixel every kStepMs, a dash pair every two dashes'
//  worth of steps, which reads as motion without flicker.
//
////////////////////////////////////////////////////////////////////////////////

InspectorMarquee::InspectorMarquee (const DiskInspectorPalette & palette, float dashPx, float thicknessPx, int64_t nowMs) :
    m_dashPx      (std::max (dashPx, 1.0f)),
    m_thicknessPx (thicknessPx),
    m_colorA      (palette.colors.selection),
    m_colorB      (DiskInspectorPalette::GetTextColorOn (palette.colors.selection))
{
    m_phasePx = static_cast<float> ((nowMs / kStepMs) % static_cast<int64_t> (std::ceil (m_dashPx * 2.0f)));
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorMarquee::DrawLine
//
//  Only the part of the line inside the cull rectangle gets dashes, so a
//  line far longer than the view, such as one step of an arc when zoomed
//  far in, draws a view's worth of them. The pattern stays in phase with the whole line.
//
////////////////////////////////////////////////////////////////////////////////

float InspectorMarquee::DrawLine (IDxuiPainter & painter, float x0, float y0, float x1, float y1, float startPx) const
{
    double  length = std::hypot ((double) x1 - x0, (double) y1 - y0);
    double  first  = 0.0;
    double  last   = 1.0;
    double  s      = 0.0;
    double  next   = 0.0;
    double  k      = 0.0;
    float   pad    = m_thicknessPx + 1.0f;



    if (m_isCulled)
    {
        ClipToCull (x0, y0, x1, y1, pad, first, last);
    }

    s = startPx + first * length;

    while (length > 0.0 && first < last && s < startPx + last * length)
    {
        k    = std::floor ((s + m_phasePx) / m_dashPx);
        next = std::min ((k + 1.0) * m_dashPx - m_phasePx, startPx + last * length);

        painter.DrawLine ((float) (x0 + (x1 - x0) * (s - startPx) / length),    (float) (y0 + (y1 - y0) * (s - startPx) / length),
                          (float) (x0 + (x1 - x0) * (next - startPx) / length), (float) (y0 + (y1 - y0) * (next - startPx) / length),
                          m_thicknessPx, (std::abs (static_cast<int64_t> (k)) % 2 == 0) ? m_colorA : m_colorB);
        s = next;
    }

    return startPx + (float) length;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorMarquee::ClipToCull
//
//  Narrows [ioFirst, ioLast], fractions of the line from (x0, y0), to the
//  part inside the cull rectangle grown by `pad`; ioFirst ends past ioLast
//  when no part is inside.
//
////////////////////////////////////////////////////////////////////////////////

void InspectorMarquee::ClipToCull (float x0, float y0, float x1, float y1, float pad, double & ioFirst, double & ioLast) const
{
    double  dx       = (double) x1 - x0;
    double  dy       = (double) y1 - y0;
    double  deltas[] = { -dx, dx, -dy, dy };
    double  room[]   = { x0 - (m_cull.left - pad), (m_cull.right + pad) - x0, y0 - (m_cull.top - pad), (m_cull.bottom + pad) - y0 };



    for (int side = 0; side < 4; side++)
    {
        if (deltas[side] == 0.0)
        {
            ioLast = room[side] < 0.0 ? -1.0 : ioLast;
        }
        else if (deltas[side] < 0.0)
        {
            ioFirst = std::max (ioFirst, room[side] / deltas[side]);
        }
        else
        {
            ioLast = std::min (ioLast, room[side] / deltas[side]);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorMarquee::GetPulse
//
//  Up to half way to white at the middle of each pulse.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t InspectorMarquee::GetPulse (uint32_t argb, double nowMs)
{
    double  stepped = static_cast<double> (GetPulseStep (nowMs) * kPulseStepMs);
    double  phase   = std::fmod (stepped, static_cast<double> (kPulseMs)) / kPulseMs;
    float   t       = static_cast<float> (0.25 * (1.0 - std::cos (phase * 2.0 * std::numbers::pi)));



    return DxuiColor::Mix (argb | 0xFF000000u, 0xFFFFFFFFu, t);
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorMarquee::Dim
//
////////////////////////////////////////////////////////////////////////////////

uint32_t InspectorMarquee::Dim (const DiskInspectorPalette & palette, uint32_t argb)
{
    return DxuiColor::Lerp (argb, palette.background, 0.5f);
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorMarquee::GetShimmer
//
//  A band of light on a faint glow. A point's place along the object's
//  diagonal is (x + y) from the top left of the object's box; the band's
//  center sweeps from before the box's top left corner to past its bottom
//  right one, at 45 degrees, in kSweepMs whatever the box's size.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t InspectorMarquee::GetShimmer (double nowMs, float xPx, float yPx, const RECT & boxPx)
{
    double  place = (xPx - boxPx.left) + (yPx - boxPx.top);
    double  alpha = kShimmerPeakAlpha * (kShimmerGlowShare + (1.0 - kShimmerGlowShare) * GetBand (place - GetBandCenter (nowMs, boxPx), boxPx));



    return (static_cast<uint32_t> (std::clamp (alpha, 0.0, 255.0)) << 24) | 0x00FFFFFFu;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorMarquee::GetShimmerBand
//
////////////////////////////////////////////////////////////////////////////////

uint32_t InspectorMarquee::GetShimmerBand (double nowMs, float xPx, float yPx, const RECT & boxPx)
{
    double  place = (xPx - boxPx.left) + (yPx - boxPx.top);
    double  alpha = kShimmerPeakAlpha * (1.0 - kShimmerGlowShare) * GetBand (place - GetBandCenter (nowMs, boxPx), boxPx);



    return (static_cast<uint32_t> (std::clamp (alpha, 0.0, 255.0)) << 24) | 0x00FFFFFFu;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorMarquee::GetBandPx
//
//  The band's width along (x + y): a share of the box's shorter side, so the
//  band crosses a thin object as a narrow stripe at 45 degrees and a large
//  one as a broad sheen, within limits.
//
////////////////////////////////////////////////////////////////////////////////

double InspectorMarquee::GetBandPx (const RECT & boxPx)
{
    double  shorter = std::min (boxPx.right - boxPx.left, boxPx.bottom - boxPx.top);



    return std::clamp (kShimmerBandShare * shorter, kShimmerMinBandPx, kShimmerMaxBandPx);
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorMarquee::GetBandCenter
//
//  Where the band's center is along the box's diagonal, in pixels of
//  (x + y) from its top left; between sweeps, far enough past the box's
//  bottom right that none of the band touches it.
//
////////////////////////////////////////////////////////////////////////////////

double InspectorMarquee::GetBandCenter (double nowMs, const RECT & boxPx)
{
    double  span    = std::max (1.0, static_cast<double> ((boxPx.right - boxPx.left) + (boxPx.bottom - boxPx.top)));
    double  overrun = kShimmerReach * GetBandPx (boxPx);
    double  t       = std::fmod (nowMs, static_cast<double> (kSweepMs + kRestMs));



    return (t < kSweepMs) ? t / kSweepMs * (span + 2 * overrun) - overrun : span + 4 * overrun;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorMarquee::GetSweepWeight
//
////////////////////////////////////////////////////////////////////////////////

double InspectorMarquee::GetSweepWeight (double nowMs)
{
    double  t = std::fmod (nowMs, static_cast<double> (kSweepMs + kRestMs));



    return (t < kSweepMs) ? std::clamp (std::min (t, kSweepMs - t) / kFadeMs, 0.0, 1.0) : 0.0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorMarquee::GetBand
//
//  The band's strength at a distance from its center along the diagonal:
//  1 at the center, falling off as a bell curve as wide as the box's band.
//
////////////////////////////////////////////////////////////////////////////////

double InspectorMarquee::GetBand (double distance, const RECT & boxPx)
{
    return std::exp (-std::pow (distance / GetBandPx (boxPx), 2.0));
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorMarquee::IsCovered
//
////////////////////////////////////////////////////////////////////////////////

bool InspectorMarquee::IsCovered (const RECT & rectPx)
{
    RECT  meet      = {};
    bool  isCovered = false;



    for (const RECT & cover : s_covers)
    {
        isCovered = isCovered || IntersectRect (&meet, &cover, &rectPx) != FALSE;
    }

    return isCovered;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorMarquee::PaintShimmer
//
//  The shimmer over a rectangle of an object whose box is given: the glow
//  across the rectangle, then the band as diagonal stripes along (x + y),
//  each its part of the bell curve, clipped to the rectangle.
//
////////////////////////////////////////////////////////////////////////////////

void InspectorMarquee::PaintShimmer (IDxuiPainter & painter, float x, float y, float w, float h, double nowMs, const RECT & boxPx)
{
    double    bandPx   = GetBandPx (boxPx);
    double    stripePx = std::clamp (bandPx / 12.0, 1.0, 4.0);
    double    center   = GetBandCenter (nowMs, boxPx) + boxPx.left + boxPx.top;
    double    reach    = kShimmerReach * bandPx;
    double    alpha    = 0;
    RECT      prior    = {};
    RECT      box      = { static_cast<LONG> (std::floor (x)), static_cast<LONG> (std::floor (y)), static_cast<LONG> (std::ceil (x + w)), static_cast<LONG> (std::ceil (y + h)) };
    RECT      clip     = box;
    bool      hasPrior = painter.GetClipRect (prior);
    bool      isShown  = !hasPrior || IntersectRect (&clip, &box, &prior) != FALSE;
    uint32_t  white    = 0x00FFFFFFu;
    Part      part     = GetPart();
    double    scale    = (part == Part::Band) ? GetBandAloneScale() : 1.0;



    if (part == Part::Band && IsCovered (box))
    {
        return;
    }

    if (part != Part::Band)
    {
        painter.FillRect (x, y, w, h, (static_cast<uint32_t> (kShimmerPeakAlpha * kShimmerGlowShare) << 24) | white);
    }

    //  Only the stripes that cross the rectangle: x + y runs from x + y at
    //  its top left to (x + w) + (y + h) at its bottom right.
    if (part != Part::Glow && isShown && center + reach > x + y && center - reach < x + w + y + h)
    {
        painter.SetClipRect (&clip);

        for (double k = center - reach; k < center + reach; k += stripePx)
        {
            alpha = kShimmerPeakAlpha * (1.0 - kShimmerGlowShare) * scale * GetBand (k + stripePx / 2 - center, boxPx);

            painter.FillConvexQuad (static_cast<float> (k - y),                 y,
                                    static_cast<float> (k + stripePx - y),      y,
                                    static_cast<float> (k + stripePx - y - h),  y + h,
                                    static_cast<float> (k - y - h),             y + h,
                                    (static_cast<uint32_t> (std::clamp (alpha, 0.0, 255.0)) << 24) | white);
        }

        painter.SetClipRect (hasPrior ? &prior : nullptr);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorMarquee::GetFileSpans
//
//  The track's sectors in the order they pass the head, each from its first
//  field's first nibble to its last field's end; a sector of the file that
//  directly follows another of the file's sectors extends that one's stretch
//  rather than starting its own, around the index too.
//
////////////////////////////////////////////////////////////////////////////////

vector<InspectorMarquee::Span> InspectorMarquee::GetFileSpans (const TrackAnalysis & track, const vector<double> & nibbleTurns, const FileMap & map, int wholeTrack,
                                                                int file)
{
    struct Placed
    {
        int   first  = 0;
        int   end    = 0;
        bool  isMine = false;
    };

    int             count  = static_cast<int> (track.framed.nibbles.size());
    int             cell   = -1;
    int             half   = 0;
    double          shift  = 0;
    vector<Placed>  placed;
    vector<Span>    spans;

    auto  turnAt = [&] (int nibble) { return nibbleTurns[nibble % count] + (nibble / count); };



    for (const AnalyzedSector & sector : (count > 0 && nibbleTurns.size() > static_cast<size_t> (count)) ? track.sectors : vector<AnalyzedSector>())
    {
        int  head = (sector.addressField >= 0) ? sector.addressField : sector.dataField;
        int  tail = (sector.dataField >= 0) ? sector.dataField : sector.addressField;

        if (head < 0)
        {
            continue;
        }

        cell = (sector.dataField >= 0) ? map.GetCellOf (wholeTrack, sector.sector, half) : -1;

        Placed  p { track.fields[head].firstNibble, track.fields[tail].firstNibble + track.fields[tail].nibbleCount,
                    cell >= 0 && std::find (map.cells[cell].owners.begin(), map.cells[cell].owners.end(), file) != map.cells[cell].owners.end() };

        p.end = (p.end < p.first) ? p.end + count : p.end;
        placed.push_back (p);
    }

    std::sort (placed.begin(), placed.end(), [] (const Placed & x, const Placed & y) { return x.first < y.first; });

    for (size_t i = 0; i < placed.size(); i++)
    {
        if (!placed[i].isMine)
        {
            continue;
        }

        if (i > 0 && placed[i - 1].isMine && !spans.empty())
        {
            spans.back().b = turnAt (placed[i].end);
        }
        else
        {
            spans.push_back ({ turnAt (placed[i].first), turnAt (placed[i].end) });
        }
    }

    //  The last sector around the track joins the first when both are the
    //  file's.
    if (spans.size() > 1 && placed.front().isMine && placed.back().isMine)
    {
        spans.back().b = spans.front().b + 1.0;
        spans.erase (spans.begin());
    }

    for (Span & span : spans)
    {
        shift   = std::floor (span.a);
        span.a -= shift;
        span.b -= shift;
    }

    return spans;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorMarquee::GetClockMs
//
////////////////////////////////////////////////////////////////////////////////

double InspectorMarquee::GetClockMs()
{
    if (s_frozenClockMs >= 0.0)
    {
        return s_frozenClockMs;
    }

    return std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now().time_since_epoch()).count();
}