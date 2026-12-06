#include "Pch.h"

#include "Ui/DiskInspector/Components/ViewTables.h"
#include "Devices/Disk/Inspector/DiskComparer.h"
#include "Devices/Disk/Inspector/FindingFormatter.h"
#include "Ui/DiskInspector/ComparisonText.h"
#include "Ui/DiskInspector/Components/IInspectorComponentHost.h"
#include "Ui/DiskInspector/Components/InspectorSession.h"
#include "Ui/DiskInspector/InspectorMarquee.h"
#include "Ui/DiskInspector/InspectorTableView.h"
#include "Ui/DiskInspector/Views/DifferencesView.h"
#include "Ui/DiskInspector/Views/FilesView.h"
#include "Ui/DiskInspector/Views/IssuesView.h"
#include "Ui/DiskInspector/Views/SectorsView.h"
#include "Machines/Apple2/Common/WozLoader.h"
#include "Devices/Disk/Inspector/Repair/DiskRepair.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ViewTables::ViewTables
//
////////////////////////////////////////////////////////////////////////////////

ViewTables::ViewTables (InspectorSession & session, IInspectorComponentHost & host) :
    m_session (session),
    m_host    (host)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ViewTables::RefreshTables
//
//  The Tracks and Findings tabs after the analysis changes, and the Fields
//  selection when the quarter track changes.
//
////////////////////////////////////////////////////////////////////////////////

void ViewTables::RefreshTables()
{
    const TrackAnalysis *  track = m_session.model.GetTrack();
    int                    qt    = m_session.model.GetQuarterTrack();



    if (m_session.isTablesDirty)
    {
        vector<std::wstring>  columns = InspectorTables::GetTrackColumns();
        vector<TableRow>      rows    = m_session.context.hasDisk ? InspectorTables::BuildTracks (m_session.analysis, m_session.context.findMarks, &m_session.edits, &m_session.appliedSlots, m_session.context.drive) : vector<TableRow>();

        //  While comparing, each quarter track's verdict (FR-121), and a track
        //  that differs is a warning in the severity column.
        if (m_session.comparison.IsComparing())
        {
            ComparisonText::AddVerdictColumn (columns, rows, m_session.comparison.GetResult(), m_session.comparison.IsWhollyBusy() || !m_session.comparison.HasResult(), m_session.comparison.GetComparing());

            for (TableRow & row : rows)
            {
                row.severity = std::max (row.severity, ComparisonText::GetVerdictSeverity (m_session.comparison.GetResult(), row.quarterTrack));
            }
        }

        columns.insert (columns.begin(), std::wstring());

        for (TableRow & row : rows)
        {
            row.cells.insert (row.cells.begin(), (row.severity >= 0) ? FindingFormatter::FormatSeverity (static_cast<FindingSeverity> (row.severity)) : std::wstring());
        }

        SortTracks (rows, m_tracksSortColumn, m_isTracksDescending);

        //  A column empty on every track, such as the drive's counts for an
        //  image file, is left out.
        vector<int>  shown = GetFilledColumns (columns, rows);

        KeepColumns (shown, columns, rows);

        if (!m_isTracksSet || m_session.comparison.IsComparing() != m_isTracksCompared || shown != m_tracksShown)
        {
            m_tracksShown = std::move (shown);
            m_session.views.tracks->SetSeverityColumn (0);
            m_session.views.tracks->SetColumns (columns);
            m_session.views.tracks->SetSortIndicator (GetShownTrackColumn (m_tracksSortColumn), m_isTracksDescending);
            m_isTracksSet      = true;
            m_isTracksCompared = m_session.comparison.IsComparing();
        }

        m_session.views.tracks->SetRows    (std::move (rows));
        m_session.views.diffs->Refresh();
        m_session.views.tracks->SetCaption (m_session.context.hasDisk && InspectorTables::IsAlignmentNoteShown (m_session.analysis)
                                     ? L"This image's INFO says its tracks were not imaged in sync, so their alignment to one another was not kept"
                                     : L"");
        m_session.repairPlan = m_session.context.hasDisk ? DiskRepair::Plan (m_session.analysis, {}) : RepairPlan();
        m_session.views.issues->SetRepairPlan (&m_session.repairPlan);
        m_session.isLayoutStale = true;
        m_session.views.issues->SetComparedWith ((m_session.comparison.IsComparing() && m_session.comparison.GetB().copy != nullptr) ? &m_session.comparison.GetB() : nullptr,
                                                 GetSideName (0), GetSideName (1));
        m_session.views.issues->Refresh();

        vector<TableRow>  imageRows = m_session.context.hasDisk ? InspectorTables::BuildImage (m_session.analysis.image, m_session.context.drive != nullptr ? m_session.analysis.copy.get() : nullptr,
                                                                                               m_session.context.drive)
                                                                : vector<TableRow>();

        //  While comparing, the Image tab has each image's details side by
        //  side, and the Issues and Find results tabs have the name of the
        //  image they cover.
        if (m_session.comparison.IsComparing() != m_isImageCompared)
        {
            m_isImageCompared = m_session.comparison.IsComparing();
            m_session.views.image->SetColumns (m_isImageCompared ? vector<std::wstring> { L"Item", GetSideName (0), GetSideName (1) } : InspectorTables::GetImageColumns());
        }

        if (m_session.comparison.IsComparing())
        {
            imageRows = MergeImageRows (std::move (imageRows), m_session.comparison.GetB().copy != nullptr
                                                                ? InspectorTables::BuildImage (m_session.comparison.GetB().image) : vector<TableRow>());
        }

        m_session.views.image->SetRows        (std::move (imageRows));

        m_session.views.findResults->SetCaption (!m_session.comparison.IsComparing() ? std::wstring() : (m_session.findImage == 2) ? L"Find results in " + GetSideName (0) + L" and " + GetSideName (1) : L"Find results in " + GetSideName (m_session.findImage));
        m_session.views.files->RefreshFileList();

        //  Casso does not analyze 3.5" disks; such a WOZ opens on the Image
        //  tab, and every other view is covered by a note (FR-054).
        m_session.is35 = m_session.context.hasDisk && m_session.analysis.image.isWoz && m_session.analysis.image.info.diskType == WozLoader::kDiskType35;

        if (m_session.is35)
        {
            m_host.ShowDiskTab (kTabImage);
        }

        m_host.Relayout();
    }

    if (m_session.isTablesDirty || qt != m_syncedQuarterTrack)
    {
        m_syncedQuarterTrack = qt;
        SyncTables();
    }

    m_session.isTablesDirty = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ViewTables::GetSideName
//
//  A side's name in the comparison's text, or its file name before the
//  first result.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ViewTables::GetSideName (int side) const
{
    return m_session.comparison.HasResult() ? m_session.comparison.GetResult().names.Get (side)
                                            : DiskComparer::GetSideNames (m_session.analysis, m_session.comparison.GetB()).Get (side);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ViewTables::MergeImageRows
//
//  A's rows with B's value for the same item beside each, then the items
//  only B has. A row whose two values differ is marked.
//
////////////////////////////////////////////////////////////////////////////////

vector<TableRow> ViewTables::MergeImageRows (vector<TableRow> rowsA, const vector<TableRow> & rowsB)
{
    vector<bool>  isUsed (rowsB.size(), false);



    for (TableRow & row : rowsA)
    {
        std::wstring  value;

        for (size_t j = 0; j < rowsB.size() && !row.cells.empty(); j++)
        {
            if (!isUsed[j] && rowsB[j].cells.size() > 1 && rowsB[j].cells[0] == row.cells[0])
            {
                isUsed[j] = true;
                value     = rowsB[j].cells[1];
                break;
            }
        }

        row.cells.resize (2);
        row.cells.push_back (value);
        row.isDifferent = row.cells[1] != value;
    }

    for (size_t j = 0; j < rowsB.size(); j++)
    {
        if (!isUsed[j] && rowsB[j].cells.size() > 1)
        {
            TableRow  row = rowsB[j];

            row.cells = { rowsB[j].cells[0], std::wstring(), rowsB[j].cells[1] };
            row.isDifferent = !rowsB[j].cells[1].empty();
            rowsA.push_back (std::move (row));
        }
    }

    return rowsA;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ViewTables::SyncTables
//
//  Each table selects the row for the window's selection.
//
////////////////////////////////////////////////////////////////////////////////

void ViewTables::SyncTables()
{
    int  qt = m_session.model.GetQuarterTrack();



    m_session.views.tracks->SelectRowWhere ([qt] (const TableRow & row) { return row.quarterTrack == qt; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ViewTables::SelectFromRow
//
//  A row goes to what it refers to: a field's nibbles, a sector, or a
//  quarter track. A row with only a sector number goes to the track's
//  sector with that number. The platter then flies to the selection.
//
////////////////////////////////////////////////////////////////////////////////

void ViewTables::SelectFromRow (const TableRow & row)
{
    const TrackAnalysis *  track  = nullptr;
    int                    sector = row.sectorIndex;



    if (row.quarterTrack >= 0)
    {
        m_session.model.SelectQuarterTrack (row.quarterTrack);
        track = m_session.model.GetTrack();

        for (size_t i = 0; track != nullptr && sector < 0 && row.sector >= 0 && i < track->sectors.size(); i++)
        {
            sector = (track->sectors[i].sector == row.sector) ? static_cast<int> (i) : -1;
        }

        if (sector >= 0)
        {
            m_session.model.SelectSector (row.quarterTrack, sector);
        }
        else if (track != nullptr && row.field >= 0 && row.field < static_cast<int> (track->fields.size()))
        {
            m_session.model.SelectNibbles (row.quarterTrack, track->fields[row.field].firstNibble, track->fields[row.field].nibbleCount);
        }
        else if (row.sector >= 0 && m_session.comparison.IsComparing())
        {
            SelectSectorB (row.quarterTrack, row.sector);
        }

        //  A selection from an error finding is drawn in the error color
        //  until another selection replaces it.
        m_session.context.errorQuarterTrack = (row.severity == static_cast<int> (FindingSeverity::Error)) ? m_session.model.GetQuarterTrack() : -1;
        m_session.context.errorSector       = m_session.model.GetSectorIndex();
        m_session.context.errorFirstNibble  = m_session.model.GetFirstNibble();
        m_session.context.errorNibbleCount  = m_session.model.GetNibbleCount();

        m_host.OnSelection();
        m_session.model.StartFlight (InspectorMarquee::GetClockMs());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ViewTables::SelectSectorB
//
//  A sector only the other image has, which A's views follow.
//
////////////////////////////////////////////////////////////////////////////////

void ViewTables::SelectSectorB (int quarterTrack, int sector)
{
    const TrackAnalysis *  trackB = nullptr;



    m_session.modelB.SelectQuarterTrack (quarterTrack);
    trackB = m_session.modelB.GetTrack();

    for (size_t i = 0; trackB != nullptr && i < trackB->sectors.size(); i++)
    {
        if (trackB->sectors[i].sector == sector)
        {
            m_session.modelB.SelectSector (quarterTrack, static_cast<int> (i));
            m_session.views.sectors->SelectSectorB (static_cast<int> (i));
            break;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ViewTables::SortTracksBy
//
////////////////////////////////////////////////////////////////////////////////

void ViewTables::SortTracksBy (int column)
{
    int  full = (column >= 0 && column < static_cast<int> (m_tracksShown.size())) ? m_tracksShown[static_cast<size_t> (column)] : column;



    m_isTracksDescending = (full == m_tracksSortColumn) ? !m_isTracksDescending : full == 0;
    m_tracksSortColumn   = full;

    m_session.views.tracks->SetSortIndicator (column, m_isTracksDescending);
    m_session.isTablesDirty = true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ViewTables::GetFilledColumns
//
//  The index of each column with text in any row. The first column, the
//  severity, is always included.
//
////////////////////////////////////////////////////////////////////////////////

vector<int> ViewTables::GetFilledColumns (const vector<std::wstring> & columns, const vector<TableRow> & rows)
{
    vector<int>  filled;



    for (size_t c = 0; c < columns.size(); c++)
    {
        bool  isFilled = c == 0;

        for (size_t r = 0; !isFilled && r < rows.size(); r++)
        {
            isFilled = c < rows[r].cells.size() && !rows[r].cells[c].empty();
        }

        if (isFilled)
        {
            filled.push_back (static_cast<int> (c));
        }
    }

    return filled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ViewTables::KeepColumns
//
////////////////////////////////////////////////////////////////////////////////

void ViewTables::KeepColumns (const vector<int> & keep, vector<std::wstring> & inOutColumns, vector<TableRow> & inOutRows)
{
    vector<std::wstring>  columns;



    for (int c : keep)
    {
        columns.push_back (inOutColumns[static_cast<size_t> (c)]);
    }

    inOutColumns = std::move (columns);

    for (TableRow & row : inOutRows)
    {
        vector<std::wstring>  cells;

        for (int c : keep)
        {
            cells.push_back ((static_cast<size_t> (c) < row.cells.size()) ? row.cells[static_cast<size_t> (c)] : std::wstring());
        }

        row.cells = std::move (cells);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ViewTables::GetShownTrackColumn
//
//  Where a Tracks column is in view, or -1 for one left out.
//
////////////////////////////////////////////////////////////////////////////////

int ViewTables::GetShownTrackColumn (int column) const
{
    auto  at = std::find (m_tracksShown.begin(), m_tracksShown.end(), column);



    return (at != m_tracksShown.end()) ? static_cast<int> (at - m_tracksShown.begin()) : -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ViewTables::SortTracks
//
//  A cell that starts with a number sorts by it, before a cell that
//  doesn't; the others sort by their text.
//
////////////////////////////////////////////////////////////////////////////////

void ViewTables::SortTracks (vector<TableRow> & inOutRows, int column, bool isDescending)
{
    auto  getNumber = [] (const std::wstring & text, double & outValue)
    {
        std::wstring  digits;



        for (wchar_t ch : text)
        {
            if (iswdigit (ch) || ch == L'.' || (ch == L'-' && digits.empty()))
            {
                digits += ch;
            }
            else if (ch != L',' || digits.empty())
            {
                break;
            }
        }

        outValue = digits.empty() ? 0.0 : wcstod (digits.c_str(), nullptr);

        return !digits.empty() && digits != L"-" && digits != L".";
    };



    std::stable_sort (inOutRows.begin(), inOutRows.end(), [&] (const TableRow & x, const TableRow & y)
    {
        double  a       = 0.0;
        double  b       = 0.0;
        int     order   = 0;
        bool    isNumA  = false;
        bool    isNumB  = false;



        if (column == 0)
        {
            order = (x.severity < y.severity) ? -1 : (x.severity > y.severity) ? 1 : 0;
        }
        else if (column > 0 && static_cast<size_t> (column) < x.cells.size() && static_cast<size_t> (column) < y.cells.size())
        {
            isNumA = getNumber (x.cells[static_cast<size_t> (column)], a);
            isNumB = getNumber (y.cells[static_cast<size_t> (column)], b);
            order  = (isNumA && isNumB) ? ((a < b) ? -1 : (a > b) ? 1 : 0)
                   : (isNumA != isNumB) ? (isNumA ? -1 : 1)
                   :                      _wcsicmp (x.cells[static_cast<size_t> (column)].c_str(), y.cells[static_cast<size_t> (column)].c_str());
        }

        order = isDescending ? -order : order;

        return (order != 0) ? order < 0 : x.quarterTrack < y.quarterTrack;
    });
}
