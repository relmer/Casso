#include "Pch.h"

#include "CassoExplorer/Window/ReadTestView.h"

#include "CassoExplorer/Model/DriveTestTreeModel.h"
#include "CassoExplorer/Model/ReadTestRun.h"
#include "CassoExplorer/Window/DiskFileList.h"
#include "CassoExplorer/Window/DiskPictureLegend.h"
#include "CassoExplorer/Window/DriveTestFormPane.h"
#include "CassoExplorer/Window/IDriveTestHost.h"
#include "CassoLink/Diagnostics/ErrorPattern.h"
#include "CassoLink/Diagnostics/ReadTestVerdict.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestView::ReadTestView
//
////////////////////////////////////////////////////////////////////////////////

ReadTestView::ReadTestView (IDriveTestHost & host, MeasureFn measure)
    : m_host    (host),
      m_measure (std::move (measure))
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestView::Clear
//
////////////////////////////////////////////////////////////////////////////////

void ReadTestView::Clear()
{
    m_pictures = {};
    m_captions = {};
    m_legend   = nullptr;
    m_grid     = nullptr;
    m_heading  = nullptr;
    m_detail   = nullptr;
    m_next     = nullptr;
    m_files    = nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestView::GetPalette
//
//  The colors of the drive test palette, and the theme's accent for the head and
//  a highlighted file.
//
////////////////////////////////////////////////////////////////////////////////

DiskPicturePalette ReadTestView::GetPalette (const IDxuiTheme & theme)
{
    DiskPicturePalette  palette;



    palette.good      = DriveTestTreeModel::GetHealthColor (DriveHealth::Good, theme);
    palette.fresh     = DriveTestTreeModel::GetReadColor   (theme);
    palette.weak      = DriveTestTreeModel::GetHealthColor (DriveHealth::Warning, theme);
    palette.bad       = DriveTestTreeModel::GetHealthColor (DriveHealth::Bad, theme);
    palette.highlight = theme.Accent();

    return palette;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestView::MakeCells
//
//  While the test runs, the good sectors of the track being read are fresh, and
//  the failed sectors of a track being retried are marked.
//
////////////////////////////////////////////////////////////////////////////////

DiskPicture::CellList ReadTestView::MakeCells (const ReadTestData & data, const ReadTestProgress * progress, const std::vector<Byte> & common, int file)
{
    DiskPicture::CellList  cells      = {};
    bool                   isRunning  = progress != nullptr;
    bool                   isRetrying = isRunning && progress->phase == ReadTestPhase::Retrying;



    for (size_t at = 0; at < cells.size(); at++)
    {
        DiskPictureCell  & cell    = cells[at];
        ReadClass          read    = data.classes[at];
        bool               isError = read == ReadClass::Weak || read == ReadClass::Unreadable;
        bool               isHere  = isRunning && (int) at / ReadTestData::kSectorsPerTrack == progress->track;

        cell.mark = read == ReadClass::Good ? DiskPictureMark::Good : read == ReadClass::Weak ? DiskPictureMark::Weak : read == ReadClass::Unreadable ? DiskPictureMark::Bad
                                                                                                                                                      : DiskPictureMark::Empty;
        cell.isFresh       = isHere && read == ReadClass::Good;
        cell.isRetried     = isHere && isRetrying && read == ReadClass::Unreadable;
        cell.isHighlighted = file >= 0 && data.owners.owners[at] == (Word) file;
        cell.isCommon      = isError && at < common.size() && common[at] != 0;
    }

    return cells;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestView::CreatePicture
//
////////////////////////////////////////////////////////////////////////////////

DiskPicture * ReadTestView::CreatePicture (IDriveTestHost & host, DxuiScrollPanel & panel, const ReadTestData & data, const std::vector<Byte> & common)
{
    DiskPicture                   * picture = panel.CreateChild<DiskPicture>();
    ErrorPattern                    pattern = ErrorPattern::Find (data);
    std::vector<DiskPictureArea>    areas;



    for (const ErrorArea & each : pattern.GetAreas())
    {
        std::vector<int>  tracks;

        for (int track = each.firstTrack; track <= each.lastTrack; track++)
        {
            tracks.push_back (track);
        }

        areas.push_back (DiskPictureArea { each.firstTrack, each.lastTrack, each.startTurn, each.sweep, ReadTestVerdict::GetTracksText (tracks) });
    }

    //  Scattered errors have no place to outline.
    if (pattern.GetKind() == ErrorKind::Scattered || pattern.IsWeak())
    {
        areas.clear();
    }

    picture->SetPalette (&ReadTestView::GetPalette);
    picture->SetTurns   (TrackAngles::GetTurns (data.angles));
    picture->SetAreas   (areas);
    picture->SetCells   (MakeCells (data, nullptr, common, -1));
    picture->SetText    ([data] (int track, int sector) { return ReadTestVerdict::GetSectorText (data, track, sector); });
    picture->GetTips().SetHost (host.GetPopupHost(), &panel);

    return picture;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestView::CreateLegend
//
////////////////////////////////////////////////////////////////////////////////

DiskPictureLegend * ReadTestView::CreateLegend (DxuiScrollPanel & panel)
{
    DiskPictureLegend  * legend = panel.CreateChild<DiskPictureLegend>();



    legend->SetPalette (&ReadTestView::GetPalette);
    legend->SetItems   ({ { DiskPictureMark::Good, L"Good" }, { DiskPictureMark::Weak, L"Weak, read after a retry" },
                            { DiskPictureMark::Bad, L"Unreadable" }, { DiskPictureMark::Empty, L"Not read" } });

    return legend;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestView::CreateBelow
//
//  The legend, and the button that changes the pictures to grids.
//
////////////////////////////////////////////////////////////////////////////////

void ReadTestView::CreateBelow (DxuiScrollPanel & panel)
{
    m_legend = CreateLegend (panel);

    m_grid = panel.CreateChild<DxuiButton> (L"Show as grid");
    m_grid->SetOnClick ([this]() { ToggleGrid(); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestView::CreateText
//
////////////////////////////////////////////////////////////////////////////////

void ReadTestView::CreateText (DxuiScrollPanel & panel, const std::wstring & heading, const std::wstring & detail, const std::wstring & next)
{
    m_heading = panel.CreateChild<DxuiLabel>();
    m_heading->SetText        (heading);
    m_heading->SetTextRole    (DxuiTextRole::Heading);
    m_heading->SetFontSizeDip (DriveTestFormPane::kHeadingFontDip);
    m_heading->SetFontWeight  (DxuiFontWeight::SemiBold);

    m_detail = panel.CreateChild<DxuiLabel>();
    m_detail->SetText (detail);

    m_next = panel.CreateChild<DxuiLabel>();
    m_next->SetText (next);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestView::CreateRunning
//
////////////////////////////////////////////////////////////////////////////////

void ReadTestView::CreateRunning (DxuiScrollPanel & panel)
{
    Clear();

    m_pictures[0] = CreatePicture (m_host, panel, ReadTestData(), {});

    CreateBelow (panel);
    CreateText  (panel, L"", L"", L"");

    m_next->SetTextRole (DxuiTextRole::Muted);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestView::CreateResult
//
////////////////////////////////////////////////////////////////////////////////

void ReadTestView::CreateResult (DxuiScrollPanel & panel, const ReadTestData & data)
{
    std::vector<DiskFileList::Row>  rows;



    Clear();

    m_data        = data;
    m_pictures[0] = CreatePicture (m_host, panel, data, {});

    CreateBelow (panel);
    CreateText  (panel, ReadTestVerdict::GetHeading (data), ReadTestVerdict::GetDetail (data), ReadTestVerdict::GetNextStep (data));

    for (const ReadTestVerdict::Row & each : ReadTestVerdict::GetRows (data))
    {
        rows.push_back (DiskFileList::Row { each.name, each.value, each.file });
    }

    if (!rows.empty())
    {
        m_files = panel.CreateChild<DiskFileList>();
        m_files->SetRows       (rows);
        m_files->SetChosenText (L"Highlighted on the disk");
        m_files->SetOnChoose   ([this] (int file) { Highlight (file); });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestView::CreateComparison
//
////////////////////////////////////////////////////////////////////////////////

void ReadTestView::CreateComparison (DxuiScrollPanel & panel, const Side & first, const Side & second)
{
    ReadComparison     comparison = ReadTestVerdict::Compare (first.data, second.data);
    std::vector<Byte>  common     = ReadTestVerdict::GetCommonErrors (first.data, second.data);
    size_t             index      = 0;



    Clear();

    m_data = second.data;

    for (const Side * side : { &first, &second })
    {
        ReadCounts  counts = side->data.GetCounts();

        m_captions[index] = panel.CreateChild<DxuiLabel>();
        m_captions[index]->SetText (std::format (L"{}: {} unreadable", side->label, counts.unreadable) + (counts.weak > 0 ? std::format (L", {} weak", counts.weak) : L""));

        m_pictures[index] = CreatePicture (m_host, panel, side->data, common);
        index++;
    }

    CreateBelow (panel);
    CreateText  (panel, ReadTestVerdict::GetCompareHeading (comparison, first.label, second.label), ReadTestVerdict::GetCompareDetail (comparison),
                 ReadTestVerdict::GetCompareNextStep (comparison));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestView::Update
//
////////////////////////////////////////////////////////////////////////////////

void ReadTestView::Update (const ReadTestData & data, const ReadTestProgress & progress)
{
    if (m_heading == nullptr || m_pictures[0] == nullptr)
    {
        return;
    }

    m_heading->SetText (ReadTestRun::GetTrackText  (progress));
    m_detail->SetText  (ReadTestRun::GetCountText  (data, progress));
    m_next->SetText    (ReadTestRun::GetErrorsText (data));

    m_pictures[0]->SetTurns (TrackAngles::GetTurns (data.angles));
    m_pictures[0]->SetCells (MakeCells (data, &progress, {}, -1));
    m_pictures[0]->SetHead  (progress.phase == ReadTestPhase::Finished ? DiskPicture::kNoTrack : progress.track);
    m_pictures[0]->SetText  ([data] (int track, int sector) { return ReadTestVerdict::GetSectorText (data, track, sector); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestView::Highlight
//
////////////////////////////////////////////////////////////////////////////////

void ReadTestView::Highlight (int file)
{
    m_pictures[0]->SetCells (MakeCells (m_data, nullptr, {}, file));
    m_host.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestView::ToggleGrid
//
////////////////////////////////////////////////////////////////////////////////

void ReadTestView::ToggleGrid()
{
    bool  isGrid = !m_pictures[0]->IsGridShown();



    for (DiskPicture * picture : m_pictures)
    {
        if (picture != nullptr)
        {
            picture->SetGridShown (isGrid);
        }
    }

    m_grid->SetLabel (isGrid ? L"Show as disk" : L"Show as grid");
    m_host.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestView::GetStops
//
////////////////////////////////////////////////////////////////////////////////

std::vector<IDxuiControl *> ReadTestView::GetStops() const
{
    std::vector<IDxuiControl *>  stops;



    for (DiskPicture * picture : m_pictures)
    {
        if (picture != nullptr)
        {
            stops.push_back (picture);
        }
    }

    if (m_files != nullptr && m_files->HasChoices())
    {
        stops.push_back (m_files);
    }

    return stops;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestView::PlaceLabel
//
//  Returns the top of what follows the label. An empty label has a height of zero.
//
////////////////////////////////////////////////////////////////////////////////

int ReadTestView::PlaceLabel (DxuiScrollPanel & panel, DxuiLabel * label, int left, int right, int top) const
{
    int  height = 0;



    if (label == nullptr || label->GetText().empty())
    {
        return top;
    }

    height = m_measure (*label, right - left);

    panel.PlaceChild (*label, RECT { left, top, right, top + height });

    return top + height + m_host.GetScaler().ToPx (kRowGapDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestView::Place
//
////////////////////////////////////////////////////////////////////////////////

ReadTestView::Placed ReadTestView::Place (DxuiScrollPanel & panel, int left, int right, int top)
{
    const DxuiDpiScaler  & scaler  = m_host.GetScaler();
    int                    gap     = scaler.ToPx (kGapDip);
    int                    rowGap  = scaler.ToPx (kRowGapDip);
    int                    caption = scaler.ToPx (kCaptionDip);
    int                    legend  = scaler.ToPx (DiskPictureLegend::kHeightDip);
    bool                   isPair  = m_pictures[1] != nullptr;
    int                    side    = (std::max) (0, isPair ? (right - left - gap) / 2 : (std::min) (scaler.ToPx (kPictureDip), (right - left - gap) * 3 / 5));
    int                    below   = top + side + rowGap + (isPair ? caption : 0);
    Placed                 placed;



    if (m_pictures[0] == nullptr)
    {
        return Placed { left, top, top };
    }

    for (size_t index = 0; index < m_pictures.size(); index++)
    {
        int  x = left + (int) index * (side + gap);

        if (m_captions[index] != nullptr)
        {
            panel.PlaceChild (*m_captions[index], RECT { x, top, x + side, top + caption });
        }

        if (m_pictures[index] != nullptr)
        {
            panel.PlaceChild (*m_pictures[index], RECT { x, below - rowGap - side, x + side, below - rowGap });
        }
    }

    panel.PlaceChild (*m_legend, RECT { left, below, right, below + legend });

    placed.bottom       = below + legend;
    placed.columnLeft   = isPair ? left : left + side + gap;
    placed.columnBottom = isPair ? placed.bottom + gap : top;

    placed.columnBottom = PlaceLabel (panel, m_heading, placed.columnLeft, right, placed.columnBottom);
    placed.columnBottom = PlaceLabel (panel, m_detail,  placed.columnLeft, right, placed.columnBottom);

    if (m_files != nullptr)
    {
        int  height = scaler.ToPx (m_files->GetHeightDip());

        panel.PlaceChild (*m_files, RECT { placed.columnLeft, placed.columnBottom + rowGap, right, placed.columnBottom + rowGap + height });
        placed.columnBottom += rowGap + height + gap / 2;
    }

    placed.columnBottom = PlaceLabel (panel, m_next, placed.columnLeft, right, placed.columnBottom);
    placed.bottom       = (std::max) (placed.bottom, placed.columnBottom);

    return placed;
}





