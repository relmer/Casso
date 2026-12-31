#pragma once

#include "Pch.h"

#include "Shell/Layout/DriveBarFan.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ChromeFocusOrder
//
//  The stops of the main window's keyboard focus ring, in Tab order: the menu
//  titles, the toolbar's entries, the infobars, the two Disk II drives, the
//  drive bar's drives, the cassette recorder and the status bar's entries. The
//  two bars' parts are as long as the bars, so every entry has a stop.
//
//  Only flat widgets take focus. A drive drawn in 3D is skipped
//  (CanFocusDrive).
//
//  On the drive bar, each class's stops are the drive in its widget, the
//  arrow that opens its fan, and its fan's drives from the bottom up. The
//  arrow is on screen only while the fan is closed (DriveBarFan::IsStopShown).
//
////////////////////////////////////////////////////////////////////////////////

class ChromeFocusOrder
{
public:
    static constexpr int  kNone         = -1;   // the guest has the keyboard
    static constexpr int  kMenuCount    = 7;    // File..Help
    static constexpr int  kInfobarCount = 3;    // the disks', the serial card's and the network card's, top to bottom
    static constexpr int  kDriveCount   = 2;

    ChromeFocusOrder (int toolbarCount, int statusCount, const std::vector<int> & driveBarCounts = {});

    // Whether Tab stops on a Disk II drive: one the machine has, drawn as a
    // flat widget off the drive bar. A drive on the bar has its stop there.
    static bool  CanFocusDrive (int drive, int driveCount, bool isOnBar, bool isDrawnIn3D)
    {
        return drive < driveCount && !isOnBar && !isDrawnIn3D;
    }

    int  GetToolbarStop (int entry) const { return kMenuCount + entry; }
    int  GetInfobarStop (int bar) const   { return GetToolbarStop (m_toolbarCount) + bar; }
    int  GetDriveStop   (int drive) const { return GetInfobarStop (kInfobarCount) + drive; }
    int  GetTapeStop    () const          { return GetBarStart() + (int) m_driveBarStops.size(); }
    int  GetStatusStop  (int entry) const { return GetTapeStop() + 1 + entry; }
    int  GetCount       () const          { return GetStatusStop (m_statusCount); }

    // The menu title, bar entry, infobar or drive at a stop, or -1 for any other stop.
    int  GetMenu         (int stop) const { return GetIndex (stop, 0,                  kMenuCount); }
    int  GetToolbarEntry (int stop) const { return GetIndex (stop, GetToolbarStop (0), m_toolbarCount); }
    int  GetInfobar      (int stop) const { return GetIndex (stop, GetInfobarStop (0), kInfobarCount); }
    int  GetDrive        (int stop) const { return GetIndex (stop, GetDriveStop (0),   kDriveCount); }
    int  GetStatusEntry  (int stop) const { return GetIndex (stop, GetStatusStop (0),  m_statusCount); }
    bool IsTape          (int stop) const { return stop == GetTapeStop(); }

    // The drive bar's part of the ring. GetDriveBarStop returns a Stop that is
    // not valid for a stop elsewhere, and FindDriveBarStop returns kNone for a
    // place that is not on the bar.
    DriveBarFan::Stop  GetDriveBarStop  (int stop) const;
    int                FindDriveBarStop (const DriveBarFan::Stop & stop) const;

    // The stop of the drive above or below one on the bar, and the same stop
    // when there isn't one. The arrow is level with its class's widget.
    int                GetStopAbove     (int stop) const;
    int                GetStopBelow     (int stop) const;

private:
    int  GetBarStart    () const          { return GetDriveStop (kDriveCount); }

    static int  GetIndex (int stop, int first, int count) { return (stop >= first && stop < first + count) ? stop - first : -1; }

    int                             m_toolbarCount = 0;
    int                             m_statusCount  = 0;
    std::vector<DriveBarFan::Stop>  m_driveBarStops;
};
