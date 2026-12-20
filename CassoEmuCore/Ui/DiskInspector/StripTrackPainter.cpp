#include "Pch.h"

#include "Devices/Disk/Inspector/AddressDecoder.h"
#include "Devices/Disk/Inspector/InspectorFormat.h"
#include "Devices/Disk/Inspector/TrackAnalyzer.h"
#include "Core/UnicodeSymbols.h"
#include "Ui/DiskInspector/FluxTiming.h"
#include "Ui/DiskInspector/InspectorText.h"
#include "Ui/DiskInspector/StripTrackPainter.h"
#include "Ui/DiskInspector/OrphanFields.h"





static constexpr float     s_kLabelDip          = 11.0f;
static constexpr float     s_kPadDip            = 6.0f;
static constexpr float     s_kValueShare        = 0.4f;
static constexpr float     s_kDecodeValueShare  = 0.58f;
static constexpr float     s_kDecodeRows        = 2.0f;
static constexpr float     s_kLineInsetDip      = 3.0f;
static constexpr float     s_kLineStepDip       = 2.0f;
static constexpr float     s_kLineDip           = 1.5f;
static constexpr float     s_kSeamRuleDip       = 3.0f;
static constexpr float     s_kBracketDip        = 1.0f;
static constexpr float     s_kBracketGapDip     = 3.0f;
static constexpr float     s_kTickShare         = 0.45f;
static constexpr double    s_kTickTurn          = 0.0001;
static constexpr uint32_t  s_kBandAlpha         = 0xB0000000u;
static constexpr uint32_t  s_kPercentPatchAlpha = 0xD0000000u;
static constexpr LPCWSTR   s_kpszSeamLabel      = L"Write seam";
static constexpr uint32_t  s_kWaveShadeAlpha    = 0x48000000u;





////////////////////////////////////////////////////////////////////////////////
//
//  StripTrackPainter::PaintNibbles
//
//  Each nibble in its kind's color, or in Timing mode on a flux track its
//  cells' mean timing, with its value and then its kind once they fit
//  (FR-033, FR-035). Zoomed in far enough, the cells, and the timing line
//  on a flux track. Returns the width of a value's two digits.
//
////////////////////////////////////////////////////////////////////////////////

float StripTrackPainter::PaintNibbles (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, const TrackAnalysis & track, const StripGeometry & g) const
{
    const FramedTrack &          framed    = track.framed;
    RECT                         bar       = m_scene.bar;
    std::array<StripSegment, 2>  parts     = {};
    float                        top       = static_cast<float> (bar.top);
    float                        height    = static_cast<float> (bar.bottom - bar.top);
    float                        textPx    = m_scene.scaler.ToPxf (InspectorView::kSmallDip);
    bool                         isTimed   = StripHitTest::IsTimed (track);
    bool                         showCells = StripHitTest::GetCellPx (track, m_scene.context.model->GetStripSpan(), m_scene.GetWidth()) >= m_scene.scaler.ToPxf (StripHitTest::kCellDigitDip);
    bool                         hasAddr   = HasAddressFields (track);
    float                        valueH    = showCells ? height * GetValueShare (track) : height;
    size_t                       i         = 0;
    int                          count     = 0;
    int                          k         = 0;
    uint32_t                     color     = 0;
    float                        w         = 0;
    float                        textW     = 0;
    float                        textH     = 0;
    float                        digitsW   = 0;
    std::wstring                 label;



    struct StripValue
    {
        std::wstring  label;
        float         x        = 0.0f;
        float         width    = 0.0f;
        uint32_t      color    = 0;
    };

    struct StripDecode
    {
        std::array<AddressPart, AddressDecoder::kPartCount>  parts;
        int                                                  field   = -1;
        bool                                                 hasBody = false;
        float                                                x0      = 0.0f;
        float                                                x1      = 0.0f;
        float                                                bodyX0  = 0.0f;
        float                                                bodyX1  = 0.0f;
    };

    vector<StripValue>                                   values;
    vector<StripDecode>                                  decodes;
    std::array<AddressPart, AddressDecoder::kPartCount>  fieldParts;
    int                                                  field   = -1;
    bool                                                 isBody  = false;
    bool                                                 hasRoom = false;
    float                                                rowH    = 0;

    //  A value shows wherever its two digits fit, and a divider wherever a
    //  nibble is wide enough to tell from its neighbors, so a run of
    //  nibbles of one kind does not read as one block.
    text.MeasureString (L"FF", textPx, DxuiTheme::kMonoFace, digitsW, textH);

    for (i = 0; i + 1 < m_scene.hits.GetTurns().size(); i++)
    {
        count = g.GetSegments (m_scene.hits.GetTurns()[i], m_scene.hits.GetTurns()[i + 1] - m_scene.hits.GetTurns()[i], parts);
        color = m_scene.context.palette.GetNibbleColor (track, static_cast<int> (i), m_scene.context.isTimingMode, m_scene.context.timingRange);

        for (k = 0; k < count; k++)
        {
            w = parts[k].x1 - parts[k].x0;
            painter.FillRect (parts[k].x0, top, std::max (w, 1.0f), height, color);

            //  An address field's decoded address is centered on its body and
            //  may run across the whole field, prologue and epilogue too.
            field  = (hasAddr && i < track.fieldOfNibble.size()) ? track.fieldOfNibble[i] : -1;
            field  = (field >= 0 && track.fields[static_cast<size_t> (field)].role == FieldRole::Address) ? field : -1;
            isBody = field >= 0 && m_scene.context.analysis != nullptr &&
                     AddressDecoder::FindParts (track, m_scene.context.analysis->summary.commonVolume, static_cast<int> (i), fieldParts) >= 0;

            if (field >= 0 && (decodes.empty() || decodes.back().field != field))
            {
                decodes.push_back ({ {}, field, false, parts[k].x0, parts[k].x1, 0.0f, 0.0f });
            }

            if (field >= 0)
            {
                decodes.back().x0 = std::min (decodes.back().x0, parts[k].x0);
                decodes.back().x1 = std::max (decodes.back().x1, parts[k].x1);
            }

            if (isBody && !decodes.back().hasBody)
            {
                decodes.back().parts   = fieldParts;
                decodes.back().hasBody = true;
                decodes.back().bodyX0  = parts[k].x0;
            }

            if (isBody)
            {
                decodes.back().bodyX1 = parts[k].x1;
            }

            //  A nibble's width varies by up to a pixel with where it falls, and
            //  the hex zoom stop is exactly this width, so a pixel of slack
            //  puts every nibble's value on screen at that stop.
            if (w + 1.0f >= digitsW + m_scene.scaler.ToPxf (StripHitTest::kValuePadDip))
            {
                label = GetNibbleKindLabel (track.nibbleKinds[i]) + std::format (L": {:02X}", framed.nibbles[i].value)
                      + (i < track.isFailedChecksum.size() && track.isFailedChecksum[i] != 0 ? L", checksum failed" : L"");
                text.MeasureString (label.c_str(), textPx, DxuiTheme::kMonoFace, textW, textH);

                if (textW > w - m_scene.scaler.ToPxf (s_kPadDip))
                {
                    label = std::format (L"{:02X}", framed.nibbles[i].value);
                }

                values.push_back ({ label, parts[k].x0, w, color });
            }
        }
    }

    for (const RandomRegion & region : framed.randomRegions)
    {
        double  ra = TrackAnalyzer::GetAngle (track, region.startCell);
        double  rb = TrackAnalyzer::GetAngle (track, region.startCell + region.cellCount);

        count = g.GetSegments (ra, (rb > ra) ? rb - ra : rb + 1.0 - ra, parts);

        for (k = 0; k < count; k++)
        {
            painter.FillRect (parts[k].x0, top, std::max (parts[k].x1 - parts[k].x0, 1.0f), height, m_scene.context.palette.GetKindColor (PlatterKind::RandomBits));
        }
    }

    if (showCells)
    {
        PaintCells (painter, text, theme, track, g);
    }

    //  Zoomed in to cells, the line takes the cell band's empty upper row,
    //  until each cell's own timing fills that row in its place.
    if (isTimed && !showCells)
    {
        PaintTimingLine (painter, theme, track, g, top, top + height);
    }
    else if (isTimed && StripHitTest::GetCellPx (track, m_scene.context.model->GetStripSpan(), m_scene.GetWidth()) < m_scene.scaler.ToPxf (StripHitTest::kCellTimingDip))
    {
        PaintTimingLine (painter, theme, track, g, top + valueH, top + valueH + (height - valueH) / 2);
    }

    //  Each value on a patch of its nibble's color, so the timing line can't
    //  run through its digits. On a track with address fields, every value
    //  takes the upper half of the row when the row has room for the decoded
    //  addresses below, so values stay in line.
    hasRoom = hasAddr && valueH >= textH * s_kDecodeRows;
    rowH    = hasRoom ? valueH / 2 : valueH;

    for (const StripValue & value : values)
    {

        text.MeasureString (value.label.c_str(), textPx, DxuiTheme::kMonoFace, textW, textH);
        painter.FillRect (value.x + (value.width - textW) / 2, top + (rowH - textH) / 2, textW, textH, value.color);
        text.DrawString (value.label.c_str(), value.x, top, value.width, rowH, DiskInspectorPalette::GetTextColorOn (value.color), textPx, DxuiTheme::kMonoFace,
                         DxuiTextHAlign::Center, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
    }

    for (const StripDecode & decode : decodes)
    {
        if (hasRoom && decode.hasBody)
        {
            PaintDecode (text, theme, decode.parts, std::max (decode.x0, static_cast<float> (bar.left)), std::min (decode.x1, static_cast<float> (bar.right)),
                         (decode.bodyX0 + decode.bodyX1) / 2, top + valueH / 2, valueH / 2, textPx);
        }
    }

    return digitsW;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StripTrackPainter::PaintDecode
//
//  An address field's decoded volume, track, sector and checksum as one
//  block between two x positions, centered on a point where it can be, and
//  left out where it doesn't fit.
//  A wrong part is drawn on a red patch.
//
////////////////////////////////////////////////////////////////////////////////

void StripTrackPainter::PaintDecode (IDxuiTextRenderer & text, const IDxuiTheme & theme, const std::array<AddressPart, AddressDecoder::kPartCount> & parts,
                                     float x0, float x1, float center, float top, float height, float textPx) const
{
    float  textW  = 0;
    float  textH  = 0;
    float  gapW   = 0;
    float  totalW = 0;
    float  left   = 0;
    float  y      = 0;



    text.MeasureString (L" ", textPx, DxuiTheme::kMonoFace, gapW, textH);

    for (const AddressPart & part : parts)
    {
        text.MeasureString (part.shortLabel.c_str(), textPx, DxuiTheme::kMonoFace, textW, textH);
        totalW += textW;
    }

    totalW += gapW * (AddressDecoder::kPartCount - 1);

    if (totalW + gapW > x1 - x0)
    {
        return;
    }

    left = std::clamp (center - totalW / 2, x0 + gapW / 2, x1 - gapW / 2 - totalW);
    y    = top + (height - textH) / 2;

    text.FillRect (left - gapW / 2, y, totalW + gapW, textH, theme.Background());

    for (const AddressPart & part : parts)
    {
        text.MeasureString (part.shortLabel.c_str(), textPx, DxuiTheme::kMonoFace, textW, textH);

        if (part.isWrong)
        {
            text.FillRect (left - gapW / 4, y, textW + gapW / 2, textH, theme.ErrorForeground());
        }

        text.DrawString (part.shortLabel.c_str(), left, y, textW, textH, part.isWrong ? DiskInspectorPalette::GetTextColorOn (theme.ErrorForeground()) : theme.Foreground(),
                         textPx, DxuiTheme::kMonoFace, DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);

        left += textW + gapW;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  StripTrackPainter::HasAddressFields
//
////////////////////////////////////////////////////////////////////////////////

bool StripTrackPainter::HasAddressFields (const TrackAnalysis & track)
{
    return std::any_of (track.fields.begin(), track.fields.end(), [] (const LocatedField & f) { return f.role == FieldRole::Address; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  StripTrackPainter::GetValueShare
//
//  The share of the bar the value row takes when zoomed in to cells. A
//  track with address fields has a taller row, for the decoded addresses
//  under the values.
//
////////////////////////////////////////////////////////////////////////////////

float StripTrackPainter::GetValueShare (const TrackAnalysis & track)
{
    return HasAddressFields (track) ? s_kDecodeValueShare : s_kValueShare;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StripTrackPainter::PaintStretchLabels
//
//  Each stretch of one kind in view, labeled where the label fits: "Sync
//  20", "Address", "Data" (FR-035). Centered inside the stretch while the
//  bar has room; once nibble values fill the bar, in the label row at the
//  left of the stretch's visible part, clear of the sector label and the
//  write seam's label.
//
////////////////////////////////////////////////////////////////////////////////

void StripTrackPainter::PaintStretchLabels (IDxuiTextRenderer & text, const IDxuiTheme & theme, const TrackAnalysis & track, const StripGeometry & g, bool isInLabelRow) const
{
    RECT                          bar           = m_scene.bar;
    static constexpr PlatterKind  kKindColors[] = { PlatterKind::Sync, PlatterKind::AddressField, PlatterKind::DataField, PlatterKind::Other };



    std::array<StripSegment, 2>                          parts      = {};
    float                                                textPx     = m_scene.scaler.ToPxf (s_kLabelDip);
    float                                                pad        = m_scene.scaler.ToPxf (s_kPadDip);
    float                                                rowTop     = static_cast<float> (m_scene.bounds.top);
    float                                                rowH       = static_cast<float> (bar.top - m_scene.bounds.top) - m_scene.scaler.ToPxf (s_kSeamRuleDip);
    float                                                textW      = 0;
    float                                                textH      = 0;
    float                                                clearW     = 0;
    std::wstring                                         label;



    for (const NibbleSection & section : m_scene.hits.GetSections())
    {
        int     end   = section.firstNibble + section.count;
        double  a     = m_scene.hits.GetTurns()[static_cast<size_t> (section.firstNibble)];
        double  b     = (end < static_cast<int> (m_scene.hits.GetTurns().size())) ? m_scene.hits.GetTurns()[static_cast<size_t> (end)] : m_scene.hits.GetTurns().back();
        int     count = g.GetSegments (a, b - a, parts);

        switch (section.kind)
        {
            case NibbleSectionKind::Sync:    label = std::format (L"Sync {}", section.count);  break;
            case NibbleSectionKind::Address: label = L"Address";                               break;
            case NibbleSectionKind::Data:    label = L"Data";                                  break;
            default:                         label = std::format (L"Other {}", section.count); break;
        }

        text.MeasureString (label.c_str(), textPx, DxuiTheme::kBodyFace, textW, textH);

        for (int k = 0; k < count; k++)
        {
            float  x0 = std::max (parts[k].x0, static_cast<float> (bar.left));
            float  x1 = std::min (parts[k].x1, static_cast<float> (bar.right));

            if (isInLabelRow || HasNibbleValues (text, g, section))
            {
                clearW = GetLabelRowClearance (text, track, g, x0, x1, textW);

                if (x1 - x0 >= clearW + textW + 2 * pad)
                {
                    text.DrawString (label.c_str(), x0 + clearW + pad, rowTop, x1 - x0 - clearW - pad, rowH, theme.ForegroundMuted(), textPx,
                                     DxuiTheme::kBodyFace, DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
                }
            }
            else if (x1 - x0 >= textW + 2 * pad)
            {
                text.DrawString (label.c_str(), x0, static_cast<float> (bar.top), x1 - x0, static_cast<float> (bar.bottom - bar.top),
                                 DiskInspectorPalette::GetTextColorOn (m_scene.context.palette.GetKindColor (kKindColors[static_cast<size_t> (section.kind)])), textPx,
                                 DxuiTheme::kBodyFace, DxuiTextHAlign::Center, DxuiTextVAlign::Center, DxuiFontWeight::SemiBold, false);
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  StripTrackPainter::HasNibbleValues
//
//  Whether any nibble of a stretch is wide enough in view for PaintNibbles
//  to draw its value, so the stretch's label belongs in the label row.
//
////////////////////////////////////////////////////////////////////////////////

bool StripTrackPainter::HasNibbleValues (IDxuiTextRenderer & text, const StripGeometry & g, const NibbleSection & section) const
{
    const vector<double> &       turns   = m_scene.hits.GetTurns();
    std::array<StripSegment, 2>  parts   = {};
    float                        digitsW = 0;
    float                        textH   = 0;
    float                        needW   = 0;
    bool                         isFound = false;



    text.MeasureString (L"FF", m_scene.scaler.ToPxf (InspectorView::kSmallDip), DxuiTheme::kMonoFace, digitsW, textH);
    needW = digitsW + m_scene.scaler.ToPxf (StripHitTest::kValuePadDip);

    for (int i = section.firstNibble; !isFound && i < section.firstNibble + section.count && i + 1 < static_cast<int> (turns.size()); i++)
    {
        int  count = g.GetSegments (turns[static_cast<size_t> (i)], turns[static_cast<size_t> (i) + 1] - turns[static_cast<size_t> (i)], parts);

        for (int k = 0; k < count; k++)
        {
            if (parts[k].x1 - parts[k].x0 + 1.0f >= needW)
            {
                isFound = true;
            }
        }
    }

    return isFound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StripTrackPainter::GetLabelRowClearance
//
//  How far from the left of a stretch's visible part its label in the
//  label row starts: past each sector or orphan data field label in its
//  way, and past the write seam's label over the seam.
//
////////////////////////////////////////////////////////////////////////////////

float StripTrackPainter::GetLabelRowClearance (IDxuiTextRenderer & text, const TrackAnalysis & track, const StripGeometry & g, float x0, float x1, float labelW) const
{
    std::array<StripSegment, 2>      seams  = {};
    int                              count  = m_scene.hits.GetSeamSegments (track, g, seams);
    float                            textPx = m_scene.scaler.ToPxf (s_kLabelDip);
    float                            pad    = m_scene.scaler.ToPxf (s_kPadDip);
    float                            clearW = 0;
    float                            textW  = 0;
    float                            textH  = 0;
    vector<std::pair<float, float>>  spans  = GetBracketLabelSpans (text, track, g);



    text.MeasureString (s_kpszSeamLabel, textPx, DxuiTheme::kBodyFace, textW, textH);

    for (int k = 0; k < count; k++)
    {
        if (seams[k].x1 > x0 && seams[k].x0 < x1 && seams[k].x1 - seams[k].x0 >= textW + pad)
        {
            spans.emplace_back ((seams[k].x0 + seams[k].x1 - textW) / 2, (seams[k].x0 + seams[k].x1 + textW) / 2);
        }
    }

    std::sort (spans.begin(), spans.end());

    for (const std::pair<float, float> & span : spans)
    {
        if (span.first < x0 + clearW + labelW + 2 * pad && span.second > x0 + clearW)
        {
            clearW = span.second - x0;
        }
    }

    return clearW;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StripTrackPainter::GetBracketLabelSpans
//
//  The left and right edge of each sector and orphan data field label that
//  PaintLabels draws.
//
////////////////////////////////////////////////////////////////////////////////

vector<std::pair<float, float>> StripTrackPainter::GetBracketLabelSpans (IDxuiTextRenderer & text, const TrackAnalysis & track, const StripGeometry & g) const
{
    std::array<StripSegment, 2>      parts  = {};
    vector<float>                    starts = GetLabelStarts (track, g);
    vector<std::pair<float, float>>  spans;
    float                            gap    = m_scene.scaler.ToPxf (s_kBracketGapDip);
    std::wstring                     symbol = DiskInspectorPalette::GetStateSymbol (SectorState::BadAddress);
    float                            right  = 0;
    float                            labelW = 0;
    int                              count  = 0;
    double                           a      = 0;
    double                           b      = 0;
    std::wstring                     label;



    for (size_t s = 0; s < track.sectors.size(); s++)
    {
        count = m_scene.hits.GetSectorParts (track, g, static_cast<int> (s), a, b, parts);

        for (int k = 0; k < count; k++)
        {
            right  = GetLabelRight (starts, parts[k].x0, parts[k].x1);
            labelW = GetSectorLabel (text, track.sectors[s], right - parts[k].x0 - 2 * gap, label);

            if (labelW > 0)
            {
                spans.emplace_back (parts[k].x0, parts[k].x0 + gap + labelW);
            }
        }
    }

    for (int f : OrphanFields::Find (track))
    {
        count = GetOrphanParts (track, g, f, parts);

        for (int k = 0; k < count; k++)
        {
            right  = GetLabelRight (starts, parts[k].x0, parts[k].x1);
            labelW = GetFittingLabel (text, { symbol + L" No address field", symbol + L" No address", symbol }, right - parts[k].x0 - 2 * gap, label);

            if (labelW > 0)
            {
                spans.emplace_back (parts[k].x0, parts[k].x0 + gap + labelW);
            }
        }
    }

    return spans;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StripTrackPainter::GetOrphanParts
//
//  The visible parts of an orphan data field's bracket. Returns their
//  count, 0 when the field is out of range.
//
////////////////////////////////////////////////////////////////////////////////

int StripTrackPainter::GetOrphanParts (const TrackAnalysis & track, const StripGeometry & g, int field, std::array<StripSegment, 2> & parts) const
{
    const vector<double> &  turns = m_scene.hits.GetTurns();
    const LocatedField &    found = track.fields[static_cast<size_t> (field)];
    int                     end   = found.firstNibble + found.nibbleCount;
    int                     count = 0;
    double                  a     = 0;
    double                  b     = 0;



    if (!turns.empty() && found.firstNibble < static_cast<int> (turns.size()))
    {
        a     = turns[static_cast<size_t> (found.firstNibble)];
        b     = (end < static_cast<int> (turns.size())) ? turns[static_cast<size_t> (end)] : turns.back();
        count = g.GetSegments (a, b - a - std::floor (b - a), parts);
    }

    return count;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StripTrackPainter::PaintCells
//
//  Under the values, a band with each cell in view: its 1 or 0 with a
//  pulse over each 1, and on a flux track its own timing once that fits
//  (FR-035).
//
////////////////////////////////////////////////////////////////////////////////

void StripTrackPainter::PaintCells (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, const TrackAnalysis & track, const StripGeometry & g) const
{
    const FramedTrack &          framed     = track.framed;
    RECT                         bar        = m_scene.bar;
    std::array<StripSegment, 2>  parts      = {};
    float                        height     = static_cast<float> (bar.bottom - bar.top);
    float                        bandTop    = static_cast<float> (bar.top) + height * GetValueShare (track);
    float                        bandH      = static_cast<float> (bar.bottom) - bandTop;
    float                        rowH       = bandH / 2;
    float                        textPx     = m_scene.scaler.ToPxf (InspectorView::kSmallDip);
    bool                         showTiming = StripHitTest::IsTimed (track) && StripHitTest::GetCellPx (track, m_scene.context.model->GetStripSpan(), m_scene.GetWidth()) >= m_scene.scaler.ToPxf (StripHitTest::kCellTimingDip);
    uint32_t                     first      = FluxTiming::GetCellAt (m_scene.hits.GetCellTurns(), g.GetTurn (static_cast<float> (bar.left)));
    uint32_t                     inView     = static_cast<uint32_t> (m_scene.GetWidth() / std::max (StripHitTest::GetCellPx (track, m_scene.context.model->GetStripSpan(), m_scene.GetWidth()), 1.0f)) + 2;
    uint32_t                     n          = 0;
    uint32_t                     cell       = 0;
    int                          count      = 0;
    int                          k          = 0;
    float                        cx         = 0;
    uint32_t                     band       = (theme.Background() & 0x00FFFFFFu) | s_kBandAlpha;



    painter.FillRect (static_cast<float> (bar.left), bandTop, m_scene.GetWidth(), bandH, band);

    for (n = 0; n < inView && n < framed.cellCount; n++)
    {
        cell  = (first + n) % framed.cellCount;
        count = g.GetSegments (m_scene.hits.GetCellTurns()[cell], m_scene.hits.GetCellTurns()[cell + 1] - m_scene.hits.GetCellTurns()[cell], parts);

        for (k = 0; k < count; k++)
        {
            cx = (parts[k].x0 + parts[k].x1) / 2;

            if (framed.cells[cell] != 0)
            {
                painter.DrawLine (cx, bandTop + m_scene.scaler.ToPxf (2.0f), cx, bandTop + rowH, m_scene.scaler.ToPxf (1.5f), theme.Foreground());
            }

            text.DrawString (framed.cells[cell] != 0 ? L"1" : L"0", parts[k].x0, bandTop + rowH, parts[k].x1 - parts[k].x0, rowH, theme.Foreground(), textPx,
                             DxuiTheme::kMonoFace, DxuiTextHAlign::Center, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);

            if (showTiming)
            {
                std::wstring  percent = InspectorFormat::FormatPercent (FluxTiming::GetDeviation (framed.cellTicks[cell]));
                float         textW   = 0.0f;
                float         textH   = 0.0f;

                //  On a patch, so the cell's tick can't run through its digits.
                text.MeasureString (percent.c_str(), textPx, DxuiTheme::kBodyFace, textW, textH);
                painter.FillRect (cx - textW / 2, bandTop + (rowH - textH) / 2, textW, textH, (theme.Background() & 0x00FFFFFFu) | s_kPercentPatchAlpha);
                text.DrawString (percent.c_str(), parts[k].x0, bandTop,
                                 parts[k].x1 - parts[k].x0, rowH, theme.Foreground(), textPx, DxuiTheme::kBodyFace, DxuiTextHAlign::Center,
                                 DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  StripTrackPainter::PaintTimingLine
//
//  On a flux track, the mean cell timing under each few pixels, nominal in
//  the middle of the band from top to bottom, slow above and fast below,
//  with the timing range filling it. In Timing mode it is a waveform over
//  the colored bands, the area below the line shaded (FR-033).
//
////////////////////////////////////////////////////////////////////////////////

void StripTrackPainter::PaintTimingLine (IDxuiPainter & painter, const IDxuiTheme & theme, const TrackAnalysis & track, const StripGeometry & g, float top, float bottom) const
{
    RECT      bar    = m_scene.bar;
    float     inset  = m_scene.scaler.ToPxf (s_kLineInsetDip);
    float     mid    = (top + bottom) / 2.0f;
    float     half   = std::max ((bottom - top) / 2.0f - inset, 1.0f);
    float     step   = m_scene.scaler.ToPxf (s_kLineStepDip);
    float     thick  = m_scene.scaler.ToPxf (s_kLineDip);
    float     x      = static_cast<float> (bar.left);
    float     prevX  = 0;
    float     prevY  = 0;
    float     y      = 0;
    uint32_t  a      = 0;
    uint32_t  b      = 0;
    double    t      = 0;
    bool      isPrev = false;
    bool      isWave = m_scene.context.isTimingMode;
    uint32_t  shade  = (theme.Foreground() & 0x00FFFFFFu) | s_kWaveShadeAlpha;



    painter.DrawLine (static_cast<float> (bar.left), mid, static_cast<float> (bar.right), mid, 1.0f, theme.Border());

    for (x = static_cast<float> (bar.left); x < bar.right; x += step)
    {
        a = FluxTiming::GetCellAt (m_scene.hits.GetCellTurns(), g.GetTurn (x));
        b = FluxTiming::GetCellAt (m_scene.hits.GetCellTurns(), g.GetTurn (std::min (x + step, static_cast<float> (bar.right))));
        t = std::clamp (FluxTiming::GetMeanDeviation (track, a, (b == a) ? a + 1 : b) / std::max (m_scene.context.timingRange, 1e-6), -1.0, 1.0);
        y = mid - static_cast<float> (t) * half;

        if (isPrev && isWave)
        {
            painter.FillConvexQuad (prevX, prevY, x + step / 2, y, x + step / 2, bottom, prevX, bottom, shade);
        }

        if (isPrev)
        {
            painter.DrawLine (prevX, prevY, x + step / 2, y, isWave ? thick * 1.5f : thick, theme.Foreground());
        }

        prevX  = x + step / 2;
        prevY  = y;
        isPrev = true;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  StripTrackPainter::PaintSeam
//
//  The longest sync run, the likely write seam (FR-033): a rule along the
//  bottom of the label row, with its label over it where that fits.
//
////////////////////////////////////////////////////////////////////////////////

void StripTrackPainter::PaintSeam (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, const TrackAnalysis & track, const StripGeometry & g) const
{
    RECT                         bar    = m_scene.bar;
    std::array<StripSegment, 2>  parts  = {};
    int                          count  = m_scene.hits.GetSeamSegments (track, g, parts);
    float                        rule   = m_scene.scaler.ToPxf (s_kSeamRuleDip);
    float                        textPx = m_scene.scaler.ToPxf (s_kLabelDip);
    float                        textW  = 0;
    float                        textH  = 0;
    int                          k      = 0;



    text.MeasureString (s_kpszSeamLabel, textPx, DxuiTheme::kBodyFace, textW, textH);

    for (k = 0; k < count; k++)
    {
        painter.FillRect (parts[k].x0, static_cast<float> (bar.top) - rule - 1.0f, std::max (parts[k].x1 - parts[k].x0, 1.0f), rule, theme.ForegroundMuted());

        if (parts[k].x1 - parts[k].x0 >= textW + m_scene.scaler.ToPxf (s_kPadDip))
        {
            text.DrawString (s_kpszSeamLabel, parts[k].x0, static_cast<float> (m_scene.bounds.top), parts[k].x1 - parts[k].x0,
                             static_cast<float> (bar.top - m_scene.bounds.top) - rule, theme.ForegroundMuted(), textPx, DxuiTheme::kBodyFace,
                             DxuiTextHAlign::Center, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  StripTrackPainter::PaintLabels
//
//  Each sector bracketed in the label row from its address prologue to the
//  end of its data epilogue, with its state's symbol and "Sector $N" at the
//  left of the bracket's visible part, and the selected sector outlined.
//
////////////////////////////////////////////////////////////////////////////////

void StripTrackPainter::PaintLabels (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, const TrackAnalysis & track, const StripGeometry & g) const
{
    RECT                         bar      = m_scene.bar;
    std::array<StripSegment, 2>  parts    = {};
    std::array<StripSegment, 2>  ticks    = {};
    int                          count    = 0;
    int                          k        = 0;
    size_t                       s        = 0;
    float                        rowTop   = static_cast<float> (m_scene.bounds.top);
    float                        line     = m_scene.scaler.ToPxf (s_kBracketDip);
    float                        ruleY    = static_cast<float> (bar.top) - line - 1.0f;
    float                        tickTop  = rowTop + (ruleY - rowTop) * s_kTickShare;
    float                        gap      = m_scene.scaler.ToPxf (s_kBracketGapDip);
    float                        thick    = m_scene.scaler.ToPxf (StripPaintScene::kOutlineDip);
    float                        labelW   = 0;
    double                       a        = 0;
    double                       b        = 0;
    vector<float>                starts   = GetLabelStarts (track, g);
    float                        right    = 0;
    std::wstring                 label;



    for (s = 0; s < track.sectors.size(); s++)
    {
        const AnalyzedSector &  sector = track.sectors[s];

        count = m_scene.hits.GetSectorParts (track, g, static_cast<int> (s), a, b, parts);

        for (k = 0; k < count; k++)
        {
            painter.DrawLine (parts[k].x0, ruleY, parts[k].x1, ruleY, line, theme.ForegroundMuted());
            right  = GetLabelRight (starts, parts[k].x0, parts[k].x1);
            labelW = GetSectorLabel (text, sector, right - parts[k].x0 - 2 * gap, label);

            if (labelW > 0)
            {
                text.DrawString (label.c_str(), parts[k].x0 + gap, rowTop, right - parts[k].x0 - gap, ruleY - rowTop, m_scene.context.palette.GetStateColor (sector.state),
                                 m_scene.scaler.ToPxf (s_kLabelDip), DxuiTheme::kBodyFace, DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::SemiBold, false);
            }
        }

        //  A tick at each end of the bracket that is in view.
        for (double at : { a, b - s_kTickTurn })
        {
            for (k = 0; k < g.GetSegments (at, s_kTickTurn, ticks); k++)
            {
                float  x = (at == a) ? ticks[k].x0 : ticks[k].x1;

                painter.DrawLine (x, tickTop, x, ruleY + line / 2, line, theme.ForegroundMuted());
            }
        }

        if (static_cast<int> (s) == m_scene.context.model->GetSectorIndex())
        {
            for (k = 0; k < count; k++)
            {
                painter.OutlineRect (parts[k].x0, static_cast<float> (bar.top), parts[k].x1 - parts[k].x0, static_cast<float> (bar.bottom - bar.top), thick, theme.Accent());
            }
        }
    }

    PaintOrphanLabels (painter, text, theme, track, g, starts);
}





////////////////////////////////////////////////////////////////////////////////
//
//  StripTrackPainter::PaintOrphanLabels
//
//  Each data field with no address field before it, bracketed in the label
//  row as a sector is, in the bad address's color.
//
////////////////////////////////////////////////////////////////////////////////

void StripTrackPainter::PaintOrphanLabels (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, const TrackAnalysis & track,
                                           const StripGeometry & g, const vector<float> & starts) const
{
    const vector<double> &       turns   = m_scene.hits.GetTurns();
    std::array<StripSegment, 2>  parts   = {};
    std::array<StripSegment, 2>  ticks   = {};
    int                          count   = 0;
    int                          k       = 0;
    float                        rowTop  = static_cast<float> (m_scene.bounds.top);
    float                        line    = m_scene.scaler.ToPxf (s_kBracketDip);
    float                        ruleY   = static_cast<float> (m_scene.bar.top) - line - 1.0f;
    float                        tickTop = rowTop + (ruleY - rowTop) * s_kTickShare;
    float                        gap     = m_scene.scaler.ToPxf (s_kBracketGapDip);
    std::wstring                 symbol  = DiskInspectorPalette::GetStateSymbol (SectorState::BadAddress);
    uint32_t                     color   = m_scene.context.palette.GetStateColor (SectorState::BadAddress);
    float                        right   = 0;
    std::wstring                 label;



    for (int f : OrphanFields::Find (track))
    {
        const LocatedField &  field = track.fields[static_cast<size_t> (f)];
        int                   end   = field.firstNibble + field.nibbleCount;
        double                a     = 0;
        double                b     = 0;

        if (turns.empty() || field.firstNibble >= static_cast<int> (turns.size()))
        {
            continue;
        }

        a     = turns[static_cast<size_t> (field.firstNibble)];
        b     = (end < static_cast<int> (turns.size())) ? turns[static_cast<size_t> (end)] : turns.back();
        count = g.GetSegments (a, b - a - std::floor (b - a), parts);

        for (k = 0; k < count; k++)
        {
            painter.DrawLine (parts[k].x0, ruleY, parts[k].x1, ruleY, line, theme.ForegroundMuted());
            right = GetLabelRight (starts, parts[k].x0, parts[k].x1);

            if (GetFittingLabel (text, { symbol + L" No address field", symbol + L" No address", symbol }, right - parts[k].x0 - 2 * gap, label) > 0)
            {
                text.DrawString (label.c_str(), parts[k].x0 + gap, rowTop, right - parts[k].x0 - gap, ruleY - rowTop, color, m_scene.scaler.ToPxf (s_kLabelDip),
                                 DxuiTheme::kBodyFace, DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::SemiBold, false);
            }
        }

        for (double at : { a, b - s_kTickTurn })
        {
            for (k = 0; k < g.GetSegments (at, s_kTickTurn, ticks); k++)
            {
                float  x = (at == a) ? ticks[k].x0 : ticks[k].x1;

                painter.DrawLine (x, tickTop, x, ruleY + line / 2, line, theme.ForegroundMuted());
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  StripTrackPainter::GetLabelStarts
//
//  The left edge of every sector and orphan data field bracket in view, so
//  a label stops short of the next bracket's label.
//
////////////////////////////////////////////////////////////////////////////////

vector<float> StripTrackPainter::GetLabelStarts (const TrackAnalysis & track, const StripGeometry & g) const
{
    std::array<StripSegment, 2>  parts  = {};
    vector<float>                starts;
    int                          count  = 0;
    int                          k      = 0;
    double                       a      = 0;
    double                       b      = 0;



    for (size_t s = 0; s < track.sectors.size(); s++)
    {
        count = m_scene.hits.GetSectorParts (track, g, static_cast<int> (s), a, b, parts);

        for (k = 0; k < count; k++)
        {
            starts.push_back (parts[k].x0);
        }
    }

    for (int f : OrphanFields::Find (track))
    {
        count = GetOrphanParts (track, g, f, parts);

        for (k = 0; k < count; k++)
        {
            starts.push_back (parts[k].x0);
        }
    }

    return starts;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StripTrackPainter::GetLabelRight
//
//  The right edge for a label in the bracket from x0 to x1: x1, or the
//  nearest bracket start past x0 when one falls inside.
//
////////////////////////////////////////////////////////////////////////////////

float StripTrackPainter::GetLabelRight (const vector<float> & starts, float x0, float x1)
{
    float  right = x1;



    for (float start : starts)
    {
        if (start > x0 && start < right)
        {
            right = start;
        }
    }

    return right;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StripTrackPainter::GetNibbleKindLabel
//
//  A nibble's kind as its value's label in the bar: the kind as the legend
//  lists it, with an address or data field's body as just "Address" or
//  "Data".
//
////////////////////////////////////////////////////////////////////////////////

std::wstring StripTrackPainter::GetNibbleKindLabel (NibbleKind kind)
{
    std::wstring  label;



    switch (kind)
    {
        case NibbleKind::AddressField: label = L"Address";                                    break;
        case NibbleKind::DataField:    label = L"Data";                                       break;
        default:                       label = InspectorText::FormatNibbleKind (kind, false); break;
    }

    return label;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StripTrackPainter::GetSectorLabel
//
//  A sector's label in its bracket: its state's symbol and "Sector $N", or
//  the symbol and "$N" where that is all that fits in the width given.
//  Returns the label's width, or 0 when neither fits.
//
////////////////////////////////////////////////////////////////////////////////

float StripTrackPainter::GetSectorLabel (IDxuiTextRenderer & text, const AnalyzedSector & sector, float widthPx, std::wstring & outLabel) const
{
    std::wstring  symbol = DiskInspectorPalette::GetStateSymbol (sector.state);
    std::wstring  number = InspectorFormat::FormatSector (sector.sector);



    return GetFittingLabel (text, { symbol + L" Sector " + number, symbol + L" " + number }, widthPx, outLabel);
}





////////////////////////////////////////////////////////////////////////////////
//
//  StripTrackPainter::GetFittingLabel
//
//  The first of the labels, longest first, that fits in the width given.
//  Returns its width, or 0 when none fits.
//
////////////////////////////////////////////////////////////////////////////////

float StripTrackPainter::GetFittingLabel (IDxuiTextRenderer & text, std::initializer_list<std::wstring> labels, float widthPx, std::wstring & outLabel) const
{
    float  textPx = m_scene.scaler.ToPxf (s_kLabelDip);
    float  textW  = 0;
    float  textH  = 0;
    float  fitW   = 0;



    outLabel.clear();

    for (const std::wstring & label : labels)
    {
        text.MeasureString (label.c_str(), textPx, DxuiTheme::kBodyFace, textW, textH);

        if (outLabel.empty() && textW <= widthPx)
        {
            outLabel = label;
            fitW     = textW;
        }
    }

    return fitW;
}
