#include "Pch.h"

#include "Ui/DiskInspector/Views/NibblesView.h"
#include "Devices/Disk/DiskFieldFormat.h"
#include "Devices/Disk/Inspector/AddressDecoder.h"
#include "Ui/DiskInspector/ComparisonText.h"
#include "Ui/DiskInspector/DiskInspectorPalette.h"
#include "Ui/DiskInspector/InspectorText.h"
#include "Ui/DiskInspector/InspectorTip.h"
#include "Ui/DiskInspector/PlatterCells.h"





static constexpr uint32_t  s_kRangeAlpha      = 0x60000000u;
static constexpr uint32_t  s_kDimMatch        = 0x99000000u;
static constexpr uint32_t  s_kHitAlpha        = 0x60000000u;
static constexpr int       s_kWheelLines      = 3;
static constexpr float     s_kSelectDip       = 2.0f;
static constexpr Byte      s_kSyncValue       = 0xFF;
static constexpr uint32_t  s_kPanelArgb       = 0xFF0C140Fu;
static constexpr uint32_t  s_kHeaderArgb      = 0xFF1A2530u;
static constexpr float     s_kPanelRadiusDip  = 6.0f;
static constexpr float     s_kPanelPadDip     = 8.0f;
static constexpr float     s_kStripeDip       = 3.0f;
static constexpr float     s_kChevronDip      = 22.0f;
static constexpr float     s_kHeaderGapDip    = 2.0f;
static constexpr LPCWSTR   s_kpszGlyphFace    = L"Segoe MDL2 Assets";
static constexpr LPCWSTR   s_kpszChevronOpen  = L"\xE70D";
static constexpr LPCWSTR   s_kpszChevronShut  = L"\xE76C";





////////////////////////////////////////////////////////////////////////////////
//
//  NibblesView::Rebuild
//
//  The sections and lines for the selected track, rebuilt when the track,
//  its nibble count, the row width or a kind's open state changes. A track
//  analyzed again can be at the same address, so the address alone misses
//  it.
//
////////////////////////////////////////////////////////////////////////////////

void NibblesView::Rebuild() const
{
    const TrackAnalysis *  track   = m_context.GetTrack();
    int                    perRow  = GetPerRow();
    uint32_t               open    = 0;
    size_t                 nibbles = (track != nullptr) ? track->framed.nibbles.size() : 0;
    int                    quarter = (track != nullptr && m_context.model != nullptr) ? m_context.model->GetQuarterTrack() : -1;



    for (size_t k = 0; k < m_isOpen.size(); k++)
    {
        open |= m_isOpen[k] ? (1u << k) : 0u;
    }

    if (track != m_builtFor || nibbles != m_builtNibbles || quarter != m_builtQuarter || perRow != m_builtPerRow || open != m_builtOpen || m_context.trackB != m_builtForB)
    {
        m_builtFor     = track;
        m_builtNibbles = nibbles;
        m_builtQuarter = quarter;
        m_builtPerRow  = perRow;
        m_builtOpen    = open;
        m_builtForB    = m_context.trackB;
        m_lines.clear();
        m_sections = (quarter >= 0 && m_context.analysis != nullptr) ? NibbleSections::Build (*m_context.analysis, quarter) : vector<NibbleSection>();

        for (int s = 0; s < static_cast<int> (m_sections.size()); s++)
        {
            const NibbleSection &  section = m_sections[static_cast<size_t> (s)];

            m_lines.push_back ({ s, section.firstNibble, section.count, true });

            for (int n = 0; m_isOpen[static_cast<size_t> (section.kind)] && n < section.count; n += perRow)
            {
                m_lines.push_back ({ s, section.firstNibble + n, std::min (perRow, section.count - n), false });
            }
        }

        CompareSections();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  NibblesView::CompareSections
//
//  While comparing, each address or data field whose values differ from
//  the same sector's field on the second image gets the second image's
//  values, and a field whose sector the second image lacks is marked. Where
//  a field is on the track is not compared, since the two images' tracks
//  start at different places.
//
////////////////////////////////////////////////////////////////////////////////

void NibblesView::CompareSections() const
{
    vector<NibbleSection>  others;
    std::wstring           nameB;



    m_otherFacts.assign (m_sections.size(), std::wstring());
    m_otherDetails.assign (m_sections.size(), std::wstring());

    if (m_context.analysisB == nullptr || m_context.trackB == nullptr || m_context.comparison == nullptr)
    {
        return;
    }

    others = NibbleSections::Build (*m_context.analysisB, m_context.model->GetQuarterTrack());
    nameB  = m_context.comparison->names.b;

    for (size_t s = 0; s < m_sections.size(); s++)
    {
        const NibbleSection &  section = m_sections[s];
        const NibbleSection *  other   = nullptr;

        if (section.field < 0 || section.sector < 0)
        {
            continue;
        }

        for (const NibbleSection & candidate : others)
        {
            other = (other == nullptr && candidate.kind == section.kind && candidate.sector == section.sector) ? &candidate : other;
        }

        if (other == nullptr)
        {
            m_otherFacts[s]   = L"not on " + nameB;
            m_otherDetails[s] = L"Not on " + nameB;
        }
        else if (other->values != section.values)
        {
            m_otherFacts[s]   = nameB + L": " + other->values;
            m_otherDetails[s] = nameB + L"\n" + (other->details.empty() ? other->facts : other->details);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  NibblesView::Paint
//
//  The sections on a near-black panel with a green tint, drawn in the colors
//  for a dark surface whatever the window's theme (FR-150).
//
////////////////////////////////////////////////////////////////////////////////

void NibblesView::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & surface)
{
    const IDxuiTheme &     theme  = GetPanelTheme (surface);
    const TrackAnalysis *  track  = m_context.GetTrack();
    float                  rowH   = m_scaler.ToPxf (static_cast<float> (kRowDip));
    float                  y      = GetContentTop();
    int                    line   = 0;



    Rebuild();
    m_firstLine = std::clamp (m_firstLine, 0, GetLastFirstLine());

    if (track == nullptr || track->framed.nibbles.empty())
    {
        if (m_context.hasDisk)
        {
            text.DrawString (L"Nothing recorded.", static_cast<float> (m_boundsDip.left), static_cast<float> (m_boundsDip.top), GetWidth(), rowH,
                             theme.Foreground(), m_scaler.ToPxf (kTextDip), DxuiTheme::kBodyFace, DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
        }
    }
    else
    {
        painter.FillRoundedRect (m_boundsDip.left - m_scaler.ToPxf (s_kPanelPadDip), m_boundsDip.top - m_scaler.ToPxf (s_kPanelPadDip / 2.0f),
                                 GetWidth() + m_scaler.ToPxf (s_kPanelPadDip), GetHeight() + m_scaler.ToPxf (s_kPanelPadDip / 2.0f),
                                 m_scaler.ToPxf (s_kPanelRadiusDip), s_kPanelArgb);

        //  While comparing, which image the nibbles are from, and that the
        //  other image's differing values are beside them.
        if (m_context.comparison != nullptr && m_context.trackB != nullptr)
        {
            text.DrawString (std::format (L"{}. Where {} differs, its value is beside the nibble.", m_context.GetSideName (0), m_context.GetSideName (1)).c_str(),
                             static_cast<float> (m_boundsDip.left), static_cast<float> (m_boundsDip.top), GetWidth(), rowH,
                             theme.ForegroundMuted(), m_scaler.ToPxf (kSmallDip), DxuiTheme::kBodyFace, DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
        }

        for (line = m_firstLine; line < static_cast<int> (m_lines.size()) && y + GetLineHeight (line) <= m_boundsDip.bottom; line++)
        {
            const Line &  l = m_lines[static_cast<size_t> (line)];

            if (l.isHeader)
            {
                PaintHeader (painter, text, theme, *track, m_sections[static_cast<size_t> (l.section)], y);
            }
            else
            {
                PaintRow (painter, text, theme, *track, l, y);
            }

            y += GetLineHeight (line);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  NibblesView::PaintHeader
//
//  A bar with a stripe in the section's kind color, the chevron, the field's
//  state symbol, the title, and the facts at the right end.
//
////////////////////////////////////////////////////////////////////////////////

void NibblesView::PaintHeader (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, const TrackAnalysis & track, const NibbleSection & section, float y)
{
    static constexpr PlatterKind  kKindColors[] = { PlatterKind::Sync, PlatterKind::AddressField, PlatterKind::DataField, PlatterKind::Other };



    float         x       = static_cast<float> (m_boundsDip.left);
    float         w       = GetWidth();
    float         h       = m_scaler.ToPxf (static_cast<float> (kHeaderDip)) - m_scaler.ToPxf (s_kHeaderGapDip);
    float         chevron = m_scaler.ToPxf (s_kChevronDip);
    float         textPx  = m_scaler.ToPxf (kTextDip);
    float         titleW  = 0;
    float         titleH  = 0;
    bool          isOpen  = m_isOpen[static_cast<size_t> (section.kind)];
    bool          isSel   = m_selectedHeader >= 0 && &m_sections[static_cast<size_t> (m_selectedHeader)] == &section;
    std::wstring  title   = section.title;
    size_t        index   = static_cast<size_t> (&section - m_sections.data());
    bool          hasB    = index < m_otherFacts.size() && !m_otherFacts[index].empty();
    bool          isDiff  = IsSectionChanged (section);
    float         factsW  = 0;
    float         factsH  = 0;
    float         factsR  = 0;



    if (section.sectorIndex >= 0 && section.sectorIndex < static_cast<int> (track.sectors.size()))
    {
        title = std::wstring (DiskInspectorPalette::GetStateSymbol (track.sectors[static_cast<size_t> (section.sectorIndex)].state)) + L" " + title;
    }

    painter.FillRect (x, y, w, h, isSel ? theme.SelectionBackground() : s_kHeaderArgb);
    painter.FillRect (x, y, m_scaler.ToPxf (s_kStripeDip), h, m_context.palette.GetKindColor (kKindColors[static_cast<size_t> (section.kind)]));

    text.DrawString (isOpen ? s_kpszChevronOpen : s_kpszChevronShut, x + m_scaler.ToPxf (s_kStripeDip), y, chevron, h, theme.ForegroundMuted(), textPx * 0.8f,
                     s_kpszGlyphFace, DxuiTextHAlign::Center, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);

    text.MeasureString (title.c_str(), textPx, DxuiTheme::kBodyFace, titleW, titleH);
    text.DrawString (title.c_str(), x + chevron + m_scaler.ToPxf (s_kStripeDip), y, w - chevron, h, theme.Foreground(), textPx, DxuiTheme::kBodyFace,
                     DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::SemiBold, false);

    //  A section that differs from the other image's is outlined in the
    //  accent color, and the other image's values follow A's in that color.
    if (isDiff)
    {
        painter.OutlineRect (x + 1, y + 1, w - 2, h - 2, m_scaler.ToPxf (1.5f), theme.Accent());
    }

    //  The facts are drawn in the room after the title; the tooltip has them all.
    factsR = x + w - m_scaler.ToPxf (s_kPanelPadDip);

    if (hasB)
    {
        text.MeasureString (m_otherFacts[index].c_str(), textPx, DxuiTheme::kBodyFace, factsW, factsH);
        text.DrawString (m_otherFacts[index].c_str(), factsR - factsW, y, factsW, h, theme.Accent(), textPx, DxuiTheme::kBodyFace,
                         DxuiTextHAlign::Right, DxuiTextVAlign::Center, DxuiFontWeight::SemiBold, false);
        factsR -= factsW + 2 * chevron;
    }

    text.DrawString (section.facts.c_str(), x + chevron + titleW + 2 * chevron, y, std::max (0.0f, factsR - (x + chevron + titleW + 2 * chevron)), h,
                     theme.ForegroundMuted(), textPx, DxuiTheme::kBodyFace, DxuiTextHAlign::Right, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  NibblesView::IsSectionChanged
//
//  Whether a section's values differ from the other image's, the other image
//  lacks it, or a hunk of differing nibbles starts in it.
//
////////////////////////////////////////////////////////////////////////////////

bool NibblesView::IsSectionChanged (const NibbleSection & section) const
{
    size_t  index     = static_cast<size_t> (&section - m_sections.data());
    bool    isChanged = index < m_otherFacts.size() && !m_otherFacts[index].empty();



    for (size_t i = 0; !isChanged && m_context.nibbleDiffs != nullptr && i < m_context.nibbleDiffs->size(); i++)
    {
        const Difference &  hunk  = (*m_context.nibbleDiffs)[i];
        int                 first = hunk.firstNibbleA;
        int                 last  = first + std::max (hunk.nibbleCountA, 1);

        isChanged = first >= 0 && first < section.firstNibble + section.count && last > section.firstNibble;
    }

    return isChanged;
}





////////////////////////////////////////////////////////////////////////////////
//
//  NibblesView::PaintRow
//
//  A row of a section's nibbles under the hex offset of its first.
//
////////////////////////////////////////////////////////////////////////////////

void NibblesView::PaintRow (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, const TrackAnalysis & track, const Line & line, float y)
{
    const TrackAnalysis *  trackB   = m_context.trackB;
    float                  rowH     = m_scaler.ToPxf (static_cast<float> (kRowDip));
    float                  cellW    = m_scaler.ToPxf (static_cast<float> (kCellDip));
    float                  offW     = m_scaler.ToPxf (static_cast<float> (kOffsetDip));
    float                  textPx   = m_scaler.ToPxf (kTextDip);
    float                  smallPx  = m_scaler.ToPxf (kSmallDip - 2.0f);
    float                  x        = 0;
    int                    nibbleB  = -1;
    bool                   failed   = false;
    bool                   isDiffer = false;
    bool                   isWrong  = false;
    AddressPart            part;
    uint32_t               color    = 0;
    float                  valueW   = 0;
    float                  valueH   = 0;
    float                  pad      = m_scaler.ToPxf (1.0f);
    HRESULT                hrSize   = S_OK;
    std::wstring           extra;
    int                    total    = static_cast<int> (std::min (track.framed.nibbles.size(), track.nibbleKinds.size()));



    //  The "+N" label starts right after the value, not at a fixed share of
    //  the cell, so a label of three or more characters fits.
    hrSize = text.MeasureString (L"00", textPx, DxuiTheme::kMonoFace, valueW, valueH);

    if (FAILED (hrSize) || valueW <= 0)
    {
        valueW = cellW * 0.6f;
    }

    text.DrawString (std::format (L"{:04X}", line.firstNibble).c_str(), static_cast<float> (m_boundsDip.left), y, offW, rowH, theme.ForegroundMuted(), textPx,
                     DxuiTheme::kMonoFace, DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);

    //  A field that starts near the end of a track, as a WOZ track's can,
    //  continues at the track's first nibble.
    for (int col = 0; col < line.count && total > 0; col++)
    {
        int                   n      = (line.firstNibble + col) % total;
        const FramedNibble &  nibble = track.framed.nibbles[static_cast<size_t> (n)];

        x      = m_boundsDip.left + offW + col * cellW;
        failed = n < static_cast<int> (track.isFailedChecksum.size()) && track.isFailedChecksum[static_cast<size_t> (n)] != 0;
        color  = m_context.palette.GetKindColor (failed ? PlatterKind::FailedChecksum : PlatterCells::GetKindOf (track.nibbleKinds[static_cast<size_t> (n)]));

        if (IsInSelection (track, n))
        {
            painter.FillRect (x, y, cellW, rowH, theme.SelectionBackground());
        }

        if (IsInRange (n))
        {
            painter.FillRect (x, y, cellW, rowH, (theme.Accent() & 0x00FFFFFFu) | s_kRangeAlpha);
        }

        //  A nibble of a find hit (FR-056).
        if (m_context.findMarks != nullptr && m_context.findMarks->IsNibbleMarked (&track, n))
        {
            painter.FillRect    (x, y, cellW, rowH, (m_context.palette.colors.findHit & 0x00FFFFFFu) | s_kHitAlpha);
            painter.OutlineRect (x + 1, y + 1, cellW - 2, rowH - 2, m_scaler.ToPxf (1.0f), m_context.palette.colors.findHit);
        }

        //  While comparing, a nibble that matches the other image's is
        //  dimmed, and one that differs has the other image's value (FR-121).
        isDiffer = m_context.nibbleDiffs != nullptr && ComparisonText::FindInHunk (*m_context.nibbleDiffs, n, nibbleB);

        painter.FillRect (x + 1, y + rowH - m_scaler.ToPxf (3.0f), cellW - 2, m_scaler.ToPxf (2.0f), color);

        //  An address nibble whose decoded volume, track, sector or checksum
        //  is wrong is in the error color.
        isWrong = m_context.analysis != nullptr && AddressDecoder::FindPart (track, m_context.analysis->summary.commonVolume, n, part) && part.isWrong;

        text.DrawString (std::format (L"{:02X}", nibble.value).c_str(), x, y, cellW * 0.6f, rowH, (isWrong || IsOutsideTable (track, n)) ? theme.ErrorForeground() : theme.Foreground(),
                         textPx, DxuiTheme::kMonoFace, DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);

        extra = FormatExtraCells (track.framed, static_cast<size_t> (n));

        if (nibble.isNoise)
        {
            painter.OutlineRect (x + 1, y + 1, cellW - 2, rowH - 2, m_scaler.ToPxf (1.0f), m_context.palette.GetKindColor (PlatterKind::Noise));
        }

        if (isDiffer)
        {
            text.DrawString ((nibbleB >= 0 && trackB != nullptr && !trackB->framed.nibbles.empty())
                                 ? std::format (L"{:02X}", trackB->framed.nibbles[static_cast<size_t> (nibbleB) % trackB->framed.nibbles.size()].value).c_str()
                                 : L"--",
                             x + cellW * 0.6f, y + rowH * 0.4f, cellW * 0.4f, rowH * 0.6f, theme.Accent(), smallPx, DxuiTheme::kMonoFace, DxuiTextHAlign::Left,
                             DxuiTextVAlign::Center, DxuiFontWeight::Bold, false);
        }
        else if (m_context.nibbleDiffs != nullptr)
        {
            painter.FillRect (x, y, cellW, rowH, s_kDimMatch);
        }

        if (!extra.empty())
        {
            text.DrawString (extra.c_str(), x + valueW + pad, y, cellW - valueW - pad, rowH * 0.6f, theme.ForegroundMuted(), smallPx,
                             DxuiTheme::kBodyFace, DxuiTextHAlign::Left, DxuiTextVAlign::Top, DxuiFontWeight::Normal, false);
        }

        if (n == m_context.model->GetFirstNibble())
        {
            painter.OutlineRect (x, y, cellW, rowH, m_scaler.ToPxf (s_kSelectDip), theme.Accent());
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  NibblesView::OnMouse
//
////////////////////////////////////////////////////////////////////////////////

bool NibblesView::OnMouse (const DxuiMouseEvent & ev)
{
    const TrackAnalysis *  track     = m_context.GetTrack();
    bool                   isInside  = PtInRect (&m_boundsDip, ev.positionDip) != FALSE;
    bool                   isHandled = false;
    int                    nibble    = -1;
    int                    line      = -1;



    if (track != nullptr && isInside)
    {
        Rebuild();

        if (ev.kind == DxuiMouseEventKind::Wheel && !ev.wheelHorizontal)
        {
            m_firstLine = std::clamp (m_firstLine - static_cast<int> (ev.wheelDelta * s_kWheelLines), 0, GetLastFirstLine());
            isHandled   = true;
        }
        else if (ev.kind == DxuiMouseEventKind::Down && ev.button == DxuiMouseButton::Left)
        {
            line         = HitLine (ev.positionDip);
            nibble       = HitTest (ev.positionDip);
            m_isDragging = nibble >= 0;

            if (line >= 0 && m_lines[static_cast<size_t> (line)].isHeader)
            {
                const NibbleSection &  section = m_sections[static_cast<size_t> (m_lines[static_cast<size_t> (line)].section)];

                m_selectedHeader = m_lines[static_cast<size_t> (line)].section;

                if (IsOnChevron (ev.positionDip))
                {
                    m_isOpen[static_cast<size_t> (section.kind)] = !m_isOpen[static_cast<size_t> (section.kind)];
                }
                else if (section.sectorIndex >= 0)
                {
                    m_context.model->SelectSector (m_context.model->GetQuarterTrack(), section.sectorIndex);
                    NotifySelection();
                }
                else
                {
                    m_context.model->SelectNibbles (m_context.model->GetQuarterTrack(), section.firstNibble, section.count);
                    NotifySelection();
                }
            }
            else if (nibble >= 0 && ev.shift && m_context.model->GetNibbleCount() > 0)
            {
                m_selectedHeader = -1;
                m_context.model->ExtendNibbles (nibble);
            }
            else if (nibble >= 0)
            {
                m_selectedHeader = -1;
                m_context.model->SelectNibbles (m_context.model->GetQuarterTrack(), nibble, 1);
                NotifySelection();
            }

            isHandled = true;
        }
        else if (ev.kind == DxuiMouseEventKind::Move)
        {
            nibble = m_isDragging ? HitTest (ev.positionDip) : -1;

            if (nibble >= 0)
            {
                m_context.model->ExtendNibbles (nibble);
            }

            isHandled = true;
        }
    }

    if (ev.kind == DxuiMouseEventKind::Up && m_isDragging)
    {
        m_isDragging = false;
        isHandled    = true;
    }

    return isHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  NibblesView::GetTooltip
//
//  Over a header, the section's facts and, for a field, every column of the
//  field's details (FR-042); over a nibble, the nibble's.
//
////////////////////////////////////////////////////////////////////////////////

bool NibblesView::GetTooltip (POINT pointPx, std::wstring & outText, RECT & outAnchorPx) const
{
    const TrackAnalysis *  track   = m_context.GetTrack();
    const TrackAnalysis *  trackB  = m_context.trackB;
    int                    line    = (track != nullptr) ? HitLine (pointPx) : -1;
    int                    nibble  = (track != nullptr) ? HitTest (pointPx) : -1;
    int                    nibbleB = -1;



    if (line >= 0 && m_lines[static_cast<size_t> (line)].isHeader)
    {
        size_t                 index   = static_cast<size_t> (m_lines[static_cast<size_t> (line)].section);
        const NibbleSection &  section = m_sections[index];

        outText     = section.title + L"\n" + (section.details.empty() ? section.facts : section.details);
        outText    += (index < m_otherDetails.size() && !m_otherDetails[index].empty()) ? L"\n\n" + m_otherDetails[index] : std::wstring();
        outAnchorPx = { m_boundsDip.left, static_cast<LONG> (GetLineTop (line)), m_boundsDip.right, static_cast<LONG> (GetLineTop (line) + GetLineHeight (line)) };
    }
    else if (nibble >= 0)
    {
        outText = InspectorTip::BuildNibbleTip (m_context, *track, nibble, track->framed.nibbles[nibble].startCell, GetOwnCells (*track, nibble), false).GetText();

        //  For a nibble that differs, the tooltip has the other image's value
        //  (FR-121).
        if (m_context.nibbleDiffs != nullptr && trackB != nullptr && ComparisonText::FindInHunk (*m_context.nibbleDiffs, nibble, nibbleB))
        {
            std::wstring  other = m_context.GetSideName (1);

            outText += (nibbleB >= 0 && !trackB->framed.nibbles.empty())
                     ? std::format (L"\n{} has ${:02X}", other, trackB->framed.nibbles[static_cast<size_t> (nibbleB) % trackB->framed.nibbles.size()].value)
                     : L"\n" + other + L" has no nibble here";
        }

        outAnchorPx = { pointPx.x, pointPx.y, pointPx.x + 1, pointPx.y + 1 };
    }

    return !outText.empty() && (nibble >= 0 || line >= 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  NibblesView::GetTooltipSwatches
//
//  The colors of the nibble's cells, the cells its bar is drawn for.
//
////////////////////////////////////////////////////////////////////////////////

bool NibblesView::GetTooltipSwatches (POINT pointPx, vector<DxuiTooltipSwatch> & outSwatches) const
{
    const TrackAnalysis *  track  = m_context.GetTrack();
    int                    nibble = (track != nullptr) ? HitTest (pointPx) : -1;



    if (nibble >= 0)
    {
        outSwatches = InspectorTip::BuildNibbleTip (m_context, *track, nibble, track->framed.nibbles[nibble].startCell, GetOwnCells (*track, nibble), false).GetSwatches();
    }

    return nibble >= 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  NibblesView::GetOwnCells
//
//  A nibble's eight bits and every cell after them up to the next nibble,
//  random-bit cells included, as the track strip draws it.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t NibblesView::GetOwnCells (const TrackAnalysis & track, int nibble)
{
    return LatchFramer::GetSpanCells (track.framed, static_cast<size_t> (nibble));
}





////////////////////////////////////////////////////////////////////////////////
//
//  NibblesView::FormatExtraCells
//
//  The small label beside a nibble: a sync nibble's width when it has extra
//  cells, "+N" for the cells after any other nibble's eight bits up to the
//  next nibble, or nothing.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring NibblesView::FormatExtraCells (const FramedTrack & track, size_t nibble)
{
    uint32_t  span  = LatchFramer::GetSpanCells (track, nibble);
    uint32_t  extra = (span > LatchFramer::kNibbleCells) ? span - LatchFramer::kNibbleCells : 0;



    return (extra == 0)                                 ? std::wstring()
         : (track.nibbles[nibble].value == s_kSyncValue) ? std::to_wstring (span)
         :                                                 L"+" + std::to_wstring (extra);
}





////////////////////////////////////////////////////////////////////////////////
//
//  NibblesView::ScrollTo
//
//  To the line with the nibble, or to its section's header when the section
//  is folded.
//
////////////////////////////////////////////////////////////////////////////////

void NibblesView::ScrollTo (int nibble)
{
    int  target = -1;



    Rebuild();

    for (int line = 0; nibble >= 0 && line < static_cast<int> (m_lines.size()); line++)
    {
        const Line &  l = m_lines[static_cast<size_t> (line)];

        if (nibble >= l.firstNibble && nibble < l.firstNibble + l.count && (target < 0 || !l.isHeader))
        {
            target = line;
        }
    }

    if (target >= 0 && !IsLineInView (target))
    {
        m_firstLine = std::clamp (target - GetVisibleLines() / 3, 0, GetLastFirstLine());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  NibblesView::IsLineInView
//
//  Whether the whole line is between the view's top and bottom.
//
////////////////////////////////////////////////////////////////////////////////

bool NibblesView::IsLineInView (int line) const
{
    return line >= m_firstLine && GetLineTop (line) + GetLineHeight (line) <= static_cast<float> (m_boundsDip.bottom);
}





////////////////////////////////////////////////////////////////////////////////
//
//  NibblesView::GetSelectedHeaderText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring NibblesView::GetSelectedHeaderText() const
{
    return (m_selectedHeader >= 0 && m_selectedHeader < static_cast<int> (m_sections.size())) ? NibbleSections::FormatHeader (m_sections[static_cast<size_t> (m_selectedHeader)])
                                                                                              : std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  NibblesView::GetNibblesPerRow
//
//  As many whole steps of 8 as fit after the offset column, and at least one.
//
////////////////////////////////////////////////////////////////////////////////

int NibblesView::GetNibblesPerRow (float widthPx, float cellPx, float offsetPx)
{
    int  fit = static_cast<int> ((widthPx - offsetPx) / std::max (cellPx, 1.0f));



    return std::max (kNibbleStep, fit / kNibbleStep * kNibbleStep);
}





////////////////////////////////////////////////////////////////////////////////
//
//  NibblesView::GetPerRow
//
////////////////////////////////////////////////////////////////////////////////

int NibblesView::GetPerRow() const
{
    return GetNibblesPerRow (GetWidth(), m_scaler.ToPxf (static_cast<float> (kCellDip)), m_scaler.ToPxf (static_cast<float> (kOffsetDip)));
}





////////////////////////////////////////////////////////////////////////////////
//
//  NibblesView::GetLineHeight
//
////////////////////////////////////////////////////////////////////////////////

float NibblesView::GetLineHeight (int line) const
{
    return m_scaler.ToPxf (static_cast<float> (m_lines[static_cast<size_t> (line)].isHeader ? kHeaderDip : kRowDip));
}





////////////////////////////////////////////////////////////////////////////////
//
//  NibblesView::GetContentTop
//
//  The top of the first line, below the caption row while comparing.
//
////////////////////////////////////////////////////////////////////////////////

float NibblesView::GetContentTop() const
{
    bool  isComparing = m_context.comparison != nullptr && m_context.trackB != nullptr;



    return static_cast<float> (m_boundsDip.top) + (isComparing ? m_scaler.ToPxf (static_cast<float> (kRowDip)) : 0.0f);
}





////////////////////////////////////////////////////////////////////////////////
//
//  NibblesView::GetLineTop
//
////////////////////////////////////////////////////////////////////////////////

float NibblesView::GetLineTop (int line) const
{
    float  y = GetContentTop();



    for (int l = m_firstLine; l < line; l++)
    {
        y += GetLineHeight (l);
    }

    return y;
}





////////////////////////////////////////////////////////////////////////////////
//
//  NibblesView::GetVisibleLines
//
//  How many lines fit, at the height of a nibble row.
//
////////////////////////////////////////////////////////////////////////////////

int NibblesView::GetVisibleLines() const
{
    return std::max (1, static_cast<int> ((GetHeight() - (GetContentTop() - static_cast<float> (m_boundsDip.top))) / m_scaler.ToPxf (static_cast<float> (kRowDip))));
}





////////////////////////////////////////////////////////////////////////////////
//
//  NibblesView::GetLastFirstLine
//
//  The first line scrolled to when the last line is at the bottom.
//
////////////////////////////////////////////////////////////////////////////////

int NibblesView::GetLastFirstLine() const
{
    float  room = GetHeight();
    int    line = static_cast<int> (m_lines.size());



    while (line > 0 && room >= GetLineHeight (line - 1))
    {
        room -= GetLineHeight (line - 1);
        line--;
    }

    return line;
}





////////////////////////////////////////////////////////////////////////////////
//
//  NibblesView::HitLine
//
////////////////////////////////////////////////////////////////////////////////

int NibblesView::HitLine (POINT pointPx) const
{
    float  y   = GetContentTop();
    int    hit = -1;



    for (int line = m_firstLine; hit < 0 && PtInRect (&m_boundsDip, pointPx) && line < static_cast<int> (m_lines.size()) && y <= m_boundsDip.bottom; line++)
    {
        hit = (pointPx.y >= y && pointPx.y < y + GetLineHeight (line)) ? line : -1;
        y  += GetLineHeight (line);
    }

    return hit;
}





////////////////////////////////////////////////////////////////////////////////
//
//  NibblesView::HitTest
//
//  The nibble under the point, on a row of nibbles.
//
////////////////////////////////////////////////////////////////////////////////

int NibblesView::HitTest (POINT pointPx) const
{
    float                  offW   = m_scaler.ToPxf (static_cast<float> (kOffsetDip));
    float                  cellW  = m_scaler.ToPxf (static_cast<float> (kCellDip));
    int                    line   = HitLine (pointPx);
    int                    col    = static_cast<int> ((pointPx.x - m_boundsDip.left - offW) / cellW);
    int                    nibble = -1;
    const TrackAnalysis  * track  = m_context.GetTrack();
    int                    count  = (track != nullptr) ? static_cast<int> (track->framed.nibbles.size()) : 0;



    if (line >= 0 && !m_lines[static_cast<size_t> (line)].isHeader && pointPx.x >= m_boundsDip.left + offW && col < m_lines[static_cast<size_t> (line)].count)
    {
        nibble = m_lines[static_cast<size_t> (line)].firstNibble + col;
    }

    nibble = (nibble >= 0 && count > 0) ? nibble % count : -1;

    return nibble;
}





////////////////////////////////////////////////////////////////////////////////
//
//  NibblesView::IsOnChevron
//
////////////////////////////////////////////////////////////////////////////////

bool NibblesView::IsOnChevron (POINT pointPx) const
{
    return pointPx.x < m_boundsDip.left + m_scaler.ToPxf (s_kStripeDip + s_kChevronDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  NibblesView::IsInSelection
//
//  Whether a nibble is in the selected sector's fields.
//
////////////////////////////////////////////////////////////////////////////////

bool NibblesView::IsInSelection (const TrackAnalysis & track, int nibble) const
{
    const AnalyzedSector *  sector = m_context.model->GetSector();
    int                     field  = (nibble < static_cast<int> (track.fieldOfNibble.size())) ? track.fieldOfNibble[nibble] : -1;



    return sector != nullptr && field >= 0 && (field == sector->addressField || field == sector->dataField);
}





////////////////////////////////////////////////////////////////////////////////
//
//  NibblesView::IsOutsideTable
//
//  A data field nibble that is not in its encoding's table, so it cannot be
//  decoded.
//
////////////////////////////////////////////////////////////////////////////////

bool NibblesView::IsOutsideTable (const TrackAnalysis & track, int nibble)
{
    int   field     = (nibble < static_cast<int> (track.fieldOfNibble.size())) ? track.fieldOfNibble[nibble] : -1;
    bool  isOutside = false;



    if (field >= 0 && track.nibbleKinds[nibble] == NibbleKind::DataField)
    {
        isOutside = DiskFieldFormat::TranslateNibble (track.fields[field].kind, track.framed.nibbles[nibble].value) == DiskFieldFormat::kNotInTable;
    }

    return isOutside;
}





////////////////////////////////////////////////////////////////////////////////
//
//  NibblesView::IsInRange
//
//  Whether a nibble is in the selected run of nibbles (FR-043).
//
////////////////////////////////////////////////////////////////////////////////

bool NibblesView::IsInRange (int nibble) const
{
    int  first = m_context.model->GetFirstNibble();



    return first >= 0 && nibble >= first && nibble < first + m_context.model->GetNibbleCount();
}
