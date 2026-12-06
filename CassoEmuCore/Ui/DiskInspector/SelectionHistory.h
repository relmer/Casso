#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorSelection
//
//  One selection of the inspector window: its quarter track, sector,
//  nibbles and bytes, with -1 for a part that is not selected, and while
//  comparing the image the main platter draws, 1 for the second. The
//  platter's zoom and pan are saved with it but are not part of what
//  makes two selections the same.
//
////////////////////////////////////////////////////////////////////////////////

struct InspectorSelection
{
    int     quarterTrack = 0;
    int     sectorIndex  = -1;
    int     firstNibble  = -1;
    int     nibbleCount  = 0;
    int     firstByte    = -1;
    int     byteCount    = 0;
    bool    isTextColumn = false;
    int     activeDisk   = 0;
    double  zoom         = 1.0;
    double  panX         = 0.0;
    double  panY         = 0.0;

    bool  operator== (const InspectorSelection & other) const
    {
        return quarterTrack == other.quarterTrack && sectorIndex == other.sectorIndex && firstNibble == other.firstNibble && nibbleCount == other.nibbleCount &&
               firstByte == other.firstByte && byteCount == other.byteCount && isTextColumn == other.isTextColumn && activeDisk == other.activeDisk;
    }
};





////////////////////////////////////////////////////////////////////////////////
//
//  SelectionHistory
//
//  The user's selections on one disk, for Back and Forward (FR-164). A
//  selection added after a step back replaces the ones ahead of it, and the
//  oldest is dropped past kMaxEntries.
//
////////////////////////////////////////////////////////////////////////////////

class SelectionHistory
{
public:
    static constexpr size_t  kMaxEntries = 200;

    void  Record       (const InspectorSelection & selection);
    bool  GoBack       (InspectorSelection & outSelection);
    bool  GoForward    (InspectorSelection & outSelection);
    bool  CanGoBack    () const { return m_current > 0; }
    bool  CanGoForward () const { return m_current + 1 < m_entries.size(); }
    bool  IsEmpty      () const { return m_entries.empty(); }

    //  The selection stepped to last, or nullptr when the history is empty.
    const InspectorSelection *  GetCurrent () const { return m_entries.empty() ? nullptr : &m_entries[m_current]; }

    //  Updates the zoom and pan of the selection stepped to last, the view
    //  the platter had when the user left it.
    void  SetCurrentView (double zoom, double panX, double panY);

private:
    vector<InspectorSelection>  m_entries;
    size_t                      m_current = 0;
};
