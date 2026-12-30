#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ChromeFocusOrder
//
//  The stops of the main window's keyboard focus ring, in Tab order: the menu
//  titles, the toolbar's entries, the infobars, the two drives, the cassette
//  recorder and the status bar's entries. The two bars' parts are as long as the bars, so
//  every entry has a stop.
//
////////////////////////////////////////////////////////////////////////////////

class ChromeFocusOrder
{
public:
    static constexpr int  kNone         = -1;   // the guest has the keyboard
    static constexpr int  kMenuCount    = 7;    // File..Help
    static constexpr int  kInfobarCount = 3;    // the disks', the serial card's and the network card's, top to bottom
    static constexpr int  kDriveCount   = 2;

    ChromeFocusOrder (int toolbarCount, int statusCount) : m_toolbarCount (toolbarCount), m_statusCount (statusCount) {}

    int  GetToolbarStop (int entry) const { return kMenuCount + entry; }
    int  GetInfobarStop (int bar) const   { return GetToolbarStop (m_toolbarCount) + bar; }
    int  GetDriveStop   (int drive) const { return GetInfobarStop (kInfobarCount) + drive; }
    int  GetTapeStop    () const          { return GetDriveStop (kDriveCount); }
    int  GetStatusStop  (int entry) const { return GetTapeStop() + 1 + entry; }
    int  GetCount       () const          { return GetStatusStop (m_statusCount); }

    // The menu title, bar entry, infobar or drive at a stop, or -1 for any other stop.
    int  GetMenu         (int stop) const { return GetIndex (stop, 0,                  kMenuCount); }
    int  GetToolbarEntry (int stop) const { return GetIndex (stop, GetToolbarStop (0), m_toolbarCount); }
    int  GetInfobar      (int stop) const { return GetIndex (stop, GetInfobarStop (0), kInfobarCount); }
    int  GetDrive        (int stop) const { return GetIndex (stop, GetDriveStop (0),   kDriveCount); }
    int  GetStatusEntry  (int stop) const { return GetIndex (stop, GetStatusStop (0),  m_statusCount); }
    bool IsTape          (int stop) const { return stop == GetTapeStop(); }

private:
    static int  GetIndex (int stop, int first, int count) { return (stop >= first && stop < first + count) ? stop - first : -1; }

    int  m_toolbarCount = 0;
    int  m_statusCount  = 0;
};
