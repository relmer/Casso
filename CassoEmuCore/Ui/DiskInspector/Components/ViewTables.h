#pragma once

#include "Pch.h"

#include "Ui/DiskInspector/Components/IInspectorComponent.h"

class IInspectorComponentHost;
class InspectorSession;
struct TableRow;





////////////////////////////////////////////////////////////////////////////////
//
//  ViewTables
//
//  The rows of the Tracks, Issues and Image views after the analysis
//  changes, each table's row for the selection, and the selection a row
//  makes (FR-047, FR-048, FR-050).
//
////////////////////////////////////////////////////////////////////////////////

class ViewTables : public IInspectorComponent
{
public:
    ViewTables (InspectorSession & session, IInspectorComponentHost & host);

    void  Create () override {}

    void  RefreshTables ();
    void  SyncTables    ();

    std::wstring             GetSideName    (int side) const;
    static vector<TableRow>  MergeImageRows (vector<TableRow> rowsA, const vector<TableRow> & rowsB);
    void                     SelectFromRow  (const TableRow & row);

    //  A click on a Tracks tab heading sorts by that column, and a second
    //  click reverses it.
    void  SortTracksBy (int column);

    //  The Tracks tab's rows with a severity cell first, sorted by `column`:
    //  the severity column most severe first, others by their numbers or
    //  their text, each tie in track order.
    static void  SortTracks (vector<TableRow> & inOutRows, int column, bool isDescending);

    static vector<int>  GetFilledColumns (const vector<std::wstring> & columns, const vector<TableRow> & rows);
    static void         KeepColumns      (const vector<int> & keep, vector<std::wstring> & inOutColumns, vector<TableRow> & inOutRows);

private:
    void  SelectSectorB       (int quarterTrack, int sector);
    int   GetShownTrackColumn (int column) const;

    InspectorSession         & m_session;
    IInspectorComponentHost  & m_host;
    bool                       m_isTracksSet        = false;
    bool                       m_isTracksCompared   = false;
    bool                       m_isImageCompared    = false;
    int                        m_syncedQuarterTrack = -1;
    int                        m_tracksSortColumn   = 0;       // the severity column
    bool                       m_isTracksDescending = true;
    vector<int>                m_tracksShown;                  // each Tracks column in view, by its index among all of them
};