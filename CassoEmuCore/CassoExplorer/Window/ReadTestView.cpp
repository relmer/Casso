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
#include "CassoLink/Diagnostics/RecoveryScanVerdict.h"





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
    m_picker   = nullptr;
    m_heading  = nullptr;
    m_detail   = nullptr;
    m_next     = nullptr;
    m_files    = nullptr;

    m_buttons.clear();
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

        areas.push_back (DiskPictureArea { each.firstTrack, each.lastTrack, each.startTurn, each.sweep, ReadTestVerdict::GetErrorAreaText (tracks) });
    }

    //  Scattered errors have no place to outline, and the tracks of a disk that
    //  may be copy-protected may not be errors.
    if (pattern.GetKind() == ErrorKind::Scattered || pattern.IsWeak() || !data.GetProtectedTracks().empty())
    {
        areas.clear();
    }

    picture->SetPalette    (&ReadTestView::GetPalette);
    picture->SetTurns      (TrackAngles::GetTurns (data.angles, data.pitch));
    picture->SetSectorTurn (data.pitch.GetTurn());
    picture->SetAreas      (areas);
    picture->SetCells      (MakeCells (data, nullptr, common, -1));
    picture->SetText       ([data] (int track, int sector) { return ReadTestVerdict::GetSectorText (data, track, sector); });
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
//  The legend, and Disk | Grid. Grids chosen for a run in progress are also
//  used for its results.
//
////////////////////////////////////////////////////////////////////////////////

void ReadTestView::CreateBelow (DxuiScrollPanel & panel, DiskPictureLegend * legend)
{
    m_legend = legend;

    m_picker = CreatePicker (panel, m_isGrid, [this] (bool isGrid)
    {
        m_isGrid = isGrid;

        ApplyGrid();
        m_host.Invalidate();
    });

    ApplyGrid();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestView::CreateText
//
////////////////////////////////////////////////////////////////////////////////

void ReadTestView::CreateText (DxuiScrollPanel & panel, const std::wstring & heading, const std::wstring & detail, const std::wstring & next)
{
    m_heading = panel.CreateChild<DxuiLabel>();
    m_heading->SetTextRole    (DxuiTextRole::Heading);
    m_heading->SetFontSizeDip (DriveTestFormPane::kHeadingFontDip);
    m_heading->SetFontWeight  (DxuiFontWeight::SemiBold);

    SetHeading (heading);

    m_detail = panel.CreateChild<DxuiLabel>();
    m_detail->SetText (detail);

    m_next = panel.CreateChild<DxuiLabel>();
    m_next->SetText (next);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestView::SetHeading
//
////////////////////////////////////////////////////////////////////////////////

void ReadTestView::SetHeading (const std::wstring & heading)
{
    m_headingText = heading;

    m_heading->SetText (m_isHeadingShown ? heading : std::wstring());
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

    CreateBelow (panel, CreateLegend (panel));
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

    CreateBelow (panel, CreateLegend (panel));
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

        //  With no errors, every row is a file that reads well.
        if (m_files->HasChoices() && !data.GetCounts().HasError())
        {
            m_files->SetSummary (std::format (L"{} {}", rows.size(), rows.size() == 1 ? L"file" : L"files"), [this]()
            {
                if (m_onResized)
                {
                    m_onResized();
                }

                m_host.Invalidate();
            });
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestView::CreateComparison
//
//  The sectors of one disk are in the same places in both drives. The angles
//  were timed apart, and a drive that turns a little faster times them
//  differently, so both pictures have the second read's, or the first's when
//  it has more of them.
//
////////////////////////////////////////////////////////////////////////////////

void ReadTestView::CreateComparison (DxuiScrollPanel & panel, const Side & first, const Side & second)
{
    ReadComparison        comparison = ReadTestVerdict::Compare (first.data, second.data);
    std::vector<Byte>     common     = ReadTestVerdict::GetCommonErrors (first.data, second.data);
    bool                  isFirst    = TrackAngles::CountTimed (first.data.angles) > TrackAngles::CountTimed (second.data.angles);
    const ReadTestData  & timed      = isFirst ? first.data : second.data;
    size_t                index      = 0;



    Clear();

    m_data = second.data;

    for (const Side * side : { &first, &second })
    {
        ReadCounts    counts = side->data.GetCounts();
        ReadTestData  data   = side->data;

        data.angles = timed.angles;
        data.pitch  = timed.pitch;

        m_captions[index] = panel.CreateChild<DxuiLabel>();
        m_captions[index]->SetText (side->label + L": " + (counts.HasError() ? ReadTestVerdict::GetCountsText (counts) : std::wstring (L"no errors")));

        m_pictures[index] = CreatePicture (m_host, panel, data, common);
        index++;
    }

    CreateBelow (panel, CreateLegend (panel));
    CreateText  (panel, ReadTestVerdict::GetCompareHeading (comparison, first.label, second.label), ReadTestVerdict::GetCompareDetail (comparison),
                 ReadTestVerdict::GetCompareNextStep (comparison));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestView::MakeScanCells
//
//  A sector that was read once is good in the picture, and its tooltip has its
//  class. While the scan runs, the sectors just read on the head's track are
//  fresh, and the unreadable ones of a track being read again are marked.
//
////////////////////////////////////////////////////////////////////////////////

DiskPicture::CellList ReadTestView::MakeScanCells (const RecoveryScanData & data, const RecoveryProgress * progress)
{
    DiskPicture::CellList  cells   = {};
    bool                   isAgain = progress != nullptr && (progress->phase == RecoveryPhase::Rereading || progress->phase == RecoveryPhase::Capturing);



    for (size_t at = 0; at < cells.size(); at++)
    {
        DiskPictureCell  & cell   = cells[at];
        bool               isHere = progress != nullptr && (int) at / DiskPicture::kSectorsPerTrack == progress->track;

        switch (data.classes[at])
        {
            case SectorClass::ReadOnce:
            case SectorClass::Good:          cell.mark = DiskPictureMark::Good;      break;
            case SectorClass::Recovered:     cell.mark = DiskPictureMark::Recovered; break;
            case SectorClass::Reconstructed: cell.mark = DiskPictureMark::Weak;      break;
            case SectorClass::Unreadable:    cell.mark = DiskPictureMark::Bad;       break;
            case SectorClass::NotRead:       break;
        }

        cell.isFresh   = isHere && cell.mark == DiskPictureMark::Good;
        cell.isRetried = isHere && isAgain && cell.mark == DiskPictureMark::Bad;
    }

    return cells;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestView::CreateScanPicture
//
////////////////////////////////////////////////////////////////////////////////

void ReadTestView::CreateScanPicture (DxuiScrollPanel & panel, const RecoveryScanData & data)
{
    DiskPicture        * picture = panel.CreateChild<DiskPicture>();
    DiskPictureLegend  * legend  = panel.CreateChild<DiskPictureLegend>();



    picture->SetPalette    (&ReadTestView::GetPalette);
    picture->SetTurns      (TrackAngles::GetTurns (data.angles, data.pitch));
    picture->SetSectorTurn (data.pitch.GetTurn());
    picture->SetCells      (MakeScanCells (data, nullptr));
    picture->SetText       ([data] (int track, int sector) { return RecoveryScanVerdict::GetSectorText (data, track, sector); });
    picture->GetTips().SetHost (m_host.GetPopupHost(), &panel);

    legend->SetPalette (&ReadTestView::GetPalette);
    legend->SetItems   ({ { DiskPictureMark::Good, L"Good" }, { DiskPictureMark::Recovered, L"Recovered" }, { DiskPictureMark::Weak, L"Reconstructed" },
                          { DiskPictureMark::Bad, L"Unreadable" }, { DiskPictureMark::Empty, L"Not read" } });

    m_pictures[0] = picture;

    CreateBelow (panel, legend);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestView::CreateScanRunning
//
////////////////////////////////////////////////////////////////////////////////

void ReadTestView::CreateScanRunning (DxuiScrollPanel & panel)
{
    Clear();

    CreateScanPicture (panel, RecoveryScanData());
    CreateText        (panel, L"", L"", L"");

    m_next->SetTextRole (DxuiTextRole::Muted);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestView::CreateScan
//
////////////////////////////////////////////////////////////////////////////////

void ReadTestView::CreateScan (DxuiScrollPanel & panel, const RecoveryScanData & data, const std::wstring & note)
{
    std::vector<DiskFileList::Row>  rows;



    Clear();

    CreateScanPicture (panel, data);
    CreateText        (panel, RecoveryScanVerdict::GetHeading (data), RecoveryScanVerdict::GetDetail (data), note);

    for (const RecoveryScanVerdict::Row & each : RecoveryScanVerdict::GetRows (data))
    {
        rows.push_back (DiskFileList::Row { each.name, each.value });
    }

    if (!rows.empty())
    {
        m_files = panel.CreateChild<DiskFileList>();
        m_files->SetRows (rows);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestView::UpdateScan
//
////////////////////////////////////////////////////////////////////////////////

void ReadTestView::UpdateScan (const RecoveryScanData & data, const RecoveryProgress & progress)
{
    if (m_heading == nullptr || m_pictures[0] == nullptr)
    {
        return;
    }

    SetHeading (RecoveryScanVerdict::GetPhaseText (progress));

    m_detail->SetText  (RecoveryScanVerdict::GetCountText  (data));
    m_next->SetText    (RecoveryScanVerdict::GetErrorsText (data));

    m_pictures[0]->SetTurns      (TrackAngles::GetTurnsSoFar (data.angles, data.pitch));
    m_pictures[0]->SetSectorTurn (data.pitch.GetTurn());
    m_pictures[0]->SetCells      (MakeScanCells (data, &progress));
    m_pictures[0]->SetHead       (progress.phase == RecoveryPhase::Finished ? DiskPicture::kNoTrack : progress.track);
    m_pictures[0]->SetText       ([data] (int track, int sector) { return RecoveryScanVerdict::GetSectorText (data, track, sector); });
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

    SetHeading (ReadTestRun::GetTrackText (progress));

    m_detail->SetText  (ReadTestRun::GetCountText  (data, progress));
    m_next->SetText    (ReadTestRun::GetErrorsText (data));

    m_pictures[0]->SetTurns      (TrackAngles::GetTurnsSoFar (data.angles, data.pitch));
    m_pictures[0]->SetSectorTurn (data.pitch.GetTurn());
    m_pictures[0]->SetCells      (MakeCells (data, &progress, {}, -1));
    m_pictures[0]->SetHead       (progress.phase == ReadTestPhase::Finished ? DiskPicture::kNoTrack : progress.track);
    m_pictures[0]->SetText       ([data] (int track, int sector) { return ReadTestVerdict::GetSectorText (data, track, sector); });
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
//  ReadTestView::CreatePicker
//
////////////////////////////////////////////////////////////////////////////////

DxuiSegmentedControl * ReadTestView::CreatePicker (DxuiScrollPanel & panel, bool isGrid, std::function<void (bool isGrid)> onChange)
{
    DxuiSegmentedControl  * picker = panel.CreateChild<DxuiSegmentedControl>();



    picker->SetSegments ({ L"Disk", L"Grid" });
    picker->SetSelected (isGrid ? 1 : 0);
    picker->SetOnChange ([onChange = std::move (onChange)] (int index) { onChange (index == 1); });

    return picker;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestView::PlacePicker
//
////////////////////////////////////////////////////////////////////////////////

int ReadTestView::PlacePicker (DxuiScrollPanel & panel, DxuiSegmentedControl & picker, const DxuiDpiScaler & scaler, int left, int top)
{
    int  bottom = top + scaler.ToPx (kPickerDip);



    panel.PlaceChild (picker, RECT { left, top, left + picker.GetMinWidthPx (scaler), bottom });

    return bottom + scaler.ToPx (kRowGapDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestView::ApplyGrid
//
////////////////////////////////////////////////////////////////////////////////

void ReadTestView::ApplyGrid()
{
    for (DiskPicture * picture : m_pictures)
    {
        if (picture != nullptr)
        {
            picture->SetGridShown (m_isGrid);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestView::AddButton
//
////////////////////////////////////////////////////////////////////////////////

DxuiButton * ReadTestView::AddButton (DxuiScrollPanel & panel, const std::wstring & label, DxuiButton::Variant variant, WidthFn measure, std::function<void()> onClick)
{
    DxuiButton  * button = panel.CreateChild<DxuiButton> (label);



    button->SetVariant (variant);
    button->SetOnClick (std::move (onClick));

    m_buttons.push_back (SizedButton { button, std::move (measure) });

    return button;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadTestView::GetStops
//
////////////////////////////////////////////////////////////////////////////////

std::vector<IDxuiControl *> ReadTestView::GetStops() const
{
    std::vector<IDxuiControl *>  stops;



    if (m_picker != nullptr)
    {
        stops.push_back (m_picker);
    }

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

    for (const SizedButton & each : m_buttons)
    {
        stops.push_back (each.button);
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
    int                    first   = top;
    int                    below   = 0;
    Placed                 placed;



    if (m_pictures[0] == nullptr)
    {
        return Placed { left, top, top };
    }

    top   = PlacePicker (panel, *m_picker, scaler, left, top);
    below = top + side + rowGap + (isPair ? caption : 0);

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
    placed.columnBottom = isPair ? placed.bottom + gap : first;

    placed.columnBottom = PlaceLabel (panel, m_heading, placed.columnLeft, right, placed.columnBottom);
    placed.columnBottom = PlaceLabel (panel, m_detail,  placed.columnLeft, right, placed.columnBottom);

    if (m_files != nullptr)
    {
        int  height = scaler.ToPx (m_files->GetHeightDip());

        panel.PlaceChild (*m_files, RECT { placed.columnLeft, placed.columnBottom + rowGap, right, placed.columnBottom + rowGap + height });
        placed.columnBottom += rowGap + height + gap / 2;
    }

    placed.columnBottom = PlaceLabel (panel, m_next, placed.columnLeft, right, placed.columnBottom);

    placed.columnBottom += m_buttons.empty() || m_next == nullptr ? 0 : rowGap;

    for (const SizedButton & each : m_buttons)
    {
        int  height = scaler.ToPx (kButtonDip);
        int  width  = each.measure (each.button->GetAccessibleName());

        panel.PlaceChild (*each.button, RECT { placed.columnLeft, placed.columnBottom, (std::min) (right, placed.columnLeft + width), placed.columnBottom + height });
        placed.columnBottom += height + rowGap;
    }

    placed.bottom       = (std::max) (placed.bottom, placed.columnBottom);

    return placed;
}





