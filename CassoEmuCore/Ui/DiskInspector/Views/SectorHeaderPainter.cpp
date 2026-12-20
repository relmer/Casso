#include "Pch.h"

#include "Ui/DiskInspector/Views/SectorHeaderPainter.h"
#include "Core/NumberFormat.h"
#include "Ui/DiskInspector/FileMapText.h"
#include "Ui/DiskInspector/InspectorText.h"
#include "Ui/DiskInspector/SectorAccess.h"

using Lines  = std::array<vector<HeaderItem>, SectorHeaderPainter::kGroups>;
using Flowed = std::array<vector<HeaderItem>, SectorHeaderPainter::kLines>;





////////////////////////////////////////////////////////////////////////////////
//
//  SectorHeaderPainter::Paint
//
//  The header's lines (FR-040): where the sector is, its checks, where the
//  file system puts it and its role, then its owners and how many times
//  the guest read, wrote and scanned it (FR-161). Each line is at a fixed
//  place, whether or not it has items, and is cut off at the view's edge.
//
////////////////////////////////////////////////////////////////////////////////

void SectorHeaderPainter::Paint (const Target & to, const AnalyzedSector & sector, const TrackAnalysis & track)
{
    const InspectorViewContext  & context    = to.context;
    IDxuiTextRenderer           & text       = to.text;
    MapFileSystem                 fileSystem = (context.fileMap != nullptr) ? context.fileMap->fileSystem : MapFileSystem::None;
    SectorHeader                  header     = InspectorText::BuildSectorHeader (sector, track, fileSystem,
                                                                                       (context.analysis != nullptr) ? context.analysis->summary.commonVolume : -1);
    Lines                         lines;
    Flowed                        flowed;
    bool                          isWrapped  = false;
    vector<HeaderItem>            mapped;
    float                         gap        = to.scaler.ToPxf (kGapDip);
    float                         rowH       = to.scaler.ToPxf (static_cast<float> (kRowDip));
    float                         textPx     = to.scaler.ToPxf (InspectorView::kSmallDip);
    float                         x          = 0;
    float                         y          = 0;
    float                         w          = 0;
    float                         h          = 0;
    float                         right      = 0;
    HRESULT                       hr         = S_OK;



    std::copy (header.begin(), header.end(), lines.begin());

    //  On a whole track of a mapped volume, the sector's role, and its owners
    //  on the last line.
    if (context.fileMap != nullptr && context.model->GetQuarterTrack() % DiskImage::kQuarterTracksPerWholeTrack == 0)
    {
        mapped = FileMapText::BuildSectorItems (*context.fileMap, context.model->GetQuarterTrack() / DiskImage::kQuarterTracksPerWholeTrack, sector.sector);

        for (const HeaderItem & item : mapped)
        {
            lines[(item.label == L"Owner" || item.label == L"Owners") ? 3 : 2].push_back (item);
        }
    }

    if (context.drive != nullptr && context.drive->access != nullptr && &sector >= track.sectors.data() && &sector < track.sectors.data() + track.sectors.size())
    {
        size_t    qt     = static_cast<size_t> (context.model->GetQuarterTrack());
        size_t    s      = static_cast<size_t> (&sector - track.sectors.data());
        uint32_t  reads  = SectorAccess::CountReads  (track, context.drive->access->reads[qt])[s];
        uint32_t  writes = SectorAccess::CountWrites (track, context.drive->access->writes[qt])[s];
        uint32_t  scans  = SectorAccess::CountScans  (track, context.drive->access->scans[qt])[s];

        if (reads > 0)
        {
            lines[3].push_back ({ L"Reads", NumberFormat::FormatInteger (reads) });
        }

        if (writes > 0)
        {
            lines[3].push_back ({ L"Writes", NumberFormat::FormatInteger (writes) });
        }

        if (scans > 0)
        {
            lines[3].push_back ({ L"Scans", NumberFormat::FormatInteger (scans) });
        }
    }

    //  Two groups of items to a line. An item of the first line that would
    //  run into the buttons there starts the second line, with the items
    //  after it.
    x = static_cast<float> (to.bounds.left);

    for (size_t group = 0; group < 2; group++)
    {
        for (const HeaderItem & item : lines[group])
        {
            text.MeasureString ((item.label.empty() ? item.value : item.label + L": " + item.value).c_str(), textPx, DxuiTheme::kBodyFace, w, h);

            isWrapped = isWrapped || x + w > to.firstLineRightPx;
            x        += w + gap;

            (isWrapped ? flowed[1] : flowed[0]).push_back (item);
        }
    }

    flowed[1].insert (flowed[1].end(), lines[2].begin(), lines[2].end());
    flowed[1].insert (flowed[1].end(), lines[3].begin(), lines[3].end());

    for (size_t line = 0; line < kLines; line++)
    {
        x     = static_cast<float> (to.bounds.left);
        y     = to.bounds.top + line * rowH;
        right = (line == 0) ? to.firstLineRightPx : static_cast<float> (to.bounds.right);

        hr = text.PushClipRect (x, y, std::max (0.0f, right - x), rowH);
        IGNORE_RETURN_VALUE (hr, S_OK);

        for (const HeaderItem & item : flowed[line])
        {
            text.MeasureString ((item.label.empty() ? item.value : item.label + L": " + item.value).c_str(), textPx, DxuiTheme::kBodyFace, w, h);
            PaintItem (to, item, x, y, rowH);
            x += w + gap;
        }

        hr = text.PopClipRect();
        IGNORE_RETURN_VALUE (hr, S_OK);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorHeaderPainter::PaintItem
//
//  The label and value in the text color, with the value's unexpected part
//  in the error color. Each part starts where the text before it ends, its
//  trailing space included: a bar after that text is measured and then
//  taken off again.
//
////////////////////////////////////////////////////////////////////////////////

void SectorHeaderPainter::PaintItem (const Target & to, const HeaderItem & item, float x, float y, float rowH)
{
    IDxuiTextRenderer  & text    = to.text;
    const IDxuiTheme   & theme   = to.theme;
    float                textPx  = to.scaler.ToPxf (InspectorView::kSmallDip);
    std::wstring         prefix  = item.label.empty() ? std::wstring() : item.label + L": ";
    std::wstring         line    = prefix + item.value;
    size_t               badAt   = std::min (prefix.size() + std::min (item.badStart, item.value.size()), line.size());
    size_t               badEnd  = std::min (badAt + item.badLength, line.size());
    size_t               ends[]  = { badAt, badEnd, line.size() };
    size_t               start   = 0;
    float                bar     = 0;
    float                before  = 0;
    float                w       = 0;
    float                h       = 0;



    text.MeasureString (L"|", textPx, DxuiTheme::kBodyFace, bar, h);

    for (size_t i = 0; i < std::size (ends); i++)
    {
        if (ends[i] > start)
        {
            text.MeasureString ((line.substr (0, start) + L"|").c_str(), textPx, DxuiTheme::kBodyFace, before, h);
            text.MeasureString (line.substr (start, ends[i] - start).c_str(), textPx, DxuiTheme::kBodyFace, w, h);
            text.DrawString    (line.substr (start, ends[i] - start).c_str(), x + before - bar, y, w + 1.0f, rowH, (i == 1) ? theme.ErrorForeground() : theme.Foreground(),
                                textPx, DxuiTheme::kBodyFace, DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
        }

        start = std::max (start, ends[i]);
    }
}
