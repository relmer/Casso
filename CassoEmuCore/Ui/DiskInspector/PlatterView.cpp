#include "Pch.h"

#include "Ui/DiskInspector/PlatterView.h"
#include "Ui/DiskInspector/PlatterOverlays.h"
#include "Ui/DiskInspector/InspectorText.h"
#include "Ui/DiskInspector/InspectorMarquee.h"
#include "Ui/DiskInspector/InspectorTip.h"
#include "Devices/Disk/Inspector/AddressDecoder.h"
#include "Devices/Disk/Inspector/TrackAnalyzer.h"
#include "Ui/DiskInspector/FluxTiming.h"
#include "Ui/DiskInspector/PlatterCells.h"
#include "Ui/DiskInspector/StripGeometry.h"
#include "Ui/DiskInspector/ZoomStops.h"





static constexpr int    s_kCirclePieces     = 8;
static constexpr int    s_kIssueSamples     = 16;      // points along each issue box FitIssues fits
static constexpr float  s_kIndexMarkDip     = 10.0f;
static constexpr float  s_kIndexLabelDip    = 36.0f;
static constexpr float  s_kIndexStepDip     = 6.0f;
static constexpr float  s_kIndexGapDip      = 6.0f;
static constexpr float  s_kIndexLineDip     = 14.0f;
static constexpr int64_t s_kIndexStillMs    = 250;
static constexpr float  s_kIndexMaxCos      = 0.866f;
static constexpr float  s_kIndexAboveEm     = 0.29f;
static constexpr float  s_kIndexBelowEm     = 0.41f;
static constexpr float  s_kIndexButtonDip   = 44.0f;
static constexpr float  s_kHubFraction      = 0.6f;
static constexpr float  s_kSpindleFraction  = 0.28f;
static constexpr float  s_kHubLightDip     = 2.0f;
static constexpr float  s_kHubLightShare   = 0.35f;
static constexpr float  s_kHoverOutlineDip  = 1.0f;
static constexpr float  s_kSelectOutlineDip = 2.0f;
static constexpr float  s_kValueMinDip      = 22.0f;
static constexpr float  s_kTickMinDip       = 3.0f;
static constexpr float  s_kBitMinDip        = 9.0f;
static constexpr float  s_kNibbleSeenDip    = 1.0f;
static constexpr float  s_kBitRowEm         = 0.8f;
static constexpr uint32_t  s_kShadowArgb       = 0xFF101418u;
static constexpr float     s_kStackEm          = 0.6f;
static constexpr float     s_kBlockEm          = 1.1f;
static constexpr int       s_kBodyNibbles      = AddressDecoder::kPartCount * AddressDecoder::kPartNibbles;
static constexpr double    s_kStepTurns        = 0.0005;
static constexpr uint32_t  s_kChangedBitAlpha = 0xA0000000u;
static constexpr double s_kFineRatio        = 1.25;
static constexpr double s_kMinStepRatio     = 1.2;
static constexpr double s_kMaxStepRatio     = 1.5;     // the widest step between two zoom stops
static constexpr double s_kTypicalCells     = 51200.0;
static constexpr uint32_t s_kZeroBitAlpha   = 0x70000000u;
static constexpr float  s_kTickShare        = 0.3f;

//  How far from a ring's color toward its contrasting ink a value on a ring
//  other than the selected track's is drawn while differences are marked.
static constexpr float  s_kMutedInkShare = 0.35f;
static constexpr double s_kTwoPi            = 6.283185307179586;
static constexpr uint32_t s_kSelectionAlpha = 0x60000000u;
static constexpr float    s_kHeadEyeDip      = 14.0f;
static constexpr float    s_kHeadWideShare   = 1.8f;
static constexpr float    s_kHeadTaper       = 0.25f;
static constexpr float    s_kHeadMinReach    = 2.5f;
static constexpr float    s_kHeadMarginDip   = 9.0f;
static constexpr uint32_t s_kHeadBodyAlpha   = 0x90000000u;
static constexpr float    s_kHeadSightAlpha  = 0.75f;
static constexpr float    s_kDotLength       = 0.01f;
static constexpr uint32_t s_kHeadHaloAlpha   = 0xA0000000u;
static constexpr float    s_kHeadShadowDip   = 6.0f;
static constexpr uint32_t s_kHeadShadowArgb  = 0x40000000u;





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterView::PlatterView
//
////////////////////////////////////////////////////////////////////////////////

PlatterView::PlatterView (InspectorViewContext & context) :
    InspectorView (context),
    m_overlays    (std::make_unique<PlatterOverlays> (*this))
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterView::~PlatterView
//
////////////////////////////////////////////////////////////////////////////////

PlatterView::~PlatterView() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterView::Paint
//
//  The rings first, through the custom draw, then everything the painter
//  draws over them, clipped to the view.
//
////////////////////////////////////////////////////////////////////////////////

void PlatterView::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    PlatterPlacement  view      = MakeView();
    RECT              oldClip   = {};
    bool              hadClip   = painter.GetClipRect (oldClip);
    RECT              clip      = m_boundsDip;



    if (!m_context.hasDisk || m_context.analysis == nullptr)
    {
        clip = {};
    }
    else if (hadClip)
    {
        IntersectRect (&clip, &clip, &oldClip);
    }

    if (!IsRectEmpty (&clip))
    {
        bool  isStill = IsIndexStill (view);

        painter.SetClipRect (&clip);
        PaintDisk    (painter, theme, view, isStill);
        PaintNibbles (painter, text, theme, view);
        PaintHead    (painter, theme, view);

        if (isStill)
        {
            PaintIndexLabel (painter, text, theme, view);
        }

        painter.SetClipRect (hadClip ? &oldClip : nullptr);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterView::PaintSweep
//
//  The selection's band and outline, clipped to the view as Paint is.
//
////////////////////////////////////////////////////////////////////////////////

void PlatterView::PaintSweep (IDxuiPainter & painter, const IDxuiTheme & theme)
{
    PlatterPlacement  view    = MakeView();
    RECT              oldClip = {};
    bool              hadClip = painter.GetClipRect (oldClip);
    RECT              clip    = m_boundsDip;



    if (m_context.hasDisk && m_context.analysis != nullptr && m_context.model != nullptr)
    {
        painter.SetClipRect (&clip);
        m_overlays->PaintSelectedArc (painter, theme, view);
        painter.SetClipRect (hadClip ? &oldClip : nullptr);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterView::PaintDisk
//
//  The index mark is drawn only on a stationary disk, as its label is.
//
////////////////////////////////////////////////////////////////////////////////

void PlatterView::PaintDisk (IDxuiPainter & painter, const IDxuiTheme & theme, const PlatterPlacement & view, bool isStill)
{
    float                             hub  = view.outerRadiusPx * PlatterRenderer::kInnerFraction;
    float                             mark = m_scaler.ToPxf (s_kIndexMarkDip);
    float                             x0   = 0.0f;
    float                             y0   = 0.0f;
    float                             x1   = 0.0f;
    float                             y1   = 0.0f;
    vector<PlatterOverlays::FileArc>  arcs;



    painter.DrawCustom (m_boundsDip, [this] (const DxuiCustomDrawArgs & args) { Draw (args); });

    if (m_context.isFileHighlighted)
    {
        m_overlays->GetFileArcs    (arcs);
        m_overlays->DimOutsideFile (painter, view, arcs);
    }

    //  The hub: a raised ring inside the tracks and the spindle hole.
    FillDiskCircle (painter, view, hub * s_kHubFraction,     theme.BackgroundElevated());
    FillDiskCircle (painter, view, hub * s_kSpindleFraction, theme.Background());

    //  A lit edge around the spindle hole and around the raised ring (FR-149).
    StrokeDiskCircle (painter, view, hub * s_kSpindleFraction + m_scaler.ToPxf (s_kHubLightDip) / 2.0f, m_scaler.ToPxf (s_kHubLightDip),
                   DxuiColor::Lerp (theme.BackgroundElevated(), 0xFFFFFFFF, s_kHubLightShare));
    StrokeDiskCircle (painter, view, hub * s_kHubFraction - m_scaler.ToPxf (s_kHubLightDip) / 2.0f, m_scaler.ToPxf (s_kHubLightDip) / 2.0f,
                   DxuiColor::Lerp (theme.BackgroundElevated(), 0xFFFFFFFF, s_kHubLightShare / 2.0f));

    //  The index mark just outside the rim, where each track starts.
    if (isStill)
    {
        PlatterGeometry::ProjectAt (view, 0.0, view.outerRadiusPx + 2.0f,        x0, y0);
        PlatterGeometry::ProjectAt (view, 0.0, view.outerRadiusPx + 2.0f + mark, x1, y1);
        painter.DrawLine (x0, y0, x1, y1, m_scaler.ToPxf (s_kSelectOutlineDip), theme.Foreground());
    }

    //  The line at the head's limit (FR-004).
    if (view.headLimitRing < PlatterRenderer::kRingCount)
    {
        StrokeDiskCircle (painter, view, static_cast<float> (PlatterGeometry::GetRingOuter (view.headLimitRing)) * view.outerRadiusPx,
                       m_scaler.ToPxf (s_kHoverOutlineDip), theme.ForegroundMuted());
    }

    if (m_context.isFilesOverlay && m_context.fileMap != nullptr && m_context.fileMap->notMapped == NotMappedReason::None)
    {
        m_overlays->PaintFiles (painter, theme, view);
    }

    //  Over the Files overlay, which colors the data fields the reads mark.
    if ((m_context.isReadsOverlay || m_context.isWritesOverlay || m_context.isScansOverlay) && m_context.drive != nullptr)
    {
        m_overlays->DimForAccess (painter, view);
    }

    if (m_context.isReadsOverlay && m_context.drive != nullptr)
    {
        m_overlays->PaintAccess (painter, view, AccessKind::Reads);
    }

    if (m_context.isWritesOverlay && m_context.drive != nullptr)
    {
        m_overlays->PaintAccess (painter, view, AccessKind::Writes);
    }

    if (m_context.isScansOverlay && m_context.drive != nullptr)
    {
        m_overlays->PaintAccess (painter, view, AccessKind::Scans);
    }

    //  The ring under the pointer, unless the pointer is on the selection,
    //  which the ring's outline would obscure.
    if (m_hoverRing >= 0 && m_hoverRing != m_context.model->GetQuarterTrack() && !m_overlays->IsOverSelection (view, m_context.hoverPx))
    {
        OutlineRing (painter, view, m_hoverRing, m_scaler.ToPxf (s_kSelectOutlineDip), theme.Foreground());
    }

    if (m_isSelectionShown)
    {
        OutlineRing (painter, view, m_context.model->GetQuarterTrack(), m_scaler.ToPxf (s_kSelectOutlineDip), theme.Accent());
    }

    if (m_isAlignmentShown)
    {
        m_overlays->PaintAlignment (painter, theme, view);
    }

    if (m_context.isIssuesOverlay)
    {
        m_overlays->PaintIssues (painter, view);
    }

    if (m_context.isDiffsOverlay && m_context.comparison != nullptr)
    {
        m_overlays->PaintDiffs (painter, view);
    }

    if (m_context.findMarks != nullptr)
    {
        m_overlays->PaintHits (painter, view);
    }

    if (m_context.isFileHighlighted)
    {
        m_overlays->PaintMarquee (painter, view, arcs);
    }

    m_overlays->PaintSelectedArc (painter, theme, view);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterView::PaintNibbles
//
//  Zoomed in, along each ring in view whose nibbles are long enough: each
//  nibble's hex value, upright, with a divider at its start; and once cells
//  are far enough apart, a tick for each 1 cell (FR-026). Rings too short
//  for either are skipped before any nibble is looked at, as are rings that
//  repeat a recording, which are drawn as its field alone.
//
////////////////////////////////////////////////////////////////////////////////

void PlatterView::PaintNibbles (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, const PlatterPlacement & view)
{
    int     first  = 0;
    int     last   = -1;
    int     qt     = 0;
    int     slot   = -1;
    double  start  = 0.0;
    double  end    = 1.0;



    if (m_context.analysis != nullptr)
    {
        PlatterGeometry::GetVisibleRings (view, m_boundsDip, first, last);
        (void) PlatterGeometry::GetVisibleTurns (view, m_boundsDip, start, end);
    }

    for (qt = first; qt <= last; qt++)
    {
        slot = m_context.analysis->entries[qt].slot;

        if (slot >= 0 && slot < static_cast<int> (m_context.analysis->tracks.size()) && m_context.analysis->tracks[slot] != nullptr &&
            !IsEcho (qt) && (IsShowingValues (view, qt) || IsShowingTicks (view, qt)))
        {
            PaintRing (painter, text, theme, view, qt, *m_context.analysis->tracks[slot], GetRingTurns (slot, *m_context.analysis->tracks[slot]), start, end);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterView::PaintRing
//
//  The nibbles of one ring between two turns. A nibble's turns rise from the
//  first nibble's, so each is tried a turn either way of the range.
//
////////////////////////////////////////////////////////////////////////////////

void PlatterView::PaintRing (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, const PlatterPlacement & view, int quarterTrack,
                             const TrackAnalysis & track, const RingTurns & turns, double start, double end)
{
    const FramedTrack &  framed     = track.framed;
    double               rOuter     = PlatterGeometry::GetRingOuter (quarterTrack) * view.outerRadiusPx;
    double               rInner     = PlatterGeometry::GetRingOuter (quarterTrack + 1) * view.outerRadiusPx;
    double               rMid       = (rOuter + rInner) / 2;
    double               ringW      = rOuter - rInner;
    bool                 showValues = IsShowingValues (view, quarterTrack);
    bool                 showTicks  = IsShowingTicks (view, quarterTrack);
    bool                 showBits   = IsShowingBits (view, quarterTrack);
    double               rText      = showTicks ? rMid + ringW * s_kTickShare / 2 : rMid;
    double               shortest   = s_kTwoPi * rMid * LatchFramer::kNibbleCells / std::max<uint32_t> (framed.cellCount, 1);
    float                textPx     = m_scaler.ToPxf (kSmallDip);
    size_t               n          = framed.nibbles.size();
    size_t               i          = 0;
    size_t               c          = 0;
    uint32_t             cell       = 0;
    uint32_t             count      = 0;
    uint32_t             k          = 0;
    double               a          = 0;
    double               b          = 0;
    double               arc        = 0;
    double               turn       = 0;
    double               local      = 1.0;
    uint32_t             color      = 0;
    uint32_t             ink        = 0;
    int                  other      = -1;
    int                  otherBit   = -1;
    double               half       = 0;
    bool                 hasPart    = false;
    AddressPart          part;
    bool                 isMuted    = m_context.isDiffsOverlay && m_context.comparison != nullptr && quarterTrack != m_context.model->GetQuarterTrack();



    for (int lap : { -1, 0, 1 })
    {
        i = static_cast<size_t> (std::max<ptrdiff_t> (std::upper_bound (turns.nibbles.begin(), turns.nibbles.end() - 1, start - lap) - turns.nibbles.begin() - 1, 0));

        for (; i < n && turns.nibbles[i] + lap <= end; i++)
        {
            a     = turns.nibbles[i] + lap;
            b     = turns.nibbles[i + 1] + lap;
            arc   = (b - a) * s_kTwoPi * rMid;
            color = m_context.palette.GetNibbleColor (track, static_cast<int> (i), m_context.isTimingMode, m_context.timingRange);
            ink   = DiskInspectorPalette::GetTextColorOn (color);

            //  While differences are marked, the values and ticks of a ring
            //  other than the selected track's are drawn near its color, and
            //  the selected track's at full contrast.
            ink   = isMuted ? DxuiColor::Mix (color, ink, s_kMutedInkShare) : ink;

            if (b < start)
            {
                continue;
            }

            if (IsSelectedNibble (quarterTrack, static_cast<int> (i)))
            {
                ShadeArc (painter, view, a, b, rInner, rOuter, (theme.Accent() & 0x00FFFFFFu) | s_kSelectionAlpha);
            }

            //  Tilted, a value is left out where the ring is drawn too thin for
            //  it (FR-151). The test is on a nibble of eight cells, the
            //  shortest, so a sync nibble's extra zero cells don't put its value
            //  up before its neighbors' values.
            local = PlatterGeometry::GetLocalScale (view, (a + b) / 2, rMid);

            if (showValues && shortest * local >= m_scaler.ToPxf (s_kValueMinDip) && ringW * local >= m_scaler.ToPxf (kSmallDip))
            {
                DrawRadial (painter, view, a, rInner, rOuter, 1.0f, theme.Background());

                //  A nibble that differs from the other image's has both
                //  values, the other image's straight below this image's on
                //  the screen, in the accent color over a dark shadow.
                other = GetOtherNibble (quarterTrack, static_cast<int> (i));

                hasPart = other == -1 && ringW * local >= m_scaler.ToPxf (kSmallDip) * 2.0f && m_context.analysis != nullptr &&
                          AddressDecoder::FindPart (track, m_context.analysis->summary.commonVolume, static_cast<int> (i), part);

                if (hasPart)
                {
                    //  An address field's body has its values in line with
                    //  its neighbors' and its decoded address in one block
                    //  below them.
                    DrawUpright (text, view, (a + b) / 2, rText, std::format (L"{:02X}", framed.nibbles[i].value),
                                 static_cast<float> (arc * local), textPx, ink);

                    if (part.kind == AddressPartKind::Volume && part.firstNibble == static_cast<int> (i))
                    {
                        DrawAddressBlock (text, theme, view, track, turns, static_cast<int> (i), lap, rText, textPx, ink);
                    }
                }
                else if (other == -1 || ringW * local < m_scaler.ToPxf (kSmallDip) * 2.0f)
                {
                    DrawUpright (text, view, (a + b) / 2, rText, std::format (L"{:02X}", framed.nibbles[i].value), static_cast<float> (arc * local), textPx, ink);
                }
                else
                {
                    DrawUpright (text, view, (a + b) / 2, rText, std::format (L"{:02X}", framed.nibbles[i].value), static_cast<float> (arc * local), textPx, ink,
                                 -textPx * s_kStackEm);

                    if (other >= 0)
                    {
                        DrawTag (text, theme, view, (a + b) / 2, rText, std::format (L"{:02X}", other), textPx, textPx * s_kStackEm);
                    }
                }
            }

            if (showTicks)
            {
                cell  = framed.nibbles[i].startCell % framed.cellCount;
                count = (framed.nibbles[(i + 1) % n].startCell + framed.cellCount - cell) % framed.cellCount;

                //  A tick for each 1 cell, and once a cell has room for its digit,
                //  each cell's 1 or 0 past the tick's end, as in the strip.
                for (c = 0; c < count; c++)
                {
                    k     = (cell + static_cast<uint32_t> (c)) % framed.cellCount;
                    turn  = turns.cells[k] - turns.cells[cell];
                    turn -= std::floor (turn);
                    turn += a + (turns.cells[k + 1] - turns.cells[k]) / 2;

                    //  A changed cell is shaded under this image's tick, with the
                    //  other image's bit in the shaded band.
                    otherBit = GetOtherBit (track, quarterTrack, k);
                    half     = (turns.cells[k + 1] - turns.cells[k]) / 2;

                    if (otherBit >= 0)
                    {
                        ShadeArc (painter, view, turn - half, turn + half, rInner, rInner + ringW * s_kTickShare,
                                  (m_context.palette.colors.difference & 0x00FFFFFFu) | s_kChangedBitAlpha);
                    }

                    if (framed.cells[k] != 0)
                    {
                        DrawRadial (painter, view, turn, rInner + 1.0, rInner + ringW * s_kTickShare, 1.0f, ink);
                    }

                    if (showBits)
                    {
                        DrawUpright (text, view, turn, rInner + ringW * s_kTickShare + textPx * s_kBitRowEm / local, (framed.cells[k] != 0) ? L"1" : L"0",
                                     static_cast<float> (half * 2 * s_kTwoPi * rMid * local), textPx,
                                     (framed.cells[k] != 0) ? ink : (ink & 0x00FFFFFFu) | s_kZeroBitAlpha);
                    }

                    //  Inserted or deleted bits are shaded, and no bit from the
                    //  other image is drawn for them.
                    if (showBits && (otherBit == 0 || otherBit == 1))
                    {
                        DrawTag (text, theme, view, turn, rInner + ringW * s_kTickShare / 2, std::to_wstring (otherBit), textPx);
                    }
                }
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterView::DrawRadial
//
//  A line across a ring at a turn, from one radius out to another.
//
////////////////////////////////////////////////////////////////////////////////

void PlatterView::DrawRadial (IDxuiPainter & painter, const PlatterPlacement & view, double turn, double r0, double r1, float thicknessPx, uint32_t argb)
{
    float  x0 = 0.0f;
    float  y0 = 0.0f;
    float  x1 = 0.0f;
    float  y1 = 0.0f;



    PlatterGeometry::ProjectAt (view, turn, r0, x0, y0);
    PlatterGeometry::ProjectAt (view, turn, r1, x1, y1);
    painter.DrawLine (x0, y0, x1, y1, thicknessPx, argb);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterView::ShadeArc
//
//  A stretch of a ring filled between two turns, its curve exact, in
//  sectors of at most an eighth of a turn that abut with no seam.
//  hardEdges is as IDxuiPainter::FillRingSector takes it.
//
////////////////////////////////////////////////////////////////////////////////

void PlatterView::ShadeArc (IDxuiPainter & painter, const PlatterPlacement & view, double a, double b, double r0, double r1, uint32_t argb, int hardEdges)
{
    static constexpr double  kMaxTurn = 0.125;



    int     pieces = std::max (1, static_cast<int> (std::ceil ((b - a) / kMaxTurn)));
    double  eye    = PlatterGeometry::kEyeDistance * std::max (static_cast<double> (view.outerRadiusPx), 1.0);
    double  pa     = 0;
    double  pb     = 0;
    int     edges  = 0;



    for (int k = 0; k < pieces; k++)
    {
        pa    = a + (b - a) * k / pieces;
        pb    = a + (b - a) * (k + 1) / pieces;
        edges = (hardEdges & ~3) | (k > 0 ? 1 : (hardEdges & 1)) | (k < pieces - 1 ? 2 : (hardEdges & 2));

        painter.FillRingSector (view.centerXPx, view.centerYPx, static_cast<float> (eye), view.tilt, static_cast<float> (r0), static_cast<float> (r1),
                                (pa + view.rotation) * s_kTwoPi, (pb + view.rotation) * s_kTwoPi, edges, argb);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterView::IsSelectedNibble
//
////////////////////////////////////////////////////////////////////////////////

bool PlatterView::IsSelectedNibble (int quarterTrack, int nibble) const
{
    int  first = m_context.model->GetFirstNibble();



    return quarterTrack == m_context.model->GetQuarterTrack() && first >= 0 && nibble >= first && nibble < first + m_context.model->GetNibbleCount();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterView::GetOtherNibble
//
//  The other image's value for a nibble of the selected track that differs,
//  -2 when the other image has no nibble there, or -1 when it doesn't
//  differ. On the second image's platter, a difference's B nibbles are
//  this image's and its A nibbles the other's.
//
////////////////////////////////////////////////////////////////////////////////

int PlatterView::GetOtherNibble (int quarterTrack, int nibble) const
{
    const TrackAnalysis *  other  = m_context.trackB;
    bool                   isB    = m_context.isSecondImage;
    int                    value  = -1;
    int                    offset = 0;
    int                    first  = 0;
    int                    count  = 0;
    int                    firstO = 0;
    int                    countO = 0;
    size_t                 index  = 0;



    if (m_context.nibbleDiffs != nullptr && other != nullptr && quarterTrack == m_context.model->GetQuarterTrack())
    {
        for (const Difference & d : *m_context.nibbleDiffs)
        {
            first  = isB ? d.firstNibbleB : d.firstNibbleA;
            count  = isB ? d.nibbleCountB : d.nibbleCountA;
            firstO = isB ? d.firstNibbleA : d.firstNibbleB;
            countO = isB ? d.nibbleCountA : d.nibbleCountB;

            if (value == -1 && first >= 0 && nibble >= first && nibble < first + count)
            {
                offset = nibble - first;
                index  = static_cast<size_t> (firstO + offset);
                value  = (firstO >= 0 && offset < countO && index < other->framed.nibbles.size()) ? other->framed.nibbles[index].value : -2;
            }
        }
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterView::GetOtherBit
//
//  For a cell of the selected track inside a difference's span of changed
//  bits, the other image's bit at the same place when it differs, or 2 for
//  any cell of a span where bits were inserted or deleted; otherwise -1.
//  On the second image's platter, a difference's B bits are this image's.
//
////////////////////////////////////////////////////////////////////////////////

int PlatterView::GetOtherBit (const TrackAnalysis & track, int quarterTrack, uint32_t cell) const
{
    const TrackAnalysis *  other     = m_context.trackB;
    bool                   isB       = m_context.isSecondImage;
    int                    bit       = -1;
    int                    first     = 0;
    int                    count     = 0;
    int                    firstO    = 0;
    int                    countO    = 0;
    uint32_t               nA        = 0;
    uint32_t               nB        = 0;
    uint32_t               offset    = 0;



    if (m_context.nibbleDiffs == nullptr || other == nullptr || quarterTrack != m_context.model->GetQuarterTrack())
    {
        return -1;
    }

    nA = std::max<uint32_t> (track.framed.cellCount, 1);
    nB = std::max<uint32_t> (other->framed.cellCount, 1);

    for (const Difference & d : *m_context.nibbleDiffs)
    {
        first  = isB ? d.firstBitB : d.firstBitA;
        count  = isB ? d.bitCountB : d.bitCountA;
        firstO = isB ? d.firstBitA : d.firstBitB;
        countO = isB ? d.bitCountA : d.bitCountB;

        if (bit >= 0 || d.bitsChanged <= 0 || first < 0 || firstO < 0)
        {
            continue;
        }

        offset = (cell + nA - static_cast<uint32_t> (first)) % nA;

        if (offset < static_cast<uint32_t> (count))
        {
            Byte  theirs = other->framed.cells[(static_cast<uint32_t> (firstO) + offset) % nB];

            bit = (count != countO) ? 2 : (track.framed.cells[cell] != theirs) ? theirs : -1;
        }
    }

    return bit;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterView::DrawUpright
//
//  Text centered on a point of a ring, kept level rather than turned with
//  the ring, no wider than the nibble's arc. Text is not clipped as shapes
//  are, so a value that would cross the view's edge is left out.
//
////////////////////////////////////////////////////////////////////////////////

void PlatterView::DrawUpright (IDxuiTextRenderer & text, const PlatterPlacement & view, double turn, double radius, const std::wstring & value, float widthPx,
                               float textPx, uint32_t argb, float dyPx) const
{
    float  x = 0.0f;
    float  y = 0.0f;



    PlatterGeometry::ProjectAt (view, turn, radius, x, y);
    y += dyPx;

    if (x - textPx >= m_boundsDip.left && x + textPx <= m_boundsDip.right && y - textPx >= m_boundsDip.top && y + textPx <= m_boundsDip.bottom)
    {
        text.DrawString (value.c_str(), x - widthPx / 2, y - textPx, widthPx, 2 * textPx, argb, textPx, DxuiTheme::kMonoFace, DxuiTextHAlign::Center,
                         DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterView::DrawTag
//
//  Text centered on a point of a ring, in the accent color or the color
//  given, over a dark shadow so it reads on any fill.
//
////////////////////////////////////////////////////////////////////////////////

void PlatterView::DrawTag (IDxuiTextRenderer & text, const IDxuiTheme & theme, const PlatterPlacement & view, double turn, double radius,
                           const std::wstring & value, float textPx, float dyPx, uint32_t argb) const
{
    float  x      = 0.0f;
    float  y      = 0.0f;
    float  w      = textPx * (0.65f * static_cast<float> (value.size()) + 0.5f);
    float  h      = textPx * 1.25f;
    float  shadow = m_scaler.ToPxf (1.0f);



    PlatterGeometry::ProjectAt (view, turn, radius, x, y);
    y += dyPx;

    if (x - textPx >= m_boundsDip.left && x + textPx <= m_boundsDip.right && y - textPx >= m_boundsDip.top && y + textPx <= m_boundsDip.bottom)
    {
        for (float dx : { -shadow, shadow })
        {
            for (float dy : { -shadow, shadow })
            {
                text.DrawString (value.c_str(), x - w / 2 + dx, y - h / 2 + dy, w, h, s_kShadowArgb, textPx, DxuiTheme::kMonoFace, DxuiTextHAlign::Center,
                                 DxuiTextVAlign::Center, DxuiFontWeight::Bold, false);
            }
        }

        text.DrawString (value.c_str(), x - w / 2, y - h / 2, w, h, (argb != 0) ? argb : theme.Accent(), textPx, DxuiTheme::kMonoFace, DxuiTextHAlign::Center,
                         DxuiTextVAlign::Center, DxuiFontWeight::Bold, false);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterView::DrawAddressBlock
//
//  An address field's decoded volume, track, sector and checksum as one
//  block centered on the field's body and turned to run along the ring.
//  Text on the lower half of the platter is turned a half turn more, so it
//  never reads upside down. A wrong part is drawn on a red patch.
//
////////////////////////////////////////////////////////////////////////////////

void PlatterView::DrawAddressBlock (IDxuiTextRenderer & text, const IDxuiTheme & theme, const PlatterPlacement & view, const TrackAnalysis & track,
                                    const RingTurns & turns, int body, int lap, double radius, float textPx, uint32_t ink) const
{
    std::array<AddressPart, AddressDecoder::kPartCount>  parts;
    size_t                                               n       = track.framed.nibbles.size();
    size_t                                               end     = static_cast<size_t> (body + s_kBodyNibbles);
    double                                               first   = turns.nibbles[static_cast<size_t> (body)] + lap;
    double                                               last    = (end <= n) ? turns.nibbles[end] + lap : turns.nibbles[end - n] + lap + 1.0;
    double                                               mid     = (first + last) / 2;
    float                                                x       = 0.0f;
    float                                                y       = 0.0f;
    float                                                x0      = 0.0f;
    float                                                y0      = 0.0f;
    float                                                x1      = 0.0f;
    float                                                y1      = 0.0f;
    float                                                degrees = 0.0f;
    float                                                totalW  = 0.0f;
    float                                                gapW    = 0.0f;
    float                                                textW   = 0.0f;
    float                                                textH   = 0.0f;
    float                                                left    = 0.0f;
    std::wstring                                         token;



    if (m_context.analysis == nullptr || AddressDecoder::FindParts (track, m_context.analysis->summary.commonVolume, body, parts) < 0)
    {
        return;
    }

    PlatterGeometry::ProjectAt (view, mid, radius, x, y);
    PlatterGeometry::ProjectAt (view, mid - s_kStepTurns, radius, x0, y0);
    PlatterGeometry::ProjectAt (view, mid + s_kStepTurns, radius, x1, y1);

    if (x - textPx < m_boundsDip.left || x + textPx > m_boundsDip.right || y - textPx < m_boundsDip.top || y + textPx > m_boundsDip.bottom)
    {
        return;
    }

    //  The ring's direction on the screen, turned a half turn when it points
    //  left, so the block reads more upright than upside down.
    degrees = static_cast<float> (std::atan2 (y1 - y0, x1 - x0) * 360.0 / s_kTwoPi);

    if (degrees > 90.0f || degrees < -90.0f)
    {
        degrees += 180.0f;
    }

    text.MeasureString (L" ", textPx, DxuiTheme::kMonoFace, gapW, textH);

    for (const AddressPart & part : parts)
    {
        text.MeasureString (part.shortLabel.c_str(), textPx, DxuiTheme::kMonoFace, textW, textH);
        totalW += textW;
    }

    totalW += gapW * (AddressDecoder::kPartCount - 1);
    //  Below the values, measured along the block's rotated vertical.
    x      -= static_cast<float> (std::sin (degrees * s_kTwoPi / 360.0)) * textPx * s_kBlockEm;
    y      += static_cast<float> (std::cos (degrees * s_kTwoPi / 360.0)) * textPx * s_kBlockEm;
    left    = x - totalW / 2;

    text.PushTextRotation (degrees, x, y);

    for (const AddressPart & part : parts)
    {
        token = part.shortLabel;
        text.MeasureString (token.c_str(), textPx, DxuiTheme::kMonoFace, textW, textH);

        if (part.isWrong)
        {
            text.FillRect (left - gapW / 4, y - textH / 2, textW + gapW / 2, textH, theme.ErrorForeground());
        }

        text.DrawString (token.c_str(), left, y - textH / 2, textW, textH, part.isWrong ? DiskInspectorPalette::GetTextColorOn (theme.ErrorForeground()) : ink, textPx,
                         DxuiTheme::kMonoFace, DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);

        left += textW + gapW;
    }

    text.PopTextRotation();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterView::IsShowingValues
//
//  Whether a ring's nibble of eight cells, the shortest, is long enough for
//  its value.
//
////////////////////////////////////////////////////////////////////////////////

bool PlatterView::IsShowingValues (const PlatterPlacement & view, int quarterTrack) const
{
    const TrackAnalysis *  track = GetRingTrack (quarterTrack);
    double                 rMid  = PlatterGeometry::GetRingMiddle (quarterTrack) * view.outerRadiusPx;
    double                 most  = PlatterGeometry::GetScaleAt (view, view.outerRadiusPx);
    double                 ringW = PlatterGeometry::GetRingWidth() * view.outerRadiusPx * most;



    //  Tilted, the near side is drawn larger, so values can fit there.
    return track != nullptr && !track->framed.nibbles.empty() && track->framed.cellCount > 0 && ringW >= m_scaler.ToPxf (kSmallDip) &&
           s_kTwoPi * rMid * most * LatchFramer::kNibbleCells / track->framed.cellCount >= m_scaler.ToPxf (s_kValueMinDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterView::IsShowingTicks
//
//  Whether a ring's mean cell is long enough that ticks for adjacent cells
//  do not touch.
//
////////////////////////////////////////////////////////////////////////////////

bool PlatterView::IsShowingTicks (const PlatterPlacement & view, int quarterTrack) const
{
    const TrackAnalysis *  track = GetRingTrack (quarterTrack);
    double                 rMid  = PlatterGeometry::GetRingMiddle (quarterTrack) * view.outerRadiusPx;



    return track != nullptr && track->framed.cellCount > 0 && IsShowingValues (view, quarterTrack) &&
           s_kTwoPi * rMid / track->framed.cellCount >= m_scaler.ToPxf (s_kTickMinDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterView::IsShowingBits
//
//  Whether a ring's mean cell is long enough for its 1 or 0.
//
////////////////////////////////////////////////////////////////////////////////

bool PlatterView::IsShowingBits (const PlatterPlacement & view, int quarterTrack) const
{
    const TrackAnalysis *  track = GetRingTrack (quarterTrack);
    double                 rMid  = PlatterGeometry::GetRingMiddle (quarterTrack) * view.outerRadiusPx;



    return IsShowingTicks (view, quarterTrack) && s_kTwoPi * rMid / track->framed.cellCount >= m_scaler.ToPxf (s_kBitMinDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterView::GetRingTrack
//
////////////////////////////////////////////////////////////////////////////////

const TrackAnalysis * PlatterView::GetRingTrack (int quarterTrack) const
{
    const TrackAnalysis *  track = nullptr;
    int                    slot  = -1;



    if (m_context.hasDisk && m_context.analysis != nullptr && quarterTrack >= 0 && quarterTrack < DiskImage::kQuarterTrackCount)
    {
        slot = m_context.analysis->entries[quarterTrack].slot;

        if (slot >= 0 && slot < static_cast<int> (m_context.analysis->tracks.size()))
        {
            track = m_context.analysis->tracks[slot].get();
        }
    }

    return track;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterView::GetRingTurns
//
//  Each record's nibble and cell turns, built the first time a ring of it is
//  drawn zoomed in and kept until the record is analyzed again.
//
////////////////////////////////////////////////////////////////////////////////

const PlatterView::RingTurns & PlatterView::GetRingTurns (int slot, const TrackAnalysis & track) const
{
    if (m_ringTurns.size() <= static_cast<size_t> (slot))
    {
        m_ringTurns.resize (static_cast<size_t> (slot) + 1);
    }

    if (m_ringTurns[slot].of != &track)
    {
        StripGeometry::BuildNibbleTurns (track, m_ringTurns[slot].nibbles);
        FluxTiming::BuildCellTurns      (track, m_ringTurns[slot].cells);
        m_ringTurns[slot].of = &track;
    }

    return m_ringTurns[slot];
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterView::ZoomToFieldAt
//
//  Selects the field under the point and flies to it, as a double-click in
//  the strip selects a field. The flight starts after the selection is
//  reported, since a selection made on the platter stops the flight there.
//  Off the disk, or on sync between fields, the platter returns to fit.
//
////////////////////////////////////////////////////////////////////////////////

void PlatterView::ZoomToFieldAt (POINT pointPx)
{
    PlatterHit             hit   = HitTest (pointPx);
    const TrackAnalysis *  track = nullptr;
    int                    field = -1;



    if (hit.isOnDisk)
    {
        m_context.model->SelectQuarterTrack (hit.quarterTrack);
        track = m_context.model->GetTrack();
    }

    if (track != nullptr)
    {
        field = PlatterGeometry::GetFieldAt (*track, PlatterGeometry::GetCellAtTurn (*track, hit.turn));
    }

    if (field < 0)
    {
        m_context.model->Fit();
        return;
    }

    m_context.model->SelectNibbles (hit.quarterTrack, track->fields[static_cast<size_t> (field)].firstNibble, track->fields[static_cast<size_t> (field)].nibbleCount);
    NotifySelection();
    m_context.model->StartFlight (InspectorMarquee::GetClockMs());
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterView::IsPulsing
//
////////////////////////////////////////////////////////////////////////////////

bool PlatterView::IsPulsing() const
{
    return m_context.hasDisk && m_context.isIssuesOverlay && m_overlays->HasErrorIssues();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterView::HasIssues
//
////////////////////////////////////////////////////////////////////////////////

bool PlatterView::HasIssues() const
{
    return m_context.hasDisk && m_overlays->HasIssues();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterView::FitIssues
//
//  Zooms to the smallest view with every boxed issue in it, a ring's width
//  either side, or leaves the view alone when there are none. Issues spread
//  over the disk zoom little or not at all.
//
////////////////////////////////////////////////////////////////////////////////

void PlatterView::FitIssues()
{
    vector<PlatterOverlays::Issue>  issues;
    InspectorViewModel::Point       lo     = {  1e9,  1e9 };
    InspectorViewModel::Point       hi     = { -1e9, -1e9 };
    double                          rotate = m_context.model->GetRotation();



    m_overlays->GetIssues (issues);

    if (issues.empty())
    {
        return;
    }

    for (const PlatterOverlays::Issue & issue : issues)
    {
        double  end = (issue.end < issue.start) ? issue.end + 1.0 : issue.end;

        for (int ring : { issue.quarterTrack - 2, issue.quarterTrack + 2 })
        {
            for (int i = 0; i <= s_kIssueSamples; i++)
            {
                InspectorViewModel::Point  p = m_context.model->GetFitPoint (ring, issue.start + (end - issue.start) * i / s_kIssueSamples + rotate);

                lo = { std::min (lo.x, p.x), std::min (lo.y, p.y) };
                hi = { std::max (hi.x, p.x), std::max (hi.y, p.y) };
            }
        }
    }

    m_context.model->SetView (InspectorViewModel::GetChordView (lo, hi));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterView::OnMouse
//
//  A press becomes a pan once it moves past the drag threshold, and a click
//  otherwise; the click selects what is under it, and a second click within
//  the double-click time zooms to the field under it.
//
////////////////////////////////////////////////////////////////////////////////

bool PlatterView::OnMouse (const DxuiMouseEvent & ev)
{
    bool        isHandled = false;
    POINT       p         = ev.positionDip;
    int64_t     now       = static_cast<int64_t> (GetTickCount64());
    double      half      = std::max (1.0f, std::min (GetWidth(), GetHeight()) / 2.0f);
    PlatterHit  hit;
    int         sector    = -1;
    bool        isInside  = PtInRect (&m_boundsDip, p) != FALSE;



    //  The tilt handle and a right drag tilt and turn the platter (FR-151).
    if (m_context.hasDisk && OnTiltMouse (ev))
    {
        return true;
    }

    //  With no disk the view takes nothing, as if the pointer had left it.
    switch (m_context.hasDisk ? ev.kind : DxuiMouseEventKind::Leave)
    {
        case DxuiMouseEventKind::Wheel:
            if (!ev.wheelHorizontal && isInside)
            {
                StepZoomAt (ZoomStops::GetWheelSteps (ev.wheelDelta), p);
                isHandled = true;
            }

            break;

        case DxuiMouseEventKind::Down:
            if (ev.button == DxuiMouseButton::Left && isInside)
            {
                m_isPressed = true;
                m_isPanning = false;
                m_pressAt   = p;
                m_lastAt    = p;
                isHandled   = true;
            }

            break;

        case DxuiMouseEventKind::Move:
            hit         = HitTest (p);
            m_hoverRing = (isInside && hit.isOnDisk && !hit.isEmpty) ? hit.quarterTrack : -1;

            if (m_isPressed && !m_isPanning && (std::abs (p.x - m_pressAt.x) > GetSystemMetrics (SM_CXDRAG) / 2 || std::abs (p.y - m_pressAt.y) > GetSystemMetrics (SM_CYDRAG) / 2))
            {
                m_isPanning = true;
            }

            if (m_isPanning)
            {
                m_context.model->PanBy ({ (p.x - m_lastAt.x) / half, (p.y - m_lastAt.y) / half });
                m_lastAt = p;
            }

            isHandled = isInside || m_isPressed;
            break;

        case DxuiMouseEventKind::Up:
            isHandled = m_isPressed;

            if (m_isPressed && !m_isPanning && HitTest (p).isEmpty)
            {
                m_lastClickMs = 0;
            }
            else if (m_isPressed && !m_isPanning)
            {
                if (now - m_lastClickMs <= static_cast<int64_t> (GetDoubleClickTime()))
                {
                    ZoomToFieldAt (p);
                    m_lastClickMs = 0;
                }
                else
                {
                    m_lastClickMs = now;
                    hit           = HitTest (p);

                    if (hit.isOnDisk)
                    {
                        const TrackAnalysis *  track = nullptr;

                        m_context.model->SelectQuarterTrack (hit.quarterTrack);
                        track = m_context.model->GetTrack();

                        if (track != nullptr)
                        {
                            sector = PlatterGeometry::GetSectorAt (*track, PlatterGeometry::GetCellAtTurn (*track, hit.turn));
                        }

                        if (sector >= 0)
                        {
                            m_context.model->SelectSector (hit.quarterTrack, sector);
                        }

                        NotifySelection();
                    }
                    else
                    {
                        m_context.model->ClearSelection();
                        NotifySelection();
                    }
                }
            }

            m_isPressed = false;
            m_isPanning = false;
            break;

        case DxuiMouseEventKind::Leave:
            m_hoverRing = -1;
            break;

        default:
            break;
    }

    return isHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterView::GetTooltip
//
//  None during a drag (FR-027).
//
////////////////////////////////////////////////////////////////////////////////

bool PlatterView::GetTooltip (POINT pointPx, std::wstring & outText, RECT & outAnchorPx) const
{
    InspectorTip  tip;
    bool          hasTip = false;



    hasTip = BuildTip (pointPx, tip);

    if (hasTip)
    {
        outText     = tip.GetText();
        outAnchorPx = { pointPx.x, pointPx.y, pointPx.x + 1, pointPx.y + 1 };
    }

    return hasTip;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterView::GetTooltipSwatches
//
////////////////////////////////////////////////////////////////////////////////

bool PlatterView::GetTooltipSwatches (POINT pointPx, vector<DxuiTooltipSwatch> & outSwatches) const
{
    InspectorTip  tip;
    bool          hasTip = BuildTip (pointPx, tip);



    if (hasTip)
    {
        outSwatches = tip.GetSwatches();
    }

    return hasTip;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterView::BuildTip
//
//  The tip for the cells one pixel covers at the pointer: a pixel's width
//  along the ring there, as a fraction of a turn. None during a drag
//  (FR-027).
//
////////////////////////////////////////////////////////////////////////////////

bool PlatterView::BuildTip (POINT pointPx, InspectorTip & outTip) const
{
    return BuildTipFor (pointPx, m_context, outTip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterView::BuildTipFor
//
//  The tip at the pointer from `context`'s disk, which is this view's or,
//  while comparing, the other image's.
//
////////////////////////////////////////////////////////////////////////////////

bool PlatterView::BuildTipFor (POINT pointPx, const InspectorViewContext & context, InspectorTip & outTip) const
{
    PlatterPlacement  view   = MakeView();
    PlatterHit        hit    = PlatterGeometry::HitTest (view, pointPx);
    bool              hasTip = context.hasDisk && !m_isPanning && hit.isOnDisk && context.analysis != nullptr;
    double            radius = std::hypot (pointPx.x + 0.5 - view.centerXPx, pointPx.y + 0.5 - view.centerYPx);



    if (hasTip)
    {
        hit.quarterTrack = (context.analysis->copy != nullptr) ? PlatterCells::GetCenterRing (context.analysis->copy->playedSlot, hit.quarterTrack) : hit.quarterTrack;
        outTip           = InspectorTip::BuildPlatterTip (context, hit.quarterTrack, hit.turn, 1.0 / (s_kTwoPi * std::max (radius, 1.0)),
                                                          IsShowingValues (view, hit.quarterTrack));

        //  Over a boxed issue, the tip starts with its color and what is
        //  wrong there.
        if (&context == &m_context && m_context.isIssuesOverlay)
        {
            InspectorTip                    first;

            vector<PlatterOverlays::Issue>  issues;
            double                          turn = hit.turn - std::floor (hit.turn);

            m_overlays->GetIssues (issues);

            for (const PlatterOverlays::Issue & issue : issues)
            {
                bool  isAcross = (issue.end < issue.start) ? (turn >= issue.start || turn <= issue.end) : (turn >= issue.start && turn <= issue.end);

                if (issue.quarterTrack / DiskImage::kQuarterTracksPerWholeTrack == hit.quarterTrack / DiskImage::kQuarterTracksPerWholeTrack && isAcross)
                {
                    size_t  from = 0;

                    while (from <= issue.text.size())
                    {
                        size_t  to = std::min (issue.text.find (L'\n', from), issue.text.size());

                        first.AddColor (issue.argb, L"Issue: " + issue.text.substr (from, to - from));
                        from = to + 1;
                    }
                }
            }

            first.Append (outTip);
            outTip = std::move (first);
        }
    }

    return hasTip;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterView::HitTest
//
//  A ring that repeats a recording is hit as the recording's center ring. A
//  ring with no recording is marked empty, and a click there is ignored.
//
////////////////////////////////////////////////////////////////////////////////

PlatterHit PlatterView::HitTest (POINT pointPx) const
{
    PlatterHit  hit = PlatterGeometry::HitTest (MakeView(), pointPx);



    if (hit.isOnDisk && m_context.analysis != nullptr && m_context.analysis->copy != nullptr)
    {
        const auto &  slots = m_context.analysis->copy->playedSlot;

        hit.isEmpty      = hit.quarterTrack < 0 || hit.quarterTrack >= static_cast<int> (slots.size()) || slots[hit.quarterTrack] < 0;
        hit.quarterTrack = PlatterCells::GetCenterRing (slots, hit.quarterTrack);
    }

    return hit;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterView::IsEcho
//
////////////////////////////////////////////////////////////////////////////////

bool PlatterView::IsEcho (int quarterTrack) const
{
    return m_context.analysis != nullptr && m_context.analysis->copy != nullptr && PlatterCells::IsEchoRing (m_context.analysis->copy->playedSlot, quarterTrack);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterView::ZoomBy
//
////////////////////////////////////////////////////////////////////////////////

void PlatterView::ZoomBy (double factor, POINT anchorPx)
{
    m_context.model->ZoomAbout (m_context.model->GetZoom() * factor, ToViewPoint (anchorPx));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterView::ZoomAboutCenter
//
////////////////////////////////////////////////////////////////////////////////

void PlatterView::ZoomAboutCenter (double factor)
{
    ZoomBy (factor, { (m_boundsDip.left + m_boundsDip.right) / 2, (m_boundsDip.top + m_boundsDip.bottom) / 2 });
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterView::Draw
//
//  The renderer is made on the window's device at the first draw, and again
//  after that device is replaced. The palette is set at every draw, so a
//  theme change applies at once.
//
////////////////////////////////////////////////////////////////////////////////

void PlatterView::Draw (const DxuiCustomDrawArgs & args)
{
    HRESULT  hr = S_OK;



    if (!m_renderer.IsReadyFor (args.device))
    {
        hr = m_renderer.Initialize (args.device);
        CHR (hr);
    }

    m_renderer.SetPalette (m_context.palette);
    m_renderer.SetTiming  (m_context.isTimingMode, m_context.timingRange);

    hr = m_renderer.Render (args, MakeView());
    CHR (hr);

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterView::OutlineRing
//
////////////////////////////////////////////////////////////////////////////////

void PlatterView::OutlineRing (IDxuiPainter & painter, const PlatterPlacement & view, int quarterTrack, float thicknessPx, uint32_t argb) const
{
    float  outer = static_cast<float> (PlatterGeometry::GetRingOuter (quarterTrack)) * view.outerRadiusPx;
    float  inner = static_cast<float> (PlatterGeometry::GetRingOuter (quarterTrack + 1)) * view.outerRadiusPx;



    StrokeDiskCircle (painter, view, outer + thicknessPx / 2, thicknessPx, argb);
    StrokeDiskCircle (painter, view, inner - thicknessPx / 2, thicknessPx, argb);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterView::OutlineCircle
//
//  A rounded rectangle whose corner radius is half its side is a circle.
//
////////////////////////////////////////////////////////////////////////////////

void PlatterView::OutlineCircle (IDxuiPainter & painter, float cx, float cy, float radius, float thicknessPx, uint32_t argb)
{
    if (radius > 0)
    {
        painter.OutlineRoundedRect (cx - radius, cy - radius, 2 * radius, 2 * radius, radius, thicknessPx, argb);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterView::StepZoom
//
////////////////////////////////////////////////////////////////////////////////

void PlatterView::StepZoom (int steps)
{
    StepZoomAt (steps, { (m_boundsDip.left + m_boundsDip.right) / 2, (m_boundsDip.top + m_boundsDip.bottom) / 2 });
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterView::StepZoomAt
//
////////////////////////////////////////////////////////////////////////////////

void PlatterView::StepZoomAt (int steps, POINT anchorPx)
{
    m_context.model->ZoomAbout (ZoomStops::Step (GetZoomStops(), m_context.model->GetZoom(), steps), ToViewPoint (anchorPx));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterView::GetZoomStops
//
//  The platter's zooms, from the selected track's ring: by quarters up to
//  where its nibbles are a DIP wide, then doubling twice, then where their
//  values fit, where cell ticks fit, where each cell's 1 or 0 fits, a step
//  past it, and doubling twice more. A wider gap between two of these is
//  split into even steps of at most s_kMaxStepRatio.
//
////////////////////////////////////////////////////////////////////////////////

vector<double> PlatterView::GetZoomStops() const
{
    const TrackAnalysis *  track     = GetRingTrack (m_context.model->GetQuarterTrack());
    double                 fitR      = MakeView().outerRadiusPx / std::max (m_context.model->GetZoom(), 1.0);
    double                 ring      = s_kTwoPi * PlatterGeometry::GetRingMiddle (m_context.model->GetQuarterTrack()) * std::max (fitR, 1.0);
    double                 cells     = (track != nullptr && track->framed.cellCount > 0) ? track->framed.cellCount : s_kTypicalCells;
    double                 nibbles   = (track != nullptr && !track->framed.nibbles.empty()) ? static_cast<double> (track->framed.nibbles.size()) : cells / 8;
    double                 seen      = m_scaler.ToPxf (s_kNibbleSeenDip) * nibbles / ring;
    vector<double>         details   = { seen, seen * 2, seen * 4,
                                         m_scaler.ToPxf (s_kValueMinDip)   * cells / LatchFramer::kNibbleCells / ring,
                                         m_scaler.ToPxf (s_kTickMinDip)    * cells   / ring,
                                         m_scaler.ToPxf (s_kBitMinDip)     * cells   / ring,
                                         m_scaler.ToPxf (s_kBitMinDip)     * cells   / ring * s_kFineRatio,
                                         m_scaler.ToPxf (s_kBitMinDip)     * cells   / ring * 2,
                                         m_scaler.ToPxf (s_kBitMinDip)     * cells   / ring * 4 };



    for (double & detail : details)
    {
        detail = std::min (detail, InspectorViewModel::kMaxZoom);
    }

    return ZoomStops::Build (1.0, s_kFineRatio, details, s_kMinStepRatio, s_kMaxStepRatio);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterView::MakeView
//
////////////////////////////////////////////////////////////////////////////////

PlatterPlacement PlatterView::MakeView() const
{
    return m_context.model->GetPlacement (m_boundsDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterView::ToViewPoint
//
//  A pixel as the view model's fit units: the view's center is (0, 0) and
//  its edges are at -1 and 1.
//
////////////////////////////////////////////////////////////////////////////////

InspectorViewModel::Point PlatterView::ToViewPoint (POINT pointPx) const
{
    double                     half  = std::max (1.0f, std::min (GetWidth(), GetHeight()) / 2.0f);
    InspectorViewModel::Point  point;



    point.x = (pointPx.x - (m_boundsDip.left + m_boundsDip.right) / 2.0) / half;
    point.y = (pointPx.y - (m_boundsDip.top + m_boundsDip.bottom) / 2.0) / half;

    return point;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterView::GetHeadPoint
//
////////////////////////////////////////////////////////////////////////////////

bool PlatterView::GetHeadPoint (POINT & outPointPx) const
{
    PlatterPlacement  view    = MakeView();
    bool              isShown = m_context.head.isShown && m_context.head.quarterTrack >= 0 && m_context.head.quarterTrack < PlatterRenderer::kRingCount;
    double            radius  = isShown ? PlatterGeometry::GetRingMiddle (m_context.head.quarterTrack) * view.outerRadiusPx : 0.0;
    float             x       = 0.0f;
    float             y       = 0.0f;



    PlatterGeometry::ProjectAt (view, InspectorViewModel::kHeadSide - view.rotation, radius, x, y);
    outPointPx.x = static_cast<LONG> (std::lround (x));
    outPointPx.y = static_cast<LONG> (std::lround (y));

    return isShown;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterView::PaintIndexLabel
//
//  The index mark's label off the disk: the nearest place to the mark, at
//  30 degrees or more from it, where the label is in the view, clear of the corner
//  buttons and off the disk. The line runs toward the label's center and stops
//  one gap short of the mark and of the letters.
//
////////////////////////////////////////////////////////////////////////////////

void PlatterView::PaintIndexLabel (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, const PlatterPlacement & view) const
{
    static constexpr int                   kTries  = 40;
    static constexpr std::array<float, 6>  kAngles = { 0.5236f, 0.7854f, 1.0472f, 1.309f, 1.5708f, 1.8326f };



    float   textPx = m_scaler.ToPxf (kSmallDip);
    float   w      = m_scaler.ToPxf (s_kIndexLabelDip);
    float   h      = textPx * 1.5f;
    float   step   = m_scaler.ToPxf (s_kIndexStepDip);
    float   gap    = m_scaler.ToPxf (s_kIndexGapDip);
    float   away   = m_scaler.ToPxf (s_kIndexLineDip) + 2 * gap + h / 2;
    double  rim    = view.outerRadiusPx + 2.0f + m_scaler.ToPxf (s_kIndexMarkDip);
    float   tipX   = 0.0f;
    float   tipY   = 0.0f;
    float   nextX  = 0.0f;
    float   nextY  = 0.0f;
    float   outX   = 0.0f;
    float   outY   = 0.0f;
    float   cx     = 0.0f;
    float   cy     = 0.0f;
    float   len    = 0.0f;
    float   textW  = 0.0f;
    float   textH  = 0.0f;
    bool    isDone = false;



    PlatterGeometry::ProjectAt (view, 0.0, rim, tipX, tipY);
    PlatterGeometry::ProjectAt (view, 0.25 / (s_kTwoPi * rim) * 4.0, rim, nextX, nextY);
    PlatterGeometry::ProjectAt (view, 0.0, rim + 1.0, outX, outY);

    len   = std::max (std::hypot (nextX - tipX, nextY - tipY), 1e-3f);
    nextX = (nextX - tipX) / len;
    nextY = (nextY - tipY) / len;
    len   = std::max (std::hypot (outX - tipX, outY - tipY), 1e-3f);
    outX  = (outX - tipX) / len;
    outY  = (outY - tipY) / len;

    text.MeasureString (L"Index", textPx, DxuiTheme::kBodyFace, textW, textH);

    if (tipX < m_boundsDip.left || tipX > m_boundsDip.right || tipY < m_boundsDip.top || tipY > m_boundsDip.bottom)
    {
        return;
    }

    for (int k = 0; k < kTries && !isDone; k++)
    {
        for (float angle : kAngles)
        {
            for (float side : { 1.0f, -1.0f })
            {
                float  ux    = outX * std::cos (angle) + side * nextX * std::sin (angle);
                float  uy    = outY * std::cos (angle) + side * nextY * std::sin (angle);
                float  dist  = away + step * k;
                float  dx    = ux * dist;
                float  dy    = uy * dist;
                bool   isOff = (dx * outX + dy * outY) / dist <= s_kIndexMaxCos;

                cx = tipX + dx;
                cy = tipY + dy;

                if (!isDone && isOff && IsIndexLabelClear (view, cx, cy, w, h))
                {
                    float  letters = (dy > 0.0f) ? textPx * s_kIndexAboveEm : textPx * s_kIndexBelowEm;
                    float  scale   = std::min ((std::abs (dx) > 1e-3f) ? (textW / 2 + gap) / std::abs (dx) : FLT_MAX,
                                               (std::abs (dy) > 1e-3f) ? (letters + gap) / std::abs (dy) : FLT_MAX);

                    isDone = true;

                    if (dist * (1.0f - scale) > gap)
                    {
                        painter.DrawLine (tipX + ux * gap, tipY + uy * gap, cx - dx * scale, cy - dy * scale, 1.0f, theme.ForegroundMuted());
                    }

                    text.DrawString (L"Index", cx - w / 2, cy - h / 2, w, h, theme.ForegroundMuted(), textPx, DxuiTheme::kBodyFace, DxuiTextHAlign::Center,
                                     DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
                }
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterView::IsIndexStill
//
//  Whether the disk has been in one place on screen for s_kIndexStillMs, as a
//  label that hops around a turning disk can't be read.
//
////////////////////////////////////////////////////////////////////////////////

bool PlatterView::IsIndexStill (const PlatterPlacement & view)
{
    int64_t  now     = static_cast<int64_t> (GetTickCount64());
    bool     isMoved = view.centerXPx != m_indexView.centerXPx || view.centerYPx != m_indexView.centerYPx || view.outerRadiusPx != m_indexView.outerRadiusPx ||
                       view.rotation != m_indexView.rotation || view.tilt != m_indexView.tilt;



    m_indexMovedMs = isMoved ? now : m_indexMovedMs;
    m_indexView    = view;

    return now - m_indexMovedMs >= s_kIndexStillMs;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterView::IsIndexLabelClear
//
////////////////////////////////////////////////////////////////////////////////

bool PlatterView::IsIndexLabelClear (const PlatterPlacement & view, float cx, float cy, float w, float h) const
{
    float   button = m_scaler.ToPxf (s_kIndexButtonDip);
    bool    isOk   = cx - w / 2 >= m_boundsDip.left && cx + w / 2 <= m_boundsDip.right && cy - h / 2 >= m_boundsDip.top && cy + h / 2 <= m_boundsDip.bottom &&
                     !(cy - h / 2 < m_boundsDip.top + button && (cx - w / 2 < m_boundsDip.left + button || cx + w / 2 > m_boundsDip.right - button));
    double  dx     = 0;
    double  dy     = 0;



    for (float sx : { -0.5f, 0.0f, 0.5f })
    {
        for (float sy : { -0.5f, 0.5f })
        {
            isOk = isOk && (!PlatterGeometry::Unproject (view, cx + sx * w, cy + sy * h, dx, dy) || std::hypot (dx, dy) > view.outerRadiusPx + 2.0);
        }
    }

    return isOk;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterView::PaintHead
//
//  The head marker, drawn as a head arm lying on the disk (FR-064, FR-152),
//  always at 6 o'clock as in a real drive: one translucent outline, as
//  PaintHeadShape draws it, that runs out past the rim. Around the head, a ring with a margin of arm around it has a clear
//  window over the platter under the head, and a crosshair in the window has
//  its center exactly on the head's quarter track and angle, its lines along
//  the radius and across it. The ring and crosshair are a little
//  translucent, and the arm is one tapered capsule, so its translucent fill
//  has no seams. Everything is laid out in the disk's plane and drawn
//  through the projection's map at the head, so the tilted view
//  foreshortens it with the disk; tilted, the arm has a soft shadow under
//  it. The arm's edge, the ring and the crosshair indicate idle, reading or
//  writing by color, and a blocked write adds a cross. The marker is drawn
//  over everything and is not hit-tested, so the pointer acts on the
//  platter under it.
//
////////////////////////////////////////////////////////////////////////////////

void PlatterView::PaintHead (IDxuiPainter & painter, const IDxuiTheme & theme, const PlatterPlacement & view) const
{
    const DiskInspectorColors &  colors = m_context.palette.colors;
    POINT                        eyeAt  = {};
    double                       angle  = 0.0;
    double                       radius = 0.0;
    float                        ring   = m_scaler.ToPxf (s_kHeadEyeDip);
    float                        line   = m_scaler.ToPxf (s_kSelectOutlineDip);
    float                        rimW   = line * 2.0f;
    float                        hole   = ring - rimW;
    float                        tip    = ring + m_scaler.ToPxf (s_kHeadMarginDip);
    float                        drop   = m_scaler.ToPxf (s_kHeadShadowDip);
    float                        cross  = hole * 0.7f;
    float                        gap    = std::max (hole * 0.18f, line);
    float                        ux     = 0.0f;
    float                        uy     = 0.0f;
    float                        reach  = 0.0f;
    float                        sx     = 0.0f;
    float                        sy     = 0.0f;
    float                        alpha  = painter.GetGlobalAlpha();
    uint32_t                     argb   = colors.headIdle;
    uint32_t                     body   = (theme.BackgroundElevated() & 0x00FFFFFFu) | s_kHeadBodyAlpha;
    uint32_t                     halo   = (theme.Background() & 0x00FFFFFFu) | s_kHeadHaloAlpha;
    std::array<float, 4>         map    = {};



    if (!GetHeadPoint (eyeAt))
    {
        return;
    }

    argb   = (m_context.head.activity == HeadActivity::Reading) ? colors.headReading
           : (m_context.head.activity == HeadActivity::Idle)    ? colors.headIdle
                                                                : colors.headWriting;
    angle  = InspectorViewModel::kHeadSide * s_kTwoPi;
    radius = PlatterGeometry::GetRingMiddle (m_context.head.quarterTrack) * view.outerRadiusPx;

    //  Outward along the radius, in the disk's plane, and the projection's
    //  map at the head, from a step in the plane to a step on screen.
    ux  = static_cast<float> (std::sin (angle));
    uy  = static_cast<float> (-std::cos (angle));
    map   = GetPlaneMap (view, radius * ux, radius * uy, sx, sy);
    reach = std::max (static_cast<float> (view.outerRadiusPx - radius) + tip, tip * s_kHeadMinReach);

    if (view.tilt != 0.0f)
    {
        PaintHeadShape (painter, view, radius, drop, tip, hole, reach, s_kHeadShadowArgb, 0.0f, 0);
    }

    PaintHeadShape (painter, view, radius, 0.0f, tip, hole, reach, body, line, argb);

    //  The window's ring and crosshair are a little translucent too.
    painter.SetGlobalAlpha (alpha * s_kHeadSightAlpha);

    //  The window's ring: a dark halo so it reads over any ring color, then
    //  its rim, each a circle in the plane.
    painter.FillTaperedCapsuleOnPlane (sx, sy, map, ux * s_kDotLength, uy * s_kDotLength, ring + line, ring + line, 0.0f, rimW + line * 2.0f, halo);
    painter.FillTaperedCapsuleOnPlane (sx, sy, map, ux * s_kDotLength, uy * s_kDotLength, ring, ring, 0.0f, rimW, argb);

    //  The crosshair, along the radius and across it, each line haloed and
    //  broken around the center, with a dot on the head's position.
    for (const std::array<float, 2> & d : { std::array<float, 2> { ux, uy }, std::array<float, 2> { -uy, ux } })
    {
        for (float sign : { 1.0f, -1.0f })
        {
            float  x0 = sx + sign * (map[0] * d[0] + map[2] * d[1]) * gap;
            float  y0 = sy + sign * (map[1] * d[0] + map[3] * d[1]) * gap;
            float  x1 = sx + sign * (map[0] * d[0] + map[2] * d[1]) * hole;
            float  y1 = sy + sign * (map[1] * d[0] + map[3] * d[1]) * hole;

            painter.DrawLine (x0, y0, x1, y1, line * 1.5f, halo);
            painter.DrawLine (x0, y0, x1, y1, line / 2.0f, argb);
        }
    }

    painter.FillTaperedCapsuleOnPlane (sx, sy, map, ux * s_kDotLength, uy * s_kDotLength, line * 0.75f, line * 0.75f, 0.0f, 0.0f, argb);

    if (m_context.head.activity == HeadActivity::WriteBlocked)
    {
        painter.DrawLine (sx - (map[0] + map[2]) * cross, sy - (map[1] + map[3]) * cross, sx + (map[0] + map[2]) * cross, sy + (map[1] + map[3]) * cross, line, argb);
        painter.DrawLine (sx - (map[0] - map[2]) * cross, sy - (map[1] - map[3]) * cross, sx + (map[0] - map[2]) * cross, sy + (map[1] - map[3]) * cross, line, argb);
    }

    painter.SetGlobalAlpha (alpha);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterView::GetHeadPlace
//
//  A point of the head block, by its distance along the radius and across it,
//  through the projection, so the block has the disk's perspective.
//
////////////////////////////////////////////////////////////////////////////////

void PlatterView::GetHeadPlace (const PlatterPlacement & view, double radius, float drop, float along, float across, float & outX, float & outY)
{
    PlatterGeometry::Project (view, across, radius + along, outX, outY);
    outY += drop;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterView::PaintHeadShape
//
//  The head's outline, the same wherever the head is placed: a rounded
//  tip around the head, widening at a fixed slope to a fixed width, then straight
//  out to the given length. Filled as a fan of quads between the clear window and the
//  outline, with every point through the projection, so the outline has the disk's
//  perspective and the translucent fill has no overlaps. With a line thickness,
//  the outline is also drawn.
//
////////////////////////////////////////////////////////////////////////////////

void PlatterView::PaintHeadShape (IDxuiPainter & painter, const PlatterPlacement & view, double radius, float drop, float tip, float hole, float reach, uint32_t argb, float line, uint32_t edge)
{
    static constexpr int  kSteps = 48;



    float                         wide = tip * s_kHeadWideShare;
    float                         cap  = (wide - tip) / s_kHeadTaper;
    vector<double>                turns;
    std::array<float, 8>          q    = {};
    float                         x    = 0.0f;
    float                         y    = 0.0f;
    float                         r    = 0.0f;
    float                         s    = 0.0f;
    float                         c    = 0.0f;
    float                         bend = static_cast<float> (std::atan2 (wide, cap));
    float                         end  = static_cast<float> (std::atan2 (wide, reach));



    for (int k = 0; k <= kSteps; k++)
    {
        turns.push_back (-s_kTwoPi / 2 + s_kTwoPi * k / kSteps);
    }

    for (float corner : { bend, end })
    {
        turns.push_back (corner);
        turns.push_back (-corner);
    }

    std::sort (turns.begin(), turns.end());

    for (size_t k = 0; k < turns.size(); k++)
    {
        s = static_cast<float> (std::abs (std::sin (turns[k])));
        c = static_cast<float> (std::cos (turns[k]));
        r = tip;

        if (c > 1e-4f)
        {
            float  slant = s - s_kHeadTaper * c;

            r = (slant > 1e-4f && c * tip / slant <= cap) ? tip / slant : (s > 1e-4f ? wide / s : reach / c);
            r = std::min (r, reach / c);
        }

        x = static_cast<float> (std::cos (turns[k]));
        y = static_cast<float> (std::sin (turns[k]));

        q[2] = q[4];
        q[3] = q[5];
        q[0] = q[6];
        q[1] = q[7];
        GetHeadPlace (view, radius, drop, x * r,    y * r,    q[4], q[5]);
        GetHeadPlace (view, radius, drop, x * hole, y * hole, q[6], q[7]);

        if (k > 0)
        {
            painter.FillConvexQuad (q[0], q[1], q[2], q[3], q[4], q[5], q[6], q[7], argb);

            if (line > 0.0f)
            {
                painter.DrawLine (q[2], q[3], q[4], q[5], line / 2.0f, edge);
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterView::GetPlaneMap
//
//  Where a point of the disk's plane falls on screen, and the projection's
//  map there from a step in the plane to a step on screen, by columns, from
//  one-pixel steps along each axis.
//
////////////////////////////////////////////////////////////////////////////////

std::array<float, 4> PlatterView::GetPlaneMap (const PlatterPlacement & view, double dx, double dy, float & outX, float & outY)
{
    float  xx = 0.0f;
    float  xy = 0.0f;
    float  yx = 0.0f;
    float  yy = 0.0f;



    PlatterGeometry::Project (view, dx,       dy,       outX, outY);
    PlatterGeometry::Project (view, dx + 1.0, dy,       xx,   xy);
    PlatterGeometry::Project (view, dx,       dy + 1.0, yx,   yy);

    return { xx - outX, xy - outY, yx - outX, yy - outY };
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterView::StrokeDiskCircle
//
//  Tilted, the circle is drawn in stretches that abut with no seam, its
//  width even all the way around.
//
////////////////////////////////////////////////////////////////////////////////

void PlatterView::StrokeDiskCircle (IDxuiPainter & painter, const PlatterPlacement & view, float radiusPx, float thicknessPx, uint32_t argb)
{
    double  eye = PlatterGeometry::kEyeDistance * std::max (static_cast<double> (view.outerRadiusPx), 1.0);
    int     k   = 0;



    if (view.tilt == 0.0f)
    {
        OutlineCircle (painter, view.centerXPx, view.centerYPx, radiusPx, thicknessPx, argb);
    }
    else
    {
        for (k = 0; k < s_kCirclePieces; k++)
        {
            painter.StrokeRingSector (view.centerXPx, view.centerYPx, static_cast<float> (eye), view.tilt, radiusPx, thicknessPx, s_kTwoPi * k / s_kCirclePieces,
                                      s_kTwoPi * (k + 1) / s_kCirclePieces, 3, argb);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterView::FillDiskCircle
//
//  Tilted, the circle is drawn as a ring stretch from the center out.
//
////////////////////////////////////////////////////////////////////////////////

void PlatterView::FillDiskCircle (IDxuiPainter & painter, const PlatterPlacement & view, float radiusPx, uint32_t argb)
{
    if (view.tilt == 0.0f)
    {
        painter.FillCircle (view.centerXPx, view.centerYPx, radiusPx, argb);
    }
    else
    {
        ShadeArc (painter, view, 0.0, 1.0, 0.0, radiusPx, argb, 1 | 2 | 4);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterView::OnTiltMouse
//
//  A right drag tilts the disk by how far it has gone up or down from the
//  press (FR-151), as PlatterGeometry::GetDragTilt calculates, and pans so the
//  point pressed stays under the pointer. A platter at fit doesn't pan.
//
////////////////////////////////////////////////////////////////////////////////

bool PlatterView::OnTiltMouse (const DxuiMouseEvent & ev)
{
    POINT    p         = ev.positionDip;
    bool     isHandled = false;
    float    x         = 0.0f;
    float    y         = 0.0f;



    switch (ev.kind)
    {
        case DxuiMouseEventKind::Down:
            if (ev.button == DxuiMouseButton::Right && PtInRect (&m_boundsDip, p))
            {
                m_isTilting = true;
                m_tiltAt    = p;
                m_pressTilt = m_context.model->GetTilt();
                m_isTiltOn  = PlatterGeometry::Unproject (MakeView(), p.x, p.y, m_tiltDx, m_tiltDy);
                isHandled   = true;
            }

            break;

        case DxuiMouseEventKind::Move:
            if (m_isTilting)
            {
                m_context.model->SetTilt (m_pressTilt + PlatterGeometry::GetDragTilt (m_context.model->GetFitPx (m_boundsDip), m_tiltAt, p));

                if (m_isTiltOn)
                {
                    PlatterGeometry::Project (MakeView(), m_tiltDx, m_tiltDy, x, y);
                    m_context.model->PanBy ({ (p.x - x) / std::max (m_context.model->GetFitPx (m_boundsDip), 1.0), (p.y - y) / std::max (m_context.model->GetFitPx (m_boundsDip), 1.0) });
                }

                isHandled = true;
            }

            break;

        case DxuiMouseEventKind::Up:
            isHandled   = m_isTilting && ev.button == DxuiMouseButton::Right;
            m_isTilting = m_isTilting && ev.button != DxuiMouseButton::Right;
            break;

        default:
            break;
    }

    return isHandled;
}
